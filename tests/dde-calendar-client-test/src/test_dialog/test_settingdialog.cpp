// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_settingdialog.h"

#include "configsettings.h"
#include "units.h"

#include <DSwitchButton>
#include <QImage>
#include <QSignalSpy>
#include <QTest>

// Free function defined in settingdialog.cpp — exposed for unit testing the
// control-center page-path logic without DBus or dialog construction.
extern QString controlCenterPagePathForVersion(int majorVersion);

namespace {

void showFestivalScheduleRow(CSettingDialog *dialog)
{
    if (!dialog) {
        return;
    }
    dialog->show();
    dialog->scrollToGroup(QStringLiteral("setting_general.general"));

    auto *row = dialog->findChild<QWidget *>(QStringLiteral("FestivalScheduleRow"));
    if (row) {
        if (QWidget *wrapper = row->parentWidget()) {
            wrapper->setVisible(true);
        }
        row->setVisible(true);
    }

    QCoreApplication::processEvents();
    QTest::qWait(20);
}

} // namespace

test_settingdialog::test_settingdialog()
{
    // The constructor is very heavy — creates DBus proxy, depends on global
    // pointers (gAccountManager, gCalendarManager, gUosAccountItem). In the test
    // environment these globals may be null, which can cause crashes. We attempt
    // construction and mark success/failure so tests can skip gracefully.
    try {
        mDialog = new CSettingDialog();
        mConstructed = true;
    } catch (...) {
        mConstructed = false;
    }
}

test_settingdialog::~test_settingdialog()
{
    if (mConstructed && mDialog) {
        delete mDialog;
        mDialog = nullptr;
    }
}

// CSettingDialog(QWidget *parent = nullptr)
TEST_F(test_settingdialog, Constructor)
{
    if (!mConstructed) {
        GTEST_SKIP() << "CSettingDialog constructor requires DBus proxy and global managers (gAccountManager, gCalendarManager, gUosAccountItem)";
    }
}

