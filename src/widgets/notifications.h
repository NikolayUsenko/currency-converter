#ifndef NOTIFICATIONS_H
#define NOTIFICATIONS_H

#include <QWidget>

class QLabel;
class QGraphicsOpacityEffect;
class QSequentialAnimationGroup;

/**
 * @brief Всплывающее уведомление-оверлей (ЛР8): выезд сбоку, пауза, плавное исчезновение.
 *
 * Анимации собраны в QSequentialAnimationGroup: slide -> pause -> fade.
 * Собственных сигналов и свойств нет, поэтому Q_OBJECT не нужен:
 * достаточно методов и лямбд.
 */
class NotificationWidget : public QWidget
{
public:
    enum class Kind { Info, Warning };

    explicit NotificationWidget(QWidget *parent = nullptr);

    // topOffset — отступ от верхней границы родителя (под меню и панель инструментов)
    void showAnimated(const QString &text, Kind kind = Kind::Info, int topOffset = DEFAULT_TOP,
                      int slideMs = SLIDE_MS, int holdMs = HOLD_MS, int fadeMs = FADE_MS);

protected:
    void paintEvent(QPaintEvent *event) override;   // скруглённая плашка

private:
    static constexpr int DEFAULT_TOP = 12;
    static constexpr int SLIDE_MS = 400;
    static constexpr int HOLD_MS = 1800;
    static constexpr int FADE_MS = 350;
    static constexpr int WIDTH = 280;
    static constexpr int MARGIN = 12;
    static constexpr int RADIUS = 10;

    QLabel *m_label = nullptr;
    QGraphicsOpacityEffect *m_opacity = nullptr;
    QSequentialAnimationGroup *m_group = nullptr;
    Kind m_kind = Kind::Info;
};

#endif // NOTIFICATIONS_H
