#ifndef NUMERICFILTER_H
#define NUMERICFILTER_H

#include <QObject>

/**
 * @brief Фильтр ввода для поля суммы: цифры и один десятичный разделитель (ЛР7).
 *
 * Перехватывает QKeyEvent до того, как событие дойдёт до QLineEdit. Служебные
 * клавиши и Ctrl-комбинации пропускает, вставку проверяет по буферу обмена,
 * drag&drop блокирует. Q_OBJECT нужен из-за собственного сигнала inputBlocked.
 */
class NumericFilter : public QObject
{
    Q_OBJECT

public:
    explicit NumericFilter(QObject *parent = nullptr);

    // Перехват событий ДО того, как они дойдут до наблюдаемого виджета
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    // Окно подписывается, чтобы показать причину блокировки пользователю
    void inputBlocked(const QString &reason);

private:
    static bool isNumber(const QString &text);
    static bool isDigitsOnly(const QString &text);

    static constexpr int MAX_INT_DIGITS = 12;
    static constexpr int MAX_FRACTION_DIGITS = 4;
};

#endif // NUMERICFILTER_H
