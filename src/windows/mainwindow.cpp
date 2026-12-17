
#include "mainwindow.h"

#include "chartwidget.h"
#include "converterform.h"
#include "dbmanager.h"
#include "fadedialog.h"
#include "historydialog.h"
#include "hotkeyfilter.h"
#include "importmanager.h"
#include "exporter.h"
#include "filestorage.h"
#include "ratedelegate.h"
#include "ratemodel.h"
#include "ratesync.h"
#include "sampledata.h"
#include "platformservices.h"
#include "settings.h"
#include "spinner.h"

#include <QAction>
#include <QCloseEvent>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHostAddress>
#include <QHostInfo>
#include <QInputDialog>
#include <QFutureWatcher>
#include <QProgressBar>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>
#include <QApplication>
#include <QKeySequence>
#include <QDate>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSortFilterProxyModel>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QToolBar>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Конвертер валют"));
    setMinimumSize(MIN_WIDTH, MIN_HEIGHT);
    resize(START_WIDTH, START_HEIGHT);
    // Размер и положение окна с прошлого запуска; при первом запуске остаётся размер по умолчанию
    const QByteArray geometry = Settings::windowGeometry();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);

    createActions();
    createMenus();
    createToolBar();
    createStatusBar();
    createCentralWidget();
    setupPlatform();

    setupImport();
    setupApi();
    setupAutosave();
    setupSync();
    setupWatcher();

    // Оверлей-уведомление живёт поверх окна и скрыто до первого показа
    m_notification = new NotificationWidget(this);

    // Фильтр на qApp видит клавиши раньше всех и работает при любом фокусе.
    // У действия «Найти» нет собственного shortcut, чтобы сочетание не сработало дважды
    m_hotkeyFilter = new HotkeyFilter(this);
    qApp->installEventFilter(m_hotkeyFilter);
    connect(m_hotkeyFilter, &HotkeyFilter::findRequested, this, &MainWindow::onFind);

    // Таймер для периодического обновления курсов
    m_ratesTimer = new QTimer(this);
    m_ratesTimer->setInterval(RATES_TICK_MS);

    // Каждую минуту обновляем возраст данных в статус-баре и решаем, пора ли грузить курсы
    connect(m_ratesTimer, &QTimer::timeout, this, [this]() {
        updateDataLabel();
        maybeAutoRefresh();
    });

    // Запуск таймера
    m_ratesTimer->start();

    // При запуске курсы обновляются сразу, если сохранённые устарели
    QTimer::singleShot(STARTUP_REFRESH_DELAY_MS, this, &MainWindow::maybeAutoRefresh);
}

MainWindow::~MainWindow() = default;

void MainWindow::createActions()
{
    // Родитель this => действия удалятся вместе с окном
    m_newAction = new QAction(tr("&Новая конвертация"), this);
    m_newAction->setShortcuts(QKeySequence::New);
    // Контекст приложения: сочетание работает при любом фокусе (аналог QShortcut из ЛР7)
    m_newAction->setShortcutContext(Qt::ApplicationShortcut);
    connect(m_newAction, &QAction::triggered, this, &MainWindow::onNew);

    m_saveAction = new QAction(tr("&Сохранить"), this);
    m_saveAction->setShortcuts(QKeySequence::Save);
    m_saveAction->setShortcutContext(Qt::ApplicationShortcut);
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::onSave);

    m_journalAction = new QAction(tr("&Журнал конвертаций…"), this);
    m_journalAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+J")));
    connect(m_journalAction, &QAction::triggered, this, &MainWindow::onShowJournal);

    m_autoUpdateAction = new QAction(tr("&Автоматически обновлять курсы"), this);
    m_autoUpdateAction->setCheckable(true);
    m_autoUpdateAction->setChecked(Settings::autoUpdate());
    connect(m_autoUpdateAction, &QAction::toggled, this, [](bool on) { Settings::setAutoUpdate(on); });

    m_syncAction = new QAction(tr("&Синхронизация между экземплярами"), this);
    m_syncAction->setCheckable(true);   // переключатель «включена / выключена»
    connect(m_syncAction, &QAction::toggled, this, &MainWindow::onToggleSync);
    m_discoverAction = new QAction(tr("&Найти узлы в сети"), this);
    connect(m_discoverAction, &QAction::triggered, this, &MainWindow::onDiscoverPeers);
    m_connectAction = new QAction(tr("&Подключиться к узлу…"), this);
    connect(m_connectAction, &QAction::triggered, this, &MainWindow::onConnectPeer);
    m_sendAllAction = new QAction(tr("&Отправить курсы узлам"), this);
    connect(m_sendAllAction, &QAction::triggered, this, &MainWindow::onSendAllRates);

    m_compareAction = new QAction(tr("&Сравнить форматы журнала…"), this);
    connect(m_compareAction, &QAction::triggered, this, &MainWindow::onCompareFormats);

    m_quitAction = new QAction(tr("&Выход"), this);
    m_quitAction->setShortcuts(QKeySequence::Quit);
    connect(m_quitAction, &QAction::triggered, this, [this] {
        if (isHidden())
            restoreFromTray();
        close();
    });

    m_refreshAction = new QAction(tr("&Обновить курсы"), this);
    connect(m_refreshAction, &QAction::triggered,
            this, &MainWindow::onRefreshRates);

    m_deleteAction = new QAction(tr("&Удалить курс"), this);
    m_deleteAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    m_deleteAction->setEnabled(false);   // активно только при выделенной строке
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::onDeleteRate);

    m_importCsvAction = new QAction(tr("&CSV (в фоновом потоке)…"), this);
    connect(m_importCsvAction, &QAction::triggered, this, &MainWindow::onImportCsv);

    m_importJsonAction = new QAction(tr("&JSON…"), this);
    connect(m_importJsonAction, &QAction::triggered, this, &MainWindow::onImportJson);
    m_importBinaryAction = new QAction(tr("&Бинарный файл (.ccb)…"), this);
    connect(m_importBinaryAction, &QAction::triggered, this, &MainWindow::onImportBinary);

    m_exportCsvAction = new QAction(tr("&CSV…"), this);
    connect(m_exportCsvAction, &QAction::triggered, this, &MainWindow::onExportCsv);
    m_exportJsonAction = new QAction(tr("&JSON…"), this);
    connect(m_exportJsonAction, &QAction::triggered, this, &MainWindow::onExportJson);
    m_exportBinaryAction = new QAction(tr("&Бинарный файл (.ccb)…"), this);
    connect(m_exportBinaryAction, &QAction::triggered, this, &MainWindow::onExportBinary);

    m_generateAction = new QAction(tr("Создать &тестовый файл для импорта…"), this);
    connect(m_generateAction, &QAction::triggered, this, &MainWindow::onGenerateSample);

    // Табуляция в тексте показывает подсказку сочетания, не назначая его
    const auto find = QKeySequence::keyBindings(QKeySequence::Find);
    const QString hint = find.isEmpty() ? QString() :
        QLatin1Char('\t') + find.first().toString(QKeySequence::NativeText);
    m_findAction = new QAction(tr("&Найти курс") + hint, this);
    connect(m_findAction, &QAction::triggered, this, &MainWindow::onFind);

    m_aboutAction = new QAction(tr("&О программе"), this);
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::onAbout);
}

