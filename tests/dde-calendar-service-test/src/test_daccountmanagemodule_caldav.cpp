// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// DAccountManageModule 的 CalDAV 账户管理分支测试（既有
// test_daccountmanagemodule.cpp 覆盖设置类分支，本文件补齐
// create/update/validate/resolve/delete/register/config/notify 等
// CalDAV API 的离屏可达分支）。
//
// 环境封闭化与既有夹具一致：XDG_CONFIG_HOME 指向临时目录；
// DBus 通过桩拦截（isValid→true、registerObject 可控、异步调用
// 返回构造好的完成态应答）。同步状态机经 stateFor/cancelAccount
// 桩固定为 Idle，避免 registerCalDavAccount 触发真实网络发现。

#include "daccountmanagemodule.h"
#include "daccount.h"
#include "daccountmanagerdatabase.h"
#include "daccountdatabase.h"
#include "dcaldavprofile.h"
#include "dcaldavaccountstatus.h"
#include "dcaldavaccountinfo.h"
#include "dcaldavoutboxitem.h"
#include "dcaldavtransport.h"
#include "dcaldavprofile.h"
#include "dcaldavaccountstatus.h"
#include "dschedule.h"

#include <QDBusConnection>
#include <QNetworkInformation>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QJsonDocument>
#include <QTest>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "service_stub.h"
#include "syncfilemanage.h"
#include "dbusnotify.h"
#include "syncoperation.h"
#include "../third-party_stub/stub.h"

namespace {

QDBusMessage stub_callWithArgumentList_caldav(QDBus::CallMode mode,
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

typedef bool (QDBusConnection::*RegObjPtr)(const QString &, const QString &,
                                           QObject *, QDBusConnection::RegisterOptions);

// 注册一个可用的通知服务名并替换模块的 m_dbusNotify，
// 使 notifyCalDavScheduleSyncResult 的 isValid 检查通过；
// 无 session bus 环境（裸 CI）下自动跳过
#define ENSURE_NOTIFY_SERVICE()                                                  \
    do {                                                                         \
        QDBusConnection bus = QDBusConnection::sessionBus();                     \
        if (!bus.isConnected()                                                   \
            || !bus.registerService(QStringLiteral("org.deepin.dde.Notification1.ut"))) \
        {                                                                        \
            GTEST_SKIP() << "session bus unavailable for notification service";  \
        }                                                                        \
        module->m_dbusNotify = new DBusNotify(                                   \
            QStringLiteral("org.deepin.dde.Notification1.ut"),                   \
            QStringLiteral("/org/deepin/dde/Notification1"),                     \
            QStringLiteral("org.deepin.dde.Notification1.ut"), bus, module.get()); \
    } while (0)


bool stub_qdbus_abstract_isValid(void *)
{
    return true;
}

bool stub_qdbus_connection_registerObject_ok(void *, const QString &, const QString &,
                                             QObject *, QDBusConnection::RegisterOptions)
{
    return true;
}

bool stub_qdbus_connection_registerObject_fail(void *, const QString &, const QString &,
                                               QObject *, QDBusConnection::RegisterOptions)
{
    return false;
}

// createCalDavAccount 的合法参数（providerType/URL/用户名/凭据均通过校验）
const int kProviderQQMail = static_cast<int>(DCalDavProviderProfile::ProviderType::Provider_QQMail);

QString validServerUrl()
{
    return QStringLiteral("https://dav.qq.com");
}

} // namespace

class TestDAccountManageModuleCalDav : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 封闭化：模块的账户库/配置文件落在临时目录
        s_xdgDir.reset(new QTemporaryDir);
        if (s_xdgDir->isValid()) {
            qputenv("XDG_CONFIG_HOME", s_xdgDir->path().toUtf8());
            QDir().mkpath(getDBPath());
        }

