#include "amountvalidator.h"
#include "converter.h"
#include "converterform.h"
#include "dbmanager.h"
#include "fileparser.h"
#include "ratemodel.h"
#include "validation.h"

#include <QLineEdit>
#include <QTemporaryFile>
#include <QSignalSpy>
#include <QTest>
#include <limits>

class ValidationTests final : public QObject
{
    Q_OBJECT
private slots:
    void amountStates_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<int>("state");
        QTest::newRow("empty") << QString() << int(QValidator::Intermediate);
        QTest::newRow("separator-pending") << QStringLiteral("12,") << int(QValidator::Intermediate);
        QTest::newRow("comma-decimal") << QStringLiteral("12,35") << int(QValidator::Acceptable);
        QTest::newRow("upper-length") << QStringLiteral("999999999999.9999") << int(QValidator::Acceptable);
        QTest::newRow("zero") << QStringLiteral("0") << int(QValidator::Acceptable);
        for (const char *v : {".5", "1.2.3", "-5", "12e3", "1000000000000", "1.12345", "NaN", "inf"})
            QTest::newRow(v) << QString::fromLatin1(v) << int(QValidator::Invalid);
    }

    void amountStates()
    {
        QFETCH(QString, input);
        QFETCH(int, state);
        AmountValidator validator;
        int cursor = input.size();
        QCOMPARE(int(validator.validate(input, cursor)), state);
        QCOMPARE(AmountValidator::parse(input, nullptr), state == QValidator::Acceptable);
    }

    void conversionLimits()
    {
        bool ok = false;
        QCOMPARE(Converter::convert(12.5, 92.5, 1, &ok), 1156.25);
        QVERIFY(ok);
        const double max = std::numeric_limits<double>::max();
        QCOMPARE(Converter::convert(2, max, max, &ok), 2.0);
        QVERIFY(ok);
        const double inf = std::numeric_limits<double>::infinity();
        for (double bad : {-1.0, inf, std::numeric_limits<double>::quiet_NaN()}) {
            Converter::convert(bad, 1, 1, &ok); QVERIFY(!ok);
            Converter::convert(1, bad, 1, &ok); QVERIFY(!ok);
            Converter::convert(1, 1, bad, &ok); QVERIFY(!ok);
        }
        Converter::convert(1, 1, 0, &ok); QVERIFY(!ok);
        Converter::convert(max, max, 1, &ok); QVERIFY(!ok);
    }

    void modelAndForm()
    {
        RateModel model;
        const QDate today = QDate::currentDate();
        QVERIFY(model.addRate({"RUB", "Ruble", 1, today}));
        QVERIFY(!model.addRate({"ДОЛ", "Invalid", 1, today}));
        QVERIFY(model.addRate({"USD", "Dollar", 92.5, today}));
        QVERIFY(!model.setData(model.index(0), 42.0));
        QVERIFY(!model.setData(model.index(1), std::numeric_limits<double>::infinity()));
        const auto updates = model.upsertRates({{"USD", "Dollar", 0, today},
                                                {"bad1", "Invalid", 2, today}});
        QCOMPARE(updates.added + updates.updated, 0);
        ConverterForm form(&model);
        QLineEdit *amount = nullptr;
        for (auto *edit : form.findChildren<QLineEdit *>())
            if (!edit->isReadOnly())
                amount = edit;
        QVERIFY(amount);
        amount->setText("12,5");
        ConversionRecord record;
        QVERIFY(form.currentConversion(&record));
        QCOMPARE(record.result, 1156.25);
        for (const char *input : {"12,", "-5", "inf", "1e9", "1.23456"}) {
            amount->setText(QString::fromLatin1(input));  // bypasses keyboard event filtering
            QVERIFY(!form.currentConversion(&record));
        }
        model.setRates({});
        amount->setText("100");
        QVERIFY(!form.currentConversion(nullptr));
    }

    void csvCountsOnlyUsableQuotes()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        const QByteArray csv("code;name;value;date\nusd;Dollar;92.5;2026-01-01\n"
                             "EUR;Euro;inf;2026-01-01\nCAD;Dollar;nan;2026-01-01\n"
                             "RUB;Ruble;2;2026-01-01\n");
        QCOMPARE(file.write(csv), qint64(csv.size()));
        file.close();
        FileParser parser;
        QSignalSpy finished(&parser, &FileParser::finished);
        parser.parse(file.fileName());
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first().at(0).toInt(), 1);
        QCOMPARE(finished.first().at(1).toInt(), 3);
    }

    void databaseRejectsBadBatch()
    {
        DbManager db(QStringLiteral("validation-memory"));
        {
            auto connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), db.connectionName());
            connection.setDatabaseName(QStringLiteral(":memory:"));
            QVERIFY(connection.open());
        }
        QString error;
        QVERIFY2(db.ensureSchema(&error), qPrintable(error));
        const Rate original{"RUB", "Ruble", 1, QDate::currentDate()};
        QVERIFY(db.replaceRates({original}, &error));
        QVERIFY(!db.replaceRates({original, {"USD", "Dollar", std::numeric_limits<double>::infinity(),
                                              QDate::currentDate()}}, &error));
        QCOMPARE(db.rateCount(), 1);
        const ConversionRecord valid{QDateTime::currentDateTime(), "USD", "RUB", 2, 92.5, 185};
        auto invalid = valid;
        invalid.from = "RU1";
        int inserted = -1;
        QVERIFY(!db.addConversions({valid, invalid}, &error, &inserted));
        QVERIFY(!error.isEmpty());
        QCOMPARE(inserted, 0);
        QCOMPARE(db.conversionCount(), 0);
        QVERIFY(db.addConversions({valid}, &error, &inserted));
        QCOMPARE(db.conversionCount(), 1);
    }

    void historyRequiresFiniteNumbers()
    {
        ConversionRecord r{QDateTime::currentDateTime(), "USD", "RUB", 0, 1, 0};
        QVERIFY(Validation::recordError(r).isEmpty());
        r.result = std::numeric_limits<double>::quiet_NaN();
        QVERIFY(!Validation::recordError(r).isEmpty());
        r.result = 0;
        r.rate = std::numeric_limits<double>::infinity();
        QVERIFY(!Validation::recordError(r).isEmpty());
    }
};

QTEST_MAIN(ValidationTests)
#include "validation_tests.moc"
