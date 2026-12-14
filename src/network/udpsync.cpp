#include "udpsync.h"

#include <QAbstractSocket>
#include <QDebug>
#include <QJsonArray>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>

UdpSync::UdpSync(QObject *parent)
    : QObject(parent)
{
}

QStringList UdpSync::localAddresses()
{
    QStringList result;
    const auto addresses = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : addresses) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
            result << address.toString();
    }
    return result;
}

QList<QHostAddress> UdpSync::broadcastTargets()
{
    QList<QHostAddress> targets;
    const auto add = [&targets](const QHostAddress &a) {
        if (!a.isNull() && !targets.contains(a))
            targets.append(a);
    };

    add(QHostAddress::Broadcast);
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                add(entry.broadcast());   // у каждой подсети свой широковещательный адрес
        }
    }
    add(QHostAddress::LocalHost);   // два экземпляра на одной машине
    return targets;
}

bool UdpSync::start(const QString &name, QString *error)
{
    stop();
    m_name = name;
    m_id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    m_chatSocket = new QUdpSocket(this);
    m_discoverySocket = new QUdpSocket(this);
    connect(m_chatSocket, &QUdpSocket::readyRead, this, &UdpSync::readChatSocket);
    connect(m_discoverySocket, &QUdpSocket::readyRead, this, &UdpSync::readDiscoverySocket);
    connect(m_chatSocket, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit networkError(QStringLiteral("Ошибка сокета обмена: %1").arg(m_chatSocket->errorString()));
    });
    connect(m_discoverySocket, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit networkError(QStringLiteral("Ошибка сокета обнаружения: %1")
                              .arg(m_discoverySocket->errorString()));
    });

    // Личный порт — монопольно, первый свободный из диапазона: занятый порт даёт отказ,
    // и экземпляр переходит к следующему
    bool bound = false;
    for (quint16 port = Protocol::CHAT_PORT_FIRST; port <= Protocol::CHAT_PORT_LAST; ++port) {
        if (m_chatSocket->bind(QHostAddress::AnyIPv4, port, QUdpSocket::DontShareAddress)) {
            m_chatPort = port;
            bound = true;
            break;
        }
    }
    if (!bound) {
        if (error)
            *error = QStringLiteral("Все порты %1–%2 заняты: запущено слишком много экземпляров")
                         .arg(Protocol::CHAT_PORT_FIRST).arg(Protocol::CHAT_PORT_LAST);
        stop();
        return false;
    }

    // Порт обнаружения общий для всех экземпляров: разделяемая привязка
    if (!m_discoverySocket->bind(QHostAddress::AnyIPv4, Protocol::DISCOVERY_PORT,
                                 QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть порт обнаружения %1: %2")
                         .arg(Protocol::DISCOVERY_PORT).arg(m_discoverySocket->errorString());
        stop();
        return false;
    }

    // Два экземпляра на одной машине носят одно имя компьютера: порт делает имя уникальным
    m_name = QStringLiteral("%1:%2").arg(name).arg(m_chatPort);

    emit logLine(QStringLiteral("[BIND] узел %3, обмен на порту %1, обнаружение на порту %2")
                     .arg(m_chatPort).arg(Protocol::DISCOVERY_PORT).arg(m_name));
    discover();
    return true;
}

void UdpSync::stop()
{
    if (isRunning()) {
        // Прощание: соседи уберут нас из списка сразу, а не по таймауту
        const QJsonObject bye = basePacket(QStringLiteral("bye"));
        for (const QHostAddress &address : broadcastTargets())
            send(bye, address, Protocol::DISCOVERY_PORT);
        emit logLine(QStringLiteral("[BYE] отправлено прощание"));
    }
    if (m_chatSocket) {
        m_chatSocket->close();
        m_chatSocket->deleteLater();
        m_chatSocket = nullptr;
    }
    if (m_discoverySocket) {
        m_discoverySocket->close();
        m_discoverySocket->deleteLater();
        m_discoverySocket = nullptr;
    }
    const bool hadPeers = !m_peers.isEmpty();
    m_peers.clear();
    m_pending.clear();
    m_chatPort = 0;
    if (hadPeers)
        emit peersChanged();
}

bool UdpSync::isRunning() const
{
    return m_chatSocket && m_chatSocket->state() == QAbstractSocket::BoundState;
}

QJsonObject UdpSync::basePacket(const QString &type) const
{
    QJsonObject packet;
    packet[QStringLiteral("type")] = type;
    packet[QStringLiteral("id")] = m_id;
    packet[QStringLiteral("name")] = m_name;
    packet[QStringLiteral("port")] = int(m_chatPort);
    return packet;
}