        m_stub.set(ADDR(QDBusAbstractInterface, callWithArgumentList), stub_callWithArgumentList_caldav);
        // 注意两个挂死陷阱：
        // 1) 不要全局桩 QDBusAbstractInterface::isValid 为 true——模块构造期
        //    加载 QNetworkInformation 网络管理器后端，后端持有的接口对象会
        //    据此继续发起对 NM 的 DBus 查询，而在本环境应答永不完成
        //    （argumentAt 无限等待，挂死整个进程）；该桩仅在 notify 用例内
        //    临时启用（此时模块已构造完毕，无插件加载风险）。
        // 2) 不要桩 QDBusConnection::sessionBus——无效连接同样会让插件应答
        //    永不完成。模块自身的 DBus 方法调用由 callWithArgumentList 桩拦截。
        m_stub.set((RegObjPtr)&QDBusConnection::registerObject, stub_qdbus_connection_registerObject_ok);

        // 阻断 QNetworkInformation 网络管理器后端加载（双保险）：产品仅将
        // 后端用于网络可达性信号，加载失败对被测行为无影响
        m_stub.set((bool (*)())&QNetworkInformation::loadDefaultBackend,
                   +[]() { return false; });

        module.reset(new DAccountManageModule());
        module->m_timer.stop();
        module->m_calDavDailyTimer.stop();
        module->m_calDavRetryTimer.stop();
    }

    void TearDown() override
    {
        module.reset();
        qunsetenv("XDG_CONFIG_HOME");
        s_xdgDir.reset();
    }

    // 经产品路径创建 CalDAV 账户（registerObject 桩默认成功）
    QString createAccount(const QString &displayName = QString())
    {
        return module->createCalDavAccount(kProviderQQMail, validServerUrl(),
                                           QStringLiteral("cov@example.com"),
                                           QStringLiteral("secret-service:/caldav/ut_cred"), displayName);
    }

    // 同步状态机桩：Idle / Running
    void stubSyncStateIdle()
    {
        m_stub.set(ADDR(DCalDavSyncJobManager, stateFor),
                   +[](void *, const QString &) {
                       return DCalDavSyncStateMachine::Idle;
                   });
        m_stub.set(ADDR(DCalDavSyncJobManager, cancelAccount),
                   +[](void *, const QString &) {
                       return true;
                   });
    }

    void stubSyncStateRunning()
    {
        m_stub.set(ADDR(DCalDavSyncJobManager, stateFor),
                   +[](void *, const QString &) {
                       return DCalDavSyncStateMachine::Running;
                   });
    }

    std::unique_ptr<QTemporaryDir> s_xdgDir;
    std::unique_ptr<DAccountManageModule> module;
    Stub m_stub;
};

// ==================== createCalDavAccount ====================

TEST_F(TestDAccountManageModuleCalDav, Create_ParamInvalid_ReturnsEmpty)
{
    // providerType 超出枚举范围
    EXPECT_TRUE(module->createCalDavAccount(99, validServerUrl(),
                                            QStringLiteral("u"), QStringLiteral("c"),
                                            QString()).isEmpty());
    // URL 非法
    EXPECT_TRUE(module->createCalDavAccount(kProviderQQMail, QStringLiteral("not a url"),
                                            QStringLiteral("u"), QStringLiteral("c"),
                                            QString()).isEmpty());
    // 用户名空白
    EXPECT_TRUE(module->createCalDavAccount(kProviderQQMail, validServerUrl(),
                                            QStringLiteral("   "), QStringLiteral("c"),
                                            QString()).isEmpty());
    // 凭据引用格式非法（合法格式为 secret-service:/<段>）
    EXPECT_TRUE(module->createCalDavAccount(kProviderQQMail, validServerUrl(),
                                            QStringLiteral("u"), QStringLiteral("bad-ref"),
                                            QString()).isEmpty());
}

TEST_F(TestDAccountManageModuleCalDav, Create_Success_RegistersModuleAndAccount)
{
    stubSyncStateRunning();   // 阻断 registerCalDavAccount 的网络发现
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    // 已注册进模块表与账户列表
    EXPECT_EQ(module->getAccountList().count(QStringLiteral("cov@example.com")), 1);
    // CalDAV 配置可读
    EXPECT_FALSE(module->getCalDavAccountConfig(accountID).isEmpty());
}

