#ifndef UDPSYNC_H
#define UDPSYNC_H

#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include "protocol.h"

class QUdpSocket;

/**
 * @brief Сетевой слой синхронизации (ЛР12): два сокета, обнаружение узлов,
 *        порции курсов с подтверждением доставки.
 *
 * Личный сокет занимает первый свободный порт диапазона, поэтому два экземпляра
 * работают на одной машине; общий сокет обнаружения привязан в разделяемом режиме.
 * Доменной логики здесь нет: курсы только упаковываются и распаковываются.
 * Q_OBJECT обязателен: класс вводит собственные сигналы.
 */
class UdpSync : public QObject
{
    Q_OBJECT

public:
    struct Peer
    {
        QString id;
        QString name;
        QHostAddress address;
        quint16 port = 0;   // личный порт узла: сюда отправляются порции курсов
    };

    explicit UdpSync(QObject *parent = nullptr);

    bool start(const QString &name, QString *error);
    void stop();
    bool isRunning() const;

    QString instanceId() const { return m_id; }
    QString name() const { return m_name; }
    quint16 chatPort() const { return m_chatPort; }
    QList<Peer> peers() const { return m_peers.values(); }

    // Широковещательное объявление: узлы в той же сети ответят и появятся в списке
    void discover();
    // Прямое объявление конкретному узлу (если широковещание в сети заблокировано)
    void probe(const QHostAddress &address, quint16 port);

    // Отправляет курсы порциями; возвращает число датаграмм или -1 при ошибке
    int sendRates(const Peer &peer, const QList<StampedRate> &rates);
    int sendRatesToAll(const QList<StampedRate> &rates);

    static QStringList localAddresses();

signals:
    void peerFound(const UdpSync::Peer &peer);               // появился новый узел
    void peerLeft(const QString &id, const QString &name);
    void peersChanged();
    void ratesReceived(const UdpSync::Peer &from, const QList<StampedRate> &rates);
    void deliveryConfirmed(const QString &messageId);
    void deliveryFailed(const QString &peerName, const QString &messageId);
    void networkError(const QString &message);
    void logLine(const QString &line);

private slots:
    void readChatSocket();
    void readDiscoverySocket();

private:
    void readSocket(QUdpSocket *socket);
    void handlePacket(const QJsonObject &packet, const QHostAddress &sender, quint16 senderPort);
    bool send(const QJsonObject &packet, const QHostAddress &address, quint16 port);
    QJsonObject basePacket(const QString &type) const;
    // Узел по полям пакета (адрес приводится к IPv4); в список не добавляется
    static Peer peerFromPacket(const QJsonObject &packet, const QHostAddress &sender,
                               quint16 senderPort);
    // Регистрирует узел в списке (только по hello и hello_ack)
    Peer rememberPeer(const QJsonObject &packet, const QHostAddress &sender, quint16 senderPort);
    static QList<QHostAddress> broadcastTargets();

    static constexpr int ACK_TIMEOUT_MS = 3000;   // UDP сам доставку не гарантирует

    QUdpSocket *m_chatSocket = nullptr;
    QUdpSocket *m_discoverySocket = nullptr;
    QString m_id;
    QString m_name;
    quint16 m_chatPort = 0;
    QHash<QString, Peer> m_peers;      // идентификатор узла -> узел
    QHash<QString, QString> m_pending; // код порции -> имя узла, от которого ждём подтверждение
};

Q_DECLARE_METATYPE(UdpSync::Peer)

#endif // UDPSYNC_H
