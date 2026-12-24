// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "dalarmmanager.h"

#include "commondef.h"
#include "csystemdtimercontrol.h"
#include "dbus/dbusnotify.h"
#include <QLoggingCategory>

#define Millisecond 1
#define Second 1000 * Millisecond
#define Minute 60 * Second
#define Hour 60 * Minute

static QString notifyActKeyDefault("default");
static QString notifyActKeyClose("close");
static QString notifyActKeyRemindLater("later");
static QString notifyActKeyRemindAfter15mins("later-15mins");
static QString notifyActKeyRemindAfter1hour("later-1hour");
static QString notifyActKeyRemindAfter4hours("later-4hours");
static QString notifyActKeyRemind1DayBefore("one-day-before");
static QString notifyActKeyRemindTomorrow("tomorrow");
static QString layoutHM("15:04");

DAlarmManager::DAlarmManager(QObject *parent)
    : QObject(parent)
{
    qCDebug(ServiceLogger) << "DAlarmManager constructor called.";
    m_dbusnotify = new DBusNotify("org.deepin.dde.Notification1",
                                  "/org/deepin/dde/Notification1",
                                  "org.deepin.dde.Notification1",
                                  QDBusConnection::sessionBus(),
                                  this);
    if (!m_dbusnotify->isValid()) {
        delete m_dbusnotify;
        m_dbusnotify = new DBusNotify("com.deepin.dde.Notification",
                                      "/com/deepin/dde/Notification",
                                      "com.deepin.dde.Notification",
                                      QDBusConnection::sessionBus(),
                                      this);
    }

    //若没开启定时任务则开启定时任务
    CSystemdTimerControl systemdTimer;
    systemdTimer.startCalendarServiceSystemdTimer();
}

void DAlarmManager::updateRemind(const DRemindData::List &remindList)
{
    qCDebug(ServiceLogger) << "Updating reminders, list size:" << remindList.size();
    if (remindList.size() == 0) {
        qCDebug(ServiceLogger) << "No reminders to update";
        return;
    }

    QString &&accountID = remindList.at(0)->accountID();
    CSystemdTimerControl systemdTimerControl;
    //清空该帐户下日程提醒
    systemdTimerControl.stopAllRemindSystemdTimer(accountID);
    systemdTimerControl.removeRemindFile(accountID);

    QVector<SystemDInfo> infoVector {};
    foreach (auto remind, remindList) {
        SystemDInfo info;
        info.accountID = remind->accountID();
        info.alarmID = remind->alarmID();
        info.laterCount = remind->remindCount();
        info.triggerTimer = remind->dtRemind();
        infoVector.append(info);
    }
    qCDebug(ServiceLogger) << "Building systemd timer configuration for" << infoVector.size() << "reminders.";
    systemdTimerControl.buildingConfiggure(infoVector);
}

void DAlarmManager::notifyJobsChanged(const DRemindData::List &remindList)
{
    qCDebug(ServiceLogger) << "Notifying jobs changed, list size:" << remindList.size();
    if (remindList.size() == 0) {
        qCDebug(ServiceLogger) << "No jobs to notify about";
        return;
    }

    CSystemdTimerControl systemdTimerControl;
    QVector<SystemDInfo> infoVector {};
    foreach (auto remind, remindList) {
        SystemDInfo info;
        info.accountID = remind->accountID();
        info.alarmID = remind->alarmID();
        info.laterCount = remind->remindCount();
        info.triggerTimer = remind->dtRemind();
        infoVector.append(info);
    }
    qCDebug(ServiceLogger) << "Stopping systemd timers for" << infoVector.size() << "changed jobs.";
    systemdTimerControl.stopSystemdTimerByJobInfos(infoVector);
}

