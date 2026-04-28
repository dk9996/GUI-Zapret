#include "MainWindow.h"
#include "BatController.h"
#include "BatTester.h"
#include "DomainChecker.h"
#include "Updater.h"
#include "Autostart.h"
#include "HostlistManager.h"
#include "DraggableTable.h"
#include "ThemeManager.h"
#include "DebugLog.h"
#include <functional>
#include <memory>

#include <QTabWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QListWidget>
#include <QProgressBar>
#include <QStatusBar>
#include <QBrush>
#include <QFrame>
#include <QInputDialog>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QCloseEvent>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QApplication>
#include <QStyle>
#include <QTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QRadioButton>
#include <QGroupBox>
#include <QCheckBox>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    qRegisterMetaType<DomainChecker::Status>("DomainChecker::Status");

    // Иконка окна — берётся из ресурсов (resources.qrc)
    setWindowIcon(QIcon(":/icon.ico"));

    setWindowTitle("Zapret GUI");
    resize(900, 650);

    m_settings.load();

    m_bat = new BatController(this);
    m_checker = new DomainChecker(this);
    m_liveChecker = new DomainChecker(this);
    m_liveChecker->setTimeout(5000);
    m_tuner = new BatTester(m_bat, this);
    m_updater = new Updater(this);

    connect(m_bat, &BatController::runningChanged,
            this, &MainWindow::onBatRunningChanged);
    connect(m_bat, &BatController::log, this, &MainWindow::onBatLog);
    // Метка "Активная конфигурация" обновляется при каждой смене bat,
    // даже если процесс не уходит/возвращается (быстрый старт нового bat
    // поверх старого).
    connect(m_bat, &BatController::lastBatChanged, this, [this](const QString &name) {
        if (m_activeBatLabel) {
            m_activeBatLabel->setText(name.isEmpty()
                ? "<span style='color:#888'>—</span>"
                : QString("<b>%1</b>").arg(name));
        }
    });

    connect(m_checker, &DomainChecker::statusChanged,
            this, &MainWindow::onDomainStatus);

    // Лайв-чекер обновляет мини-таблицу на первой вкладке
    connect(m_liveChecker, &DomainChecker::statusChanged, this,
        [this](const QString &d, DomainChecker::Status st, int latency) {
            const int row = findLiveRow(d);
            if (row >= 0) {
                auto *st_item = m_liveTable->item(row, 1);
                auto *lat_item = m_liveTable->item(row, 2);
                switch (st) {
                case DomainChecker::Status::Ok:
                    st_item->setText("OK");
                    st_item->setBackground(QBrush(QColor(180, 240, 180)));
                    lat_item->setText(QString::number(latency));
                    break;
                case DomainChecker::Status::Blocked:
                    st_item->setText("Заблокирован");
                    st_item->setBackground(QBrush(QColor(255, 180, 180)));
                    lat_item->setText("");
                    break;
                case DomainChecker::Status::Checking:
                    st_item->setText("...");
                    st_item->setBackground(QBrush(QColor(255, 255, 200)));
                    break;
                default:
                    st_item->setText("—");
                    st_item->setBackground(QBrush());
                    break;
                }
            }
            if (st == DomainChecker::Status::Ok || st == DomainChecker::Status::Blocked)
                m_liveStatuses[d] = st;
            refreshOverallStatus();
        });

    connect(m_tuner, &BatTester::progress, this, &MainWindow::onTuneProgress);
    connect(m_tuner, &BatTester::result, this, &MainWindow::onTuneResult);
    connect(m_tuner, &BatTester::finished, this, &MainWindow::onTuneFinished);
    connect(m_tuner, &BatTester::log, this, &MainWindow::appendLog);

    // Updater
    connect(m_updater, &Updater::releasesError, this, [this](const QString &msg) {
        // Если идёт загрузка — прячем прогресс-бар
        if (m_downloadBar) m_downloadBar->setVisible(false);
        if (m_downloadLabel) m_downloadLabel->setText("");
        if (m_updateBtn) m_updateBtn->setEnabled(true);
        QMessageBox::warning(this, "Обновление", msg);
        refreshUpdateButton();
    });
    connect(m_updater, &Updater::installLog, this, &MainWindow::appendLog);
    connect(m_updater, &Updater::downloadProgress, this,
            [this](qint64 received, qint64 total) {
        if (!m_downloadBar) return;
        if (!m_downloadBar->isVisible()) {
            m_downloadBar->setVisible(true);
            m_updateBtn->setEnabled(false);
        }
        if (total > 0) {
            int pct = int((received * 100) / total);
            m_downloadBar->setRange(0, 100);
            m_downloadBar->setValue(pct);
            m_downloadLabel->setText(QString("Скачивание: %1 / %2 МБ (%3%)")
                .arg(received / (1024.0 * 1024.0), 0, 'f', 1)
                .arg(total / (1024.0 * 1024.0), 0, 'f', 1)
                .arg(pct));
        } else {
            // Размер неизвестен — показываем "ползущий" режим
            m_downloadBar->setRange(0, 0);
            m_downloadLabel->setText(QString("Скачивание: %1 МБ")
                .arg(received / (1024.0 * 1024.0), 0, 'f', 1));
        }
    });
    connect(m_updater, &Updater::installFinished, this, [this](bool ok, const QString &msg) {
        appendLog(msg);
        if (m_downloadBar) {
            m_downloadBar->setVisible(false);
            m_downloadBar->setRange(0, 100);
            m_downloadBar->setValue(0);
        }
        if (m_updateBtn) m_updateBtn->setEnabled(true);
        if (m_downloadLabel) m_downloadLabel->setText("");

        if (ok) {
            QMessageBox::information(this, "Готово", msg);
            refreshBatList();
            if (m_localVersionLabel) {
                const QString v = Updater::detectLocalVersion(m_settings.zapretDir);
                m_localVersionLabel->setText(v.isEmpty() ? "не установлен" : v);
            }
        } else {
            QMessageBox::warning(this, "Ошибка", msg);
        }
        refreshUpdateButton();
    });
    connect(m_updater, &Updater::latestReady,
            this, &MainWindow::onLatestVersionInfo);

    buildUi();
    buildTray();

    m_zapretDirEdit->setText(m_settings.zapretDir);
    m_bat->setZapretDir(m_settings.zapretDir);

    refreshBatList();
    if (!m_settings.activeBat.isEmpty()) {
        int idx = m_batCombo->findText(m_settings.activeBat);
        if (idx >= 0) m_batCombo->setCurrentIndex(idx);
    }

    refreshDomainTable();
    refreshLiveTable();
    refreshAutostartUi();
    refreshUpdateButton();
    setRunningState(m_bat->isRunning());

    // Лайв-проверка раз в 30 секунд
    m_liveTimer = new QTimer(this);
    m_liveTimer->setInterval(30000);
    connect(m_liveTimer, &QTimer::timeout, this, &MainWindow::onLiveCheckTick);
    m_liveTimer->start();
    // И сразу один раз на старте
    QTimer::singleShot(2000, this, &MainWindow::onLiveCheckTick);

    // Тихая проверка обновлений: сразу через 10 сек и далее раз в час.
    // В onLatestVersionInfo сравниваем теги и решаем, надо ли уведомлять.
    m_updateCheckTimer = new QTimer(this);
    m_updateCheckTimer->setInterval(60 * 60 * 1000);
    connect(m_updateCheckTimer, &QTimer::timeout, this, [this]() {
        if (!m_settings.checkUpdates) return;
        // Не дёргаем GitHub чаще раза в день
        if (m_settings.lastUpdateCheck.isValid() &&
            m_settings.lastUpdateCheck.secsTo(QDateTime::currentDateTime()) < 24 * 3600)
            return;
        m_updater->fetchLatest();
    });
    m_updateCheckTimer->start();
    if (m_settings.checkUpdates)
        QTimer::singleShot(10000, this, [this]() { m_updater->fetchLatest(); });

    // Автозапуск bat обрабатывается в showEvent — там окно уже
    // полностью построено, refreshBatList отработал.
}

