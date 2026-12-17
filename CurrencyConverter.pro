QT += widgets concurrent sql network

linux:qtHaveModule(dbus):!contains(CONFIG, no_platform_dbus) {
    QT += dbus
    DEFINES += CC_HAVE_DBUS
}

CONFIG += c++17

TARGET = CurrencyConverter

TEMPLATE = app

RESOURCES += resources/currency.qrc
win32: RC_ICONS = resources/currency.ico

INCLUDEPATH += src/windows src/core src/models src/widgets src/storage src/threads src/network src/api src/platform

SOURCES += \
    src/main.cpp \
    src/api/apiclient.cpp \
    src/core/applog.cpp \
    src/widgets/amountvalidator.cpp \
    src/core/converter.cpp \
    src/core/sampledata.cpp \
    src/platform/platformservices.cpp \
    src/models/ratedelegate.cpp \
    src/network/protocol.cpp \
    src/network/ratesync.cpp \
    src/network/udpsync.cpp \
    src/storage/dbmanager.cpp \
    src/storage/exchangeio.cpp \
    src/storage/exporter.cpp \
    src/storage/filestorage.cpp \
    src/threads/fileparser.cpp \
    src/threads/importmanager.cpp \
    src/models/ratemodel.cpp \
    src/widgets/adaptivefield.cpp \
    src/widgets/chartwidget.cpp \
    src/widgets/hotkeyfilter.cpp \
    src/widgets/fadedialog.cpp \
    src/widgets/notifications.cpp \
    src/widgets/numericfilter.cpp \
    src/widgets/spinner.cpp \
    src/windows/converterform.cpp \
    src/windows/historydialog.cpp \
    src/windows/mainwindow.cpp

HEADERS += \
    src/api/apiclient.h \
    src/core/applog.h \
    src/core/validation.h \
    src/widgets/amountvalidator.h \
    src/core/converter.h \
    src/core/rate.h \
    src/core/sampledata.h \
    src/core/settings.h \
    src/platform/platformservices.h \
    src/models/ratedelegate.h \
    src/network/protocol.h \
    src/network/ratesync.h \
    src/network/udpsync.h \
    src/core/conversionrecord.h \
    src/storage/csvformat.h \
    src/storage/dbmanager.h \
    src/storage/exchangeio.h \
    src/storage/exporter.h \
    src/storage/filestorage.h \
    src/threads/fileparser.h \
    src/threads/importmanager.h \
    src/models/ratemodel.h \
    src/widgets/adaptivefield.h \
    src/widgets/chartwidget.h \
    src/widgets/hotkeyfilter.h \
    src/widgets/fadedialog.h \
    src/widgets/notifications.h \
    src/widgets/numericfilter.h \
    src/widgets/spinner.h \
    src/windows/converterform.h \
    src/windows/historydialog.h \
    src/windows/mainwindow.h

qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

DISTFILES += \
    README.md
