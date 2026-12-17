#include "ratemodel.h"
#include "validation.h"

#include <QDebug>

RateModel::RateModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int RateModel::rowCount(const QModelIndex &parent) const
{
    // У списковой модели нет вложенных уровней
    return parent.isValid() ? 0 : m_rates.size();
}

QVariant RateModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rates.size())
        return {};

    const Rate &r = m_rates.at(index.row());
    switch (role) {
    case Qt::DisplayRole:   // для QComboBox: только код валюты
    case CodeRole:
        return r.code;
    case Qt::ToolTipRole:
    case NameRole:
        return r.name;
    case Qt::EditRole:      // значение, которое правит делегат
    case ValueRole:
        return r.value;
    case DateRole:
        return r.date;
    case SearchRole:
        return r.code + QLatin1Char(' ') + r.name;
    default:
        return {};
    }
}

bool RateModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.model() != this || index.row() >= m_rates.size() ||
        index.column() != 0 || role != Qt::EditRole || m_rates.at(index.row()).code == Currency::BASE_CODE)
        return false;

    bool ok = false;
    const double newValue = value.toDouble(&ok);
    if (!ok || !Validation::isRate(newValue))   // курс должен быть положительным числом
        return false;

    m_rates[index.row()].value = newValue;
    emit dataChanged(index, index, {Qt::EditRole, ValueRole});
    qDebug() << "[MODEL] курс" << m_rates.at(index.row()).code << "изменён на" << newValue;
    return true;
}

Qt::ItemFlags RateModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    Qt::ItemFlags f = QAbstractListModel::flags(index);
    // Курс базовой валюты (рубля) всегда равен 1 и не редактируется
    if (m_rates.at(index.row()).code != Currency::BASE_CODE)
        f |= Qt::ItemIsEditable;
    return f;
}

bool RateModel::removeRows(int row, int count, const QModelIndex &parent)
{
    if (parent.isValid() || count <= 0 || row < 0 || row + count > m_rates.size())
        return false;

    beginRemoveRows(QModelIndex(), row, row + count - 1);
    for (int i = 0; i < count; ++i)
        m_rates.removeAt(row);
    rebuildIndex();   // строки после удалённых сдвинулись
    endRemoveRows();
    qDebug() << "[MODEL] удалено строк:" << count << ", осталось:" << m_rates.size();
    return true;
}

bool RateModel::addRate(const Rate &rate)
{
    if (!Validation::isQuote(rate.code, rate.value) || m_rowByCode.contains(rate.code))
        return false;

    const int row = m_rates.size();
    beginInsertRows(QModelIndex(), row, row);
    m_rates.append(rate);
    m_rowByCode.insert(rate.code, row);
    endInsertRows();
    qDebug() << "[MODEL] добавлен курс" << rate.code << rate.value;
    return true;
}

void RateModel::setRates(const QList<Rate> &rates)
{
    beginResetModel();
    m_rates.clear();
    m_rowByCode.clear();
    for (Rate r : rates) {
        if (r.code == Currency::BASE_CODE)
            r.value = 1.0;  // восстанавливаем неизменную базу даже из старого файла
        if (!Validation::isQuote(r.code, r.value) || m_rowByCode.contains(r.code))
            continue;
        m_rowByCode.insert(r.code, m_rates.size());
        m_rates.append(r);
    }
    if (m_rates.size() != rates.size())
        qWarning() << "[MODEL] skipped invalid or duplicate rows:" << rates.size() - m_rates.size();
    endResetModel();
}

void RateModel::rebuildIndex()
{
    m_rowByCode.clear();
    for (int i = 0; i < m_rates.size(); ++i)
        m_rowByCode.insert(m_rates.at(i).code, i);
}

RateModel::UpsertResult RateModel::upsertRates(const QList<Rate> &rates)
{
    UpsertResult result;
    QList<Rate> fresh;                 // новые коды в порядке появления
    QHash<QString, int> freshIndex;    // код -> позиция в fresh (повторы внутри пакета)
    int firstChanged = -1;
    int lastChanged = -1;

    for (Rate r : rates) {
        r.code = r.code.trimmed().toUpper();   // "usd" и "USD" — одна и та же валюта
        // Рубль всегда равен 1, мусорные строки не принимаем
        if (!Validation::isQuote(r.code, r.value) || r.code == Currency::BASE_CODE)
            continue;

        const int row = m_rowByCode.value(r.code, -1);
        if (row >= 0) {
            // Существующая валюта: последняя строка пакета побеждает
            m_rates[row].value = r.value;
            if (r.date.isValid())
                m_rates[row].date = r.date;
            if (!r.name.isEmpty() && r.name != r.code)
                m_rates[row].name = r.name;
            firstChanged = (firstChanged < 0) ? row : qMin(firstChanged, row);
            lastChanged = qMax(lastChanged, row);
            ++result.updated;
        } else if (freshIndex.contains(r.code)) {
            fresh[freshIndex.value(r.code)] = r;   // повтор нового кода внутри пакета
            ++result.updated;
        } else {
            freshIndex.insert(r.code, fresh.size());
            fresh.append(r);
            ++result.added;
        }
    }

    if (firstChanged >= 0)
        emit dataChanged(index(firstChanged), index(lastChanged));

    if (!fresh.isEmpty()) {
        const int first = m_rates.size();
        beginInsertRows(QModelIndex(), first, first + fresh.size() - 1);   // один сигнал на пакет
        for (const Rate &r : fresh) {
            m_rowByCode.insert(r.code, m_rates.size());
            m_rates.append(r);
        }
        endInsertRows();
    }
    Q_ASSERT(m_rowByCode.size() == m_rates.size());
    return result;
}

Rate RateModel::rate(int row) const
{
    return (row >= 0 && row < m_rates.size()) ? m_rates.at(row) : Rate();
}

int RateModel::indexOfCode(const QString &code) const
{
    return m_rowByCode.value(code, -1);
}