MainWindow::~MainWindow() = default;

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);

    // Автозапуск bat — выполняем один раз при первом показе окна.
    // К этому моменту конструктор уже завершён, refreshBatList отработал.
    // Не зависим от комбобокса: проверяем существование .bat на диске
    // и стартуем напрямую через BatController.
    if (!m_autostartBat.isEmpty() && !m_autostartHandled) {
        m_autostartHandled = true;
        const QString batName = m_autostartBat;
        DLOG("showEvent: autostart pending bat='" << batName
             << "' zapretDir='" << m_settings.zapretDir << "'");

        QTimer::singleShot(800, this, [this, batName]() {
            DLOG("autostart fire: bat='" << batName
                 << "' zapretDir='" << m_settings.zapretDir << "'"
                 << " comboCount=" << m_batCombo->count());

            if (m_settings.zapretDir.isEmpty()) {
                appendLog("Автозапуск: папка zapret не настроена — пропуск");
                return;
            }

            // Проверяем существование bat-файла на диске.
            const QString fullPath = QDir(m_settings.zapretDir).filePath(batName);
            if (!QFileInfo::exists(fullPath)) {
                appendLog(QString("Автозапуск: '%1' не найден в %2")
                          .arg(batName, m_settings.zapretDir));
                DLOG("autostart: file not found at " << fullPath);
                return;
            }

            // Подсветим в комбобоксе если он успел заполниться (для UI).
            int idx = m_batCombo->findText(batName);
            if (idx >= 0)
                m_batCombo->setCurrentIndex(idx);
            else
                DLOG("autostart: bat не виден в combo, всё равно стартуем");

            // Сохраним выбор и запустим — этот путь работает независимо
            // от того, заполнен комбобокс или нет.
            m_settings.activeBat = batName;
            m_settings.save();

            appendLog("Автозапуск: запускаю " + batName);
            m_bat->start(batName);
        });
    }

    if (m_startMinimized) {
        m_startMinimized = false;
        // Сразу скрываемся в трей
        QTimer::singleShot(0, this, [this]() { hide(); });
    }
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    m_settings.save();
    // Если пользователь не хочет в трей — выходим. Иначе тихо сворачиваемся.
    if (m_settings.minimizeToTray && m_tray && m_tray->isVisible()) {
        hide();
        e->ignore();
    } else {
        if (m_tray) m_tray->hide();
        e->accept();
        qApp->quit();
    }
}

void MainWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
}

// ====== UI ======

void MainWindow::buildUi()
{
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(buildControlTab(), "Управление");
    m_tabs->addTab(buildDomainsTab(), "Домены");
    m_tabs->addTab(buildBatsTab(), "Конфигурации");
    m_tabs->addTab(buildSettingsTab(), "Настройки");
    m_tabs->addTab(buildLogsTab(), "Логи");
    setCentralWidget(m_tabs);
    statusBar()->showMessage("Готов");
}

