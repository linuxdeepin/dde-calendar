// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// DbusAccountRequest::slotCallFinished 的离屏（无 session bus）直调单测：
// 用 QDBusPendingCall::fromCompletedCall/fromError 构造已完成的回调消息，
// 直接驱动 JSON 解析、信号发射与错误分支，不依赖任何总线服务。
// 与 test_sp_dbusaccountrequest.cpp（BusGuard 总线模式）互补，
// 保证无人值守服务器环境下该类逻辑仍被覆盖。
//
// 两点实现细节（与 asyncCall 真实路径对齐）：
// 1) 回调挂在 CDBusPendingCallWatcher 上（watcher->setCallbackFunc），
//    直构 watcher 必须显式设置，否则 slotCallFinished 内 getCallbackFunc()
//    为空、回调分支不可达；
// 2) 信号计数用 QObject::connect 的 lambda（直连、同步），不用 QSignalSpy
//    ——部分信号参数类型未注册 QMetaType，QSignalSpy 记不到数；
// 3) account 版错误分支不执行回调（回调块在成功分支内），manager 版错误
//    也执行回调（回调块在外层）——两类的回调语义不同，断言按各自行为；
// 4) 严格解析方法的"合法 JSON→发信号"路径不在此覆盖：本地构造的
//    QDBusMessage 未经总线编组（signature 为空），QDBusPendingReply 解组
//    得到空串，严格解析器必走 ret=2——这些路径由 BusGuard 总线模式测试
//    在有总线环境覆盖；此处覆盖错误/坏 JSON/链式/宽松解析（DTypeColor、
//    DSchedule）等离屏可达路径。

#include "dbusaccountrequest.h"
#include "dbusrequestbase.h"
#include "cdbuspendingcallwatcher.h"

#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>

#include <gtest/gtest.h>

namespace {

const char kAccountPath[] = "/com/deepin/dataserver/Calendar/Calendar/test_account";
const char kAccountInterface[] = "com.deepin.dataserver.Calendar.Account";

// 构造带单个 QVariant 返回值的成功回调
CDBusPendingCallWatcher *makeReplyWatcher(const QString &member, const QVariant &payload)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("com.deepin.dataserver.Calendar"),
        QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface), member);
    QDBusMessage reply = call.createReply(QList<QVariant>{payload});
    return new CDBusPendingCallWatcher(QDBusPendingCall::fromCompletedCall(reply), member);
}

// 构造错误回调（无总线时 asyncCall 失败的真实形态）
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
// fromListString 要求 query 为字符串（能解析出 DScheduleQueryPar，须含 key 字段）、
// schedules 为数组
const QString kValidQueryPayload = QStringLiteral(
    "{\"query\":\"{\\\"key\\\":\\\"\\\"}\",\"schedules\":[]}");


// 信号参数类型需注册 QMetaType：Qt6 的 connect 校验参数元类型，
// 未注册类型的信号无法建立连接（emit 后 lambda 不触发）
namespace {

struct MetaTypeRegistrar {
    MetaTypeRegistrar()
    {
        qRegisterMetaType<DAccount::Ptr>("DAccount::Ptr");
        qRegisterMetaType<DAccount::List>("DAccount::List");
        qRegisterMetaType<DScheduleType::List>("DScheduleType::List");
        qRegisterMetaType<QMap<QDate, DSchedule::List>>("QMap<QDate, DSchedule::List>");
        qRegisterMetaType<DSchedule::Ptr>("DSchedule::Ptr");
        qRegisterMetaType<DTypeColor::List>("DTypeColor::List");
    }
};
static MetaTypeRegistrar g_metaTypeRegistrar;


} // namespace



TEST(SpDbusRequestOffscreenTest, ErrorReply_DoesNotInvokeCallback)
{
    // 产品行为：account 版 slotCallFinished 的错误分支仅记录日志，
    // 不执行 watcher 回调（回调块位于成功分支内）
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
    EXPECT_FALSE(called);
    EXPECT_EQ(0, sigCount);
}


TEST(SpDbusRequestOffscreenTest, GetAccountInfo_BadJson_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetAccountInfoFinish,
                     [&sigCount](DAccount::Ptr) { ++sigCount; });

    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("getAccountInfo"), QVariant(QStringLiteral("{broken")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(0, sigCount);
    EXPECT_EQ(2, captured.code);
}


