#include "ratedelegate.h"

#include "ratemodel.h"

#include <QDebug>
#include <QDoubleSpinBox>
#include <QFont>
#include <QPainter>
#include <QPalette>

RateDelegate::RateDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

QWidget *RateDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &,
                                    const QModelIndex &) const
{
    // Владение редактором берёт view и удаляет его сам
    auto *spin = new QDoubleSpinBox(parent);
    spin->setDecimals(EDITOR_DECIMALS);
    spin->setRange(EDITOR_MIN, EDITOR_MAX);
    spin->setSuffix(QStringLiteral(" ₽"));
    return spin;
}

void RateDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    // Без этого редактор открылся бы со значением по умолчанию
    if (auto *spin = qobject_cast<QDoubleSpinBox *>(editor))
        spin->setValue(index.data(Qt::EditRole).toDouble());
}

void RateDelegate::setModelData(QWidget *editor, QAbstractItemModel *model,
                                const QModelIndex &index) const
{
    if (auto *spin = qobject_cast<QDoubleSpinBox *>(editor)) {
        spin->interpretText();   // учесть текст, введённый, но не подтверждённый
        model->setData(index, spin->value(), Qt::EditRole);
    }
}

void RateDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                                        const QModelIndex &) const
{
    editor->setGeometry(option.rect);   // редактор ровно поверх ячейки
}

QSize RateDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    return QSize(option.rect.width(), ROW_HEIGHT);
}

void RateDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                         const QModelIndex &index) const
{
    const bool selected = option.state & QStyle::State_Selected;
    const QRect r = option.rect;

    // Все изменения состояния painter — внутри save()/restore()
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Фон: выделение или обычный
    if (selected)
        painter->fillRect(r, option.palette.brush(QPalette::Highlight));

    const QColor textColor = option.palette.color(
        selected ? QPalette::HighlightedText : QPalette::Text);

    // Маркер слева: зелёный — обычная валюта, серый — базовая (рубль)
    const QString code = index.data(RateModel::CodeRole).toString();
    painter->setPen(Qt::NoPen);
    painter->setBrush(code == Currency::BASE_CODE ? QColor("#95a5a6") : QColor("#2ecc71"));
    painter->drawEllipse(r.left() + MARGIN, r.center().y() - MARKER_SIZE / 2,
                         MARKER_SIZE, MARKER_SIZE);

    // Код валюты (жирным) и название
    const int textLeft = r.left() + MARGIN * 2 + MARKER_SIZE;
    QFont bold = option.font;
    bold.setBold(true);
    painter->setFont(bold);
    painter->setPen(textColor);
    const QRect codeRect(textLeft, r.top(), 48, r.height());
    painter->drawText(codeRect, Qt::AlignVCenter | Qt::AlignLeft, code);

    // Курс справа: считаем его ширину заранее, чтобы название не наезжало на число
    const QString valueText = QStringLiteral("%1 ₽").arg(
        index.data(RateModel::ValueRole).toDouble(), 0, 'f', 4);
    const int valueWidth = option.fontMetrics.horizontalAdvance(valueText);

    painter->setFont(option.font);
    QColor nameColor = textColor;
    nameColor.setAlpha(170);   // название чуть бледнее кода
    painter->setPen(nameColor);
    const int nameLeft = codeRect.right() + 1;
    const int nameWidth = r.right() - MARGIN - valueWidth - MARGIN - nameLeft;
    // Длинное название обрезается многоточием по доступной ширине
    const QString name = option.fontMetrics.elidedText(
        index.data(RateModel::NameRole).toString(), Qt::ElideRight, qMax(nameWidth, 0));
    painter->drawText(QRect(nameLeft, r.top(), qMax(nameWidth, 0), r.height()),
                      Qt::AlignVCenter | Qt::AlignLeft, name);

    painter->setPen(textColor);
    painter->drawText(QRect(r.left(), r.top(), r.width() - MARGIN, r.height()),
                      Qt::AlignVCenter | Qt::AlignRight, valueText);

    // Тонкий разделитель между строками
    painter->setPen(QColor(0, 0, 0, 30));
    painter->drawLine(r.bottomLeft(), r.bottomRight());

    painter->restore();
}