QWidget *MainWindow::buildControlTab()
{
    auto *w = new QWidget;
    auto *root = new QVBoxLayout(w);

    // --- Папка и конфигурация ---
    auto *form = new QFormLayout;
    auto *pathRow = new QHBoxLayout;
    m_zapretDirEdit = new QLineEdit;
    m_zapretDirEdit->setPlaceholderText("Папка с zapret (где general.bat)");
    m_browseBtn = new QPushButton("Обзор...");
    pathRow->addWidget(m_zapretDirEdit);
    pathRow->addWidget(m_browseBtn);
    form->addRow("Папка zapret:", pathRow);

    auto *batRow = new QHBoxLayout;
    m_batCombo = new QComboBox;
    m_batCombo->setMinimumWidth(380);
    auto *rescanBtn = new QPushButton("⟳");
    rescanBtn->setMaximumWidth(32);
    rescanBtn->setToolTip("Пересканировать папку");
    m_startStopBtn = new QPushButton("Запустить");
    m_startStopBtn->setMinimumHeight(32);
    auto f = m_startStopBtn->font();
    f.setBold(true);
    m_startStopBtn->setFont(f);
    batRow->addWidget(m_batCombo, 1);
    batRow->addWidget(rescanBtn);
    batRow->addWidget(m_startStopBtn);
    form->addRow("Конфигурация:", batRow);
    root->addLayout(form);

    // --- Блок скачивания/обновления zapret (наверху, чтобы было заметно) ---
    auto *updateBox = new QFrame;
    updateBox->setObjectName("updateBox");
    updateBox->setFrameShape(QFrame::StyledPanel);
    // Стиль ТОЛЬКО на самом QFrame по objectName — иначе каскадно ломает
    // цвет дочерних QLabel, особенно под тёмной темой.
    updateBox->setStyleSheet(
        "QFrame#updateBox { background-color: rgba(59, 130, 246, 0.10);"
        " border: 1px solid rgba(59, 130, 246, 0.5); border-radius: 4px; }");
    auto *updateLay = new QVBoxLayout(updateBox);
    auto *updateRow = new QHBoxLayout;
    m_updateBtn = new QPushButton("Скачать zapret");
    m_updateBtn->setMinimumHeight(36);
    auto upFont = m_updateBtn->font();
    upFont.setBold(true);
    m_updateBtn->setFont(upFont);
    m_downloadLabel = new QLabel("");
    // Цвет не задаём — пусть берёт из палитры темы (светлая/тёмная)
    m_downloadLabel->setWordWrap(true);
    updateRow->addWidget(m_updateBtn);
    updateRow->addWidget(m_downloadLabel, 1);
    updateLay->addLayout(updateRow);
    m_downloadBar = new QProgressBar;
    m_downloadBar->setRange(0, 100);
    m_downloadBar->setValue(0);
    m_downloadBar->setVisible(false);
    updateLay->addWidget(m_downloadBar);
    root->addWidget(updateBox);

    // --- Статусный блок ---
    auto *statusBox = new QFrame;
    statusBox->setFrameShape(QFrame::StyledPanel);
    auto *statusGrid = new QFormLayout(statusBox);

    m_runStatusLabel = new QLabel("Остановлен");
    statusGrid->addRow("Процесс:", m_runStatusLabel);

    m_activeBatLabel = new QLabel("—");
    statusGrid->addRow("Активная конфигурация:", m_activeBatLabel);

    m_workStatusLabel = new QLabel("—");
    statusGrid->addRow("Обход:", m_workStatusLabel);

    auto *autoRow = new QHBoxLayout;
    m_autostartLabel = new QLabel("—");
    m_autostartBtn = new QPushButton("...");
    autoRow->addWidget(m_autostartLabel, 1);
    autoRow->addWidget(m_autostartBtn);
    statusGrid->addRow("Автозапуск:", autoRow);
    root->addWidget(statusBox);

    // --- Live-таблица 5 доменов ---
    auto *liveBox = new QFrame;
    liveBox->setFrameShape(QFrame::StyledPanel);
    auto *liveLayout = new QVBoxLayout(liveBox);
    liveLayout->addWidget(new QLabel("<b>Доступность доменов</b> (обновление каждые 30 сек)"));
    m_liveTable = new QTableWidget;
    m_liveTable->setColumnCount(3);
    m_liveTable->setHorizontalHeaderLabels({"Домен", "Статус", "мс"});
    m_liveTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_liveTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_liveTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_liveTable->verticalHeader()->setVisible(false);
    m_liveTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_liveTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_liveTable->setMaximumHeight(180);
    liveLayout->addWidget(m_liveTable);
    auto *liveBtnRow = new QHBoxLayout;
    auto *liveCheckBtn = new QPushButton("Проверить сейчас");
    liveBtnRow->addStretch();
    liveBtnRow->addWidget(liveCheckBtn);
    liveLayout->addLayout(liveBtnRow);
    root->addWidget(liveBox);

    // --- Автоподбор ---
    auto *tuneRow = new QHBoxLayout;
    m_autoTuneBtn = new QPushButton("Автоподбор конфигурации");
    m_tuneProgress = new QProgressBar;
    m_tuneProgress->setRange(0, 1);
    m_tuneProgress->setValue(0);
    tuneRow->addWidget(m_autoTuneBtn);
    tuneRow->addWidget(m_tuneProgress, 1);
    root->addLayout(tuneRow);

    root->addStretch();

    // Сигналы
    connect(m_browseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseDir);
    connect(rescanBtn, &QPushButton::clicked, this, &MainWindow::onRescanBats);
    connect(m_startStopBtn, &QPushButton::clicked, this, &MainWindow::onStartStop);
    connect(m_autoTuneBtn, &QPushButton::clicked, this, &MainWindow::onAutoTune);
    connect(m_updateBtn, &QPushButton::clicked, this, &MainWindow::onUpdateZapret);
    connect(m_autostartBtn, &QPushButton::clicked, this, &MainWindow::onToggleAutostart);
    connect(liveCheckBtn, &QPushButton::clicked, this, &MainWindow::onLiveCheckTick);

    connect(m_zapretDirEdit, &QLineEdit::editingFinished, this, [this]() {
        m_settings.zapretDir = m_zapretDirEdit->text();
        m_bat->setZapretDir(m_settings.zapretDir);
        m_settings.save();
        refreshBatList();
    });
    connect(m_batCombo, &QComboBox::currentTextChanged,
            this, &MainWindow::onActiveBatChanged);

    return w;
}

QWidget *MainWindow::buildDomainsTab()
{
    auto *w = new QWidget;
    auto *root = new QVBoxLayout(w);

    root->addWidget(new QLabel(
        "Список доменов для проверки. Перетаскивай строки, чтобы изменить порядок — "
        "первые 5 доменов показываются на главной вкладке.\n"
        "Кнопка «В hostlist» добавляет домен в <code>lists/list-general-user.txt</code> "
        "сборки zapret — после этого обход начнёт применяться к этому домену."));

    auto *dt = new DraggableTable;
    m_domainTable = dt;
    m_domainTable->setColumnCount(4);
    m_domainTable->setHorizontalHeaderLabels({"Домен", "Статус", "мс", "В hostlist"});
    m_domainTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_domainTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_domainTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_domainTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    root->addWidget(m_domainTable);

    // Когда строка перемещена — обновляем порядок в настройках и
    // мини-таблицу первых 5 на главной вкладке.
    connect(dt, &DraggableTable::rowMoved, this, [this](int, int) {
        QStringList newOrder;
        for (int i = 0; i < m_domainTable->rowCount(); ++i)
            newOrder << m_domainTable->item(i, 0)->text();
        m_settings.domains = newOrder;
        m_settings.save();
        refreshLiveTable();
        // Сразу пингуем новые "первые 5"
        QTimer::singleShot(300, this, &MainWindow::onLiveCheckTick);
    });

    auto *row = new QHBoxLayout;
    m_newDomainEdit = new QLineEdit;
    m_newDomainEdit->setPlaceholderText("example.com");
    auto *addBtn = new QPushButton("Добавить в список");
    auto *delBtn = new QPushButton("Удалить");
    auto *checkBtn = new QPushButton("Проверить все");
    auto *hostBtn = new QPushButton("В hostlist (выделенные)");
    row->addWidget(m_newDomainEdit, 1);
    row->addWidget(addBtn);
    row->addWidget(delBtn);
    row->addWidget(hostBtn);
    row->addStretch();
    row->addWidget(checkBtn);
    root->addLayout(row);

    connect(addBtn, &QPushButton::clicked, this, &MainWindow::onAddDomain);
    connect(delBtn, &QPushButton::clicked, this, &MainWindow::onRemoveDomain);
    connect(checkBtn, &QPushButton::clicked, this, &MainWindow::onCheckAllDomains);
    connect(hostBtn, &QPushButton::clicked, this, &MainWindow::onAddToHostlist);
    connect(m_newDomainEdit, &QLineEdit::returnPressed, this, &MainWindow::onAddDomain);

    return w;
}

