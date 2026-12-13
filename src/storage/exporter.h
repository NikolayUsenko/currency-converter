#ifndef EXPORTER_H
#define EXPORTER_H

#include <QList>
#include <QString>

#include "rate.h"

/**
 * @brief Запись курсов в файлы для обмена с другими программами.
 *
 * Все методы статические и не трогают GUI, поэтому их можно вызывать
 * из любого потока (например, через QtConcurrent::run).
 */
class Exporter
{
public:
    // Экспорт курсов в CSV (формат описан в csvformat.h), запись атомарная
    static bool exportCsv(const QString &path, const QList<Rate> &rates, QString *error = nullptr);

    // Создаёт большой тестовый CSV (с заведомо битыми строками) для проверки
    // фонового импорта. rows — количество строк данных
    static bool generateSampleCsv(const QString &path, int rows, QString *error = nullptr);

private:
    static void setError(QString *error, const QString &text);
};

#endif // EXPORTER_H