TEST(SpDbusRequestOffscreenTest, GetScheduleTypeList_BadJson_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetScheduleTypeListFinish,
                     [&sigCount](DScheduleType::List) { ++sigCount; });

    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("getScheduleTypeList"), QVariant(QStringLiteral("{broken")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(0, sigCount);
    EXPECT_EQ(2, captured.code);
}


TEST(SpDbusRequestOffscreenTest, QuerySchedules_InvalidPayload_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetScheduleListFinish,
                     [&sigCount](QMap<QDate, DSchedule::List>) { ++sigCount; });

    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("querySchedulesWithParameter"), QVariant(QStringLiteral("{}")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(0, sigCount);
    EXPECT_EQ(2, captured.code);
}


TEST(SpDbusRequestOffscreenTest, SearchSchedules_InvalidPayload_CallbackGetsRet2)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {0, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("searchSchedulesWithParameter"), QVariant(QStringLiteral("[]")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(2, captured.code);
}

TEST(SpDbusRequestOffscreenTest, GetSysColors_EmptyList_EmitsSignal)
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

TEST(SpDbusRequestOffscreenTest, GetScheduleByID_EmitsSignalWithSchedule)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    int sigCount = 0;
    QObject::connect(&request, &DbusAccountRequest::signalGetScheduleFinish,
                     [&sigCount](DSchedule::Ptr) { ++sigCount; });

    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("getScheduleByID"), QVariant(QStringLiteral("{}")));
    watcher->setCallbackFunc([](CallMessge) {});
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(1, sigCount);
}

TEST(SpDbusRequestOffscreenTest, CreateScheduleType_ChainsTypeListRefresh_ViaRequestCallback)
{
    // createScheduleType 分支：canCall=false，watcher 回调被转发为 request 级
    // 回调供链式 getScheduleTypeList 使用；无总线时刷新走错误分支，
    // 而错误分支不执行回调 → 转发的原回调不会被调用
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {99, "none"};
    bool called = false;
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("createScheduleType"), QVariant(QStringLiteral("type-id")));
    watcher->setCallbackFunc([&](CallMessge m) {
        called = true;
        captured = m;
    });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_FALSE(called);
}

TEST(SpDbusRequestOffscreenTest, CreateSchedule_ChainsQueryRefresh_CallbackInvoked)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    bool called = false;
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("createSchedule"), QVariant(QStringLiteral("new-id")));
    watcher->setCallbackFunc([&](CallMessge) { called = true; });
    request.slotCallFinished(watcher);
    delete watcher;
    // canCall 保持 true：先直接回调 {0, "new-id"}，链式查询失败后再回调一次
    EXPECT_TRUE(called);
}

TEST(SpDbusRequestOffscreenTest, DeleteSchedule_ChainsQueryRefresh_CallbackInvoked)
{
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {99, "none"};
    bool called = false;
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("deleteScheduleByScheduleID"), QVariant());
    watcher->setCallbackFunc([&](CallMessge m) {
        called = true;
        captured = m;
    });
    request.slotCallFinished(watcher);
    delete watcher;
    // canCall=false：链式查询错误分支不执行回调
    EXPECT_FALSE(called);
}

TEST(SpDbusRequestOffscreenTest, UnknownMethod_DefaultPath_InvokesCallbackWithSuccess)
{
    // 未知方法名走默认路径：ret=0、canCall=true、回调携带 ret=0
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CallMessge captured {99, "none"};
    CDBusPendingCallWatcher *watcher =
        makeReplyWatcher(QStringLiteral("totallyUnknownMethod"), QVariant(QStringLiteral("x")));
    watcher->setCallbackFunc([&](CallMessge m) { captured = m; });
    request.slotCallFinished(watcher);
    delete watcher;
    EXPECT_EQ(0, captured.code);
}

TEST(SpDbusRequestOffscreenTest, NoCallbackSet_SuccessPath_DoesNotCrash)
{
    // 未设置 watcher 回调时成功/失败路径均不应崩溃（getCallbackFunc() 判空）
    DbusAccountRequest request(QString::fromUtf8(kAccountPath), QString::fromUtf8(kAccountInterface));
    CDBusPendingCallWatcher *w1 =
        makeReplyWatcher(QStringLiteral("getSysColors"), QVariant(QStringLiteral("[]")));
    request.slotCallFinished(w1);
    delete w1;
    CDBusPendingCallWatcher *w2 = makeErrorWatcher(QStringLiteral("getSysColors"));
    request.slotCallFinished(w2);
    delete w2;
    SUCCEED();
}

} // namespace
