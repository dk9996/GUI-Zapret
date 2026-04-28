#pragma once

#include <QObject>
#include <QString>

class QLocalServer;

// Гарантирует единственный экземпляр приложения.
// Использует именованный QLocalSocket (на Windows — named pipe).
// Если другой экземпляр уже запущен — отправит ему сообщение
// "show" и tryAcquire() вернёт false. Тогда новый экземпляр
// должен сразу завершиться.
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(const QString &key, QObject *parent = nullptr);

    // true  — мы единственные, можно работать дальше
    // false — другой экземпляр получил наш сигнал, надо выйти
    bool tryAcquire();

signals:
    // Эмиттится в существующем (первом) экземпляре,
    // когда второй пытался запуститься.
    void showRequested();

private slots:
    void onNewConnection();

private:
    QString m_key;
    QLocalServer *m_server = nullptr;
};
