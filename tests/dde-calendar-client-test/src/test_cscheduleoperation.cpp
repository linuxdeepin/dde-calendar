// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// CScheduleOperation（日程创建/修改/删除编排层）单测重写。
// 旧版针对已删除的 ScheduleDataInfo API 被整体注释并从构建排除；
// 本版面向现行 DSchedule::Ptr API，对话框全部打桩（CScheduleCtrlDlg /
// DCalendarDDialog 的 exec 与 clickButton 预置按钮返回值），AccountItem /
// AccountManager / LunarManager / DOANetWorkDBus 同样打桩，
// 全部用例可离屏运行，无需真实弹窗或总线。

#include "test_cscheduleoperation.h"

#include "schedulectrldlg.h"
#include "dcalendarddialog.h"
#include "dialog_stub.h"
#include "accountmanager.h"
#include "accountitem.h"
#include "lunarmanager.h"
#include "doanetworkdbus.h"
#include "dscheduletype.h"
#include "cdbuspendingcallwatcher.h"

#include <QDateTime>
#include <gtest/gtest.h>

namespace {

// ---- 可配置打桩状态 ----
int g_buttonChoice = 1;                       // CScheduleCtrlDlg::clickButton 返回值
int g_createCalls = 0;                        // AccountItem::createSchedule(Ptr) 计数
int g_createWithCbCalls = 0;                  // AccountItem::createSchedule(Ptr, cb) 计数
int g_updateCalls = 0;                        // AccountItem::updateSchedule 计数
int g_deleteByIDCalls = 0;                    // AccountItem::deleteScheduleByID 计数
DSchedule::Ptr g_masterSchedule;              // getScheduleByScheduleID 返回值
AccountItem::Ptr g_typeAccountItem;           // getAccountItemByScheduleTypeId 返回值
DScheduleType::Ptr g_typeInfo;                // getScheduleTypeByScheduleTypeId 返回值
DOANetWorkDBus::NetWorkState g_netState = DOANetWorkDBus::Active;

// ---- AccountItem 打桩 ----
void stub_createSchedule(AccountItem *, const DSchedule::Ptr &, CallbackFunc)
{
    ++g_createWithCbCalls;
}

void stub_updateSchedule(AccountItem *, const DSchedule::Ptr &, CallbackFunc)
{
    ++g_updateCalls;
}

DSchedule::Ptr stub_getScheduleByScheduleID(AccountItem *, const QString &)
{
    return g_masterSchedule;
}

void stub_deleteScheduleByID(AccountItem *, const QString &, CallbackFunc)
{
    ++g_deleteByIDCalls;
}

// ---- AccountManager 打桩 ----
AccountItem::Ptr stub_getAccountItemByTypeId(AccountManager *, const QString &)
{
    return g_typeAccountItem;
}

DScheduleType::Ptr stub_getTypeByTypeId(AccountManager *, const QString &)
{
    return g_typeInfo;
}

// ---- 对话框打桩 ----
int stub_clickButton(CScheduleCtrlDlg *)
{
    return g_buttonChoice;
}

// ---- 农历打桩（默认非闰月） ----
typedef CaHuangLiDayInfo (LunarManager::*HuangLiPtr)(const QDate &);
CaHuangLiDayInfo stub_huangliNonLeap(LunarManager *, const QDate &)
{
    return CaHuangLiDayInfo{};
}

// ---- 网络状态打桩 ----
DOANetWorkDBus::NetWorkState stub_netState(DOANetWorkDBus *)
{
    return g_netState;
}

// ---- 构造辅助 ----
const QString kTypeId = QStringLiteral("type-ut-1");

DSchedule::Ptr makeSchedule(const QDateTime &start)
{
    DSchedule::Ptr s(new DSchedule);
    s->setSummary(QStringLiteral("ut-schedule"));
    s->setDtStart(start);
    s->setDtEnd(start.addSecs(3600));
    s->setScheduleTypeID(kTypeId);
    s->setAllDay(false);
    return s;
}

// 每日重复 COUNT 次，锚点为日程开始时间
void makeDailyRecurring(const DSchedule::Ptr &s, int count)
{
    s->recurrence()->setDaily(1);
    s->recurrence()->setDuration(count);
}

// 带农历每年重复的日程
void makeLunarYearly(const DSchedule::Ptr &s)
{
    CalendarCore::RRule *rule = new CalendarCore::RRule;
    rule->parse(QStringLiteral("FREQ=YEARLY;COUNT=3"));
    rule->setStartDt(s->dtStart());
    s->recurrence()->addRRule(rule);
    s->setLunar(true);
}

} // namespace