TEST_F(test_settingdialog, FestivalScheduleRowShowsTitleDescriptionAndSwitch)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }

    auto *row = mDialog->findChild<QWidget *>(QStringLiteral("FestivalScheduleRow"));
    ASSERT_NE(row, nullptr);

    auto *title = row->findChild<QLabel *>(QStringLiteral("FestivalScheduleTitle"));
    ASSERT_NE(title, nullptr);
    auto *description = row->findChild<QLabel *>(QStringLiteral("FestivalScheduleDescription"));
    ASSERT_NE(description, nullptr);
    auto *switchButton = row->findChild<DSwitchButton *>(QStringLiteral("FestivalScheduleSwitch"));
    ASSERT_NE(switchButton, nullptr);

    EXPECT_EQ(title->text(), QStringLiteral("Show holiday schedules"));
    EXPECT_EQ(description->text(),
              QStringLiteral("Shows the system-provided all-day holiday schedules in views (does not affect the Work/Rest markers in month view)."));
    EXPECT_TRUE(description->wordWrap());
    EXPECT_TRUE(switchButton->isCheckable());
    EXPECT_NE(switchButton->focusPolicy(), Qt::NoFocus);
    EXPECT_EQ(switchButton->accessibleName(), title->text());
    EXPECT_EQ(switchButton->accessibleDescription(), description->text());
    EXPECT_EQ(switchButton->isChecked(), gSetting->getShowFestivalSchedule());
    EXPECT_EQ(row->findChild<QCheckBox *>(QStringLiteral("FestivalScheduleCheckbox")), nullptr);
    EXPECT_EQ(row->findChild<QLabel *>(QStringLiteral("FestivalScheduleNewBadge")), nullptr);

    showFestivalScheduleRow(mDialog);

    EXPECT_TRUE(row->isVisible());
    EXPECT_TRUE(title->isVisibleTo(row));
    EXPECT_TRUE(description->isVisibleTo(row));
    EXPECT_TRUE(switchButton->isVisibleTo(row));
    EXPECT_GT(description->sizeHint().height(), 0);

    const QRect titleRect = title->geometry();
    const QRect descriptionRect = description->geometry();
    const QRect switchRect = switchButton->geometry();
    EXPECT_GE(descriptionRect.top(), titleRect.bottom());
    EXPECT_GT(switchRect.left(), descriptionRect.right());
    EXPECT_GT(switchRect.left(), titleRect.right());

    auto *firstDayCombo = mDialog->findChild<QComboBox *>(QStringLiteral("FirstDayofWeekCombobox"));
    auto *timeCombo = mDialog->findChild<QComboBox *>(QStringLiteral("TimeTypeCombobox"));
    ASSERT_NE(firstDayCombo, nullptr);
    ASSERT_NE(timeCombo, nullptr);

    const auto findRowWrapperWithLabel = [](QWidget *combo) -> QWidget * {
        QWidget *widget = combo ? combo->parentWidget() : nullptr;
        while (widget) {
            if (widget->findChild<QLabel *>()) {
                return widget;
            }
            widget = widget->parentWidget();
        }
        return nullptr;
    };

    QWidget *firstDayWrapper = findRowWrapperWithLabel(firstDayCombo);
    QWidget *timeWrapper = findRowWrapperWithLabel(timeCombo);
    ASSERT_NE(firstDayWrapper, nullptr);
    ASSERT_NE(timeWrapper, nullptr);
    auto *firstDayLabel = firstDayWrapper->findChild<QLabel *>();
    auto *timeLabel = timeWrapper->findChild<QLabel *>();
    ASSERT_NE(firstDayLabel, nullptr);
    ASSERT_NE(timeLabel, nullptr);

    const int holidayTitleX = title->mapTo(mDialog, QPoint(0, 0)).x();
    EXPECT_EQ(holidayTitleX, firstDayLabel->mapTo(mDialog, QPoint(0, 0)).x());
    EXPECT_EQ(holidayTitleX, timeLabel->mapTo(mDialog, QPoint(0, 0)).x());
}

TEST_F(test_settingdialog, FestivalScheduleRowFocusBorderFollowsKeyboardFocus)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }

    auto *row = mDialog->findChild<QWidget *>(QStringLiteral("FestivalScheduleRow"));
    ASSERT_NE(row, nullptr);
    auto *switchButton = row->findChild<DSwitchButton *>(QStringLiteral("FestivalScheduleSwitch"));
    ASSERT_NE(switchButton, nullptr);

    showFestivalScheduleRow(mDialog);
    QWidget *focusFrame = row->parentWidget();
    ASSERT_NE(focusFrame, nullptr);
    switchButton->clearFocus();
    QCoreApplication::processEvents();
    const QImage unfocused = focusFrame->grab().toImage();

    switchButton->setFocus(Qt::TabFocusReason);
    QCoreApplication::processEvents();
    EXPECT_TRUE(switchButton->hasFocus());
    const QImage focused = focusFrame->grab().toImage();

    const QPoint borderProbe(1, focusFrame->height() / 2);
    EXPECT_NE(focused.pixelColor(borderProbe), unfocused.pixelColor(borderProbe));

    switchButton->clearFocus();
    QCoreApplication::processEvents();
    const QImage afterFocusLost = focusFrame->grab().toImage();
    EXPECT_EQ(afterFocusLost.pixelColor(borderProbe), unfocused.pixelColor(borderProbe));
}

