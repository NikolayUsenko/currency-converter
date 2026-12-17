#ifndef PLATFORMSERVICES_H
#define PLATFORMSERVICES_H

#include <QObject>
#include <QString>

class QIcon;
class QMenu;
class QSystemTrayIcon;

class PlatformServices : public QObject
{
public:
    explicit PlatformServices(const QIcon &icon, QObject *parent = nullptr);

    bool trayAvailable() const;
    bool showTray(QMenu *menu);
    QSystemTrayIcon *trayIcon() const { return m_tray; }
    void notify(const QString &title, const QString &message);

    QString report(const QString &dataPath) const;
    static QString documentsDirectory();
    static bool saveReport(const QString &path, const QString &report, QString *error);

private:
    QSystemTrayIcon *m_tray;
};

#endif // PLATFORMSERVICES_H
