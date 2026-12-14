#ifndef APICLIENT_H
#define APICLIENT_H

#include <QDate>
#include <QList>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

#include "rate.h"

class QNetworkAccessManager;

/**
 * @brief Курсы ЦБ РФ на одну дату, разобранные из ответа сервера.
 */
struct DailySnapshot
{
    QDate date;
    QList<Rate> rates;     // курс за 1 единицу валюты в рублях
    QString previousUrl;   // ссылка на предыдущий рабочий день (может быть пустой)
};

/**
 * @brief HTTP-клиент курсов ЦБ РФ в формате JSON (ЛР13).
 *
 * Один QNetworkAccessManager на весь класс. Запросы асинхронные: результат
 * приходит сигналами, интерфейс не блокируется. Ошибки делятся на три уровня:
 * сетевой (нет связи, таймаут), протокольный (код ответа не 200) и уровень
 * тела (ответ не разбирается как ожидаемый JSON).
 */
class ApiClient : public QObject
{
    Q_OBJECT

public:
    explicit ApiClient(QObject *parent = nullptr);

    // Адрес «сегодняшнего» файла; по умолчанию зеркало данных ЦБ РФ
    void setDailyUrl(const QUrl &url) { m_dailyUrl = url; }
    QUrl dailyUrl() const { return m_dailyUrl; }
    static QUrl defaultDailyUrl();

    bool isBusy() const { return m_reply != nullptr; }

    // Загружает актуальные курсы и, если historyDays > 0, цепочкой запросов по ссылке
    // «предыдущий день» — историю за указанное число календарных дней
    void fetch(int historyDays = 0);
    void cancel();

    // Разбор тела ответа вынесен в статический метод: его можно проверять без сети
    static bool parseDaily(const QByteArray &body, DailySnapshot *snapshot, QString *error);

signals:
    void started();
    void snapshotReady(const DailySnapshot &snapshot);   // курсы одного дня
    void progressChanged(int loadedDays, int estimatedDays);
    void finished();
    void failed(const QString &message);
    void cancelled();

private slots:
    void onReplyFinished();

private:
    void request(const QUrl &url);
    // Ссылка на предыдущий день: приводится к адресу того же сервера, иначе пустой QUrl
    QUrl resolvePrevious(const QString &link) const;
    QString describeNetworkError(QNetworkReply *reply) const;

    static constexpr int TIMEOUT_MS = 15000;
    static constexpr qint64 MAX_BODY_BYTES = 5 * 1024 * 1024;   // защита от «бесконечного» ответа

    QNetworkAccessManager *m_manager = nullptr;
    QPointer<QNetworkReply> m_reply;   // QPointer: ответ может быть удалён раньше нас
    QUrl m_dailyUrl;
    bool m_abortRequested = false;     // отличает нашу отмену от таймаута
    QDate m_cutoff;                    // история загружается не глубже этой даты
    int m_loaded = 0;                  // сколько дней уже получено
    int m_estimated = 1;               // ожидаемое число дней (для прогресса)
};

Q_DECLARE_METATYPE(DailySnapshot)

#endif // APICLIENT_H
