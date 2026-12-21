// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef CALENDARGLOBALSHORTCUT_H
#define CALENDARGLOBALSHORTCUT_H

#include <QObject>
#include <QDBusContext>

class CalendarGlobalShortcut : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.calendar.Shortcut")
public:
    explicit CalendarGlobalShortcut(QObject *parent = nullptr);
    ~CalendarGlobalShortcut() override;

    bool registerService();
    void setActive(bool active);

public slots:
    Q_SCRIPTABLE void Activate();

signals:
    void activated();
    void shortcutChanged(const QString &id);
};
#endif // CALENDARGLOBALSHORTCUT_H
