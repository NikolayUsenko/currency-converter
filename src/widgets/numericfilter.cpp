#include "numericfilter.h"

#include <QClipboard>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QRegularExpression>

NumericFilter::NumericFilter(QObject *parent)
    : QObject(parent)
{
}

bool NumericFilter::isDigitsOnly(const QString &text)
{
    if (text.isEmpty())
        return false;
    for (const QChar &c : text) {
        if (!c.isDigit())
            return false;
    }
    return true;
}

bool NumericFilter::isNumber(const QString &text)
{
    // Целая часть и необязательная дробная; разделитель — точка или запятая
    static const QRegularExpression re(
        QStringLiteral("^\\d{1,%1}([.,]\\d{1,%2})?$").arg(MAX_INT_DIGITS).arg(MAX_FRACTION_DIGITS));
    return re.match(text).hasMatch();
}

bool NumericFilter::eventFilter(QObject *watched, QEvent *event)
{
    // --- Клавиатура: основная валидация ---
    if (event->type() == QEvent::KeyPress) {
        // QEvent не QObject: приведение только static_cast после проверки type()
        auto *ke = static_cast<QKeyEvent *>(event);
        const int key = ke->key();
        const Qt::KeyboardModifiers mods = ke->modifiers();
        const QString text = ke->text();

        // 1. Служебные клавиши пропускаем ПО КОДУ, не глядя на text():
        //    у Backspace и стрелок text() пуст, иначе они были бы заблокированы
        switch (key) {
        case Qt::Key_Backspace:
        case Qt::Key_Delete:
        case Qt::Key_Left:
        case Qt::Key_Right:
        case Qt::Key_Home:
        case Qt::Key_End:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Escape:
            return false;
        }

        // 2. Ctrl-комбинации: не ломаем копирование, выделение, отмену.
        //    Вставку проверяем отдельно по содержимому буфера обмена
        if (mods & Qt::ControlModifier) {
            if (key == Qt::Key_V) {
                const QString clip = QGuiApplication::clipboard()->text().trimmed();
                if (clip.isEmpty() || isNumber(clip))
                    return false;
                emit inputBlocked(tr("вставка не числа: «%1»").arg(clip.left(20)));
                return true;
            }
            return false;
        }

        // Shift+Insert — альтернативный канал вставки
        if ((mods & Qt::ShiftModifier) && key == Qt::Key_Insert) {
            const QString clip = QGuiApplication::clipboard()->text().trimmed();
            if (clip.isEmpty() || isNumber(clip))
                return false;
            emit inputBlocked(tr("вставка не числа: «%1»").arg(clip.left(20)));
            return true;
        }

        // 3. Цифры пропускаем
        if (isDigitsOnly(text))
            return false;

        // 4. Десятичный разделитель: допустим один на всё поле
        if (text == QLatin1String(".") || text == QLatin1String(",")) {
            if (auto *edit = qobject_cast<QLineEdit *>(watched)) {
                const bool hasSeparator = edit->text().contains(QRegularExpression(QStringLiteral("[.,]")));
                const bool replacing = edit->selectedText().contains(QRegularExpression(QStringLiteral("[.,]")));
                if (hasSeparator && !replacing) {
                    emit inputBlocked(tr("разделитель уже есть в числе"));
                    return true;
                }
            }
            return false;
        }

        // 5. Всё остальное (буквы, знаки, пробел) блокируем
        emit inputBlocked(text.isEmpty() ? tr("клавиша с кодом %1").arg(key)
                                         : tr("символ «%1»").arg(text));
        return true;   // съесть: символ в поле не попадёт
    }

    // --- Каналы, обходящие клавиатуру ---
    // Контекстное меню не блокируем (там обычные Копировать/Вставить, а вставку
    // дополнительно проверяет QRegularExpressionValidator поля), drag&drop закрываем
    if (event->type() == QEvent::Drop) {
        emit inputBlocked(tr("перетаскивание текста в поле"));
        return true;
    }

    // Всё прочее (Paint, Focus, KeyRelease…) пропускаем без изменений
    return QObject::eventFilter(watched, event);
}
