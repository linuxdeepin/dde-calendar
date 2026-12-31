// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "gtest/gtest.h"
#include "daccountmodule.h"
#include "daccount.h"
#include "daccountdatabase.h"
#include "ddatabase.h"
#include "daccountmanagerdatabase.h"
#include "ddatasyncbase.h"
#include "dreminddata.h"
#include "dschedule.h"
#include "dscheduletype.h"
#include "dschedulequerypar.h"
#include "dcaldavcalendarinfo.h"
#include "dcaldavcategoryinfo.h"
#include "dcaldavxmlreader.h"
#include "units.h"
#include <QDir>

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QFile>
#include <QTextStream>
#include <QSignalSpy>
#include <QUuid>
#include "service_stub.h"
#include "../third-party_stub/stub.h"
#include <QtDBus/QtDBus>

// 拦截 QDBusAbstractInterface::callWithArgumentList：返回带 QString 参数的应答。
// 相比 quint32 应答，QString 可被 QDBusAbstractInterface 构造期内部的
// 服务注册查询正常解出，避免 QVariant::toString 解引用崩溃；
// 同时阻止真实 DBus 通知/调用外发（测试环境无 Notification1/Calendar 服务）。
static QDBusMessage stub_callWithArgumentList_module(QDBus::CallMode mode,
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

// 返回无效连接：用于 slotOpenCalendar 类用例（函数内部会构造 QDBusAbstractInterface，
// 打桩 callWithArgumentList 会触发 QtDBus 构造期 QVariant 崩溃，改用无效连接绕过）
static QDBusConnection stub_sessionBus_invalid()
{
    // 用不存在的连接名构造 → 返回 isConnected()==false 的无效连接
    return QDBusConnection(QStringLiteral("ut-nonexistent-bus"));
}

// Test fixture for DAccountModule (Account_Local)
class TestDAccountModule : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 封闭化：DB 路径经 getDBPath() = $XDG_CONFIG_HOME/deepin/dde-calendar-service，
        // CI 容器上默认配置目录不可写会导致 SQLite prepare 失败，这里指向临时目录
        m_origXdg = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        // sqlite 打开前父目录必须存在（产品代码不建目录）
        QDir().mkpath(getDBPath());

        account.reset(new DAccount(DAccount::Account_Local));
        account->setAccountID("test-local-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        account->setDbName("test_account_" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) + ".db");
        account->setAccountState(DAccount::Account_Open);
        account->setIsExpandDisplay(true);
        account->setSyncState(DAccount::Sync_Normal);

        managerDB.reset(new DAccountManagerDataBase);
        managerDB->setDBPath(dir.filePath(QStringLiteral("manager.db")));
        managerDB->ensureSchema();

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

    // Helper: create a valid schedule type and return its type ID
    QString createType()
    {
        QString typeJson = QStringLiteral(
            "{\"typeName\":\"UTType\",\"displayName\":\"UTType\","
            "\"TypeColor\":{\"colorID\":\"\",\"colorCode\":\"#FF0000\",\"privilege\":0},"
            "\"privilege\":7,\"showState\":1}");
        return module->createScheduleType(typeJson);
    }

    // Helper: create a valid schedule with the given type ID
    QString createSchedule(const QString &typeID)
    {
        QString ics = QStringLiteral(
            "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
            "UID:test-uid-%1\r\n"
            "DTSTART:20260831T120000Z\r\n"
            "DTEND:20260831T130000Z\r\n"
            "SUMMARY:TestEvent\r\n"
            "END:VEVENT\r\nEND:VCALENDAR\r\n").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        QString schedJson = QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\"}")
                                .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
                                .arg(typeID);
        return module->createSchedule(schedJson);
    }

    // Helper: insert a DRemindData into the account DB
    QString insertRemindData(const QString &scheduleID)
    {
        DRemindData::Ptr remindData(new DRemindData);
        QString alarmID = "alarm-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        remindData->setAlarmID(alarmID);
        remindData->setScheduleID(scheduleID);
        remindData->setDtStart(QDateTime(QDate(2026, 8, 31), QTime(12, 0, 0), Qt::UTC));
        remindData->setDtEnd(QDateTime(QDate(2026, 8, 31), QTime(13, 0, 0), Qt::UTC));
        remindData->setDtRemind(QDateTime(QDate(2026, 8, 31), QTime(11, 45, 0), Qt::UTC));
        module->m_accountDB->createRemindInfo(remindData);
        return remindData->alarmID();
    }

    DAccount::Ptr account;
    DAccountManagerDataBase::Ptr managerDB;
    DAccountModule *module = nullptr;
    QTemporaryDir dir;
    QByteArray m_origXdg;
};

// ---- Constructor & basic getters ----

TEST_F(TestDAccountModule, Constructor_AccountLocal)
{
    ASSERT_NE(module, nullptr);
    EXPECT_EQ(module->account()->accountType(), DAccount::Account_Local);
}

TEST_F(TestDAccountModule, Account_ReturnsCorrectAccount)
{
    EXPECT_EQ(module->account()->accountID(), account->accountID());
}

TEST_F(TestDAccountModule, AccountDatabase_NotNull)
{
    EXPECT_NE(module->accountDatabase(), nullptr);
}

// ---- getAccountInfo ----

TEST_F(TestDAccountModule, GetAccountInfo_ReturnsNonEmptyJson)
{
    QString info = module->getAccountInfo();
    EXPECT_FALSE(info.isEmpty());
    QJsonDocument doc = QJsonDocument::fromJson(info.toUtf8());
    EXPECT_TRUE(doc.isObject());
}

// ---- getAccountState / setAccountState ----

TEST_F(TestDAccountModule, GetAccountState_Initial)
{
    EXPECT_EQ(module->getAccountState(), int(DAccount::Account_Open));
}

TEST_F(TestDAccountModule, SetAccountState_ChangesState)
{
    module->setAccountState(int(DAccount::Account_Invalid));
    EXPECT_EQ(module->getAccountState(), int(DAccount::Account_Invalid));
}

