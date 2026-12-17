#include "platformservices.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QIcon>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QSystemTrayIcon>

#if defined(Q_OS_LINUX) && defined(CC_HAVE_DBUS)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace {
void notificationFallback(const QString &title, const QString &message)
{
    qInfo().noquote() << "[PLATFORM]" << title << ':' << message;
}

QString notificationTransport()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("QSystemTrayIcon (при поддержке системой)");
#elif defined(Q_OS_LINUX) && defined(CC_HAVE_DBUS)
    return QStringLiteral("D-Bus (при наличии сервиса уведомлений)");
#else
    return QStringLiteral("Журнал приложения");
#endif
}
}

PlatformServices::PlatformServices(const QIcon &icon, QObject *parent)
    : QObject(parent), m_tray(new QSystemTrayIcon(icon, this))
{
    m_tray->setToolTip(QCoreApplication::translate("PlatformServices", "Конвертер валют"));
}

bool PlatformServices::trayAvailable() const
{
    return !m_tray->icon().isNull() && QSystemTrayIcon::isSystemTrayAvailable();
}

bool PlatformServices::showTray(QMenu *menu)
{
    if (!trayAvailable())
        return false;

    m_tray->setContextMenu(menu);
    m_tray->show();
    return true;
}

void PlatformServices::notify(const QString &title, const QString &message)
{
#if defined(Q_OS_WIN)
    if (trayAvailable() && m_tray->isVisible() && QSystemTrayIcon::supportsMessages()) {
        m_tray->showMessage(title, message, QSystemTrayIcon::Information);
        return;
    }
#elif defined(Q_OS_LINUX) && defined(CC_HAVE_DBUS)
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        auto call = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
        call << QCoreApplication::applicationName() << uint(0) << QString() << title
             << message.toHtmlEscaped() << QStringList() << QVariantMap() << int(-1);
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, 1500), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [title, message](QDBusPendingCallWatcher *pending) {
                    const QDBusPendingReply<uint> reply = *pending;
                    if (reply.isError())
                        notificationFallback(title, message);
                    pending->deleteLater();
                });
        return;
    }
#endif
    notificationFallback(title, message);
}

QString PlatformServices::documentsDirectory()
{
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return documents.isEmpty() || !QDir(documents).exists() ? QDir::homePath() : documents;
}

QString PlatformServices::report(const QString &dataPath) const
{
    return QStringLiteral("Конвертер валют — сведения о платформе\n"
                          "Дата: %1\n"
                          "ОС: %2\n"
                          "Архитектура: %3\n"
                          "Qt: %4\n"
                          "Файл данных: %5\n"
                          "Каталог документов: %6\n"
                          "Системный лоток: %7\n"
                          "Канал системных уведомлений: %8\n"
                          "Кодировка отчёта: UTF-8\n")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODate),
             QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
             QString::fromLatin1(qVersion()), QDir::toNativeSeparators(dataPath),
             QDir::toNativeSeparators(documentsDirectory()),
             trayAvailable() ? QStringLiteral("доступен") : QStringLiteral("недоступен"),
             notificationTransport());
}

bool PlatformServices::saveReport(const QString &path, const QString &report, QString *error)
{
    QSaveFile file(path);
    const QByteArray utf8 = report.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(utf8) != utf8.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
