#include "converter.h"

double Converter::convert(double amount, double fromRate, double toRate, bool *ok)
{
    // Защита от деления на ноль и отрицательных курсов
    if (fromRate <= 0.0 || toRate <= 0.0) {
        if (ok)
            *ok = false;
        return 0.0;
    }
    if (ok)
        *ok = true;
    return amount * fromRate / toRate;
}