QWidget *MainWindow::buildBatsTab()
{
    auto *w = new QWidget;
    auto *root = new QVBoxLayout(w);

    root->addWidget(new QLabel(
        "Найденные .bat-файлы в папке сборки zapret.\n"
        "По умолчанию ищем по маскам general*.bat и discord*.bat."));

    m_batList = new QListWidget;
    root->addWidget(m_batList);

    auto *row = new QHBoxLayout;
    auto *rescanBtn = new QPushButton("Пересканировать");
    auto *patternsBtn = new QPushButton("Маски имён...");
    row->addWidget(rescanBtn);
    row->addWidget(patternsBtn);
    row->addStretch();
    root->addLayout(row);

    connect(rescanBtn, &QPushButton::clicked, this, &MainWindow::onRescanBats);
    connect(patternsBtn, &QPushButton::clicked, this, [this]() {
        bool ok;
        QString cur = m_settings.batPatterns.join(';');
        QString s = QInputDialog::getText(this, "Маски имён",
            "Через ';'", QLineEdit::Normal, cur, &ok);
        if (ok) {
            m_settings.batPatterns = s.split(';', Qt::SkipEmptyParts);
            m_settings.save();
            refreshBatList();
        }
    });

    return w;
}

QWidget *MainWindow::buildSettingsTab()
{
    auto *w = new QWidget;
    auto *root = new QVBoxLayout(w);

    auto *gb1 = new QGroupBox("Поведение программы");
    auto *l1 = new QVBoxLayout(gb1);
    m_chkAppAutostart = new QCheckBox("Запускать программу при входе в Windows");
    m_chkMinimizeToTray = new QCheckBox("Сворачивать в трей при закрытии окна");
    l1->addWidget(m_chkAppAutostart);
    l1->addWidget(m_chkMinimizeToTray);

    // Тема оформления
    auto *themeRow = new QHBoxLayout;
    themeRow->addWidget(new QLabel("Тема оформления:"));
    auto *themeCombo = new QComboBox;
    themeCombo->addItems(ThemeManager::allNames());
    themeCombo->setCurrentIndex(
        ThemeManager::toIndex(ThemeManager::fromString(m_settings.theme)));
    themeRow->addWidget(themeCombo, 1);
    l1->addLayout(themeRow);

    root->addWidget(gb1);

    // Папка для zapret
    auto *gbDir = new QGroupBox("Расположение zapret");
    auto *lDir = new QVBoxLayout(gbDir);
    lDir->addWidget(new QLabel(
        "Куда скачивать и где хранить zapret. По умолчанию — подпапка "
        "<code>zapret</code> рядом с программой."));
    auto *dirRow = new QHBoxLayout;
    m_settingsZapretDirEdit = new QLineEdit;
    m_settingsZapretDirEdit->setText(m_settings.zapretDir);
    auto *dirBrowseBtn = new QPushButton("Обзор...");
    auto *dirResetBtn = new QPushButton("По умолчанию");
    dirResetBtn->setToolTip("Сбросить путь в подпапку рядом с программой");
    dirRow->addWidget(m_settingsZapretDirEdit, 1);
    dirRow->addWidget(dirBrowseBtn);
    dirRow->addWidget(dirResetBtn);
    lDir->addLayout(dirRow);
    root->addWidget(gbDir);

    auto *gb2 = new QGroupBox("Обновления zapret");
    auto *l2 = new QVBoxLayout(gb2);
    m_chkCheckUpdates = new QCheckBox("Проверять обновления zapret раз в день");
    m_chkNotifyOnUpdate = new QCheckBox("Показывать уведомление в трее, если найдено обновление");
    l2->addWidget(m_chkCheckUpdates);
    l2->addWidget(m_chkNotifyOnUpdate);

    auto *vRow = new QFormLayout;
    m_localVersionLabel = new QLabel("—");
    m_remoteVersionLabel = new QLabel("—");
    vRow->addRow("Установленная версия:", m_localVersionLabel);
    vRow->addRow("Доступно на GitHub:", m_remoteVersionLabel);
    l2->addLayout(vRow);

    m_checkUpdatesNowBtn = new QPushButton("Проверить сейчас");
    auto *checkRow = new QHBoxLayout;
    checkRow->addStretch();
    checkRow->addWidget(m_checkUpdatesNowBtn);
    l2->addLayout(checkRow);

    root->addWidget(gb2);
    root->addStretch();

    // Загружаем состояние из настроек
    m_chkAppAutostart->setChecked(Autostart::isEnabled());
    m_chkMinimizeToTray->setChecked(m_settings.minimizeToTray);
    m_chkCheckUpdates->setChecked(m_settings.checkUpdates);
    m_chkNotifyOnUpdate->setChecked(m_settings.notifyOnUpdate);

    QString lv = Updater::detectLocalVersion(m_settings.zapretDir);
    m_localVersionLabel->setText(lv.isEmpty() ? "не определена" : lv);
    if (!m_settings.latestKnownVersion.isEmpty())
        m_remoteVersionLabel->setText(m_settings.latestKnownVersion);

    // Лямбда: применить новый путь к zapret. Используем её и при ручном вводе,
    // и при выборе через диалог, и при сбросе.
    auto applyZapretDir = [this](const QString &newDir) {
        if (newDir.isEmpty() || newDir == m_settings.zapretDir) return;
        m_settings.zapretDir = newDir;
        m_settings.save();
        m_bat->setZapretDir(newDir);
        // Синхронизируем поле на главной вкладке
        if (m_zapretDirEdit) m_zapretDirEdit->setText(newDir);
        if (m_settingsZapretDirEdit) m_settingsZapretDirEdit->setText(newDir);
        refreshBatList();
        refreshDomainTable();
        refreshUpdateButton();
        QString v = Updater::detectLocalVersion(newDir);
        if (m_localVersionLabel)
            m_localVersionLabel->setText(v.isEmpty() ? "не определена" : v);
    };

    connect(m_chkAppAutostart, &QCheckBox::toggled,
            this, &MainWindow::onAppAutostartToggled);
    connect(m_chkMinimizeToTray, &QCheckBox::toggled,
            this, &MainWindow::onMinimizeToTrayToggled);
    connect(m_chkCheckUpdates, &QCheckBox::toggled,
            this, &MainWindow::onCheckUpdatesToggled);
    connect(m_chkNotifyOnUpdate, &QCheckBox::toggled,
            this, &MainWindow::onNotifyOnUpdateToggled);
    connect(m_checkUpdatesNowBtn, &QPushButton::clicked,
            this, &MainWindow::onCheckUpdatesNow);

    connect(m_settingsZapretDirEdit, &QLineEdit::editingFinished, this,
            [this, applyZapretDir]() {
        applyZapretDir(m_settingsZapretDirEdit->text().trimmed());
    });
    connect(dirBrowseBtn, &QPushButton::clicked, this, [this, applyZapretDir]() {
        QString p = QFileDialog::getExistingDirectory(this,
            "Папка для zapret", m_settings.zapretDir);
        if (!p.isEmpty()) applyZapretDir(p);
    });
    connect(dirResetBtn, &QPushButton::clicked, this, [applyZapretDir]() {
        applyZapretDir(Settings::defaultZapretDir());
    });

    // Переключение темы — мгновенное применение и сохранение.
    connect(themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int idx) {
        const auto t = ThemeManager::fromIndex(idx);
        ThemeManager::instance().apply(t);
        m_settings.theme = ThemeManager::toString(t);
        m_settings.save();
    });

    return w;
}

