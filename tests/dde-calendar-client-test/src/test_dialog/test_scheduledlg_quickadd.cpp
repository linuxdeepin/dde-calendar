// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <gtest/gtest.h>
#include <QAbstractButton>
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QTime>
#include <QTimer>

#include <functional>

#include "dialog/scheduledlg.h"
#include "accountmanager.h"
#include "accountitem.h"
#include "configsettings.h"
#include "daccount.h"
#include "dscheduletype.h"
#include "timeedit.h"
#include "../third-party_stub/stub.h"

// Test setQuickAddMode sets window flags and the m_isQuickAdd flag
TEST(test_scheduledlg_quickadd, SetQuickAddMode)
{
    CScheduleDlg dlg(1, nullptr, false);
    dlg.setQuickAddMode();

    // Verify window flags include stays-on-top and dialog type
    EXPECT_TRUE(dlg.windowFlags() & Qt::WindowStaysOnTopHint);
    EXPECT_TRUE(dlg.windowFlags() & Qt::Dialog);

    // With -fno-access-control, verify internal flag is set
    EXPECT_TRUE(dlg.m_isQuickAdd);
}

// Test quick-add time rounding: minutes 1-30 round to 30, minutes 31-59 round to next hour
TEST(test_scheduledlg_quickadd, TimeRoundingToHalfHour)
{
    CScheduleDlg dlg(1, nullptr, false);
    dlg.setQuickAddMode();

    // Test: 15:10 should round to 15:30
    QDateTime testTime(QDate(2026, 12, 25), QTime(15, 10));
    dlg.setDate(testTime);
    EXPECT_EQ(dlg.m_currentDate.time().hour(), 15);
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 30);

    // Test: 15:30 should stay at 15:30
    testTime = QDateTime(QDate(2026, 12, 25), QTime(15, 30));
    dlg.setDate(testTime);
    EXPECT_EQ(dlg.m_currentDate.time().hour(), 15);
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 30);

    // Test: 15:50 should round to 16:00
    testTime = QDateTime(QDate(2026, 12, 25), QTime(15, 50));
    dlg.setDate(testTime);
    EXPECT_EQ(dlg.m_currentDate.time().hour(), 16);
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 0);

    // Test: 15:00 should stay at 15:00
    testTime = QDateTime(QDate(2026, 12, 25), QTime(15, 0));
    dlg.setDate(testTime);
    EXPECT_EQ(dlg.m_currentDate.time().hour(), 15);
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 0);

    // Test: 23:50 should round to 00:00 next day
    testTime = QDateTime(QDate(2026, 12, 25), QTime(23, 50));
    dlg.setDate(testTime);
    EXPECT_EQ(dlg.m_currentDate.time().hour(), 0);
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 0);
    EXPECT_EQ(dlg.m_currentDate.date(), QDate(2026, 12, 26));
}

// Test non-quick-add mode still uses 15-minute rounding (regression check)
TEST(test_scheduledlg_quickadd, NonQuickAddTimeRounding)
{
    CScheduleDlg dlg(1, nullptr, false);
    // Don't call setQuickAddMode - should use original 15-minute rounding

    QDateTime testTime(QDate(2026, 12, 25), QTime(15, 10));
    dlg.setDate(testTime);
    // Original logic: 15:10 -> 15:15 (next 15-min increment)
    EXPECT_EQ(dlg.m_currentDate.time().minute(), 15);
}

// Test that reminder defaults to index 2 ("15 minutes before")
TEST(test_scheduledlg_quickadd, ReminderDefaultIndex)
{
    CScheduleDlg dlg(1, nullptr, false);
    dlg.setQuickAddMode();

    // With -fno-access-control, verify reminder combo box defaults to index 2
    ASSERT_NE(dlg.m_rmindCombox, nullptr);
    EXPECT_EQ(dlg.m_rmindCombox->currentIndex(), 2);
    EXPECT_EQ(dlg.m_rmindCombox->itemText(2).toStdString(), "15 minutes before");
}

