#include <QApplication>
#include "mainwindow.h"
#include "applog.h"
#include <QDebug>
#include <QIcon>

#ifndef CURRENCY_CONVERTER_VERSION
#define CURRENCY_CONVERTER_VERSION "0.5.0"
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("CurrencyConverter");
    QApplication::setOrganizationName("StudentLab");
    QApplication::setApplicationVersion(QStringLiteral(CURRENCY_CONVERTER_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/currency/icon.png")));

    QString error;
    if (!AppLog::install(&error))
        qWarning().noquote() << error;
    qInfo().noquote() << "[APP] Запуск" << QApplication::applicationVersion() << "— журнал:" << AppLog::path();
    MainWindow window;
    window.show();

    const int status = app.exec();
    qInfo() << "[APP] Завершение, код:" << status;
    return status;
}
