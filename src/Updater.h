#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;

class Updater : public QObject
{
    Q_OBJECT
public:
    enum class Mode {
        FullInstall,
        BinOnly
    };

    explicit Updater(QObject *parent = nullptr);

    // Полный список релизов (для диалога выбора версии)
    void fetchReleases();

    // Только последний тег + URL .zip — для тихой проверки обновлений
    void fetchLatest();

    // Скачать и установить релиз
    void installRelease(const QString &assetUrl, const QString &targetDir, Mode mode);

    // Эвристика: какая версия zapret сейчас стоит в targetDir.
    // Смотрит файл version.txt (создаём после установки) или возвращает пустую строку.
    static QString detectLocalVersion(const QString &targetDir);

    // Записать version.txt в targetDir (вызываем после успешной установки)
    static void writeLocalVersion(const QString &targetDir, const QString &version);

signals:
    void releasesReady(const QStringList &tagsWithUrls);  // "tag|url"
    void latestReady(const QString &tag, const QString &url);
    void releasesError(const QString &message);

    void downloadProgress(qint64 received, qint64 total);
    void installLog(const QString &line);
    void installFinished(bool success, const QString &message);

private slots:
    void onReleasesReply();
    void onLatestReply();
    void onDownloadProgress(qint64 r, qint64 t);
    void onDownloadFinished();

private:
    QNetworkAccessManager *m_nam;
    QNetworkReply *m_currentReply = nullptr;

    QString m_targetDir;
    Mode m_mode = Mode::FullInstall;
    QString m_currentTag;     // тег скачиваемой версии — для записи в version.txt после установки

    bool extractZip(const QString &zipPath, const QString &destDir);
    static QStringList preserveList(Mode mode);

    // Извлечь tag из URL последнего скачанного релиза
    static QString tagFromUrl(const QString &url);
};