void MainWindow::createMenus()
{
    // menuBar()->addMenu() создаёт меню с родителем menuBar
    QMenu *fileMenu = menuBar()->addMenu(tr("&Файл"));
    fileMenu->addAction(m_newAction);
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_journalAction);
    fileMenu->addSeparator();
    QMenu *importMenu = fileMenu->addMenu(tr("&Импорт"));
    importMenu->addAction(m_importCsvAction);
    importMenu->addAction(m_importJsonAction);
    importMenu->addAction(m_importBinaryAction);
    QMenu *exportMenu = fileMenu->addMenu(tr("&Экспорт"));
    exportMenu->addAction(m_exportCsvAction);
    exportMenu->addAction(m_exportJsonAction);
    exportMenu->addAction(m_exportBinaryAction);
    exportMenu->addSeparator();
    QMenu *journalExportMenu = exportMenu->addMenu(tr("Журнал конвертаций"));
    QMenu *journalImportMenu = importMenu->addMenu(tr("Журнал конвертаций"));
    importMenu->insertSeparator(journalImportMenu->menuAction());
    // Три формата: действия создаются в цикле, формат передаётся в слот через лямбду
    for (ExchangeIO::Format format : {ExchangeIO::Format::Json, ExchangeIO::Format::Xml,
                                      ExchangeIO::Format::Csv}) {
        const QString name = ExchangeIO::formatName(format) + QStringLiteral("…");
        journalExportMenu->addAction(name, this, [this, format] { exportJournal(format); });
        journalImportMenu->addAction(name, this, [this, format] { importJournal(format); });
    }
    fileMenu->addAction(m_generateAction);
    fileMenu->addAction(m_compareAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_quitAction);

    QMenu *ratesMenu = menuBar()->addMenu(tr("&Курсы"));
    ratesMenu->addAction(m_refreshAction);
    ratesMenu->addAction(m_autoUpdateAction);
    ratesMenu->addAction(m_findAction);
    ratesMenu->addAction(m_deleteAction);

    QMenu *netMenu = menuBar()->addMenu(tr("&Сеть"));
    netMenu->addAction(m_syncAction);
    netMenu->addSeparator();
    netMenu->addAction(m_discoverAction);
    netMenu->addAction(m_connectAction);
    netMenu->addAction(m_sendAllAction);

    QMenu *viewMenu = menuBar()->addMenu(tr("&Вид"));
    m_hideToTrayAction = viewMenu->addAction(tr("Свернуть в системный лоток"));
    connect(viewMenu, &QMenu::aboutToShow, this, [this] {
        m_hideToTrayAction->setEnabled(m_platform->trayAvailable());
    });
    connect(m_hideToTrayAction, &QAction::triggered, this, [this] {
        if (m_platform->showTray(m_trayMenu)) {
            hide();
        } else {
            notify(tr("Системный лоток недоступен"), NotificationWidget::Kind::Warning);
        }
    });

    QMenu *helpMenu = menuBar()->addMenu(tr("&Справка"));
    helpMenu->addAction(tr("Сведения о платформе…"), this, &MainWindow::showPlatformReport);
    helpMenu->addAction(tr("Проверить системное уведомление"), this, [this] {
        m_platform->showTray(m_trayMenu);
        const QString message = tr("Проверочное уведомление конвертера валют");
        m_platform->notify(windowTitle(), message);
        notify(message);
    });
    QAction *shortcuts = helpMenu->addAction(tr("Сочетания клавиш"), this,
                                             &MainWindow::showShortcuts);
    shortcuts->setShortcuts(QKeySequence::HelpContents);
    helpMenu->addAction(m_aboutAction);
}

void MainWindow::setupPlatform()
{
    QIcon icon = QIcon::fromTheme(QStringLiteral("accessories-calculator"));
    if (icon.isNull())
        icon = style()->standardIcon(QStyle::SP_ComputerIcon);
    if (windowIcon().isNull())
        setWindowIcon(icon);
    else
        icon = windowIcon();

    m_platform = new PlatformServices(icon, this);
    m_trayMenu = new QMenu(this);
    m_trayMenu->addAction(tr("Показать окно"), this, &MainWindow::restoreFromTray);
    m_trayMenu->addAction(m_quitAction);
    m_platform->showTray(m_trayMenu);
    m_hideToTrayAction->setEnabled(m_platform->trayAvailable());

    connect(m_platform->trayIcon(), &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                    restoreFromTray();
            });

    // Если оболочка перезапустилась или убрала лоток, не оставляем окно недоступным.
    auto *trayWatch = new QTimer(this);
    connect(trayWatch, &QTimer::timeout, this, [this] {
        if (isHidden() && !m_platform->trayAvailable())
            restoreFromTray();
    });
    trayWatch->start(2000);
}

void MainWindow::restoreFromTray()
{
    if (isMinimized())
        showNormal();
    else
        show();
    raise();
    activateWindow();
}

void MainWindow::showPlatformReport()
{
    const QString report = m_platform->report(dataFilePath());
    QMessageBox dialog(QMessageBox::Information, tr("Сведения о платформе"), report,
                       QMessageBox::Close, this);
    dialog.setTextFormat(Qt::PlainText);
    auto *saveButton = dialog.addButton(tr("Сохранить отчёт…"), QMessageBox::ActionRole);
    dialog.exec();
    if (dialog.clickedButton() != saveButton)
        return;

    const QString path = chooseExportPath(tr("Сохранить сведения о платформе"),
                                          tr("Сведения о платформе.txt"),
                                          tr("Текстовые файлы (*.txt)"), QStringLiteral("txt"));
    if (path.isEmpty())
        return;
    QString error;
    if (!PlatformServices::saveReport(path, report, &error))
        warn(error);
    else
        notify(tr("Сведения о платформе сохранены"));
}

void MainWindow::showShortcuts()
{
    const auto find = QKeySequence::keyBindings(QKeySequence::Find);
    QStringList shortcuts;
    for (QAction *action : {m_newAction, m_saveAction, m_journalAction, m_deleteAction, m_quitAction}) {
        if (!action->shortcut().isEmpty()) {
            QString title = action->text();
            title.remove(QLatin1Char('&'));
            shortcuts << tr("%1: %2").arg(title, action->shortcut().toString(QKeySequence::NativeText));
        }
    }
    if (!find.isEmpty())
        shortcuts << tr("Найти курс: %1").arg(find.first().toString(QKeySequence::NativeText));
    QMessageBox::information(this, tr("Сочетания клавиш"), shortcuts.join(QLatin1Char('\n')));
}

void MainWindow::createToolBar()
{
    // addToolBar() создаёт панель с родителем this
    QToolBar *toolBar = addToolBar(tr("Основная"));
    toolBar->setObjectName("MainToolBar");
    toolBar->addAction(m_newAction);
    toolBar->addAction(m_saveAction);
    toolBar->addAction(m_refreshAction);
    toolBar->addAction(m_deleteAction);
}

void MainWindow::createStatusBar()
{
    m_dataLabel = new QLabel(this);   // текст задаёт updateDataLabel() по числу курсов
    statusBar()->addPermanentWidget(m_dataLabel);
    m_syncLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_syncLabel);

    // Панель фонового импорта: появляется только пока идёт работа
    m_importPanel = new QWidget(this);
    auto *panelLayout = new QHBoxLayout(m_importPanel);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    m_importSpinner = new SpinnerWidget(SPINNER_SIZE, m_importPanel);
    m_importProgress = new QProgressBar(m_importPanel);
    m_importProgress->setRange(0, 100);
    m_importProgress->setFixedSize(PROGRESS_WIDTH, PROGRESS_HEIGHT);
    auto *cancelButton = new QPushButton(tr("Отмена"), m_importPanel);
    cancelButton->setObjectName(QStringLiteral("importCancelButton"));
    cancelButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);   // не растягивать по статус-бару
    panelLayout->addWidget(m_importSpinner);
    panelLayout->addWidget(m_importProgress);
    panelLayout->addWidget(cancelButton);
    statusBar()->addPermanentWidget(m_importPanel);
    m_importPanel->hide();
    statusBar()->showMessage(tr("Готово"), STATUS_TIMEOUT_MS);
}

