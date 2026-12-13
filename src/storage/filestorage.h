#ifndef FILESTORAGE_H
#define FILESTORAGE_H

#include <QList>
#include <QString>

#include "rate.h"

/**
 * @brief Хранение курсов в файлах: JSON (основной формат автосохранения)
 *        и компактный бинарный формат CCB (ЛР10).
 *
 * Обычный класс без QObject: сигналов, слотов и свойств нет, поэтому Q_OBJECT
 * не нужен. Запись атомарная (QSaveFile): при сбое старый файл остаётся целым.
 * Все методы возвращают false и заполняют error, а не бросают исключения.
 */
class FileStorage
{
public:
    // Каталог данных приложения (создаётся при необходимости): зависит от ОС
    // и от имени организации/приложения, заданных в main()
    static QString storageDirectory();
    static QString defaultJsonPath();

    static bool saveJson(const QString &path, const QList<Rate> &rates, QString *error = nullptr);
    static bool loadJson(const QString &path, QList<Rate> *rates, QString *error = nullptr);

    static bool saveBinary(const QString &path, const QList<Rate> &rates, QString *error = nullptr);
    static bool loadBinary(const QString &path, QList<Rate> *rates, QString *error = nullptr);

private:
    static void setError(QString *error, const QString &text);
    static bool isValid(const Rate &rate);
};

#endif // FILESTORAGE_H
