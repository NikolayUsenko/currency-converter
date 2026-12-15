#include "exchangeio.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {

constexpr int JSON_VERSION = 1;

QString number(double value)
{
    return QString::number(value, 'g', 12);   // без хвоста нулей, точность хватает для курсов
}

const QRegularExpression &codeRe()
{
    static const QRegularExpression re(QStringLiteral("^[A-Z]{3}$"));
    return re;
}

bool parseNumber(const QString &text, double *out)
{
    QString normalized = text.trimmed();
    normalized.replace(QLatin1Char(','), QLatin1Char('.'));   // запятая тоже принимается
    bool ok = false;
    *out = normalized.toDouble(&ok);
    return ok;
}

IoStats fail(const QString &text, qint64 elapsedMs = 0)
{
    IoStats s;
    s.ok = false;
    s.error = text;
    s.elapsedMs = elapsedMs;
    return s;
}

// Завершает запись: сверяет итоговый размер и заполняет статистику
IoStats commit(QSaveFile &file, const QString &path, int count, const QElapsedTimer &timer)
{
    if (!file.commit())
        return fail(QStringLiteral("Не удалось сохранить файл (место/права): %1").arg(file.errorString()),
                    timer.elapsed());
    IoStats s;
    s.ok = true;
    s.records = count;
    s.bytes = QFileInfo(path).size();
    s.elapsedMs = timer.elapsed();
    return s;
}

}

QString ExchangeIO::formatName(Format format)
{
    switch (format) {
    case Format::Json: return QStringLiteral("JSON");
    case Format::Xml:  return QStringLiteral("XML");
    case Format::Csv:  return QStringLiteral("CSV");
    }
    return QString();
}

QString ExchangeIO::suffix(Format format)
{
    return formatName(format).toLower();
}

QString ExchangeIO::fileFilter(Format format)
{
    return QStringLiteral("%1 (*.%2)").arg(formatName(format), suffix(format));
}

QString ExchangeIO::validate(const ConversionRecord &r)
{
    if (!r.at.isValid())
        return QStringLiteral("некорректное время");
    if (!codeRe().match(r.from).hasMatch() || !codeRe().match(r.to).hasMatch())
        return QStringLiteral("некорректный код валюты");
    if (r.amount < 0.0 || r.rate <= 0.0 || r.result < 0.0)
        return QStringLiteral("недопустимое число (сумма и результат не меньше 0, курс больше 0)");
    return QString();
}

IoStats ExchangeIO::save(Format format, const QString &path, const QList<ConversionRecord> &records)
{
    switch (format) {
    case Format::Json: return saveJson(path, records);
    case Format::Xml:  return saveXml(path, records);
    case Format::Csv:  return saveCsv(path, records);
    }
    return fail(QStringLiteral("Неизвестный формат"));
}

IoStats ExchangeIO::load(Format format, const QString &path, QList<ConversionRecord> *records)
{
    if (!QFileInfo::exists(path))
        return fail(QStringLiteral("Файл не найден: %1").arg(path));
    switch (format) {
    case Format::Json: return loadJson(path, records);
    case Format::Xml:  return loadXml(path, records);
    case Format::Csv:  return loadCsv(path, records);
    }
    return fail(QStringLiteral("Неизвестный формат"));
}

// ---------- JSON ----------

IoStats ExchangeIO::saveJson(const QString &path, const QList<ConversionRecord> &records)
{
    QElapsedTimer timer;
    timer.start();
    QJsonArray array;
    for (const ConversionRecord &r : records) {
        QJsonObject o;
        o[QStringLiteral("at")] = r.at.toString(Qt::ISODate);
        o[QStringLiteral("from")] = r.from;
        o[QStringLiteral("to")] = r.to;
        o[QStringLiteral("amount")] = r.amount;
        o[QStringLiteral("rate")] = r.rate;
        o[QStringLiteral("result")] = r.result;
        array.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("formatVersion")] = JSON_VERSION;
    root[QStringLiteral("conversions")] = array;

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size())
        return fail(QStringLiteral("Запись не завершена: %1").arg(file.errorString()));
    return commit(file, path, records.size(), timer);
}

