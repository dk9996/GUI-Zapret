#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QFileInfoList>
#include <QPointer>

class QProcess;
class QTimer;

// Запускает .bat из сборки zapret через cmd.
// Bat-файл сам делает start /min winws.exe и завершается.
// Поэтому "запущено ли" определяется по наличию winws.exe в системе.
class BatController : public QObject
{
    Q_OBJECT
public:
    explicit BatController(QObject *parent = nullptr);
    ~BatController();

    void setZapretDir(const QString &dir);
    QFileInfoList listBatFiles(const QStringList &patterns) const;

    bool isRunning() const;

    // Имя последнего запущенного .bat (то, что было передано в start()).
    // Сбрасывается в stop().
    QString lastBatName() const { return m_lastBatName; }

    bool start(const QString &batName);
    void stop();

signals:
    void runningChanged(bool running);
    void lastBatChanged(const QString &name);
    void log(const QString &line);

private slots:
    void poll();

private:
    QString m_zapretDir;
    bool m_lastRunning = false;
    QTimer *m_pollTimer = nullptr;
    QPointer<QProcess> m_batProc;
    QString m_lastBatName;

    static int countWinwsProcesses();
    static bool killAllWinws();
};