void MainWindow::createCentralWidget()
{
    // Модель создаётся с родителем this и наполняется тестовыми данными
    // (позже курсы будут грузиться из SQLite и API ЦБ)
    m_model = new RateModel(this);
    loadInitialData();

    // Прокси-модель фильтрует строки по роли SearchRole, не меняя сами данные
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(RateModel::SearchRole);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

    // Слева форма конвертации, справа список курсов; граница двигается мышью
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter = splitter;
    auto *left = new QWidget;   // родителя назначит splitter при addWidget()
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    m_converterForm = new ConverterForm(m_model, left);
    m_chart = new ChartWidget(left);
    leftLayout->addWidget(m_converterForm);
    leftLayout->addWidget(m_chart, /*stretch=*/1);   // график забирает свободную высоту

    splitter->addWidget(left);
    splitter->addWidget(createRatesPanel());
    splitter->setStretchFactor(0, FORM_STRETCH);
    splitter->setStretchFactor(1, LIST_STRETCH);
    splitter->setChildrenCollapsible(false);   // ни одна панель не схлопывается в ноль
    const QByteArray splitterState = Settings::splitterState();
    if (!splitterState.isEmpty())
        splitter->restoreState(splitterState);   // положение границы панелей с прошлого раза

    setCentralWidget(splitter);   // окно становится владельцем виджета

    // График следует за текущей строкой списка; пересчитывается при правке курса
    connect(m_rateView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::updateChart);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &MainWindow::updateChart);
    // «В журнал» / Enter в поле суммы: запись конвертации в базу
    connect(m_converterForm, &ConverterForm::conversionLogged, this, &MainWindow::onConversionLogged);
    // Причина блокировки ввода в поле суммы показывается в статус-баре
    connect(m_converterForm, &ConverterForm::inputBlocked, this, [this](const QString &reason) {
        statusBar()->showMessage(tr("Ввод заблокирован: %1").arg(reason), STATUS_TIMEOUT_MS);
    });
    // Выбор исходной валюты в форме выделяет её в списке -> меняется график
    connect(m_converterForm, &ConverterForm::fromRowChanged, this, [this](int row) {
        m_rateView->setCurrentIndex(m_proxy->mapFromSource(m_model->index(row)));
    });
    // Наведение на точку графика показывает значение в статус-баре
    connect(m_chart, &ChartWidget::pointHovered, this, [this](const QDate &date, double value) {
        statusBar()->showMessage(tr("%1: %2 ₽").arg(date.toString(QStringLiteral("dd.MM.yyyy")))
                                     .arg(value, 0, 'f', 4));
    });
    connect(m_chart, &ChartWidget::hoverCleared, statusBar(), &QStatusBar::clearMessage);

    // Стартовое состояние: выделена исходная валюта формы
    m_rateView->setCurrentIndex(m_proxy->mapFromSource(
        m_model->index(m_model->indexOfCode(m_converterForm->fromCode()))));
}

// Строка модели-источника для текущего элемента списка (список показывает прокси)
int MainWindow::currentRow() const
{
    const QModelIndex current = m_rateView->currentIndex();
    return current.isValid() ? m_proxy->mapToSource(current).row() : -1;
}

namespace {
// Рубль обязан быть в списке: от него считаются все остальные курсы
void ensureBaseCurrency(QList<Rate> *rates)
{
    for (const Rate &r : *rates) {
        if (r.code == Currency::BASE_CODE)
            return;
    }
    rates->prepend({Currency::BASE_CODE, QStringLiteral("Российский рубль"), 1.0, QDate::currentDate()});
}
}

// Читает файл данных прежних версий (JSON); true — курсы загружены в модель
bool MainWindow::loadFromJsonFile()
{
    const QString path = FileStorage::defaultJsonPath();
    if (!QFile::exists(path))
        return false;

    QList<Rate> rates;
    QString error;
    if (FileStorage::loadJson(path, &rates, &error)) {
        ensureBaseCurrency(&rates);
        m_model->setRates(rates);
        qDebug() << "[STORAGE] восстановлено курсов:" << rates.size() << "из" << path;
        return true;
    }
    // Повреждённый файл сохраняем рядом, иначе автосохранение его затрёт
    qWarning() << "[STORAGE] не удалось прочитать" << path << ":" << error;
    QFile::remove(path + QStringLiteral(".bad"));
    QFile::copy(path, path + QStringLiteral(".bad"));
    QTimer::singleShot(0, this, [this, error] {
        notify(tr("Сохранённые данные не прочитаны (%1)").arg(error),
               NotificationWidget::Kind::Warning);
    });
    return false;
}

void MainWindow::loadInitialData()
{
    m_db = std::make_unique<DbManager>();
    QString dbError;
    if (!m_db->open(&dbError) || !m_db->ensureSchema(&dbError)) {
        // База недоступна (права, диск, драйвер): приложение не падает, а работает
        // с файлом данных, как в предыдущих версиях
        qWarning().noquote() << "[DB]" << dbError;
        m_db.reset();
        QTimer::singleShot(0, this, [this] {
            notify(tr("База данных недоступна, курсы хранятся в файле JSON"),
                   NotificationWidget::Kind::Warning);
        });
        if (!loadFromJsonFile())
            m_model->setRates(SampleData::rates());
        return;
    }

    QList<Rate> rates;
    QString error;
    if (m_db->loadRates(&rates, &error) && !rates.isEmpty()) {
        ensureBaseCurrency(&rates);
        m_model->setRates(rates);
        qDebug() << "[DB] восстановлено курсов:" << rates.size();
        return;
    }
    if (!error.isEmpty())
        qWarning().noquote() << "[DB]" << error;

    // База пуста: переносим данные из файла прежних версий, если он есть
    if (loadFromJsonFile()) {
        if (m_db->replaceRates(m_model->rates(), &error)) {
            const QString legacy = FileStorage::defaultJsonPath();
            QFile::remove(legacy + QStringLiteral(".migrated"));
            QFile::rename(legacy, legacy + QStringLiteral(".migrated"));   // файл больше не нужен
            QTimer::singleShot(0, this, [this] {
                notify(tr("Данные перенесены из файла JSON в базу SQLite"));
            });
        }
        return;
    }

    // Первый запуск: стартовый набор записываем в базу
    m_model->setRates(SampleData::rates());
    m_db->replaceRates(m_model->rates(), &error);
}

QString MainWindow::dataFilePath() const
{
    return m_db ? m_db->path() : FileStorage::defaultJsonPath();
}

QDateTime MainWindow::lastOwnWrite() const
{
    return m_db ? m_db->lastWriteTime() : m_lastSaveTime;
}