QWidget *MainWindow::buildLogsTab()
{
    auto *w = new QWidget;
    auto *root = new QVBoxLayout(w);
    m_logView = new QPlainTextEdit;
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(5000);
    auto font = m_logView->font();
    font.setFamily("Consolas");
    m_logView->setFont(font);
    root->addWidget(m_logView);
    auto *row = new QHBoxLayout;
    auto *clearBtn = new QPushButton("Очистить");
    row->addStretch();
    row->addWidget(clearBtn);
    root->addLayout(row);
    connect(clearBtn, &QPushButton::clicked, m_logView, &QPlainTextEdit::clear);
    return w;
}

void MainWindow::buildTray()
{
    m_tray = new QSystemTrayIcon(this);
    m_tray->setIcon(QIcon(":/icon.ico"));
    m_tray->setToolTip("Zapret GUI");

    auto *menu = new QMenu(this);
    auto *showAct = menu->addAction("Показать");
    menu->addSeparator();
    auto *quitAct = menu->addAction("Выход");

    m_tray->setContextMenu(menu);
    m_tray->show();

    connect(m_tray, &QSystemTrayIcon::activated,
            this, &MainWindow::onTrayActivated);
    connect(showAct, &QAction::triggered, this, &MainWindow::onShowFromTray);
    connect(quitAct, &QAction::triggered, this, &MainWindow::onQuitApp);

    // Гарантированно прячем иконку при любом завершении приложения,
    // чтобы Windows не оставлял "призрачную" иконку в трее.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        if (m_tray) m_tray->hide();
    });
}

// ====== refresh-методы ======

void MainWindow::refreshDomainTable()
{
    m_domainTable->setRowCount(m_settings.domains.size());
    for (int i = 0; i < m_settings.domains.size(); ++i) {
        m_domainTable->setItem(i, 0, new QTableWidgetItem(m_settings.domains[i]));
        m_domainTable->setItem(i, 1, new QTableWidgetItem("—"));
        m_domainTable->setItem(i, 2, new QTableWidgetItem(""));
        const bool inList = !m_settings.zapretDir.isEmpty() &&
            HostlistManager::contains(m_settings.zapretDir, m_settings.domains[i]);
        m_domainTable->setItem(i, 3, new QTableWidgetItem(inList ? "да" : ""));
    }
}

void MainWindow::refreshLiveTable()
{
    // Берём первые 5 доменов
    const int n = qMin(5, m_settings.domains.size());
    m_liveTable->setRowCount(n);
    m_liveStatuses.clear();
    for (int i = 0; i < n; ++i) {
        m_liveTable->setItem(i, 0, new QTableWidgetItem(m_settings.domains[i]));
        m_liveTable->setItem(i, 1, new QTableWidgetItem("—"));
        m_liveTable->setItem(i, 2, new QTableWidgetItem(""));
    }
}

void MainWindow::refreshBatList()
{
    const QFileInfoList files = m_bat->listBatFiles(m_settings.batPatterns);

    if (m_batList) {
        m_batList->clear();
        for (const auto &fi : files)
            m_batList->addItem(fi.fileName());
    }

    if (m_batCombo) {
        const QString cur = m_batCombo->currentText();
        m_batCombo->blockSignals(true);
        m_batCombo->clear();
        for (const auto &fi : files)
            m_batCombo->addItem(fi.fileName());
        if (!cur.isEmpty()) {
            int i = m_batCombo->findText(cur);
            if (i >= 0) m_batCombo->setCurrentIndex(i);
        }
        m_batCombo->blockSignals(false);
    }

    if (files.isEmpty())
        statusBar()->showMessage("В папке zapret не найдено .bat — проверь путь");
    else
        statusBar()->showMessage(QString("Найдено .bat: %1").arg(files.size()));
}

void MainWindow::refreshAutostartUi()
{
    const bool enabled = Autostart::isEnabled();
    const QString registered = Autostart::currentBatName();
    const QString currentBat = m_batCombo ? m_batCombo->currentText() : QString();

    if (!enabled) {
        m_autostartLabel->setText("<span style='color:#888'>не настроен</span>");
        m_autostartBtn->setText("Добавить в автозапуск");
        m_autostartBtn->setEnabled(!currentBat.isEmpty());
    } else if (registered == currentBat) {
        m_autostartLabel->setText(
            QString("<span style='color:#080'>включён для %1</span>").arg(registered));
        m_autostartBtn->setText("Убрать из автозапуска");
        m_autostartBtn->setEnabled(true);
    } else {
        // Автозапуск настроен, но на ДРУГОЙ bat
        m_autostartLabel->setText(
            QString("<span style='color:#a60'>включён для %1</span>")
                .arg(registered.isEmpty() ? "(без bat)" : registered));
        m_autostartBtn->setText("Сменить на текущий");
        m_autostartBtn->setEnabled(!currentBat.isEmpty());
    }
}

void MainWindow::refreshOverallStatus()
{
    if (!m_bat->isRunning()) {
        m_workStatusLabel->setText("<span style='color:#888'>не активен</span>");
        return;
    }

    int ok = 0, total = 0;
    for (auto it = m_liveStatuses.begin(); it != m_liveStatuses.end(); ++it) {
        if (it.value() == DomainChecker::Status::Ok) ok++;
        if (it.value() == DomainChecker::Status::Ok || it.value() == DomainChecker::Status::Blocked)
            total++;
    }

    if (total == 0) {
        m_workStatusLabel->setText("<span style='color:#888'>проверка...</span>");
    } else if (ok == total) {
        m_workStatusLabel->setText(
            QString("<span style='color:#080'>работает (%1/%2)</span>").arg(ok).arg(total));
    } else if (ok == 0) {
        m_workStatusLabel->setText(
            QString("<span style='color:#c00'>не работает (0/%1)</span>").arg(total));
    } else {
        m_workStatusLabel->setText(
            QString("<span style='color:#a60'>частично (%1/%2)</span>").arg(ok).arg(total));
    }
}