void DAlarmManager::notifyMsgHanding(const DRemindData::Ptr &remindData, const int operationNum)
{
    qCDebug(ServiceLogger) << "Notifying message handling for alarm:" << remindData->alarmID();
    switch (operationNum) {
    case 1:
        qCDebug(ServiceLogger) << "Opening calendar UI for alarm:" << remindData->alarmID();
        emit signalCallOpenCalendarUI(remindData->alarmID());
        break;
    case 2: //稍后提醒
    case 21: //15min后提醒
    case 22: //一个小时后提醒
    case 23: //四个小时后提醒
    case 3: //明天提醒
    case 4: //提前一天提醒
        qCDebug(ServiceLogger) << "Processing remind later operation:" << operationNum 
                              << "for alarm:" << remindData->alarmID();
        remindLater(remindData, operationNum);
        break;
    default:
        qCWarning(ServiceLogger) << "Unknown operation number:" << operationNum;
        break;
    }
}

void DAlarmManager::remindLater(const DRemindData::Ptr &remindData, const int operationNum)
{
    CSystemdTimerControl systemdTimerControl;
    SystemDInfo info;
    info.accountID = remindData->accountID();
    info.alarmID = remindData->alarmID();
    qCDebug(ServiceLogger) << "Reminding later for alarm:" << info.alarmID << "account:" << info.accountID << "operation:" << operationNum;
    
    //如果是稍后提醒则设置对应的重复次数
    if (operationNum == 2) {
        info.laterCount = remindData->remindCount();
    } else {
        //如果不是稍后提醒，因为次数没有增加所以停止任务的时候需要加一以保证能够停止上次的任务
        info.laterCount = remindData->remindCount() + 1;
    }
    info.triggerTimer = remindData->dtRemind();
    
    //停止相应的任务
    qCDebug(ServiceLogger) << "Stopping original systemd timer.";
    systemdTimerControl.stopSystemdTimerByJobInfo(info);

    if (operationNum != 2) {
        //如果不是稍后提醒，还原成原来的提醒次数
        info.laterCount--;
        qCDebug(ServiceLogger) << "Restored remind count to:" << info.laterCount;
    }
    
    QVector<SystemDInfo> infoVector;
    infoVector.append(info);
    //开启新任务
    qCDebug(ServiceLogger) << "Building new systemd timer configuration for reminded job.";
    systemdTimerControl.buildingConfiggure(infoVector);
}

