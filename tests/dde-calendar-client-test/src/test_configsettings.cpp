// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_configsettings.h"

#include <QScopedPointer>
#include <QTemporaryDir>

namespace {

class ScopedIsolatedConfigSettings
{
public:
    explicit ScopedIsolatedConfigSettings(CConfigSettings *owner)
        : m_owner(owner)
        , m_originalSettings(owner ? owner->m_settings : nullptr)
        , m_originalShowFestivalSchedule(owner ? owner->m_showFestivalSchedule : true)
    {
        if (m_tempDir.isValid() && m_owner) {
            m_isolatedSettings.reset(new QSettings(m_tempDir.filePath(QStringLiteral("config.ini")),
                                                   QSettings::IniFormat));
            m_owner->m_settings = m_isolatedSettings.data();
        }
    }

    ~ScopedIsolatedConfigSettings()
    {
        if (m_owner) {
            m_owner->m_settings = m_originalSettings;
            m_owner->m_showFestivalSchedule = m_originalShowFestivalSchedule;
        }
    }

    bool isValid() const
    {
        return m_tempDir.isValid() && !m_isolatedSettings.isNull();
    }

    QString filePath() const
    {
        return m_tempDir.filePath(QStringLiteral("config.ini"));
    }

private:
    QTemporaryDir m_tempDir;
    CConfigSettings *m_owner = nullptr;
    QPointer<QSettings> m_originalSettings;
    bool m_originalShowFestivalSchedule = true;
    QScopedPointer<QSettings> m_isolatedSettings;
};

} // namespace

test_configsettings::test_configsettings()
{
}

test_configsettings::~test_configsettings()
{
}

void test_configsettings::SetUp()
{
    conf = CConfigSettings::getInstance();
}

void test_configsettings::TearDown()
{

}

void stub_Handle()
{

}

void setValue_stub(void *obj, const QString &key, const QVariant &value)
{
    Q_UNUSED(obj)
        Q_UNUSED(key)
            Q_UNUSED(value)}

//void CConfigSettings::sync()
TEST_F(test_configsettings, sync)
{
    Stub stub;
    stub.set(ADDR(CConfigSettings, sync), stub_Handle);
    conf->sync();
}

TEST_F(test_configsettings, setOption)
{
    Stub stub;
    stub.set(ADDR(QSettings, setValue), setValue_stub);
    conf->setOption("base.state", 0);
}

TEST_F(test_configsettings, showFestivalSchedule_default)
{
    EXPECT_TRUE(conf->getShowFestivalSchedule());
}

TEST_F(test_configsettings, showFestivalSchedule_setFalse)
{
    ScopedIsolatedConfigSettings isolated(conf);
    ASSERT_TRUE(isolated.isValid());

    conf->setOption("showFestivalSchedule", true);
    conf->sync();
    {
        QSettings persisted(isolated.filePath(), QSettings::IniFormat);
        ASSERT_TRUE(persisted.contains("showFestivalSchedule"));
        ASSERT_TRUE(persisted.value("showFestivalSchedule").toBool());
    }

    conf->setShowFestivalSchedule(false);
    conf->sync();
    EXPECT_FALSE(conf->getShowFestivalSchedule());

    QSettings persisted(isolated.filePath(), QSettings::IniFormat);
    EXPECT_TRUE(persisted.contains("showFestivalSchedule"));
    EXPECT_FALSE(persisted.value("showFestivalSchedule").toBool());
}

TEST_F(test_configsettings, showFestivalSchedule_setTrue)
{
    ScopedIsolatedConfigSettings isolated(conf);
    ASSERT_TRUE(isolated.isValid());

    conf->setOption("showFestivalSchedule", false);
    conf->sync();
    {
        QSettings persisted(isolated.filePath(), QSettings::IniFormat);
        ASSERT_TRUE(persisted.contains("showFestivalSchedule"));
        ASSERT_FALSE(persisted.value("showFestivalSchedule").toBool());
    }

    conf->setShowFestivalSchedule(true);
    conf->sync();
    EXPECT_TRUE(conf->getShowFestivalSchedule());

    QSettings persisted(isolated.filePath(), QSettings::IniFormat);
    EXPECT_TRUE(persisted.contains("showFestivalSchedule"));
    EXPECT_TRUE(persisted.value("showFestivalSchedule").toBool());
}