bool MainWindow::saveData(QString *error)
{
    if (m_db) {
        // Все курсы одной транзакцией: либо записаны целиком, либо остаётся прежний набор
        return m_db->replaceRates(m_model->rates(), error);
    }

    const QString path = FileStorage::defaultJsonPath();
    if (!FileStorage::saveJson(path, m_model->rates(), error))
        return false;

    // Запоминаем время своей записи, чтобы отличать её от правок другой программой.
    // Атомарная замена файла снимает наблюдение, поэтому путь добавляем заново
    m_lastSaveTime = QFileInfo(path).lastModified();
    if (m_watcher && !m_watcher->files().contains(path))
        m_watcher->addPath(path);
    return true;
}

void MainWindow::setupWatcher()
{
    m_watcher = new QFileSystemWatcher(this);
    const QString path = dataFilePath();
    if (QFile::exists(path)) {
        if (!m_db)
            m_lastSaveTime = QFileInfo(path).lastModified();
        m_watcher->addPath(path);
    }
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &MainWindow::onDataFileChanged);
}

void MainWindow::onDataFileChanged(const QString &path)
{
    const QFileInfo info(path);
    if (info.exists()) {
        // После замены файла наблюдение могло слететь: восстанавливаем
        if (!m_watcher->files().contains(path))
            m_watcher->addPath(path);
        if (info.lastModified() == lastOwnWrite())
            return;   // это наша собственная запись, пугать пользователя не нужно
        notify(tr("Файл данных изменён другой программой. При следующем сохранении он будет перезаписан"),
               NotificationWidget::Kind::Warning);
    } else {
        notify(tr("Файл данных удалён. Он будет создан заново при сохранении"),
               NotificationWidget::Kind::Warning);
    }
    qDebug() << "[WATCH] файл данных изменён извне:" << path;
}

void MainWindow::setupAutosave()
{
    // Одноразовый таймер перезапускается при каждом изменении: сохранение происходит
    // один раз после серии правок (например, после пакетного импорта), а не на каждую
    m_autosaveTimer = new QTimer(this);
    m_autosaveTimer->setSingleShot(true);
    m_autosaveTimer->setInterval(AUTOSAVE_DELAY_MS);
    connect(m_autosaveTimer, &QTimer::timeout, this, [this] {
        QString error;
        if (saveData(&error))
            statusBar()->showMessage(tr("Данные сохранены автоматически"), STATUS_TIMEOUT_MS);
        else
            notify(tr("Автосохранение не удалось: %1").arg(error), NotificationWidget::Kind::Warning);
    });

    // Подпись в статус-баре следует за размером модели
    auto updateCount = [this] { updateDataLabel(); };
    connect(m_model, &QAbstractItemModel::rowsInserted, this, updateCount);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, updateCount);
    connect(m_model, &QAbstractItemModel::modelReset, this, updateCount);
    updateDataLabel();

    // Любое изменение модели запускает отсчёт заново
    auto schedule = [this] { m_autosaveTimer->start(); };
    connect(m_model, &QAbstractItemModel::rowsInserted, this, schedule);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, schedule);
    connect(m_model, &QAbstractItemModel::dataChanged, this, schedule);
    connect(m_model, &QAbstractItemModel::modelReset, this, schedule);
}

// Панель со списком курсов: Model-View + делегат (ЛР5)
QWidget *MainWindow::createRatesPanel()
{
    auto *panel = new QWidget;   // родителя назначит splitter при addWidget()
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN);

    layout->addWidget(new QLabel(tr("<b>Курсы валют</b>"), panel));

    m_searchEdit = new QLineEdit(panel);
    const auto find = QKeySequence::keyBindings(QKeySequence::Find);
    m_searchEdit->setPlaceholderText(find.isEmpty() ? tr("Поиск по коду или названию") :
        tr("Поиск по коду или названию (%1)").arg(find.first().toString(QKeySequence::NativeText)));
    m_searchEdit->setClearButtonEnabled(true);
    layout->addWidget(m_searchEdit);

    m_rateView = new QListView(panel);
    m_rateView->setModel(m_proxy);   // список показывает отфильтрованное представление
    m_rateView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_rateView->setEditTriggers(QAbstractItemView::DoubleClicked);   // правка по двойному клику
    m_rateView->setItemDelegate(new RateDelegate(m_rateView));       // родитель = view
    layout->addWidget(m_rateView, /*stretch=*/1);                    // список тянется по высоте

    // Строка добавления курса: код, название, значение и кнопка
    auto *inputRow = new QHBoxLayout();
    m_codeInput = new QLineEdit(panel);
    m_codeInput->setPlaceholderText(tr("Код"));
    m_codeInput->setFixedWidth(CODE_FIELD_WIDTH);
    m_codeInput->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[A-Za-z]{3}")), m_codeInput));
    m_nameInput = new QLineEdit(panel);
    m_nameInput->setPlaceholderText(tr("Название (необязательно)"));
    inputRow->addWidget(m_codeInput);
    inputRow->addWidget(m_nameInput, /*stretch=*/1);   // название тянется
    layout->addLayout(inputRow);

    auto *valueRow = new QHBoxLayout();
    m_valueInput = new QDoubleSpinBox(panel);
    m_valueInput->setDecimals(RATE_DECIMALS);
    m_valueInput->setRange(RATE_MIN, RATE_MAX);
    m_valueInput->setValue(1.0);
    m_valueInput->setSuffix(tr(" ₽"));
    m_addButton = new QPushButton(tr("Добавить"), panel);
    valueRow->addWidget(m_valueInput, /*stretch=*/1);
    valueRow->addWidget(m_addButton);
    layout->addLayout(valueRow);

    auto *deleteButton = new QPushButton(tr("Удалить выделенный курс"), panel);
    connect(deleteButton, &QPushButton::clicked, m_deleteAction, &QAction::trigger);
    connect(m_deleteAction, &QAction::changed, deleteButton,
            [this, deleteButton] { deleteButton->setEnabled(m_deleteAction->isEnabled()); });
    deleteButton->setEnabled(false);
    layout->addWidget(deleteButton);

    // Доступность удаления зависит от текущей строки списка
    connect(m_rateView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::updateDeleteState);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::onSearchTextChanged);

    connect(m_addButton, &QPushButton::clicked, this, &MainWindow::onAddRate);
    connect(m_codeInput, &QLineEdit::returnPressed, this, &MainWindow::onAddRate);

    return panel;
}

void MainWindow::notify(const QString &text, NotificationWidget::Kind kind)
{
    // Верхняя граница центральной области: уведомление не закрывает меню и панель
    const int top = centralWidget()->mapTo(this, QPoint(0, 0)).y() + NOTIFY_MARGIN;
    m_notification->showAnimated(text, kind, top);
}

void MainWindow::onNew()
{
    m_converterForm->reset();   // очистить сумму и вернуть фокус в поле ввода
    statusBar()->showMessage(tr("Новая конвертация"), STATUS_TIMEOUT_MS);
}

// Заглушка: однажды здесь появится загрузка курсов
QString MainWindow::ageText(const QDateTime &time)
{
    const qint64 seconds = time.secsTo(QDateTime::currentDateTime());
    if (seconds < 60)
        return tr("только что");
    if (seconds < 3600)
        return tr("%1 мин назад").arg(seconds / 60);
    if (seconds < 86400)
        return tr("%1 ч назад").arg(seconds / 3600);
    return tr("%1 дн. назад").arg(seconds / 86400);
}

bool MainWindow::ratesAreStale() const
{
    const QDateTime last = Settings::lastUpdate();
    return !last.isValid() || last.secsTo(QDateTime::currentDateTime()) >= RATES_MAX_AGE_SEC;
}

