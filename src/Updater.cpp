#include "Updater.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcess>
#include <QUrl>
#include <QDateTime>
#include <QRegularExpression>
#include <QHash>

Updater::Updater(QObject *parent)
    : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
}

QString Updater::detectLocalVersion(const QString &targetDir)
{
    QFile f(QDir(targetDir).filePath("version.txt"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

void Updater::writeLocalVersion(const QString &targetDir, const QString &version)
{
    QDir().mkpath(targetDir);
    QFile f(QDir(targetDir).filePath("version.txt"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        f.write(version.toUtf8());
}

QString Updater::tagFromUrl(const QString &url)
{
    // GitHub release URL: .../releases/download/<tag>/<file.zip>
    QRegularExpression re("/releases/download/([^/]+)/");
    auto m = re.match(url);
    if (m.hasMatch()) return m.captured(1);
    return {};
}

void Updater::fetchReleases()
{
    QNetworkRequest req(QUrl("https://api.github.com/repos/Flowseal/zapret-discord-youtube/releases"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "ZapretGUI/0.3");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);

    auto *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, &Updater::onReleasesReply);
}

void Updater::fetchLatest()
{
    QNetworkRequest req(QUrl("https://api.github.com/repos/Flowseal/zapret-discord-youtube/releases/latest"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "ZapretGUI/0.3");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);

    auto *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, &Updater::onLatestReply);
}

void Updater::onReleasesReply()
{
    auto *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit releasesError("Не удалось получить список релизов: " + reply->errorString());
        return;
    }

    auto doc = QJsonDocument::fromJson(reply->readAll());
    if (!doc.isArray()) {
        emit releasesError("GitHub API вернул не-массив (возможно, лимит запросов)");
        return;
    }

    QStringList result;
    const auto arr = doc.array();
    for (int i = 0; i < arr.size() && result.size() < 10; ++i) {
        const auto rel = arr[i].toObject();
        const QString tag = rel.value("tag_name").toString();
        const auto assets = rel.value("assets").toArray();
        QString zipUrl;
        for (const auto &a : assets) {
            const QString name = a.toObject().value("name").toString();
            if (name.endsWith(".zip", Qt::CaseInsensitive)) {
                zipUrl = a.toObject().value("browser_download_url").toString();
                break;
            }
        }
        if (!tag.isEmpty() && !zipUrl.isEmpty())
            result << QString("%1|%2").arg(tag, zipUrl);
    }

    if (result.isEmpty()) {
        emit releasesError("В релизах не найдено .zip-ассетов");
        return;
    }
    emit releasesReady(result);
}

void Updater::onLatestReply()
{
    auto *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit releasesError("Проверка обновлений: " + reply->errorString());
        return;
    }

    auto doc = QJsonDocument::fromJson(reply->readAll());
    if (!doc.isObject()) return;

    const auto obj = doc.object();
    const QString tag = obj.value("tag_name").toString();
    const auto assets = obj.value("assets").toArray();
    QString zipUrl;
    for (const auto &a : assets) {
        if (a.toObject().value("name").toString().endsWith(".zip", Qt::CaseInsensitive)) {
            zipUrl = a.toObject().value("browser_download_url").toString();
            break;
        }
    }
    if (!tag.isEmpty() && !zipUrl.isEmpty())
        emit latestReady(tag, zipUrl);
}

void Updater::installRelease(const QString &assetUrl, const QString &targetDir, Mode mode)
{
    m_targetDir = targetDir;
    m_mode = mode;
    m_currentTag = tagFromUrl(assetUrl);

    QDir().mkpath(targetDir);
    emit installLog("Скачивание: " + assetUrl);

    QNetworkRequest req((QUrl(assetUrl)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "ZapretGUI/0.3");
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

    const QString tmpZipPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QString("zapret-update-%1.zip")
            .arg(QDateTime::currentMSecsSinceEpoch()));
    {
        QFile out(tmpZipPath);
        if (!out.open(QIODevice::WriteOnly)) {
            emit installFinished(false, "Не удалось создать временный файл: " + tmpZipPath);
            return;
        }
        out.write(reply->readAll());
    }
    emit installLog("Скачано: " + tmpZipPath);

    QStringList preserve = preserveList(m_mode);
    QHash<QString, QByteArray> backup;
    for (const QString &rel : preserve) {
        QFile f(QDir(m_targetDir).filePath(rel));
        if (f.exists() && f.open(QIODevice::ReadOnly)) {
            backup[rel] = f.readAll();
            emit installLog("Бэкап: " + rel);
        }
    }

    const QString unpackDir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QString("zapret-unpack-%1")
            .arg(QDateTime::currentMSecsSinceEpoch()));
    QDir().mkpath(unpackDir);

    if (!extractZip(tmpZipPath, unpackDir)) {
        emit installFinished(false, "Не удалось распаковать архив");
        return;
    }

    QDir src(unpackDir);
    auto entries = src.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    QString rootSrc = unpackDir;
    if (entries.size() == 1 && entries[0].isDir())
        rootSrc = entries[0].absoluteFilePath();

    auto copyRecursive = [&](const QString &from, const QString &to, auto &&self) -> bool {
        QDir srcDir(from);
        if (!srcDir.exists()) return false;
        QDir().mkpath(to);
        for (const auto &fi : srcDir.entryInfoList(QDir::Files | QDir::Hidden)) {
            if (m_mode == Mode::BinOnly && fi.fileName().endsWith(".bat", Qt::CaseInsensitive))
                continue;
            const QString destPath = QDir(to).filePath(fi.fileName());
            QFile::remove(destPath);
            if (!QFile::copy(fi.absoluteFilePath(), destPath)) {
                emit installLog("! не удалось скопировать: " + fi.fileName());
                return false;
            }
        }
        for (const auto &fi : srcDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString destSub = QDir(to).filePath(fi.fileName());
            if (!self(fi.absoluteFilePath(), destSub, self))
                return false;
        }
        return true;
    };

    emit installLog("Установка в " + m_targetDir);
    if (!copyRecursive(rootSrc, m_targetDir, copyRecursive)) {
        emit installFinished(false, "Ошибка копирования файлов");
        return;
    }

    for (auto it = backup.begin(); it != backup.end(); ++it) {
        QFile f(QDir(m_targetDir).filePath(it.key()));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(it.value());
            emit installLog("Восстановлено: " + it.key());
        }
    }

    // Записываем version.txt — теперь detectLocalVersion будет возвращать корректное
    if (!m_currentTag.isEmpty())
        writeLocalVersion(m_targetDir, m_currentTag);

    QFile::remove(tmpZipPath);
    QDir(unpackDir).removeRecursively();

    emit installFinished(true, "Готово. Установлена версия " + m_currentTag);
}

bool Updater::extractZip(const QString &zipPath, const QString &destDir)
{
    QProcess p;
    p.setProgram("powershell.exe");
    p.setArguments({
        "-NoProfile", "-NonInteractive",
        "-Command",
        QString("Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force")
            .arg(zipPath, destDir)
    });
    p.start();
    if (!p.waitForFinished(60000)) {
        emit installLog("Expand-Archive завис");
        p.kill();
        return false;
    }
    if (p.exitCode() != 0) {
        emit installLog("Expand-Archive ошибка: " + QString::fromLocal8Bit(p.readAllStandardError()));
        return false;
    }
    return true;
}

QStringList Updater::preserveList(Mode mode)
{
    QStringList list = {
        "lists/list-general-user.txt",
        "lists/list-exclude-user.txt",
        "lists/ipset-exclude-user.txt"
    };
    Q_UNUSED(mode);
    return list;
}