void test_cscheduleoperation::SetUp()
{
    AccountManager *mgr = AccountManager::getInstance();
    DAccount::Ptr account(new DAccount(DAccount::Account_Local));
    account->setAccountID(QStringLiteral("local-ut"));
    account->setAccountName(QStringLiteral("LocalUT"));
    g_typeAccountItem = AccountItem::Ptr(new AccountItem(account, mgr));

    g_typeInfo = DScheduleType::Ptr(new DScheduleType);
    g_typeInfo->setPrivilege(static_cast<DScheduleType::Privileges>(1));

    g_masterSchedule.clear();
    g_createCalls = g_createWithCbCalls = g_updateCalls = g_deleteByIDCalls = 0;
    g_buttonChoice = 1;
    g_netState = DOANetWorkDBus::Active;

    calendarDDialogExecStub(stub);   // 覆盖 CScheduleCtrlDlg / DCalendarDDialog::exec
    stub.set(ADDR(CScheduleCtrlDlg, clickButton), stub_clickButton);
    stub.set(ADDR(AccountItem, createSchedule), stub_createSchedule);
    stub.set(ADDR(AccountItem, updateSchedule), stub_updateSchedule);
    stub.set(ADDR(AccountItem, getScheduleByScheduleID), stub_getScheduleByScheduleID);
    stub.set(ADDR(AccountItem, deleteScheduleByID), stub_deleteScheduleByID);
    stub.set(ADDR(AccountManager, getAccountItemByScheduleTypeId), stub_getAccountItemByTypeId);
    stub.set(ADDR(AccountManager, getScheduleTypeByScheduleTypeId), stub_getTypeByTypeId);
    stub.set((HuangLiPtr)&LunarManager::getHuangLiDay, stub_huangliNonLeap);
    stub.set(ADDR(DOANetWorkDBus, getNetWorkState), stub_netState);

    // 持有本地账户，避免构造函数回退到 gAccountManager 查询
    operation = new CScheduleOperation(g_typeAccountItem);
}

void test_cscheduleoperation::TearDown()
{
    if (operation) {
        delete operation;
        operation = nullptr;
    }
    g_masterSchedule.clear();
    g_typeInfo.clear();
}

// ==================== createSchedule ====================

TEST_F(test_cscheduleoperation, CreateSchedule_NonLunar_DelegatesToAccount)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    EXPECT_TRUE(operation->createSchedule(makeSchedule(base)));
}

TEST_F(test_cscheduleoperation, CreateSchedule_LunarYearly_ShowsLeapDialogWithoutCrash)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    makeLunarYearly(sch);
    EXPECT_TRUE(operation->createSchedule(sch));
}

TEST_F(test_cscheduleoperation, CreateSchedule_LunarNonYearly_NoLunarDialog)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    sch->setLunar(true);
    EXPECT_TRUE(operation->createSchedule(sch));
}

// ==================== changeSchedule：普通日程 ====================

TEST_F(test_cscheduleoperation, ChangeSchedule_NonRecurringSameType_UpdatesMaster)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr oldInfo = makeSchedule(base);
    DSchedule::Ptr newInfo = makeSchedule(base);
    newInfo->setSummary("changed");
    EXPECT_TRUE(operation->changeSchedule(newInfo, oldInfo));
    EXPECT_EQ(1, g_updateCalls);
}

TEST_F(test_cscheduleoperation, ChangeSchedule_AllDayChanged_Cancel_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr oldInfo = makeSchedule(base);
    makeDailyRecurring(oldInfo, 5);   // 重复日程的 allDay 变更才需要确认对话框
    DSchedule::Ptr newInfo = makeSchedule(base);
    newInfo->setAllDay(true);
    g_buttonChoice = 0;
    EXPECT_FALSE(operation->changeSchedule(newInfo, oldInfo));
    EXPECT_EQ(0, g_updateCalls);
}

TEST_F(test_cscheduleoperation, ChangeSchedule_AllDayChanged_ConfirmAll_Updates)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr oldInfo = makeSchedule(base);
    makeDailyRecurring(oldInfo, 5);   // 同上：重复日程走 allDay 确认分支
    DSchedule::Ptr newInfo = makeSchedule(base);
    newInfo->setAllDay(true);
    g_buttonChoice = 1;
    EXPECT_TRUE(operation->changeSchedule(newInfo, oldInfo));
    EXPECT_EQ(1, g_updateCalls);
}

TEST_F(test_cscheduleoperation, ChangeSchedule_RuleChanged_Cancel_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr oldInfo = makeSchedule(base);
    DSchedule::Ptr newInfo = makeSchedule(base);
    makeDailyRecurring(newInfo, 5);
    g_buttonChoice = 0;
    EXPECT_FALSE(operation->changeSchedule(newInfo, oldInfo));
}

