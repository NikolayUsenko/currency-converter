#ifndef EXCHANGEIO_H
#define EXCHANGEIO_H

#include <QList>
#include <QString>

#include "conversionrecord.h"

/**
 * @brief Результат одной операции чтения или записи файла обмена.
 */
struct IoStats
{
    bool ok = false;
    int records = 0;          // сколько записей записано или прочитано
    qint64 bytes = 0;         // размер файла
    qint64 elapsedMs = 0;     // время операции
    QString error;            // причина неудачи (для пользователя)
};

/**
 * @brief Обмен журналом конвертаций с другими программами: JSON, XML и CSV (ЛР14).
 *
 * Статические методы без GUI. Запись атомарная (QSaveFile), чтение строгое:
 * файл с ошибкой отвергается целиком с указанием места, а не «чинится» молча.
 */
class ExchangeIO
{
public:
    enum class Format { Json, Xml, Csv };

    static QString formatName(Format format);     // «JSON», «XML», «CSV»
    static QString suffix(Format format);         // «json», «xml», «csv»
    static QString fileFilter(Format format);     // для QFileDialog

    static IoStats save(Format format, const QString &path, const QList<ConversionRecord> &records);
    static IoStats load(Format format, const QString &path, QList<ConversionRecord> *records);

    // Сравнение форматов на одном наборе: размер файла и время записи и чтения
    struct FormatReport
    {
        Format format = Format::Json;
        IoStats write;
        IoStats read;
    };
    static QList<FormatReport> compare(const QList<ConversionRecord> &records, QString *error);

private:
    static IoStats saveJson(const QString &path, const QList<ConversionRecord> &records);
    static IoStats saveXml(const QString &path, const QList<ConversionRecord> &records);
    static IoStats saveCsv(const QString &path, const QList<ConversionRecord> &records);
    static IoStats loadJson(const QString &path, QList<ConversionRecord> *records);
    static IoStats loadXml(const QString &path, QList<ConversionRecord> *records);
    static IoStats loadCsv(const QString &path, QList<ConversionRecord> *records);

    // Проверка записи одинакова для всех форматов; возвращает текст ошибки или пустую строку
    static QString validate(const ConversionRecord &record);
};

#endif // EXCHANGEIO_H