void MainWindow::updateDataLabel()
{
    const QDateTime last = Settings::lastUpdate();
    const QString source = last.isValid() ? tr("ЦБ РФ, %1").arg(ageText(last))
                                          : tr("тестовые данные");
    m_dataLabel->setText(tr("Курсов: %1 · %2").arg(m_model->rowCount()).arg(source));
    m_dataLabel->setToolTip(last.isValid()
                                ? tr("Последнее обновление: %1").arg(last.toString(QStringLiteral("dd.MM.yyyy HH:mm")))
                                : tr("Курсы ещё не загружались из сети"));
}

void MainWindow::maybeAutoRefresh()
{
    // Условия по порядку: разрешено пользователем, ничего не идёт, данные устарели,
    // и с прошлой попытки прошёл срок (иначе без сети сообщение об ошибке повторялось бы каждую минуту)
    if (!Settings::autoUpdate() || busy() || !ratesAreStale())
        return;
    const QDateTime now = QDateTime::currentDateTime();
    if (m_lastAttempt.isValid() && m_lastAttempt.secsTo(now) < RATES_MAX_AGE_SEC)
        return;
    m_lastAttempt = now;
    onRefreshRates();
}

void MainWindow::setupApi()
{
    m_api = new ApiClient(this);
    connect(m_api, &ApiClient::snapshotReady, this, &MainWindow::onApiSnapshot);
    connect(m_api, &ApiClient::progressChanged, this, [this](int loaded, int estimated) {
        m_importProgress->setValue(estimated > 0 ? loaded * 100 / estimated : 0);
    });
    connect(m_api, &ApiClient::finished, this, &MainWindow::onApiFinished);
    connect(m_api, &ApiClient::failed, this, &MainWindow::onApiFailed);
    connect(m_api, &ApiClient::cancelled, this, &MainWindow::onApiCancelled);
}

bool MainWindow::busy() const
{
    return m_importManager->isRunning() || m_api->isBusy();
}

void MainWindow::beginBusy()
{
    m_importProgress->setValue(0);
    m_importPanel->show();
    m_importSpinner->startSpin();
    m_importSpinner->fadeIn();
}

void MainWindow::endBusy()
{
    m_importSpinner->fadeOut();   // панель скроется по сигналу fadedOut, если больше ничего не идёт
}

void MainWindow::onCancelBusy()
{
    m_importManager->cancel();
    m_api->cancel();
}

void MainWindow::onRefreshRates()
{
    if (busy()) {
        statusBar()->showMessage(tr("Дождитесь окончания текущей операции"), STATUS_TIMEOUT_MS);
        return;
    }
    m_apiDays = 0;
    m_apiNewCurrencies = 0;
    m_refreshAction->setEnabled(false);
    beginBusy();
    statusBar()->showMessage(tr("Загрузка курсов ЦБ РФ…"));
    m_api->fetch(HISTORY_DAYS);   // вернётся сразу: ответы придут сигналами
}

void MainWindow::onApiSnapshot(const DailySnapshot &snapshot)
{
    // Первый ответ цепочки — самые свежие курсы: они попадают в список и в модель.
    // Остальные дни нужны только графику и записываются в историю
    if (m_apiDays == 0) {
        m_apiLatest = snapshot.date;
        m_apiNewCurrencies = m_model->upsertRates(snapshot.rates).added;
        Settings::setLastUpdate(QDateTime::currentDateTime());   // свежие курсы уже в списке
        updateDataLabel();
    }
    ++m_apiDays;
    if (m_db) {
        QString error;
        if (!m_db->saveSnapshot(snapshot.date, snapshot.rates, &error))
            qWarning().noquote() << "[DB]" << error;
    }
}

void MainWindow::onApiFinished()
{
    m_refreshAction->setEnabled(true);
    endBusy();
    updateChart();   // график подхватывает свежую историю из базы
    statusBar()->clearMessage();
    const QString message = tr("Курсы ЦБ РФ на %1: новых валют %2, дней истории %3")
                                .arg(m_apiLatest.toString(QStringLiteral("dd.MM.yyyy")))
                                .arg(m_apiNewCurrencies).arg(m_apiDays);
    if (isVisible())
        notify(message);
    else
        m_platform->notify(windowTitle(), message);
}

void MainWindow::onApiFailed(const QString &message)
{
    m_refreshAction->setEnabled(true);
    endBusy();
    statusBar()->clearMessage();
    if (m_apiDays > 0)
        updateChart();   // часть данных уже получена и записана
    // Без новых данных остаются сохранённые: сообщаем, насколько они свежие
    const QDateTime last = Settings::lastUpdate();
    const QString tail = (m_apiDays == 0 && last.isValid())
            ? tr(". Используются сохранённые курсы (%1)").arg(ageText(last))
            : QString();
    notify(tr("Не удалось обновить курсы: %1%2").arg(message, tail), NotificationWidget::Kind::Warning);
}

void MainWindow::onApiCancelled()
{
    m_refreshAction->setEnabled(true);
    endBusy();
    statusBar()->clearMessage();
    if (m_apiDays > 0)
        updateChart();
    notify(tr("Загрузка курсов отменена"), NotificationWidget::Kind::Warning);
}

void MainWindow::onAddRate()
{
    const QString code = m_codeInput->text().trimmed().toUpper();
    if (!m_codeInput->hasAcceptableInput()) {
        statusBar()->showMessage(tr("Код валюты должен состоять из 3 латинских букв"),
                                 STATUS_TIMEOUT_MS);
        m_codeInput->setFocus();
        return;
    }

    Rate rate;
    rate.code = code;
    rate.name = m_nameInput->text().trimmed().isEmpty() ? code : m_nameInput->text().trimmed();
    rate.value = m_valueInput->value();
    rate.date = QDate::currentDate();

    // Изменяем модель, а не view: список обновится сам по сигналам модели
    if (!m_model->addRate(rate)) {
        statusBar()->showMessage(tr("Валюта %1 уже есть в списке").arg(code), STATUS_TIMEOUT_MS);
        return;
    }

    m_codeInput->clear();
    m_nameInput->clear();
    m_valueInput->setValue(1.0);
    m_searchEdit->clear();   // сбросить поиск, чтобы новая строка точно была видна
    const QModelIndex added = m_proxy->mapFromSource(m_model->index(m_model->rowCount() - 1));
    m_rateView->setCurrentIndex(added);   // выделить и показать новую строку
    m_rateView->scrollTo(added);
    notify(tr("Добавлен курс %1").arg(code));
}

void MainWindow::updateDeleteState()
{
    const int row = currentRow();
    // Рубль — базовая валюта: без него пересчёт теряет смысл, удалять его нельзя
    const bool canDelete = row >= 0 && m_model->rate(row).code != Currency::BASE_CODE;
    m_deleteAction->setEnabled(canDelete);
}

void MainWindow::onSearchTextChanged(const QString &text)
{
    m_proxy->setFilterFixedString(text.trimmed());   // фильтрация без учёта регистра
    statusBar()->showMessage(text.trimmed().isEmpty()
                                 ? tr("Поиск сброшен")
                                 : tr("Найдено курсов: %1").arg(m_proxy->rowCount()),
                             STATUS_TIMEOUT_MS);
}

void MainWindow::onSave()
{
    m_autosaveTimer->stop();   // отложенное сохранение больше не нужно
    QString error;
    if (saveData(&error))
        notify(tr("Данные сохранены"));
    else
        notify(tr("Не удалось сохранить данные: %1").arg(error), NotificationWidget::Kind::Warning);
}

