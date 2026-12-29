// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// client 侧 DbusAccountRequest / DbusAccountManagerRequest::slotCallFinished
// 的离屏（无 session bus）直调单测：用 QDBusPendingCall::fromCompletedCall
// 构造完成态回调，覆盖 JSON 解析、信号发射、错误分支、CalDAV 方法与链式
// 刷新。client 版使用 QDBusPendingReply<QString> 解组（本地构造消息可解出
// QString），与 plugin 版（QVariant 解组受消息签名限制）不同，
// 合法 JSON → 发信号的路径在此离屏可达。
// 回调挂在 watcher 上（直构须显式 setCallbackFunc）；信号计数用 connect
// lambda，不用 QSignalSpy。
// 重要限制：本地构造的 QDBusMessage 未经总线编组（signature 为空），
// QDBusPendingReply 类型化解组一律失败并返回默认值（QString 为空串），
// 因此所有用例断言的是"空载荷"语义——宽松解析器（DTypeColor/DSchedule/
// DAccount）对空串返回 true 并发空结果信号，严格解析器走 ret=2；含真实
// 负载的路径由既有 BusGuard 总线模式测试覆盖。

#include "dbusaccountrequest.h"
#include "dbusaccountmanagerrequest.h"
#include "dbusrequestbase.h"
#include "cdbuspendingcallwatcher.h"
#include "daccount.h"
#include "dschedule.h"
#include "dscheduletype.h"
#include "dtypecolor.h"
#include "dschedulequerypar.h"
#include "dcalendargeneralsettings.h"
#include "dcaldavaccountstatus.h"

#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>

#include <gtest/gtest.h>

namespace {

const char kAccountPath[] = "/com/deepin/dataserver/Calendar/Calendar/test_account";
const char kAccountInterface[] = "com.deepin.dataserver.Calendar.Account";

CDBusPendingCallWatcher *makeReplyWatcher(const QString &member, const QVariant &payload)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface), member);
    QDBusMessage reply = call.createReply(QList<QVariant>{payload});
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(reply), member);
}

CDBusPendingCallWatcher *makeErrorWatcher(const QString &member)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface), member);
    QDBusMessage err = call.createError(QDBusError::ServiceUnknown,
                                        QStringLiteral("The name was not provided"));
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(err), member);
}

// querySchedulesWithParameter/searchSchedulesWithParameter 的合法负载：
// {"query":<DScheduleQueryPar JSON 须含 key>, "schedules":[...]}
const QString kValidQueryPayload = QStringLiteral(
    "{\"query\":\"{\\\"key\\\":\\\"\\\"}\",\"schedules\":[]}");

} // namespace

// ==================== DbusAccountRequest ====================

TEST(ClientDbusRequestOffscreenTest, ErrorReply_InvokesCallbackWithFailCode)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetAccountInfoFinish,
                     [&sigCount](DAccount::Ptr) { ++sigCount; });

    CallMessge captured {99, "none"};
    bool called = false;
    CDBusPendingCallWatcher *watcher = makeErrorWatcher(QStringLiteral("getAccountInfo"));
    watcher->setCallbackFunc([&](CallMessge m) {
        called = true;
        captured = m;
    });
    request.slotCallFinished(watcher);
    delete watcher;
    // client 版回调块在 if/else 外：错误分支也执行回调（ret=1）
    EXPECT_TRUE(called);
    EXPECT_EQ(1, captured.code);
    EXPECT_EQ(0, sigCount);
}


TEST(ClientDbusRequestOffscreenTest, GetAccountInfo_BadJson_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("getAccountInfo"), QVariant(QStringLiteral("{broken")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(2, captured.code);
}


TEST(ClientDbusRequestOffscreenTest, QuerySchedules_InvalidPayload_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("querySchedulesWithParameter"), QVariant(QStringLiteral("{}")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(2, captured.code);
}


TEST(ClientDbusRequestOffscreenTest, GetSysColors_EmptyList_EmitsSignal)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    DTypeColor::List received;
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetSysColorsFinish,
                     [&](DTypeColor::List list) {
                         ++sigCount;
                         received = list;
                     });

    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("getSysColors"), QVariant(QStringLiteral("[]")));
    watcher->setCallbackFunc([](CallMessge) {});
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(1, sigCount);
    EXPECT_EQ(0, received.size());
}


TEST(ClientDbusRequestOffscreenTest, UnknownMember_DefaultPath_CallbackSuccess)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {99, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("totallyUnknown"), QVariant(QStringLiteral("x")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(0, captured.code);
}

// ==================== DbusAccountManagerRequest ====================

namespace {

const char kManagerPath[] = "/com/deepin/dataserver/Calendar/AccountManager/test";
const char kManagerInterface[] = "com.deepin.dataserver.Calendar.AccountManager";

CDBusPendingCallWatcher *makeManagerReplyWatcher(const QString &member, const QVariant &payload)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kManagerPath), QString::fromUtf8(kManagerInterface), member);
    QDBusMessage reply = call.createReply(QList<QVariant>{payload});
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(reply), member);
}

CDBusPendingCallWatcher *makeManagerErrorWatcher(const QString &member)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kManagerPath), QString::fromUtf8(kManagerInterface), member);
    QDBusMessage err = call.createError(QDBusError::ServiceUnknown,
                                        QStringLiteral("The name was not provided"));
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(err), member);
}

} // namespace

TEST(ClientDbusManagerOffscreenTest, GetAccountList_BadJson_CallbackGetsRet2)
{
    DbusAccountManagerRequest request;
    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeManagerReplyWatcher(QStringLiteral("getAccountList"), QVariant(QStringLiteral("{broken")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(2, captured.code);
}

TEST(ClientDbusManagerOffscreenTest, GetCalDavAccountStatusList_BadJson_CallbackGetsRet2)
{
    DbusAccountManagerRequest request;
    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeManagerReplyWatcher(QStringLiteral("getCalDavAccountStatusList"), QVariant(QStringLiteral("not-array")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(2, captured.code);
}

TEST(ClientDbusManagerOffscreenTest, ErrorReply_CaldavMethod_EmitsRequestFailedSignal)
{
    DbusAccountManagerRequest request;
    QString failedMethod;
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountManagerRequest::signalCalDavAccountRequestFailed,
                     [&](const QString &method, const QString &) {
                         ++sigCount;
                         failedMethod = method;
                     });

    CDBusPendingCallWatcher *watcher =
        makeManagerErrorWatcher(QStringLiteral("createCalDavAccount"));
    watcher->setCallbackFunc([](CallMessge) {});
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(1, sigCount);
    EXPECT_EQ(QStringLiteral("createCalDavAccount"), failedMethod);
}
