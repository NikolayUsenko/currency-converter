#include "hotkeyfilter.h"

#include <QDebug>
#include <QEvent>
#include <QKeyEvent>

HotkeyFilter::HotkeyFilter(QObject *parent)
    : QObject(parent)
{
}

bool HotkeyFilter::eventFilter(QObject * /*watched*/, QEvent *event)
{
    // БЫСТРЫЙ ОТСЕВ: фильтр на qApp видит paint, timer, move и т. д.
    // Без этой строки приложение тормозило бы на каждом событии
    if (event->type() != QEvent::KeyPress)
        return false;

    auto *ke = static_cast<QKeyEvent *>(event);
    if (ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_F) {
        qDebug() << "[HOTKEY] Ctrl+F перехвачен на уровне приложения";
        emit findRequested();
        return true;   // съесть: сочетание не уйдёт дальше и не сработает дважды
    }
    return false;      // остальные клавиши — стандартная доставка
}
