#ifndef CSVFORMAT_H
#define CSVFORMAT_H

#include <QChar>
#include <QString>

/**
 * @brief Формат CSV-файлов курсов: единое описание для экспорта и фонового импорта.
 *
 * Кодировка UTF-8, разделитель «;», десятичная точка (запятая тоже принимается
 * при чтении). Первая строка — заголовок, строки с «#» — комментарии.
 * Пример строки: USD;Доллар США;92.5;2026-12-13
 */
namespace CsvFormat {

inline const QString HEADER = QStringLiteral("code;name;value;date");
inline const QChar SEPARATOR = QLatin1Char(';');
constexpr int MIN_FIELDS = 3;   // code, name, value (дата необязательна)
constexpr int FIELD_CODE = 0;
constexpr int FIELD_NAME = 1;
constexpr int FIELD_VALUE = 2;
constexpr int FIELD_DATE = 3;

}

#endif // CSVFORMAT_H
