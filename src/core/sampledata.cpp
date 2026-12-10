#include "sampledata.h"

#include <QRandomGenerator>
#include <QtMath>

// M_PI не определён в MSVC без _USE_MATH_DEFINES, поэтому своя константа
static constexpr double PI = 3.14159265358979323846;

namespace SampleData {

QList<Rate> rates()
{
    const QDate today = QDate::currentDate();
    return {
        {QStringLiteral("RUB"), QStringLiteral("Российский рубль"), 1.0,     today},
        {QStringLiteral("USD"), QStringLiteral("Доллар США"),       92.5,    today},
        {QStringLiteral("EUR"), QStringLiteral("Евро"),             100.3,   today},
        {QStringLiteral("GBP"), QStringLiteral("Фунт стерлингов"),  117.1,   today},
        {QStringLiteral("CNY"), QStringLiteral("Китайский юань"),   12.8,    today},
        {QStringLiteral("KZT"), QStringLiteral("Казахстанский тенге"), 0.19, today},
    };
}

QList<RatePoint> history(const QString &code, double current, int days)
{
    constexpr double AMPLITUDE = 0.03;   // размах колебаний ±3%
    constexpr double NOISE = 0.01;       // случайная добавка ±1%

    // Генератор с фиксированным зерном: у одной валюты всегда одна и та же кривая
    QRandomGenerator rng(qHash(code));
    const double phase = rng.bounded(1.0) * PI;

    QList<RatePoint> points;
    const QDate today = QDate::currentDate();
    for (int i = days - 1; i >= 0; --i) {
        const double wave = qSin((days - 1 - i) / 4.0 + phase) * AMPLITUDE;
        const double noise = (rng.bounded(1.0) - 0.5) * 2.0 * NOISE;
        RatePoint p;
        p.date = today.addDays(-i);
        p.value = (i == 0) ? current : current * (1.0 + wave + noise);
        points.append(p);
    }
    return points;
}

}
