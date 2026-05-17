#include <QSignalSpy>
#include <QtTest/QTest>

#include "core/appcore.h"

class AppCoreTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void defaultState();
    void setStatusMessageEmitsOnlyOnChange();
};

void AppCoreTest::defaultState()
{
    AppCore app_core;

    QCOMPARE(app_core.appName(), QStringLiteral("Promout"));
    QCOMPARE(app_core.statusMessage(), QStringLiteral("Ready"));
    QVERIFY(!app_core.platformName().isEmpty());
}

void AppCoreTest::setStatusMessageEmitsOnlyOnChange()
{
    AppCore app_core;
    QSignalSpy spy(&app_core, &AppCore::statusMessageChanged);

    app_core.setStatusMessage(QStringLiteral("Busy"));
    QCOMPARE(app_core.statusMessage(), QStringLiteral("Busy"));
    QCOMPARE(spy.count(), 1);

    app_core.setStatusMessage(QStringLiteral("Busy"));
    QCOMPARE(spy.count(), 1);

    app_core.resetStatus();
    QCOMPARE(app_core.statusMessage(), QStringLiteral("Ready"));
    QCOMPARE(spy.count(), 2);
}

QTEST_MAIN(AppCoreTest)
#include "test_appcore.moc"
