#include "importmanager.h"

#include "fileparser.h"

#include <QDebug>
#include <QThread>

ImportManager::ImportManager(QObject *parent)
    : QObject(parent)
{
    // Для queued-соединений тип должен быть известен системе метатипов (обязательно в Qt 5)
    qRegisterMetaType<QList<Rate>>("QList<Rate>");

    m_thread = new QThread(this);       // управляющий объект живёт в GUI-потоке
    m_parser = new FileParser();        // БЕЗ родителя: иначе moveToThread запрещён
    m_parser->moveToThread(m_thread);   // с этого момента слоты parser'а исполняет поток

    // Удаление worker'а — по завершению потока (канонический паттерн)
    connect(m_thread, &QThread::finished, m_parser.data(), &QObject::deleteLater);

    // Запуск: сигнал GUI -> слот worker'а (разные потоки => очередь)
    connect(this, &ImportManager::startRequested, m_parser.data(), &FileParser::parse);

    // Обратные сигналы — явный QueuedConnection: слоты выполнятся в GUI-потоке,
    // где разрешено трогать виджеты и модель
    connect(m_parser.data(), &FileParser::progressChanged,
            this, &ImportManager::progressChanged, Qt::QueuedConnection);
    connect(m_parser.data(), &FileParser::batchParsed,
            this, &ImportManager::batchReady, Qt::QueuedConnection);
    connect(m_parser.data(), &FileParser::finished,
            this, &ImportManager::onFinished, Qt::QueuedConnection);
    connect(m_parser.data(), &FileParser::errorOccurred,
            this, &ImportManager::onError, Qt::QueuedConnection);
    connect(m_parser.data(), &FileParser::cancelled,
            this, &ImportManager::onCancelled, Qt::QueuedConnection);

    m_thread->start();                  // у рабочего потока появляется цикл событий
}

ImportManager::~ImportManager()
{
    shutdown();
}

void ImportManager::start(const QString &path)
{
    if (m_running || m_parser.isNull())
        return;
    m_running = true;
    m_parser->resetCancel();    // сбрасываем флаг ДО запуска: отмена не потеряется
    emit started();
    emit startRequested(path);  // не вызываем parse() напрямую
}

void ImportManager::cancel()
{
    if (m_parser.isNull() || !m_running)
        return;
    // Прямой потокобезопасный вызов: queued-сигнал не дошёл бы (цикл потока занят)
    m_parser->cancel();
}

void ImportManager::shutdown()
{
    if (!m_thread)
        return;
    if (m_thread->isRunning()) {
        if (!m_parser.isNull())
            m_parser->cancel();          // освободить поток, если идёт парсинг
        m_thread->quit();                // просим цикл событий завершиться
        if (!m_thread->wait(SHUTDOWN_WAIT_MS)) {   // ждём реальное завершение
            qWarning() << "[SHUTDOWN] wait истёк, применяем terminate (крайняя мера)";
            m_thread->terminate();
            m_thread->wait();
        }
    }
    m_thread = nullptr;                  // сам объект удалится как ребёнок this
    m_running = false;
}

void ImportManager::onFinished(int parsedRows, int skippedRows, qint64 elapsedMs)
{
    m_running = false;
    emit finished(parsedRows, skippedRows, elapsedMs);
}

void ImportManager::onError(const QString &message)
{
    m_running = false;
    emit failed(message);
}

void ImportManager::onCancelled()
{
    m_running = false;
    emit cancelled();
}