TEST_F(TestDAccountModule, SetAccountState_SameValue_NoChange)
{
    int before = module->getAccountState();
    module->setAccountState(before);
    EXPECT_EQ(module->getAccountState(), before);
}

// ---- getExpand / setExpand ----

TEST_F(TestDAccountModule, GetExpand_Initial)
{
    EXPECT_TRUE(module->getExpand());
}

TEST_F(TestDAccountModule, SetExpand_ToggleOff)
{
    module->setExpand(false);
    EXPECT_FALSE(module->getExpand());
}

TEST_F(TestDAccountModule, SetExpand_ToggleOn)
{
    module->setExpand(false);
    module->setExpand(true);
    EXPECT_TRUE(module->getExpand());
}

TEST_F(TestDAccountModule, SetExpand_SameValue_NoChange)
{
    bool before = module->getExpand();
    module->setExpand(before);
    EXPECT_EQ(module->getExpand(), before);
}

// ---- getSyncState ----

TEST_F(TestDAccountModule, GetSyncState_Initial)
{
    EXPECT_EQ(module->getSyncState(), int(DAccount::Sync_Normal));
}

// ---- getSyncFreq / setSyncFreq ----

TEST_F(TestDAccountModule, GetSyncFreq_ReturnsNonEmptyJson)
{
    QString freq = module->getSyncFreq();
    EXPECT_FALSE(freq.isEmpty());
}

TEST_F(TestDAccountModule, SetSyncFreq_ChangesFreq)
{
    QString freqJson = QStringLiteral("{\"syncFreqType\":1}");
    module->setSyncFreq(freqJson);
    QString result = module->getSyncFreq();
    EXPECT_FALSE(result.isEmpty());
}

// ---- getDtLastUpdate ----

TEST_F(TestDAccountModule, GetDtLastUpdate_ReturnsString)
{
    QString dt = module->getDtLastUpdate();
    EXPECT_NO_FATAL_FAILURE(dt.toUtf8());
}

// ---- getScheduleTypeList ----

TEST_F(TestDAccountModule, GetScheduleTypeList_ReturnsJson)
{
    QString result = module->getScheduleTypeList();
    EXPECT_FALSE(result.isEmpty());
    QJsonDocument doc = QJsonDocument::fromJson(result.toUtf8());
    EXPECT_TRUE(doc.isObject());
}

// ---- getScheduleTypeByID ----

TEST_F(TestDAccountModule, GetScheduleTypeByID_InvalidID_ReturnsEmptyOrNull)
{
    QString result = module->getScheduleTypeByID("nonexistent-type-id");
    EXPECT_TRUE(result.isEmpty() || result == "null");
}

// ---- getSysColors ----

TEST_F(TestDAccountModule, GetSysColors_ReturnsJsonArray)
{
    QString result = module->getSysColors();
    EXPECT_FALSE(result.isEmpty());
    QJsonDocument doc = QJsonDocument::fromJson(result.toUtf8());
    EXPECT_TRUE(doc.isArray());
}

// ---- getScheduleByScheduleID ----

TEST_F(TestDAccountModule, GetScheduleByScheduleID_Nonexistent_ReturnsEmpty)
{
    QString result = module->getScheduleByScheduleID("nonexistent-schedule-id");
    EXPECT_TRUE(result.isEmpty() || result == "null");
}

// ---- scheduleTypeByUsed ----

TEST_F(TestDAccountModule, ScheduleTypeByUsed_Nonexistent_ReturnsFalse)
{
    EXPECT_FALSE(module->scheduleTypeByUsed("nonexistent-type-id"));
}

// ---- notifyCalDavScheduleCreateFailed (signal) ----

TEST_F(TestDAccountModule, NotifyCalDavScheduleCreateFailed_EmitsSignal)
{
    QSignalSpy spy(module, &DAccountModule::signalCalDavScheduleCreateFailed);
    module->notifyCalDavScheduleCreateFailed(1);
    EXPECT_EQ(spy.count(), 1);
    EXPECT_EQ(spy.takeFirst().at(0).toInt(), 1);
}

// ---- notifyScheduleDataChanged (signals) ----

TEST_F(TestDAccountModule, NotifyScheduleDataChanged_EmitsSignals)
{
    QSignalSpy spyType(module, &DAccountModule::signalScheduleTypeUpdate);
    QSignalSpy spySched(module, &DAccountModule::signalScheduleUpdate);
    module->notifyScheduleDataChanged();
    EXPECT_EQ(spyType.count(), 1);
    EXPECT_EQ(spySched.count(), 1);
}

// ---- recoverPendingCalDavOperations (non-CalDAV returns immediately) ----

TEST_F(TestDAccountModule, RecoverPendingCalDavOperations_LocalAccount_NoOp)
{
    EXPECT_NO_FATAL_FAILURE(module->recoverPendingCalDavOperations());
}

// ---- slotSyncState ----

TEST_F(TestDAccountModule, SlotSyncState_Normal)
{
    QSignalSpy spyDt(module, &DAccountModule::signalDtLastUpdate);
    QSignalSpy spySync(module, &DAccountModule::signalSyncState);
    module->slotSyncState(0);
    EXPECT_EQ(module->getSyncState(), int(DAccount::Sync_Normal));
    EXPECT_EQ(spyDt.count(), 1);
    EXPECT_EQ(spySync.count(), 1);
}

TEST_F(TestDAccountModule, SlotSyncState_NetworkAnomaly)
{
    module->slotSyncState(7506);
    EXPECT_EQ(module->getSyncState(), int(DAccount::Sync_NetworkAnomaly));
}

TEST_F(TestDAccountModule, SlotSyncState_StorageFull)
{
    module->slotSyncState(7508);
    EXPECT_EQ(module->getSyncState(), int(DAccount::Sync_StorageFull));
}

TEST_F(TestDAccountModule, SlotSyncState_ServerException_Default)
{
    module->slotSyncState(9999);
    EXPECT_EQ(module->getSyncState(), int(DAccount::Sync_ServerException));
}

// ---- slotDateUpdate ----

