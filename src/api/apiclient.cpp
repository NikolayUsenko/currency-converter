#include "apiclient.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslError>

ApiClient::ApiClient(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_dailyUrl(defaultDailyUrl())
{
}

QUrl ApiClient::defaultDailyUrl()
{
    // Переменная окружения позволяет указать зеркало или тестовый сервер без пересборки
    const QString custom = qEnvironmentVariable("CURRENCYCONVERTER_API_URL");
    if (!custom.isEmpty())
        return QUrl(custom);
    return QUrl(QStringLiteral("https://www.cbr-xml-daily.ru/daily_json.js"));
}

void ApiClient::fetch(int historyDays)
{
    if (m_reply)
        cancel();   // новый запрос заменяет прежний
    m_loaded = 0;
    m_cutoff = QDate::currentDate().addDays(-qMax(0, historyDays));
    // ЦБ публикует курсы по рабочим дням: в неделе примерно 5 из 7 дней
    m_estimated = historyDays > 0 ? qMax(2, historyDays * 5 / 7 + 1) : 1;
    emit started();
    request(m_dailyUrl);
}

QUrl ApiClient::resolvePrevious(const QString &link) const
{
    if (link.trimmed().isEmpty())
        return QUrl();
    // resolved() обрабатывает и относительные ссылки, и вид «//хост/путь»
    QUrl url = m_dailyUrl.resolved(QUrl(link.trimmed()));
    // Ссылка из ответа сервера не должна уводить на чужой хост или понижать протокол
    if (!url.isValid() || url.host() != m_dailyUrl.host()
        || url.port(-1) != m_dailyUrl.port(-1) || url.scheme() != m_dailyUrl.scheme())
        return QUrl();
    return url;
}

void ApiClient::request(const QUrl &url)
{
    qDebug().noquote() << "[API] GET" << url.toString();
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CurrencyConverter/") + QCoreApplication::applicationVersion());
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(TIMEOUT_MS);   // без таймаута зависший сервер держал бы запрос вечно
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);   // https -> http не разрешаем

    m_abortRequested = false;
    m_reply = m_manager->get(req);
    connect(m_reply, &QNetworkReply::finished, this, &ApiClient::onReplyFinished);
}

void ApiClient::cancel()
{
    if (!m_reply)
        return;
    m_abortRequested = true;
    m_reply->abort();   // finished() придёт с OperationCanceledError, onReplyFinished сообщит об отмене
}

QString ApiClient::describeNetworkError(QNetworkReply *reply) const
{
    switch (reply->error()) {
    case QNetworkReply::HostNotFoundError:
        return tr("Сервер не найден. Проверьте подключение к интернету");
    case QNetworkReply::ConnectionRefusedError:
        return tr("Сервер отклонил соединение");
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError:
        return tr("Сервер не ответил за %1 с (таймаут)").arg(TIMEOUT_MS / 1000);
    case QNetworkReply::SslHandshakeFailedError:
        return tr("Не удалось установить защищённое соединение: %1").arg(reply->errorString());
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
        return tr("Нет подключения к сети");
    default:
        return tr("Ошибка сети: %1").arg(reply->errorString());
    }
}

void ApiClient::onReplyFinished()
{
    auto *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    reply->deleteLater();   // ответ нельзя удалять через delete внутри его же сигнала
    if (reply != m_reply)
        return;             // устаревший ответ (его запрос уже заменён)
    m_reply = nullptr;

    // Уровень 0: отмена пользователем
    if (m_abortRequested) {
        m_abortRequested = false;
        emit cancelled();
        return;
    }
    // Сообщение о сбое звена цепочки: часть истории к этому моменту уже получена
    const auto report = [this](const QString &text) {
        emit failed(m_loaded > 0 ? tr("История загружена частично (%1 дн.): %2").arg(m_loaded).arg(text)
                                 : text);
    };

    // Уровень 1: сеть (нет связи, DNS, таймаут, TLS)
    if (reply->error() != QNetworkReply::NoError
        && reply->error() != QNetworkReply::ProtocolInvalidOperationError) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        // Если сервер всё же ответил (4xx/5xx), отдельное сообщение о коде ниже
        if (status == 0) {
            report(describeNetworkError(reply));
            return;
        }
    }
    // Уровень 2: протокол — сервер ответил, но не 200
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200) {
        report(tr("Сервер вернул код %1 %2")
                   .arg(status)
                   .arg(reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString()));
        return;
    }
    // Уровень 3: тело ответа
    const QByteArray body = reply->read(MAX_BODY_BYTES + 1);
    if (body.size() > MAX_BODY_BYTES) {
        report(tr("Ответ сервера слишком большой"));
        return;
    }
    DailySnapshot snapshot;
    QString error;
    if (!parseDaily(body, &snapshot, &error)) {
        report(error);
        return;
    }
    qDebug() << "[API] получено валют:" << snapshot.rates.size() << "на" << snapshot.date;
    ++m_loaded;
    emit snapshotReady(snapshot);
    emit progressChanged(qMin(m_loaded, m_estimated), m_estimated);

    // Цепочка: следующий запрос стартует из обработчика предыдущего ответа,
    // пока не достигнута глубина истории и сервер указывает предыдущий день
    const QUrl next = resolvePrevious(snapshot.previousUrl);
    if (next.isValid() && snapshot.date > m_cutoff) {
        request(next);
        return;
    }
    emit finished();
}

bool ApiClient::parseDaily(const QByteArray &body, DailySnapshot *snapshot, QString *error)
{
    const auto fail = [error](const QString &text) {
        if (error)
            *error = text;
        return false;
    };

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(QStringLiteral("Ответ не является корректным JSON: %1").arg(parseError.errorString()));
    if (!document.isObject())
        return fail(QStringLiteral("Ожидался JSON-объект"));

    const QJsonObject root = document.object();
    // Дата вида 2026-12-12T11:30:00+03:00: нужна только календарная часть
    const QDate date = QDate::fromString(root.value(QStringLiteral("Date")).toString().left(10), Qt::ISODate);
    if (!date.isValid())
        return fail(QStringLiteral("В ответе нет корректной даты курсов"));

    const QJsonValue valute = root.value(QStringLiteral("Valute"));
    if (!valute.isObject())
        return fail(QStringLiteral("В ответе нет раздела с курсами валют"));

    DailySnapshot parsed;
    parsed.date = date;
    parsed.previousUrl = root.value(QStringLiteral("PreviousURL")).toString();

    const QJsonObject currencies = valute.toObject();
    for (auto it = currencies.constBegin(); it != currencies.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        const QString code = o.value(QStringLiteral("CharCode")).toString().trimmed().toUpper();
        const int nominal = o.value(QStringLiteral("Nominal")).toInt();
        const double value = o.value(QStringLiteral("Value")).toDouble();
        // ЦБ указывает курс за Nominal единиц (например, за 100 иен), приводим к одной
        if (code.size() != 3 || nominal <= 0 || value <= 0.0)
            continue;   // повреждённую запись пропускаем, остальные берём
        Rate r;
        r.code = code;
        r.name = o.value(QStringLiteral("Name")).toString();
        if (r.name.isEmpty())
            r.name = code;
        r.value = value / nominal;
        r.date = date;
        parsed.rates.append(r);
    }
    if (parsed.rates.isEmpty())
        return fail(QStringLiteral("В ответе нет ни одной корректной валюты"));

    if (snapshot)
        *snapshot = parsed;
    return true;
}
