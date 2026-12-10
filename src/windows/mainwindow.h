
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>

class QAction;
class ConverterForm;
class QListView;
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

private slots:
    void onNew();
    void onRefreshRates();
    void onAbout();

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createStatusBar();
    void createCentralWidget();
    QWidget *createRatesPanel();

    static constexpr int STATUS_TIMEOUT_MS = 3000;
    static constexpr int MIN_WIDTH = 640;
    static constexpr int MIN_HEIGHT = 420;
    static constexpr int START_WIDTH = 900;
    static constexpr int START_HEIGHT = 560;
    static constexpr int PANEL_MARGIN = 12;
    static constexpr int FORM_STRETCH = 3;
    static constexpr int LIST_STRETCH = 2;

    QAction *m_newAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_refreshAction = nullptr;
    QAction *m_aboutAction = nullptr;

    QTimer *m_ratesTimer = nullptr;

    ConverterForm *m_converterForm = nullptr;   // форма конвертации (ЛР4)
    RateModel *m_model = nullptr;      // единственный источник данных о курсах
    QListView *m_rateView = nullptr;   // список курсов, привязанный к модели
};

#endif // MAINWINDOW_H