// Test that repeat defaults to index 0 ("Never")
TEST(test_scheduledlg_quickadd, RepeatDefaultIndex)
{
    CScheduleDlg dlg(1, nullptr, false);
    dlg.setQuickAddMode();

    // With -fno-access-control, verify repeat combo box defaults to index 0
    ASSERT_NE(dlg.m_beginrepeatCombox, nullptr);
    EXPECT_EQ(dlg.m_beginrepeatCombox->currentIndex(), 0);
}

// Test reentry: creating multiple dialogs does not crash
TEST(test_scheduledlg_quickadd, Reentry)
{
    QPointer<CScheduleDlg> dlg1 = new CScheduleDlg(1, nullptr, false);
    dlg1->setQuickAddMode();

    // Simulate reentry check: if dialog already exists, don't create another
    if (dlg1) {
        dlg1->raise();
        dlg1->activateWindow();
    }

    delete dlg1;
    // After deletion, QPointer should be null
    EXPECT_EQ(dlg1, nullptr);
}

// Test setDate works with quick-add mode and end time is 1 hour after start
TEST(test_scheduledlg_quickadd, SetDateEndTimeOneHour)
{
    CScheduleDlg dlg(1, nullptr, false);
    dlg.setQuickAddMode();

    QDateTime beginTime(QDate(2026, 12, 25), QTime(15, 10));
    dlg.setDate(beginTime);

    // End time should be 1 hour after start time (15:30 -> 16:30)
    QDateTime expectedEnd(dlg.m_currentDate.addSecs(3600));
    EXPECT_EQ(dlg.m_EndDate, expectedEnd);
}

// Test quick-add saving flag is initialized to false
TEST(test_scheduledlg_quickadd, QuickAddSavingFlagInit)
{
    CScheduleDlg dlg(1, nullptr, false);
    EXPECT_FALSE(dlg.m_quickAddSaving);

    dlg.setQuickAddMode();
    EXPECT_FALSE(dlg.m_quickAddSaving);
}

// Test quick-add focus pending flag is set by setQuickAddMode
TEST(test_scheduledlg_quickadd, FocusPendingFlag)
{
    CScheduleDlg dlg(1, nullptr, false);
    EXPECT_FALSE(dlg.m_quickAddFocusPending);

    dlg.setQuickAddMode();
    EXPECT_TRUE(dlg.m_quickAddFocusPending);
}

namespace {

static CallbackFunc g_pendingCreateCallback;
static int g_createScheduleCalls = 0;

static void stubCreateSchedule(void *, const DSchedule::Ptr &, CallbackFunc callback)
{
    ++g_createScheduleCalls;
    g_pendingCreateCallback = callback;
}

class ScopedCreateScheduleStub
{
public:
    ScopedCreateScheduleStub()
    {
        g_pendingCreateCallback = nullptr;
        g_createScheduleCalls = 0;
        m_stub.set(ADDR(AccountItem, createSchedule), stubCreateSchedule);
    }

    ~ScopedCreateScheduleStub()
    {
        g_pendingCreateCallback = nullptr;
        g_createScheduleCalls = 0;
    }

private:
    Stub m_stub;
};

static CallbackFunc g_pendingCreateJobTypeCallback;
static int g_createJobTypeCalls = 0;

static void stubCreateJobType(void *, const DScheduleType::Ptr &, CallbackFunc callback)
{
    ++g_createJobTypeCalls;
    g_pendingCreateJobTypeCallback = callback;
}

class ScopedCreateJobTypeStub
{
public:
    ScopedCreateJobTypeStub()
    {
        g_pendingCreateJobTypeCallback = nullptr;
        g_createJobTypeCalls = 0;
        m_stub.set(ADDR(AccountItem, createJobType), stubCreateJobType);
    }

