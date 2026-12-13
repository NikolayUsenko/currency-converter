#ifndef EXPORTER_H
#define EXPORTER_H

#include <QString>

/**
 * @brief Запись курсов в файлы для обмена с другими программами.
 *
 * Все методы статические и не трогают GUI, поэтому их можно вызывать
 * из любого потока (например, через QtConcurrent::run).
 */
class Exporter
{
public:
    // Создаёт большой тестовый CSV (с заведомо битыми строками) для проверки
    // фонового импорта. rows — количество строк данных
    static bool generateSampleCsv(const QString &path, int rows, QString *error = nullptr);

private:
    static void setError(QString *error, const QString &text);
};

#endif // EXPORTER_H
