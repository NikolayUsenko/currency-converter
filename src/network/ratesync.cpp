#include "ratesync.h"

#include "ratemodel.h"

#include <QDateTime>
#include <QDebug>
#include <QTimer>

RateSync::RateSync(RateModel *model, QObject *parent)
    : QObject(parent)
    , m_model(model)
    , m_udp(new UdpSync(this))
    , m_flushTimer(new QTimer(this))
{
    m_flushTimer->setSingleShot(true);
    m_flushTimer->setInterval(FLUSH_DELAY_MS);
    connect(m_flushTimer, &QTimer::timeout, this, &RateSync::flushChanges);

    connect(m_udp, &UdpSync::peerFound, this, &RateSync::onPeerFound);
    connect(m_udp, &UdpSync::peersChanged, this, &RateSync::statusChanged);
    connect(m_udp, &UdpSync::ratesReceived, this, &RateSync::onRatesReceived);
    connect(m_udp, &UdpSync::deliveryFailed, this, [this](const QString &peerName, const QString &) {
        emit deliveryFailed(peerName);
    });
    connect(m_udp, &UdpSync::networkError, this, &RateSync::problem);
    connect(m_udp, &UdpSync::logLine, this, [this](const QString &line) {
        qDebug().noquote() << "[SYNC]" << line;
        emit logLine(line);
    });

    // Любое локальное изменение модели помечается и уходит узлам
    connect(m_model, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                markLocalRows(topLeft.row(), bottomRight.row());
            });
    connect(m_model, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex &, int first, int last) { markLocalRows(first, last); });
}

bool RateSync::enable(const QString &nodeName, QString *error)
{
    if (m_enabled)
        return true;
    if (!m_udp->start(nodeName, error))
        return false;
    m_enabled = true;
    emit statusChanged();
    return true;
}

void RateSync::disable()
{
    if (!m_enabled)
        return;
    m_flushTimer->stop();
    m_dirty.clear();
    m_udp->stop();
    m_enabled = false;
    emit statusChanged();
}

int RateSync::peerCount() const
{
    return m_enabled ? m_udp->peers().size() : 0;
}

QStringList RateSync::peerDescriptions() const
{
    QStringList result;
    for (const UdpSync::Peer &peer : m_udp->peers())
        result << QStringLiteral("%1 (%2:%3)").arg(peer.name, peer.address.toString()).arg(peer.port);
    return result;
}

void RateSync::markLocalRows(int first, int last)
{
    // Во время применения чужих данных модель тоже сообщает об изменениях:
    // их нельзя рассылать обратно, иначе узлы бесконечно пересылали бы курсы друг другу
    if (!m_enabled || m_applying)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int row = first; row <= last; ++row) {
        const QString code = m_model->rate(row).code;
        if (code.isEmpty())
            continue;
        m_stamps.insert(code, now);
        m_dirty.insert(code);
    }
    m_flushTimer->start();   // перезапуск: серия правок станет одной рассылкой
}

QList<StampedRate> RateSync::stampedRates(const QSet<QString> &codes) const
{
    QList<StampedRate> list;
    const QList<Rate> all = m_model->rates();
    for (const Rate &r : all) {
        if (!codes.isEmpty() && !codes.contains(r.code))
            continue;
        if (r.code == Currency::BASE_CODE)
            continue;   // курс рубля всегда 1 и не синхронизируется
        StampedRate item;
        item.rate = r;
        item.stamp = m_stamps.value(r.code, 0);
        list.append(item);
        if (list.size() >= MAX_RATES_PER_SYNC) {
            qWarning() << "[SYNC] набор курсов обрезан до" << MAX_RATES_PER_SYNC;
            break;
        }
    }
    return list;
}

void RateSync::flushChanges()
{
    if (!m_enabled || m_dirty.isEmpty())
        return;
    const QSet<QString> codes = m_dirty;
    m_dirty.clear();
    if (m_udp->peers().isEmpty())
        return;   // отправлять некому: новый узел получит полный набор при знакомстве

    const QList<StampedRate> list = stampedRates(codes);
    if (!list.isEmpty())
        m_udp->sendRatesToAll(list);
}

void RateSync::sendAll()
{
    if (!m_enabled)
        return;
    const QList<StampedRate> list = stampedRates({});
    if (!list.isEmpty())
        m_udp->sendRatesToAll(list);
}

void RateSync::onPeerFound(const UdpSync::Peer &peer)
{
    // Знакомство: новый узел сразу получает наш текущий набор курсов
    const QList<StampedRate> list = stampedRates({});
    if (!list.isEmpty())
        m_udp->sendRates(peer, list);
}

void RateSync::onRatesReceived(const UdpSync::Peer &from, const QList<StampedRate> &rates)
{
    // Принимаем только то, что новее нашего. При равных метках ничего не меняем:
    // так два узла с одинаковыми данными не гоняют друг другу одно и то же
    QList<Rate> accepted;
    QHash<QString, qint64> newStamps;
    for (const StampedRate &item : rates) {
        if (item.stamp > m_stamps.value(item.rate.code, 0)) {
            accepted.append(item.rate);
            newStamps.insert(item.rate.code, item.stamp);
        }
    }
    if (accepted.isEmpty())
        return;

    m_applying = true;   // сигналы модели от этого вызова не рассылаются дальше
    const RateModel::UpsertResult result = m_model->upsertRates(accepted);
    m_applying = false;

    for (auto it = newStamps.constBegin(); it != newStamps.constEnd(); ++it)
        m_stamps.insert(it.key(), it.value());
    emit ratesApplied(from.name, result.added + result.updated);
}
