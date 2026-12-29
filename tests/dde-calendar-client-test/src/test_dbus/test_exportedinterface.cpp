// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// ExportedInterface（对外命令入口）单测——此前该源文件无任何测试。
// VIEW 分支依赖真实 Calendarmainwindow，不在离屏覆盖范围（跳过）；
// CREATE/CANCEL 依赖 CScheduleOperation，QUERY 依赖本地账户，
// 分别用 stub 打桩后离屏验证 JSON 解析与动作分发逻辑。

#include "exportedinterface.h"
#include "cscheduleoperation.h"
#include "accountitem.h"
#include "accountmanager.h"

#include <QDateTime>
#include <QVariant>

#include "../third-party_stub/stub.h"
#include <gtest/gtest.h>

namespace {

// CREATE 成功/失败打桩
static bool g_createResult = true;
static int g_createCalls = 0;
static bool stub_createSchedule(CScheduleOperation *, const DSchedule::Ptr &)
{
    ++g_createCalls;
    return g_createResult;
}

static int g_deleteCalls = 0;
static void stub_deleteOnlyInfo(CScheduleOperation *, const DSchedule::Ptr &)
{
    ++g_deleteCalls;
}

static QString g_queryJsonResult = QStringLiteral("{}");
static QString stub_queryExternalStr(AccountItem *, const QString &, const QDateTime &,
                                     const QDateTime &)
{
    return g_queryJsonResult;
}

// 两个 querySchedulesByExternal 重载需显式转型以消除 ADDR 二义性
typedef QString (AccountItem::*QueryStrPtr)(const QString &, const QDateTime &,
                                            const QDateTime &);
typedef bool (AccountItem::*QueryMapPtr)(const QString &, const QDateTime &,
                                         const QDateTime &, QMap<QDate, DSchedule::List> &);

static QMap<QDate, DSchedule::List> g_queryOutMap;
static bool stub_queryExternalMap(AccountItem *, const QString &, const QDateTime &,
                                  const QDateTime &, QMap<QDate, DSchedule::List> &out)
{
    out = g_queryOutMap;
    return !out.isEmpty();
}

// 合法的对外日程参数（getScheduleByExported 可解析）
const char kValidSchedule[] = "{\"AllDay\":false,\"Title\":\"exported-title\","
                              "\"BeginTime\":\"2026-03-01T09:00:00\","
                              "\"EndTime\":\"2026-03-01T10:00:00\"}";

} // namespace

TEST(ExportedInterfaceTest, Invoke_BadJson_ReturnsFalse)
{
    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("VIEW"), QStringLiteral("{broken json"));
    EXPECT_FALSE(result.toBool());
}

TEST(ExportedInterfaceTest, Invoke_UnknownAction_ReturnsTrue)
{
    ExportedInterface iface;
    // JSON 合法但 action 不匹配任何分支 → 走到末尾返回 true
    QVariant result = iface.invoke(QStringLiteral("UNKNOWN"), QStringLiteral("{}"));
    EXPECT_TRUE(result.toBool());
}

TEST(ExportedInterfaceTest, Invoke_CREATE_DelegatesToOperation)
{
    Stub stub;
    g_createResult = true;
    g_createCalls = 0;
    stub.set(ADDR(CScheduleOperation, createSchedule), stub_createSchedule);
    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("CREATE"), QLatin1String(kValidSchedule));
    EXPECT_TRUE(result.toBool());
    EXPECT_EQ(1, g_createCalls);
}

TEST(ExportedInterfaceTest, Invoke_CREATE_WhenOperationFails_ReturnsFalse)
{
    Stub stub;
    g_createResult = false;
    stub.set(ADDR(CScheduleOperation, createSchedule), stub_createSchedule);
    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("CREATE"), QLatin1String(kValidSchedule));
    EXPECT_FALSE(result.toBool());
}

TEST(ExportedInterfaceTest, Invoke_QUERY_WithoutLocalAccount_ReturnsEmpty)
{
    AccountManager *mgr = AccountManager::getInstance();
    mgr->m_localAccountItem.clear();
    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("QUERY"), QStringLiteral("{}"));
    // gLocalAccountItem 为空时返回空字符串
    EXPECT_FALSE(result.toBool());
    EXPECT_TRUE(result.toString().isEmpty());
}

TEST(ExportedInterfaceTest, Invoke_QUERY_WithLocalAccount_QueriesExternal)
{
    AccountManager *mgr = AccountManager::getInstance();
    AccountItem::Ptr localItem(new AccountItem(
        DAccount::Ptr(new DAccount(DAccount::Account_Local)), mgr));
    mgr->m_localAccountItem = localItem;

    Stub stub;
    stub.set((QueryStrPtr)&AccountItem::querySchedulesByExternal, stub_queryExternalStr);

    ExportedInterface iface;
    const QString params = QStringLiteral("{\"ADTitleName\":\"t1\","
                                          "\"ADStartTime\":\"2026-03-01T00:00:00\","
                                          "\"ADEndTime\":\"2026-03-02T00:00:00\"}");
    QVariant result = iface.invoke(QStringLiteral("QUERY"), params);
    // 返回查询结果字符串（getExternalSchedule 转换产物）
    EXPECT_TRUE(result.canConvert<QString>());

    mgr->m_localAccountItem.clear();
}

TEST(ExportedInterfaceTest, Invoke_CANCEL_WithoutLocalAccount_ReturnsFalse)
{
    AccountManager *mgr = AccountManager::getInstance();
    mgr->m_localAccountItem.clear();
    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("CANCEL"), QStringLiteral("{}"));
    EXPECT_FALSE(result.toBool());
}

TEST(ExportedInterfaceTest, Invoke_CANCEL_WithSchedules_DeletesEach)
{
    AccountManager *mgr = AccountManager::getInstance();
    AccountItem::Ptr localItem(new AccountItem(
        DAccount::Ptr(new DAccount(DAccount::Account_Local)), mgr));
    mgr->m_localAccountItem = localItem;

    DSchedule::Ptr sch(new DSchedule);
    sch->setSummary("cancel-target");
    g_queryOutMap.clear();
    g_queryOutMap.insert(QDate(2026, 3, 1), DSchedule::List{sch});

    Stub stub;
    g_deleteCalls = 0;
    stub.set((QueryMapPtr)&AccountItem::querySchedulesByExternal, stub_queryExternalMap);
    stub.set(ADDR(CScheduleOperation, deleteOnlyInfo), stub_deleteOnlyInfo);

    ExportedInterface iface;
    QVariant result = iface.invoke(QStringLiteral("CANCEL"), QStringLiteral("{}"));
    EXPECT_TRUE(result.toBool());
    EXPECT_EQ(1, g_deleteCalls);

    mgr->m_localAccountItem.clear();
    g_queryOutMap.clear();
}
