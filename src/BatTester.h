#pragma once

#include <QObject>
#include <QStringList>

class BatController;
class DomainChecker;

// Перебирает .bat-файлы: для каждого запускает, ждёт прогрева,
// проверяет домены, считает успешные. Возвращает имя лучшего.
class BatTester : public QObject
{
    Q_OBJECT
public:
    BatTester(BatController *bat, QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

    void start(const QStringList &batNames, const QStringList &domains,
               int warmupSec = 8);
    void stop();

signals:
    void progress(int current, int total, const QString &batName);
    void result(const QString &batName, int successCount, int total);
    void finished(const QString &bestBat);
    void log(const QString &line);

private:
    void runNext();
    void onWarmupDone();
    void onCheckDone();

    BatController *m_bat;
    DomainChecker *m_checker;

    QStringList m_bats;
    QStringList m_domains;
    int m_warmupSec = 4;
    int m_currentIndex = 0;
    bool m_running = false;

    int m_currentSuccess = 0;
    int m_pendingChecks = 0;

    QString m_bestBat;
    int m_bestSuccess = -1;
};
