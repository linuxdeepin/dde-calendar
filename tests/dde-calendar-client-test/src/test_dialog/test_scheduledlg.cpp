// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_scheduledlg.h"

#include "../dialog_stub.h"

#include <QEvent>
#include <QApplication>
#include <QShowEvent>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QDateTime>
#include <QDate>

#include "accountmanager.h"
#include "accountitem.h"
#include "daccount.h"

static void stub_resize(void *) {}

static void setResizeStub(Stub &stub)
{
    typedef void (*fptr_resize)(CScheduleDlg *);
    fptr_resize p_resize = (fptr_resize)(&CScheduleDlg::resize);
    stub.set(p_resize, stub_resize);
}

test_scheduledlg::test_scheduledlg()
{
    mScheduleDlg = new CScheduleDlg(1);
}

test_scheduledlg::~test_scheduledlg()
{
    delete mScheduleDlg;
    mScheduleDlg = nullptr;
}

// CScheduleDlg(int type)
TEST_F(test_scheduledlg, Constructor)
{
    CScheduleDlg dlg(1);
    CScheduleDlg dlg2(0);
}

// ~CScheduleDlg()
TEST_F(test_scheduledlg, Destructor)
{
    CScheduleDlg *dlg = new CScheduleDlg(1);
    delete dlg;
}

// void CScheduleDlg::initUI()
TEST_F(test_scheduledlg, initUI)
{
    mScheduleDlg->initUI();
}

// void CScheduleDlg::initConnection()
TEST_F(test_scheduledlg, initConnection)
{
    mScheduleDlg->initConnection();
}

// void CScheduleDlg::initDateEdit()
TEST_F(test_scheduledlg, initDateEdit)
{
    mScheduleDlg->initDateEdit();
}

// void CScheduleDlg::initJobTypeComboBox()
TEST_F(test_scheduledlg, initJobTypeComboBox)
{
    GTEST_SKIP() << "Requires gAccountManager->getAccountItemByAccountId()";
}

// void CScheduleDlg::initRmindRpeatUI()
TEST_F(test_scheduledlg, initRmindRpeatUI)
{
    GTEST_SKIP() << "Requires m_scheduleDataInfo set via setData()";
}

// void CScheduleDlg::setTheMe(const int type)
TEST_F(test_scheduledlg, setTheMe)
{
    mScheduleDlg->setTheMe(1);
    mScheduleDlg->setTheMe(2);
}

// void CScheduleDlg::setWidgetEnabled(bool enabled)
TEST_F(test_scheduledlg, setWidgetEnabled)
{
    mScheduleDlg->setWidgetEnabled(true);
    mScheduleDlg->setWidgetEnabled(false);
}

// void CScheduleDlg::setAllDay(bool flag)
TEST_F(test_scheduledlg, setAllDay)
{
    mScheduleDlg->setAllDay(true);
    mScheduleDlg->setAllDay(false);
}

// void CScheduleDlg::setOkBtnEnabled()
TEST_F(test_scheduledlg, setOkBtnEnabled)
{
    mScheduleDlg->setOkBtnEnabled();
}

// void CScheduleDlg::setShowState(bool isLunar)
TEST_F(test_scheduledlg, setShowState)
{
    mScheduleDlg->setShowState(true);
    mScheduleDlg->setShowState(false);
}

// void CScheduleDlg::setTabFouseOrder()
TEST_F(test_scheduledlg, setTabFouseOrder)
{
    mScheduleDlg->setTabFouseOrder();
}

// void CScheduleDlg::setData(const DSchedule::Ptr &info)
TEST_F(test_scheduledlg, setData)
{
    GTEST_SKIP() << "Requires gAccountManager->getLocalAccountItem()";
}

// void CScheduleDlg::setDate(const QDateTime &date)
TEST_F(test_scheduledlg, setDate)
{
    QDateTime dt = QDateTime::currentDateTime();
    mScheduleDlg->setDate(dt);
}

// bool CScheduleDlg::isShowLunar()
TEST_F(test_scheduledlg, isShowLunar)
{
    mScheduleDlg->isShowLunar();
}

