#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>

#include "rate.h"

/**
 * @brief Прикладной протокол синхронизации курсов по UDP (ЛР12).
 *
 * Одна датаграмма — одно компактное JSON-сообщение. Типы пакетов:
 *   hello / hello_ack — обнаружение узлов, bye — прощание,
 *   rates — порция курсов, ack — подтверждение доставки порции.
 */
namespace Protocol {

constexpr quint16 DISCOVERY_PORT = 45455;     // общий порт обнаружения (разделяемый)
constexpr quint16 CHAT_PORT_FIRST = 45460;    // личные порты экземпляров выбираются
constexpr quint16 CHAT_PORT_LAST = 45469;     //   из этого диапазона по очереди
constexpr int MAX_DATAGRAM_SIZE = 1400;       // запас против фрагментации при MTU 1500
constexpr int PACKET_PAYLOAD_LIMIT = 1200;    // предел полезной нагрузки порции курсов

QByteArray encode(const QJsonObject &packet);
bool decode(const QByteArray &datagram, QJsonObject *packet, QString *error);

}

/**
 * @brief Курс с меткой времени изменения (мс от эпохи): по ней решается,
 *        чьё значение новее при конфликте.
 */
struct StampedRate
{
    Rate rate;
    qint64 stamp = 0;
};
Q_DECLARE_METATYPE(StampedRate)

namespace Protocol {

QJsonObject toJson(const StampedRate &item);
// false, если в объекте нет кода, положительного курса или он повреждён
bool fromJson(const QJsonObject &object, StampedRate *item);

}

#endif // PROTOCOL_H