TEST_F(test_settingdialog, FestivalScheduleRowOrderFollowsGeneralSettings)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }

    auto *row = mDialog->findChild<QWidget *>(QStringLiteral("FestivalScheduleRow"));
    auto *linkRow = mDialog->findChild<QWidget *>(QStringLiteral("ControlCenterLinkRow"));
    auto *firstDayCombo = mDialog->findChild<QComboBox *>(QStringLiteral("FirstDayofWeekCombobox"));
    auto *timeCombo = mDialog->findChild<QComboBox *>(QStringLiteral("TimeTypeCombobox"));
    ASSERT_NE(row, nullptr);
    ASSERT_NE(linkRow, nullptr);
    ASSERT_NE(firstDayCombo, nullptr);
    ASSERT_NE(timeCombo, nullptr);

    showFestivalScheduleRow(mDialog);

    const auto findRowWrapperWithLabel = [](QWidget *widget) -> QWidget * {
        widget = widget ? widget->parentWidget() : nullptr;
        while (widget) {
            if (widget->findChild<QLabel *>()) {
                return widget;
            }
            widget = widget->parentWidget();
        }
        return nullptr;
    };

    QWidget *firstDayWrapper = findRowWrapperWithLabel(firstDayCombo);
    QWidget *timeWrapper = findRowWrapperWithLabel(timeCombo);
    QWidget *linkWrapper = linkRow->parentWidget();
    QWidget *holidayWrapper = row->parentWidget();
    ASSERT_NE(firstDayWrapper, nullptr);
    ASSERT_NE(timeWrapper, nullptr);
    ASSERT_NE(linkWrapper, nullptr);
    ASSERT_NE(holidayWrapper, nullptr);

    EXPECT_LT(firstDayWrapper->mapTo(mDialog, QPoint(0, 0)).y(),
              timeWrapper->mapTo(mDialog, QPoint(0, 0)).y());
    EXPECT_LT(timeWrapper->mapTo(mDialog, QPoint(0, 0)).y(),
              linkWrapper->mapTo(mDialog, QPoint(0, 0)).y());
    EXPECT_LT(linkWrapper->mapTo(mDialog, QPoint(0, 0)).y(),
              holidayWrapper->mapTo(mDialog, QPoint(0, 0)).y());

    auto *linkLabel = linkRow->findChild<QLabel *>(QStringLiteral("ControlCenterLink"));
    ASSERT_NE(linkLabel, nullptr);
    EXPECT_TRUE(linkLabel->text().contains(QStringLiteral("Control Center")));

    auto *group = holidayWrapper->parentWidget();
    ASSERT_NE(group, nullptr);

    QWidget *lastVisibleWrapper = nullptr;
    for (QObject *child : group->children()) {
        auto *widget = qobject_cast<QWidget *>(child);
        if (widget && widget->isVisible()) {
            lastVisibleWrapper = widget;
        }
    }
    ASSERT_NE(lastVisibleWrapper, nullptr);
    EXPECT_EQ(lastVisibleWrapper, holidayWrapper);
}

TEST_F(test_settingdialog, FestivalScheduleRowVisibilityFollowsChineseLocale)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }

    auto *row = mDialog->findChild<QWidget *>(QStringLiteral("FestivalScheduleRow"));
    ASSERT_NE(row, nullptr);
    auto *wrapper = row->parentWidget();
    ASSERT_NE(wrapper, nullptr);

    if (isChineseEnv()) {
        EXPECT_FALSE(row->isHidden());
        EXPECT_FALSE(wrapper->isHidden());
    } else {
        EXPECT_TRUE(row->isHidden());
        EXPECT_TRUE(wrapper->isHidden());
    }
}

TEST_F(test_settingdialog, FestivalScheduleSwitchEmitsCheckedChanged)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }

    auto *switchButton = mDialog->findChild<DSwitchButton *>(QStringLiteral("FestivalScheduleSwitch"));
    ASSERT_NE(switchButton, nullptr);

    mDialog->show();
    QCoreApplication::processEvents();
    QObject::disconnect(switchButton, nullptr, mDialog, nullptr);

    QSignalSpy spy(switchButton, &DSwitchButton::checkedChanged);
    const bool initial = switchButton->isChecked();
    switchButton->setChecked(!initial);
    QCoreApplication::processEvents();
    EXPECT_EQ(spy.count(), 1);

    switchButton->setChecked(initial);
    QCoreApplication::processEvents();
}

