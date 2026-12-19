#include "Updater.h"
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QRegularExpression>
#include <QVersionNumber>
#include <optional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
enum class Engine { None, Winws, Winws2, Mixed };

Engine installedEngine(const QDir &dir)
{
    const bool legacy = QFileInfo(dir.filePath("bin/winws.exe")).isFile();
    const bool current = QFileInfo(dir.filePath("bin/winws2.exe")).isFile();
    if (legacy && current) return Engine::Mixed;
    if (current) return Engine::Winws2;
    return legacy ? Engine::Winws : Engine::None;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

bool copyFile(const QString &from, const QString &to)
{
    QFile source(from);
    if (!source.open(QIODevice::ReadOnly)) return false;
    const QByteArray data = source.readAll();
    return source.error() == QFileDevice::NoError && writeFile(to, data);
}

QString userAgent()
{
    return "ZapretGUI/" + QCoreApplication::applicationVersion();
}
}

Updater::Updater(QObject *parent)
    : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
}

QString Updater::detectLocalVersion(const QString &targetDir)
{
    if (targetDir.isEmpty()) return {};

    const QDir dir(targetDir);
    QFile marker(dir.filePath("version.txt"));
    if (marker.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString version = QString::fromUtf8(marker.readLine()).trimmed();
        if (!version.isEmpty()) return version;
    }

    QFile service(dir.filePath("service.bat"));
    if (!service.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    static const QRegularExpression versionLine(
        R"re(^\s*(?:@)?set\s+"?LOCAL_VERSION=([\w.\-]+)"?\s*$)re",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    return versionLine.match(QString::fromUtf8(service.readAll())).captured(1);
}

bool Updater::isUpdateAvailable(const QString &installed, const QString &latest)
{
    const auto versionNumber = [](QString tag) {
        if (tag.startsWith('v', Qt::CaseInsensitive)) tag.remove(0, 1);
        return QVersionNumber::fromString(tag).normalized();
    };
    const QVersionNumber current = versionNumber(installed);
    const QVersionNumber remote = versionNumber(latest);
    return !current.isNull() && !remote.isNull() && remote > current;
}

QString Updater::tagFromUrl(const QString &url)
{
    // GitHub release URL: .../releases/download/<tag>/<file.zip>
    QRegularExpression re("/releases/download/([^/]+)/");
    auto m = re.match(url);
    if (m.hasMatch()) return m.captured(1);
    return {};
}

void Updater::fetchLatest()
{
    if (m_latestReply) return;
    QNetworkRequest req(QUrl("https://api.github.com/repos/Flowseal/zapret-discord-youtube/releases/latest"));
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);

    m_latestReply = m_nam->get(req);
    connect(m_latestReply, &QNetworkReply::finished, this, &Updater::onLatestReply);
}

void Updater::onLatestReply()
{
    auto *reply = m_latestReply;
    m_latestReply = nullptr;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit releasesError("Проверка обновлений: " + reply->errorString());
        return;
    }

    const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
    const QString tag = obj.value("tag_name").toString();
    const auto assets = obj.value("assets").toArray();
    QString zipUrl;
    for (const auto &a : assets) {
        if (a.toObject().value("name").toString().endsWith(".zip", Qt::CaseInsensitive)) {
            zipUrl = a.toObject().value("browser_download_url").toString();
            break;
        }
    }
    if (tag.isEmpty() || zipUrl.isEmpty()) {
        emit releasesError("В последнем релизе Flowseal не найден ZIP-архив");
        return;
    }
    emit latestReady(tag, zipUrl);
}

void Updater::installRelease(const QString &assetUrl, const QString &targetDir)
{
    if (isInstalling()) return;
    if (targetDir.isEmpty()) {
        emit installFinished(false, "Не указана папка zapret");
        return;
    }

    m_targetDir = QDir(targetDir).absolutePath();
    m_currentTag = tagFromUrl(assetUrl);

    emit installLog("Скачивание: " + assetUrl);

    QNetworkRequest req((QUrl(assetUrl)));
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(120000);

    m_currentReply = m_nam->get(req);
    connect(m_currentReply, &QNetworkReply::downloadProgress,
            this, &Updater::onDownloadProgress);
    connect(m_currentReply, &QNetworkReply::finished,
            this, &Updater::onDownloadFinished);
}

void Updater::onDownloadProgress(qint64 r, qint64 t)
{
    emit downloadProgress(r, t);
}

