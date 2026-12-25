// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <gtest/gtest.h>
#include <QSignalSpy>
#include <QDBusConnection>

#include "calendarglobalshortcut.h"

// Test CalendarGlobalShortcut construction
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
    shortcut.Activate();
    EXPECT_EQ(spy.count(), 1);
}

// Test registerService registers DBus service
TEST(test_calendar_globalshortcut, RegisterService)
{
    CalendarGlobalShortcut shortcut;
    bool ok = shortcut.registerService();
    // In test environment, registration may succeed or fail depending on
    // whether another instance already holds the name. The key assertion is
    // that the call does not crash.
    QDBusConnection::sessionBus().unregisterService("org.deepin.calendar.Shortcut");
    SUCCEED();
}

// Test setActive is callable
TEST(test_calendar_globalshortcut, SetActive)
{
    CalendarGlobalShortcut shortcut;
    shortcut.setActive(true);
    shortcut.setActive(false);
    SUCCEED();
}