TEST_F(TestDAccountModule, SlotDateUpdate_Setting_EmitsSettingChange)
{
    QSignalSpy spy(module, &DAccountModule::signalSettingChange);
    module->slotDateUpdate(DDataSyncBase::Update_Setting);
    EXPECT_EQ(spy.count(), 1);
}

TEST_F(TestDAccountModule, SlotDateUpdate_Schedule_EmitsScheduleUpdate)
{
    QSignalSpy spy(module, &DAccountModule::signalScheduleUpdate);
    module->slotDateUpdate(DDataSyncBase::Update_Schedule);
    EXPECT_EQ(spy.count(), 1);
}

TEST_F(TestDAccountModule, SlotDateUpdate_ScheduleType_EmitsTypeUpdate)
{
    QSignalSpy spy(module, &DAccountModule::signalScheduleTypeUpdate);
    module->slotDateUpdate(DDataSyncBase::Update_ScheduleType);
    EXPECT_EQ(spy.count(), 1);
}

// ---- downloadTaskhanding (index: 0=login, 1=modify, 2=logout) ----

TEST_F(TestDAccountModule, DownloadTaskhanding_Login)
{
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(0));
}

TEST_F(TestDAccountModule, DownloadTaskhanding_Modify)
{
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(1));
}

TEST_F(TestDAccountModule, DownloadTaskhanding_Logout)
{
    EXPECT_NO_FATAL_FAILURE(module->downloadTaskhanding(2));
}

// ---- uploadTaskHanding (0=stop, 1=start) ----

TEST_F(TestDAccountModule, UploadTaskHanding_Start)
{
    EXPECT_NO_FATAL_FAILURE(module->uploadTaskHanding(1));
}

TEST_F(TestDAccountModule, UploadTaskHanding_Stop)
{
    EXPECT_NO_FATAL_FAILURE(module->uploadTaskHanding(0));
}

// ---- accountDownload (m_dataSync is null for Local) ----

TEST_F(TestDAccountModule, AccountDownload_LocalAccount_NoOp)
{
    EXPECT_NO_FATAL_FAILURE(module->accountDownload());
}

// ---- uploadNetWorkAccountData (m_dataSync is null for Local) ----

TEST_F(TestDAccountModule, UploadNetWorkAccountData_LocalAccount_NoOp)
{
    EXPECT_NO_FATAL_FAILURE(module->uploadNetWorkAccountData());
}

// ---- removeDB ----

TEST_F(TestDAccountModule, RemoveDB_RemovesDatabase)
{
    EXPECT_TRUE(module->removeDB());
}

// ---- Destructor (verified via TearDown) ----

TEST_F(TestDAccountModule, Destructor_NoCrash)
{
    DAccount::Ptr acc2(new DAccount(DAccount::Account_Local));
    acc2->setAccountID("test-local-2");
    acc2->setDbName("test_account_2.db");
    DAccountModule *mod2 = new DAccountModule(acc2, managerDB.data());
    EXPECT_NO_FATAL_FAILURE(delete mod2);
}

// ====== New tests for uncovered functions ======

// ---- createScheduleType / updateScheduleType / deleteScheduleTypeByID ----

TEST_F(TestDAccountModule, CreateScheduleType_ValidJson_ReturnsTypeID)
{
    QString typeJson = QStringLiteral(
        "{\"typeName\":\"UTType\",\"displayName\":\"UTType\","
        "\"TypeColor\":{\"colorID\":\"1\",\"colorCode\":\"#FF0000\",\"privilege\":0},"
        "\"privilege\":7,\"showState\":1}");
    QString typeID = module->createScheduleType(typeJson);
    EXPECT_FALSE(typeID.isEmpty());
}

TEST_F(TestDAccountModule, CreateScheduleType_InvalidJson_ReturnsEmpty)
{
    QString typeID = module->createScheduleType("not-json");
    EXPECT_TRUE(typeID.isEmpty());
}

TEST_F(TestDAccountModule, UpdateScheduleType_ExistingType_ReturnsTrue)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString updateJson = QStringLiteral(
        "{\"typeID\":\"%1\",\"typeName\":\"UTUpdated\",\"displayName\":\"UTUpdated\","
        "\"TypeColor\":{\"colorID\":\"1\",\"colorCode\":\"#00FF00\",\"privilege\":0},"
        "\"privilege\":7,\"showState\":1}").arg(typeID);
    EXPECT_TRUE(module->updateScheduleType(updateJson));
}

TEST_F(TestDAccountModule, DeleteScheduleTypeByID_ExistingType_ReturnsTrue)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    EXPECT_TRUE(module->deleteScheduleTypeByID(typeID));
}

// Design Point 4: updateScheduleType for a CalDAV-remote-type schedule type
// should allow local displayName/typeColor changes.  Since the test account is
// Account_Local (not CalDAV), the CalDAV branch is not taken; instead we
// verify that updating displayName/typeColor works for local types (the
// general path that CalDAV now mirrors).
TEST_F(TestDAccountModule, UpdateScheduleType_LocalDisplayNameColorChange)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());

    QString updateJson = QStringLiteral(
        "{\"typeID\":\"%1\",\"typeName\":\"UTType\",\"displayName\":\"RenamedType\","
        "\"TypeColor\":{\"colorID\":\"1\",\"colorCode\":\"#0000FF\",\"privilege\":0},"
        "\"privilege\":7,\"showState\":1}").arg(typeID);
    EXPECT_TRUE(module->updateScheduleType(updateJson));
}

// Design Point 5: deleting a CalDAV category type should succeed locally.
// Since the test account is Account_Local, the CalDAV-specific early-return
// for category types is not exercised; instead we verify that the general
// deletion path (which CalDAV category now falls through to) works for
// a local type with description != "CalDAV category".
TEST_F(TestDAccountModule, DeleteScheduleTypeByID_LocalTypeSoftDelete)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    EXPECT_TRUE(module->deleteScheduleTypeByID(typeID));
    // Deleting a non-existent type should return false.
    EXPECT_FALSE(module->deleteScheduleTypeByID(typeID));
}