void Updater::onDownloadFinished()
{
    if (!m_currentReply) return;
    QNetworkReply *reply = m_currentReply;
    m_currentReply = nullptr;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit installFinished(false, "Ошибка скачивания: " + reply->errorString());
        return;
    }

    QTemporaryDir temp(QDir::temp().filePath("ZapretGUI-XXXXXX"));
    if (!temp.isValid()) {
        emit installFinished(false, "Не удалось создать временную папку");
        return;
    }

    const QString tmpZipPath = temp.filePath("release.zip");
    if (!writeFile(tmpZipPath, reply->readAll())) {
        emit installFinished(false, "Не удалось записать скачанный архив");
        return;
    }
    const QString unpackDir = temp.filePath("unpacked");
    if (!extractZip(tmpZipPath, unpackDir)) {
        emit installFinished(false, "Не удалось распаковать архив");
        return;
    }

    QDir source(unpackDir);
    if (installedEngine(source) == Engine::None) {
        const auto dirs = source.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (dirs.size() == 1) source = QDir(dirs.first().absoluteFilePath());
    }
    const Engine incoming = installedEngine(source);
    if (incoming == Engine::None || incoming == Engine::Mixed
        || !QFileInfo(source.filePath("general.bat")).isFile()
        || !QFileInfo(source.filePath("service.bat")).isFile()
        || (incoming == Engine::Winws2 && !QFileInfo(source.filePath("lua/zapret-lib.lua")).isFile())) {
        emit installFinished(false, "В архиве отсутствуют необходимые файлы релиза Flowseal");
        return;
    }

    const QDir previous(m_targetDir);
    const Engine existing = installedEngine(previous);
    const QStringList userLists{
        "lists/list-general-user.txt",
        "lists/list-exclude-user.txt",
        "lists/ipset-exclude-user.txt"
    };
    QDir destination = previous;
    std::optional<QTemporaryDir> separateInstall;
    if (existing != Engine::None && existing != incoming) {
        const QFileInfo previousDir(previous.absolutePath());
        const QString prefix = incoming == Engine::Winws2 ? "zapret2" : "zapret1";
        separateInstall.emplace(previousDir.dir().filePath(prefix + "-XXXXXX"));
        if (!separateInstall->isValid()) {
            emit installFinished(false, "Не удалось создать соседнюю папку для установки");
            return;
        }
        destination = QDir(separateInstall->path());
        for (const auto &rel : userLists) {
            const QString from = previous.filePath(rel);
            if (!QFileInfo::exists(from)) continue;
            const QString to = destination.filePath(rel);
            if (!QDir().mkpath(QFileInfo(to).absolutePath()) || !copyFile(from, to)) {
                emit installFinished(false, "Не удалось перенести пользовательский список: " + rel);
                return;
            }
        }
    }

    auto copyRecursive = [&](const QString &relativeDir, auto &&self) -> bool {
        QDir srcDir(source.filePath(relativeDir));
        if (!destination.mkpath(relativeDir)) return false;
        for (const auto &fi : srcDir.entryInfoList(QDir::Files | QDir::Hidden | QDir::NoSymLinks)) {
            const QString rel = source.relativeFilePath(fi.absoluteFilePath());
            const QString destPath = destination.filePath(rel);
            if (userLists.contains(rel, Qt::CaseInsensitive) && QFileInfo::exists(destPath))
                continue;
            if (!copyFile(fi.absoluteFilePath(), destPath)) {
                emit installLog("Не удалось скопировать: " + rel);
                return false;
            }
        }
        for (const auto &fi : srcDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot
                                                  | QDir::NoSymLinks)) {
            if (!self(source.relativeFilePath(fi.absoluteFilePath()), self))
                return false;
        }
        return true;
    };

    emit installLog("Установка в " + destination.absolutePath());
    if (!copyRecursive(".", copyRecursive)) {
        emit installFinished(false, "Ошибка копирования файлов");
        return;
    }

    if (!m_currentTag.isEmpty()
        && !writeFile(destination.filePath("version.txt"), m_currentTag.toUtf8())) {
        emit installFinished(false, "Не удалось записать версию установленного релиза");
        return;
    }

    QString message = "Установлена версия " + m_currentTag;
    if (separateInstall) {
        separateInstall->setAutoRemove(false);
        message += "\n\nНовая папка: " + QDir::toNativeSeparators(destination.absolutePath());
    }
    emit installFinished(true, message, destination.absolutePath());
}

bool Updater::extractZip(const QString &zipPath, const QString &destDir)
{
    if (!QDir().mkpath(destDir)) return false;
    QProcess p;
#ifdef Q_OS_WIN
    p.setProgram(QDir(qEnvironmentVariable("SystemRoot")).filePath("System32/tar.exe"));
    p.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#else
    p.setProgram("tar");
#endif
    p.setArguments({"-xf", zipPath, "-C", destDir});
    p.start();
    if (!p.waitForStarted(3000)) {
        emit installLog("Не удалось запустить tar: " + p.errorString());
        return false;
    }
    if (!p.waitForFinished(60000)) {
        p.kill();
        p.waitForFinished();
        emit installLog("Истекло время распаковки архива");
        return false;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        emit installLog("Ошибка tar: " + QString::fromLocal8Bit(p.readAllStandardError()));
        return false;
    }
    return true;
}