bool UdpSync::send(const QJsonObject &packet, const QHostAddress &address, quint16 port)
{
    if (!m_chatSocket) {
        emit networkError(QStringLiteral("Сокет не создан: сначала включите синхронизацию"));
        return false;
    }
    const QByteArray datagram = Protocol::encode(packet);
    if (datagram.size() > Protocol::MAX_DATAGRAM_SIZE) {
        emit networkError(QStringLiteral("Пакет размером %1 байт превышает лимит %2 байт")
                              .arg(datagram.size()).arg(Protocol::MAX_DATAGRAM_SIZE));
        return false;
    }
    if (m_chatSocket->writeDatagram(datagram, address, port) != datagram.size()) {
        emit networkError(QStringLiteral("Отправка на %1:%2 не выполнена: %3")
                              .arg(address.toString()).arg(port).arg(m_chatSocket->errorString()));
        return false;
    }
    return true;
}

void UdpSync::discover()
{
    if (!isRunning())
        return;
    const QJsonObject hello = basePacket(QStringLiteral("hello"));
    const auto targets = broadcastTargets();
    for (const QHostAddress &address : targets)
        send(hello, address, Protocol::DISCOVERY_PORT);
    emit logLine(QStringLiteral("[DISCOVER] объявление разослано на %1 адресов").arg(targets.size()));
}

void UdpSync::probe(const QHostAddress &address, quint16 port)
{
    if (!isRunning())
        return;
    send(basePacket(QStringLiteral("hello")), address, port);
    emit logLine(QStringLiteral("[PROBE] объявление узлу %1:%2").arg(address.toString()).arg(port));
}

int UdpSync::sendRates(const Peer &peer, const QList<StampedRate> &rates)
{
    if (!isRunning())
        return -1;
    if (rates.isEmpty())
        return 0;

    // Курсы режутся на порции по размеру закодированных объектов, чтобы каждая
    // датаграмма гарантированно умещалась в лимит
    int sent = 0;
    QJsonArray chunk;
    int used = 0;
    const auto flush = [&]() -> bool {
        if (chunk.isEmpty())
            return true;
        const QString messageId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QJsonObject packet = basePacket(QStringLiteral("rates"));
        packet[QStringLiteral("msgId")] = messageId;
        packet[QStringLiteral("ack")] = true;
        packet[QStringLiteral("rates")] = chunk;
        chunk = QJsonArray();
        used = 0;
        if (!send(packet, peer.address, peer.port))
            return false;
        ++sent;
        m_pending.insert(messageId, peer.name);
        QTimer::singleShot(ACK_TIMEOUT_MS, this, [this, messageId] {
            // Если подтверждение так и не пришло, доставка считается неудавшейся
            const auto it = m_pending.find(messageId);
            if (it == m_pending.end())
                return;
            const QString peerName = it.value();
            m_pending.erase(it);
            emit logLine(QStringLiteral("[TIMEOUT] нет подтверждения от %1, код %2")
                             .arg(peerName, messageId.left(8)));
            emit deliveryFailed(peerName, messageId);
        });
        return true;
    };

    for (const StampedRate &item : rates) {
        const QJsonObject object = Protocol::toJson(item);
        const int size = Protocol::encode(object).size() + 1;
        if (used + size > Protocol::PACKET_PAYLOAD_LIMIT && !flush())
            return -1;
        chunk.append(object);
        used += size;
    }
    if (!flush())
        return -1;

    emit logLine(QStringLiteral("[SEND] %1 курсов узлу %2: датаграмм %3")
                     .arg(rates.size()).arg(peer.name).arg(sent));
    return sent;
}

int UdpSync::sendRatesToAll(const QList<StampedRate> &rates)
{
    int total = 0;
    for (const Peer &peer : m_peers) {
        const int n = sendRates(peer, rates);
        if (n > 0)
            total += n;
    }
    return total;
}

void UdpSync::readChatSocket()
{
    readSocket(m_chatSocket);
}

void UdpSync::readDiscoverySocket()
{
    readSocket(m_discoverySocket);
}

void UdpSync::readSocket(QUdpSocket *socket)
{
    if (!socket)
        return;
    // Один сигнал готовности может означать несколько датаграмм
    while (socket->hasPendingDatagrams()) {
        QByteArray buffer(int(socket->pendingDatagramSize()), Qt::Uninitialized);
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 read = socket->readDatagram(buffer.data(), buffer.size(), &sender, &senderPort);
        if (read < 0) {
            emit networkError(QStringLiteral("Приём не удался: %1").arg(socket->errorString()));
            continue;
        }
        buffer.resize(int(read));

        QJsonObject packet;
        QString problem;
        if (!Protocol::decode(buffer, &packet, &problem)) {
            emit logLine(QStringLiteral("[DROP] от %1: %2").arg(sender.toString(), problem));
            continue;   // мусор из сети не должен ронять программу
        }
        handlePacket(packet, sender, senderPort);
    }
}