TEST_F(TestDAccountManageModuleCalDav, Create_RegisterObjectFails_CleansUpAllRecords)
{
    // sessionBus.registerObject 失败 → 回滚：删除 CalDAV 信息与账户记录
    m_stub.set((RegObjPtr)&QDBusConnection::registerObject, stub_qdbus_connection_registerObject_fail);
    const QString accountID = createAccount();
    EXPECT_TRUE(accountID.isEmpty());
    EXPECT_TRUE(module->getAccountList().contains(QStringLiteral("cov@example.com")) == false);
}

TEST_F(TestDAccountManageModuleCalDav, Create_DuplicateUsername_SecondCreationStillSucceeds)
{
    stubSyncStateRunning();
    const QString id1 = createAccount();
    ASSERT_FALSE(id1.isEmpty());
    const QString id2 = createAccount();
    // 二次创建（同用户名不同随机 ID）仍成功
    EXPECT_FALSE(id2.isEmpty());
    EXPECT_NE(id1, id2);
}

// ==================== getCalDavAccountConfig ====================

TEST_F(TestDAccountManageModuleCalDav, GetCalDavAccountConfig_Unknown_ReturnsEmpty)
{
    EXPECT_TRUE(module->getCalDavAccountConfig(QStringLiteral("no-such-id")).isEmpty());
}

TEST_F(TestDAccountManageModuleCalDav, GetCalDavAccountConfig_Valid_ReturnsJsonWithFields)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    const QString config = module->getCalDavAccountConfig(accountID);
    EXPECT_FALSE(config.isEmpty());
    const QJsonObject obj = QJsonDocument::fromJson(config.toUtf8()).object();
    EXPECT_EQ(obj.value(QStringLiteral("accountID")).toString(), accountID);
    EXPECT_EQ(obj.value(QStringLiteral("username")).toString(), QStringLiteral("cov@example.com"));
    EXPECT_EQ(obj.value(QStringLiteral("serverUrl")).toString(), validServerUrl());
}

// ==================== updateCalDavAccount ====================

TEST_F(TestDAccountManageModuleCalDav, Update_ParamInvalid_ReturnsFalse)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    EXPECT_FALSE(module->updateCalDavAccount(accountID, 99, validServerUrl(),
                                             QStringLiteral("u"), QStringLiteral("c"),
                                             QString()));
    EXPECT_FALSE(module->updateCalDavAccount(QStringLiteral("no-such"), kProviderQQMail,
                                             validServerUrl(), QStringLiteral("u"), QStringLiteral("c"),
                                             QString()));
}

TEST_F(TestDAccountManageModuleCalDav, Update_ServerChanged_ReturnsFalse)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    // 更换服务器需要先移除账户再添加
    EXPECT_FALSE(module->updateCalDavAccount(accountID, kProviderQQMail,
                                             QStringLiteral("https://caldav.feishu.cn"),
                                             QStringLiteral("u"), QStringLiteral("c"),
                                             QString()));
}

TEST_F(TestDAccountManageModuleCalDav, Update_SameServer_UpdatesCredentialAndName)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    // create 阶段启动的异步 registrar 未完成会使 update 早退，测试前清理
    module->m_calDavRegistrars.remove(accountID);
    // 探针：直接读取 DB 中的 oldInfo 并验证
    DCalDavAccountInfo probeInfo;
    ASSERT_TRUE(module->m_accountManagerDB->getCalDavAccountInfo(accountID, probeInfo));
    RecordProperty("probeUser", probeInfo.username.toStdString());
    RecordProperty("probeCred", probeInfo.credentialRef.toStdString());
    EXPECT_EQ(DCalDavProviderProfile::normalizeServerUrl(probeInfo.serverUrl),
              DCalDavProviderProfile::normalizeServerUrl(validServerUrl()));
    // 细粒度探针：定位 upsert 拒绝的具体字段
    RecordProperty("p_acct", std::to_string(probeInfo.accountId.isEmpty()));
    RecordProperty("p_user", std::to_string(probeInfo.username.isEmpty()));
    RecordProperty("p_credEmpty", std::to_string(probeInfo.credentialRef.isEmpty()));
    RecordProperty("p_credValid", std::to_string(
                       DCalDavCredentialReference::isValid(probeInfo.credentialRef)));
    {
        QUrl u(probeInfo.serverUrl);
        RecordProperty("p_scheme", u.scheme().toStdString());
        RecordProperty("p_host", u.host().toStdString());
    }
    EXPECT_TRUE(module->updateCalDavAccount(accountID, kProviderQQMail, validServerUrl(),
                                            QStringLiteral("renamed@example.com"),
                                            QStringLiteral("secret-service:/caldav/ut_cred_2"),
                                            QStringLiteral("Renamed")));
    const QString config = module->getCalDavAccountConfig(accountID);
    const QJsonObject obj = QJsonDocument::fromJson(config.toUtf8()).object();
    EXPECT_EQ(obj.value(QStringLiteral("username")).toString(), QStringLiteral("renamed@example.com"));
}

