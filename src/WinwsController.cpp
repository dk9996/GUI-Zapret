#include "WinwsController.h"
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>

WinwsController::WinwsController(QObject *parent)
    : QObject(parent)
{
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);

    connect(m_proc, &QProcess::readyReadStandardOutput,
            this, &WinwsController::onReadyReadStdout);
    connect(m_proc, &QProcess::readyReadStandardError,
            this, &WinwsController::onReadyReadStderr);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &WinwsController::onProcessFinished);
    connect(m_proc, &QProcess::errorOccurred,
            this, &WinwsController::onErrorOccurred);
}

WinwsController::~WinwsController()
{
    stop();
}

void WinwsController::setWinwsPath(const QString &path)
{
    m_winwsPath = path;
}

void WinwsController::setBinDir(const QString &dir)
{
    m_binDir = dir;
}

bool WinwsController::isRunning() const
{
    return m_proc->state() != QProcess::NotRunning;
}

QStringList WinwsController::buildBaseArgs() const
{
    QStringList args;
    args << "--wf-tcp=80,443"
         << "--wf-udp=443,50000-65535";

    QDir bin(m_binDir);
    QString tls = bin.filePath("tls_clienthello_www_google_com.bin");
    QString quic = bin.filePath("quic_initial_www_google_com.bin");

    if (QFileInfo::exists(tls))
        args << QString("--dpi-desync-fake-tls=%1").arg(tls);
    if (QFileInfo::exists(quic))
        args << QString("--dpi-desync-fake-quic=%1").arg(quic);

    return args;
}

bool WinwsController::start(const QString &strategyArgs)
{
    if (isRunning())
        stop();

    if (m_winwsPath.isEmpty() || !QFileInfo::exists(m_winwsPath)) {
        emit errorOccurred(QString("winws.exe не найден: %1").arg(m_winwsPath));
        return false;
    }

    QStringList args = buildBaseArgs();

    // Разбиваем строку стратегии на аргументы. Простой сплит по пробелам —
    // путей с пробелами в стратегиях обычно нет, но если будут, добавим
    // нормальный парсер позже.
    const QStringList strategyParts = strategyArgs.split(' ', Qt::SkipEmptyParts);
    args.append(strategyParts);

    m_proc->setProgram(m_winwsPath);
    m_proc->setArguments(args);
    m_proc->setWorkingDirectory(QFileInfo(m_winwsPath).absolutePath());
    m_proc->start();

    if (!m_proc->waitForStarted(3000)) {
        emit errorOccurred("Не удалось запустить winws.exe");
        return false;
    }

    emit started();
    emit logLine(QString("[start] %1 %2").arg(m_winwsPath, args.join(' ')));
    return true;
}

void WinwsController::stop()
{
    if (!isRunning())
        return;

    // Сначала мягко
    m_proc->terminate();
    if (!m_proc->waitForFinished(3000)) {
        m_proc->kill();
        m_proc->waitForFinished(2000);
    }
}

void WinwsController::onReadyReadStdout()
{
    const auto data = QString::fromLocal8Bit(m_proc->readAllStandardOutput());
    for (const auto &line : data.split('\n', Qt::SkipEmptyParts))
        emit logLine(line.trimmed());
}

void WinwsController::onReadyReadStderr()
{
    const auto data = QString::fromLocal8Bit(m_proc->readAllStandardError());
    for (const auto &line : data.split('\n', Qt::SkipEmptyParts))
        emit logLine("[err] " + line.trimmed());
}

void WinwsController::onProcessFinished(int exitCode, QProcess::ExitStatus)
{
    emit logLine(QString("[stop] exit code %1").arg(exitCode));
    emit stopped(exitCode);
}

void WinwsController::onErrorOccurred(QProcess::ProcessError err)
{
    emit errorOccurred(QString("Ошибка процесса: %1").arg(int(err)));
}
