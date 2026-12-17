#include "dbmanager.h"
#include "validation.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStringList>
#include <QVariant>

DbManager::DbManager(const QString &connectionName)
    : m_name(connectionName)
{
}

DbManager::~DbManager()
{
    {
        // Локальная копия живёт только в этом блоке: после его конца ссылка
        // на соединение освобождена, и removeDatabase() не жалуется
        QSqlDatabase db = QSqlDatabase::database(m_name, false);
        if (db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_name);
    qDebug() << "[DB] соединение закрыто и удалено:" << m_name;
}

void DbManager::setError(QString *error, const QString &text)
{
    if (error)
        *error = text;
}

QString DbManager::defaultPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("rates.db"));
}

QString DbManager::fallbackPath()
{
    // Локальный (не перемещаемый) каталог профиля: запасное место на случай,
    // если основной каталог защищён политикой или недоступен
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return QDir(dir).filePath(QStringLiteral("rates.db"));
}

QSqlDatabase DbManager::connection() const
{
    return QSqlDatabase::database(m_name, false);   // false: не открывать заново
}

bool DbManager::isOpen() const
{
    return connection().isOpen();
}

bool DbManager::open(QString *error)
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        setError(error, QStringLiteral("Драйвер QSQLITE недоступен. Доступные: %1")
                            .arg(QSqlDatabase::drivers().join(QLatin1String(", "))));
        return false;
    }

    QStringList attempts;
    const QStringList candidates = {defaultPath(), fallbackPath()};
    for (const QString &candidate : candidates) {
        QString reason;
        if (openAt(candidate, &reason)) {
            m_path = candidate;
            qDebug() << "[DB] база открыта:" << m_path;
            return true;
        }
        attempts << QStringLiteral("%1 — %2").arg(candidate, reason);
    }
    setError(error, QStringLiteral("Не удалось открыть базу данных.\n%1")
                        .arg(attempts.join(QLatin1Char('\n'))));
    return false;
}

bool DbManager::openAt(const QString &path, QString *reason)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) {
        *reason = QStringLiteral("каталог не создан (нет прав или места)");
        return false;
    }

    QSqlDatabase db = QSqlDatabase::contains(m_name)
            ? QSqlDatabase::database(m_name, false)
            : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name);
    db.setDatabaseName(path);
    if (db.open())
        return true;

    // Диагностика: причина, код, права на каталог и свободное место
    const QSqlError sqlError = db.lastError();
    const QStorageInfo storage(dir);
    *reason = QStringLiteral("ошибка: %1; код: %2; каталог для записи: %3; свободно: %4")
                  .arg(sqlError.text().trimmed(), sqlError.nativeErrorCode(),
                       QFileInfo(dir).isWritable() ? QStringLiteral("доступен")
                                                   : QStringLiteral("запрещён"),
                       storage.isValid() ? QLocale().formattedDataSize(storage.bytesAvailable())
                                         : QStringLiteral("неизвестно"));
    return false;
}

bool DbManager::ensureSchema(QString *error)
{
    if (!isOpen()) {
        setError(error, QStringLiteral("База не открыта"));
        return false;
    }

    // Каждый запрос идемпотентен: повторный запуск не ломает существующие данные.
    // CHECK не пускает в базу нулевые и отрицательные курсы даже в обход приложения
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS rates ("
                       "code TEXT PRIMARY KEY,"
                       "name TEXT NOT NULL,"
                       "value REAL NOT NULL CHECK (value > 0),"
                       "date TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS rate_history ("
                       "code TEXT NOT NULL,"
                       "date TEXT NOT NULL,"
                       "value REAL NOT NULL CHECK (value > 0),"
                       "PRIMARY KEY (code, date))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS conversions ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "at TEXT NOT NULL,"
                       "from_code TEXT NOT NULL,"
                       "to_code TEXT NOT NULL,"
                       "amount REAL NOT NULL,"
                       "rate REAL NOT NULL,"
                       "result REAL NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_conversions_at ON conversions(at)"),
    };

    QSqlQuery query(connection());
    for (const QString &sql : statements) {
        if (!query.exec(sql)) {
            // Это ошибка СХЕМЫ (в отличие от ошибки данных, например нарушения UNIQUE)
            setError(error, QStringLiteral("Не удалось подготовить схему базы: %1")
                                .arg(query.lastError().text()));
            return false;
        }
    }
    return true;
}

void DbManager::noteWrite()
{
    m_lastWrite = QFileInfo(m_path).lastModified();
}