UdpSync::Peer UdpSync::peerFromPacket(const QJsonObject &packet, const QHostAddress &sender,
                                       quint16 senderPort)
{
    Peer peer;
    peer.id = packet.value(QStringLiteral("id")).toString();
    peer.name = packet.value(QStringLiteral("name")).toString();
    // Порт берём из пакета, а если его нет — из источника датаграммы
    const int declared = packet.value(QStringLiteral("port")).toInt(0);
    peer.port = declared > 0 ? quint16(declared) : senderPort;
    peer.address = sender;
    // Адрес вида ::ffff:a.b.c.d приводим к обычному IPv4
    bool ok = false;
    const quint32 v4 = sender.toIPv4Address(&ok);
    if (ok)
        peer.address = QHostAddress(v4);
    return peer;
}

UdpSync::Peer UdpSync::rememberPeer(const QJsonObject &packet, const QHostAddress &sender,
                                    quint16 senderPort)
{
    const Peer peer = peerFromPacket(packet, sender, senderPort);
    const bool isNew = !m_peers.contains(peer.id);
    m_peers.insert(peer.id, peer);
    if (isNew) {
        emit logLine(QStringLiteral("[PEER] %1 (%2:%3)")
                         .arg(peer.name, peer.address.toString()).arg(peer.port));
        emit peerFound(peer);
        emit peersChanged();
    }
    return peer;
}

void UdpSync::handlePacket(const QJsonObject &packet, const QHostAddress &sender, quint16 senderPort)
{
    const QString senderId = packet.value(QStringLiteral("id")).toString();
    if (senderId == m_id)
        return;   // собственные широковещательные пакеты возвращаются к нам: игнорируем

    const QString type = packet.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("hello")) {
        const Peer peer = rememberPeer(packet, sender, senderPort);
        send(basePacket(QStringLiteral("hello_ack")), peer.address, peer.port);   // ответ лично
        return;
    }
    if (type == QLatin1String("hello_ack")) {
        rememberPeer(packet, sender, senderPort);
        return;
    }
    if (type == QLatin1String("bye")) {
        const Peer left = m_peers.take(senderId);
        if (!left.id.isEmpty()) {
            emit logLine(QStringLiteral("[BYE] %1 покинул сеть").arg(left.name));
            emit peerLeft(left.id, left.name);
            emit peersChanged();
        }
        return;
    }
    if (type == QLatin1String("rates")) {
        // Известный узел берём из списка, неизвестного — только для ответа и в список
        // не добавляем: узлы появляются лишь через hello, иначе любой пакет из сети
        // стал бы «участником» и получал бы рассылки
        const Peer peer = m_peers.contains(senderId) ? m_peers.value(senderId)
                                                     : peerFromPacket(packet, sender, senderPort);
        QList<StampedRate> list;
        int skipped = 0;
        const QJsonArray array = packet.value(QStringLiteral("rates")).toArray();
        for (const QJsonValue &value : array) {
            StampedRate item;
            if (Protocol::fromJson(value.toObject(), &item))
                list.append(item);
            else
                ++skipped;   // повреждённые записи пропускаем, остальные принимаем
        }
        if (skipped > 0)
            emit logLine(QStringLiteral("[DROP] пропущено повреждённых курсов: %1").arg(skipped));
        emit logLine(QStringLiteral("[RECV] %1 курсов от %2").arg(list.size()).arg(peer.name));
        if (!list.isEmpty())
            emit ratesReceived(peer, list);

        if (packet.value(QStringLiteral("ack")).toBool()) {
            QJsonObject confirmation = basePacket(QStringLiteral("ack"));
            confirmation[QStringLiteral("ackFor")] = packet.value(QStringLiteral("msgId")).toString();
            send(confirmation, peer.address, peer.port);
        }
        return;
    }
    if (type == QLatin1String("ack")) {
        const QString messageId = packet.value(QStringLiteral("ackFor")).toString();
        if (m_pending.remove(messageId) > 0) {
            emit logLine(QStringLiteral("[ACK] доставка подтверждена, код %1").arg(messageId.left(8)));
            emit deliveryConfirmed(messageId);
        }
        return;
    }
    emit logLine(QStringLiteral("[DROP] неизвестный тип пакета: %1").arg(type));
}
