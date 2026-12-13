#ifndef SPINNER_H
#define SPINNER_H

#include <QColor>
#include <QWidget>

class QPropertyAnimation;
class QGraphicsOpacityEffect;

/**
 * @brief Индикатор занятости: вращающийся круг из 12 точек (ЛР8).
 *
 * Вращение — анимация пользовательского свойства angle. Q_OBJECT обязателен:
 * без него MOC не зарегистрирует Q_PROPERTY, и QPropertyAnimation молча
 * не будет работать (рантайм-предупреждение, а не ошибка сборки).
 */
class SpinnerWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(int angle READ angle WRITE setAngle)
    Q_PROPERTY(QColor spinColor READ spinColor WRITE setSpinColor)

public:
    // size — сторона квадрата в пикселях; рисунок масштабируется под неё
    explicit SpinnerWidget(int size = DEFAULT_SIZE, QWidget *parent = nullptr);

    int angle() const { return m_angle; }
    void setAngle(int a);                 // сеттер ОБЯЗАН вызывать update()

    QColor spinColor() const { return m_spinColor; }
    void setSpinColor(const QColor &c);

    void startSpin();
    void stopSpin();
    bool spinning() const;

    // Прозрачность дочернего виджета: QGraphicsOpacityEffect (windowOpacity тут не работает)
    void fadeIn(int ms = FADE_MS);
    void fadeOut(int ms = FADE_MS);

    static constexpr int DEFAULT_SIZE = 96;
    static constexpr int FADE_MS = 300;

signals:
    // Исчезновение завершено (после fadeOut)
    void fadedOut();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    static constexpr int DOT_COUNT = 12;
    static constexpr int SPIN_PERIOD_MS = 1200;
    static constexpr double RADIUS_RATIO = 34.0 / DEFAULT_SIZE;
    static constexpr double DOT_RATIO = 8.0 / DEFAULT_SIZE;

    int m_angle = 0;
    QColor m_spinColor = QColor("#3498db");
    QPropertyAnimation *m_spinAnim = nullptr;      // angle 0..360, бесконечно
    QGraphicsOpacityEffect *m_opacity = nullptr;   // fade in/out
};

#endif // SPINNER_H