IoStats ExchangeIO::loadJson(const QString &path, QList<ConversionRecord> *records)
{
    QElapsedTimer timer;
    timer.start();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()));
    const QByteArray bytes = file.readAll();

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(QStringLiteral("Ошибка JSON (позиция %1): %2")
                        .arg(parseError.offset).arg(parseError.errorString()));
    if (!doc.isObject() || !doc.object().value(QStringLiteral("conversions")).isArray())
        return fail(QStringLiteral("В файле нет массива conversions"));
    if (doc.object().value(QStringLiteral("formatVersion")).toInt() != JSON_VERSION)
        return fail(QStringLiteral("Неподдерживаемая версия формата"));

    QList<ConversionRecord> loaded;
    const QJsonArray array = doc.object().value(QStringLiteral("conversions")).toArray();
    for (int i = 0; i < array.size(); ++i) {
        const QJsonObject o = array.at(i).toObject();
        ConversionRecord r;
        r.at = QDateTime::fromString(o.value(QStringLiteral("at")).toString(), Qt::ISODate);
        r.from = o.value(QStringLiteral("from")).toString().trimmed().toUpper();
        r.to = o.value(QStringLiteral("to")).toString().trimmed().toUpper();
        r.amount = o.value(QStringLiteral("amount")).toDouble(-1);
        r.rate = o.value(QStringLiteral("rate")).toDouble(-1);
        r.result = o.value(QStringLiteral("result")).toDouble(-1);
        const QString problem = validate(r);
        if (!problem.isEmpty())
            return fail(QStringLiteral("Запись %1: %2").arg(i + 1).arg(problem), timer.elapsed());
        loaded.append(r);
    }
    *records = loaded;
    IoStats s;
    s.ok = true;
    s.records = loaded.size();
    s.bytes = bytes.size();
    s.elapsedMs = timer.elapsed();
    return s;
}

// ---------- XML ----------

IoStats ExchangeIO::saveXml(const QString &path, const QList<ConversionRecord> &records)
{
    QElapsedTimer timer;
    timer.start();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));

    QXmlStreamWriter xml(&file);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();   // кодировка UTF-8 по умолчанию
    xml.writeStartElement(QStringLiteral("conversions"));
    xml.writeAttribute(QStringLiteral("version"), QString::number(JSON_VERSION));
    for (const ConversionRecord &r : records) {
        // Специальные символы (&, <, >) writer экранирует сам
        xml.writeStartElement(QStringLiteral("conversion"));
        xml.writeAttribute(QStringLiteral("at"), r.at.toString(Qt::ISODate));
        xml.writeTextElement(QStringLiteral("from"), r.from);
        xml.writeTextElement(QStringLiteral("to"), r.to);
        xml.writeTextElement(QStringLiteral("amount"), number(r.amount));
        xml.writeTextElement(QStringLiteral("rate"), number(r.rate));
        xml.writeTextElement(QStringLiteral("result"), number(r.result));
        xml.writeEndElement();
    }
    xml.writeEndElement();
    xml.writeEndDocument();
    if (xml.hasError())
        return fail(QStringLiteral("Ошибка записи XML"));
    return commit(file, path, records.size(), timer);
}

IoStats ExchangeIO::loadXml(const QString &path, QList<ConversionRecord> *records)
{
    QElapsedTimer timer;
    timer.start();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()));

    QXmlStreamReader xml(&file);
    QList<ConversionRecord> loaded;
    bool rootSeen = false;
    while (!xml.atEnd() && !xml.hasError()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (!rootSeen) {
            if (xml.name() != QLatin1String("conversions"))
                return fail(QStringLiteral("Корневой элемент должен называться conversions"));
            rootSeen = true;
            continue;
        }
        if (xml.name() != QLatin1String("conversion"))
            continue;

        ConversionRecord r;
        r.at = QDateTime::fromString(xml.attributes().value(QStringLiteral("at")).toString(), Qt::ISODate);
        double amount = -1, rate = -1, result = -1;
        bool numbersOk = true;
        // Читаем вложенные элементы записи до её закрывающего тега
        while (!xml.atEnd() && !(xml.tokenType() == QXmlStreamReader::EndElement
                                 && xml.name() == QLatin1String("conversion"))) {
            xml.readNext();
            if (xml.tokenType() != QXmlStreamReader::StartElement)
                continue;
            const QString tag = xml.name().toString();
            const QString text = xml.readElementText();
            if (tag == QLatin1String("from"))
                r.from = text.trimmed().toUpper();
            else if (tag == QLatin1String("to"))
                r.to = text.trimmed().toUpper();
            else if (tag == QLatin1String("amount"))
                numbersOk &= parseNumber(text, &amount);
            else if (tag == QLatin1String("rate"))
                numbersOk &= parseNumber(text, &rate);
            else if (tag == QLatin1String("result"))
                numbersOk &= parseNumber(text, &result);
        }
        r.amount = amount;
        r.rate = rate;
        r.result = result;
        const QString problem = numbersOk ? validate(r) : QStringLiteral("число записано неверно");
        if (!problem.isEmpty())
            return fail(QStringLiteral("Запись %1 (строка %2): %3")
                            .arg(loaded.size() + 1).arg(xml.lineNumber()).arg(problem), timer.elapsed());
        loaded.append(r);
    }
    if (xml.hasError())
        return fail(QStringLiteral("Ошибка XML (строка %1, столбец %2): %3")
                        .arg(xml.lineNumber()).arg(xml.columnNumber()).arg(xml.errorString()),
                    timer.elapsed());
    if (!rootSeen)
        return fail(QStringLiteral("Файл не содержит XML-данных"));

    *records = loaded;
    IoStats s;
    s.ok = true;
    s.records = loaded.size();
    s.bytes = QFileInfo(path).size();
    s.elapsedMs = timer.elapsed();
    return s;
}

