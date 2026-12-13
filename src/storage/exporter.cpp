#include "exporter.h"

#include "csvformat.h"

#include <QByteArray>
#include <QDate>
#include <QSaveFile>
#include <QtMath>

namespace {

struct SampleCurrency
{
    const char *code;
    const char *name;
    double base;
};

// Половина кодов уже есть в стартовых данных (обновятся), половина — новые
const SampleCurrency SAMPLE_CURRENCIES[] = {
    {"USD", "Доллар США", 92.5},        {"EUR", "Евро", 100.3},
    {"GBP", "Фунт стерлингов", 117.1},  {"CNY", "Китайский юань", 12.8},
    {"KZT", "Казахстанский тенге", 0.19}, {"JPY", "Японская иена", 0.62},
    {"CHF", "Швейцарский франк", 105.4}, {"TRY", "Турецкая лира", 2.9},
    {"INR", "Индийская рупия", 1.1},     {"BRL", "Бразильский реал", 18.7},
    {"AED", "Дирхам ОАЭ", 25.2},         {"PLN", "Польский злотый", 23.1},
};
constexpr int SAMPLE_COUNT = int(sizeof(SAMPLE_CURRENCIES) / sizeof(SAMPLE_CURRENCIES[0]));
constexpr int BROKEN_EVERY = 5000;   // каждая такая строка заведомо повреждена
constexpr int FLUSH_EVERY = 10000;   // сбрасываем буфер в файл порциями
constexpr int HISTORY_DAYS = 30;

}

void Exporter::setError(QString *error, const QString &text)
{
    if (error)
        *error = text;
}

bool Exporter::exportCsv(const QString &path, const QList<Rate> &rates, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));
        return false;
    }

    QByteArray buffer = (CsvFormat::HEADER + QLatin1Char('\n')).toUtf8();
    for (const Rate &r : rates) {
        // Разделитель и перевод строки в названии сломали бы структуру файла
        QString name = r.name;
        name.replace(CsvFormat::SEPARATOR, QLatin1Char(',')).replace(QLatin1Char('\n'), QLatin1Char(' '));
        buffer += QStringLiteral("%1;%2;%3;%4\n")
                      .arg(r.code, name, QString::number(r.value, 'g', 12), r.date.toString(Qt::ISODate))
                      .toUtf8();
    }
    if (file.write(buffer) != buffer.size()) {
        setError(error, QStringLiteral("Ошибка записи: %1").arg(file.errorString()));
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("Не удалось сохранить файл (место/права): %1")
                            .arg(file.errorString()));
        return false;
    }
    return true;
}

bool Exporter::generateSampleCsv(const QString &path, int rows, QString *error)
{
    // Атомарная запись: при сбое старый файл остаётся целым
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Не удалось создать файл: %1").arg(file.errorString()));
        return false;
    }

    QByteArray buffer = (CsvFormat::HEADER + QLatin1Char('\n')).toUtf8();
    const QDate today = QDate::currentDate();

    for (int i = 0; i < rows; ++i) {
        if (i % BROKEN_EVERY == BROKEN_EVERY - 1) {
            // Заведомо битые строки: проверка счётчика пропущенных
            buffer += (i / BROKEN_EVERY) % 2 == 0 ? "XX;слишком короткий код;12.5;2026-01-01\n"
                                                  : "BAD;ошибка курса;abc;2026-01-01\n";
        } else {
            const SampleCurrency &c = SAMPLE_CURRENCIES[i % SAMPLE_COUNT];
            const double value = c.base * (1.0 + 0.05 * qSin(i / 500.0));
            const QDate date = today.addDays(-(i % HISTORY_DAYS));
            buffer += QStringLiteral("%1;%2;%3;%4\n")
                          .arg(QString::fromLatin1(c.code), QString::fromUtf8(c.name),
                               QString::number(value, 'f', 4), date.toString(Qt::ISODate))
                          .toUtf8();
        }
        if (i % FLUSH_EVERY == FLUSH_EVERY - 1) {
            if (file.write(buffer) != buffer.size()) {
                setError(error, QStringLiteral("Ошибка записи: %1").arg(file.errorString()));
                return false;
            }
            buffer.clear();
        }
    }
    if (!buffer.isEmpty() && file.write(buffer) != buffer.size()) {
        setError(error, QStringLiteral("Ошибка записи: %1").arg(file.errorString()));
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("Не удалось сохранить файл (место/права): %1")
                            .arg(file.errorString()));
        return false;
    }
    return true;
}