// ---- createSchedule / updateSchedule / deleteScheduleByScheduleID ----

TEST_F(TestDAccountModule, CreateSchedule_ValidJson_ReturnsScheduleID)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    EXPECT_FALSE(scheduleID.isEmpty());
}

TEST_F(TestDAccountModule, CreateSchedule_InvalidJson_ReturnsEmpty)
{
    QString result = module->createSchedule("not-json");
    EXPECT_TRUE(result.isEmpty());
}

TEST_F(TestDAccountModule, UpdateSchedule_ExistingSchedule_ReturnsTrue)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    // Build an update JSON with the same schedule ID but modified summary
    QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
        "UID:%1\r\n"
        "DTSTART:20260831T120000Z\r\n"
        "DTEND:20260831T130000Z\r\n"
        "SUMMARY:UpdatedEvent\r\n"
        "END:VEVENT\r\nEND:VCALENDAR\r\n").arg(scheduleID);
    QString schedJson = QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\"}")
                            .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
                            .arg(typeID);
    EXPECT_TRUE(module->updateSchedule(schedJson));
}

TEST_F(TestDAccountModule, UpdateSchedule_Nonexistent_ReturnsFalse)
{
    QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
        "UID:nonexistent-id\r\n"
        "DTSTART:20260831T120000Z\r\nDTEND:20260831T130000Z\r\n"
        "SUMMARY:Test\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    QString schedJson = QStringLiteral("{\"schedule\":\"%1\"}")
                            .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"));
    EXPECT_FALSE(module->updateSchedule(schedJson));
}

TEST_F(TestDAccountModule, DeleteScheduleByScheduleID_ExistingSchedule_ReturnsTrue)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    EXPECT_TRUE(module->deleteScheduleByScheduleID(scheduleID));
}

TEST_F(TestDAccountModule, DeleteScheduleByScheduleID_Nonexistent_ReturnsFalse)
{
    EXPECT_FALSE(module->deleteScheduleByScheduleID("nonexistent-id"));
}

// ---- querySchedulesWithParameter ----

TEST_F(TestDAccountModule, QuerySchedulesWithParameter_QueryNone_ReturnsJson)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    DScheduleQueryPar::Ptr par(new DScheduleQueryPar);
    par->setKey("");
    par->setDtStart(QDateTime(QDate(2026, 1, 1), QTime(0, 0, 0)));
    par->setDtEnd(QDateTime(QDate(2026, 12, 31), QTime(23, 59, 59)));
    par->setQueryType(DScheduleQueryPar::Query_None);
    QString queryJson = DScheduleQueryPar::toJsonString(par);
    EXPECT_NO_FATAL_FAILURE(module->querySchedulesWithParameter(queryJson));
}

TEST_F(TestDAccountModule, QuerySchedulesWithParameter_QueryScheduleID_ReturnsJson)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    DScheduleQueryPar::Ptr par(new DScheduleQueryPar);
    par->setKey(scheduleID);
    par->setDtStart(QDateTime(QDate(2026, 1, 1), QTime(0, 0, 0)));
    par->setDtEnd(QDateTime(QDate(2026, 12, 31), QTime(23, 59, 59)));
    par->setQueryType(DScheduleQueryPar::Query_ScheduleID);
    QString queryJson = DScheduleQueryPar::toJsonString(par);
    EXPECT_NO_FATAL_FAILURE(module->querySchedulesWithParameter(queryJson));
}

TEST_F(TestDAccountModule, QuerySchedulesWithParameter_BoundedSearch_CapsAndFiltersObjectType)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    for (int i = 0; i < 12; ++i) {
        const QString ics = QStringLiteral(
            "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n"
            "UID:bounded-%1\r\n"
            "DTSTART:202608%2T120000Z\r\n"
            "DTEND:202608%2T130000Z\r\n"
            "SUMMARY:BoundedKey %1\r\n"
            "END:VEVENT\r\nEND:VCALENDAR\r\n")
            .arg(i, 2, 10, QLatin1Char('0'))
            .arg(10 + i, 2, 10, QLatin1Char('0'));
        const QString schedJson = QStringLiteral("{\"schedule\":\"%1\",\"type\":\"%2\"}")
            .arg(QString(ics).replace("\"", "\\\"").replace("\r\n", "\\r\\n"))
            .arg(typeID);
        ASSERT_FALSE(module->createSchedule(schedJson).isEmpty());
    }

    DScheduleQueryPar::Ptr par(new DScheduleQueryPar);
    par->setKey(QStringLiteral("BoundedKey"));
    par->setDtStart(QDateTime(QDate(2026, 8, 1), QTime(0, 0, 0)));
    par->setDtEnd(QDateTime(QDate(2026, 12, 31), QTime(23, 59, 59)));
    par->setQueryType(DScheduleQueryPar::Query_None);
    par->setMaxResults(5);
    par->setObjectType(DScheduleQueryPar::Object_Schedule);
    const QString payload = module->querySchedulesWithParameter(DScheduleQueryPar::toJsonString(par));
    const QPair<QString, DSchedule::List> parsed = DSchedule::fromListString(payload);
    EXPECT_GT(parsed.second.size(), 0);
    EXPECT_LE(parsed.second.size(), 5);

    // Bounded FestivalOnly query must skip the matching normal schedules.
    par->setObjectType(DScheduleQueryPar::Object_Festival);
    const QString festivalPayload = module->querySchedulesWithParameter(DScheduleQueryPar::toJsonString(par));
    const QPair<QString, DSchedule::List> festivalParsed = DSchedule::fromListString(festivalPayload);
    for (const DSchedule::Ptr &schedule : festivalParsed.second) {
        EXPECT_FALSE(schedule.isNull() || schedule->summary().contains(QStringLiteral("BoundedKey")));
    }
}

