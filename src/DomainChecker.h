#pragma once

#include <QObject>
#include <QString>
#include <QHash>

class QNetworkAccessManager;
class QNetworkReply;

// Проверяет доступность HTTPS-доменов через QNetworkAccessManager.
// Считаем домен "ok", если получили любой HTTP-ответ (TLS-handshake прошёл),
// даже 4xx/5xx. Это надёжнее, чем проверять конкретный код ответа,
// поскольку нас интересует факт обхода DPI, а не наличие контента.
class DomainChecker : public QObject
{
    Q_OBJECT
public:
    enum class Status { Unknown, Checking, Ok, Blocked };

    explicit DomainChecker(QObject *parent = nullptr);

    void setTimeout(int ms) { m_timeoutMs = ms; }

    // Запустить проверку одного или всех доменов
    void checkDomain(const QString &domain);
    void checkAll(const QStringList &domains);

    // Отменить все запущенные проверки (нужно при остановке автоподбора,
    // чтобы зависшие reply не доехали до уже-удалённого получателя сигналов).
    void abortAll();

signals:
    void statusChanged(const QString &domain, DomainChecker::Status status, int latencyMs);

private slots:
    void onReplyFinished(QNetworkReply *reply);

private:
    QNetworkAccessManager *m_nam;
    int m_timeoutMs = 8000;

    // Чтобы знать, какому домену принадлежит ответ, и засечь время
    QHash<QNetworkReply*, QString> m_pendingDomain;
    QHash<QNetworkReply*, qint64> m_pendingStart;
};

Q_DECLARE_METATYPE(DomainChecker::Status)
