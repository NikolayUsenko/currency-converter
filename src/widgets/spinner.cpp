#include "spinner.h"

#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QPaintEvent>
#include <QPainter>
#include <QPropertyAnimation>

SpinnerWidget::SpinnerWidget(int size, QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(size, size);

    // Эффект прозрачности для дочернего виджета, старт невидимым
    m_opacity = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(m_opacity);
    m_opacity->setOpacity(0.0);

    // Бесконечное равномерное вращение: анимируем собственное свойство "angle"
    m_spinAnim = new QPropertyAnimation(this, "angle", this);
    m_spinAnim->setStartValue(0);
    m_spinAnim->setEndValue(360);
    m_spinAnim->setDuration(SPIN_PERIOD_MS);
    m_spinAnim->setLoopCount(-1);                       // бесконечно
    m_spinAnim->setEasingCurve(QEasingCurve::Linear);   // равномерно
}

void SpinnerWidget::setAngle(int a)
{
    m_angle = a;
    update();   // БЕЗ этой строки свойство менялось бы, а картинка нет
}

void SpinnerWidget::setSpinColor(const QColor &c)
{
    m_spinColor = c;
    update();
}

void SpinnerWidget::startSpin()
{
    m_spinAnim->start();
}

void SpinnerWidget::stopSpin()
{
    m_spinAnim->stop();
}

bool SpinnerWidget::spinning() const
{
    return m_spinAnim->state() == QAbstractAnimation::Running;
}

void SpinnerWidget::fadeIn(int ms)
{
    auto *a = new QPropertyAnimation(m_opacity, "opacity", this);
    a->setDuration(ms);
    a->setStartValue(m_opacity->opacity());
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::OutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);   // самоудаление по завершении
}

void SpinnerWidget::fadeOut(int ms)
{
    auto *a = new QPropertyAnimation(m_opacity, "opacity", this);
    a->setDuration(ms);
    a->setStartValue(m_opacity->opacity());
    a->setEndValue(0.0);
    a->setEasingCurve(QEasingCurve::OutQuad);
    connect(a, &QPropertyAnimation::finished, this, &SpinnerWidget::fadedOut);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void SpinnerWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double side = qMin(width(), height());
    const double radius = side * RADIUS_RATIO;
    const double dot = qMax(2.0, side * DOT_RATIO);

    // Поворот системы координат вокруг центра (приём ЛР6)
    p.save();
    p.translate(rect().center());
    p.rotate(m_angle);

    // 12 точек с градиентом прозрачности: хвост затухает
    for (int i = 0; i < DOT_COUNT; ++i) {
        p.save();
        p.rotate(i * (360.0 / DOT_COUNT));
        QColor c = m_spinColor;
        c.setAlpha(40 + (215 * i) / (DOT_COUNT - 1));
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QRectF(-dot / 2, -radius - dot / 2, dot, dot));
        p.restore();   // изолируем изменения painter
    }
    p.restore();

    // Лога здесь нет намеренно: paintEvent вызывается каждый кадр
}