// ==================== validateCalDavAccount ====================

TEST_F(TestDAccountManageModuleCalDav, Validate_ParamInvalid_FinishesWithOtherError)
{
    DAccountManageModule module2;
    QSignalSpy spy(&module2, &DAccountManageModule::calDavAccountValidationFinished);
    const QString requestID = module2.validateCalDavAccount(
        99, QStringLiteral("not a url"), QString(), QString());
    EXPECT_FALSE(requestID.isEmpty());
    // 参数校验失败经 QTimer::singleShot(0) 异步发出失败完成信号
    QTest::qWait(50);
    ASSERT_EQ(spy.count(), 1);
    EXPECT_FALSE(spy.takeFirst().at(1).toBool());
}

// ==================== notifyCalDavScheduleSyncResult ====================

TEST_F(TestDAccountManageModuleCalDav, NotifySyncResult_AccountKnown_DoesNotCrash)
{
    // isValid 桩只在 notify 用例内生效：QDBusAbstractInterface::isValid 全局
    // 返回 true 会令 QNetworkInformation 的 networkmanager 后端在初始化时
    // 进入 argumentAt 无限等待（模块构造期加载该后端 → 挂死整个进程）
    ENSURE_NOTIFY_SERVICE();
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    DCalDavTransport::Response okResponse;
    EXPECT_TRUE(module->notifyCalDavScheduleSyncResult(accountID, true,
                                                       DCalDavErrorCode::NoError, okResponse));
}

TEST_F(TestDAccountManageModuleCalDav, NotifySyncResult_NetworkError_ReturnsTrue)
{
    ENSURE_NOTIFY_SERVICE();
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    DCalDavTransport::Response netResponse;
    netResponse.error = DCalDavTransport::NetworkUnavailable;
    EXPECT_TRUE(module->notifyCalDavScheduleSyncResult(
        accountID, false, DCalDavErrorCode::NetworkUnavailable, netResponse));
}

TEST_F(TestDAccountManageModuleCalDav, NotifySyncResult_UnknownAccount_ReturnsTrue)
{
    ENSURE_NOTIFY_SERVICE();
    // 未知账户（displayName 为空）不发通知，但 isValid 通过后方法返回 true
    m_stub.set(ADDR(QDBusAbstractInterface, isValid), stub_qdbus_abstract_isValid);
    DCalDavTransport::Response response;
    EXPECT_TRUE(module->notifyCalDavScheduleSyncResult(
        QStringLiteral("unknown-id"), true, DCalDavErrorCode::NoError, response));
}

// ==================== resolveCalDavConflicts ====================

TEST_F(TestDAccountManageModuleCalDav, ResolveAll_UnknownAccount_ReturnsFalse)
{
    EXPECT_FALSE(module->resolveAllCalDavConflicts(QStringLiteral("no-such"), true));
}

TEST_F(TestDAccountManageModuleCalDav, ResolveAll_NoConflicts_ReturnsFalse)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    EXPECT_FALSE(module->resolveAllCalDavConflicts(accountID, true));
}

TEST_F(TestDAccountManageModuleCalDav, ResolveSingle_EmptyLocalID_ReturnsFalse)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    EXPECT_FALSE(module->resolveCalDavConflict(accountID, QString(), true));
}

TEST_F(TestDAccountManageModuleCalDav, ResolveSingle_UnknownLocalID_ReturnsFalse)
{
    stubSyncStateRunning();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    EXPECT_FALSE(module->resolveCalDavConflict(accountID, QStringLiteral("no-such-local"), true));
}

// ==================== deleteCalDavAccount ====================