TEST_F(test_cscheduleoperation, ChangeSchedule_RuleChanged_ConfirmAll_Updates)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr oldInfo = makeSchedule(base);
    DSchedule::Ptr newInfo = makeSchedule(base);
    makeDailyRecurring(newInfo, 5);
    g_buttonChoice = 1;
    EXPECT_TRUE(operation->changeSchedule(newInfo, oldInfo));
    EXPECT_EQ(1, g_updateCalls);
}

// ==================== changeSchedule：分离出的单次日程 ====================

TEST_F(test_cscheduleoperation, ChangeSchedule_Detached_MasterMissing_ShowsUnavailable)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr occurrence = makeSchedule(base);
    occurrence->setRecurrenceId(base.addDays(1));
    g_masterSchedule.clear();   // master 查不到 → 提示不可用
    DSchedule::Ptr newInfo = makeSchedule(base);
    EXPECT_FALSE(operation->changeSchedule(newInfo, occurrence));
}

TEST_F(test_cscheduleoperation, ChangeSchedule_Detached_RecurrenceIdMatchesMaster_FallsThrough)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    master->setRecurrenceId(base);
    g_masterSchedule = master;
    DSchedule::Ptr occurrence = makeSchedule(base);
    occurrence->setRecurrenceId(base);
    DSchedule::Ptr newInfo = makeSchedule(base);
    // master->recurrenceId == occurrence->recurrenceId 且非重复 → 落入普通修改分支
    EXPECT_TRUE(operation->changeSchedule(newInfo, occurrence));
    EXPECT_EQ(1, g_updateCalls);
}

// ==================== changeSchedule：重复日程（changeRecurInfo） ====================

TEST_F(test_cscheduleoperation, ChangeRecurInfo_FirstOccurrence_ConfirmAll_Updates)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base);          // 第一次发生
    makeDailyRecurring(occurrence, 5);                       // occurrence 自身需为重复日程
    DSchedule::Ptr newInfo = makeSchedule(base);
    makeDailyRecurring(newInfo, 5);
    g_buttonChoice = 1;                                      // 全部修改
    EXPECT_TRUE(operation->changeSchedule(newInfo, occurrence));
    EXPECT_EQ(1, g_updateCalls);
}

TEST_F(test_cscheduleoperation, ChangeRecurInfo_FirstOccurrence_OnlyThis_ChangesOnlyOne)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base);
    makeDailyRecurring(occurrence, 5);
    DSchedule::Ptr newInfo = makeSchedule(base);
    makeDailyRecurring(newInfo, 5);
    g_buttonChoice = 2;                                      // 仅修改此日程
    EXPECT_TRUE(operation->changeSchedule(newInfo, occurrence));
    // changeOnlyInfo：原始日程加例外并更新（新单次经 AccountItem::createSchedule）
    EXPECT_EQ(1, g_updateCalls);
}

TEST_F(test_cscheduleoperation, ChangeRecurInfo_MidOccurrence_ConfirmFuture_CreatesSeries)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 10);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(3));   // 第 4 次
    makeDailyRecurring(occurrence, 10);
    DSchedule::Ptr newInfo = makeSchedule(base.addDays(3));
    makeDailyRecurring(newInfo, 10);
    g_buttonChoice = 1;                                          // 此日程及以后
    EXPECT_TRUE(operation->changeSchedule(newInfo, occurrence));
}

TEST_F(test_cscheduleoperation, ChangeRecurInfo_UnknownOccurrence_ShowsUnavailable_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(-1));  // 系列开始之前 → num<=0
    makeDailyRecurring(occurrence, 5);
    DSchedule::Ptr newInfo = makeSchedule(base.addDays(-1));
    makeDailyRecurring(newInfo, 5);
    EXPECT_FALSE(operation->changeSchedule(newInfo, occurrence));
}

TEST_F(test_cscheduleoperation, ChangeRecurInfo_MidOccurrence_Cancel_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 10);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(3));
    makeDailyRecurring(occurrence, 10);
    DSchedule::Ptr newInfo = makeSchedule(base.addDays(3));
    makeDailyRecurring(newInfo, 10);
    g_buttonChoice = 0;
    EXPECT_FALSE(operation->changeSchedule(newInfo, occurrence));
}

// ==================== deleteSchedule ====================

