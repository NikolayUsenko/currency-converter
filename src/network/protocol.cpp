#include "protocol.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace Protocol {

QByteArray encode(const QJsonObject &packet)
{
    return QJsonDocument(packet).toJson(QJsonDocument::Compact);
}

bool decode(const QByteArray &datagram, QJsonObject *packet, QString *error)
{
    const auto fail = [error](const QString &text) {
        if (error)
            *error = text;
        return false;
    };

    if (datagram.isEmpty())
        return fail(QStringLiteral("Пустая датаграмма"));
    if (datagram.size() > MAX_DATAGRAM_SIZE)
        return fail(QStringLiteral("Датаграмма больше допустимого размера: %1 байт").arg(datagram.size()));

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(datagram, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(QStringLiteral("Датаграмма не разобрана: %1").arg(parseError.errorString()));
    if (!document.isObject())
        return fail(QStringLiteral("Ожидался JSON-объект"));

    const QJsonObject object = document.object();
    // Без типа и идентификатора отправителя пакет не имеет смысла
    if (!object.value(QStringLiteral("type")).isString()
        || !object.value(QStringLiteral("id")).isString())
        return fail(QStringLiteral("В пакете нет обязательных полей type и id"));

    if (packet)
        *packet = object;
    return true;
}

QJsonObject toJson(const StampedRate &item)
{
    // Короткие ключи: в датаграмму 1200 байт помещается больше курсов
    QJsonObject o;
    o[QStringLiteral("c")] = item.rate.code;
    o[QStringLiteral("n")] = item.rate.name;
    o[QStringLiteral("v")] = item.rate.value;
    o[QStringLiteral("d")] = item.rate.date.toString(Qt::ISODate);
    o[QStringLiteral("t")] = double(item.stamp);   // qint64 в JSON передаётся как число
    return o;
}

bool fromJson(const QJsonObject &o, StampedRate *item)
{
    StampedRate parsed;
    parsed.rate.code = o.value(QStringLiteral("c")).toString().trimmed().toUpper();
    parsed.rate.name = o.value(QStringLiteral("n")).toString();
    parsed.rate.value = o.value(QStringLiteral("v")).toDouble();
    parsed.rate.date = QDate::fromString(o.value(QStringLiteral("d")).toString(), Qt::ISODate);
    parsed.stamp = qint64(o.value(QStringLiteral("t")).toDouble());

    // Пакет приходит из сети: ему нельзя верить, проверяем каждое поле
    if (parsed.rate.code.size() != 3 || parsed.rate.value <= 0.0 || parsed.stamp < 0)
        return false;
    if (parsed.rate.name.isEmpty())
        parsed.rate.name = parsed.rate.code;
    if (!parsed.rate.date.isValid())
        parsed.rate.date = QDate::currentDate();

    if (item)
        *item = parsed;
    return true;
}

}
