#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

class Updater : public QObject
{
    Q_OBJECT
public:
    explicit Updater(QObject *parent = nullptr);

    void fetchLatest();

    void installRelease(const QString &assetUrl, const QString &targetDir);
    bool isInstalling() const { return m_currentReply != nullptr; }
    static bool isUpdateAvailable(const QString &installed, const QString &latest);

    // Учитывает установки GUI и вручную распакованные релизы Flowseal.
    static QString detectLocalVersion(const QString &targetDir);

signals:
    void latestReady(const QString &tag, const QString &url);
    void releasesError(const QString &message);

    void downloadProgress(qint64 received, qint64 total);
    void installLog(const QString &line);
    void installFinished(bool success, const QString &message, const QString &installedDir = {});

private slots:
    void onLatestReply();
    void onDownloadProgress(qint64 r, qint64 t);
    void onDownloadFinished();

private:
    QNetworkAccessManager *m_nam;
    QNetworkReply *m_latestReply = nullptr;
    QNetworkReply *m_currentReply = nullptr;

    QString m_targetDir;
    QString m_currentTag;     // тег скачиваемой версии — для записи в version.txt после установки

    bool extractZip(const QString &zipPath, const QString &destDir);

    // Извлечь tag из URL последнего скачанного релиза
    static QString tagFromUrl(const QString &url);
};