// bool CScheduleDlg::canWriteCurrentCalDavCollection() const
TEST_F(test_scheduledlg, canWriteCurrentCalDavCollection)
{
    EXPECT_TRUE(mScheduleDlg->canWriteCurrentCalDavCollection());
}

// bool CScheduleDlg::clickOkBtn()
TEST_F(test_scheduledlg, clickOkBtn)
{
    EXPECT_FALSE(mScheduleDlg->clickOkBtn());
}

// bool CScheduleDlg::selectScheduleType()
TEST_F(test_scheduledlg, selectScheduleType)
{
    GTEST_SKIP() << "Requires m_accountItem and createSchedule()";
}

// void CScheduleDlg::createSchedule(const QString &id)
TEST_F(test_scheduledlg, createSchedule)
{
    GTEST_SKIP() << "Requires m_accountItem and CScheduleOperation";
}

// void CScheduleDlg::resetColor(AccountItem::Ptr accountItem)
TEST_F(test_scheduledlg, resetColor)
{
    GTEST_SKIP() << "Requires CConfigSettings::getInstance()";
}

// void CScheduleDlg::resize()
TEST_F(test_scheduledlg, resize)
{
    GTEST_SKIP() << "Requires gAccountManager->getIsSupportUid()";
}

// void CScheduleDlg::slotBtClick(int buttonIndex, const QString &buttonName)
TEST_F(test_scheduledlg, slotBtClick)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    mScheduleDlg->slotBtClick(0, "ok");
    mScheduleDlg->slotBtClick(1, "ok");
}

// void CScheduleDlg::slotTextChange()
TEST_F(test_scheduledlg, slotTextChange)
{
    mScheduleDlg->slotTextChange();
}

// void CScheduleDlg::slotendrepeatTextchange()
TEST_F(test_scheduledlg, slotendrepeatTextchange)
{
    mScheduleDlg->slotendrepeatTextchange();
}

// void CScheduleDlg::slotBDateEidtInfo(const QDate &date)
TEST_F(test_scheduledlg, slotBDateEidtInfo)
{
    mScheduleDlg->slotBDateEidtInfo(QDate::currentDate());
    mScheduleDlg->slotBDateEidtInfo(QDate::currentDate().addDays(1));
}

// void CScheduleDlg::slotBeginTimeChange()
TEST_F(test_scheduledlg, slotBeginTimeChange)
{
    mScheduleDlg->slotBeginTimeChange();
}

// void CScheduleDlg::slotEndDateChange(const QDate &date)
TEST_F(test_scheduledlg, slotEndDateChange)
{
    mScheduleDlg->slotEndDateChange(QDate::currentDate());
}

// void CScheduleDlg::slotEndTimeChange()
TEST_F(test_scheduledlg, slotEndTimeChange)
{
    mScheduleDlg->slotEndTimeChange();
}

// void CScheduleDlg::slotallDayStateChanged(int state)
TEST_F(test_scheduledlg, slotallDayStateChanged)
{
    mScheduleDlg->slotallDayStateChanged(0);
    mScheduleDlg->slotallDayStateChanged(1);
}

// void CScheduleDlg::slotbRpeatactivated(int index)
TEST_F(test_scheduledlg, slotbRpeatactivated)
{
    Stub stub;
    setResizeStub(stub);
    mScheduleDlg->slotbRpeatactivated(0);
    mScheduleDlg->slotbRpeatactivated(1);
}

// void CScheduleDlg::sloteRpeatactivated(int index)
TEST_F(test_scheduledlg, sloteRpeatactivated)
{
    mScheduleDlg->sloteRpeatactivated(0);
    mScheduleDlg->sloteRpeatactivated(1);
    mScheduleDlg->sloteRpeatactivated(2);
}

// void CScheduleDlg::slotTypeRpeatactivated(int index)
TEST_F(test_scheduledlg, slotTypeRpeatactivated)
{
    Stub stub;
    setResizeStub(stub);
    mScheduleDlg->slotTypeRpeatactivated(0);
    mScheduleDlg->slotTypeRpeatactivated(1);
}

