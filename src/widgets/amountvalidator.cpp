#include "amountvalidator.h"
#include "validation.h"

namespace {
QValidator::State classify(const QString &input)
{
    int whole = 0, fraction = 0;
    bool separator = false;
    for (const QChar c : input) {
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9')) {
            if (separator) {
                if (++fraction > 4)
                    return QValidator::Invalid;
            } else if (++whole > 12) {
                return QValidator::Invalid;
            }
        } else if (!separator && whole > 0 && (c == QLatin1Char('.') || c == QLatin1Char(','))) {
            separator = true;
        } else {
            return QValidator::Invalid;
        }
    }
    return whole == 0 || (separator && fraction == 0) ? QValidator::Intermediate
                                                       : QValidator::Acceptable;
}
}

QValidator::State AmountValidator::validate(QString &input, int &) const
{
    return classify(input);
}

bool AmountValidator::parse(const QString &input, double *amount)
{
    if (classify(input) != Acceptable)
        return false;
    QString normalized = input;
    normalized.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double value = normalized.toDouble(&ok);
    if (!ok || !Validation::isAmount(value))
        return false;
    if (amount)
        *amount = value;
    return true;
}