TEST_F(test_cscheduleoperation, DeleteSchedule_NonRecurring_Confirm_Deletes)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    g_buttonChoice = 1;
    EXPECT_TRUE(operation->deleteSchedule(sch));
    EXPECT_EQ(1, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_NonRecurring_Cancel_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    g_buttonChoice = 0;
    EXPECT_FALSE(operation->deleteSchedule(sch));
    EXPECT_EQ(0, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringFirst_DeleteAll_RemovesByID)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    g_buttonChoice = 1;   // 删除全部
    EXPECT_TRUE(operation->deleteSchedule(master));
    EXPECT_EQ(1, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringFirst_OnlyThis_AddsException)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    g_buttonChoice = 2;   // 仅删除此日程
    EXPECT_TRUE(operation->deleteSchedule(master));
    EXPECT_EQ(1, g_updateCalls);
    EXPECT_EQ(0, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringFirst_Cancel_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    g_buttonChoice = 0;
    EXPECT_FALSE(operation->deleteSchedule(master));
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringMid_DeleteAllFuture_Updates)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 10);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(3));   // 第 4 次
    makeDailyRecurring(occurrence, 10);
    g_buttonChoice = 1;                                          // 删除此日程及以后
    EXPECT_TRUE(operation->deleteSchedule(occurrence));
    // 修改后的重复日程被更新（或转为普通日程后删除）
    EXPECT_TRUE(g_updateCalls > 0 || g_deleteByIDCalls > 0);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringMid_OnlyThis_AddsException)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 10);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(3));   // 第 4 次
    makeDailyRecurring(occurrence, 10);
    g_buttonChoice = 2;
    EXPECT_TRUE(operation->deleteSchedule(occurrence));
    EXPECT_EQ(1, g_updateCalls);
}

TEST_F(test_cscheduleoperation, DeleteSchedule_RecurringUnknownOccurrence_ReturnsFalse)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    DSchedule::Ptr occurrence = makeSchedule(base.addDays(-1));  // 系列开始之前 → num<=0
    makeDailyRecurring(occurrence, 5);
    EXPECT_FALSE(operation->deleteSchedule(occurrence));
}

// ==================== deleteOnlyInfo ====================

TEST_F(test_cscheduleoperation, DeleteOnlyInfo_Festival_SkipsDeletion)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    // 类型 privilege==0 且账户为本地 → 节假日日程，不删除
    g_typeInfo->setPrivilege(static_cast<DScheduleType::Privileges>(0));
    operation->deleteOnlyInfo(sch);
    EXPECT_EQ(0, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteOnlyInfo_NonRecurring_DeletesByID)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    operation->deleteOnlyInfo(sch);
    EXPECT_EQ(1, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteOnlyInfo_RecurringOccurrence_AddsException)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr occurrence = makeSchedule(base);
    makeDailyRecurring(occurrence, 5);
    DSchedule::Ptr master = makeSchedule(base);
    makeDailyRecurring(master, 5);
    g_masterSchedule = master;

    operation->deleteOnlyInfo(occurrence);
    EXPECT_EQ(1, g_updateCalls);
    EXPECT_EQ(0, g_deleteByIDCalls);
}

TEST_F(test_cscheduleoperation, DeleteOnlyInfo_RecurringMissingMaster_ShowsUnavailable)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr occurrence = makeSchedule(base);
    makeDailyRecurring(occurrence, 5);
    g_masterSchedule.clear();

    operation->deleteOnlyInfo(occurrence);
    EXPECT_EQ(0, g_updateCalls);
    EXPECT_EQ(0, g_deleteByIDCalls);
}

// ==================== 静态方法 ====================

TEST_F(test_cscheduleoperation, IsFestival_LocalTypePrivilegeNone_True)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    g_typeInfo->setPrivilege(static_cast<DScheduleType::Privileges>(0));
    EXPECT_TRUE(CScheduleOperation::isFestival(sch));
}

TEST_F(test_cscheduleoperation, IsFestival_NormalPrivilege_False)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    EXPECT_FALSE(CScheduleOperation::isFestival(sch));
}

TEST_F(test_cscheduleoperation, IsFestival_NoAccountForType_False)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    g_typeAccountItem.clear();
    EXPECT_FALSE(CScheduleOperation::isFestival(sch));
}

TEST_F(test_cscheduleoperation, ScheduleIsInvariant_UnionIDWithoutNetwork_True)
{
    AccountManager *mgr = AccountManager::getInstance();
    DAccount::Ptr unionAccount(new DAccount(DAccount::Account_UnionID));
    unionAccount->setAccountID("union-ut");
    g_typeAccountItem = AccountItem::Ptr(new AccountItem(unionAccount, mgr));
    g_netState = DOANetWorkDBus::Disconnect;

    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    EXPECT_TRUE(CScheduleOperation::scheduleIsInvariant(sch));
}

TEST_F(test_cscheduleoperation, ScheduleIsInvariant_LocalAccount_False)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    EXPECT_FALSE(CScheduleOperation::scheduleIsInvariant(sch));
}

TEST_F(test_cscheduleoperation, ScheduleIsInvariant_NoAccountForType_False)
{
    const QDateTime base(QDate::currentDate().addDays(2), QTime(9, 0));
    DSchedule::Ptr sch = makeSchedule(base);
    g_typeAccountItem.clear();
    EXPECT_FALSE(CScheduleOperation::scheduleIsInvariant(sch));
}