// void CScheduleDlg::slotBtnAddItemClicked()
TEST_F(test_scheduledlg, slotBtnAddItemClicked)
{
    Stub stub;
    setResizeStub(stub);
    mScheduleDlg->slotBtnAddItemClicked();
}

// void CScheduleDlg::slotJobComboBoxEditingFinished()
TEST_F(test_scheduledlg, slotJobComboBoxEditingFinished)
{
    mScheduleDlg->m_typeComBox->setEditable(true);
    mScheduleDlg->slotJobComboBoxEditingFinished();
}

// void CScheduleDlg::slotTypeEditTextChanged(const QString &text)
TEST_F(test_scheduledlg, slotTypeEditTextChanged)
{
    mScheduleDlg->slotTypeEditTextChanged("test");
}

// void CScheduleDlg::slotAccountStateChange()
TEST_F(test_scheduledlg, slotAccountStateChange)
{
    mScheduleDlg->slotAccountStateChange();
}

// void CScheduleDlg::slotAccountUpdate()
TEST_F(test_scheduledlg, slotAccountUpdate)
{
    Stub stub;
    typedef void (*fptr_initJobType)(CScheduleDlg *);
    fptr_initJobType p_initJobType = (fptr_initJobType)(&CScheduleDlg::initJobTypeComboBox);
    stub.set(p_initJobType, stub_resize);
    mScheduleDlg->slotAccountUpdate();
}

// PMS: https://pms.uniontech.com/bug-view-385353.html  commit: 08084873
// PMS: https://pms.uniontech.com/bug-view-386769.html  commit: 8263b6c6
// Bug: UnionID accounts showed "UOS ID" (displayName) instead of accountName in dropdown
// Fix (385353): slotAccountUpdate() uses displayName() for non-Local accounts
// Fix (386769): slotAccountUpdate() now uses accountName() for UnionID accounts
//                (displayName stores UOSID system username, not control center account name)
TEST_F(test_scheduledlg, BUG385353_UnionIDDisplayNameInDropdown)
{
    AccountManager *mgr = AccountManager::getInstance();

    DAccount::Ptr unionAccount(new DAccount(DAccount::Account_UnionID));
    unionAccount->setAccountID("union-bug385353");
    unionAccount->setAccountName("UnionAccount385353");
    unionAccount->setDisplayName("张三的日历");
    unionAccount->setDbusPath("/com/deepin/dataserver/Calendar/Union");
    unionAccount->setDbusInterface("com.deepin.dataserver.Calendar.Union");
    AccountItem::Ptr unionItem(new AccountItem(unionAccount, mgr));
    mgr->m_unionAccountItem = unionItem;

    DAccount::Ptr localAccount(new DAccount(DAccount::Account_Local));
    localAccount->setAccountID("local-bug385353");
    localAccount->setAccountName("LocalAccount385353");
    localAccount->setDisplayName("My Local");
    localAccount->setDbusPath("/com/deepin/dataserver/Calendar/Local");
    localAccount->setDbusInterface("com.deepin.dataserver.Calendar.Local");
    AccountItem::Ptr localItem(new AccountItem(localAccount, mgr));
    mgr->m_localAccountItem = localItem;

    Stub stub;
    typedef void (*fptr_initJobType)(CScheduleDlg *);
    fptr_initJobType p_initJobType = (fptr_initJobType)(&CScheduleDlg::initJobTypeComboBox);
    stub.set(p_initJobType, stub_resize);

    mScheduleDlg->slotAccountUpdate();

    bool foundUnion = false;
    bool foundLocal = false;
    for (int i = 0; i < mScheduleDlg->m_accountComBox->count(); ++i) {
        QString label = mScheduleDlg->m_accountComBox->itemText(i);
        QString id = mScheduleDlg->m_accountComBox->itemData(i).toString();
        if (id == "union-bug385353") {
            // After fix 386769: UnionID accounts use accountName(), not displayName()
            EXPECT_EQ(label.toStdString(), "UnionAccount385353");
            EXPECT_NE(label.toStdString(), "张三的日历");
            EXPECT_NE(label.toStdString(), "UOS ID");
            foundUnion = true;
        }
        if (id == "local-bug385353") {
            EXPECT_EQ(label.toStdString(), "Local calendar");
            foundLocal = true;
        }
    }
    EXPECT_TRUE(foundUnion);
    EXPECT_TRUE(foundLocal);

    mgr->m_unionAccountItem.clear();
    mgr->m_localAccountItem.clear();
}

