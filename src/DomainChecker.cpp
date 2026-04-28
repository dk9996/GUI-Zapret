#include "DomainChecker.h"
#include "DebugLog.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QDateTime>
#include <QTimer>
#include <QPointer>

DomainChecker::DomainChecker(QObject *parent)
    : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
    connect(m_nam, &QNetworkAccessManager::finished,
            this, &DomainChecker::onReplyFinished);
}

void DomainChecker::checkDomain(const QString &domain)
{
    DLOG("DomainChecker::checkDomain " << domain);
    QUrl url(QString("https://%1/").arg(domain));
    QNetworkRequest req(url);
    req.setTransferTimeout(m_timeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("User-Agent", "Mozilla/5.0 ZapretGUI/0.1");

    emit statusChanged(domain, Status::Checking, 0);

    QNetworkReply *reply = m_nam->get(req);
    m_pendingDomain[reply] = domain;
    m_pendingStart[reply] = QDateTime::currentMSecsSinceEpoch();

    QPointer<QNetworkReply> safeReply(reply);
    QTimer::singleShot(m_timeoutMs + 1000, this, [safeReply]() {
        if (safeReply && safeReply->isRunning())
            safeReply->abort();
    });
}

void DomainChecker::checkAll(const QStringList &domains)
{
    DLOG("DomainChecker::checkAll n=" << domains.size());
    for (const QString &d : domains)
        checkDomain(d);
}

void DomainChecker::abortAll()
{
    DLOG("DomainChecker::abortAll pending=" << m_pendingDomain.size());
    const auto replies = m_pendingDomain.keys();
    for (auto *r : replies) {
        if (r) r->abort();
    }
    m_pendingDomain.clear();
    m_pendingStart.clear();
}

void DomainChecker::onReplyFinished(QNetworkReply *reply)
{
    if (!reply) return;

    const QString domain = m_pendingDomain.take(reply);
    const qint64 startMs = m_pendingStart.take(reply);
    const int latency = int(QDateTime::currentMSecsSinceEpoch() - startMs);

    DLOG("DomainChecker::onReplyFinished domain=" << domain << " err=" << reply->error());

    Status st = Status::Blocked;
    QVariant code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (code.isValid() && code.toInt() > 0)
        st = Status::Ok;

    if (!domain.isEmpty())
        emit statusChanged(domain, st, latency);

    reply->deleteLater();
}