bool DbManager::runBatch(const QString &sql, int count,
                         const std::function<void(QSqlQuery &, int)> &bind, QString *error,
                         int *affected)
{
    int changed = 0;
    QSqlDatabase db = connection();
    if (!db.isOpen()) {
        setError(error, QStringLiteral("База не открыта"));
        return false;
    }
    if (!db.transaction()) {
        setError(error, QStringLiteral("Не удалось начать транзакцию: %1").arg(db.lastError().text()));
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        const QString message = query.lastError().text();
        db.rollback();
        setError(error, QStringLiteral("Запрос не подготовлен: %1").arg(message));
        return false;
    }
    for (int i = 0; i < count; ++i) {
        bind(query, i);
        if (!query.exec()) {
            const QString message = query.lastError().text();
            db.rollback();   // откатываем весь пакет, а не только последнюю строку
            setError(error, QStringLiteral("Пакет отменён (откат): %1").arg(message));
            return false;
        }
        changed += qMax(0, query.numRowsAffected());
    }
    if (!db.commit()) {
        const QString message = db.lastError().text();
        db.rollback();
        setError(error, QStringLiteral("Не удалось зафиксировать транзакцию: %1").arg(message));
        return false;
    }
    noteWrite();
    if (affected)
        *affected = changed;
    return true;
}

// ---------- Курсы ----------

int DbManager::rateCount() const
{
    QSqlQuery query(connection());
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM rates")) && query.next())
        return query.value(0).toInt();
    return -1;
}

bool DbManager::loadRates(QList<Rate> *rates, QString *error) const
{
    QSqlQuery query(connection());
    if (!query.exec(QStringLiteral("SELECT code, name, value, date FROM rates ORDER BY rowid"))) {
        setError(error, QStringLiteral("Не удалось прочитать курсы: %1").arg(query.lastError().text()));
        return false;
    }
    QList<Rate> loaded;
    while (query.next()) {
        Rate r;
        r.code = query.value(0).toString();
        r.name = query.value(1).toString();
        r.value = query.value(2).toDouble();
        r.date = QDate::fromString(query.value(3).toString(), Qt::ISODate);
        loaded.append(r);
    }
    *rates = loaded;
    return true;
}

bool DbManager::replaceRates(const QList<Rate> &rates, QString *error)
{
    for (const Rate &r : rates) {
        if (!Validation::isQuote(r.code, r.value)) {
            setError(error, QStringLiteral("Некорректный курс: таблица не изменена"));
            return false;
        }
    }
    QSqlDatabase db = connection();
    if (!db.isOpen()) {
        setError(error, QStringLiteral("База не открыта"));
        return false;
    }
    if (!db.transaction()) {
        setError(error, QStringLiteral("Не удалось начать транзакцию: %1").arg(db.lastError().text()));
        return false;
    }

    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("DELETE FROM rates"))) {
        const QString message = query.lastError().text();
        db.rollback();
        setError(error, QStringLiteral("Не удалось очистить таблицу курсов: %1").arg(message));
        return false;
    }
    if (!query.prepare(QStringLiteral("INSERT INTO rates (code, name, value, date) VALUES (?, ?, ?, ?)"))) {
        const QString message = query.lastError().text();
        db.rollback();
        setError(error, QStringLiteral("Запрос не подготовлен: %1").arg(message));
        return false;
    }
    for (const Rate &r : rates) {
        query.bindValue(0, r.code);
        query.bindValue(1, r.name);
        query.bindValue(2, r.value);
        query.bindValue(3, r.date.isValid() ? r.date.toString(Qt::ISODate)
                                            : QDate::currentDate().toString(Qt::ISODate));
        if (!query.exec()) {
            // Ошибка данных (например, CHECK или повтор кода): прежний набор остаётся
            const QString message = query.lastError().text();
            db.rollback();
            setError(error, QStringLiteral("Курс %1 не записан, изменения отменены: %2")
                                .arg(r.code, message));
            return false;
        }
    }
    if (!db.commit()) {
        const QString message = db.lastError().text();
        db.rollback();
        setError(error, QStringLiteral("Не удалось зафиксировать транзакцию: %1").arg(message));
        return false;
    }
    noteWrite();
    return true;
}

// ---------- История ----------

