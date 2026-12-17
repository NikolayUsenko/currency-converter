
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDateTime>
#include <memory>
#include <QMainWindow>
#include <QTimer>

#include "notifications.h"
#include "apiclient.h"
#include "conversionrecord.h"
#include "exchangeio.h"
#include "rate.h"

class QAction;
class ChartWidget;
class ConverterForm;
class DbManager;
class FadeDialog;
class NotificationWidget;
class HotkeyFilter;
class ImportManager;
class SpinnerWidget;
class QCloseEvent;
class QMenu;
class PlatformServices;
class RateSync;
class QFileSystemWatcher;
class QProgressBar;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListView;
class QSortFilterProxyModel;
class QSplitter;
class QPushButton;
class RateModel;

/**
 * @brief Главное окно приложения «Конвертер валют».
 *
 * Содержит меню, панель инструментов и статус-бар.
 * Все объекты создаются с родителем (владелец: MainWindow).
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;   // определён в .cpp: DbManager в заголовке неполный тип

protected:
    // Подтверждение выхода при идущем импорте: accept() закрывает, ignore() оставляет окно
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onNew();
    void onRefreshRates();
    void onAddRate();
    void onDeleteRate();
    void updateDeleteState();
    void updateChart();
    void onSearchTextChanged(const QString &text);
    void onFind();
    void onConversionLogged(const ConversionRecord &record);
    void onShowJournal();
    void exportJournal(ExchangeIO::Format format);
    void importJournal(ExchangeIO::Format format);
    void onCompareFormats();
    void onToggleSync(bool enabled);
    void onDiscoverPeers();
    void onConnectPeer();
    void onSendAllRates();
    void updateSyncStatus();
    void onSave();
    void onDataFileChanged(const QString &path);
    void onApiSnapshot(const DailySnapshot &snapshot);
    void onApiFinished();
    void onApiFailed(const QString &message);
    void onApiCancelled();
    void onCancelBusy();
    void onImportCsv();
    void onImportJson();
    void onImportBinary();
    void onExportCsv();
    void onExportJson();
    void onExportBinary();
    void onGenerateSample();
    void onImportStarted();
    void onImportBatch(const QList<Rate> &rates);
    void onImportFinished(int parsedRows, int skippedRows, qint64 elapsedMs);
    void onImportFailed(const QString &message);
    void onImportCancelled();
    void onAbout();

private:
    void createActions();
    void createMenus();
    void setupPlatform();
    void restoreFromTray();
    void showPlatformReport();
    void showShortcuts();
    void createToolBar();
    void createStatusBar();
    void createCentralWidget();
    void setupImport();   // менеджер фонового импорта и его сигналы
    void loadInitialData();   // курсы из SQLite (или из файла, если база недоступна)
    bool loadFromJsonFile();  // файл данных прежних версий; true — загружен
    QString dataFilePath() const;     // файл, за которым следит watcher
    QDateTime lastOwnWrite() const;   // время нашей последней записи в него
    void setupAutosave();     // отложенное автосохранение при изменении модели
    void updateDataLabel();   // «Курсов: N · источник, возраст»
    void maybeAutoRefresh();  // загрузка только если курсы устарели
    bool ratesAreStale() const;
    static QString ageText(const QDateTime &time);
    void setupApi();          // HTTP-клиент курсов ЦБ РФ и его сигналы
    bool busy() const;        // идёт фоновый импорт или загрузка курсов
    void beginBusy();         // показать спиннер и прогресс в статус-баре
    void endBusy();           // плавно убрать индикатор занятости
    void setupSync();         // сетевая синхронизация курсов (выключена до включения в меню)
    void setupWatcher();      // наблюдение за файлом данных (изменения извне)
    // Записывает курсы в файл данных приложения; при ошибке возвращает false и причину
    bool saveData(QString *error = nullptr);
    // Диалоги выбора файла; пустая строка означает отмену. К имени добавляется расширение
    QString chooseExportPath(const QString &title, const QString &fileName,
                             const QString &filter, const QString &suffix);
    QString chooseImportPath(const QString &title, const QString &filter);
    // Вносит прочитанные курсы в модель (новые добавляются, существующие обновляются)
    void mergeImported(const QList<Rate> &rates, const QString &sourceName);
    void warn(const QString &message);   // ошибка файловой операции без остановки программы
    QWidget *createRatesPanel();
    // Всплывающее уведомление под панелью инструментов (анимация из ЛР8)
    void notify(const QString &text, NotificationWidget::Kind kind = NotificationWidget::Kind::Info);
    int currentRow() const;   // строка ИСТОЧНИКА для текущего элемента списка или -1

    static constexpr int STATUS_TIMEOUT_MS = 3000;
    static constexpr int MIN_WIDTH = 640;
    static constexpr int MIN_HEIGHT = 420;
    static constexpr int START_WIDTH = 900;
    static constexpr int START_HEIGHT = 560;
    static constexpr int PANEL_MARGIN = 12;
    static constexpr int NOTIFY_MARGIN = 8;
    static constexpr int AUTOSAVE_DELAY_MS = 1500;   // пауза после последнего изменения
    static constexpr int SPINNER_SIZE = 22;
    static constexpr int PROGRESS_WIDTH = 140;
    static constexpr int PROGRESS_HEIGHT = 14;
    static constexpr int SAMPLE_ROWS = 250000;   // ~11 МБ тестового CSV
    static constexpr int HISTORY_DAYS = 30;
    static constexpr int COMPARE_MIN_RECORDS = 100;      // меньше — сравнение на тестовом наборе
    static constexpr int COMPARE_SAMPLE_RECORDS = 5000;
    static constexpr int RATES_TICK_MS = 60 * 1000;           // раз в минуту: возраст данных и проверка срока
    static constexpr int RATES_MAX_AGE_SEC = 60 * 60;         // курсы старше часа считаются устаревшими
    static constexpr int STARTUP_REFRESH_DELAY_MS = 500;      // пауза перед автообновлением при запуске
    static constexpr int CODE_LENGTH = 3;
    static constexpr int CODE_FIELD_WIDTH = 70;
    static constexpr double RATE_MIN = 0.0001;
    static constexpr double RATE_MAX = 1000000.0;
    static constexpr int RATE_DECIMALS = 4;
    static constexpr int FORM_STRETCH = 3;
    static constexpr int LIST_STRETCH = 2;

    QAction *m_newAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_autoUpdateAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_findAction = nullptr;
    QAction *m_journalAction = nullptr;
    QAction *m_compareAction = nullptr;
    QAction *m_syncAction = nullptr;
    QAction *m_discoverAction = nullptr;
    QAction *m_connectAction = nullptr;
    QAction *m_sendAllAction = nullptr;
    QAction *m_importCsvAction = nullptr;
    QAction *m_importJsonAction = nullptr;
    QAction *m_importBinaryAction = nullptr;
    QAction *m_exportCsvAction = nullptr;
    QAction *m_exportJsonAction = nullptr;
    QAction *m_exportBinaryAction = nullptr;
    QAction *m_generateAction = nullptr;
    QAction *m_aboutAction = nullptr;

    QAction *m_hideToTrayAction = nullptr;
    PlatformServices *m_platform = nullptr;
    QMenu *m_trayMenu = nullptr;

    QTimer *m_ratesTimer = nullptr;
    std::unique_ptr<DbManager> m_db;           // база SQLite (ЛР11); пуста, если открыть не удалось
    QFileSystemWatcher *m_watcher = nullptr;   // следит за файлом данных (ЛР10)
    QDateTime m_lastSaveTime;                  // время последней НАШЕЙ записи файла
    QTimer *m_autosaveTimer = nullptr;   // одноразовый: перезапускается при каждом изменении
    QLabel *m_dataLabel = nullptr;       // источник данных в статус-баре
    QLabel *m_syncLabel = nullptr;       // состояние синхронизации между экземплярами
    RateSync *m_sync = nullptr;          // синхронизация курсов по UDP (ЛР12)
    ApiClient *m_api = nullptr;                     // загрузка курсов по HTTP (ЛР13)
    QDateTime m_lastAttempt;                        // последняя попытка автообновления
    int m_apiDays = 0;                              // дней получено за текущую загрузку
    int m_apiNewCurrencies = 0;                     // новых валют за текущую загрузку
    QDate m_apiLatest;                              // дата самых свежих курсов
    ImportManager *m_importManager = nullptr;       // фоновый поток импорта (ЛР9)
    QWidget *m_importPanel = nullptr;               // спиннер + прогресс + отмена в статус-баре
    SpinnerWidget *m_importSpinner = nullptr;
    QProgressBar *m_importProgress = nullptr;
    int m_importNewCurrencies = 0;                  // новых валют за текущий импорт
    QString m_lastSampleFile;                       // последний созданный тестовый файл
    NotificationWidget *m_notification = nullptr;   // тосты об операциях
    FadeDialog *m_aboutDialog = nullptr;            // «О программе» с плавным появлением
    HotkeyFilter *m_hotkeyFilter = nullptr;   // Поиск на уровне приложения (ЛР7)

    ConverterForm *m_converterForm = nullptr;   // форма конвертации (ЛР4)
    ChartWidget *m_chart = nullptr;             // график курса (ЛР6)
    RateModel *m_model = nullptr;      // единственный источник данных о курсах
    QSplitter *m_splitter = nullptr;            // граница между формой и списком запоминается
    QSortFilterProxyModel *m_proxy = nullptr;   // фильтр между моделью и списком
    QListView *m_rateView = nullptr;   // список курсов, привязанный к модели
    QLineEdit *m_searchEdit = nullptr; // поиск по коду и названию
    QLineEdit *m_codeInput = nullptr;
    QLineEdit *m_nameInput = nullptr;
    QDoubleSpinBox *m_valueInput = nullptr;
    QPushButton *m_addButton = nullptr;
};

#endif // MAINWINDOW_H