void MainWindow::refreshUpdateButton()
{
    if (!m_updateBtn) return;
    // Если идёт скачивание — кнопку и подпись не трогаем
    if (m_downloadBar && m_downloadBar->isVisible()) return;

    const QString local = Updater::detectLocalVersion(m_settings.zapretDir);
    const QString remote = m_settings.latestKnownVersion;

    if (local.isEmpty()) {
        // zapret не установлен
        m_updateBtn->setText("Скачать zapret");
        m_updateBtn->setVisible(true);
        m_downloadLabel->setText(remote.isEmpty()
            ? "zapret не установлен"
            : QString("zapret не установлен. Доступна версия %1").arg(remote));
    } else if (!remote.isEmpty() && local != remote) {
        // Доступно обновление
        m_updateBtn->setText(QString("Обновить до %1").arg(remote));
        m_updateBtn->setVisible(true);
        m_downloadLabel->setText(QString("Установлено: %1").arg(local));
    } else {
        // Установлена актуальная версия — кнопка не нужна
        m_updateBtn->setVisible(false);
        m_downloadLabel->setText(local.isEmpty() ? "" :
            QString("Установлена версия %1 (актуальная)").arg(local));
    }
}

int MainWindow::findDomainRow(const QString &domain) const
{
    for (int i = 0; i < m_domainTable->rowCount(); ++i)
        if (m_domainTable->item(i, 0)->text() == domain)
            return i;
    return -1;
}

int MainWindow::findLiveRow(const QString &domain) const
{
    for (int i = 0; i < m_liveTable->rowCount(); ++i)
        if (m_liveTable->item(i, 0)->text() == domain)
            return i;
    return -1;
}

// ====== обработчики ======

void MainWindow::onBrowseDir()
{
    QString p = QFileDialog::getExistingDirectory(this, "Папка с zapret",
        m_settings.zapretDir);
    if (p.isEmpty()) return;
    m_zapretDirEdit->setText(p);
    m_settings.zapretDir = p;
    m_settings.save();
    m_bat->setZapretDir(p);
    refreshBatList();
    refreshDomainTable();
    refreshUpdateButton();
}

void MainWindow::onRescanBats()
{
    refreshBatList();
}

void MainWindow::onStartStop()
{
    if (m_bat->isRunning()) {
        m_bat->stop();
    } else {
        const QString name = m_batCombo->currentText().trimmed();
        if (name.isEmpty()) {
            QMessageBox::warning(this, "Ошибка", "Выбери .bat в выпадающем списке");
            return;
        }
        if (m_settings.zapretDir.isEmpty()) {
            QMessageBox::warning(this, "Ошибка", "Сначала укажи папку с zapret");
            return;
        }
        m_bat->start(name);
        // Через 3 секунды проверим домены
        QTimer::singleShot(3000, this, &MainWindow::onLiveCheckTick);
    }
}

void MainWindow::onActiveBatChanged(const QString &batName)
{
    m_settings.activeBat = batName;
    m_settings.save();
    refreshAutostartUi();
}

void MainWindow::onToggleAutostart()
{
    const QString currentBat = m_batCombo->currentText();
    if (Autostart::isEnabled() && Autostart::currentBatName() == currentBat) {
        if (Autostart::disable())
            appendLog("Автозапуск отключён");
    } else {
        if (currentBat.isEmpty()) {
            QMessageBox::warning(this, "Автозапуск", "Сначала выбери конфигурацию");
            return;
        }
        if (Autostart::enableWithBat(currentBat)) {
            appendLog("Автозапуск настроен на: " + currentBat);
        } else {
            const QString err = Autostart::lastError();
            appendLog("Ошибка автозапуска: " + err);
            QMessageBox::warning(this, "Не удалось настроить автозапуск",
                "Системный планировщик задач отказался создать задачу.\n\n"
                "Причина: " + (err.isEmpty() ? QString("неизвестна") : err) + "\n\n"
                "Чаще всего это означает, что программа запущена без прав "
                "администратора. Закрой программу и запусти её заново — "
                "Windows должна показать UAC-промпт. Если ты в нём нажал "
                "«Нет», запуск пройдёт без админа и автозапуск не настроится.");
        }
    }
    refreshAutostartUi();
}

void MainWindow::onUpdateZapret()
{
    // Если папка не выбрана — предлагаем два варианта:
    // в папку программы (по умолчанию) или вручную выбрать.
    if (m_settings.zapretDir.isEmpty()) {
        QDialog dlg(this);
        dlg.setWindowTitle("Куда скачать zapret?");
        auto *lay = new QVBoxLayout(&dlg);

        const QString defDir = Settings::defaultZapretDir();
        auto *info = new QLabel(QString(
            "Где разместить файлы zapret?\n\n"
            "По умолчанию они будут лежать в подпапке рядом с программой:\n"
            "<code>%1</code>").arg(QDir::toNativeSeparators(defDir)));
        info->setWordWrap(true);
        info->setTextFormat(Qt::RichText);
        lay->addWidget(info);

        auto *btnRow = new QHBoxLayout;
        auto *btnDefault = new QPushButton("В папку программы");
        btnDefault->setMinimumHeight(32);
        auto *btnChoose = new QPushButton("Выбрать папку...");
        auto *btnCancel = new QPushButton("Отмена");
        btnRow->addWidget(btnDefault);
        btnRow->addWidget(btnChoose);
        btnRow->addStretch();
        btnRow->addWidget(btnCancel);
        lay->addLayout(btnRow);

        // Используем int как код возврата:
        //   1 — по умолчанию, 2 — выбрать вручную, 0/Rejected — отмена
        connect(btnDefault, &QPushButton::clicked, &dlg, [&dlg]() { dlg.done(1); });
        connect(btnChoose, &QPushButton::clicked, &dlg, [&dlg]() { dlg.done(2); });
        connect(btnCancel, &QPushButton::clicked, &dlg, &QDialog::reject);

        const int choice = dlg.exec();
        QString chosen;
        if (choice == 1) {
            chosen = defDir;
        } else if (choice == 2) {
            chosen = QFileDialog::getExistingDirectory(this,
                "Папка для zapret", QDir::homePath());
            if (chosen.isEmpty()) return;
        } else {
            return;
        }

        m_settings.zapretDir = chosen;
        if (m_zapretDirEdit) m_zapretDirEdit->setText(chosen);
        if (m_settingsZapretDirEdit) m_settingsZapretDirEdit->setText(chosen);
        m_settings.save();
        m_bat->setZapretDir(chosen);
    }

    // Сначала запрашиваем список релизов
    appendLog("Запрашиваю список релизов...");
    m_updateBtn->setEnabled(false);

    auto onceConn = std::make_shared<QMetaObject::Connection>();
    *onceConn = connect(m_updater, &Updater::releasesReady, this,
        [this, onceConn](const QStringList &items) {
        QObject::disconnect(*onceConn);
        m_updateBtn->setEnabled(true);

        // Диалог выбора версии и режима
        QDialog dlg(this);
        dlg.setWindowTitle("Обновление zapret");
        auto *lay = new QVBoxLayout(&dlg);

        lay->addWidget(new QLabel("Выберите версию:"));
        auto *combo = new QComboBox;
        for (const QString &s : items) {
            const QStringList parts = s.split('|');
            combo->addItem(parts.value(0), parts.value(1));
        }
        lay->addWidget(combo);

        auto *gb = new QGroupBox("Режим установки");
        auto *gbl = new QVBoxLayout(gb);
        auto *rbFull = new QRadioButton(
            "Полная установка (заменить все файлы, сохранив *-user.txt)");
        auto *rbBin = new QRadioButton(
            "Только bin\\ и базовые списки (.bat не трогать)");
        rbFull->setChecked(true);
        gbl->addWidget(rbFull);
        gbl->addWidget(rbBin);
        lay->addWidget(gb);

        auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        lay->addWidget(bb);

        if (dlg.exec() != QDialog::Accepted) return;

        const QString url = combo->currentData().toString();
        const Updater::Mode mode = rbFull->isChecked() ?
            Updater::Mode::FullInstall : Updater::Mode::BinOnly;

        // Перед обновлением — остановить любой работающий обход
        if (m_bat->isRunning()) m_bat->stop();

        appendLog(QString("Скачиваю %1 (%2)").arg(combo->currentText())
            .arg(rbFull->isChecked() ? "полная" : "только bin"));
        m_updater->installRelease(url, m_settings.zapretDir, mode);
    });

    m_updater->fetchReleases();
}

