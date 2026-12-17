#include "converterform.h"
#include "dbmanager.h"
#include "exchangeio.h"
#include "mainwindow.h"
#include "settings.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QUuid>

class UiSmoke final : public QObject
{
    Q_OBJECT

private slots:
    void conversionPersistsAfterReopen();
    void journalRoundTripsThroughUnicodePaths();
};

void UiSmoke::conversionPersistsAfterReopen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
#ifdef Q_OS_LINUX
    qputenv("XDG_DATA_HOME", directory.filePath(QStringLiteral("Данные с пробелами")).toUtf8());
#else
    QStandardPaths::setTestModeEnabled(true);
#endif
    QCoreApplication::setOrganizationName(QStringLiteral("CurrencyConverterTests"));
    QCoreApplication::setApplicationName(QUuid::createUuid().toString(QUuid::WithoutBraces));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    struct DataCleanup {
        QDir directory;
        ~DataCleanup() { if (directory.exists()) directory.removeRecursively(); }
    };
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QVERIFY(!appData.isEmpty());
    QVERIFY(appData.endsWith(QCoreApplication::applicationName()));
    DataCleanup cleanup{QDir(appData)};
    Settings::setAutoUpdate(false); // без сети: проверяем управляемый стартовый набор и реальную SQLite
    Settings::setSyncEnabled(false);

    {
        MainWindow window;
        window.show();
        auto *form = window.findChild<ConverterForm *>();
        QVERIFY(form);
        QCOMPARE(form->fromCode(), QStringLiteral("USD"));
        QCOMPARE(form->toCode(), QStringLiteral("RUB"));

        QLineEdit *amount = nullptr;
        for (auto *edit : form->findChildren<QLineEdit *>()) {
            if (!edit->isReadOnly()) {
                QVERIFY(!amount);
                amount = edit;
            }
        }
        QVERIFY(amount);
        amount->setFocus();
        QTest::keyClicks(amount, "12,5");
        ConversionRecord record;
        QVERIFY(form->currentConversion(&record));
        QCOMPARE(record.amount, 12.5);
        QCOMPARE(record.result, 1156.25);
        QTest::keyClick(amount, Qt::Key_Return);
        if (const QString path = qEnvironmentVariable("CURRENCYCONVERTER_SMOKE_SCREENSHOT");
            !path.isEmpty()) {
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(path));
        }
        QVERIFY(window.close());
    }

    {
        MainWindow reopened;
        auto *form = reopened.findChild<ConverterForm *>();
        QVERIFY(form);
        QCOMPARE(form->fromCode(), QStringLiteral("USD"));
        QVERIFY(QFileInfo::exists(DbManager::defaultPath()));

        DbManager inspector(QStringLiteral("ui-smoke-inspector"));
        QString error;
        QVERIFY2(inspector.open(&error), qPrintable(error));
        QList<ConversionRecord> records;
        QVERIFY2(inspector.loadConversions(&records, &error), qPrintable(error));
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.constFirst().from, QStringLiteral("USD"));
        QCOMPARE(records.constFirst().to, QStringLiteral("RUB"));
        QCOMPARE(records.constFirst().result, 1156.25);
    }
}

void UiSmoke::journalRoundTripsThroughUnicodePaths()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const ConversionRecord input{QDateTime(QDate(2026, 12, 17), QTime(12, 0), QTimeZone(QByteArrayLiteral("UTC"))),
                                 QStringLiteral("USD"), QStringLiteral("RUB"),
                                 12.5, 92.5, 1156.25};
    for (const auto format : {ExchangeIO::Format::Json, ExchangeIO::Format::Xml,
                              ExchangeIO::Format::Csv}) {
        const QString path = directory.filePath(QStringLiteral("Журнал конвертаций.")
                                                + ExchangeIO::suffix(format));
        const auto written = ExchangeIO::save(format, path, {input});
        QVERIFY2(written.ok, qPrintable(written.error));
        QCOMPARE(written.records, 1);
        QList<ConversionRecord> records;
        const auto read = ExchangeIO::load(format, path, &records);
        QVERIFY2(read.ok, qPrintable(read.error));
        QCOMPARE(records.size(), 1);
        const auto &output = records.constFirst();
        QCOMPARE(output.at, input.at);
        QCOMPARE(output.from, input.from);
        QCOMPARE(output.to, input.to);
        QCOMPARE(output.amount, input.amount);
        QCOMPARE(output.rate, input.rate);
        QCOMPARE(output.result, input.result);
    }
}

QTEST_MAIN(UiSmoke)
#include "ui_smoke.moc"
