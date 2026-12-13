
#include "mainwindow.h"

#include "chartwidget.h"
#include "converterform.h"
#include "fadedialog.h"
#include "hotkeyfilter.h"
#include "ratedelegate.h"
#include "ratemodel.h"
#include "sampledata.h"

#include <QAction>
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
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QTimer>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Конвертер валют"));
    setMinimumSize(MIN_WIDTH, MIN_HEIGHT);
    resize(START_WIDTH, START_HEIGHT);

    createActions();
    createMenus();
    createToolBar();
    createStatusBar();
    createCentralWidget();

    // Оверлей-уведомление живёт поверх окна и скрыто до первого показа
    m_notification = new NotificationWidget(this);

    // Фильтр на qApp видит клавиши раньше всех и работает при любом фокусе.
    // У действия «Найти» нет собственного shortcut, чтобы Ctrl+F не сработал дважды
    m_hotkeyFilter = new HotkeyFilter(this);
    qApp->installEventFilter(m_hotkeyFilter);
    connect(m_hotkeyFilter, &HotkeyFilter::findRequested, this, &MainWindow::onFind);

    // Таймер для периодического обновления курсов
    m_ratesTimer = new QTimer(this);
    m_ratesTimer->setInterval(60000);

    // Подключение сигнала timeout() к лямбда-слоту
    connect(m_ratesTimer, &QTimer::timeout, this, [this]() {
        onRefreshRates();
    });

    // Запуск таймера
    m_ratesTimer->start();
}

void MainWindow::createActions()
{
    // Родитель this => действия удалятся вместе с окном
    m_newAction = new QAction(tr("&Новая конвертация"), this);
    m_newAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    connect(m_newAction, &QAction::triggered, this, &MainWindow::onNew);

    m_quitAction = new QAction(tr("&Выход"), this);
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    m_refreshAction = new QAction(tr("&Обновить курсы"), this);
    connect(m_refreshAction, &QAction::triggered,
            this, &MainWindow::onRefreshRates);

    m_deleteAction = new QAction(tr("&Удалить курс"), this);
    m_deleteAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    m_deleteAction->setEnabled(false);   // активно только при выделенной строке
    connect(m_deleteAction, &QAction::triggered, this, &MainWindow::onDeleteRate);

    // Табуляция в тексте показывает подсказку сочетания, не назначая его
    m_findAction = new QAction(tr("&Найти курс\tCtrl+F"), this);
    connect(m_findAction, &QAction::triggered, this, &MainWindow::onFind);

    m_aboutAction = new QAction(tr("&О программе"), this);
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::onAbout);
}

void MainWindow::createMenus()
{
    // menuBar()->addMenu() создаёт меню с родителем menuBar
    QMenu *fileMenu = menuBar()->addMenu(tr("&Файл"));
    fileMenu->addAction(m_newAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_quitAction);

    QMenu *ratesMenu = menuBar()->addMenu(tr("&Курсы"));
    ratesMenu->addAction(m_refreshAction);
    ratesMenu->addAction(m_findAction);
    ratesMenu->addAction(m_deleteAction);

    QMenu *helpMenu = menuBar()->addMenu(tr("&Справка"));
    helpMenu->addAction(m_aboutAction);
}

void MainWindow::createToolBar()
{
    // addToolBar() создаёт панель с родителем this
    QToolBar *toolBar = addToolBar(tr("Основная"));
    toolBar->setObjectName("MainToolBar");
    toolBar->addAction(m_newAction);
    toolBar->addAction(m_refreshAction);
    toolBar->addAction(m_deleteAction);
}

void MainWindow::createStatusBar()
{
    auto *info = new QLabel(tr("Курсы: тестовые данные"), this);
    statusBar()->addPermanentWidget(info);
    statusBar()->showMessage(tr("Готово"), STATUS_TIMEOUT_MS);
}

void MainWindow::createCentralWidget()
{
    // Модель создаётся с родителем this и наполняется тестовыми данными
    // (позже курсы будут грузиться из SQLite и API ЦБ)
    m_model = new RateModel(this);
    m_model->setRates(SampleData::rates());

    // Прокси-модель фильтрует строки по роли SearchRole, не меняя сами данные
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(RateModel::SearchRole);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

    // Слева форма конвертации, справа список курсов; граница двигается мышью
    auto *splitter = new QSplitter(Qt::Horizontal, this);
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

    setCentralWidget(splitter);   // окно становится владельцем виджета

    // График следует за текущей строкой списка; пересчитывается при правке курса
    connect(m_rateView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::updateChart);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &MainWindow::updateChart);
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

// Панель со списком курсов: Model-View + делегат (ЛР5)
QWidget *MainWindow::createRatesPanel()
{
    auto *panel = new QWidget;   // родителя назначит splitter при addWidget()
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN, PANEL_MARGIN);

    layout->addWidget(new QLabel(tr("<b>Курсы валют</b>"), panel));

    m_searchEdit = new QLineEdit(panel);
    m_searchEdit->setPlaceholderText(tr("Поиск по коду или названию (Ctrl+F)"));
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
    m_codeInput->setMaxLength(CODE_LENGTH);
    m_codeInput->setFixedWidth(CODE_FIELD_WIDTH);
    m_codeInput->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[A-Za-z]{0,3}")), m_codeInput));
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
void MainWindow::onRefreshRates()
{
    statusBar()->showMessage(tr("Загрузка курсов будет добавлена позже"),
                             STATUS_TIMEOUT_MS);
}

void MainWindow::onAddRate()
{
    const QString code = m_codeInput->text().trimmed().toUpper();
    if (code.length() != CODE_LENGTH) {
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
    m_chart->setSeries(tr("%1/%2 за %3 дн.").arg(rate.code, Currency::BASE_CODE).arg(HISTORY_DAYS),
                       SampleData::history(rate.code, rate.value, HISTORY_DAYS));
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

void MainWindow::onAbout()
{
    // Диалог создаётся один раз и переиспользуется; показ и закрытие — через fade
    if (!m_aboutDialog) {
        m_aboutDialog = new FadeDialog(
            tr("О программе"),
            tr("<b>Конвертер валют v0.3</b><br>Курсы ЦБ РФ.<br>"
               "Сквозной проект, Qt + C++17."),
            this);
    }
    m_aboutDialog->showAnimated();
}