int DAlarmManager::remindJob(const DRemindData::Ptr &remindData, const DSchedule::Ptr &schedule)
{
    const auto alarm = schedule ? schedule->firstEnabledAlarm() : CalendarCore::Remind::Ptr();
    if (!alarm) {
        qCWarning(ServiceLogger) << "Remind job failed - No enabled alarm found";
        return 0;
    }
    qCDebug(ServiceLogger) << "Processing remind job for schedule:" << schedule->uid();
    int nDays = -(alarm->startOffset().asDays());
    qCDebug(ServiceLogger) << "Alarm offset days:" << nDays;

    qint64 duration = 0;
    bool bmax = getRemindLaterDuration(remindData->remindCount(), duration);
    qCDebug(ServiceLogger) << "Remind later duration:" << duration << "ms, Max duration:" << bmax;

    QStringList actionlist;
    QVariantMap hints;
    const QStringList cmd{
        QStringLiteral("dbus-send"),
        QStringLiteral("--session"),
        QStringLiteral("--print-reply"),
        QStringLiteral("--dest=com.deepin.dataserver.Calendar"),
        QStringLiteral("/com/deepin/dataserver/Calendar/AccountManager"),
        QStringLiteral("com.deepin.dataserver.Calendar.AccountManager.notifyMsgHanding"),
        QStringLiteral("string:%1").arg(remindData->accountID()),
        QStringLiteral("string:%1").arg(remindData->alarmID()),
    };

    auto argMake = [&](int operationNum, const QString & text, const QString & transText) {
        actionlist << text << transText;
        QStringList actionCommand = cmd;
        actionCommand << QStringLiteral("int32:%1").arg(operationNum);
        hints.insert("x-deepin-action-" + text, actionCommand);
    };

    QDateTime tm = QDateTime::currentDateTime();
    if (tm < schedule->dtStart()) {
        qCDebug(ServiceLogger) << "Schedule start time is in the future:" << schedule->dtStart().toString();
        //如果提醒规则大于3天且是第二次提醒
        if (nDays >= 3 && remindData->remindCount() == 1) {
            //default对应的是默认操作，也就是在点击空白区域会出发的操作
            argMake(1, notifyActKeyDefault, "");
            argMake(5, notifyActKeyClose, tr("Close", "button"));
            //当前时间与开始时间间隔大于1天
            if (tm < schedule->dtStart().addDays(-1)) {
                qCDebug(ServiceLogger) << "Adding one day before reminder action";
                argMake(4, notifyActKeyRemind1DayBefore, tr("One day before start"));
            }
        } else if ((nDays == 1 || nDays == 2) && bmax) {
            qCDebug(ServiceLogger) << "Adding actions for short-term reminder (1-2 days)";
            argMake(1, notifyActKeyDefault, "");
            argMake(5, notifyActKeyClose, tr("Close", "button"));
            argMake(3, notifyActKeyRemindTomorrow, tr("Remind me tomorrow"));
        } else {
            qCDebug(ServiceLogger) << "Adding actions for immediate reminder";
            argMake(1, notifyActKeyDefault, "");
            argMake(5, notifyActKeyClose, tr("Close", "button"));
            argMake(2, notifyActKeyRemindLater, tr("Remind me later"));
            //后面的actions会在拉列表中显示
            argMake(21, notifyActKeyRemindAfter15mins, tr("15 mins later"));
            argMake(22, notifyActKeyRemindAfter1hour, tr("1 hour later"));
            argMake(23, notifyActKeyRemindAfter4hours, tr("4 hours later"));
            argMake(3, notifyActKeyRemindTomorrow, tr("Tomorrow"));
        }
    } else {
        qCDebug(ServiceLogger) << "Schedule has already started, adding basic actions";
        argMake(1, notifyActKeyDefault, "");
        argMake(5, notifyActKeyClose, tr("Close", "button"));
    }

    QString title(tr("Schedule Reminder"));
    QString body = getRemindBody(schedule);
    QString appicon("dde-calendar");
    QString appname("dde-calendar");
    quint32 replaces_id = 0;
    qint32 timeout = 0;
    QList<QVariant> argumentList;
    argumentList << appname << replaces_id << appicon << title << body << actionlist << hints << timeout;
    
    qCDebug(ServiceLogger) << "Sending notification - Time:" << QDateTime::currentDateTime().toString()
                          << "Title:" << title
                          << "Body:" << body
                          << "Actions:" << actionlist.size();

    int notifyid = m_dbusnotify->Notify(argumentList);
    qCDebug(ServiceLogger) << "Notification sent, ID:" << notifyid;
    return notifyid;
}

DBusNotify *DAlarmManager::getdbusnotify()
{
    // qCDebug(ServiceLogger) << "Getting DBusNotify instance.";
    return  m_dbusnotify;
}