bool DbManager::saveSnapshot(const QDate &date, const QList<Rate> &rates, QString *error)
{
    if (!date.isValid()) {
        setError(error, QStringLiteral("Некорректная дата снимка курсов"));
        return false;
    }
    for (const Rate &r : rates) {
        if (!Validation::isQuote(r.code, r.value)) {
            setError(error, QStringLiteral("Некорректный курс: снимок не сохранён"));
            return false;
        }
    }
    const QString day = date.toString(Qt::ISODate);
    return runBatch(QStringLiteral("INSERT OR REPLACE INTO rate_history (code, date, value) VALUES (?, ?, ?)"),
                    rates.size(),
                    [&](QSqlQuery &q, int i) {
                        q.bindValue(0, rates.at(i).code);
                        q.bindValue(1, day);
                        q.bindValue(2, rates.at(i).value);
                    },
                    error);
}

QList<RatePoint> DbManager::history(const QString &code, int days) const
{
    QList<RatePoint> points;
    QSqlQuery query(connection());
    if (!query.prepare(QStringLiteral(
            "SELECT date, value FROM rate_history WHERE code = ? AND date >= ? ORDER BY date")))
        return points;
    query.bindValue(0, code);
    query.bindValue(1, QDate::currentDate().addDays(-days).toString(Qt::ISODate));
    if (!query.exec())
        return points;
    while (query.next()) {
        RatePoint p;
        p.date = QDate::fromString(query.value(0).toString(), Qt::ISODate);
        p.value = query.value(1).toDouble();
        points.append(p);
    }
    return points;
}

// ---------- Журнал конвертаций ----------

bool DbManager::addConversions(const QList<ConversionRecord> &records, QString *error,
                               int *inserted, bool skipDuplicates)
{
    if (inserted)
        *inserted = 0;
    for (const ConversionRecord &r : records) {
        const QString reason = Validation::recordError(r);
        if (!reason.isEmpty()) {
            setError(error, QStringLiteral("Конвертация не записана: %1").arg(reason));
            return false;
        }
    }
    const QString plain = QStringLiteral(
        "INSERT INTO conversions (at, from_code, to_code, amount, rate, result) "
        "VALUES (?, ?, ?, ?, ?, ?)");
    // Вариант без дубликатов: запись добавляется, только если такой ещё нет
    const QString unique = QStringLiteral(
        "INSERT INTO conversions (at, from_code, to_code, amount, rate, result) "
        "SELECT ?, ?, ?, ?, ?, ? WHERE NOT EXISTS ("
        "SELECT 1 FROM conversions WHERE at = ? AND from_code = ? AND to_code = ? "
        "AND amount = ? AND rate = ?)");

    int affected = 0;
    const bool ok = runBatch(skipDuplicates ? unique : plain, records.size(),
                             [&](QSqlQuery &q, int i) {
                                 const ConversionRecord &r = records.at(i);
                                 const QString at = r.at.toString(Qt::ISODate);
                                 q.bindValue(0, at);
                                 q.bindValue(1, r.from);
                                 q.bindValue(2, r.to);
                                 q.bindValue(3, r.amount);
                                 q.bindValue(4, r.rate);
                                 q.bindValue(5, r.result);
                                 if (skipDuplicates) {
                                     q.bindValue(6, at);
                                     q.bindValue(7, r.from);
                                     q.bindValue(8, r.to);
                                     q.bindValue(9, r.amount);
                                     q.bindValue(10, r.rate);
                                 }
                             },
                             error, &affected);
    if (ok && inserted)
        *inserted = affected;
    return ok;
}

bool DbManager::loadConversions(QList<ConversionRecord> *records, QString *error) const
{
    QSqlQuery query(connection());
    if (!query.exec(QStringLiteral(
            "SELECT at, from_code, to_code, amount, rate, result FROM conversions ORDER BY id"))) {
        setError(error, QStringLiteral("Не удалось прочитать журнал: %1").arg(query.lastError().text()));
        return false;
    }
    QList<ConversionRecord> loaded;
    while (query.next()) {
        ConversionRecord r;
        r.at = QDateTime::fromString(query.value(0).toString(), Qt::ISODate);
        r.from = query.value(1).toString();
        r.to = query.value(2).toString();
        r.amount = query.value(3).toDouble();
        r.rate = query.value(4).toDouble();
        r.result = query.value(5).toDouble();
        loaded.append(r);
    }
    *records = loaded;
    return true;
}

int DbManager::conversionCount() const
{
    QSqlQuery query(connection());
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM conversions")) && query.next())
        return query.value(0).toInt();
    return -1;
}

bool DbManager::clearConversions(QString *error)
{
    return runBatch(QStringLiteral("DELETE FROM conversions"), 1, [](QSqlQuery &, int) {}, error);
}
