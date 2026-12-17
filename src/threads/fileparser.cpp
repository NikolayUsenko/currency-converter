#include "fileparser.h"
#include "validation.h"

#include "csvformat.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QThread>

FileParser::FileParser(QObject *parent)
    : QObject(parent)
{
}

void FileParser::cancel()
{
    // Выполняется в потоке ВЫЗЫВАЮЩЕГО (GUI): слот parse() занимает рабочий поток,
    // поэтому поставленный в его очередь сигнал отмены не сработал бы вовремя
    QMutexLocker locker(&m_mutex);
    m_cancelRequested = true;
}

void FileParser::resetCancel()
{
    QMutexLocker locker(&m_mutex);
    m_cancelRequested = false;
}

bool FileParser::cancelRequested() const
{
    QMutexLocker locker(&m_mutex);
    return m_cancelRequested;
}

bool FileParser::parseLine(const QString &line, Rate *out, QString *reason)
{
    const QStringList fields = line.split(CsvFormat::SEPARATOR);
    if (fields.size() < CsvFormat::MIN_FIELDS) {
        *reason = QStringLiteral("мало полей (%1)").arg(fields.size());
        return false;
    }

    static const QRegularExpression codeRe(QStringLiteral("^[A-Za-z]{3}$"));
    const QString code = fields.at(CsvFormat::FIELD_CODE).trimmed();
    if (!codeRe.match(code).hasMatch()) {
        *reason = QStringLiteral("некорректный код «%1»").arg(code);
        return false;
    }

    // Запятая в качестве десятичного разделителя тоже допустима
    QString valueText = fields.at(CsvFormat::FIELD_VALUE).trimmed();
    valueText.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double value = valueText.toDouble(&ok);
    if (!ok || !Validation::isQuote(code.toUpper(), value)) {
        *reason = QStringLiteral("некорректный курс «%1»").arg(valueText);
        return false;
    }

    QDate date = QDate::currentDate();
    if (fields.size() > CsvFormat::FIELD_DATE && !fields.at(CsvFormat::FIELD_DATE).trimmed().isEmpty()) {
        date = QDate::fromString(fields.at(CsvFormat::FIELD_DATE).trimmed(), Qt::ISODate);
        if (!date.isValid()) {
            *reason = QStringLiteral("некорректная дата «%1»").arg(fields.at(CsvFormat::FIELD_DATE));
            return false;
        }
    }

    out->code = code.toUpper();
    out->name = fields.at(CsvFormat::FIELD_NAME).trimmed();
    if (out->name.isEmpty())
        out->name = out->code;
    out->value = value;
    out->date = date;
    return true;
}

void FileParser::parse(const QString &path)
{
    qDebug() << "[WORKER] parse() в потоке" << QThread::currentThread() << "файл:" << path;

    // --- Ошибки файла: сообщаем сигналом, программа не падает ---
    const QFileInfo info(path);
    if (!info.exists()) {
        emit errorOccurred(QStringLiteral("Файл не найден: %1").arg(path));
        return;
    }
    if (!info.isFile()) {
        emit errorOccurred(QStringLiteral("Указанный путь не является файлом: %1").arg(path));
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit errorOccurred(QStringLiteral("Не удалось открыть файл (%1): %2")
                           .arg(path, file.errorString()));
        return;
    }
    const qint64 total = file.size();
    if (total == 0) {
        emit errorOccurred(QStringLiteral("Файл пуст: %1").arg(path));
        return;
    }

    QElapsedTimer timer;
    timer.start();

    QList<Rate> batch;
    batch.reserve(BATCH_SIZE);
    qint64 readBytes = 0;
    int parsedRows = 0;
    int skippedRows = 0;
    int loggedErrors = 0;
    int lineNumber = 0;
    int lastPercent = -1;
    bool headerSeen = false;

    while (!file.atEnd()) {
        const QByteArray raw = file.readLine();
        if (raw.isEmpty())
            break;
        readBytes += raw.size();   // считаем сами: не зависим от буферизации pos()
        ++lineNumber;

        QString line = QString::fromUtf8(raw).trimmed();
        if (lineNumber == 1 && line.startsWith(QChar(0xFEFF)))
            line.remove(0, 1);     // BOM, который добавляет Excel
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;

        // Первая значимая строка обязана быть заголовком
        if (!headerSeen) {
            if (line.compare(CsvFormat::HEADER, Qt::CaseInsensitive) != 0) {
                emit errorOccurred(QStringLiteral("Неверный формат файла: ожидался заголовок «%1»")
                                   .arg(CsvFormat::HEADER));
                return;
            }
            headerSeen = true;
            continue;
        }

        Rate rate;
        QString reason;
        if (parseLine(line, &rate, &reason)) {
            batch.append(rate);
            ++parsedRows;
        } else {
            ++skippedRows;
            if (loggedErrors++ < MAX_LOGGED_ERRORS)
                qWarning().noquote() << "[WORKER] строка" << lineNumber << "пропущена:" << reason;
        }

        if (batch.size() >= BATCH_SIZE) {
            emit batchParsed(batch);   // порция уходит в GUI-поток через очередь
            batch.clear();
            if (cancelRequested()) {
                qDebug() << "[WORKER] отмена на" << lastPercent << "%";
                emit cancelled();
                return;
            }
        }

        // Прогресс — только при смене целого процента, а не на каждую строку
        const int percent = int(readBytes * 100 / total);
        if (percent != lastPercent) {
            lastPercent = percent;
            emit progressChanged(percent);
        }
    }

    if (!headerSeen) {
        emit errorOccurred(QStringLiteral("В файле нет данных: %1").arg(path));
        return;
    }
    if (!batch.isEmpty())
        emit batchParsed(batch);

    emit progressChanged(100);
    qDebug() << "[WORKER] готово: строк" << parsedRows << ", пропущено" << skippedRows
             << ", мс" << timer.elapsed();
    emit finished(parsedRows, skippedRows, timer.elapsed());
}
