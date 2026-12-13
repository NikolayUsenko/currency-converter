QT += widgets

CONFIG += c++17

TARGET = CurrencyConverter

TEMPLATE = app

INCLUDEPATH += src/windows src/core src/models src/widgets

SOURCES += \
    src/main.cpp \
    src/core/converter.cpp \
    src/core/sampledata.cpp \
    src/models/ratedelegate.cpp \
    src/models/ratemodel.cpp \
    src/widgets/adaptivefield.cpp \
    src/widgets/chartwidget.cpp \
    src/widgets/hotkeyfilter.cpp \
    src/widgets/fadedialog.cpp \
    src/widgets/notifications.cpp \
    src/widgets/numericfilter.cpp \
    src/widgets/spinner.cpp \
    src/windows/converterform.cpp \
    src/windows/mainwindow.cpp

HEADERS += \
    src/core/converter.h \
    src/core/rate.h \
    src/core/sampledata.h \
    src/models/ratedelegate.h \
    src/models/ratemodel.h \
    src/widgets/adaptivefield.h \
    src/widgets/chartwidget.h \
    src/widgets/hotkeyfilter.h \
    src/widgets/fadedialog.h \
    src/widgets/notifications.h \
    src/widgets/numericfilter.h \
    src/widgets/spinner.h \
    src/windows/converterform.h \
    src/windows/mainwindow.h

qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

DISTFILES += \
    README.md
