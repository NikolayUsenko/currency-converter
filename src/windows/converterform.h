#ifndef CONVERTERFORM_H
#define CONVERTERFORM_H

#include <QWidget>

#include "conversionrecord.h"

class AdaptiveLineEdit;
class NumericFilter;
class QComboBox;
class QFormLayout;
class QLabel;
class QModelIndex;
class QPushButton;
class QVBoxLayout;
class RateModel;

/**
 * @brief Форма конвертации: сумма, исходная и целевая валюта, результат.
 *
 * Построена на QFormLayout (ЛР4): поля тянутся по ширине, кнопки прижаты
 * вправо пружиной. Результат пересчитывается при любом изменении ввода
 * или модели курсов.
 */
class ConverterForm : public QWidget
{
    Q_OBJECT

public:
    explicit ConverterForm(RateModel *model, QWidget *parent = nullptr);

    QString fromCode() const;
    QString toCode() const;

    // Текущая конвертация как запись журнала; false, если сумма не введена или курса нет
    bool currentConversion(ConversionRecord *record) const;

    // Очищает сумму и возвращает фокус в поле ввода («Новая конвертация»)
    void reset();

signals:
    // Исходная валюта изменилась (строка в модели курсов)
    void fromRowChanged(int row);

    // Пользователь попросил записать текущую конвертацию в журнал
    void conversionLogged(const ConversionRecord &record);

    // Фильтр поля суммы заблокировал ввод (пробрасывается из NumericFilter)
    void inputBlocked(const QString &reason);

private slots:
    void recalculate();
    void swapCurrencies();
    void logCurrent();

private:
    void setupUi();

    static constexpr int MARGIN = 12;
    static constexpr int SPACING = 8;
    static constexpr int RESULT_DECIMALS = 2;
    static constexpr double MAX_AMOUNT = 1e12;

    RateModel *m_model;                 // модель принадлежит MainWindow
    AdaptiveLineEdit *m_amount = nullptr;
    NumericFilter *m_amountFilter = nullptr;   // перехват клавиш поля суммы (ЛР7)
    AdaptiveLineEdit *m_result = nullptr;
    QComboBox *m_from = nullptr;
    QComboBox *m_to = nullptr;
    QLabel *m_hint = nullptr;           // «1 USD = 0.92 EUR»
    QPushButton *m_swapButton = nullptr;
    QPushButton *m_clearButton = nullptr;
    QPushButton *m_logButton = nullptr;     // «В журнал»
    ConversionRecord m_current;             // результат последнего пересчёта
    bool m_currentValid = false;
};

#endif // CONVERTERFORM_H
