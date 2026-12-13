#include "notifications.h"

#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPauseAnimation>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QVBoxLayout>

NotificationWidget::NotificationWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(MARGIN, MARGIN - 2, MARGIN, MARGIN - 2);
    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setFixedWidth(WIDTH - 2 * MARGIN);
    m_label->setStyleSheet(QStringLiteral("color: white;"));
    lay->addWidget(m_label);

    m_opacity = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(m_opacity);
    m_opacity->setOpacity(0.0);

    m_group = new QSequentialAnimationGroup(this);
    connect(m_group, &QSequentialAnimationGroup::finished, this, [this] { hide(); });
    hide();
}

void NotificationWidget::showAnimated(const QString &text, Kind kind, int topOffset,
                                      int slideMs, int holdMs, int fadeMs)
{
    if (!parentWidget())
        return;
    m_kind = kind;
    m_label->setText(text);
    update();   // цвет плашки зависит от вида уведомления

    // Размер под текст; позиция: старт ЗА правой границей родителя
    const int h = m_label->sizeHint().height() + 2 * (MARGIN - 2);
    setFixedSize(WIDTH, h);
    const QRect target(parentWidget()->width() - WIDTH - MARGIN, topOffset, WIDTH, h);
    const QRect offscreen(parentWidget()->width(), topOffset, WIDTH, h);

    // Предыдущую серию останавливаем ДО очистки: иначе группа осталась бы
    // в состоянии Running и новый start() ничего бы не сделал
    m_group->stop();
    m_group->clear();   // удаляет прошлые дочерние анимации

    setGeometry(offscreen);
    m_opacity->setOpacity(1.0);
    raise();
    show();

    auto *slide = new QPropertyAnimation(this, "geometry");
    slide->setDuration(slideMs);
    slide->setStartValue(offscreen);
    slide->setEndValue(target);
    slide->setEasingCurve(QEasingCurve::OutCubic);   // быстрый выезд с доводкой

    auto *pause = new QPauseAnimation(holdMs);

    auto *fade = new QPropertyAnimation(m_opacity, "opacity");
    fade->setDuration(fadeMs);
    fade->setStartValue(1.0);
    fade->setEndValue(0.0);
    fade->setEasingCurve(QEasingCurve::InQuad);

    m_group->addAnimation(slide);
    m_group->addAnimation(pause);
    m_group->addAnimation(fade);
    m_group->start();
}

void NotificationWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    // Информация — тёмно-синяя плашка, предупреждение — оранжевая
    p.setBrush(m_kind == Kind::Warning ? QColor(211, 84, 0, 235) : QColor(44, 62, 80, 235));
    p.drawRoundedRect(rect(), RADIUS, RADIUS);
}