void MainWindow::onConversionLogged(const ConversionRecord &record)
{
    if (!m_db) {
        notify(tr("Журнал недоступен: база данных не открыта"), NotificationWidget::Kind::Warning);
        return;
    }
    QString error;
    if (!m_db->addConversions({record}, &error)) {
        warn(error);
        return;
    }
    notify(tr("В журнале: %1 %2 → %3 %4")
               .arg(record.amount, 0, 'f', 2).arg(record.from)
               .arg(record.result, 0, 'f', 2).arg(record.to));
}

void MainWindow::setupSync()
{
    m_sync = new RateSync(m_model, this);
    connect(m_sync, &RateSync::statusChanged, this, &MainWindow::updateSyncStatus);
    connect(m_sync, &RateSync::ratesApplied, this, [this](const QString &peerName, int count) {
        notify(tr("Синхронизация: от %1 получено курсов: %2").arg(peerName).arg(count));
    });
    connect(m_sync, &RateSync::deliveryFailed, this, [this](const QString &peerName) {
        notify(tr("Узел %1 не подтвердил получение курсов").arg(peerName),
               NotificationWidget::Kind::Warning);
    });
    connect(m_sync, &RateSync::problem, this, [this](const QString &message) {
        statusBar()->showMessage(tr("Сеть: %1").arg(message), STATUS_TIMEOUT_MS);
    });
    updateSyncStatus();

    // Если синхронизация была включена в прошлый раз, включаем её снова
    if (Settings::syncEnabled())
        QTimer::singleShot(0, this, [this] { m_syncAction->setChecked(true); });
}

void MainWindow::updateSyncStatus()
{
    const bool on = m_sync->isEnabled();
    m_discoverAction->setEnabled(on);
    m_connectAction->setEnabled(on);
    m_sendAllAction->setEnabled(on && m_sync->peerCount() > 0);

    if (!on) {
        m_syncLabel->setText(tr("Синхронизация: выкл"));
        m_syncLabel->setToolTip(QString());
        return;
    }
    m_syncLabel->setText(tr("Синхронизация: узлов %1").arg(m_sync->peerCount()));
    const QStringList peers = m_sync->peerDescriptions();
    m_syncLabel->setToolTip(tr("Этот экземпляр: порт %1\nУзлы: %2")
                                .arg(m_sync->transport()->chatPort())
                                .arg(peers.isEmpty() ? tr("не найдены") : peers.join(QLatin1String(", "))));
}

void MainWindow::onToggleSync(bool enabled)
{
    if (!enabled) {
        m_sync->disable();
        Settings::setSyncEnabled(false);
        notify(tr("Синхронизация выключена"));
        return;
    }
    QString error;
    if (!m_sync->enable(QHostInfo::localHostName(), &error)) {
        // Включить не удалось (порты заняты, нет прав): возвращаем переключатель обратно
        QSignalBlocker blocker(m_syncAction);
        m_syncAction->setChecked(false);
        Settings::setSyncEnabled(false);
        warn(error);
        updateSyncStatus();
        return;
    }
    Settings::setSyncEnabled(true);
    notify(tr("Синхронизация включена, порт %1").arg(m_sync->transport()->chatPort()));
}

void MainWindow::onDiscoverPeers()
{
    m_sync->transport()->discover();
    statusBar()->showMessage(tr("Поиск узлов в сети…"), STATUS_TIMEOUT_MS);
}

void MainWindow::onConnectPeer()
{
    const QStringList mine = UdpSync::localAddresses();
    bool ok = false;
    const QString text = QInputDialog::getText(
        this, tr("Подключение к узлу"),
        tr("Адрес другого экземпляра (адрес или адрес:порт).\n"
           "Этот экземпляр: %1, порт %2").arg(mine.isEmpty() ? tr("адрес не определён") : mine.first())
            .arg(m_sync->transport()->chatPort()),
        QLineEdit::Normal, QStringLiteral("127.0.0.1"), &ok);
    if (!ok || text.trimmed().isEmpty())
        return;

    // Разбор «адрес» или «адрес:порт»; порт пропущен — пробуем весь диапазон
    const QStringList parts = text.trimmed().split(QLatin1Char(':'));
    const QHostAddress address(parts.value(0));
    if (address.isNull()) {
        warn(tr("«%1» не похоже на IP-адрес").arg(parts.value(0)));
        return;
    }
    if (parts.size() > 1) {
        bool portOk = false;
        const int port = parts.at(1).toInt(&portOk);
        if (!portOk || port < 1 || port > 65535) {
            warn(tr("Некорректный порт: %1").arg(parts.at(1)));
            return;
        }
        m_sync->transport()->probe(address, quint16(port));
    } else {
        for (quint16 port = Protocol::CHAT_PORT_FIRST; port <= Protocol::CHAT_PORT_LAST; ++port) {
            if (address.isLoopback() && port == m_sync->transport()->chatPort())
                continue;   // самому себе не пишем
            m_sync->transport()->probe(address, port);
        }
    }
    statusBar()->showMessage(tr("Запрос отправлен: %1").arg(text.trimmed()), STATUS_TIMEOUT_MS);
}

void MainWindow::onSendAllRates()
{
    m_sync->sendAll();
    notify(tr("Курсы отправлены узлам: %1").arg(m_sync->peerCount()));
}

void MainWindow::onShowJournal()
{
    if (!m_db) {
        notify(tr("Журнал недоступен: база данных не открыта"), NotificationWidget::Kind::Warning);
        return;
    }
    // Диалог на стеке: его модель будет уничтожена раньше, чем закроется соединение
    HistoryDialog dialog(m_db->connection(), this);
    dialog.exec();
}

void MainWindow::exportJournal(ExchangeIO::Format format)
{
    if (!m_db) {
        notify(tr("Журнал недоступен: база данных не открыта"), NotificationWidget::Kind::Warning);
        return;
    }
    QList<ConversionRecord> records;
    QString error;
    if (!m_db->loadConversions(&records, &error)) {
        warn(error);
        return;
    }
    if (records.isEmpty()) {
        notify(tr("Журнал пуст: экспортировать нечего"), NotificationWidget::Kind::Warning);
        return;
    }
    const QString path = chooseExportPath(
        tr("Экспорт журнала в %1").arg(ExchangeIO::formatName(format)),
        QStringLiteral("journal.") + ExchangeIO::suffix(format),
        ExchangeIO::fileFilter(format), ExchangeIO::suffix(format));
    if (path.isEmpty())
        return;

    const IoStats stats = ExchangeIO::save(format, path, records);
    if (!stats.ok) {
        warn(stats.error);
        return;
    }
    notify(tr("Журнал экспортирован (%1): записей %2, %3 байт, %4 мс")
               .arg(ExchangeIO::formatName(format)).arg(stats.records).arg(stats.bytes).arg(stats.elapsedMs));
}

