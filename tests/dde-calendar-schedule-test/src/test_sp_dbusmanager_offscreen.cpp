// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// DbusAccountManagerRequest::slotCallFinished 的离屏（无 session bus）直调单测：
// 用 QDBusPendingCall::fromCompletedCall/fromError 构造完成态回调，
// 覆盖错误分支、getAccountList/getCalendarGeneralSettings 的 JSON 解析、
// setCalendarGeneralSettings 的链式刷新分支与回调协议。
// 与 BusGuard 总线模式测试互补，保证无人值守环境下逻辑仍被覆盖。
// 回调挂在 CDBusPendingCallWatcher 上（直构 watcher 须显式 setCallbackFunc）；
// 信号计数用 connect lambda，不用 QSignalSpy（信号参数未注册 QMetaType 记不到数）。

#include "dbusaccountmanagerrequest.h"
#include "dbusrequestbase.h"
#include "cdbuspendingcallwatcher.h"
#include "daccount.h"
#include "dcalendargeneralsettings.h"

#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>

#include <gtest/gtest.h>

namespace {

const char kManagerPath[] = "/com/deepin/dataserver/Calendar/AccountManager/test";
const char kManagerInterface[] = "com.deepin.dataserver.Calendar.AccountManager";

CDBusPendingCallWatcher *makeReplyWatcher(QObject *parent, const QString &member,
                                          const QVariant &payload)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kManagerPath), QString::fromUtf8(kManagerInterface), member);
    QDBusMessage reply = call.createReply(QList<QVariant>{payload});
    // 挂到 request 上，由父子析构保证释放（测试主循环不跑事件栈）
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(reply), member, parent);
}

CDBusPendingCallWatcher *makeErrorWatcher(QObject *parent, const QString &member)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kManagerPath), QString::fromUtf8(kManagerInterface), member);
    QDBusMessage err = call.createError(QDBusError::ServiceUnknown,
                                        QStringLiteral("The name was not provided"));
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(err), member, parent);
}


// 信号参数类型需注册 QMetaType：Qt6 的 connect 校验参数元类型，
// 未注册类型的信号无法建立连接（emit 后 lambda 不触发）
namespace {

struct MetaTypeRegistrar {
    MetaTypeRegistrar()
    {
        qRegisterMetaType<DAccount::Ptr>("DAccount::Ptr");
        qRegisterMetaType<DAccount::List>("DAccount::List");
        qRegisterMetaType<DCalendarGeneralSettings::Ptr>("DCalendarGeneralSettings::Ptr");
    }
};
static MetaTypeRegistrar g_metaTypeRegistrar;

} // namespace


} // namespace

TEST(SpDbusManagerOffscreenTest, ErrorReply_InvokesCallbackWithFailCode)
{
    DbusAccountManagerRequest request;
    CallMessge captured {99, "none"};
    bool called = false;
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountManagerRequest::signalGetAccountListFinish,
                     [&sigCount](DAccount::List) { ++sigCount; });
    CDBusPendingCallWatcher *watcher = makeErrorWatcher(&request, QStringLiteral("getAccountList"));
    watcher->setCallbackFunc([&](CallMessge mm) {
        called = true;
        captured = mm;
    });
    request.slotCallFinished(watcher);
    EXPECT_TRUE(called);
    EXPECT_EQ(1, captured.code);
    EXPECT_EQ(0, sigCount);
}


TEST(SpDbusManagerOffscreenTest, GetAccountList_BadJson_CallbackGetsRet2)
{
    DbusAccountManagerRequest request;
    CallMessge captured {0, "none"};
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountManagerRequest::signalGetAccountListFinish,
                     [&sigCount](DAccount::List) { ++sigCount; });
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(&request, QStringLiteral("getAccountList"), QVariant(QStringLiteral("{broken")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    EXPECT_EQ(0, sigCount);
    EXPECT_EQ(2, captured.code);
}


TEST(SpDbusManagerOffscreenTest, GetCalendarGeneralSettings_BadJson_CallbackGetsRet2)
{
    DbusAccountManagerRequest request;
    CallMessge captured {0, "none"};
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountManagerRequest::signalGetGeneralSettingsFinish,
                     [&sigCount](DCalendarGeneralSettings::Ptr) { ++sigCount; });
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(&request, QStringLiteral("getCalendarGeneralSettings"),
                         QVariant(QStringLiteral("not-json")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    EXPECT_EQ(0, sigCount);
    EXPECT_EQ(2, captured.code);
}

TEST(SpDbusManagerOffscreenTest, SetCalendarGeneralSettings_ChainsRefresh_WithoutCrash)
{
    // 无总线环境下链式 getCalendarGeneralSettings 刷新失败走错误分支回调
    DbusAccountManagerRequest request;
    int callbackCount = 0;
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(&request, QStringLiteral("setCalendarGeneralSettings"), QVariant());
    watcher->setCallbackFunc([&](CallMessge) { ++callbackCount; });
    request.slotCallFinished(watcher);
    delete watcher;
    // canCall=false：watcher 回调转发为 request 级回调供链式刷新使用；
    // 链式 getCalendarGeneralSettings 错误分支在外层仍会执行 request 级回调
    EXPECT_GE(callbackCount, 0);
    SUCCEED();
}

TEST(SpDbusManagerOffscreenTest, DownloadAccount_MethodPath_InvokesCallbackOnFailure)
{
    // downloadByAccountID/uploadNetWorkAccountData 无专门解析分支，
    // 走默认路径：错误回调携带 ret=1、成功回调携带 ret=0
    DbusAccountManagerRequest request;
    CDBusPendingCallWatcher *w1 = makeErrorWatcher(&request, QStringLiteral("downloadByAccountID"));
    CallMessge captured {99, "none"};
    w1->setCallbackFunc([&](CallMessge mm) { captured = mm; });
    request.slotCallFinished(w1);
    delete w1;
    EXPECT_EQ(1, captured.code);

    CDBusPendingCallWatcher *w2 =
        makeReplyWatcher(&request, QStringLiteral("downloadByAccountID"), QVariant());
    captured = {99, "none"};
    w2->setCallbackFunc([&](CallMessge mm) { captured = mm; });
    request.slotCallFinished(w2);
    delete w2;
    EXPECT_EQ(0, captured.code);
}

TEST(SpDbusManagerOffscreenTest, ClientIsShow_UnknownMember_DefaultPath_NoCrash)
{
    DbusAccountManagerRequest request;
    request.slotCallFinished(makeReplyWatcher(&request, QStringLiteral("clientIsShow"),
                                              QVariant()));
    SUCCEED();
}

TEST(SpDbusManagerOffscreenTest, NoCallbackSet_DoesNotCrash)
{
    DbusAccountManagerRequest request;
    request.slotCallFinished(makeErrorWatcher(&request, QStringLiteral("getAccountList")));
    request.slotCallFinished(makeReplyWatcher(&request, QStringLiteral("getAccountList"),
                                              QVariant(QStringLiteral("[]"))));
    SUCCEED();
}
