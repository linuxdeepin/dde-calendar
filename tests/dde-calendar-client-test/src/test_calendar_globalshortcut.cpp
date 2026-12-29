// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <gtest/gtest.h>
#include <QSignalSpy>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QEventLoop>
#include <QTimer>

#include "calendarglobalshortcut.h"

// Helper: check if session bus is connected
static bool dbusConnected()
{
    return QDBusConnection::sessionBus().isConnected();
}

// Test CalendarGlobalShortcut construction does not crash
TEST(test_calendar_globalshortcut, Constructor)
{
    CalendarGlobalShortcut shortcut;
    SUCCEED();
}

// Test Activate() emits activated() signal
TEST(test_calendar_globalshortcut, ActivateEmitsSignal)
{
    CalendarGlobalShortcut shortcut;
    QSignalSpy spy(&shortcut, &CalendarGlobalShortcut::activated);
    ASSERT_TRUE(spy.isValid());
    shortcut.Activate();
    EXPECT_EQ(spy.count(), 1);
}

// Test Activate() can be called multiple times
TEST(test_calendar_globalshortcut, ActivateMultipleTimes)
{
    CalendarGlobalShortcut shortcut;
    QSignalSpy spy(&shortcut, &CalendarGlobalShortcut::activated);
    shortcut.Activate();
    shortcut.Activate();
    shortcut.Activate();
    EXPECT_EQ(spy.count(), 3);
}

// Test registerService: when D-Bus is available, registration should succeed;
// when D-Bus is not available, the call should not crash
TEST(test_calendar_globalshortcut, RegisterService)
{
    if (!dbusConnected()) {
        GTEST_SKIP() << "D-Bus session bus not available";
    }

    QDBusConnection::sessionBus().unregisterService("org.deepin.calendar.Shortcut");

    CalendarGlobalShortcut shortcut;
    bool ok = shortcut.registerService();
    EXPECT_TRUE(ok);
}

// Test that after registerService, Activate is callable via DBus
TEST(test_calendar_globalshortcut, DBusActivateCallable)
{
    if (!dbusConnected()) {
        GTEST_SKIP() << "D-Bus session bus not available";
    }

    QDBusConnection::sessionBus().unregisterService("org.deepin.calendar.Shortcut");

    CalendarGlobalShortcut shortcut;
    ASSERT_TRUE(shortcut.registerService());

    QSignalSpy spy(&shortcut, &CalendarGlobalShortcut::activated);

    QDBusInterface iface("org.deepin.calendar.Shortcut",
                         "/org/deepin/calendar/Shortcut",
                         "org.deepin.calendar.Shortcut",
                         QDBusConnection::sessionBus());
    ASSERT_TRUE(iface.isValid());

    QDBusMessage reply = iface.call("Activate");
    EXPECT_FALSE(reply.type() == QDBusMessage::ErrorMessage);

    // Process events to allow the signal to be delivered
    QEventLoop loop;
    QTimer::singleShot(500, &loop, &QEventLoop::quit);
    loop.exec();

    EXPECT_GE(spy.count(), 1);
}