TEST_F(TestDAccountManageModuleCalDav, Delete_UnknownAccount_ReturnsFalse)
{
    EXPECT_FALSE(module->deleteCalDavAccount(QStringLiteral("no-such")));
}

TEST_F(TestDAccountManageModuleCalDav, Delete_WithLocalData_RemovesAccountCompletely)
{
    stubSyncStateIdle();   // cancelAccount→true 使删除流程继续
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    ASSERT_TRUE(module->getCalDavAccountConfig(accountID).isEmpty() == false);
    EXPECT_TRUE(module->deleteCalDavAccountWithLocalDataOption(accountID, true));
    // 删除后配置与列表均清空
    EXPECT_TRUE(module->getCalDavAccountConfig(accountID).isEmpty());
    EXPECT_EQ(module->getAccountList().count(QStringLiteral("cov@example.com")), 0);
}

// ==================== registerCalDavAccount（缺配置分支） ====================

TEST_F(TestDAccountManageModuleCalDav, Register_MissingAccountInfo_MarksFailed)
{
    stubSyncStateIdle();
    const QString accountID = createAccount();
    ASSERT_FALSE(accountID.isEmpty());
    // 移除 CalDAV 配置行，制造"模块在表中但配置缺失"的分支
    module->m_accountManagerDB->deleteCalDavAccountInfo(accountID);
    // 清理 create 阶段遗留的异步 registrar 与 early-sync 标记，
    // 否则 registerCalDavAccount 走 hasRegistrar 早退分支不发光
    module->m_calDavRegistrars.remove(accountID);
    module->m_calDavEarlySyncStatusAccounts.remove(accountID);
    QSignalSpy spy(module.get(), &DAccountManageModule::calDavAccountStatusChanged);
    DAccount::Ptr account = module->m_accountList.at(0);
    module->registerCalDavAccount(account);
    EXPECT_GE(spy.count(), 1);
}

// ==================== UnionID 账户辅助分支 ====================

TEST_F(TestDAccountManageModuleCalDav, AddUIdAccount_AppendsToList)
{
    DAccount::Ptr uidAccount(new DAccount(DAccount::Account_UnionID));
    uidAccount->setAccountID(QStringLiteral("ut-uid-1"));
    uidAccount->setAccountName(QStringLiteral("utuid"));
    uidAccount->setDisplayName(QStringLiteral("UT UID"));
    uidAccount->setDbName(QStringLiteral("ut_uid_1.db"));
    module->addUIdAccount(uidAccount);
    EXPECT_EQ(module->getAccountList().count(QStringLiteral("utuid")), 1);
}

TEST_F(TestDAccountManageModuleCalDav, UpdateUIdAccount_WithStubbedSyncOperation_NoCrash)
{
    // setUidSwitchStatus 经 m_syncFileManage->getSyncoperation() 读控制中心开关，
    // 桩定返回默认结构
    DAccount::Ptr uidAccount(new DAccount(DAccount::Account_UnionID));
    uidAccount->setAccountID(QStringLiteral("ut-uid-2"));
    uidAccount->setAccountName(QStringLiteral("utuid2"));
    uidAccount->setDbName(QStringLiteral("ut_uid_2.db"));
    module->addUIdAccount(uidAccount);

    m_stub.set(ADDR(SyncFileManage, getSyncoperation),
               +[](void *) -> Syncoperation * {
                   static Syncoperation op;
                   return &op;
               });

    DAccount::Ptr newInfo(new DAccount(DAccount::Account_UnionID));
    newInfo->setAvatar(QStringLiteral("avatar.png"));
    newInfo->setDisplayName(QStringLiteral("NewName"));
    EXPECT_NO_FATAL_FAILURE(module->updateUIdAccount(uidAccount, newInfo));
}

TEST_F(TestDAccountManageModuleCalDav, SlotUidLoginStatueChange_UniqueStatuses_NoCrash)
{
    // 方法内部用 static 历史列表去重；使用独立状态值避免用例间干扰
    EXPECT_NO_FATAL_FAILURE(module->slotUidLoginStatueChange(71));
    EXPECT_NO_FATAL_FAILURE(module->slotUidLoginStatueChange(72));
}
