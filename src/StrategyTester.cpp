#include "StrategyTester.h"
#include "WinwsController.h"
#include "DomainChecker.h"
#include <QTimer>

StrategyTester::StrategyTester(WinwsController *winws, QObject *parent)
    : QObject(parent), m_winws(winws)
{
    m_checker = new DomainChecker(this);
    connect(m_checker, &DomainChecker::statusChanged,
            this, [this](const QString &, DomainChecker::Status st, int) {
        if (!m_running) return;
        if (st == DomainChecker::Status::Ok)
            m_currentSuccess++;
        if (st != DomainChecker::Status::Checking) {
            m_pendingChecks--;
            if (m_pendingChecks <= 0)
                onCheckDone();
        }
    });
}

void StrategyTester::start(const QStringList &strategies, const QStringList &domains)
{
    if (m_running) return;
    if (strategies.isEmpty() || domains.isEmpty()) {
        emit log("Нет стратегий или доменов для проверки");
        emit finished(QString());
        return;
    }

    m_strategies = strategies;
    m_domains = domains;
    m_currentIndex = 0;
    m_bestStrategy.clear();
    m_bestSuccess = -1;
    m_running = true;

    runNext();
}

void StrategyTester::stop()
{
    if (!m_running) return;
    m_running = false;
    m_winws->stop();
    emit log("Перебор остановлен пользователем");
    emit finished(m_bestStrategy);
}

void StrategyTester::runNext()
{
    if (!m_running) return;

    if (m_currentIndex >= m_strategies.size()) {
        m_running = false;
        m_winws->stop();
        emit log(QString("Готово. Лучшая стратегия: %1 (%2/%3)")
                 .arg(m_bestStrategy.isEmpty() ? "—" : m_bestStrategy)
                 .arg(m_bestSuccess > 0 ? m_bestSuccess : 0)
                 .arg(m_domains.size()));
        emit finished(m_bestStrategy);
        return;
    }

    const QString strategy = m_strategies[m_currentIndex];
    emit progress(m_currentIndex + 1, m_strategies.size(), strategy);
    emit log(QString("[%1/%2] %3").arg(m_currentIndex + 1)
             .arg(m_strategies.size()).arg(strategy));

    m_winws->stop();
    if (!m_winws->start(strategy)) {
        emit log("Не удалось запустить — пропуск");
        m_currentIndex++;
        QTimer::singleShot(500, this, &StrategyTester::runNext);
        return;
    }

    // Дать winws прогреться (драйверу и фильтрам нужно время)
    QTimer::singleShot(2000, this, &StrategyTester::onWarmupDone);
}

void StrategyTester::onWarmupDone()
{
    if (!m_running) return;

    m_currentSuccess = 0;
    m_pendingChecks = m_domains.size();
    m_checker->checkAll(m_domains);
}

void StrategyTester::onCheckDone()
{
    const QString strategy = m_strategies[m_currentIndex];
    emit strategyResult(strategy, m_currentSuccess, m_domains.size());
    emit log(QString("  -> %1/%2").arg(m_currentSuccess).arg(m_domains.size()));

    if (m_currentSuccess > m_bestSuccess) {
        m_bestSuccess = m_currentSuccess;
        m_bestStrategy = strategy;
    }

    m_currentIndex++;
    // Между стратегиями — пауза, чтобы WinDivert успел освободить драйвер
    QTimer::singleShot(1500, this, &StrategyTester::runNext);
}
