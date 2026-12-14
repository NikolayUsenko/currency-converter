#ifndef SETTINGS_H
#define SETTINGS_H

#include <QByteArray>
#include <QDateTime>
#include <QSettings>
#include <QString>

/**
 * @brief Настройки пользователя на базе QSettings: хранятся между запусками.
 *
 * Расположение выбирает сама платформа по имени организации и приложения
 * (заданы в main()): реестр Windows, ~/.config на Linux, plist на macOS.
 * У каждого значения есть явное значение по умолчанию, поэтому первый запуск
 * и повреждённый файл настроек не ломают приложение.
 */
namespace Settings {

namespace Key {
inline const QString WINDOW_GEOMETRY = QStringLiteral("window/geometry");
inline const QString SPLITTER_STATE = QStringLiteral("window/splitter");
inline const QString LAST_UPDATE = QStringLiteral("rates/lastUpdate");
inline const QString AUTO_UPDATE = QStringLiteral("rates/autoUpdate");
inline const QString SYNC_ENABLED = QStringLiteral("network/syncEnabled");
}

inline QByteArray windowGeometry()
{
    return QSettings().value(Key::WINDOW_GEOMETRY).toByteArray();
}
inline void setWindowGeometry(const QByteArray &geometry)
{
    QSettings().setValue(Key::WINDOW_GEOMETRY, geometry);
}

inline QByteArray splitterState()
{
    return QSettings().value(Key::SPLITTER_STATE).toByteArray();
}
inline void setSplitterState(const QByteArray &state)
{
    QSettings().setValue(Key::SPLITTER_STATE, state);
}

// Время последней успешной загрузки курсов; невалидное, если загрузок не было
inline QDateTime lastUpdate()
{
    return QDateTime::fromString(QSettings().value(Key::LAST_UPDATE).toString(), Qt::ISODate);
}
inline void setLastUpdate(const QDateTime &time)
{
    QSettings().setValue(Key::LAST_UPDATE, time.toString(Qt::ISODate));
}

// Автоматическая загрузка курсов при запуске и по расписанию (по умолчанию включена)
inline bool autoUpdate()
{
    return QSettings().value(Key::AUTO_UPDATE, true).toBool();
}
inline void setAutoUpdate(bool enabled)
{
    QSettings().setValue(Key::AUTO_UPDATE, enabled);
}

inline bool syncEnabled()
{
    return QSettings().value(Key::SYNC_ENABLED, false).toBool();
}
inline void setSyncEnabled(bool enabled)
{
    QSettings().setValue(Key::SYNC_ENABLED, enabled);
}

}

#endif // SETTINGS_H
