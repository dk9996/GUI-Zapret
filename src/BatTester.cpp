#include "BatTester.h"
#include "BatController.h"
#include "DomainChecker.h"
#include "DebugLog.h"
#include <QTimer>

BatTester::BatTester(BatController *bat, QObject *parent)
    : QObject(parent), m_bat(bat)
{
    DLOG("BatTester: ctor, bat=" << (void*)bat);
    m_checker = new DomainChecker(this);
    connect(m_checker, &DomainChecker::statusChanged,
            this, [this](const QString &d, DomainChecker::Status st, int) {
        DLOG("BatTester: statusChanged d=" << d << " st=" << (int)st << " running=" << m_running);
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

void BatTester::start(const QStringList &batNames, const QStringList &domains,
                      int warmupSec)
{
    DLOG("BatTester::start bats=" << batNames.size() << " domains=" << domains.size());
    if (m_running) return;
    if (batNames.isEmpty() || domains.isEmpty()) {
        emit log("Нет bat-файлов или доменов для проверки");
        emit finished({});
        return;
    }

    m_bats = batNames;
    m_domains = domains;
    m_warmupSec = warmupSec;
    m_currentIndex = 0;
    m_bestBat.clear();
    m_bestSuccess = -1;
    m_running = true;

    runNext();
}

void BatTester::stop()
{
    DLOG("BatTester::stop");
    if (!m_running) return;
    m_running = false;
    m_checker->abortAll();
    m_bat->stop();
    emit log("Перебор остановлен");
    emit finished(m_bestBat);
}

void BatTester::runNext()
{
    DLOG("BatTester::runNext idx=" << m_currentIndex << "/" << m_bats.size() << " running=" << m_running);
    if (!m_running) return;

    if (m_currentIndex >= m_bats.size()) {
        DLOG("BatTester::runNext: ALL DONE, best=" << m_bestBat);
        m_running = false;
        m_checker->abortAll();
        m_bat->stop();
        const QString bestCopy = m_bestBat;
        const int bestNum = m_bestSuccess > 0 ? m_bestSuccess : 0;
        const int total = m_domains.size();
        emit log(QString("Готово. Лучший: %1 (%2/%3)")
                 .arg(bestCopy.isEmpty() ? "—" : bestCopy)
                 .arg(bestNum)
                 .arg(total));
        DLOG("BatTester::runNext: emitting finished via singleShot");
        QTimer::singleShot(0, this, [this, bestCopy]() {
            DLOG("BatTester: emit finished, bestCopy=" << bestCopy);
            emit finished(bestCopy);
            DLOG("BatTester: emit finished DONE");
        });
        return;
    }

    const QString batName = m_bats[m_currentIndex];
    DLOG("BatTester::runNext: starting " << batName);
    emit progress(m_currentIndex + 1, m_bats.size(), batName);
    emit log(QString("[%1/%2] %3").arg(m_currentIndex + 1)
             .arg(m_bats.size()).arg(batName));

    m_bat->stop();
    if (!m_bat->start(batName)) {
        emit log("  не удалось запустить — пропуск");
        m_currentIndex++;
        QTimer::singleShot(500, this, &BatTester::runNext);
        return;
    }

    QTimer::singleShot(m_warmupSec * 1000, this, &BatTester::onWarmupDone);
}

void BatTester::onWarmupDone()
{
    DLOG("BatTester::onWarmupDone running=" << m_running << " batRunning=" << (m_bat ? m_bat->isRunning() : -1));
    if (!m_running) return;

    if (!m_bat->isRunning()) {
        emit log("  winws ещё не виден, жду ещё 5 сек...");
        QTimer::singleShot(5000, this, [this]() {
            DLOG("BatTester::onWarmupDone +5s: running=" << m_running << " batRunning=" << (m_bat ? m_bat->isRunning() : -1));
            if (!m_running) return;
            if (!m_bat->isRunning()) {
                emit log("  winws так и не запустился — пропуск");
                m_currentIndex++;
                QTimer::singleShot(500, this, &BatTester::runNext);
                return;
            }
            m_currentSuccess = 0;
            m_pendingChecks = m_domains.size();
            DLOG("BatTester: starting checkAll, n=" << m_domains.size());
            m_checker->checkAll(m_domains);
        });
        return;
    }

    m_currentSuccess = 0;
    m_pendingChecks = m_domains.size();
    DLOG("BatTester: starting checkAll, n=" << m_domains.size());
    m_checker->checkAll(m_domains);
}

void BatTester::onCheckDone()
{
    DLOG("BatTester::onCheckDone idx=" << m_currentIndex << " success=" << m_currentSuccess);
    if (!m_running) return;

    const QString batName = m_bats[m_currentIndex];
    emit result(batName, m_currentSuccess, m_domains.size());
    emit log(QString("  -> %1/%2").arg(m_currentSuccess).arg(m_domains.size()));

    if (m_currentSuccess > m_bestSuccess) {
        m_bestSuccess = m_currentSuccess;
        m_bestBat = batName;
    }

    m_currentIndex++;
    QTimer::singleShot(1500, this, &BatTester::runNext);
}
