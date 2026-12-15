#ifndef DBMANAGER_H
#define DBMANAGER_H

#include <QDateTime>
#include <functional>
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

    // --- Курсы -----------------------------------------------------------
    int rateCount() const;   // -1 при ошибке запроса
    bool loadRates(QList<Rate> *rates, QString *error = nullptr) const;
    // Заменяет все курсы одной транзакцией: либо новый набор целиком, либо прежний
    bool replaceRates(const QList<Rate> &rates, QString *error = nullptr);

    // --- История -----------------------------------------------------------
    // Записывает курсы одного дня (существующие пары код+дата перезаписываются)
    bool saveSnapshot(const QDate &date, const QList<Rate> &rates, QString *error = nullptr);
    // Точки истории валюты за последние days дней по возрастанию даты
    QList<RatePoint> history(const QString &code, int days) const;

    // --- Журнал конвертаций -----------------------------------------------
    // skipDuplicates пропускает записи, уже имеющиеся в журнале (повторный импорт того же файла);
    // inserted получает число реально добавленных записей
    bool addConversions(const QList<ConversionRecord> &records, QString *error = nullptr,
                        int *inserted = nullptr, bool skipDuplicates = false);
    bool loadConversions(QList<ConversionRecord> *records, QString *error = nullptr) const;
    int conversionCount() const;
    bool clearConversions(QString *error = nullptr);

    // Время изменения файла базы сразу после нашей последней записи:
    // по нему отличают собственные изменения от чужих
    QDateTime lastWriteTime() const { return m_lastWrite; }

    static QString defaultPath();
    static QString fallbackPath();

private:
    Q_DISABLE_COPY(DbManager)   // копия дважды удалила бы соединение
    static void setError(QString *error, const QString &text);
    bool openAt(const QString &path, QString *reason);

    void noteWrite();                // запомнить mtime файла после успешной записи
    // Выполняет пакет записей в транзакции; при любой ошибке откатывает всё
    bool runBatch(const QString &sql, int count,
                  const std::function<void(QSqlQuery &, int)> &bind, QString *error,
                  int *affected = nullptr);

    QDateTime m_lastWrite;
    QString m_name;   // имя соединения, а не сам объект подключения
    QString m_path;
};

#endif // DBMANAGER_H
