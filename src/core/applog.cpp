#include "applog.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <cstdio>

namespace {
constexpr qint64 maxFileSize = 1024 * 1024;
QMutex logMutex;
QString logPath;

const char *level(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return "DEBUG";
    case QtInfoMsg: return "INFO";
    case QtWarningMsg: return "WARN";
    case QtCriticalMsg: return "ERROR";
    case QtFatalMsg: return "FATAL";
    }
    return "UNKNOWN";
}

void writeMessage(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    QMutexLocker lock(&logMutex);
    QString entry = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
                  + QStringLiteral(" [") + QLatin1String(level(type)) + QStringLiteral("] ") + msg;
    if (ctx.file)
        entry += QStringLiteral(" (%1:%2 %3)").arg(QString::fromUtf8(ctx.file)).arg(ctx.line)
                    .arg(ctx.function ? QString::fromUtf8(ctx.function) : QString());
    const QByteArray bytes = (entry + QLatin1Char('\n')).toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
    std::fflush(stderr);

    QFile file(logPath);
    // В журнал попадают параллельные сообщения GUI и фонового импорта.
    // Не логируем ошибки файлов через Qt: это вызвало бы рекурсию.
    if (file.exists() && file.size() >= maxFileSize) {
        const QString old = logPath + QStringLiteral(".1");
        if (!QFile::exists(old) || QFile::remove(old))
            file.rename(old);
        file.setFileName(logPath);
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Append))
        file.write(bytes);
}
}

QString AppLog::path()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath(QStringLiteral("log.txt"));
}

bool AppLog::install(QString *error)
{
    const QString filePath = path();
    QFile test(filePath);
    if (filePath.isEmpty() || !QDir().mkpath(QFileInfo(filePath).absolutePath()) ||
        !test.open(QIODevice::WriteOnly | QIODevice::Append)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть журнал приложения: %1").arg(filePath);
        return false;
    }
    test.close();
    {
        QMutexLocker lock(&logMutex);
        logPath = filePath;
    }
    qInstallMessageHandler(writeMessage);
    return true;
}
