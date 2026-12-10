#ifndef SAMPLEDATA_H
#define SAMPLEDATA_H

#include <QList>
#include <QString>

#include "rate.h"

/**
 * @brief Тестовые данные для разработки интерфейса.
 *
 * Временное решение до этапов 4–5, когда курсы будут браться из SQLite и API ЦБ.
 */
namespace SampleData {

// Стартовый набор курсов (рубль + несколько валют)
QList<Rate> rates();

// Детерминированная «история» курса за days последних дней; последняя точка = current
QList<RatePoint> history(const QString &code, double current, int days = 30);

}

#endif // SAMPLEDATA_H
