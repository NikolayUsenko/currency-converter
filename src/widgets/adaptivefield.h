#ifndef ADAPTIVEFIELD_H
#define ADAPTIVEFIELD_H

#include <QLineEdit>
#include <QSizePolicy>

class QResizeEvent;

/**
 * @brief Поле ввода, логирующее изменение размера и позволяющее менять
 *        размерные политики «на лету» (перенесено из ЛР4).
 *
 * Q_OBJECT не нужен: resizeEvent — виртуальный метод QWidget, а не сигнал или слот.
 */
class AdaptiveLineEdit : public QLineEdit
{
public:
    explicit AdaptiveLineEdit(const QString &label, QWidget *parent = nullptr);

    void setHorizontalPolicy(QSizePolicy::Policy hp);
    void setVerticalPolicy(QSizePolicy::Policy vp);

    QString label() const { return m_label; }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    QString m_label;   // человекочитаемое имя поля для логов
};

#endif // ADAPTIVEFIELD_H
