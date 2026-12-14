#include "dbmanager.h"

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
