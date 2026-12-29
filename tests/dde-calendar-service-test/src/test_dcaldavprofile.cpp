// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// DCalDavProviderProfile（纯静态/内联值类）单测：
// providerName/accountDisplayName、normalizeServerUrl 的各类校验分支、
// isQQMailAggregateCalendar 路径匹配、providerTypeForServerUrl 主机识别、
// forProvider 预置档案。纯 QUrl/QString 逻辑，离屏安全。

#include "dcaldavprofile.h"

#include <gtest/gtest.h>

using PT = DCalDavProviderProfile::ProviderType;

TEST(DCalDavProfileTest, DefaultCtor_IsEditableOtherProfile)
{
    DCalDavProviderProfile profile;
    EXPECT_EQ(PT::Provider_Other, profile.providerType);
    EXPECT_TRUE(profile.serverUrlEditable);
    EXPECT_TRUE(profile.requiresUsername);
    EXPECT_TRUE(profile.requiresPassword);
    EXPECT_TRUE(profile.supportsWrite);
    EXPECT_TRUE(profile.displayName.isEmpty());
}

TEST(DCalDavProfileTest, ProviderName_CoversAllTypes)
{
    // 离屏环境下 QCoreApplication::translate 返回源文本本身
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_DingTalk).isEmpty());
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_WeCom).isEmpty());
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_TencentMeeting).isEmpty());
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_QQMail).isEmpty());
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_Feishu).isEmpty());
    EXPECT_FALSE(DCalDavProviderProfile::providerName(PT::Provider_Other).isEmpty());
    // 未知枚举值走 default 分支，与 Other 一致
    EXPECT_EQ(DCalDavProviderProfile::providerName(PT::Provider_Other),
              DCalDavProviderProfile::providerName(static_cast<PT>(99)));
}

TEST(DCalDavProfileTest, AccountDisplayName_EmptyNameReturnsEmpty)
{
    EXPECT_TRUE(DCalDavProviderProfile::accountDisplayName(PT::Provider_QQMail, QString()).isEmpty());
}

TEST(DCalDavProfileTest, AccountDisplayName_PrefixesProvider)
{
    const QString name = DCalDavProviderProfile::accountDisplayName(PT::Provider_QQMail,
                                                                    QStringLiteral("alice"));
    EXPECT_FALSE(name.isEmpty());
    EXPECT_TRUE(name.contains(QStringLiteral("alice")));
    EXPECT_TRUE(name.contains(QStringLiteral("-")));
    // 与 Other 前缀不同（providerName 可区分）
    const QString other = DCalDavProviderProfile::accountDisplayName(PT::Provider_Other,
                                                                     QStringLiteral("alice"));
    EXPECT_NE(name, other);
}

TEST(DCalDavProfileTest, NormalizeServerUrl_EmptyAndWhitespace_ReturnInvalid)
{
    EXPECT_FALSE(DCalDavProviderProfile::normalizeServerUrl(QString()).isValid());
    EXPECT_FALSE(DCalDavProviderProfile::normalizeServerUrl(QStringLiteral("   ")).isValid());
}

TEST(DCalDavProfileTest, NormalizeServerUrl_AddsHttpsScheme)
{
    const QUrl url = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("  dav.qq.com  "));
    ASSERT_TRUE(url.isValid());
    EXPECT_EQ(QStringLiteral("https"), url.scheme());
    EXPECT_EQ(QStringLiteral("dav.qq.com"), url.host());
}

TEST(DCalDavProfileTest, NormalizeServerUrl_KeepsExistingScheme)
{
    const QUrl url = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("HTTPS://cal.meeting.tencent.com/caldav/"));
    ASSERT_TRUE(url.isValid());
    EXPECT_EQ(QStringLiteral("https"), url.scheme());
    EXPECT_EQ(QStringLiteral("cal.meeting.tencent.com"), url.host());
    EXPECT_EQ(QStringLiteral("/caldav/"), url.path());
}

TEST(DCalDavProfileTest, NormalizeServerUrl_RejectsNonHttpsAndCredentialsAndFragments)
{
    // http 交互式拒绝
    EXPECT_FALSE(DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("http://dav.qq.com")).isValid());
    // 带用户名/密码拒绝
    EXPECT_FALSE(DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://user:pass@dav.qq.com")).isValid());
    // 带片段拒绝后清除：包含 fragment 的地址仍有效但 fragment 被清空
    const QUrl withFragment = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://dav.qq.com/path#frag"));
    ASSERT_TRUE(withFragment.isValid());
    EXPECT_TRUE(withFragment.fragment().isEmpty());
}