// void CSettingDialog::initWidgetDisplayStatus() — empty body
TEST_F(test_settingdialog, initWidgetDisplayStatus)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->initWidgetDisplayStatus();
}

// void CSettingDialog::initWidget()
TEST_F(test_settingdialog, initWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->initWidget();
}

// void CSettingDialog::initConnect()
TEST_F(test_settingdialog, initConnect)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager and constructed CSettingDialog instance";
    }
    mDialog->initConnect();
}

// void CSettingDialog::initData()
TEST_F(test_settingdialog, initData)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->initData();
}

// void CSettingDialog::initView()
TEST_F(test_settingdialog, initView)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->initView();
}

// void CSettingDialog::slotLogout(DAccount::Type type) — empty if-block
TEST_F(test_settingdialog, slotLogout)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->slotLogout(DAccount::Account_UnionID);
    mDialog->slotLogout(DAccount::Account_Local);
}

// void CSettingDialog::slotTypeAddBtnClickded()
TEST_F(test_settingdialog, slotTypeAddBtnClickded)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->slotTypeAddBtnClickded();
}

// void CSettingDialog::slotTypeImportBtnClickded()
TEST_F(test_settingdialog, slotTypeImportBtnClickded)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->slotTypeImportBtnClickded();
}

// void CSettingDialog::slotDeleteCalDavAccountFinished(bool success)
TEST_F(test_settingdialog, slotDeleteCalDavAccountFinished_Failure)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    mDialog->slotDeleteCalDavAccountFinished(false);
}

TEST_F(test_settingdialog, slotDeleteCalDavAccountFinished_Success)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager and constructed CSettingDialog instance";
    }
    mDialog->slotDeleteCalDavAccountFinished(true);
}

// void CSettingDialog::slotSyncTimeout()
TEST_F(test_settingdialog, slotSyncTimeout)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotSyncTimeout();
}

// void CSettingDialog::slotSyncStateChange(DAccount::AccountSyncState state)
TEST_F(test_settingdialog, slotSyncStateChange)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotSyncStateChange(DAccount::Sync_Normal);
}

// void CSettingDialog::slotLastSyncTimeUpdate(const QString &datetime)
TEST_F(test_settingdialog, slotLastSyncTimeUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotLastSyncTimeUpdate("2024-06-15 10:00:00");
}

// void CSettingDialog::slotAccountUpdate()
TEST_F(test_settingdialog, slotAccountUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotAccountUpdate();
}

// void CSettingDialog::slotNetworkStateChange(DOANetWorkDBus::NetWorkState state)
TEST_F(test_settingdialog, slotNetworkStateChange)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotNetworkStateChange(DOANetWorkDBus::Active);
}

// void CSettingDialog::slotAddCalDavAccount()
TEST_F(test_settingdialog, slotAddCalDavAccount)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance (DBus/global dependencies)";
    }
    // CalDavAccountDialog::exec() is called — would block in test env.
    GTEST_SKIP() << "Requires CalDavAccountDialog::exec() which blocks in test environment";
}

// void CSettingDialog::slotDeleteCalDavAccount()
TEST_F(test_settingdialog, slotDeleteCalDavAccount)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, m_accountComboBox and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires gAccountManager->getAccountItemByAccountId() and DDialog::exec()";
}

// void CSettingDialog::slotSetUosSyncFreq(int freq)
TEST_F(test_settingdialog, slotSetUosSyncFreq)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotSetUosSyncFreq(1);
}

// void CSettingDialog::slotSyncTagButtonUpdate()
TEST_F(test_settingdialog, slotSyncTagButtonUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotSyncTagButtonUpdate();
}

