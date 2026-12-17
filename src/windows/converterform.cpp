#include "converterform.h"

#include "adaptivefield.h"
#include "converter.h"
#include "amountvalidator.h"
#include "numericfilter.h"
#include "ratemodel.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

ConverterForm::ConverterForm(RateModel *model, QWidget *parent)
    : QWidget(parent)
    , m_model(model)
{
    Q_ASSERT_X(m_model, "ConverterForm", "the currency model must outlive the form");
    setupUi();
}

void ConverterForm::setupUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(MARGIN, MARGIN, MARGIN, MARGIN);
    root->setSpacing(SPACING);

    auto *title = new QLabel(tr("<b>Конвертация</b>"), this);
    root->addWidget(title);

    // Свои отступы у формы обнуляем: общие задаёт root (иначе двойные отступы)
    auto *form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(SPACING);
    root->addLayout(form);

    // Сумма: допускаются точка и запятая, до 4 знаков после разделителя
    m_amount = new AdaptiveLineEdit(QStringLiteral("Сумма"), this);
    m_amount->setHorizontalPolicy(QSizePolicy::Expanding);
    m_amount->setVerticalPolicy(QSizePolicy::Fixed);
    m_amount->setPlaceholderText(tr("Например, 100"));
    m_amount->setValidator(new AmountValidator(m_amount));
    form->addRow(tr("&Сумма:"), m_amount);

    // Фильтр событий даёт обратную связь («почему символ не вводится»),
    // валидатор выше остаётся последней линией защиты
    m_amountFilter = new NumericFilter(this);
    m_amount->installEventFilter(m_amountFilter);
    connect(m_amountFilter, &NumericFilter::inputBlocked, this, &ConverterForm::inputBlocked);

    // Валюты берутся прямо из модели курсов (данные в одном месте)
    m_from = new QComboBox(this);
    m_from->setModel(m_model);
    m_from->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    form->addRow(tr("&Из валюты:"), m_from);

    m_to = new QComboBox(this);
    m_to->setModel(m_model);
    m_to->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    form->addRow(tr("&В валюту:"), m_to);

    m_result = new AdaptiveLineEdit(QStringLiteral("Результат"), this);
    m_result->setReadOnly(true);
    m_result->setHorizontalPolicy(QSizePolicy::Expanding);
    m_result->setVerticalPolicy(QSizePolicy::Fixed);
    form->addRow(tr("&Результат:"), m_result);

    m_hint = new QLabel(this);
    root->addWidget(m_hint);

    // Кнопки прижаты вправо пружиной addStretch()
    auto *buttons = new QHBoxLayout();
    m_swapButton = new QPushButton(tr("Поменять местами"), this);
    m_clearButton = new QPushButton(tr("Очистить"), this);
    m_logButton = new QPushButton(tr("В журнал"), this);
    m_logButton->setToolTip(tr("Записать конвертацию в журнал (Enter в поле суммы)"));
    m_logButton->setEnabled(false);   // нечего записывать, пока нет результата
    buttons->addStretch();
    buttons->addWidget(m_logButton);
    buttons->addWidget(m_swapButton);
    buttons->addWidget(m_clearButton);
    root->addLayout(buttons);

    // Стартовая пара: доллар -> рубль (если они есть в модели)
    const int usd = m_model->indexOfCode(QStringLiteral("USD"));
    const int rub = m_model->indexOfCode(Currency::BASE_CODE);
    if (usd >= 0)
        m_from->setCurrentIndex(usd);
    if (rub >= 0)
        m_to->setCurrentIndex(rub);

    connect(m_amount, &QLineEdit::textChanged, this, &ConverterForm::recalculate);
    // QOverload нужен: в Qt 5 у сигнала есть перегрузки (int) и (QString)
    connect(m_from, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int row) {
        recalculate();
        emit fromRowChanged(row);
    });
    connect(m_to, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ConverterForm::recalculate);
    connect(m_swapButton, &QPushButton::clicked, this, &ConverterForm::swapCurrencies);
    connect(m_clearButton, &QPushButton::clicked, this, &ConverterForm::reset);
    connect(m_logButton, &QPushButton::clicked, this, &ConverterForm::logCurrent);
    connect(m_amount, &QLineEdit::returnPressed, this, &ConverterForm::logCurrent);

    // Модель изменилась (правка курса, добавление, удаление) -> пересчитать
    connect(m_model, &QAbstractItemModel::modelReset, this, &ConverterForm::recalculate);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &ConverterForm::recalculate);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &ConverterForm::recalculate);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &ConverterForm::recalculate);

    recalculate();
}

QString ConverterForm::fromCode() const
{
    return m_model->rate(m_from->currentIndex()).code;
}

QString ConverterForm::toCode() const
{
    return m_model->rate(m_to->currentIndex()).code;
}

void ConverterForm::reset()
{
    m_amount->clear();
    m_amount->setFocus();
}

void ConverterForm::swapCurrencies()
{
    const int fromRow = m_from->currentIndex();
    m_from->setCurrentIndex(m_to->currentIndex());
    m_to->setCurrentIndex(fromRow);
}

void ConverterForm::recalculate()
{
    const Rate from = m_model->rate(m_from->currentIndex());
    const Rate to = m_model->rate(m_to->currentIndex());

    // Подсказка с курсом пары: сколько целевой валюты стоит 1 исходная
    bool ok = false;
    const double pair = Converter::convert(1.0, from.value, to.value, &ok);
    ok = ok && !from.code.isEmpty() && !to.code.isEmpty();
    m_hint->setText(ok ? tr("1 %1 = %2 %3").arg(from.code).arg(pair, 0, 'f', 4).arg(to.code)
                       : tr("Нет курса для выбранной пары"));

    double amount = 0.0;
    const bool ready = ok && AmountValidator::parse(m_amount->text(), &amount);
    bool resultOk = false;
    const double result = ready ? Converter::convert(amount, from.value, to.value, &resultOk) : 0.0;
    if (!resultOk) {
        if (ready)
            m_hint->setText(tr("Результат не помещается в числовой диапазон"));
        else if (ok && !m_amount->text().isEmpty())
            m_hint->setText(tr("Введите сумму: до 12 цифр и до 4 знаков после точки или запятой"));
        m_result->clear();
        m_currentValid = false;
        m_logButton->setEnabled(false);
        return;
    }
    m_result->setText(QString::number(result, 'f', RESULT_DECIMALS));

    // Запоминаем пересчёт: в журнал попадёт ровно то, что видит пользователь
    m_current.from = from.code;
    m_current.to = to.code;
    m_current.amount = amount;
    m_current.rate = pair;
    m_current.result = result;
    m_currentValid = true;
    m_logButton->setEnabled(true);
}

bool ConverterForm::currentConversion(ConversionRecord *record) const
{
    if (!m_currentValid)
        return false;
    if (record) {
        *record = m_current;
        record->at = QDateTime::currentDateTime();   // время фиксируется в момент записи
    }
    return true;
}

void ConverterForm::logCurrent()
{
    ConversionRecord record;
    if (currentConversion(&record))
        emit conversionLogged(record);
}