TEST(DCalDavProfileTest, IsQQMailAggregateCalendar_PathAndHostMatrix)
{
    const QUrl good = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://dav.qq.com/calendar/user@example.com"));
    EXPECT_TRUE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_QQMail, QStringLiteral("user@example.com"), good));
    // 大小写不敏感 + 尾部斜杠容忍
    const QUrl slashed = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://dav.qq.com/calendar/User@Example.com/"));
    EXPECT_TRUE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_QQMail, QStringLiteral("user@example.com"), slashed));
    // 非 QQMail 提供方
    EXPECT_FALSE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_Other, QStringLiteral("user@example.com"), good));
    // 主机不符
    const QUrl otherHost = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://caldav.feishu.cn/calendar/user@example.com"));
    EXPECT_FALSE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_QQMail, QStringLiteral("user@example.com"), otherHost));
    // 路径不符
    const QUrl wrongPath = DCalDavProviderProfile::normalizeServerUrl(
        QStringLiteral("https://dav.qq.com/calendar/other"));
    EXPECT_FALSE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_QQMail, QStringLiteral("user@example.com"), wrongPath));
    // 用户名带空白被修剪
    EXPECT_TRUE(DCalDavProviderProfile::isQQMailAggregateCalendar(
        PT::Provider_QQMail, QStringLiteral("  user@example.com  "), good));
}

TEST(DCalDavProfileTest, ProviderTypeForServerUrl_KnownHosts)
{
    EXPECT_EQ(PT::Provider_WeCom, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://caldav.wecom.work"), PT::Provider_Other));
    EXPECT_EQ(PT::Provider_TencentMeeting, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://cal.meeting.tencent.com"), PT::Provider_Other));
    EXPECT_EQ(PT::Provider_DingTalk, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://calendar.dingtalk.com"), PT::Provider_Other));
    EXPECT_EQ(PT::Provider_QQMail, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://dav.qq.com"), PT::Provider_Other));
    EXPECT_EQ(PT::Provider_Feishu, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://caldav.feishu.cn"), PT::Provider_Other));
    // 未知主机回退
    EXPECT_EQ(PT::Provider_Other, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://example.org"), PT::Provider_Other));
    // 大小写归一（toLower）
    EXPECT_EQ(PT::Provider_QQMail, DCalDavProviderProfile::providerTypeForServerUrl(
        QStringLiteral("https://DAV.QQ.COM"), PT::Provider_Other));
}

TEST(DCalDavProfileTest, ForProvider_PresetsDisplayNameAndServerUrl)
{
    const auto ding = DCalDavProviderProfile::forProvider(PT::Provider_DingTalk);
    EXPECT_EQ(PT::Provider_DingTalk, ding.providerType);
    EXPECT_FALSE(ding.displayName.isEmpty());
    EXPECT_EQ(QStringLiteral("https://calendar.dingtalk.com"), ding.serverUrl);

    EXPECT_EQ(QStringLiteral("https://caldav.wecom.work"),
              DCalDavProviderProfile::forProvider(PT::Provider_WeCom).serverUrl);
    EXPECT_EQ(QStringLiteral("https://cal.meeting.tencent.com/caldav/"),
              DCalDavProviderProfile::forProvider(PT::Provider_TencentMeeting).serverUrl);
    EXPECT_EQ(QStringLiteral("https://dav.qq.com"),
              DCalDavProviderProfile::forProvider(PT::Provider_QQMail).serverUrl);
    EXPECT_EQ(QStringLiteral("https://caldav.feishu.cn"),
              DCalDavProviderProfile::forProvider(PT::Provider_Feishu).serverUrl);

    const auto other = DCalDavProviderProfile::forProvider(PT::Provider_Other);
    EXPECT_EQ(PT::Provider_Other, other.providerType);
    EXPECT_TRUE(other.serverUrl.isEmpty());
    // 通用能力默认值不变
    EXPECT_TRUE(other.serverUrlEditable);
    EXPECT_TRUE(other.supportsWrite);
}
