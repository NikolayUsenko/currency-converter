#ifndef CHARTWIDGET_H
#define CHARTWIDGET_H

#include <QList>
#include <QWidget>

#include "rate.h"

class QPaintEvent;
class QMouseEvent;

/**
 * @brief Кастомный виджет: линейный график истории курса (ЛР6).
 *
 * Данные хранятся как список RatePoint, картина воспроизводится в paintEvent()
 * с локальным QPainter. Цвета берутся из палитры, поэтому виджет корректно
 * выглядит и в светлой, и в тёмной теме. Q_OBJECT нужен ради сигнала pointHovered.
 */
class ChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ChartWidget(QWidget *parent = nullptr);

    // Задаёт заголовок и точки (по возрастанию даты); перерисовывает график
    void setSeries(const QString &title, const QList<RatePoint> &points);
    void clear();

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

signals:
    // Курсор наведён на точку графика (date, value)
    void pointHovered(const QDate &date, double value);
    // Курсор покинул график
    void hoverCleared();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF plotRect() const;                       // область осей внутри виджета
    QPointF toPixel(int index, const QRectF &plot) const;   // точка данных -> пиксели
    int nearestIndex(qreal x) const;               // ближайшая к x точка или -1

    QString m_title;
    QList<RatePoint> m_points;
    double m_min = 0.0;       // границы шкалы Y (с запасом)
    double m_max = 1.0;
    int m_hoverIndex = -1;    // точка под курсором

    static constexpr int MARGIN_LEFT = 56;
    static constexpr int MARGIN_RIGHT = 16;
    static constexpr int MARGIN_TOP = 32;
    static constexpr int MARGIN_BOTTOM = 28;
    static constexpr int GRID_LINES = 4;
    static constexpr double Y_PADDING = 0.08;   // запас шкалы сверху и снизу, доля диапазона
    static constexpr int POINT_RADIUS = 4;
    static constexpr int MIN_WIDTH = 240;
    static constexpr int MIN_HEIGHT = 160;
};

#endif // CHARTWIDGET_H
