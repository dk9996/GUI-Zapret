#pragma once

#include <QObject>
#include <QStringList>

class WinwsController;
class DomainChecker;

// Перебирает стратегии: для каждой запускает winws, ждёт прогрева,
// проверяет домены, считает успехи. В конце сообщает лучшую.
class StrategyTester : public QObject
{
    Q_OBJECT
public:
    StrategyTester(WinwsController *winws, QObject *parent = nullptr);

    bool isRunning() const { return m_running; }

    void start(const QStringList &strategies, const QStringList &domains);
    void stop();

signals:
    void progress(int current, int total, const QString &strategy);
    void strategyResult(const QString &strategy, int successCount, int total);
    void finished(const QString &bestStrategy);
    void log(const QString &line);

private:
    void runNext();
    void onWarmupDone();
    void onCheckDone();

    WinwsController *m_winws;
    DomainChecker *m_checker;

    QStringList m_strategies;
    QStringList m_domains;
    int m_currentIndex = 0;
    bool m_running = false;

    // Результаты текущего прохода
    int m_currentSuccess = 0;
    int m_pendingChecks = 0;

    // Лидер
    QString m_bestStrategy;
    int m_bestSuccess = -1;
};
