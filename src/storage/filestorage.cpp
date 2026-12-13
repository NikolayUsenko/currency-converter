#include "filestorage.h"

#include <QDataStream>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr quint32 BINARY_MAGIC = 0x43434231;   // "CCB1"
constexpr quint32 BINARY_VERSION = 1;
constexpr int JSON_VERSION = 1;
constexpr qint32 MAX_RATES = 1000000;          // защита от повреждённого счётчика
}

void FileStorage::setError(QString *error, const QString &text)
{
    if (error)
        *error = text;
}

bool FileStorage::isValid(const Rate &rate)
{
    return !rate.code.isEmpty() && rate.value > 0.0;
}

QString FileStorage::storageDirectory()
{
    // Путь зависит от имени организации и приложения (задаются в main())
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);   // каталога может не быть: создаём всю цепочку
    return dir;
}

QString FileStorage::defaultJsonPath()
{
    return QDir(storageDirectory()).filePath(QStringLiteral("rates.json"));
}

// ---------- JSON ----------

bool FileStorage::saveJson(const QString &path, const QList<Rate> &rates, QString *error)
{
    QJsonArray array;
    for (const Rate &r : rates) {
        QJsonObject obj;
        obj[QStringLiteral("code")] = r.code;
        obj[QStringLiteral("name")] = r.name;
        obj[QStringLiteral("value")] = r.value;
        obj[QStringLiteral("date")] = r.date.toString(Qt::ISODate);
        array.append(obj);
    }

    QJsonObject root;
    root[QStringLiteral("formatVersion")] = JSON_VERSION;   // версия формата: задел на будущее
    root[QStringLiteral("savedAt")] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root[QStringLiteral("rates")] = array;

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));
        return false;
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        setError(error, QStringLiteral("Запись не завершена: %1").arg(file.errorString()));
        return false;
    }
    if (!file.commit()) {   // атомарная замена старого файла новым
        setError(error, QStringLiteral("Не удалось сохранить файл (место/права): %1")
                            .arg(file.errorString()));
        return false;
    }
    return true;
}

bool FileStorage::loadJson(const QString &path, QList<Rate> *rates, QString *error)
{
    QFile file(path);
    if (!file.exists()) {
        setError(error, QStringLiteral("Файл не найден: %1").arg(path));
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()));
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, QStringLiteral("Ошибка разбора JSON: %1").arg(parseError.errorString()));
        return false;
    }
    if (!doc.isObject()) {
        setError(error, QStringLiteral("Ожидался JSON-объект верхнего уровня"));
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("formatVersion")).toInt() != JSON_VERSION) {
        setError(error, QStringLiteral("Неподдерживаемая версия формата"));
        return false;
    }

    QList<Rate> loaded;
    int skipped = 0;
    const QJsonArray array = root.value(QStringLiteral("rates")).toArray();
    for (const QJsonValue &value : array) {
        const QJsonObject obj = value.toObject();
        Rate r;
        r.code = obj.value(QStringLiteral("code")).toString().trimmed().toUpper();
        r.name = obj.value(QStringLiteral("name")).toString();
        r.value = obj.value(QStringLiteral("value")).toDouble();
        r.date = QDate::fromString(obj.value(QStringLiteral("date")).toString(), Qt::ISODate);
        if (!isValid(r)) {   // повреждённые записи не пускаем в модель
            ++skipped;
            continue;
        }
        loaded.append(r);
    }
    if (skipped > 0)
        qWarning() << "[STORAGE] пропущено повреждённых записей в JSON:" << skipped;

    *rates = loaded;
    return true;
}

// ---------- Бинарный формат ----------

bool FileStorage::saveBinary(const QString &path, const QList<Rate> &rates, QString *error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Не удалось открыть файл для записи: %1").arg(file.errorString()));
        return false;
    }
    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_15);   // фиксируем версию потока: формат одинаков в Qt 5 и 6
    out << BINARY_MAGIC << BINARY_VERSION << qint32(rates.size());
    for (const Rate &r : rates)
        out << r.code << r.name << r.value << r.date;

    if (out.status() != QDataStream::Ok) {
        setError(error, QStringLiteral("Ошибка записи данных"));
        return false;
    }
    if (!file.commit()) {
        setError(error, QStringLiteral("Не удалось сохранить файл (место/права): %1")
                            .arg(file.errorString()));
        return false;
    }
    return true;
}

bool FileStorage::loadBinary(const QString &path, QList<Rate> *rates, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("Не удалось открыть файл: %1").arg(file.errorString()));
        return false;
    }
    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_15);

    quint32 magic = 0;
    quint32 version = 0;
    in >> magic >> version;
    if (magic != BINARY_MAGIC) {
        setError(error, QStringLiteral("Это не файл курсов (не совпало магическое число)"));
        return false;
    }
    if (version != BINARY_VERSION) {
        setError(error, QStringLiteral("Неподдерживаемая версия бинарного формата"));
        return false;
    }

    qint32 count = 0;
    in >> count;
    if (count < 0 || count > MAX_RATES) {
        setError(error, QStringLiteral("Некорректное количество записей"));
        return false;
    }

    QList<Rate> loaded;
    for (qint32 i = 0; i < count; ++i) {
        Rate r;
        in >> r.code >> r.name >> r.value >> r.date;
        if (in.status() != QDataStream::Ok) {
            setError(error, QStringLiteral("Файл повреждён или обрезан"));
            return false;
        }
        if (isValid(r))
            loaded.append(r);
    }

    *rates = loaded;
    return true;
}