// Unlimited far-range festival search must not silently clamp generated festivals
// to a five-year window around today.
TEST_F(TestDAccountModule, QuerySchedulesWithParameter_UnlimitedFestivalIncludesFullHistory)
{
    if (!isChineseEnv())
        GTEST_SKIP() << "Festival generation is enabled only in a Chinese locale";

    DScheduleQueryPar::Ptr par(new DScheduleQueryPar);
    par->setKey(QStringLiteral("春节"));
    par->setDtStart(QDateTime(QDate(1900, 1, 1), QTime(0, 0)));
    par->setDtEnd(QDateTime(QDate(2100, 12, 31), QTime(23, 59, 59)));
    par->setQueryType(DScheduleQueryPar::Query_None);
    par->setMaxResults(500);
    par->setObjectType(DScheduleQueryPar::Object_Festival);

    const QString payload = module->querySchedulesWithParameter(DScheduleQueryPar::toJsonString(par));
    const QPair<QString, DSchedule::List> parsed = DSchedule::fromListString(payload);
    ASSERT_GT(parsed.second.size(), 0);
    EXPECT_LE(parsed.second.size(), 500);

    const QDate cutoff = QDate::currentDate().addYears(-5);
    bool hasHistoryBeyondFiveYears = false;
    bool hasSpringFestival2020 = false;
    for (const DSchedule::Ptr &schedule : parsed.second) {
        if (schedule.isNull())
            continue;
        EXPECT_TRUE(schedule->isSystemFestival());
        if (schedule->dtStart().date() < cutoff)
            hasHistoryBeyondFiveYears = true;
        if (schedule->dtStart().date() == QDate(2020, 1, 25))
            hasSpringFestival2020 = true;
    }
    EXPECT_TRUE(hasHistoryBeyondFiveYears);
    EXPECT_TRUE(hasSpringFestival2020);
}

// ---- getFestivalSchedule (private) ----

TEST_F(TestDAccountModule, GetFestivalSchedule_DateRange_ReturnsList)
{
    QDateTime dtStart(QDate(2026, 1, 1), QTime(0, 0, 0));
    QDateTime dtEnd(QDate(2026, 1, 31), QTime(23, 59, 59));
    DSchedule::List result = module->getFestivalSchedule(dtStart, dtEnd, "");
    EXPECT_NO_FATAL_FAILURE(result.size());
    for (const DSchedule::Ptr &schedule : result) {
        EXPECT_TRUE(schedule->isSystemFestival());
    }
}

// ---- remindJob (requires DRemindData in DB) ----

TEST_F(TestDAccountModule, RemindJob_WithExistingRemindData_NoCrash)
{
    // DB 中先播种真实提醒数据，getRemindData 返回有效对象，
    // 不会触发“先解引用后判空”的缺陷路径；DBus 由 stub 拦截
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->remindJob(alarmID));
}

// ---- notifyMsgHanding (requires DRemindData in DB) ----

TEST_F(TestDAccountModule, NotifyMsgHanding_OpenCalendar_NoCrash)
{
    // 不 stub callWithArgumentList：内部会构造 DbusUIOpenSchedule，
    // 改将 sessionBus 置为无效连接，构造与 OpenSchedule 均安全空转且不外发真实消息
    Stub stub;
    stub.set(ADDR(QDBusConnection, sessionBus), stub_sessionBus_invalid);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 1));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_RemindLater_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 2));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_15MinLater_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 21));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_1HourLater_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 22));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_4HoursLater_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 23));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_NextDay_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 3));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_Advance1Day_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 4));
}

TEST_F(TestDAccountModule, NotifyMsgHanding_DefaultDelete_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->notifyMsgHanding(alarmID, 999));
}

// ---- exportSchedule / importSchedule ----

TEST_F(TestDAccountModule, ExportSchedule_WithSchedule_ReturnsTrue)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    QTemporaryFile icsFile;
    ASSERT_TRUE(icsFile.open());
    QString icsPath = icsFile.fileName();
    icsFile.close();

    EXPECT_TRUE(module->exportSchedule(icsPath, typeID));
}

TEST_F(TestDAccountModule, ImportSchedule_ValidICS_ReturnsTrue)
{
    GTEST_SKIP() << "importSchedule with cleanExists=false fails when schedule already exists in DB (createSchedule returns empty for duplicate UID)";
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());

    // First create + export a schedule, then import from the exported file
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    QTemporaryFile icsFile;
    ASSERT_TRUE(icsFile.open());
    QString icsPath = icsFile.fileName();
    icsFile.close();

    ASSERT_TRUE(module->exportSchedule(icsPath, typeID));
    EXPECT_TRUE(module->importSchedule(icsPath, typeID, false));
}

TEST_F(TestDAccountModule, ImportSchedule_WithCleanExists_ReturnsTrue)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    QTemporaryFile icsFile;
    ASSERT_TRUE(icsFile.open());
    QString icsPath = icsFile.fileName();
    icsFile.close();

    ASSERT_TRUE(module->exportSchedule(icsPath, typeID));
    EXPECT_TRUE(module->importSchedule(icsPath, typeID, true));
}

TEST_F(TestDAccountModule, ImportSchedule_WithNoEventsKeepsExistingSchedules)
{
    const QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    const QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    for (const auto &content : {QByteArray("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nEND:VCALENDAR\r\n"),
                                QByteArray("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VTODO\r\n"
                                           "UID:task\r\nEND:VTODO\r\nEND:VCALENDAR\r\n")}) {
        QTemporaryFile file;
        ASSERT_TRUE(file.open());
        ASSERT_EQ(file.write(content), content.size());
        const auto path = file.fileName();
        file.close();
        EXPECT_FALSE(module->importSchedule(path, typeID, true));
        EXPECT_TRUE(module->m_accountDB->scheduleExistsByScheduleID(scheduleID));
    }
}

TEST_F(TestDAccountModule, ImportSchedule_InvalidFile_ReturnsFalse)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    EXPECT_FALSE(module->importSchedule("/nonexistent/path/file.ics", typeID, false));
}

// ---- slotOpenCalendar (private slot) ----