// ---------- CSV ----------

IoStats ExchangeIO::saveCsv(const QString &path, const QList<ConversionRecord> &records)
{
    QElapsedTimer timer;
    timer.start();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));

    // Строим всё в QByteArray: так результат одинаков в Qt 5 и Qt 6 (без QTextStream и кодеков)
    QByteArray buffer = QByteArrayLiteral("at;from;to;amount;rate;result\n");
    for (const ConversionRecord &r : records) {
        buffer += (r.at.toString(Qt::ISODate) + QLatin1Char(';') + r.from + QLatin1Char(';') + r.to
                   + QLatin1Char(';') + number(r.amount) + QLatin1Char(';') + number(r.rate)
                   + QLatin1Char(';') + number(r.result) + QLatin1Char('\n')).toUtf8();
    }
    if (file.write(buffer) != buffer.size())
        return fail(QStringLiteral("Запись не завершена: %1").arg(file.errorString()));
    return commit(file, path, records.size(), timer);
}

IoStats ExchangeIO::loadCsv(const QString &path, QList<ConversionRecord> *records)
{
    QElapsedTimer timer;
    timer.start();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()));

    QList<ConversionRecord> loaded;
    int lineNumber = 0;
    bool headerSeen = false;
    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine()).trimmed();
        ++lineNumber;
        if (lineNumber == 1 && line.startsWith(QChar(0xFEFF)))
            line.remove(0, 1);   // BOM из Excel
        if (line.isEmpty())
            continue;
        if (!headerSeen) {
            if (line.compare(QLatin1String("at;from;to;amount;rate;result"), Qt::CaseInsensitive) != 0)
                return fail(QStringLiteral("Неверный заголовок CSV (строка %1)").arg(lineNumber));
            headerSeen = true;
            continue;
        }
        const QStringList f = line.split(QLatin1Char(';'));
        if (f.size() != 6)
            return fail(QStringLiteral("Строка %1: ожидалось 6 полей, получено %2")
                            .arg(lineNumber).arg(f.size()), timer.elapsed());
        ConversionRecord r;
        r.at = QDateTime::fromString(f.at(0).trimmed(), Qt::ISODate);
        r.from = f.at(1).trimmed().toUpper();
        r.to = f.at(2).trimmed().toUpper();
        const bool numbersOk = parseNumber(f.at(3), &r.amount) && parseNumber(f.at(4), &r.rate)
                               && parseNumber(f.at(5), &r.result);
        const QString problem = numbersOk ? validate(r) : QStringLiteral("число записано неверно");
        if (!problem.isEmpty())
            return fail(QStringLiteral("Строка %1: %2").arg(lineNumber).arg(problem), timer.elapsed());
        loaded.append(r);
    }
    if (!headerSeen)
        return fail(QStringLiteral("Файл пуст или не содержит заголовка"));

    *records = loaded;
    IoStats s;
    s.ok = true;
    s.records = loaded.size();
    s.bytes = QFileInfo(path).size();
    s.elapsedMs = timer.elapsed();
    return s;
}

// ---------- Сравнение форматов ----------

QList<ExchangeIO::FormatReport> ExchangeIO::compare(const QList<ConversionRecord> &records, QString *error)
{
    QList<FormatReport> reports;
    QTemporaryDir dir;   // временный каталог удалится вместе с объектом
    if (!dir.isValid()) {
        if (error)
            *error = QStringLiteral("Не удалось создать временный каталог");
        return reports;
    }
    for (Format format : {Format::Json, Format::Xml, Format::Csv}) {
        FormatReport report;
        report.format = format;
        const QString path = dir.filePath(QStringLiteral("compare.") + suffix(format));
        report.write = save(format, path, records);
        if (report.write.ok) {
            QList<ConversionRecord> back;
            report.read = load(format, path, &back);
        }
        reports.append(report);
    }
    return reports;
}
