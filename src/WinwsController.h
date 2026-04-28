#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

// Запускает и останавливает winws.exe. Базовые фильтры (--wf-tcp/--wf-udp,
// fake-tls и fake-quic) добавляются автоматически — пользователь задаёт
// только "стратегию" (--dpi-desync=... и сопутствующие флаги).
class WinwsController : public QObject
{
    Q_OBJECT
public:
    explicit WinwsController(QObject *parent = nullptr);
    ~WinwsController();

    void setWinwsPath(const QString &path);
    void setBinDir(const QString &dir);

    bool isRunning() const;

    // Запуск с заданной "стратегией" (строка аргументов nfqws/winws).
    // Базовые --wf-* и fake-bin добавятся сами.
    bool start(const QString &strategyArgs);
    void stop();

signals:
    void started();
    void stopped(int exitCode);
    void logLine(const QString &line);
    void errorOccurred(const QString &message);

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onErrorOccurred(QProcess::ProcessError err);

private:
    QString m_winwsPath;
    QString m_binDir;
    QProcess *m_proc = nullptr;

    QStringList buildBaseArgs() const;
};
