#ifndef RATEMODEL_H
#define RATEMODEL_H

#include <QAbstractListModel>
#include <QHash>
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

    // Итог пакетной операции: сколько новых валют добавлено и сколько курсов обновлено
    struct UpsertResult
    {
        int added = 0;
        int updated = 0;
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
    // Пакетное добавление/обновление: новые коды добавляются одним блоком
    // (один сигнал rowsInserted), существующие обновляются (один dataChanged).
    // Некорректные строки и базовая валюта пропускаются.
    UpsertResult upsertRates(const QList<Rate> &rates);
    // Копия всех курсов (для сохранения и экспорта)
    QList<Rate> rates() const { return m_rates; }
    // Заменяет весь список (modelReset)
    void setRates(const QList<Rate> &rates);

    Rate rate(int row) const;
    int indexOfCode(const QString &code) const;

private:
    void rebuildIndex();   // пересобрать m_rowByCode после удаления или замены

    QList<Rate> m_rates;
    QHash<QString, int> m_rowByCode;   // код -> строка: проверка дубликатов за O(1)
};

#endif // RATEMODEL_H
