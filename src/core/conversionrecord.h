#ifndef CONVERSIONRECORD_H
#define CONVERSIONRECORD_H

#include <QDateTime>
#include <QString>

/**
 * @brief Одна запись журнала конвертаций: что и по какому курсу было пересчитано.
 *
 * Чистые данные, общие для базы (DbManager) и файлов обмена (ExchangeIO).
 */
struct ConversionRecord
{
    QDateTime at;       // когда выполнена конвертация
    QString from;       // исходная валюта
    QString to;         // целевая валюта
    double amount = 0.0;
    double rate = 0.0;  // курс пары на момент конвертации
    double result = 0.0;
};

#endif // CONVERSIONRECORD_H
