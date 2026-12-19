#include "BatController.h"
#include "DebugLog.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QStringDecoder>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

#ifdef Q_OS_WIN
namespace {
bool isZapretExecutable(const QString &name)
{
    return name.compare("winws.exe", Qt::CaseInsensitive) == 0
        || name.compare("winws2.exe", Qt::CaseInsensitive) == 0;
}

bool isZapretProcess(HANDLE process)
{
    wchar_t path[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (!QueryFullProcessImageNameW(process, 0, path, &length)) return false;
    return isZapretExecutable(QString::fromWCharArray(path, length).section('\\', -1));
}

QList<DWORD> runningEnginePids()
{
    QList<DWORD> pids;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return pids;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL found = Process32FirstW(snapshot, &entry); found;
         found = Process32NextW(snapshot, &entry)) {
        if (isZapretExecutable(QString::fromWCharArray(entry.szExeFile)))
            pids.append(entry.th32ProcessID);
    }
    CloseHandle(snapshot);
    return pids;
}

void hideConsole(QProcess::CreateProcessArguments *args)
{
    args->flags |= CREATE_NO_WINDOW;
    args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
    args->startupInfo->wShowWindow = SW_HIDE;
}

BOOL CALLBACK hideWindowProc(HWND hwnd, LPARAM)
{
    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return TRUE;

    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return TRUE;

    if (isZapretProcess(h))
        ShowWindow(hwnd, SW_HIDE);
    CloseHandle(h);
    return TRUE;
}

void hideEngineWindows()
{
    EnumWindows(hideWindowProc, 0);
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
    if (!fi.isFile() || batName != fi.fileName()
        || fi.suffix().compare("bat", Qt::CaseInsensitive) != 0) {
        emit log("Не найден .bat: " + fi.absoluteFilePath());
        return false;
    }

    if (!stopProcesses()) return false;

#ifdef Q_OS_WIN
    auto *p = new QProcess(this);
    p->setProgram("cmd.exe");
    p->setWorkingDirectory(m_zapretDir);

    // cmd разбирает кавычки сам. Путь берём из окружения, чтобы сохранить
    // пробелы, скобки и процентные знаки в имени папки или файла.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("ZAPRETGUI_BATCH", QDir::toNativeSeparators(fi.absoluteFilePath()));
    p->setProcessEnvironment(env);
    p->setNativeArguments("/d /v:off /s /c \"\"%ZAPRETGUI_BATCH%\"\"");
    p->setCreateProcessArgumentsModifier(hideConsole);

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

    if (m_lastBatName != batName) {
        m_lastBatName = batName;
        emit lastBatChanged(batName);
    }

    QTimer::singleShot(1000, this, hideEngineWindows);
    QTimer::singleShot(3000, this, hideEngineWindows);

    emit log("Запуск: " + batName);
    return true;
#else
    return false;
#endif
}

bool BatController::stop()
{
    DLOG("BatController::stop");
    if (!stopProcesses()) return false;

    if (!m_lastBatName.isEmpty()) {
        m_lastBatName.clear();
        emit lastBatChanged(QString());
    }
    poll();
    return true;
}

void BatController::poll()
{
#ifdef Q_OS_WIN
    const bool nowRunning = !runningEnginePids().isEmpty();
#else
    const bool nowRunning = false;
#endif
    if (nowRunning != m_lastRunning) {
        m_lastRunning = nowRunning;
        emit runningChanged(nowRunning);
        if (!nowRunning && !m_lastBatName.isEmpty()) {
            m_lastBatName.clear();
            emit lastBatChanged(QString());
        }
    }
#ifdef Q_OS_WIN
    if (nowRunning) hideEngineWindows();
#endif
}

bool BatController::stopProcesses()
{
    if (m_batProc) {
        if (m_batProc->state() != QProcess::NotRunning) {
            m_batProc->kill();
            if (!m_batProc->waitForFinished(2000)) {
                emit log("Не удалось остановить cmd.exe");
                return false;
            }
        }
        m_batProc->deleteLater();
        m_batProc = nullptr;
    }

#ifdef Q_OS_WIN
    const auto pids = runningEnginePids();
    if (pids.isEmpty()) return true;

    for (DWORD pid : pids) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE
                                     | SYNCHRONIZE, FALSE, pid);
        if (!process) continue;
        if (isZapretProcess(process) && TerminateProcess(process, 0))
            WaitForSingleObject(process, 2000);
        CloseHandle(process);
    }
    if (!runningEnginePids().isEmpty()) {
        emit log("Не удалось остановить ядро zapret");
        return false;
    }
    emit log("Процессы ядра zapret остановлены");
#endif
    return true;
}