void MainWindow::onCheckAllDomains()
{
    if (m_settings.domains.isEmpty()) return;
    for (int i = 0; i < m_domainTable->rowCount(); ++i) {
        m_domainTable->item(i, 1)->setText("проверка...");
        m_domainTable->item(i, 1)->setBackground(QBrush(QColor(255, 255, 200)));
        m_domainTable->item(i, 2)->setText("");
    }
    m_checker->checkAll(m_settings.domains);
}

void MainWindow::onAddDomain()
{
    const QString d = m_newDomainEdit->text().trimmed();
    if (d.isEmpty() || m_settings.domains.contains(d)) return;
    m_settings.domains << d;
    m_settings.save();
    m_newDomainEdit->clear();
    refreshDomainTable();
    refreshLiveTable();
}

void MainWindow::onRemoveDomain()
{
    const auto rows = m_domainTable->selectionModel()->selectedRows();
    QStringList toRemove;
    for (const auto &idx : rows)
        toRemove << m_domainTable->item(idx.row(), 0)->text();
    for (const QString &d : toRemove)
        m_settings.domains.removeAll(d);
    m_settings.save();
    refreshDomainTable();
    refreshLiveTable();
}

void MainWindow::onAddToHostlist()
{
    if (m_settings.zapretDir.isEmpty()) {
        QMessageBox::warning(this, "Ошибка", "Не указана папка zapret");
        return;
    }
    const auto rows = m_domainTable->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        QMessageBox::information(this, "Подсказка",
            "Выдели одну или несколько строк в таблице");
        return;
    }

    int added = 0;
    for (const auto &idx : rows) {
        const QString d = m_domainTable->item(idx.row(), 0)->text();
        if (HostlistManager::addDomain(m_settings.zapretDir, d)) {
            added++;
            appendLog("В hostlist: " + d);
        }
    }

    if (added > 0) {
        appendLog(QString("Добавлено %1 домен(ов). Перезапусти обход для применения.").arg(added));
        refreshDomainTable();

        if (m_bat->isRunning()) {
            if (QMessageBox::question(this, "Перезапуск",
                "Перезапустить обход сейчас, чтобы применить изменения?") == QMessageBox::Yes) {
                const QString cur = m_batCombo->currentText();
                m_bat->stop();
                QTimer::singleShot(1500, this, [this, cur]() { m_bat->start(cur); });
            }
        }
    } else {
        QMessageBox::information(this, "Готово",
            "Все выбранные домены уже есть в hostlist");
    }
}

void MainWindow::onAutoTune()
{
    if (m_tuner->isRunning()) {
        m_tuner->stop();
        return;
    }
    if (m_settings.zapretDir.isEmpty()) {
        QMessageBox::warning(this, "Ошибка", "Укажи папку сборки zapret");
        return;
    }
    const QFileInfoList files = m_bat->listBatFiles(m_settings.batPatterns);
    if (files.isEmpty()) {
        QMessageBox::warning(this, "Ошибка", "В папке нет .bat по заданным маскам");
        return;
    }

    QStringList names;
    for (const auto &fi : files) names << fi.fileName();
    m_autoTuneBtn->setText("Остановить");
    m_tuneProgress->setRange(0, names.size());
    m_tuneProgress->setValue(0);
    m_tuner->start(names, m_settings.domains);
}

// === Бэкенд-сигналы ===

void MainWindow::onBatRunningChanged(bool running)
{
    setRunningState(running);
    if (running)
        QTimer::singleShot(2500, this, &MainWindow::onLiveCheckTick);
    else {
        m_liveStatuses.clear();
        refreshOverallStatus();
    }
}

void MainWindow::setRunningState(bool running)
{
    DLOG("MainWindow::setRunningState running=" << running << " m_bat=" << (void*)m_bat);
    if (running) {
        m_startStopBtn->setText("Остановить");
        m_runStatusLabel->setText("<span style='color:#080'>запущен</span>");
        const QString batName = m_bat ? m_bat->lastBatName() : QString();
        DLOG("setRunningState: batName=" << batName);
        if (m_activeBatLabel) {
            m_activeBatLabel->setText(batName.isEmpty()
                ? "<span style='color:#888'>—</span>"
                : QString("<b>%1</b>").arg(batName));
        }
        statusBar()->showMessage(QString("winws запущен (%1)")
            .arg(batName.isEmpty() ? "?" : batName));
    } else {
        m_startStopBtn->setText("Запустить");
        m_runStatusLabel->setText("<span style='color:#888'>остановлен</span>");
        if (m_activeBatLabel)
            m_activeBatLabel->setText("<span style='color:#888'>—</span>");
        statusBar()->showMessage("Остановлен");
    }
    refreshOverallStatus();
    DLOG("MainWindow::setRunningState DONE");
}