    ~ScopedCreateJobTypeStub()
    {
        g_pendingCreateJobTypeCallback = nullptr;
        g_createJobTypeCalls = 0;
    }

private:
    Stub m_stub;
};

static AccountItem::Ptr makeTestAccountItem(const QString &accountID)
{
    DAccount::Ptr account(new DAccount(DAccount::Account_Local));
    account->setAccountID(accountID);
    account->setAccountName(QStringLiteral("Quick Add Test Account"));
    account->setDbusPath(QStringLiteral("/com/deepin/dataserver/Calendar/TestQuickAdd"));
    account->setDbusInterface(QStringLiteral("com.deepin.dataserver.Calendar.TestQuickAdd"));

    AccountItem::Ptr item(new AccountItem(account));
    DScheduleType::Ptr type(new DScheduleType);
    type->setAccountID(accountID);
    type->setTypeID(QStringLiteral("quick-add-test-type"));
    type->setDisplayName(QStringLiteral("Test Calendar"));
    type->setPrivilege(DScheduleType::User);
    item->m_scheduleTypeList.append(type);
    return item;
}

static void prepareQuickAddDialog(CScheduleDlg *dlg,
                                  const AccountItem::Ptr &accountItem,
                                  const QString &summary)
{
    dlg->setQuickAddMode();
    dlg->m_accountItem = accountItem;
    dlg->m_typeComBox->updateJobType(accountItem);
    dlg->m_typeComBox->setCurrentIndex(0);
    dlg->setDate(QDateTime(QDate(2026, 12, 28), QTime(10, 0)));
    dlg->m_textEdit->setPlainText(summary);
    dlg->show();
    QApplication::processEvents();
}

static bool waitForCondition(const std::function<bool()> &condition, int timeoutMs = 2000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs) {
        QTest::qWait(10);
    }
    return condition();
}

} // namespace

TEST(test_scheduledlg_quickadd, CtrlEnterTriggersDelayedSaveAndBlocksCancel)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("ctrl-enter-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    QSignalSpy updateSpy(dlg.data(), &CScheduleDlg::signalScheduleUpdate);
    QSignalSpy finishedSpy(dlg.data(), &QDialog::finished);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Ctrl+Enter delayed save"));

    ASSERT_TRUE(dlg->getButton(1)->isEnabled());
    QTest::keyClick(dlg->m_textEdit, Qt::Key_Return, Qt::NoModifier);
    QApplication::processEvents();
    EXPECT_EQ(g_createScheduleCalls, 0);

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Return, Qt::ControlModifier);
    ASSERT_EQ(g_createScheduleCalls, 1);
    ASSERT_NE(g_pendingCreateCallback, nullptr);
    EXPECT_TRUE(dlg->m_quickAddSaving);
    EXPECT_FALSE(dlg->getButton(0)->isEnabled());
    EXPECT_FALSE(dlg->getButton(1)->isEnabled());
    EXPECT_FALSE(dlg->m_textEdit->isEnabled());
    EXPECT_FALSE(dlg->m_accountComBox->isEnabled());
    EXPECT_FALSE(dlg->m_typeComBox->isEnabled());
    EXPECT_FALSE(dlg->m_solarRadioBtn->isEnabled());
    EXPECT_FALSE(dlg->m_lunarRadioBtn->isEnabled());
    EXPECT_FALSE(dlg->m_allDayCheckbox->isEnabled());
    EXPECT_FALSE(dlg->m_beginDateEdit->isEnabled());
    EXPECT_FALSE(dlg->m_beginTimeEdit->isEnabled());
    EXPECT_FALSE(dlg->m_endDateEdit->isEnabled());
    EXPECT_FALSE(dlg->m_endTimeEdit->isEnabled());
    EXPECT_FALSE(dlg->m_rmindCombox->isEnabled());
    EXPECT_FALSE(dlg->m_beginrepeatCombox->isEnabled());
    EXPECT_FALSE(dlg->m_endrepeatCombox->isEnabled());

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Enter, Qt::ControlModifier);
    dlg->slotBtClick(0, QStringLiteral("Cancel"));
    dlg->reject();
    dlg->close();
    QApplication::processEvents();
    EXPECT_EQ(g_createScheduleCalls, 1);
    EXPECT_FALSE(dlg.isNull());
    EXPECT_TRUE(dlg->isVisible());

    CallbackFunc callback = g_pendingCreateCallback;
    g_pendingCreateCallback = nullptr;
    CallMessge reply;
    reply.code = 0;
    reply.msg = QStringLiteral("created-schedule-id");
    callback(reply);

    ASSERT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
    EXPECT_EQ(updateSpy.count(), 1);
    EXPECT_EQ(finishedSpy.count(), 1);
    if (finishedSpy.count() == 1) {
        EXPECT_EQ(finishedSpy.at(0).at(0).toInt(), static_cast<int>(QDialog::Accepted));
    }
}

