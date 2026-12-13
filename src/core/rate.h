#ifndef RATE_H
#define RATE_H

#include <QDate>
#include <QMetaType>
#include <QString>

namespace Currency {
// Базовая валюта: курсы ЦБ РФ задаются в рублях за 1 единицу валюты
inline const QString BASE_CODE = QStringLiteral("RUB");
}

/**
 * @brief Курс одной валюты к рублю (сущность проекта).
 *
 * Чистые данные без QObject (как структура Shape в ЛР6).
 */
struct Rate
{
    QString code;        // ISO-код валюты, например "USD"
    QString name;        // название, например "Доллар США"
    double value = 1.0;  // стоимость 1 единицы валюты в рублях
    QDate date;          // дата курса
};

// Нужно для передачи Rate в сигналах между потоками (queued connection)
Q_DECLARE_METATYPE(Rate)

/**
 * @brief Точка истории курса: значение на дату (для графика).
 */
struct RatePoint
{
    QDate date;
    double value = 0.0;
};

#endif // RATE_H