void MainWindow::importJournal(ExchangeIO::Format format)
{
    if (!m_db) {
        notify(tr("Журнал недоступен: база данных не открыта"), NotificationWidget::Kind::Warning);
        return;
    }
    const QString path = chooseImportPath(
        tr("Импорт журнала из %1").arg(ExchangeIO::formatName(format)),
        ExchangeIO::fileFilter(format) + tr(";;Все файлы (*)"));
    if (path.isEmpty())
        return;

    QList<ConversionRecord> records;
    const IoStats stats = ExchangeIO::load(format, path, &records);
    if (!stats.ok) {
        warn(stats.error);   // файл с ошибкой отвергается целиком, журнал не меняется
        return;
    }
    int inserted = 0;
    QString error;
    if (!m_db->addConversions(records, &error, &inserted, /*skipDuplicates=*/true)) {
        warn(error);
        return;
    }
    notify(tr("Журнал импортирован (%1): добавлено %2 из %3, повторы пропущены")
               .arg(ExchangeIO::formatName(format)).arg(inserted).arg(stats.records));
}

void MainWindow::onCompareFormats()
{
    QList<ConversionRecord> records;
    QString error;
    if (m_db)
        m_db->loadConversions(&records, &error);

    // Сравнение на трёх записях ничего не показывает: при коротком журнале берём тестовый набор
    bool synthetic = false;
    if (records.size() < COMPARE_MIN_RECORDS) {
        synthetic = true;
        records.clear();
        const QDateTime base = QDateTime::currentDateTime();
        for (int i = 0; i < COMPARE_SAMPLE_RECORDS; ++i)
            records.append({base.addSecs(i), QStringLiteral("USD"), QStringLiteral("RUB"),
                            1.0 + i % 100, 92.5, (1.0 + i % 100) * 92.5});
    }

    const QList<ExchangeIO::FormatReport> reports = ExchangeIO::compare(records, &error);
    if (reports.isEmpty()) {
        warn(error);
        return;
    }

    QString html = tr("<p>Записей: <b>%1</b>%2</p><table cellpadding='4'>"
                      "<tr><th align='left'>Формат</th><th align='right'>Размер, КБ</th>"
                      "<th align='right'>Запись, мс</th><th align='right'>Чтение, мс</th></tr>")
                       .arg(records.size())
                       .arg(synthetic ? tr(" (тестовый набор: в журнале мало записей)") : QString());
    for (const ExchangeIO::FormatReport &r : reports) {
        html += QStringLiteral("<tr><td>%1</td><td align='right'>%2</td><td align='right'>%3</td>"
                               "<td align='right'>%4</td></tr>")
                    .arg(ExchangeIO::formatName(r.format))
                    .arg(r.write.bytes / 1024.0, 0, 'f', 1)
                    .arg(r.write.elapsedMs)
                    .arg(r.write.ok && r.read.ok ? QString::number(r.read.elapsedMs) : tr("ошибка"));
    }
    html += QStringLiteral("</table>");

    QMessageBox box(this);
    box.setWindowTitle(tr("Сравнение форматов журнала"));
    box.setTextFormat(Qt::RichText);
    box.setText(html);
    box.exec();
}

void MainWindow::onFind()
{
    // Пока открыт модальный диалог, фокус в окне менять нельзя
    if (QApplication::activeModalWidget())
        return;
    activateWindow();
    m_searchEdit->setFocus();
    m_searchEdit->selectAll();   // новый запрос заменит старый при вводе
    statusBar()->showMessage(tr("Введите код или название валюты"), STATUS_TIMEOUT_MS);
}

void MainWindow::updateChart()
{
    // График следует за выбранной строкой списка, а без выделения — за исходной
    // валютой формы (например, когда поиск скрыл выбранную строку)
    int row = currentRow();
    if (row < 0)
        row = m_model->indexOfCode(m_converterForm->fromCode());
    if (row < 0) {
        m_chart->clear();
        return;
    }

    const Rate rate = m_model->rate(row);
    if (rate.code == Currency::BASE_CODE) {   // у базовой валюты истории нет
        m_chart->setSeries(tr("%1 — базовая валюта").arg(rate.code), {});
        return;
    }
    // Настоящая история из базы (её пополняет загрузка курсов); без неё — демонстрационная кривая
    QList<RatePoint> points = m_db ? m_db->history(rate.code, HISTORY_DAYS) : QList<RatePoint>();
    const bool demo = points.size() < 2;
    if (demo)
        points = SampleData::history(rate.code, rate.value, HISTORY_DAYS);
    m_chart->setSeries(demo ? tr("%1/%2, демо-данные").arg(rate.code, Currency::BASE_CODE)
                            : tr("%1/%2 за %3 дн.").arg(rate.code, Currency::BASE_CODE).arg(HISTORY_DAYS),
                       points);
}

void MainWindow::onDeleteRate()
{
    const int row = currentRow();
    if (row < 0)
        return;

    const Rate rate = m_model->rate(row);
    if (rate.code == Currency::BASE_CODE) {
        statusBar()->showMessage(tr("Базовую валюту удалить нельзя"), STATUS_TIMEOUT_MS);
        return;
    }

    // Удаление только с подтверждением
    const auto answer = QMessageBox::question(
        this, tr("Удаление курса"),
        tr("Удалить курс %1 (%2)?").arg(rate.code, rate.name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    m_model->removeRow(row);   // view обновится сам по сигналам модели
    updateDeleteState();
    notify(tr("Курс %1 удалён").arg(rate.code));
}

void MainWindow::setupImport()
{
    m_importManager = new ImportManager(this);

    // Все сигналы приходят в GUI-поток: здесь можно трогать виджеты и модель
    connect(m_importManager, &ImportManager::started, this, &MainWindow::onImportStarted);
    connect(m_importManager, &ImportManager::progressChanged, m_importProgress, &QProgressBar::setValue);
    connect(m_importManager, &ImportManager::batchReady, this, &MainWindow::onImportBatch);
    connect(m_importManager, &ImportManager::finished, this, &MainWindow::onImportFinished);
    connect(m_importManager, &ImportManager::failed, this, &MainWindow::onImportFailed);
    connect(m_importManager, &ImportManager::cancelled, this, &MainWindow::onImportCancelled);

    // Кнопка отмены стоит в панели, созданной в createStatusBar()
    if (auto *cancelButton = m_importPanel->findChild<QPushButton *>(QStringLiteral("importCancelButton")))
        connect(cancelButton, &QPushButton::clicked, this, &MainWindow::onCancelBusy);

    // Панель прячется только после того, как спиннер плавно исчез
    connect(m_importSpinner, &SpinnerWidget::fadedOut, this, [this] {
        if (!busy()) {
            m_importSpinner->stopSpin();
            m_importPanel->hide();
        }
    });
}

void MainWindow::onImportCsv()
{
    if (busy()) {
        statusBar()->showMessage(tr("Дождитесь окончания текущей операции"), STATUS_TIMEOUT_MS);
        return;
    }
    const QString startDir = (!m_lastSampleFile.isEmpty() && QFileInfo::exists(m_lastSampleFile))
            ? m_lastSampleFile
            : PlatformServices::documentsDirectory();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Импорт курсов из CSV"), startDir,
        tr("CSV (*.csv);;Все файлы (*)"));
    if (path.isEmpty())
        return;
    m_importManager->start(path);   // вернётся сразу: работа идёт в другом потоке
}

void MainWindow::onImportStarted()
{
    m_importNewCurrencies = 0;
    m_importCsvAction->setEnabled(false);   // второй импорт параллельно не запускаем
    beginBusy();
    statusBar()->showMessage(tr("Импорт запущен, интерфейс остаётся доступным"), STATUS_TIMEOUT_MS);
}

// Слот выполняется в GUI-потоке: модель меняем только здесь
void MainWindow::onImportBatch(const QList<Rate> &rates)
{
    m_importNewCurrencies += m_model->upsertRates(rates).added;
}

void MainWindow::onImportFinished(int parsedRows, int skippedRows, qint64 elapsedMs)
{
    m_importCsvAction->setEnabled(true);
    endBusy();
    notify(tr("Импорт завершён: строк %1, новых валют %2, пропущено %3 (%4 мс)")
               .arg(parsedRows).arg(m_importNewCurrencies).arg(skippedRows).arg(elapsedMs));
}

void MainWindow::onImportFailed(const QString &message)
{
    m_importCsvAction->setEnabled(true);
    endBusy();
    QMessageBox::warning(this, tr("Ошибка импорта"), message);
}

void MainWindow::onImportCancelled()
{
    m_importCsvAction->setEnabled(true);
    endBusy();
    notify(tr("Импорт отменён, добавлено новых валют: %1").arg(m_importNewCurrencies),
           NotificationWidget::Kind::Warning);
}

void MainWindow::warn(const QString &message)
{
    qWarning().noquote() << "[ERROR]" << message;
    QMessageBox::warning(this, tr("Ошибка файловой операции"), message);
}

QString MainWindow::chooseExportPath(const QString &title, const QString &fileName,
                                     const QString &filter, const QString &suffix)
{
    const QString dir = PlatformServices::documentsDirectory();
    QString path = QFileDialog::getSaveFileName(this, title, QDir(dir).filePath(fileName), filter);
    if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty())
        path += QLatin1Char('.') + suffix;   // не все платформы сами добавляют расширение
    return path;
}

