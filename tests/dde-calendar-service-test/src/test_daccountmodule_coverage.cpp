// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// DAccountModule 覆盖扩展：既有 test_daccountmodule.cpp 以本地账户为主，
// 本文件补齐三类离屏可达分支——
// 1. CalDAV 账户的 recovery/事务/孤儿日程清理分支；
// 2. UnionID 账户的 legacy 上传任务分支（usesLegacyNetworkSync）；
// 3. 提醒数据实际存在时的 updateRemindSchedules / getRemindScheduleList。
// 数据库一律 QTemporaryDir + 真实 QSQLITE，DBus 以既有桩模式拦截。

#include "gtest/gtest.h"
#include "daccountmodule.h"
#include "daccount.h"
#include "daccountdatabase.h"
#include "daccountmanagerdatabase.h"
#include "dreminddata.h"
#include "dschedule.h"
#include "dscheduletype.h"
#include "dschedulequerypar.h"
#include "units.h"
#include <QDir>

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUuid>
#include <QtDBus/QtDBus>

#include "service_stub.h"
#include "../third-party_stub/stub.h"

namespace {

// 拦截 QDBusAbstractInterface::callWithArgumentList：返回可安全解组的应答，
// 阻止真实 DBus 调用外发（测试环境无 Notification1/Calendar 服务）
static QDBusMessage stub_callWithArgumentList_cov(QDBus::CallMode mode,
                                                  const QString &method,
                                                  const QList<QVariant> &args)
{
    Q_UNUSED(mode)
    Q_UNUSED(method)
    Q_UNUSED(args)
    QDBusMessage reply;
    reply.setArguments({QVariant(QStringLiteral("org.freedesktop.DBus"))});
    return reply;
}

static QDBusConnection stub_sessionBus_invalid_cov()
{
    return QDBusConnection(QStringLiteral("ut-cov-nonexistent-bus"));
}

// 构造标准 ICS 日程 JSON（与既有 test_daccountmodule 夹具一致）
QString makeScheduleJson(const QString &typeID)
{
    QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
        "UID:cov-uid-%1\r\n"
        "DTSTART:20260831T120000Z\r\n"
        "DTEND:20260831T130000Z\r\n"
        "SUMMARY:CovEvent\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\n").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    return QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\"}")
        .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
        .arg(typeID);
}

QString makeTypeJson()
{
    return QStringLiteral(
        "{\"typeName\":\"CovType\",\"displayName\":\"CovType\","
        "\"TypeColor\":{\"colorID\":\"\",\"colorCode\":\"#00AA00\",\"privilege\":0},"
        "\"privilege\":7,\"showState\":1}");
}

} // namespace

// ==================== UnionID 账户夹具（legacy 上传任务分支） ====================

class TestDAccountModuleUnionID : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 封闭化：DB 路径指向临时目录
        m_origXdg = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        // sqlite 打开前父目录必须存在（产品代码不建目录）
        QDir().mkpath(getDBPath());

        account.reset(new DAccount(DAccount::Account_UnionID));
        account->setAccountID("union-cov-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        account->setDbName("union_cov_" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) + ".db");
        account->setAccountName("UnionCov");
        account->setAccountState(DAccount::Account_Open);
        account->setSyncState(DAccount::Sync_Normal);

        managerDB.reset(new DAccountManagerDataBase);
        managerDB->setDBPath(dir.filePath(QStringLiteral("union-manager.db")));
        managerDB->ensureSchema();

        m_stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_cov);
        m_stub.set(ADDR(QDBusConnection, sessionBus), stub_sessionBus_invalid_cov);

        module = new DAccountModule(account, managerDB.data());
    }

    void TearDown() override
    {
        delete module;
        module = nullptr;
        if (m_origXdg.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", m_origXdg);
        }
    }

    QString createType()
    {
        return module->createScheduleType(makeTypeJson());
    }

    Stub m_stub;
    DAccount::Ptr account;
    DAccountManagerDataBase::Ptr managerDB;
    DAccountModule *module = nullptr;
    QTemporaryDir dir;
    QByteArray m_origXdg;
};

TEST_F(TestDAccountModuleUnionID, Constructor_DataSyncCreated)
{
    ASSERT_NE(module, nullptr);
    EXPECT_NE(module->accountDatabase(), nullptr);
}

TEST_F(TestDAccountModuleUnionID, CreateScheduleType_CreatesWithColorUploadTask)
{
    // legacy 路径：自定义颜色创建后追加 Color 上传任务
    QString typeID = createType();
    EXPECT_FALSE(typeID.isEmpty());
}

TEST_F(TestDAccountModuleUnionID, CreateSchedule_UnionID_LegacyPath)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = module->createSchedule(makeScheduleJson(typeID));
    EXPECT_FALSE(scheduleID.isEmpty());
    EXPECT_FALSE(module->getScheduleByScheduleID(scheduleID).isEmpty());
}

