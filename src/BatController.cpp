#include "BatController.h"
#include "DebugLog.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>
#include <QStringDecoder>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

// Скрывает все top-level окна, принадлежащие процессам с указанным
// именем образа (winws.exe). Bat-файлы Flowseal иногда запускают winws
// без /min, и на экране мелькает консольное окно.
#ifdef Q_OS_WIN
namespace {
struct HideCtx {
    QString targetExe; // в нижнем регистре
};

BOOL CALLBACK hideWindowProc(HWND hwnd, LPARAM lParam)
{
    auto *ctx = reinterpret_cast<HideCtx*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return TRUE;

    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return TRUE;

    wchar_t path[MAX_PATH] = {0};
    DWORD sz = MAX_PATH;
    if (QueryFullProcessImageNameW(h, 0, path, &sz)) {
        QString p = QString::fromWCharArray(path).toLower();
        if (p.endsWith("\\" + ctx->targetExe))
            ShowWindow(hwnd, SW_HIDE);
    }
    CloseHandle(h);
    return TRUE;
}

void hideAllWindowsOf(const QString &exeName)
{
    HideCtx ctx{ exeName.toLower() };
    EnumWindows(hideWindowProc, reinterpret_cast<LPARAM>(&ctx));
}
} // namespace
#endif

BatController::BatController(QObject *parent)
    : QObject(parent)
{
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(1500);
    connect(m_pollTimer, &QTimer::timeout, this, &BatController::poll);
    m_pollTimer->start();
}

BatController::~BatController() = default;

void BatController::setZapretDir(const QString &dir)
{
    m_zapretDir = dir;
}

QFileInfoList BatController::listBatFiles(const QStringList &patterns) const
{
    if (m_zapretDir.isEmpty()) return {};
    QDir d(m_zapretDir);
    if (!d.exists()) return {};
    return d.entryInfoList(patterns, QDir::Files | QDir::NoSymLinks, QDir::Name);
}

bool BatController::isRunning() const
{
    return m_lastRunning;
}

bool BatController::start(const QString &batName)
{
    DLOG("BatController::start " << batName);

    if (m_zapretDir.isEmpty()) {
        emit log("Не указана папка zapret");
        return false;
    }

    QFileInfo fi(QDir(m_zapretDir).filePath(batName));
    if (!fi.exists()) {
        emit log("Не найден .bat: " + fi.absoluteFilePath());
        return false;
    }

    // Сохраняем имя ПЕРЕД запуском, чтобы UI сразу мог его показать.
    if (m_lastBatName != batName) {
        m_lastBatName = batName;
        emit lastBatChanged(batName);
    }

    // Сначала гасим старый winws и старый bat-процесс, если есть.
    if (m_batProc) {
        m_batProc->kill();
        m_batProc->waitForFinished(2000);
        m_batProc->deleteLater();
        m_batProc = nullptr;
    }
    killAllWinws();

    // Запуск через cmd. setNativeArguments — иначе пути со скобками
    // и пробелами ломаются. Формат: cmd /s /c ""путь.bat""
    auto *p = new QProcess(this);
    p->setProgram("cmd.exe");
    p->setWorkingDirectory(m_zapretDir);

    const QString native = QString("/s /c \"\"%1\"\"")
        .arg(QDir::toNativeSeparators(fi.absoluteFilePath()));
    p->setNativeArguments(native);

#ifdef Q_OS_WIN
    p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
        args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
        args->startupInfo->wShowWindow = SW_HIDE;
    });
#endif

    connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() {
        QByteArray raw = p->readAllStandardOutput();
        QStringDecoder dec("IBM866");
        QString s = dec.isValid() ? dec.decode(raw) : QString::fromLocal8Bit(raw);
        for (const auto &l : s.split('\n', Qt::SkipEmptyParts))
            emit log(l.trimmed());
    });
    connect(p, &QProcess::readyReadStandardError, this, [this, p]() {
        QByteArray raw = p->readAllStandardError();
        QStringDecoder dec("IBM866");
        QString s = dec.isValid() ? dec.decode(raw) : QString::fromLocal8Bit(raw);
        for (const auto &l : s.split('\n', Qt::SkipEmptyParts))
            emit log(l.trimmed());
    });

    p->start();
    if (!p->waitForStarted(3000)) {
        emit log("Не удалось запустить cmd: " + p->errorString());
        p->deleteLater();
        return false;
    }
    m_batProc = p;

#ifdef Q_OS_WIN
    // Прячем окна winws с задержкой — даём ему успеть появиться.
    QTimer::singleShot(1000, this, []() { hideAllWindowsOf("winws.exe"); });
    QTimer::singleShot(3000, this, []() { hideAllWindowsOf("winws.exe"); });
#endif

    emit log("Запуск: " + batName);
    return true;
}

void BatController::stop()
{
    DLOG("BatController::stop");

    if (m_batProc) {
        m_batProc->kill();
        m_batProc->waitForFinished(2000);
        m_batProc->deleteLater();
        m_batProc = nullptr;
    }
    if (killAllWinws())
        emit log("Все процессы winws.exe остановлены");

    if (!m_lastBatName.isEmpty()) {
        m_lastBatName.clear();
        emit lastBatChanged(QString());
    }
}

void BatController::poll()
{
    bool nowRunning = countWinwsProcesses() > 0;
    if (nowRunning != m_lastRunning) {
        m_lastRunning = nowRunning;
        emit runningChanged(nowRunning);
        if (!nowRunning && !m_lastBatName.isEmpty()) {
            m_lastBatName.clear();
            emit lastBatChanged(QString());
        }
    }
#ifdef Q_OS_WIN
    // Постоянно перепрятываем — некоторые bat перезапускают winws в цикле.
    if (nowRunning) hideAllWindowsOf("winws.exe");
#endif
}

int BatController::countWinwsProcesses()
{
#ifdef Q_OS_WIN
    QProcess p;
    p.setProgram("tasklist.exe");
    p.setArguments({"/FI", "IMAGENAME eq winws.exe", "/NH", "/FO", "CSV"});
    p.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
        args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
        args->startupInfo->wShowWindow = SW_HIDE;
    });
    p.start();
    if (!p.waitForFinished(3000)) {
        p.kill();
        return 0;
    }
    QByteArray raw = p.readAllStandardOutput();
    QStringDecoder dec("IBM866");
    QString out = dec.isValid() ? dec.decode(raw) : QString::fromLocal8Bit(raw);
    int count = 0;
    for (const auto &line : out.split('\n', Qt::SkipEmptyParts))
        if (line.contains("winws.exe", Qt::CaseInsensitive)) count++;
    return count;
#else
    return 0;
#endif
}

bool BatController::killAllWinws()
{
#ifdef Q_OS_WIN
    if (countWinwsProcesses() == 0) return false;
    QProcess p;
    p.setProgram("taskkill.exe");
    p.setArguments({"/F", "/IM", "winws.exe", "/T"});
    p.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
        args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
        args->startupInfo->wShowWindow = SW_HIDE;
    });
    p.start();
    p.waitForFinished(3000);
    return true;
#else
    return false;
#endif
}