QString MainWindow::chooseImportPath(const QString &title, const QString &filter)
{
    return QFileDialog::getOpenFileName(
        this, title, PlatformServices::documentsDirectory(), filter);
}

void MainWindow::mergeImported(const QList<Rate> &rates, const QString &sourceName)
{
    if (rates.isEmpty()) {
        notify(tr("Файл %1 не содержит курсов").arg(sourceName), NotificationWidget::Kind::Warning);
        return;
    }
    const RateModel::UpsertResult result = m_model->upsertRates(rates);
    notify(tr("Импорт из %1: новых валют %2, курсов обновлено %3")
               .arg(sourceName).arg(result.added).arg(result.updated));
}

void MainWindow::onImportJson()
{
    const QString path = chooseImportPath(tr("Импорт курсов из JSON"), tr("JSON (*.json);;Все файлы (*)"));
    if (path.isEmpty())
        return;
    QList<Rate> rates;
    QString error;
    if (!FileStorage::loadJson(path, &rates, &error)) {
        warn(error);
        return;
    }
    mergeImported(rates, QFileInfo(path).fileName());
}

void MainWindow::onImportBinary()
{
    const QString path = chooseImportPath(tr("Импорт курсов из бинарного файла"),
                                          tr("Курсы (*.ccb);;Все файлы (*)"));
    if (path.isEmpty())
        return;
    QList<Rate> rates;
    QString error;
    if (!FileStorage::loadBinary(path, &rates, &error)) {
        warn(error);
        return;
    }
    mergeImported(rates, QFileInfo(path).fileName());
}

void MainWindow::onExportCsv()
{
    const QString path = chooseExportPath(tr("Экспорт курсов в CSV"), QStringLiteral("rates.csv"),
                                          tr("CSV (*.csv)"), QStringLiteral("csv"));
    if (path.isEmpty())
        return;
    QString error;
    if (!Exporter::exportCsv(path, m_model->rates(), &error)) {
        warn(error);
        return;
    }
    notify(tr("Экспортировано курсов: %1 (%2)").arg(m_model->rowCount()).arg(QFileInfo(path).fileName()));
}

void MainWindow::onExportJson()
{
    const QString path = chooseExportPath(tr("Экспорт курсов в JSON"), QStringLiteral("rates.json"),
                                          tr("JSON (*.json)"), QStringLiteral("json"));
    if (path.isEmpty())
        return;
    QString error;
    if (!FileStorage::saveJson(path, m_model->rates(), &error)) {
        warn(error);
        return;
    }
    notify(tr("Экспортировано курсов: %1 (%2)").arg(m_model->rowCount()).arg(QFileInfo(path).fileName()));
}

void MainWindow::onExportBinary()
{
    const QString path = chooseExportPath(tr("Экспорт курсов в бинарный файл"), QStringLiteral("rates.ccb"),
                                          tr("Курсы (*.ccb)"), QStringLiteral("ccb"));
    if (path.isEmpty())
        return;
    QString error;
    if (!FileStorage::saveBinary(path, m_model->rates(), &error)) {
        warn(error);
        return;
    }
    notify(tr("Экспортировано курсов: %1 (%2)").arg(m_model->rowCount()).arg(QFileInfo(path).fileName()));
}

void MainWindow::onGenerateSample()
{
    // Быстрая разовая задача: пул потоков через QtConcurrent::run.
    // Лямбда работает в чужом потоке и GUI не трогает; результат забираем через watcher
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                             .filePath(QStringLiteral("rates_big.csv"));
    m_generateAction->setEnabled(false);
    statusBar()->showMessage(tr("Создаётся тестовый файл…"));

    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, path] {
        const QString error = watcher->result();
        watcher->deleteLater();
        m_generateAction->setEnabled(true);
        if (!error.isEmpty()) {
            QMessageBox::warning(this, tr("Ошибка"), error);
            return;
        }
        m_lastSampleFile = path;
        notify(tr("Тестовый файл создан: %1").arg(QFileInfo(path).fileName()));
        statusBar()->showMessage(tr("Файл: %1 (%2 МБ)")
                                     .arg(path)
                                     .arg(QFileInfo(path).size() / 1024.0 / 1024.0, 0, 'f', 1));
    });
    watcher->setFuture(QtConcurrent::run([path]() -> QString {
        QString error;
        Exporter::generateSampleCsv(path, SAMPLE_ROWS, &error);
        return error;
    }));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_importManager->isRunning()) {
        const auto answer = QMessageBox::question(
            this, tr("Выход"), tr("Идёт импорт файла. Прервать импорт и закрыть программу?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();   // окно остаётся жить, импорт продолжается
            return;
        }
    }
    // Последнее сохранение перед выходом; при ошибке пользователь решает сам
    m_autosaveTimer->stop();
    QString error;
    if (!saveData(&error)) {
        const auto answer = QMessageBox::question(
            this, tr("Выход"),
            tr("Не удалось сохранить данные:\n%1\n\nЗакрыть программу без сохранения?").arg(error),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();   // остаёмся в программе, чтобы можно было исправить причину
            return;
        }
    }
    m_sync->disable();   // соседи получат прощание и сразу уберут этот узел из списка
    Settings::setWindowGeometry(saveGeometry());
    Settings::setSplitterState(m_splitter->saveState());
    // Поток останавливаем только когда выход решён окончательно
    m_importManager->shutdown();   // cancel -> quit -> wait: поток завершается корректно
    m_platform->trayIcon()->hide();
    event->accept();
}

void MainWindow::onAbout()
{
    // Диалог создаётся один раз и переиспользуется; показ и закрытие — через fade
    if (!m_aboutDialog) {
        m_aboutDialog = new FadeDialog(
            tr("О программе"),
            tr("<b>Конвертер валют v%1</b><br>Курсы ЦБ РФ.<br>"
               "Qt + C++17.").arg(QCoreApplication::applicationVersion()),
            this);
    }
    m_aboutDialog->showAnimated();
}