// PMS: https://pms.uniontech.com/bug-view-386769.html  commit: 8263b6c6
// Verify that UnionID accounts display accountName() (control center account name)
// rather than displayName() (UOSID system username) in the schedule dialog dropdown.
// This test uses distinct values for accountName and displayName to ensure the
// correct one is selected.
TEST_F(test_scheduledlg, BUG386769_UnionIDAccountNameInDropdown)
{
    AccountManager *mgr = AccountManager::getInstance();

    DAccount::Ptr unionAccount(new DAccount(DAccount::Account_UnionID));
    unionAccount->setAccountID("union-386769");
    unionAccount->setAccountName("ControlCenterUser");
    unionAccount->setDisplayName("UOSIDSystemName");
    unionAccount->setDbusPath("/com/deepin/dataserver/Calendar/Union");
    unionAccount->setDbusInterface("com.deepin.dataserver.Calendar.Union");
    AccountItem::Ptr unionItem(new AccountItem(unionAccount, mgr));
    mgr->m_unionAccountItem = unionItem;

    DAccount::Ptr localAccount(new DAccount(DAccount::Account_Local));
    localAccount->setAccountID("local-386769");
    localAccount->setAccountName("LocalAccount386769");
    localAccount->setDisplayName("Local Display");
    localAccount->setDbusPath("/com/deepin/dataserver/Calendar/Local");
    localAccount->setDbusInterface("com.deepin.dataserver.Calendar.Local");
    AccountItem::Ptr localItem(new AccountItem(localAccount, mgr));
    mgr->m_localAccountItem = localItem;

    Stub stub;
    typedef void (*fptr_initJobType)(CScheduleDlg *);
    fptr_initJobType p_initJobType = (fptr_initJobType)(&CScheduleDlg::initJobTypeComboBox);
    stub.set(p_initJobType, stub_resize);

    mScheduleDlg->slotAccountUpdate();

    bool foundUnion = false;
    bool foundLocal = false;
    for (int i = 0; i < mScheduleDlg->m_accountComBox->count(); ++i) {
        QString label = mScheduleDlg->m_accountComBox->itemText(i);
        QString id = mScheduleDlg->m_accountComBox->itemData(i).toString();
        if (id == "union-386769") {
            EXPECT_EQ(label.toStdString(), "ControlCenterUser");
            EXPECT_NE(label.toStdString(), "UOSIDSystemName");
            foundUnion = true;
        }
        if (id == "local-386769") {
            EXPECT_EQ(label.toStdString(), "Local calendar");
            foundLocal = true;
        }
    }
    EXPECT_TRUE(foundUnion);
    EXPECT_TRUE(foundLocal);

    mgr->m_unionAccountItem.clear();
    mgr->m_localAccountItem.clear();
}