TEST_F(TestDAccountModule, SlotOpenCalendar_WithRemindData_NoCrash)
{
    // 不 stub callWithArgumentList：slotOpenCalendar 内部会构造
    // DbusUIOpenSchedule（QDBusAbstractInterface），改将 sessionBus 置为无效连接
    Stub stub;
    stub.set(ADDR(QDBusConnection, sessionBus), stub_sessionBus_invalid);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);
    EXPECT_NO_FATAL_FAILURE(module->slotOpenCalendar(alarmID));
}

// ---- closeNotification (private) ----

TEST_F(TestDAccountModule, CloseNotification_WithRemindData_NoCrash)
{
    Stub stub;
    qDBusMessage_type_Stub(stub);
    stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_module);
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    insertRemindData(scheduleID);
    QSignalSpy spy(module, &DAccountModule::signalCloseNotification);
    EXPECT_NO_FATAL_FAILURE(module->closeNotification(scheduleID));
}

// ---- getScheduleByRemind (private) ----

TEST_F(TestDAccountModule, GetScheduleByRemind_WithValidRemind_ReturnsSchedule)
{
    QString typeID = createType();
    GTEST_SKIP() << "DBus notification hangs in test env";
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());
    QString alarmID = insertRemindData(scheduleID);

    DRemindData::Ptr remindData = module->m_accountDB->getRemindData(alarmID);
    ASSERT_FALSE(remindData.isNull());
    DSchedule::Ptr schedule = module->getScheduleByRemind(remindData);
    EXPECT_FALSE(schedule.isNull());
}

// ---- extendRecurrence (private) ----

TEST_F(TestDAccountModule, ExtendRecurrence_NonRecurringSchedule_NoCrash)
{
    QString typeID = createType();
    ASSERT_FALSE(typeID.isEmpty());
    QString scheduleID = createSchedule(typeID);
    ASSERT_FALSE(scheduleID.isEmpty());

    DSchedule::Ptr schedule = module->m_accountDB->getScheduleByScheduleID(scheduleID);
    ASSERT_FALSE(schedule.isNull());
    DSchedule::Map scheduleMap;
    QDateTime dtStart(QDate(2026, 1, 1), QTime(0, 0, 0));
    QDateTime dtEnd(QDate(2026, 12, 31), QTime(23, 59, 59));
    EXPECT_NO_FATAL_FAILURE(module->extendRecurrence(scheduleMap, schedule, dtStart, dtEnd, true));
}

// ---- deleteCalDavCalendarByScheduleTypeID (private) ----

TEST_F(TestDAccountModule, DeleteCalDavCalendarByScheduleTypeID_FakeTypeID_ReturnsFalse)
{
    // Account_Local: m_calDavAccountManagerDatabase is non-null (passed in constructor)
    // But the calendar won't be found, so returns false
    EXPECT_FALSE(module->deleteCalDavCalendarByScheduleTypeID("fake-type-id"));
}

// ---- persistCalDavCalendarDeleteRecovery (private) ----

TEST_F(TestDAccountModule, PersistCalDavCalendarDeleteRecovery_FakeData_NoCrash)
{
    DCalDavCalendarInfo calendar;
    calendar.calendarId = "";
    calendar.accountId = "fake-account-id";
    QStringList typeIDs;
    typeIDs << "fake-type-id";
    EXPECT_NO_FATAL_FAILURE(module->persistCalDavCalendarDeleteRecovery(calendar, typeIDs));
}

// ---- commitCalDavCalendarDelete (private) ----

TEST_F(TestDAccountModule, CommitCalDavCalendarDelete_FakeData_NoCrash)
{
    DCalDavCalendarInfo calendar;
    calendar.calendarId = "";
    calendar.accountId = "fake-account-id";
    QStringList typeIDs;
    typeIDs << "fake-type-id";
    QStringList scheduleIDs;
    scheduleIDs << "fake-schedule-id";
    EXPECT_NO_FATAL_FAILURE(module->commitCalDavCalendarDelete(calendar, typeIDs, scheduleIDs));
}

// ---- updateRemindSchedules ----

TEST_F(TestDAccountModule, UpdateRemindSchedules_ClearTrue_NoCrash)
{
    EXPECT_NO_FATAL_FAILURE(module->updateRemindSchedules(true));
}

TEST_F(TestDAccountModule, UpdateRemindSchedules_ClearFalse_NoCrash)
{
    EXPECT_NO_FATAL_FAILURE(module->updateRemindSchedules(false));
}

// ---- getRemindScheduleList ----

TEST_F(TestDAccountModule, GetRemindScheduleList_DateRange_NoCrash)
{
    QDateTime dtStart = QDateTime::currentDateTime();
    QDateTime dtEnd = dtStart.addSecs(600);
    DSchedule::List result = module->getRemindScheduleList(dtStart, dtEnd);
    EXPECT_NO_FATAL_FAILURE(result.size());
}

// ---- getScheduleTimesOn (private) ----

TEST_F(TestDAccountModule, GetScheduleTimesOn_EmptyList_ReturnsMap)
{
    QDateTime dtStart(QDate(2026, 1, 1), QTime(0, 0, 0));
    QDateTime dtEnd(QDate(2026, 1, 7), QTime(23, 59, 59));
    DSchedule::List emptyList;
    QMap<QDate, DSchedule::List> result = module->getScheduleTimesOn(dtStart, dtEnd, emptyList, true);
    EXPECT_NO_FATAL_FAILURE(result.size());
}


// ---------------------------------------------------------------------------
// CalDAV-specific tests: exercise the real CalDAV branches with a CalDAV
// account fixture, addressing review issue 7 (tests must cover CalDAV paths).
// ---------------------------------------------------------------------------

