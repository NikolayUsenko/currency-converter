#ifndef HOTKEYFILTER_H
#define HOTKEYFILTER_H

#include <QObject>

/**
 * @brief Фильтр уровня приложения: перехватывает стандартное сочетание для поиска при любом фокусе (ЛР7).
 *
 * Устанавливается на qApp, поэтому видит события всех объектов раньше всех.
 * Q_OBJECT нужен из-за собственного сигнала findRequested.
 */
class HotkeyFilter : public QObject
{
    Q_OBJECT

public:
    explicit HotkeyFilter(QObject *parent = nullptr);

    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void findRequested();
};

#endif // HOTKEYFILTER_H