// PMS: https://pms.uniontech.com/bug-view-386769.html  commit: 8263b6c6
// Verify that Local accounts always display "Local calendar" regardless of
// accountName/displayName values, and that the dropdown order is
// Local first, then UnionID.
TEST_F(test_scheduledlg, BUG386769_AccountDropdownOrderAndLocalLabel)
{
    AccountManager *mgr = AccountManager::getInstance();

    DAccount::Ptr localAccount(new DAccount(DAccount::Account_Local));
    localAccount->setAccountID("local-order-386769");
    localAccount->setAccountName("ShouldNotAppear");
    localAccount->setDisplayName("ShouldNotAppearEither");
    localAccount->setDbusPath("/com/deepin/dataserver/Calendar/Local");
    localAccount->setDbusInterface("com.deepin.dataserver.Calendar.Local");
    AccountItem::Ptr localItem(new AccountItem(localAccount, mgr));
    mgr->m_localAccountItem = localItem;

    DAccount::Ptr unionAccount(new DAccount(DAccount::Account_UnionID));
    unionAccount->setAccountID("union-order-386769");
    unionAccount->setAccountName("UnionOrderAccount");
    unionAccount->setDisplayName("UnionDisplay");
    unionAccount->setDbusPath("/com/deepin/dataserver/Calendar/Union");
    unionAccount->setDbusInterface("com.deepin.dataserver.Calendar.Union");
    AccountItem::Ptr unionItem(new AccountItem(unionAccount, mgr));
    mgr->m_unionAccountItem = unionItem;

    Stub stub;
    typedef void (*fptr_initJobType)(CScheduleDlg *);
    fptr_initJobType p_initJobType = (fptr_initJobType)(&CScheduleDlg::initJobTypeComboBox);
    stub.set(p_initJobType, stub_resize);

    mScheduleDlg->slotAccountUpdate();

    // Local should be first (added before UnionID per slotAccountUpdate ordering)
    ASSERT_GE(mScheduleDlg->m_accountComBox->count(), 2);
    EXPECT_EQ(mScheduleDlg->m_accountComBox->itemText(0).toStdString(), "Local calendar");
    EXPECT_EQ(mScheduleDlg->m_accountComBox->itemData(0).toString().toStdString(), "local-order-386769");

    // UnionID should be second, showing accountName() not displayName()
    EXPECT_EQ(mScheduleDlg->m_accountComBox->itemText(1).toStdString(), "UnionOrderAccount");
    EXPECT_EQ(mScheduleDlg->m_accountComBox->itemData(1).toString().toStdString(), "union-order-386769");

    mgr->m_unionAccountItem.clear();
    mgr->m_localAccountItem.clear();
}

// PMS: https://pms.uniontech.com/bug-view-386769.html  commit: 8263b6c6
// Verify that slotAccountUpdate preserves the previously selected account
// by restoring the combo box current index via previousAccountID.
TEST_F(test_scheduledlg, BUG386769_PreserveSelectedAccountOnUpdate)
{
    AccountManager *mgr = AccountManager::getInstance();

    DAccount::Ptr localAccount(new DAccount(DAccount::Account_Local));
    localAccount->setAccountID("local-preserve-386769");
    localAccount->setAccountName("LocalPreserve");
    localAccount->setDisplayName("Local Display");
    localAccount->setDbusPath("/com/deepin/dataserver/Calendar/Local");
    localAccount->setDbusInterface("com.deepin.dataserver.Calendar.Local");
    AccountItem::Ptr localItem(new AccountItem(localAccount, mgr));
    mgr->m_localAccountItem = localItem;

    DAccount::Ptr unionAccount(new DAccount(DAccount::Account_UnionID));
    unionAccount->setAccountID("union-preserve-386769");
    unionAccount->setAccountName("UnionPreserve");
    unionAccount->setDisplayName("Union Display");
    unionAccount->setDbusPath("/com/deepin/dataserver/Calendar/Union");
    unionAccount->setDbusInterface("com.deepin.dataserver.Calendar.Union");
    AccountItem::Ptr unionItem(new AccountItem(unionAccount, mgr));
    mgr->m_unionAccountItem = unionItem;

    Stub stub;
    typedef void (*fptr_initJobType)(CScheduleDlg *);
    fptr_initJobType p_initJobType = (fptr_initJobType)(&CScheduleDlg::initJobTypeComboBox);
    stub.set(p_initJobType, stub_resize);

    // First update populates the combo box
    mScheduleDlg->slotAccountUpdate();

    // Select the UnionID account (index 1)
    mScheduleDlg->m_accountComBox->setCurrentIndex(1);
    QString selectedId = mScheduleDlg->m_accountComBox->currentData().toString();
    EXPECT_EQ(selectedId.toStdString(), "union-preserve-386769");

    // Second update should preserve the selection
    mScheduleDlg->slotAccountUpdate();
    QString currentId = mScheduleDlg->m_accountComBox->currentData().toString();
    EXPECT_EQ(currentId.toStdString(), "union-preserve-386769");

    mgr->m_unionAccountItem.clear();
    mgr->m_localAccountItem.clear();
}