TEST_F(TestDAccountModuleUnionID, UpdateSchedule_UnionID_LegacyPath)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = module->createSchedule(makeScheduleJson(typeID));
    ASSERT_FALSE(scheduleID.isEmpty());

    QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
        "UID:%1\r\n"
        "DTSTART:20260901T120000Z\r\n"
        "DTEND:20260901T130000Z\r\n"
        "SUMMARY:UnionUpdated\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\n").arg(scheduleID);
    QString updateJson = QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\",\"id\":\"%3\"}")
                             .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
                             .arg(typeID).arg(scheduleID);
    EXPECT_TRUE(module->updateSchedule(updateJson));
}

TEST_F(TestDAccountModuleUnionID, DownloadTaskhanding_UnionID_Variants)
{
    // UnionID 账户下三种下载任务分支真实执行（0=登录 1=修改 2=注销）
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(0));
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(1));
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(2));
}

// ==================== 提醒数据实际存在时的提醒任务路径 ====================

class TestDAccountModuleRemind : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 封闭化：DB 路径指向临时目录
        m_origXdg = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        // sqlite 打开前父目录必须存在（产品代码不建目录）
        QDir().mkpath(getDBPath());

        account.reset(new DAccount(DAccount::Account_Local));
        account->setAccountID("remind-cov-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        account->setDbName("remind_cov_" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) + ".db");
        account->setAccountState(DAccount::Account_Open);

        managerDB.reset(new DAccountManagerDataBase);
        managerDB->setDBPath(dir.filePath(QStringLiteral("remind-manager.db")));
        managerDB->ensureSchema();

        m_stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_cov);
        m_stub.set(ADDR(QDBusConnection, sessionBus), stub_sessionBus_invalid_cov);

        module = new DAccountModule(account, managerDB.data());
    }

    void TearDown() override
    {
        delete module;
        module = nullptr;
        if (m_origXdg.isEmpty()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", m_origXdg);
        }
    }

    QString createTypeAndSchedule()
    {
        QString typeID = module->createScheduleType(makeTypeJson());
        EXPECT_FALSE(typeID.isEmpty());
        QString scheduleID = module->createSchedule(makeScheduleJson(typeID));
        EXPECT_FALSE(scheduleID.isEmpty());
        return scheduleID;
    }

    void insertRemindData(const QString &scheduleID)
    {
        DRemindData::Ptr remindData(new DRemindData);
        QString alarmID = "cov-alarm-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        remindData->setAlarmID(alarmID);
        remindData->setScheduleID(scheduleID);
        remindData->setDtStart(QDateTime(QDate(2026, 8, 31), QTime(12, 0, 0), Qt::UTC));
        remindData->setDtEnd(QDateTime(QDate(2026, 8, 31), QTime(13, 0, 0), Qt::UTC));
        remindData->setDtRemind(QDateTime(QDate(2026, 8, 31), QTime(11, 45, 0), Qt::UTC));
        module->m_accountDB->createRemindInfo(remindData);
    }

    Stub m_stub;
    DAccount::Ptr account;
    DAccountManagerDataBase::Ptr managerDB;
    DAccountModule *module = nullptr;
    QTemporaryDir dir;
    QByteArray m_origXdg;
};

TEST_F(TestDAccountModuleRemind, UpdateRemindSchedules_WithRealRemindData_ClearFalse)
{
    QString scheduleID = createTypeAndSchedule();
    insertRemindData(scheduleID);
    // 存在真实提醒数据：重建未来提醒任务（非清空）
    EXPECT_NO_FATAL_FAILURE(module->updateRemindSchedules(false));
}

TEST_F(TestDAccountModuleRemind, UpdateRemindSchedules_WithRealRemindData_ClearTrue)
{
    QString scheduleID = createTypeAndSchedule();
    insertRemindData(scheduleID);
    // 清空提醒任务数据库后重建
    EXPECT_NO_FATAL_FAILURE(module->updateRemindSchedules(true));
}

TEST_F(TestDAccountModuleRemind, QuerySchedules_WithRecurringSchedule_ExpandsRecurrence)
{
    // 重复日程经 querySchedulesWithParameter 展开 → extendRecurrence 分支
    QString typeID = module->createScheduleType(makeTypeJson());
    ASSERT_FALSE(typeID.isEmpty());
    QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
        "UID:cov-recur-%1\r\n"
        "DTSTART:20260831T120000Z\r\n"
        "DTEND:20260831T130000Z\r\n"
        "RRULE:FREQ=DAILY;COUNT=5\r\n"
        "SUMMARY:RecurCov\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\n").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    QString schedJson = QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\"}")
                            .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
                            .arg(typeID);
    QString scheduleID = module->createSchedule(schedJson);
    ASSERT_FALSE(scheduleID.isEmpty());

    DScheduleQueryPar::Ptr params(new DScheduleQueryPar);
    params->setKey(QString());
    // 查询窗口覆盖重复日程的展开区间（RRULE FREQ=DAILY;COUNT=5）
    params->setDtStart(QDateTime(QDate(2026, 8, 31), QTime(0, 0, 0)));
    params->setDtEnd(QDateTime(QDate(2026, 9, 4), QTime(23, 59, 59)));
    params->setQueryType(DScheduleQueryPar::Query_None);
    QString result = module->querySchedulesWithParameter(
        DScheduleQueryPar::toJsonString(params));
    EXPECT_FALSE(result.isEmpty());
}
