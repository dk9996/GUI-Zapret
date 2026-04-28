#include "SingleInstance.h"
#include <QLocalServer>
#include <QLocalSocket>

SingleInstance::SingleInstance(const QString &key, QObject *parent)
    : QObject(parent), m_key(key)
{
}

bool SingleInstance::tryAcquire()
{
    // Шаг 1: пробуем подключиться к существующему серверу.
    // Если подключение есть И на той стороне нам ответили — значит
    // другой экземпляр живой, шлём ему "show" и выходим.
    {
        QLocalSocket socket;
        socket.connectToServer(m_key);

        if (socket.waitForConnected(300)) {
            // Шлём "ping" и ждём "pong" от живого сервера.
            // Если ответа нет — это "зомби-пайп" от упавшего процесса;
            // тогда продолжаем как первый экземпляр.
            socket.write("ping");
            socket.flush();

            const bool gotPong = socket.waitForReadyRead(1500)
                && socket.readAll().contains("pong");

            if (gotPong) {
                // Действительно есть живой экземпляр — шлём ему команду показаться
                socket.write("show");
                socket.flush();
                socket.waitForBytesWritten(500);
                socket.disconnectFromServer();
                return false;
            }
            // Иначе — пайп есть, но никто не слушает (сервер мёртв).
            // Падаем дальше, поднимаем свой сервер.
            socket.abort();
        }
    }

    // Шаг 2: мы первый. Удаляем висячий пайп (если был),
    // поднимаем собственный сервер.
    QLocalServer::removeServer(m_key);

    m_server = new QLocalServer(this);
    connect(m_server, &QLocalServer::newConnection,
            this, &SingleInstance::onNewConnection);

    m_server->listen(m_key);
    // Если listen упал — всё равно работаем (просто без single-instance защиты)
    return true;
}

void SingleInstance::onNewConnection()
{
    while (auto *client = m_server->nextPendingConnection()) {
        connect(client, &QLocalSocket::readyRead, this, [this, client]() {
            const QByteArray data = client->readAll();

            if (data.contains("ping")) {
                // Это проба от другого экземпляра — отвечаем,
                // подтверждая что мы живы. Соединение НЕ закрываем —
                // дальше может прийти "show".
                client->write("pong");
                client->flush();
                return;
            }
            if (data.contains("show")) {
                emit showRequested();
                client->disconnectFromServer();
                return;
            }
        });
        connect(client, &QLocalSocket::disconnected,
                client, &QLocalSocket::deleteLater);
    }
}
