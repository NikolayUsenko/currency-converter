#include "converter.h"
#include "validation.h"

double Converter::convert(double amount, double fromRate, double toRate, bool *ok)
{
    if (ok)
        *ok = false;
    if (!Validation::isAmount(amount) || !Validation::isRate(fromRate) ||
        !Validation::isRate(toRate))
        return 0.0;

    // frexp/scalbn избегают промежуточного переполнения и на MSVC, где
    // long double не шире double (например, 2 * DBL_MAX / DBL_MAX).
    int ea = 0, ef = 0, et = 0;
    const double a = std::frexp(amount, &ea);
    const double f = std::frexp(fromRate, &ef);
    const double t = std::frexp(toRate, &et);
    const double result = std::scalbn(a * f / t, ea + ef - et);
    if (!std::isfinite(result) || (amount > 0 && result == 0))
        return 0.0;
    if (ok)
        *ok = true;
    return result;
}
