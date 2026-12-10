#include "adaptivefield.h"

#include <QDebug>
#include <QResizeEvent>

AdaptiveLineEdit::AdaptiveLineEdit(const QString &label, QWidget *parent)
    : QLineEdit(parent)
    , m_label(label)
{
}

void AdaptiveLineEdit::setHorizontalPolicy(QSizePolicy::Policy hp)
{
    QSizePolicy sp = sizePolicy();   // читаем текущую политику, меняем одну ось
    sp.setHorizontalPolicy(hp);
    setSizePolicy(sp);
    updateGeometry();                // просим layout пересчитать место
}

void AdaptiveLineEdit::setVerticalPolicy(QSizePolicy::Policy vp)
{
    QSizePolicy sp = sizePolicy();
    sp.setVerticalPolicy(vp);
    setSizePolicy(sp);
    updateGeometry();
}

void AdaptiveLineEdit::resizeEvent(QResizeEvent *event)
{
    QLineEdit::resizeEvent(event);   // стандартное поведение базового класса
    qDebug() << "[RESIZE]" << m_label << "->" << event->size().width()
             << "x" << event->size().height();
}