TEST(test_scheduledlg_quickadd, DelayedQuickAddFailureRestoresControls)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("failure-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    QSignalSpy updateSpy(dlg.data(), &CScheduleDlg::signalScheduleUpdate);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Delayed failure"));
    ASSERT_TRUE(dlg->getButton(1)->isEnabled());

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Enter, Qt::ControlModifier);
    ASSERT_EQ(g_createScheduleCalls, 1);
    ASSERT_NE(g_pendingCreateCallback, nullptr);
    EXPECT_TRUE(dlg->m_quickAddSaving);

    CallbackFunc callback = g_pendingCreateCallback;
    g_pendingCreateCallback = nullptr;
    CallMessge reply;
    reply.code = 1;
    callback(reply);
    QApplication::processEvents();

    EXPECT_FALSE(dlg.isNull());
    EXPECT_TRUE(dlg->isVisible());
    EXPECT_FALSE(dlg->m_quickAddSaving);
    EXPECT_TRUE(dlg->getButton(0)->isEnabled());
    EXPECT_TRUE(dlg->getButton(1)->isEnabled());
    EXPECT_TRUE(dlg->m_textEdit->isEnabled());
    EXPECT_TRUE(dlg->m_accountComBox->isEnabled());
    EXPECT_TRUE(dlg->m_typeComBox->isEnabled());
    EXPECT_TRUE(dlg->m_beginDateEdit->isEnabled());
    EXPECT_TRUE(dlg->m_beginTimeEdit->isEnabled());
    EXPECT_EQ(updateSpy.count(), 0);

    dlg->close();
    QApplication::processEvents();
    EXPECT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
}

TEST(test_scheduledlg_quickadd, EmptyScheduleIDIsTreatedAsFailure)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("empty-id-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    QSignalSpy updateSpy(dlg.data(), &CScheduleDlg::signalScheduleUpdate);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Empty ID failure"));
    ASSERT_TRUE(dlg->getButton(1)->isEnabled());

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Enter, Qt::ControlModifier);
    ASSERT_EQ(g_createScheduleCalls, 1);
    ASSERT_NE(g_pendingCreateCallback, nullptr);

    CallbackFunc callback = g_pendingCreateCallback;
    g_pendingCreateCallback = nullptr;
    CallMessge reply;
    reply.code = 0;
    reply.msg = QString();
    callback(reply);
    QApplication::processEvents();

    EXPECT_FALSE(dlg.isNull());
    EXPECT_TRUE(dlg->isVisible());
    EXPECT_FALSE(dlg->m_quickAddSaving);
    EXPECT_TRUE(dlg->getButton(0)->isEnabled());
    EXPECT_TRUE(dlg->getButton(1)->isEnabled());
    EXPECT_TRUE(dlg->m_textEdit->isEnabled());
    EXPECT_EQ(updateSpy.count(), 0);

    dlg->close();
    QApplication::processEvents();
    EXPECT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
}

