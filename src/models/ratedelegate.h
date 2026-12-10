#ifndef RATEDELEGATE_H
#define RATEDELEGATE_H

#include <QStyledItemDelegate>

/**
 * @brief Делегат строки списка курсов (ЛР5).
 *
 * Рисует код валюты, название и курс, а при двойном клике открывает
 * QDoubleSpinBox для правки курса.
 * Q_OBJECT не нужен: класс только переопределяет виртуальные методы.
 */
class RateDelegate : public QStyledItemDelegate
{
public:
    explicit RateDelegate(QObject *parent = nullptr);

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;

private:
    static constexpr int ROW_HEIGHT = 36;
    static constexpr int MARGIN = 10;
    static constexpr int MARKER_SIZE = 8;
    static constexpr int EDITOR_DECIMALS = 4;
    static constexpr double EDITOR_MAX = 1000000.0;
    static constexpr double EDITOR_MIN = 0.0001;
};

#endif // RATEDELEGATE_H