// void CSettingDialog::slotSyncAccountStateUpdate(bool status)
TEST_F(test_settingdialog, slotSyncAccountStateUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->slotSyncAccountStateUpdate(false);
}

// void CSettingDialog::slotFirstDayofWeekCurrentChanged(int index)
TEST_F(test_settingdialog, slotFirstDayofWeekCurrentChanged)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getGeneralSettings()/gCalendarManager->setFirstDayOfWeek() need runtime global state";
}

// void CSettingDialog::slotTimeTypeCurrentChanged(int index)
TEST_F(test_settingdialog, slotTimeTypeCurrentChanged)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gCalendarManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getGeneralSettings()/setTimeFormatType() and gCalendarManager->setTimeShowType() need runtime global state";
    mDialog->slotTimeTypeCurrentChanged(1);
    GTEST_SKIP() << "Crashes: gAccountManager->getGeneralSettings()/setTimeFormatType() and gCalendarManager->setTimeShowType() need runtime global state";
}

// void CSettingDialog::slotGeneralSettingsUpdate()
TEST_F(test_settingdialog, slotGeneralSettingsUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getGeneralSettings() needs runtime global state";
}

// void CSettingDialog::accountUpdate()
TEST_F(test_settingdialog, accountUpdate)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getAccountList() needs runtime global state";
}

// void CSettingDialog::setFirstDayofWeek(int value)
TEST_F(test_settingdialog, setFirstDayofWeek)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gCalendarManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getFirstDayofWeekSource() needs runtime global state";
    mDialog->setFirstDayofWeek(7);
}

// void CSettingDialog::setTimeType(int value)
TEST_F(test_settingdialog, setTimeType)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gCalendarManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getTimeFormatTypeSource() needs runtime global state";
    mDialog->setTimeType(1);
}

// void CSettingDialog::setTypeEnable(int index)
TEST_F(test_settingdialog, setTypeEnable)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager, gUosAccountItem and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getAccountItemByAccountId() needs runtime global state";
}

// void CSettingDialog::updateCalDavAddButtonVisibility()
TEST_F(test_settingdialog, updateCalDavAddButtonVisibility)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gAccountManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gAccountManager->getAccountList() needs runtime global state";
}

// void CSettingDialog::updateUosAccountSettingsVisibility()
TEST_F(test_settingdialog, updateUosAccountSettingsVisibility)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    mDialog->updateUosAccountSettingsVisibility();
}

// void CSettingDialog::updateSyncStatusDisplay(const QString &datetime, DAccount::AccountSyncState state)
TEST_F(test_settingdialog, updateSyncStatusDisplay)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem, gCalendarManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gCalendarManager->getTimeShowType() and gUosAccountItem need runtime global state";
}

// void CSettingDialog::slotUosManualSync()
TEST_F(test_settingdialog, slotUosManualSync)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem, gAccountManager and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gUosAccountItem dereference needs runtime global state";
}

// void CSettingDialog::slotAccountStateChange()
TEST_F(test_settingdialog, slotAccountStateChange)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires gUosAccountItem and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: gUosAccountItem->isCanSyncSetting() needs runtime global state";
}

// void CSettingDialog::slotAccountCurrentChanged(int index)
TEST_F(test_settingdialog, slotAccountCurrentChanged)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires m_accountComboBox and constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: internally calls setTypeEnable() which uses gAccountManager";
}

// NoWheelComboBox::wheelEvent(QWheelEvent *event) — class is defined in settingdialog.cpp, not accessible from test TU
TEST_F(test_settingdialog, NoWheelComboBox_wheelEvent)
{
    GTEST_SKIP() << "NoWheelComboBox is defined in settingdialog.cpp (not header), not accessible from separate translation unit";
}

// void CSettingDialog::createFirstDayofWeekWidget(QObject *obj)
TEST_F(test_settingdialog, createFirstDayofWeekWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires DSettingsOption context from DSettings framework";
}