TEST(test_scheduledlg_quickadd, DelayedQuickAddFailureDoesNotEnableInvalidForm)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("invalid-form-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Delayed failure invalid form"));
    ASSERT_TRUE(dlg->getButton(1)->isEnabled());

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Enter, Qt::ControlModifier);
    ASSERT_EQ(g_createScheduleCalls, 1);
    ASSERT_NE(g_pendingCreateCallback, nullptr);
    ASSERT_TRUE(dlg->m_quickAddSaving);

    // Simulate the user clearing the form while the save is in flight.
    dlg->m_textEdit->setPlainText(QStringLiteral("   "));
    CallbackFunc callback = g_pendingCreateCallback;
    g_pendingCreateCallback = nullptr;
    CallMessge reply;
    reply.code = 1;
    callback(reply);
    QApplication::processEvents();

    EXPECT_FALSE(dlg.isNull());
    EXPECT_FALSE(dlg->m_quickAddSaving);
    EXPECT_TRUE(dlg->getButton(0)->isEnabled());
    EXPECT_FALSE(dlg->getButton(1)->isEnabled());

    dlg->close();
    QApplication::processEvents();
    EXPECT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
}

TEST(test_scheduledlg_quickadd, NonQuickAddCreateJobTypeFailureKeepsDialogOpen)
{
    ScopedCreateJobTypeStub typeStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("non-quickadd-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);

    dlg->m_accountItem = accountItem;
    dlg->m_typeComBox->updateJobType(accountItem);
    dlg->m_typeComBox->setEditable(true);
    dlg->m_typeComBox->setEditText(QStringLiteral("New Type"));
    dlg->setDate(QDateTime(QDate(2026, 12, 28), QTime(10, 0)));
    dlg->m_textEdit->setPlainText(QStringLiteral("Non quick add type failure"));
    dlg->show();
    QApplication::processEvents();

    ASSERT_FALSE(dlg->m_isQuickAdd);
    ASSERT_NE(dlg->m_typeComBox->lineEdit(), nullptr);
    ASSERT_TRUE(dlg->getButton(1)->isEnabled());

    dlg->slotBtClick(1, QStringLiteral("Save"));
    ASSERT_EQ(g_createJobTypeCalls, 1);
    ASSERT_NE(g_pendingCreateJobTypeCallback, nullptr);

    CallbackFunc callback = g_pendingCreateJobTypeCallback;
    g_pendingCreateJobTypeCallback = nullptr;
    CallMessge reply;
    reply.code = 1;
    callback(reply);
    QApplication::processEvents();

    EXPECT_TRUE(dlg->m_bCanCreateType);
    EXPECT_FALSE(dlg.isNull());
    EXPECT_TRUE(dlg->isVisible());

    dlg->close();
    QApplication::processEvents();
    EXPECT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
}

TEST(test_scheduledlg_quickadd, DestroyedDialogBeforeDelayedReplyDoesNotCrash)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("destroyed-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Destroyed before reply"));
    ASSERT_TRUE(dlg->getButton(1)->isEnabled());

    QTest::keyClick(dlg->m_textEdit, Qt::Key_Return, Qt::ControlModifier);
    ASSERT_EQ(g_createScheduleCalls, 1);
    ASSERT_NE(g_pendingCreateCallback, nullptr);

    CallbackFunc callback = g_pendingCreateCallback;
    g_pendingCreateCallback = nullptr;
    delete dlg.data();
    EXPECT_TRUE(dlg.isNull());
    CallMessge reply;
    reply.code = 0;
    callback(reply);
    QTest::qWait(20);
    SUCCEED();
}

TEST(test_scheduledlg_quickadd, CancelBeforeSaveDoesNotPersist)
{
    ScopedCreateScheduleStub createStub;
    const AccountItem::Ptr accountItem = makeTestAccountItem(QStringLiteral("cancel-account"));
    QPointer<CScheduleDlg> dlg = new CScheduleDlg(1, nullptr, false);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    prepareQuickAddDialog(dlg.data(), accountItem, QStringLiteral("Cancel before save"));
    ASSERT_TRUE(dlg->getButton(0)->isEnabled());

    QTest::mouseClick(dlg->getButton(0), Qt::LeftButton);
    ASSERT_TRUE(waitForCondition([&]() { return dlg.isNull(); }, 1000));
    EXPECT_EQ(g_createScheduleCalls, 0);
}
