#include "fadedialog.h"

#include <QEasingCurve>
#include <QLabel>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVBoxLayout>

FadeDialog::FadeDialog(const QString &title, const QString &text, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    auto *lay = new QVBoxLayout(this);
    auto *label = new QLabel(text, this);
    label->setTextFormat(Qt::RichText);
    auto *ok = new QPushButton(tr("Закрыть"), this);
    lay->addWidget(label);
    lay->addWidget(ok);
    // Лямбда-приёмник с контекстом this: собственный сигнал не нужен,
    // поэтому Q_OBJECT этому классу не требуется
    connect(ok, &QPushButton::clicked, this, [this] { fadeOutAndClose(); });
}

void FadeDialog::showAnimated()
{
    m_closing = false;
    setWindowOpacity(0.0);      // свойство окна верхнего уровня
    show();
    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(FADE_IN_MS);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::InOutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void FadeDialog::fadeOutAndClose()
{
    if (m_closing)
        return;   // повторный клик во время исчезновения игнорируем
    m_closing = true;

    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(FADE_OUT_MS);
    a->setStartValue(windowOpacity());
    a->setEndValue(0.0);
    a->setEasingCurve(QEasingCurve::OutQuad);
    connect(a, &QPropertyAnimation::finished, this, [this] {
        hide();
        setWindowOpacity(1.0);   // вернуть непрозрачность к следующему показу
        m_closing = false;
    });
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void FadeDialog::reject()
{
    fadeOutAndClose();
}
