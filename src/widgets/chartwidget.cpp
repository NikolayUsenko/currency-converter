#include "chartwidget.h"

#include <QDebug>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPalette>
#include <algorithm>
#include <cmath>

ChartWidget::ChartWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(MIN_WIDTH, MIN_HEIGHT);
    setMouseTracking(true);   // mouseMoveEvent приходит и без зажатой кнопки
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
}

QSize ChartWidget::minimumSizeHint() const
{
    return QSize(MIN_WIDTH, MIN_HEIGHT);
}

QSize ChartWidget::sizeHint() const
{
    return QSize(MIN_WIDTH * 2, MIN_HEIGHT * 2);
}

void ChartWidget::setSeries(const QString &title, const QList<RatePoint> &points)
{
    m_title = title;
    m_points = points;
    m_hoverIndex = -1;

    if (!m_points.isEmpty()) {
        const auto range = std::minmax_element(
            m_points.begin(), m_points.end(),
            [](const RatePoint &a, const RatePoint &b) { return a.value < b.value; });
        double lo = range.first->value;
        double hi = range.second->value;
        // Плоская линия (например, рубль): искусственно раздвигаем шкалу
        double span = hi - lo;
        if (span < 1e-9)
            span = std::max(std::abs(hi) * 0.1, 0.1);
        m_min = lo - span * Y_PADDING;
        m_max = hi + span * Y_PADDING;
    }
    update();   // данные изменились -> просим перерисовку
    qDebug() << "[CHART] серия" << title << ", точек:" << m_points.size();
}

void ChartWidget::clear()
{
    m_title.clear();
    m_points.clear();
    m_hoverIndex = -1;
    update();
}

QRectF ChartWidget::plotRect() const
{
    return QRectF(MARGIN_LEFT, MARGIN_TOP,
                  width() - MARGIN_LEFT - MARGIN_RIGHT,
                  height() - MARGIN_TOP - MARGIN_BOTTOM);
}

QPointF ChartWidget::toPixel(int index, const QRectF &plot) const
{
    const int n = m_points.size();
    // Точки расположены равномерно по X (курсы публикуются раз в день)
    const double fx = (n > 1) ? double(index) / (n - 1) : 0.5;
    const double fy = (m_points.at(index).value - m_min) / (m_max - m_min);
    return QPointF(plot.left() + fx * plot.width(),
                   plot.bottom() - fy * plot.height());   // ось Y в Qt направлена вниз
}

int ChartWidget::nearestIndex(qreal x) const
{
    if (m_points.isEmpty())
        return -1;
    const QRectF plot = plotRect();
    int best = 0;
    qreal bestDist = std::abs(toPixel(0, plot).x() - x);
    for (int i = 1; i < m_points.size(); ++i) {
        const qreal d = std::abs(toPixel(i, plot).x() - x);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void ChartWidget::paintEvent(QPaintEvent *)
{
    // QPainter создаётся локально и только здесь
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor text = palette().color(QPalette::Text);
    QColor grid = text;
    grid.setAlpha(40);
    const QColor accent = palette().color(QPalette::Highlight);

    // Заголовок
    p.setPen(text);
    QFont bold = font();
    bold.setBold(true);
    p.setFont(bold);
    p.drawText(QRectF(MARGIN_LEFT, 4, width() - MARGIN_LEFT - MARGIN_RIGHT, MARGIN_TOP - 8),
               Qt::AlignVCenter | Qt::AlignLeft, m_title);
    p.setFont(font());

    if (m_points.isEmpty()) {
        p.drawText(rect(), Qt::AlignCenter, tr("Нет данных для графика"));
        return;
    }

    const QRectF plot = plotRect();

    // Сетка и подписи шкалы Y
    for (int i = 0; i <= GRID_LINES; ++i) {
        const double f = double(i) / GRID_LINES;
        const double y = plot.bottom() - f * plot.height();
        p.setPen(QPen(grid, 1));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(text);
        const double value = m_min + f * (m_max - m_min);
        p.drawText(QRectF(0, y - 10, MARGIN_LEFT - 6, 20),
                   Qt::AlignVCenter | Qt::AlignRight, QString::number(value, 'f', 2));
    }

    // Подписи дат: первая и последняя точки
    p.setPen(text);
    p.drawText(QRectF(plot.left() - 30, plot.bottom() + 6, 60, 18), Qt::AlignCenter,
               m_points.first().date.toString(QStringLiteral("dd.MM")));
    p.drawText(QRectF(plot.right() - 30, plot.bottom() + 6, 60, 18), Qt::AlignCenter,
               m_points.last().date.toString(QStringLiteral("dd.MM")));

    // Линия графика
    QPainterPath path;
    path.moveTo(toPixel(0, plot));
    for (int i = 1; i < m_points.size(); ++i)
        path.lineTo(toPixel(i, plot));
    p.save();   // перо меняем в save()/restore(), чтобы не повлиять на остальное
    p.setPen(QPen(accent, 2));
    p.drawPath(path);
    p.restore();

    // Подсветка точки под курсором и всплывающая подпись
    if (m_hoverIndex >= 0 && m_hoverIndex < m_points.size()) {
        const QPointF pt = toPixel(m_hoverIndex, plot);

        p.save();
        p.setPen(QPen(grid, 1, Qt::DashLine));
        p.drawLine(QPointF(pt.x(), plot.top()), QPointF(pt.x(), plot.bottom()));
        p.setPen(QPen(accent, 2));
        p.setBrush(palette().color(QPalette::Base));
        p.drawEllipse(pt, POINT_RADIUS, POINT_RADIUS);
        p.restore();

        const RatePoint &rp = m_points.at(m_hoverIndex);
        const QString label = QStringLiteral("%1: %2")
                                  .arg(rp.date.toString(QStringLiteral("dd.MM.yyyy")),
                                       QString::number(rp.value, 'f', 4));
        const QRectF box = QFontMetricsF(font()).boundingRect(label).adjusted(-6, -3, 6, 3);
        // Подпись не должна выходить за границы виджета
        QPointF topLeft(pt.x() - box.width() / 2, pt.y() - box.height() - 10);
        topLeft.setX(std::clamp<qreal>(topLeft.x(), 2, width() - box.width() - 2));
        topLeft.setY(std::max<qreal>(topLeft.y(), 2));
        const QRectF tip(topLeft, box.size());

        p.save();
        p.setPen(QPen(grid, 1));
        p.setBrush(palette().color(QPalette::ToolTipBase));
        p.drawRoundedRect(tip, 4, 4);
        p.setPen(palette().color(QPalette::ToolTipText));
        p.drawText(tip, Qt::AlignCenter, label);
        p.restore();
    }
}

void ChartWidget::mouseMoveEvent(QMouseEvent *event)
{
    // Qt 6: координаты мыши через position(); в Qt 5 такого метода нет
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const qreal x = event->position().x();
#else
    const qreal x = event->localPos().x();
#endif
    const int index = nearestIndex(x);
    if (index != m_hoverIndex) {
        m_hoverIndex = index;
        update();
        if (index >= 0)
            emit pointHovered(m_points.at(index).date, m_points.at(index).value);
    }
    // Лог здесь не пишем: move приходит десятки раз в секунду
}

void ChartWidget::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        update();
        emit hoverCleared();
    }
}