// void CScheduleDlg::slotAccoutBoxActivated(const QString &accountID)
TEST_F(test_scheduledlg, slotAccoutBoxActivated)
{
    GTEST_SKIP() << "Requires gAccountManager->getAccountItemByAccountId()";
}

// void CScheduleDlg::slotRadioBtnClicked(int btnId)
TEST_F(test_scheduledlg, slotRadioBtnClicked)
{
    Stub stub;
    setResizeStub(stub);
    mScheduleDlg->slotRadioBtnClicked(0);
    mScheduleDlg->slotRadioBtnClicked(1);
}

// void CScheduleDlg::updateDateTimeFormat()
TEST_F(test_scheduledlg, updateDateTimeFormat)
{
    mScheduleDlg->updateDateTimeFormat();
}

// void CScheduleDlg::updateIsOneMoreDay(const QDateTime &begin, const QDateTime &end)
TEST_F(test_scheduledlg, updateIsOneMoreDay)
{
    QDateTime begin = QDateTime::currentDateTime();
    mScheduleDlg->updateIsOneMoreDay(begin, begin.addDays(2));
    mScheduleDlg->updateIsOneMoreDay(begin, begin.addSecs(3600));
}

// void CScheduleDlg::updateEndTimeList(const QTime &begin, bool isShowTimeInterval)
TEST_F(test_scheduledlg, updateEndTimeList)
{
    mScheduleDlg->updateEndTimeList(QTime(10, 0), true);
    mScheduleDlg->updateEndTimeList(QTime(10, 0), false);
}

// void CScheduleDlg::updateEndTimeListAndTimeDiff(const QDateTime &begin, const QDateTime &end)
TEST_F(test_scheduledlg, updateEndTimeListAndTimeDiff)
{
    QDateTime begin = QDateTime::currentDateTime();
    mScheduleDlg->updateEndTimeListAndTimeDiff(begin, begin.addSecs(3600));
}

// void CScheduleDlg::updateRepeatCombox(bool isLunar)
TEST_F(test_scheduledlg, updateRepeatCombox)
{
    Stub stub;
    setResizeStub(stub);
    mScheduleDlg->updateRepeatCombox(true);
    mScheduleDlg->updateRepeatCombox(false);
}

// void CScheduleDlg::showEvent(QShowEvent *event)
TEST_F(test_scheduledlg, showEvent)
{
    Stub stub;
    setResizeStub(stub);
    QShowEvent event;
    QApplication::sendEvent(mScheduleDlg, &event);
}

// void CScheduleDlg::closeEvent(QCloseEvent *event)
TEST_F(test_scheduledlg, closeEvent)
{
    QCloseEvent event;
    QApplication::sendEvent(mScheduleDlg, &event);
}

// bool CScheduleDlg::eventFilter(QObject *watched, QEvent *event)
TEST_F(test_scheduledlg, eventFilter)
{
    QKeyEvent keyReturn(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    EXPECT_TRUE(mScheduleDlg->eventFilter(mScheduleDlg->m_textEdit, &keyReturn));

    QKeyEvent keyTab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    EXPECT_TRUE(mScheduleDlg->eventFilter(mScheduleDlg->m_textEdit, &keyTab));

    QKeyEvent keyA(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
    mScheduleDlg->eventFilter(mScheduleDlg->m_textEdit, &keyA);
}

// void CScheduleDlg::changeEvent(QEvent *event)
TEST_F(test_scheduledlg, changeEvent)
{
    QEvent event(QEvent::FontChange);
    QApplication::sendEvent(mScheduleDlg, &event);
}

// void CScheduleDlg::signalLogout(DAccount::Type type)
TEST_F(test_scheduledlg, signalLogout)
{
    GTEST_SKIP() << "Requires gUosAccountItem (gAccountManager->getUnionAccountItem())";
}
