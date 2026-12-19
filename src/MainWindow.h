#pragma once

#include <QMainWindow>
#include <QHash>
#include <QSystemTrayIcon>
#include "DomainChecker.h"
#include "Settings.h"

class QTabWidget;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QPlainTextEdit;
class QComboBox;
class QLabel;
class QProgressBar;
class QListWidget;
class QTimer;
class QCheckBox;
class QProgressDialog;

class BatController;
class BatTester;
class Updater;
class DraggableTable;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Запустить в свёрнутом режиме (используется для --minimized из автозапуска)
    void setStartMinimized(bool v) { m_startMinimized = v; }

    // Имя bat для автозапуска (--autostart-bat=...)
    void setAutostartBat(const QString &name) { m_autostartBat = name; }

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void showEvent(QShowEvent *e) override;

private slots:
    // Управление
    void onBrowseDir();
    void onRescanBats();
    void onStartStop();
    void onActiveBatChanged(const QString &batName);
    void onToggleAutostart();
    void onUpdateZapret();

    // Домены
    void onCheckAllDomains();
    void onAddDomain();
    void onRemoveDomain();
    void onAddToHostlist();
    void onAutoTune();

    // Настройки приложения
    void onAppAutostartToggled(bool checked);
    void onMinimizeToTrayToggled(bool checked);
    void onCheckUpdatesToggled(bool checked);
    void onNotifyOnUpdateToggled(bool checked);
    void onCheckUpdatesNow();

    // Бэкенд-сигналы
    void onBatRunningChanged(bool running);
    void onBatLog(const QString &line);
    void onDomainStatus(const QString &domain, DomainChecker::Status st, int latency);
    void onTuneProgress(int cur, int total, const QString &batName);
    void onTuneResult(const QString &batName, int success, int total);
    void onTuneFinished(const QString &best);

    // Updater (тихая проверка)
    void onLatestVersionInfo(const QString &tag, const QString &url);

    // Трей
    void onTrayActivated(QSystemTrayIcon::ActivationReason r);
    void onShowFromTray();
    void onQuitApp();

    // Периодика
    void onLiveCheckTick();

private:
    void buildUi();
    QWidget *buildControlTab();
    QWidget *buildDomainsTab();
    QWidget *buildBatsTab();
    QWidget *buildSettingsTab();
    QWidget *buildLogsTab();

    void buildTray();

    void refreshDomainTable();
    void refreshLiveTable();
    void refreshBatList();
    void refreshAutostartUi();
    void refreshOverallStatus();
    void refreshUpdateButton();

    void appendLog(const QString &line);
    void setRunningState(bool running);

    int findDomainRow(const QString &domain) const;
    int findLiveRow(const QString &domain) const;

    // === Поля ===
    Settings m_settings;
    BatController *m_bat;
    DomainChecker *m_checker;       // для большой таблицы (на Domains-вкладке)
    DomainChecker *m_liveChecker;   // для мини-таблицы статуса (на Control-вкладке)
    BatTester *m_tuner;
    Updater *m_updater;

    // Хранение последних статусов — для расчёта общего "работает/частично/не работает"
    QHash<QString, DomainChecker::Status> m_liveStatuses;

    bool m_startMinimized = false;
    QString m_autostartBat;
    bool m_autostartHandled = false;

    // === UI ===
    QTabWidget *m_tabs = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QTimer *m_liveTimer = nullptr;

    // Control tab
    QLineEdit *m_zapretDirEdit = nullptr;
    QPushButton *m_browseBtn = nullptr;
    QComboBox *m_batCombo = nullptr;
    QPushButton *m_startStopBtn = nullptr;
    QLabel *m_runStatusLabel = nullptr;     // запущен / остановлен
    QLabel *m_workStatusLabel = nullptr;    // обход реально работает / нет / частично
    QLabel *m_activeBatLabel = nullptr;     // имя bat, который сейчас работает
    QLabel *m_autostartLabel = nullptr;
    QPushButton *m_autostartBtn = nullptr;
    QPushButton *m_updateBtn = nullptr;     // "Скачать..." / "Обновить..." / скрыта
    QProgressBar *m_downloadBar = nullptr;  // прогресс скачивания обновления
    QLabel *m_downloadLabel = nullptr;      // подпись над прогресс-баром
    QTableWidget *m_liveTable = nullptr;    // первые 5 доменов
    QProgressBar *m_tuneProgress = nullptr;
    QPushButton *m_autoTuneBtn = nullptr;

    // Domains tab
    DraggableTable *m_domainTable = nullptr;
    QLineEdit *m_newDomainEdit = nullptr;

    // Bats tab
    QListWidget *m_batList = nullptr;

    // Settings tab
    QCheckBox *m_chkAppAutostart = nullptr;
    QCheckBox *m_chkMinimizeToTray = nullptr;
    QCheckBox *m_chkCheckUpdates = nullptr;
    QCheckBox *m_chkNotifyOnUpdate = nullptr;
    QLabel *m_localVersionLabel = nullptr;
    QLabel *m_remoteVersionLabel = nullptr;
    QPushButton *m_checkUpdatesNowBtn = nullptr;
    QLineEdit *m_settingsZapretDirEdit = nullptr;

    // Логи
    QPlainTextEdit *m_logView = nullptr;

    // Таймер тихой проверки обновлений (раз в час, но реальный запрос делаем раз в сутки)
    QTimer *m_updateCheckTimer = nullptr;
    QString m_installTargetDir;
};