// void CSettingDialog::createTimeTypeWidget(QObject *obj)
TEST_F(test_settingdialog, createTimeTypeWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires DSettingsOption context from DSettings framework";
}

// void CSettingDialog::createControlCenterLink(QObject *obj)
// Tests the extracted page-path logic (controlCenterPagePathForVersion) which
// determines the DBus ShowPage argument based on system major version.
TEST_F(test_settingdialog, createControlCenterLink_V25_pagePath)
{
    // V25+ should navigate to "system/langAndFormat" (语言和区域),
    // not "system/datetime" (时间和日期).
    EXPECT_EQ(controlCenterPagePathForVersion(25), "system/langAndFormat");
    EXPECT_NE(controlCenterPagePathForVersion(25), "system/datetime");
}

TEST_F(test_settingdialog, createControlCenterLink_V24_pagePath)
{
    // V24 (boundary: ver > 23) should also use the new path.
    EXPECT_EQ(controlCenterPagePathForVersion(24), "system/langAndFormat");
}

TEST_F(test_settingdialog, createControlCenterLink_V23_pagePath)
{
    // V23 and below should use the legacy "datetime/region" path (regression protection).
    EXPECT_EQ(controlCenterPagePathForVersion(23), "datetime/region");
}

// void CSettingDialog::createAccountCombobox(QObject *obj)
TEST_F(test_settingdialog, createAccountCombobox)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires DSettingsOption context from DSettings framework";
}

// void CSettingDialog::createJobTypeListView(QObject *)
TEST_F(test_settingdialog, createJobTypeListView)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires DSettingsOption context from DSettings framework";
}

// void CSettingDialog::createCalDavAccountListWidget(QObject *)
TEST_F(test_settingdialog, createCalDavAccountListWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Requires DSettingsOption context from DSettings framework";
}

// void CSettingDialog::initFirstDayofWeekWidget()
TEST_F(test_settingdialog, initFirstDayofWeekWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initFirstDayofWeekWidget();
}

// void CSettingDialog::initTimeTypeWidget()
TEST_F(test_settingdialog, initTimeTypeWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initTimeTypeWidget();
}

// void CSettingDialog::initAccountComboBoxWidget()
TEST_F(test_settingdialog, initAccountComboBoxWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initAccountComboBoxWidget();
}

// void CSettingDialog::initScheduleTypeWidget()
TEST_F(test_settingdialog, initScheduleTypeWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initScheduleTypeWidget();
}

// void CSettingDialog::initTypeAddWidget()
TEST_F(test_settingdialog, initTypeAddWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initTypeAddWidget();
}

// void CSettingDialog::initSyncFreqWidget()
TEST_F(test_settingdialog, initSyncFreqWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initSyncFreqWidget();
}

// void CSettingDialog::initManualSyncButton()
TEST_F(test_settingdialog, initManualSyncButton)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initManualSyncButton();
}

// void CSettingDialog::initUosAccountSettingsWidget()
TEST_F(test_settingdialog, initUosAccountSettingsWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    mDialog->initUosAccountSettingsWidget();
}

// void CSettingDialog::createManualSyncButton(QObject *obj)
TEST_F(test_settingdialog, createManualSyncButton)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: DSettingsWidgetFactory::createStandardItem requires DSettings framework context";
}

// void CSettingDialog::createSyncItemsWidget(QObject *obj)
TEST_F(test_settingdialog, createSyncItemsWidget)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: DSettingsWidgetFactory::createStandardItem requires DSettings framework context";
}

// void CSettingDialog::createSyncFreqCombobox(QObject *obj)
TEST_F(test_settingdialog, createSyncFreqCombobox)
{
    if (!mConstructed) {
        GTEST_SKIP() << "Requires constructed CSettingDialog instance";
    }
    GTEST_SKIP() << "Crashes: DSettingsWidgetFactory::createStandardItem requires DSettings framework context";
}
