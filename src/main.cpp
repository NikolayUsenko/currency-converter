#include <QApplication>
#include "mainwindow.h"
#include "applog.h"
#include <QDebug>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("CurrencyConverter");
    QApplication::setOrganizationName("StudentLab");

    QString error;
    if (!AppLog::install(&error))
        qWarning().noquote() << error;
    qInfo().noquote() << "[APP] Запуск. Журнал:" << AppLog::path();
    MainWindow window;
    window.show();

    const int status = app.exec();
    qInfo() << "[APP] Завершение, код:" << status;
    return status;
}
