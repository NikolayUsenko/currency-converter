#ifndef RATEMODEL_H
#define RATEMODEL_H

#include <QAbstractListModel>
#include <QList>

#include "rate.h"

/**
 * @brief Модель списка курсов валют (Model-View, ЛР5).
 *
 * Единственный источник данных о курсах: view и форма конвертации
 * только читают модель и обновляются по её сигналам.
 */
class RateModel : public QAbstractListModel
{
    Q_OBJECT

public:
    // Пользовательские роли для делегата и других потребителей модели
    enum Roles {
        CodeRole = Qt::UserRole + 1,
        NameRole,
        ValueRole,
        DateRole,
        SearchRole   // «код название» для фильтрации и поиска
    };

    explicit RateModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value,
                 int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool removeRows(int row, int count,
                    const QModelIndex &parent = QModelIndex()) override;

    // Добавляет курс в конец списка; false, если код пуст, курс <= 0 или код уже есть
    bool addRate(const Rate &rate);
    // Заменяет весь список (modelReset)
    void setRates(const QList<Rate> &rates);

    Rate rate(int row) const;
    int indexOfCode(const QString &code) const;

private:
    QList<Rate> m_rates;
};

#endif // RATEMODEL_H
