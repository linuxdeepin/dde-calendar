// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "calendarglobalshortcut.h"
#include "commondef.h"

#include <QDBusConnection>
#include <QDBusMessage>

static const char *kShortcutServiceName = "org.deepin.calendar.Shortcut";
static const char *kShortcutObjectPath = "/org/deepin/calendar/Shortcut";

CalendarGlobalShortcut::CalendarGlobalShortcut(QObject *parent)
    : QObject(parent)
{
}

CalendarGlobalShortcut::~CalendarGlobalShortcut()
{
    QDBusConnection::sessionBus().unregisterService(kShortcutServiceName);
}

bool CalendarGlobalShortcut::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(kShortcutServiceName)) {
        qCWarning(ClientLogger) << "Failed to register shortcut DBus service:"
                                << bus.lastError().message();
        return false;
    }
    if (!bus.registerObject(kShortcutObjectPath, this,
                            QDBusConnection::ExportScriptableSlots)) {
        qCWarning(ClientLogger) << "Failed to register shortcut DBus object:"
                                << bus.lastError().message();
        bus.unregisterService(kShortcutServiceName);
        return false;
    }
    qCInfo(ClientLogger) << "Calendar global shortcut service registered:"
                         << kShortcutServiceName;
    return true;
}

void CalendarGlobalShortcut::setActive(bool active)
{
    Q_UNUSED(active)
}

void CalendarGlobalShortcut::Activate()
{
    qCInfo(ClientLogger) << "Calendar global shortcut activated";
    emit activated();
}
