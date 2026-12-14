#ifndef RATESYNC_H
#define RATESYNC_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include "udpsync.h"

class QTimer;
class RateModel;

/**
 * @brief Синхронизация курсов между экземплярами приложения (КТ-5.3).
 *
 * Связывает модель курсов с сетевым слоем UdpSync:
 *  - локальные правки собираются и рассылаются узлам одной порцией;
 *  - новому узлу сразу отправляется текущий набор курсов;
 *  - входящие курсы применяются, только если новее локальных (по метке времени),
 *    и не рассылаются дальше, поэтому «эха» между узлами не возникает.
 * Удаление курса не синхронизируется: без «надгробий» оно не отличимо от отсутствия данных.
 */
class RateSync : public QObject
{
    Q_OBJECT

public:
    explicit RateSync(RateModel *model, QObject *parent = nullptr);

    bool enable(const QString &nodeName, QString *error);
    void disable();
    bool isEnabled() const { return m_enabled; }

    UdpSync *transport() const { return m_udp; }
    int peerCount() const;
    QStringList peerDescriptions() const;   // «имя (адрес:порт)» для подсказки

    // Принудительно отправить все курсы всем известным узлам
    void sendAll();

signals:
    void statusChanged();                                         // включение или список узлов
    void ratesApplied(const QString &peerName, int appliedCount); // принято от соседа
    void deliveryFailed(const QString &peerName);
    void problem(const QString &message);
    void logLine(const QString &line);

private slots:
    void onPeerFound(const UdpSync::Peer &peer);
    void onRatesReceived(const UdpSync::Peer &from, const QList<StampedRate> &rates);
    void flushChanges();

private:
    void markLocalRows(int first, int last);
    QList<StampedRate> stampedRates(const QSet<QString> &codes) const;   // пустой набор = все

    static constexpr int FLUSH_DELAY_MS = 300;   // объединяем серию правок в одну рассылку
    static constexpr int MAX_RATES_PER_SYNC = 500;

    RateModel *m_model;
    UdpSync *m_udp;
    QTimer *m_flushTimer;
    bool m_enabled = false;
    bool m_applying = false;                  // идёт применение чужих данных: не рассылать
    QHash<QString, qint64> m_stamps;          // код -> время последнего изменения (мс)
    QSet<QString> m_dirty;                    // коды, изменённые локально и ещё не отправленные
};

#endif // RATESYNC_H