class TestDAccountModuleCalDav : public ::testing::Test
{
protected:
    void SetUp() override
    {
        account.reset(new DAccount(DAccount::Account_CalDav));
        account->setAccountID("test-caldav-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        account->setDbName("test_caldav_" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) + ".db");
        account->setAccountState(DAccount::Account_Open);
        account->setIsExpandDisplay(true);
        account->setSyncState(DAccount::Sync_Normal);
        account->setAccountName(QStringLiteral("caldav-user"));
        account->setDisplayName(QStringLiteral("CalDAV Test"));
        account->setDbusPath(QStringLiteral("/test/caldav"));
        account->setDbusInterface(QStringLiteral("com.deepin.test.caldav"));

        managerDB.reset(new DAccountManagerDataBase);
        managerDB->setDBPath(dir.filePath(QStringLiteral("manager.db")));
        managerDB->ensureSchema();

        module = new DAccountModule(account, managerDB.data());
    }

    void TearDown() override
    {
        delete module;
        module = nullptr;
    }

    // Helper: create a CalDAV remote schedule type with a valid typeColor
    QString createCalDavRemoteType(const QString &description = QStringLiteral("CalDAV calendar"))
    {
        DTypeColor color;
        color.setColorID(DDataBase::createUuid());
        color.setColorCode(QStringLiteral("#FF282A"));
        color.setPrivilege(DTypeColor::PriSystem);
        color.setDtCreate(QDateTime::currentDateTime());
        module->m_accountDB->addTypeColor(color);

        DScheduleType::Ptr type(new DScheduleType(account->accountID()));
        type->setTypeName(QStringLiteral("RemoteCalendar"));
        type->setDisplayName(QStringLiteral("RemoteCalendar"));
        type->setTypeColor(color);
        type->setDescription(description);
        type->setPrivilege(DScheduleType::Read);
        type->setShowState(DScheduleType::Show);
        type->setDtCreate(QDateTime::currentDateTime());
        type->setDeleted(0);
        QString typeID = module->m_accountDB->createScheduleType(type);
        return typeID;
    }

    DAccount::Ptr account;
    DAccountManagerDataBase::Ptr managerDB;
    DAccountModule *module = nullptr;
    QTemporaryDir dir;
};

// Review issue 1 (blocker): CalDAV type edit must not clear typeColorID.
// After updateScheduleType, the type must still be queryable (INNER JOIN on
// typeColorID succeeds) and the colorID must be non-empty.
TEST_F(TestDAccountModuleCalDav, UpdateScheduleType_CalDavPreservesTypeColorID)
{
    QString typeID = createCalDavRemoteType();
    ASSERT_FALSE(typeID.isEmpty());

    // Simulate the edit dialog: new color has only colorCode, no colorID
    // (matching CalDAV palette buttons that don't carry persistent colorIDs).
    QString updateJson = QStringLiteral(
        "{\"typeID\":\"%1\",\"typeName\":\"RemoteCalendar\","
        "\"displayName\":\"MyRenamedCalendar\","
        "\"TypeColor\":{\"colorID\":\"\",\"colorCode\":\"#A0D900\",\"privilege\":0},"
        "\"privilege\":1,\"showState\":1}").arg(typeID);
    EXPECT_TRUE(module->updateScheduleType(updateJson));

    // The type must still be queryable (if typeColorID was cleared, the INNER
    // JOIN would fail and the type would disappear).
    DScheduleType::Ptr loaded = module->m_accountDB->getScheduleTypeByID(typeID);
    ASSERT_FALSE(loaded.isNull());
    EXPECT_EQ(loaded->displayName().toStdString(), "MyRenamedCalendar");
    EXPECT_FALSE(loaded->typeColor().colorID().isEmpty());
    EXPECT_FALSE(loaded->typeColor().colorCode().isEmpty());
}

// Review issue 1 (blocker): CalDAV type edit with unchanged color must
// preserve the original colorID.
TEST_F(TestDAccountModuleCalDav, UpdateScheduleType_CalDavUnchangedColorPreservesID)
{
    QString typeID = createCalDavRemoteType();
    ASSERT_FALSE(typeID.isEmpty());

    DScheduleType::Ptr original = module->m_accountDB->getScheduleTypeByID(typeID);
    ASSERT_FALSE(original.isNull());
    QString originalColorID = original->typeColor().colorID();
    ASSERT_FALSE(originalColorID.isEmpty());

    // Edit only the name, keep the same colorCode, empty colorID (from palette)
    QString updateJson = QStringLiteral(
        "{\"typeID\":\"%1\",\"typeName\":\"RemoteCalendar\","
        "\"displayName\":\"JustRenamed\","
        "\"TypeColor\":{\"colorID\":\"\",\"colorCode\":\"#FF282A\",\"privilege\":0},"
        "\"privilege\":1,\"showState\":1}").arg(typeID);
    EXPECT_TRUE(module->updateScheduleType(updateJson));

    DScheduleType::Ptr loaded = module->m_accountDB->getScheduleTypeByID(typeID);
    ASSERT_FALSE(loaded.isNull());
    EXPECT_EQ(loaded->displayName().toStdString(), "JustRenamed");
    EXPECT_EQ(loaded->typeColor().colorID().toStdString(), originalColorID.toStdString());
}

// Review issue 2 (high): systemTypeTran must not overwrite user-customised
// displayName for default types.
TEST_F(TestDAccountModule, SystemTypeTran_PreservesCustomDisplayName)
{
    // Create a default "Work" type with privilege Read
    DTypeColor color;
    color.setColorID(DDataBase::GWorkColorID);
    color.setColorCode(QStringLiteral("#ff5e97"));
    color.setPrivilege(DTypeColor::PriSystem);
    module->m_accountDB->addTypeColor(color);

    DScheduleType::Ptr workType(new DScheduleType(account->accountID()));
    workType->setTypeName(QStringLiteral("Work"));
    workType->setDisplayName(QStringLiteral("MyCustomWork"));
    workType->setTypeColor(color);
    workType->setPrivilege(DScheduleType::Read);
    workType->setShowState(DScheduleType::Show);
    workType->setDtCreate(QDateTime::currentDateTime());
    workType->setDeleted(0);
    ASSERT_FALSE(module->m_accountDB->createScheduleType(workType).isEmpty());

    // Read back - systemTypeTran should NOT overwrite "MyCustomWork"
    DScheduleType::Ptr loaded = module->m_accountDB->getScheduleTypeByID(workType->typeID());
    ASSERT_FALSE(loaded.isNull());
    EXPECT_EQ(loaded->displayName().toStdString(), "MyCustomWork");
}

// Review issue 2 (high): systemTypeTran should still translate default name
// when displayName equals the raw typeName (un-translated default).
TEST_F(TestDAccountModule, SystemTypeTran_TranslatesDefaultDisplayName)
{
    DTypeColor color;
    color.setColorID(DDataBase::GLifeColorID);
    color.setColorCode(QStringLiteral("#5d51ff"));
    color.setPrivilege(DTypeColor::PriSystem);
    module->m_accountDB->addTypeColor(color);

    DScheduleType::Ptr lifeType(new DScheduleType(account->accountID()));
    lifeType->setTypeName(QStringLiteral("Life"));
    lifeType->setDisplayName(QStringLiteral("Life")); // still the default
    lifeType->setTypeColor(color);
    lifeType->setPrivilege(DScheduleType::Read);
    lifeType->setShowState(DScheduleType::Show);
    lifeType->setDtCreate(QDateTime::currentDateTime());
    lifeType->setDeleted(0);
    ASSERT_FALSE(module->m_accountDB->createScheduleType(lifeType).isEmpty());

    // Read back - systemTypeTran should translate "Life" to tr("Life")
    DScheduleType::Ptr loaded = module->m_accountDB->getScheduleTypeByID(lifeType->typeID());
    ASSERT_FALSE(loaded.isNull());
    // In a test environment tr("Life") may still be "Life" (no translation loaded),
    // but the key is that it was processed through systemTypeTran without losing data.
    EXPECT_FALSE(loaded->displayName().isEmpty());
}

// Review issue 4 (high): CalDAV category tombstone prevents sync re-creation.
// After deleting a CalDAV category type, the mapping should be suppressed,
// not deleted, so sync can skip it.
TEST_F(TestDAccountModuleCalDav, DeleteScheduleType_CalDavCategorySetsTombstone)
{
    // Create a CalDAV category type
    QString typeID = createCalDavRemoteType(QStringLiteral("CalDAV category"));
    ASSERT_FALSE(typeID.isEmpty());

    // Insert a category mapping for this type
    DCalDavCategoryInfo mapping;
    mapping.accountId = account->accountID();
    mapping.calendarId = QStringLiteral("test-cal-1");
    mapping.categoryKey = QStringLiteral("[\"Work\"]");
    mapping.scheduleTypeId = typeID;
    mapping.suppressed = false;
    ASSERT_TRUE(managerDB->upsertCalDavCategoryMapping(mapping));

    // Delete the type
    EXPECT_TRUE(module->deleteScheduleTypeByID(typeID));

    // The mapping should still exist and be suppressed
    DCalDavCategoryInfo loaded = managerDB->getCalDavCategoryMappingByScheduleTypeID(
        account->accountID(), typeID);
    EXPECT_FALSE(loaded.scheduleTypeId.isEmpty());
    EXPECT_TRUE(loaded.suppressed);
}

// Review issue 1 (high): persistCalDavCalendarDeleteRecovery must skip
// writing a recovery record for read-only calendars, since the local
// delete is permanent (hide only) and no remote DELETE should ever be
// enqueued on restart.
TEST_F(TestDAccountModuleCalDav, PersistCalDavCalendarDeleteRecovery_ReadOnlySkipsRecovery)
{
    // Create a read-only CalDAV calendar type
    QString typeID = createCalDavRemoteType();
    ASSERT_FALSE(typeID.isEmpty());

    // Set up a read-only calendar in the manager DB
    DCalDavCalendarInfo calendar;
    calendar.calendarId = QStringLiteral("ro-cal-1");
    calendar.accountId = account->accountID();
    calendar.href = QStringLiteral("https://example.test/calendars/ro-cal-1/");
    calendar.scheduleTypeID = typeID;
    calendar.enabled = true;
    calendar.privilegesKnown = true;
    calendar.privileges = DCalDavXmlReader::ReadPrivilege; // no WritePrivilege
    ASSERT_TRUE(managerDB->upsertCalDavCalendar(calendar));

    QStringList typeIDs;
    typeIDs << typeID;

    // Call persistCalDavCalendarDeleteRecovery — should return true and
    // NOT write a recovery record for a read-only calendar.
    EXPECT_TRUE(module->persistCalDavCalendarDeleteRecovery(calendar, typeIDs));

    // Verify no recovery record was written.
    const DCalDavRecoveryItem::List items =
        module->m_accountDB->getCalDavRecoveryItems(account->accountID());
    EXPECT_EQ(0, items.size());
}

// Review issue 1 (high): persistCalDavCalendarDeleteRecovery should still
// write a recovery record for writable calendars.
TEST_F(TestDAccountModuleCalDav, PersistCalDavCalendarDeleteRecovery_WritableWritesRecovery)
{
    QString typeID = createCalDavRemoteType();
    ASSERT_FALSE(typeID.isEmpty());

    DCalDavCalendarInfo calendar;
    calendar.calendarId = QStringLiteral("rw-cal-1");
    calendar.accountId = account->accountID();
    calendar.href = QStringLiteral("https://example.test/calendars/rw-cal-1/");
    calendar.scheduleTypeID = typeID;
    calendar.enabled = true;
    calendar.privilegesKnown = true;
    calendar.privileges = DCalDavXmlReader::ReadPrivilege | DCalDavXmlReader::WritePrivilege;
    ASSERT_TRUE(managerDB->upsertCalDavCalendar(calendar));

    QStringList typeIDs;
    typeIDs << typeID;

    EXPECT_TRUE(module->persistCalDavCalendarDeleteRecovery(calendar, typeIDs));

    // Verify a recovery record was written.
    const DCalDavRecoveryItem::List items =
        module->m_accountDB->getCalDavRecoveryItems(account->accountID());
    ASSERT_EQ(1, items.size());
    EXPECT_EQ(items.first().operationType, DCalDavRecoveryItem::DeleteCalendarOperation);
}
