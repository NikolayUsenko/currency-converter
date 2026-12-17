#include <QApplication>
#include <QFile>
#include <QPixmap>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QDebug>

// A real SQLite query and decoded embedded image catch missing Qt plugins
// and lost resource initialization in a static/object-library build.
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QFile about(QStringLiteral(":/currency/about.txt"));
    if (!about.open(QIODevice::ReadOnly) || about.readAll().trimmed().isEmpty()
        || QPixmap(QStringLiteral(":/currency/icon.png")).isNull()) {
        qCritical() << "Embedded resources unavailable";
        return 1;
    }
    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    db.setDatabaseName(QStringLiteral(":memory:"));
    if (!db.open()) {
        qCritical() << "QSQLITE unavailable:" << QSqlDatabase::drivers();
        return 2;
    }
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT 1")) || !query.next() || query.value(0).toInt() != 1)
        return 3;
    return 0;
}
