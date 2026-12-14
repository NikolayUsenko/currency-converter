#ifndef DBMANAGER_H
#define DBMANAGER_H

#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <QString>

#include "conversionrecord.h"
#include "rate.h"

/**
 * @brief Слой доступа к базе SQLite: подключение, схема, чтение и запись (ЛР11).
 *
 * Не QObject: сигналов, слотов и свойств нет. Соединение именованное, поэтому
 * несколько баз и модулей не мешают друг другу. Все изменения выполняются в
 * транзакциях с откатом, а значения передаются только через bindValue().
 * Таблицы:
 *   rates(code, name, value, date)            — текущие курсы
 *   rate_history(code, date, value)           — дневная история курсов
 *   conversions(id, at, from_code, to_code, …) — журнал конвертаций
 */
class DbManager
{
public:
    explicit DbManager(const QString &connectionName = QStringLiteral("currencyconverter"));
    ~DbManager();

    // Открывает базу в каталоге данных пользователя, при отказе — в запасном каталоге
    bool open(QString *error = nullptr);
    // Создаёт таблицы и индексы, если их ещё нет (повторный вызов безопасен)
    bool ensureSchema(QString *error = nullptr);

    QSqlDatabase connection() const;
    QString connectionName() const { return m_name; }
    QString path() const { return m_path; }
    bool isOpen() const;

    static QString defaultPath();
    static QString fallbackPath();

private:
    Q_DISABLE_COPY(DbManager)   // копия дважды удалила бы соединение
    static void setError(QString *error, const QString &text);
    bool openAt(const QString &path, QString *reason);

    QString m_name;   // имя соединения, а не сам объект подключения
    QString m_path;
};

#endif // DBMANAGER_H
