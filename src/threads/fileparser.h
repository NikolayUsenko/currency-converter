#ifndef FILEPARSER_H
#define FILEPARSER_H

#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>

#include "rate.h"

/**
 * @brief Рабочий объект: разбирает большой CSV с курсами в отдельном потоке (ЛР9).
 *
 * Про GUI не знает вообще: результат уходит только сигналами, а модель
 * обновляет главный поток (QAbstractItemModel нельзя трогать из чужого потока).
 * Объект создаётся без родителя и переносится в поток через moveToThread().
 * Q_OBJECT обязателен: класс вводит сигналы и слот.
 */
class FileParser : public QObject
{
    Q_OBJECT

public:
    explicit FileParser(QObject *parent = nullptr);

    // Потокобезопасные методы: трогают только флаг под мьютексом,
    // поэтому их легально вызывать из GUI-потока напрямую
    void cancel();
    void resetCancel();

public slots:
    void parse(const QString &path);

signals:
    void progressChanged(int percent);
    void batchParsed(const QList<Rate> &rates);   // очередная порция разобранных строк
    void finished(int parsedRows, int skippedRows, qint64 elapsedMs);
    void errorOccurred(const QString &message);
    void cancelled();

private:
    bool cancelRequested() const;
    static bool parseLine(const QString &line, Rate *out, QString *reason);

    static constexpr int BATCH_SIZE = 1000;       // строк в одной порции
    static constexpr int MAX_LOGGED_ERRORS = 20;  // подробно логируем только первые ошибки

    mutable QMutex m_mutex;   // mutable: блокируем в const-методе cancelRequested()
    bool m_cancelRequested = false;
};

#endif // FILEPARSER_H
