#ifndef IMPORTMANAGER_H
#define IMPORTMANAGER_H

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include "rate.h"

class QThread;
class FileParser;

/**
 * @brief Владелец рабочего потока импорта (ЛР9): создаёт QThread, переносит в него
 *        FileParser и скрывает детали потоков от главного окна.
 *
 * Живёт в GUI-потоке. Окно вызывает start()/cancel() и получает результат
 * сигналами; прямых вызовов слотов рабочего объекта нет.
 */
class ImportManager : public QObject
{
    Q_OBJECT

public:
    explicit ImportManager(QObject *parent = nullptr);
    ~ImportManager() override;

    bool isRunning() const { return m_running; }

    void start(const QString &path);
    void cancel();

    // Корректное завершение: cancel -> quit -> wait. Безопасно вызывать повторно
    void shutdown();

signals:
    void started();
    void progressChanged(int percent);
    void batchReady(const QList<Rate> &rates);
    void finished(int parsedRows, int skippedRows, qint64 elapsedMs);
    void failed(const QString &message);
    void cancelled();

    // Внутренний: запуск parse() в рабочем потоке сигналом (уйдёт через очередь)
    void startRequested(const QString &path);

private slots:
    void onFinished(int parsedRows, int skippedRows, qint64 elapsedMs);
    void onError(const QString &message);
    void onCancelled();

private:
    static constexpr int SHUTDOWN_WAIT_MS = 5000;

    QThread *m_thread = nullptr;
    QPointer<FileParser> m_parser;   // QPointer: worker удалится по finished
    bool m_running = false;
};

#endif // IMPORTMANAGER_H
