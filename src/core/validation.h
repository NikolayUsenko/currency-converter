#ifndef CURRENCY_VALIDATION_H
#define CURRENCY_VALIDATION_H

#include "conversionrecord.h"
#include <QString>
#include <cmath>

namespace Validation {
// Проверяется только формат кода, не его наличие в справочнике ISO.
inline bool isCode(const QString &code)
{
    if (code.size() != 3)
        return false;
    for (QChar c : code)
        if (c < QLatin1Char('A') || c > QLatin1Char('Z'))
            return false;
    return true;
}

inline bool isRate(double value) { return std::isfinite(value) && value > 0.0; }
inline bool isAmount(double value) { return std::isfinite(value) && value >= 0.0; }
inline bool isQuote(const QString &code, double value)
{
    return isCode(code) && isRate(value) && (code != QStringLiteral("RUB") || value == 1.0);
}
inline QString recordError(const ConversionRecord &r)
{
    if (!r.at.isValid())
        return QStringLiteral("некорректное время");
    if (!isCode(r.from) || !isCode(r.to))
        return QStringLiteral("некорректный код валюты");
    if (!isAmount(r.amount) || !isRate(r.rate) || !isAmount(r.result))
        return QStringLiteral("нужны конечные сумма и результат ≥ 0 и курс > 0");
    return {};
}
}
#endif