QString DAlarmManager::getRemindBody(const DSchedule::Ptr &schedule)
{
    qCDebug(ServiceLogger) << "Generating reminder body for schedule:" << schedule->summary();
    QDateTime tm = QDateTime::currentDateTime();
    QString msgStart;
    QString msgEnd;
    msgStart = getBodyTimePart(tm, schedule->dtStart(), schedule->allDay(), true);
    msgEnd = getBodyTimePart(tm, schedule->dtEnd(), schedule->allDay(), false);
    quint32 startdayofyear = static_cast<quint32>(schedule->dtStart().date().dayOfYear());
    quint32 enddayofyear = static_cast<quint32>(schedule->dtEnd().date().dayOfYear());
    QString prefix;

    if (schedule->allDay()) {
        qCDebug(ServiceLogger) << "Processing all-day schedule";
        //全天日程
        if (startdayofyear == enddayofyear) {
            //非跨天日程，只展示开始时间
            prefix = msgStart;
            qCDebug(ServiceLogger) << "Single-day all-day schedule, using start time only";
        } else {
            //跨天日程，展示整个日程的时间
            prefix = QString(tr("%1 to %2")).arg(msgStart).arg(msgEnd);
            qCDebug(ServiceLogger) << "Multi-day all-day schedule, using full time range";
        }
    } else {
        qCDebug(ServiceLogger) << "Processing regular schedule";
        //非全天日程
        if (startdayofyear == enddayofyear) {
            //非跨天日程，GetBodyTimePart已经返回了日程的日期，即date，所以，这里只需要日程的结束时间，即time
            msgEnd = schedule->dtEnd().time().toString("HH:mm");
            qCDebug(ServiceLogger) << "Single-day regular schedule, using end time only";
        }
        //展示日程的开始结束时间
        prefix = QString(tr("%1 to %2")).arg(msgStart).arg(msgEnd);
        qCDebug(ServiceLogger) << "Using full time range for schedule display";
    }

    //日程时间+title
    QString strBody = QString("%1 %2").arg(prefix).arg(schedule->summary());
    qCDebug(ServiceLogger) << "Generated reminder body:" << strBody;
    return strBody;
}

QString DAlarmManager::getBodyTimePart(const QDateTime &nowtime, const QDateTime &jobtime, bool allday, bool isstart)
{
    Q_UNUSED(isstart);
    //ToDo 需确认规则，需根据isstart确认是否为开始时间单独处理
    QString strmsg;
    qint64 diff = nowtime.daysTo(jobtime); //jobtime只可能大于等于当前remind任务执行的当前时间
    qCDebug(ServiceLogger) << "Generating body time part. Diff days:" << diff << "All day:" << allday;
    if (allday) {
        //全天日程，只展示日期，即date
        //日程开始时间距离现在超过两天
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        strmsg.append(jobtime.date().toString(QLocale().dateFormat(QLocale::ShortFormat)));
#else
        strmsg.append(jobtime.date().toString(Qt::LocalDate));
#endif
        if (diff == 0) {
            //日程开始时间是今天
            strmsg = tr("Today");
            qCDebug(ServiceLogger) << "Using 'Today' for same-day all-day schedule";
        } else if (diff == 1) {
            //日程开始时间是明天
            strmsg = tr("Tomorrow");
            qCDebug(ServiceLogger) << "Using 'Tomorrow' for next-day all-day schedule";
        }
    } else {
        //非全天日程，展示日期和时间，即date time
        //日程开始时间距离现在超过两天
        strmsg.append(QString(" %1").arg(jobtime.toString("yyyy/MM/dd HH:mm")));
        if (diff == 0) {
            //日程开始时间是今天，
            strmsg = tr("Today") + " " + jobtime.time().toString("HH:mm");
            qCDebug(ServiceLogger) << "Using 'Today' with time for same-day schedule";
        } else if (diff == 1) {
            //日程开始时间是明天
            strmsg = tr("Tomorrow") + " " + jobtime.time().toString("HH:mm");
            qCDebug(ServiceLogger) << "Using 'Tomorrow' with time for next-day schedule";
        }
    }

    qCDebug(ServiceLogger) << "Generated time part:" << strmsg;
    return strmsg;
}

int DAlarmManager::getRemindLaterDuration(int count, qint64 &duration)
{
    qCDebug(ServiceLogger) << "Calculating remind later duration for count:" << count;
    bool bmax = false;
    // 次数异常时按第一次提醒处理，既防 count 极值溢出，也避免负时长把提醒设到过去
    if (count < 1) {
        count = 1;
    }
    // 用 qint64 计算，避免 (count - 1) * 5 * Minute 在 int 上溢出
    duration = (10 + (qint64(count) - 1) * 5) * Minute; //下一次提醒距离现在的时间间隔，单位毫秒
    if (duration >= Hour) {
        bmax = true;
        duration = Hour;
    }
    qCDebug(ServiceLogger) << "Calculated duration:" << duration << "ms. Max reached:" << bmax;
    return bmax;
}