void MainWindow::onBatLog(const QString &line) { appendLog(line); }

void MainWindow::appendLog(const QString &line)
{
    const QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    if (m_logView)
        m_logView->appendPlainText(QString("[%1] %2").arg(ts, line));
}

void MainWindow::onDomainStatus(const QString &domain, DomainChecker::Status st, int latency)
{
    const int row = findDomainRow(domain);
    if (row < 0) return;
    auto *si = m_domainTable->item(row, 1);
    auto *li = m_domainTable->item(row, 2);
    switch (st) {
    case DomainChecker::Status::Ok:
        si->setText("OK");
        si->setBackground(QBrush(QColor(180, 240, 180)));
        li->setText(QString::number(latency));
        break;
    case DomainChecker::Status::Blocked:
        si->setText("Заблокирован");
        si->setBackground(QBrush(QColor(255, 180, 180)));
        li->setText("");
        break;
    case DomainChecker::Status::Checking:
        si->setText("...");
        si->setBackground(QBrush(QColor(255, 255, 200)));
        break;
    default:
        si->setText("—");
        si->setBackground(QBrush());
        break;
    }
}

void MainWindow::onTuneProgress(int cur, int total, const QString &)
{
    m_tuneProgress->setRange(0, total);
    m_tuneProgress->setValue(cur);
}

void MainWindow::onTuneResult(const QString &batName, int success, int total)
{
    appendLog(QString("Конфигурация [%1/%2]: %3").arg(success).arg(total).arg(batName));
}

void MainWindow::onTuneFinished(const QString &best)
{
    m_autoTuneBtn->setText("Автоподбор конфигурации");
    if (!best.isEmpty()) {
        appendLog("Лучшая конфигурация: " + best);
        if (QMessageBox::question(this, "Автоподбор завершён",
            QString("Лучшая конфигурация:\n\n%1\n\nПрименить и запустить?").arg(best))
            == QMessageBox::Yes)
        {
            int idx = m_batCombo->findText(best);
            if (idx >= 0) m_batCombo->setCurrentIndex(idx);
            m_settings.activeBat = best;
            m_settings.save();
            // Задержка перед стартом — даём WinDivert и cmd-процессам
            // от перебора полностью освободиться. Без этого был случай,
            // когда программа падала из-за гонки.
            QTimer::singleShot(2000, this, [this, best]() {
                m_bat->start(best);
            });
        }
    } else {
        appendLog("Ни одна конфигурация не сработала");
    }
}

// === Трей ===

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason r)
{
    if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick)
        onShowFromTray();
}

void MainWindow::onShowFromTray()
{
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::onQuitApp()
{
    if (m_bat->isRunning()) {
        if (QMessageBox::question(this, "Выход",
            "Обход сейчас работает. Остановить и выйти?") != QMessageBox::Yes)
            return;
        m_bat->stop();
    }
    m_settings.save();
    if (m_tray) m_tray->hide();
    qApp->quit();
}

// === Лайв-проверка ===

void MainWindow::onLiveCheckTick()
{
    if (m_settings.domains.isEmpty()) return;

    // Берём первые 5 доменов для лайв-таблицы
    QStringList top = m_settings.domains.mid(0, 5);
    for (const QString &d : top) {
        const int row = findLiveRow(d);
        if (row >= 0) {
            m_liveTable->item(row, 1)->setText("...");
            m_liveTable->item(row, 1)->setBackground(QBrush(QColor(255, 255, 200)));
        }
    }
    m_liveChecker->checkAll(top);
}

// === Настройки приложения ===

void MainWindow::onAppAutostartToggled(bool checked)
{
    bool ok = checked ? Autostart::enableProgramOnly() : Autostart::disable();
    if (!ok) {
        const QString err = Autostart::lastError();
        appendLog("Ошибка автозапуска: " + err);
        QMessageBox::warning(this, "Не удалось настроить автозапуск",
            "Системный планировщик задач отказался выполнить операцию.\n\n"
            "Причина: " + (err.isEmpty() ? QString("неизвестна") : err) + "\n\n"
            "Скорее всего программа запущена без прав администратора.");
        // Откатить чекбокс назад
        m_chkAppAutostart->blockSignals(true);
        m_chkAppAutostart->setChecked(!checked);
        m_chkAppAutostart->blockSignals(false);
        return;
    }
    appendLog(checked ? "Автозапуск программы включён" : "Автозапуск программы отключён");
    refreshAutostartUi();
}

void MainWindow::onMinimizeToTrayToggled(bool checked)
{
    m_settings.minimizeToTray = checked;
    m_settings.save();
}

void MainWindow::onCheckUpdatesToggled(bool checked)
{
    m_settings.checkUpdates = checked;
    m_settings.save();
    if (checked) {
        // Если включили — сразу проверим
        QTimer::singleShot(500, this, [this]() { m_updater->fetchLatest(); });
    }
}

void MainWindow::onNotifyOnUpdateToggled(bool checked)
{
    m_settings.notifyOnUpdate = checked;
    m_settings.save();
}

void MainWindow::onCheckUpdatesNow()
{
    appendLog("Проверка обновлений...");
    m_updater->fetchLatest();
}

void MainWindow::onLatestVersionInfo(const QString &tag, const QString &url)
{
    Q_UNUSED(url);
    m_settings.lastUpdateCheck = QDateTime::currentDateTime();

    const QString prevKnown = m_settings.latestKnownVersion;
    m_settings.latestKnownVersion = tag;
    m_settings.save();

    if (m_remoteVersionLabel)
        m_remoteVersionLabel->setText(tag);

    const QString local = Updater::detectLocalVersion(m_settings.zapretDir);
    if (m_localVersionLabel)
        m_localVersionLabel->setText(local.isEmpty() ? "не определена" : local);

    appendLog(QString("Последний релиз zapret на GitHub: %1").arg(tag));

    // Обновляем кнопку «Скачать» / «Обновить» / скрыта
    refreshUpdateButton();

    // Уведомление в трее: только если есть обновление, оно ещё не показывалось,
    // и опция включена.
    const bool isNewer = !local.isEmpty() && local != tag;
    const bool alreadyNotified = (prevKnown == tag);

    if (isNewer && !alreadyNotified && m_settings.notifyOnUpdate
        && m_tray && m_tray->isVisible())
    {
        m_tray->showMessage(
            "Доступно обновление zapret",
            QString("Установлено: %1\nДоступно: %2\n\n"
                    "Откройте программу и нажмите «Обновить»").arg(local, tag),
            QSystemTrayIcon::Information,
            8000
        );
    }
}
