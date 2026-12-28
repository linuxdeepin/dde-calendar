// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_searchfilterwidget.h"

#include "constants.h"

#include <QTest>
#include <QSignalSpy>
#include <QDate>
#include <QCoreApplication>
#include <QLayout>

test_searchfilterwidget::test_searchfilterwidget()
{
}

test_searchfilterwidget::~test_searchfilterwidget()
{
}

void test_searchfilterwidget::SetUp()
{
    mFilterWidget = new SearchFilterWidget();
}

void test_searchfilterwidget::TearDown()
{
    delete mFilterWidget;
    mFilterWidget = nullptr;
}

// ==================== SearchFilter struct tests ====================

// Default filter should be "default"
TEST_F(test_searchfilterwidget, SearchFilter_isDefault_Default)
{
    SearchFilter f;
    f.reset();
    EXPECT_TRUE(f.isDefault());
}

// Non-default objectType should not be default
TEST_F(test_searchfilterwidget, SearchFilter_isDefault_ObjectTypeChanged)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    EXPECT_FALSE(f.isDefault());
}

// Non-default timeRange should not be default
TEST_F(test_searchfilterwidget, SearchFilter_isDefault_TimeRangeChanged)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Today;
    EXPECT_FALSE(f.isDefault());
}

// Missing account type should not be default
TEST_F(test_searchfilterwidget, SearchFilter_isDefault_MissingAccount)
{
    SearchFilter f;
    f.reset();
    f.selectedAccountTypes.remove(DAccount::Account_CalDav);
    EXPECT_FALSE(f.isDefault());
}

// Reset should restore defaults
TEST_F(test_searchfilterwidget, SearchFilter_reset)
{
    SearchFilter f;
    f.objectType = SearchFilter::ScheduleOnly;
    f.timeRange = SearchFilter::OneWeek;
    f.selectedAccountTypes.clear();
    f.selectedAccountTypes.insert(DAccount::Account_Local);
    f.customStart = QDate(2020, 1, 1);
    f.customEnd = QDate(2020, 12, 31);

    f.reset();

    EXPECT_EQ(f.objectType, SearchFilter::All);
    EXPECT_EQ(f.timeRange, SearchFilter::Unlimited);
    EXPECT_FALSE(f.customStart.isValid());
    EXPECT_FALSE(f.customEnd.isValid());
    EXPECT_EQ(f.selectedAccountTypes.size(), 3);
    EXPECT_TRUE(f.isDefault());
}

// Unlimited range should cover the full supported history/future span (1900-2100)
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_Unlimited)
{
    SearchFilter f;
    f.reset();
    QDate start, end;
    f.computeDateRange(start, end);
    EXPECT_EQ(start, QDate(DDECalendar::QueryEarliestYear, 1, 1));
    EXPECT_EQ(end, QDate(DDECalendar::QueryLatestYear, 12, 31));
}

// Today range should produce today to today
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_Today)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Today;
    QDate start, end;
    f.computeDateRange(start, end);
    EXPECT_EQ(start, QDate::currentDate());
    EXPECT_EQ(end, QDate::currentDate());
}

// ThreeDays range
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_ThreeDays)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::ThreeDays;
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_EQ(start, today);
    EXPECT_EQ(end, today.addDays(3));
}

// OneWeek range
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_OneWeek)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::OneWeek;
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_EQ(start, today);
    EXPECT_EQ(end, today.addDays(7));
}

// OneMonth range
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_OneMonth)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::OneMonth;
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_EQ(start, today);
    EXPECT_EQ(end, today.addMonths(1));
}

// OneYear range
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_OneYear)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::OneYear;
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_EQ(start, today);
    EXPECT_EQ(end, today.addYears(1));
}

// Custom range should use customStart/customEnd
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_Custom)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2020, 1, 1);
    f.customEnd = QDate(2021, 6, 15);
    QDate start, end;
    f.computeDateRange(start, end);
    EXPECT_EQ(start, QDate(2020, 1, 1));
    EXPECT_EQ(end, QDate(2021, 6, 15));
}

// ==================== SearchFilterWidget tests ====================

// Constructor should not crash
TEST_F(test_searchfilterwidget, Constructor)
{
    EXPECT_NE(mFilterWidget, nullptr);
}

// Default filter should be default
TEST_F(test_searchfilterwidget, DefaultFilter_isDefault)
{
    SearchFilter f = mFilterWidget->filter();
    EXPECT_TRUE(f.isDefault());
}

// Reset should restore defaults
TEST_F(test_searchfilterwidget, Reset)
{
    SearchFilter f = mFilterWidget->filter();
    f.objectType = SearchFilter::FestivalOnly;
    mFilterWidget->setFilter(f);

    // Simulate reset button click
    QTest::mouseClick(mFilterWidget->findChild<DPushButton*>(), Qt::LeftButton);

    SearchFilter resetFilter = mFilterWidget->filter();
    EXPECT_TRUE(resetFilter.isDefault());
}

// Custom date validation: end before start should be invalid
TEST_F(test_searchfilterwidget, CustomDateValidation_EndBeforeStart)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2021, 6, 15);
    f.customEnd = QDate(2020, 1, 1);
    mFilterWidget->setFilter(f);

    EXPECT_FALSE(mFilterWidget->isFilterValid());
}

// Custom date validation: valid range should be valid
TEST_F(test_searchfilterwidget, CustomDateValidation_Valid)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2020, 1, 1);
    f.customEnd = QDate(2021, 6, 15);
    mFilterWidget->setFilter(f);

    EXPECT_TRUE(mFilterWidget->isFilterValid());
}

// Account deselect: no accounts selected should be invalid
TEST_F(test_searchfilterwidget, AccountDeselectDisable)
{
    SearchFilter f;
    f.reset();
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    EXPECT_FALSE(mFilterWidget->isFilterValid());
}

// Confirm button should be disabled when filter is invalid
TEST_F(test_searchfilterwidget, ConfirmButton_DisabledWhenInvalid)
{
    SearchFilter f;
    f.reset();
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    // findChild by objectName may not find button; use findChildren instead
    // findChild may not find by objectName, so search for the last DPushButton
    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_FALSE(confirm->isEnabled());
}

// Confirm button should be enabled when filter is valid
TEST_F(test_searchfilterwidget, ConfirmButton_EnabledWhenValid)
{
    SearchFilter f;
    f.reset();
    mFilterWidget->setFilter(f);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_TRUE(confirm->isEnabled());
}

// signalFilterConfirmed should be emitted on confirm click with valid filter
TEST_F(test_searchfilterwidget, ConfirmEmitsSignal)
{
    SearchFilter f;
    f.reset();
    mFilterWidget->setFilter(f);

    QSignalSpy spy(mFilterWidget, &SearchFilterWidget::signalFilterConfirmed);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    QTest::mouseClick(confirm, Qt::LeftButton);

    EXPECT_EQ(spy.count(), 1);
}

// setFilter should update internal state
TEST_F(test_searchfilterwidget, SetFilter_UpdatesState)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::ScheduleOnly;
    f.timeRange = SearchFilter::OneWeek;
    mFilterWidget->setFilter(f);

    SearchFilter retrieved = mFilterWidget->filter();
    EXPECT_EQ(retrieved.objectType, SearchFilter::ScheduleOnly);
    EXPECT_EQ(retrieved.timeRange, SearchFilter::OneWeek);
}

// FestivalOnly with empty accounts should be valid (festival ignores account filter)
TEST_F(test_searchfilterwidget, FestivalOnly_EmptyAccounts_Valid)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    EXPECT_TRUE(mFilterWidget->isFilterValid());
}

// FestivalOnly with empty accounts - confirm button should be enabled
TEST_F(test_searchfilterwidget, FestivalOnly_EmptyAccounts_ConfirmEnabled)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_TRUE(confirm->isEnabled());
}

// FestivalOnly signal should be emitted on confirm with empty accounts
TEST_F(test_searchfilterwidget, FestivalOnly_EmptyAccounts_ConfirmEmitsSignal)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    QSignalSpy spy(mFilterWidget, &SearchFilterWidget::signalFilterConfirmed);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    QTest::mouseClick(confirm, Qt::LeftButton);

    EXPECT_EQ(spy.count(), 1);
}

// ScheduleOnly with empty accounts should still be invalid
TEST_F(test_searchfilterwidget, ScheduleOnly_EmptyAccounts_Invalid)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::ScheduleOnly;
    f.selectedAccountTypes.clear();
    mFilterWidget->setFilter(f);

    EXPECT_FALSE(mFilterWidget->isFilterValid());
}

// ==================== Issue 4: Performance fix tests ====================

// Unlimited range must include dates more than five years in the past and future
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_UnlimitedFullHistory)
{
    SearchFilter f;
    f.reset();
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_LE(start, today.addYears(-6));
    EXPECT_GE(end, today.addYears(6));
    EXPECT_EQ(start, QDate(DDECalendar::QueryEarliestYear, 1, 1));
    EXPECT_EQ(end, QDate(DDECalendar::QueryLatestYear, 12, 31));
}

// Unlimited range should cover AC-01-1 (2 years ago and 1 year future)
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_UnlimitedCoversAC01)
{
    SearchFilter f;
    f.reset();
    QDate start, end;
    f.computeDateRange(start, end);
    QDate today = QDate::currentDate();
    EXPECT_LE(start, today.addYears(-2));
    EXPECT_GE(end, today.addYears(1));
}

// MaxSearchResultItems constant should be positive and reasonable
TEST_F(test_searchfilterwidget, MaxSearchResultItems_IsPositive)
{
    EXPECT_GT(CScheduleSearchView::MaxSearchResultItems, 0);
    EXPECT_LE(CScheduleSearchView::MaxSearchResultItems, 10000);
}

// ==================== Issue 6: Custom date signal connection tests ====================

// Changing custom start date should update confirm button state
TEST_F(test_searchfilterwidget, CustomDateEdit_StartDateChanged_UpdatesConfirmButton)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2020, 1, 1);
    f.customEnd = QDate(2021, 6, 15);
    mFilterWidget->setFilter(f);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_TRUE(confirm->isEnabled());

    // Change start date to after end date - confirm should be disabled
    QList<DDateEdit*> dateEdits = mFilterWidget->findChildren<DDateEdit*>();
    ASSERT_GE(dateEdits.size(), 2);
    dateEdits.first()->setDate(QDate(2022, 1, 1));

    EXPECT_FALSE(confirm->isEnabled());
}

// Changing custom end date should update confirm button state
TEST_F(test_searchfilterwidget, CustomDateEdit_EndDateChanged_UpdatesConfirmButton)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2020, 1, 1);
    f.customEnd = QDate(2021, 6, 15);
    mFilterWidget->setFilter(f);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_TRUE(confirm->isEnabled());

    // Change end date to before start date - confirm should be disabled
    QList<DDateEdit*> dateEdits = mFilterWidget->findChildren<DDateEdit*>();
    ASSERT_GE(dateEdits.size(), 2);
    dateEdits.last()->setDate(QDate(2019, 1, 1));

    EXPECT_FALSE(confirm->isEnabled());
}

// Changing custom dates from invalid to valid should re-enable confirm button
TEST_F(test_searchfilterwidget, CustomDateEdit_InvalidToValid_ReEnablesConfirmButton)
{
    SearchFilter f;
    f.reset();
    f.timeRange = SearchFilter::Custom;
    f.customStart = QDate(2022, 1, 1);
    f.customEnd = QDate(2020, 1, 1);
    mFilterWidget->setFilter(f);

    QList<DPushButton*> btns = mFilterWidget->findChildren<DPushButton*>();
    ASSERT_GE(btns.size(), 2);
    DPushButton *confirm = btns.last();
    EXPECT_FALSE(confirm->isEnabled());

    // Fix end date to be after start date - confirm should be enabled
    QList<DDateEdit*> dateEdits = mFilterWidget->findChildren<DDateEdit*>();
    ASSERT_GE(dateEdits.size(), 2);
    dateEdits.last()->setDate(QDate(2023, 1, 1));

    EXPECT_TRUE(confirm->isEnabled());
}

// ==================== DTK native filter UI structure / interaction tests ====================

// Native DTK control structure should be present
TEST_F(test_searchfilterwidget, NativeControls_Present)
{
    EXPECT_NE(mFilterWidget->findChild<DButtonBox *>("ObjectTypeButtonBox"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DComboBox *>("AccountFilterCombo"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DComboBox *>("TimeRangeCombo"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DLabel *>("SearchFilterTitle"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DHorizontalLine *>("SearchFilterHeaderLine"), nullptr);
    EXPECT_NE(mFilterWidget->findChild<DHorizontalLine *>("SearchFilterFooterLine"), nullptr);
}

// Time range combo should expose the full reference wording
TEST_F(test_searchfilterwidget, TimeRangeCombo_FullLabels)
{
    DComboBox *combo = mFilterWidget->findChild<DComboBox *>("TimeRangeCombo");
    ASSERT_NE(combo, nullptr);
    EXPECT_EQ(combo->count(), 7);
    EXPECT_EQ(combo->itemText(SearchFilter::Unlimited), QStringLiteral("Unlimited (all history and future)"));
    EXPECT_EQ(combo->itemText(SearchFilter::Today), QStringLiteral("Today"));
    EXPECT_EQ(combo->itemText(SearchFilter::Custom), QStringLiteral("Custom"));
}

// Default account filter: all account checkboxes checked, select-all checked, summary is non-empty
TEST_F(test_searchfilterwidget, AccountRows_DefaultAllSelectedAndSummary)
{
    QList<DCheckBox *> accountChecks;
    for (DCheckBox *cb : mFilterWidget->findChildren<DCheckBox *>()) {
        if (cb->objectName() == "AccountCheckBox")
            accountChecks.append(cb);
    }
    EXPECT_GE(accountChecks.size(), 3);
    for (DCheckBox *cb : accountChecks)
        EXPECT_TRUE(cb->isChecked());

    DCheckBox *selectAll = mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck");
    ASSERT_NE(selectAll, nullptr);
    EXPECT_EQ(selectAll->checkState(), Qt::Checked);

    DComboBox *accountCombo = mFilterWidget->findChild<DComboBox *>("AccountFilterCombo");
    ASSERT_NE(accountCombo, nullptr);
    // PMS Story #42991: 默认全选时回显“全部账户”
    EXPECT_EQ(accountCombo->placeholderText(), QObject::tr("All accounts"));
}

// Checkbox indicators for select-all and every account row must share the same left edge and height.
TEST_F(test_searchfilterwidget, AccountCheckBoxes_LeftAlignedWithSelectAll)
{
    mFilterWidget->expandAccountList(true);
    mFilterWidget->show();
    QCoreApplication::processEvents();
    if (QLayout *layout = mFilterWidget->layout())
        layout->activate();

    DCheckBox *selectAll = mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck");
    ASSERT_NE(selectAll, nullptr);

    QList<DCheckBox *> accountChecks;
    for (DCheckBox *cb : mFilterWidget->findChildren<DCheckBox *>()) {
        if (cb->objectName() == "AccountCheckBox")
            accountChecks.append(cb);
    }
    ASSERT_GE(accountChecks.size(), 3);

    const QRect selectAllRect(selectAll->mapTo(mFilterWidget, QPoint(0, 0)), selectAll->size());
    for (DCheckBox *cb : accountChecks) {
        const QRect rowRect(cb->mapTo(mFilterWidget, QPoint(0, 0)), cb->size());
        EXPECT_EQ(rowRect.left(), selectAllRect.left());
        EXPECT_EQ(rowRect.height(), selectAllRect.height());
    }
}

// Clicking "All accounts" unchecks every account row and disables confirm; clicking again restores all
TEST_F(test_searchfilterwidget, SelectAllToggle_UnchecksAllAndDisablesConfirm)
{
    DCheckBox *selectAll = mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck");
    ASSERT_NE(selectAll, nullptr);

    QTest::mouseClick(selectAll, Qt::LeftButton);
    EXPECT_EQ(selectAll->checkState(), Qt::Unchecked);
    for (DCheckBox *cb : mFilterWidget->findChildren<DCheckBox *>()) {
        if (cb->objectName() == "AccountCheckBox")
            EXPECT_FALSE(cb->isChecked());
    }
    EXPECT_FALSE(mFilterWidget->isFilterValid());
    QList<DPushButton *> btns = mFilterWidget->findChildren<DPushButton *>();
    ASSERT_GE(btns.size(), 2);
    EXPECT_FALSE(btns.last()->isEnabled());

    QTest::mouseClick(selectAll, Qt::LeftButton);
    EXPECT_EQ(selectAll->checkState(), Qt::Checked);
    EXPECT_TRUE(mFilterWidget->isFilterValid());
}

// Unchecking one account updates the summary and makes select-all partial
TEST_F(test_searchfilterwidget, AccountUncheckOne_UpdatesSummaryAndPartialSelectAll)
{
    DComboBox *accountCombo = mFilterWidget->findChild<DComboBox *>("AccountFilterCombo");
    DCheckBox *selectAll = mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck");
    ASSERT_NE(accountCombo, nullptr);
    ASSERT_NE(selectAll, nullptr);

    QList<DCheckBox *> accountChecks;
    for (DCheckBox *cb : mFilterWidget->findChildren<DCheckBox *>()) {
        if (cb->objectName() == "AccountCheckBox")
            accountChecks.append(cb);
    }
    ASSERT_GE(accountChecks.size(), 3);

    const QString before = accountCombo->placeholderText();
    QTest::mouseClick(accountChecks.at(2), Qt::LeftButton);
    EXPECT_EQ(selectAll->checkState(), Qt::PartiallyChecked);
    EXPECT_NE(accountCombo->placeholderText(), before);
    EXPECT_TRUE(mFilterWidget->isFilterValid());
    EXPECT_FALSE(mFilterWidget->filter().isDefault());
}

// Confirm should accept (close) the dialog
TEST_F(test_searchfilterwidget, ConfirmAcceptsDialog)
{
    SearchFilter f;
    f.reset();
    mFilterWidget->setFilter(f);
    QList<DPushButton *> btns = mFilterWidget->findChildren<DPushButton *>();
    ASSERT_GE(btns.size(), 2);
    QTest::mouseClick(btns.last(), Qt::LeftButton);
    EXPECT_EQ(mFilterWidget->result(), QDialog::Accepted);
}

// FestivalOnly: account combo disabled and shows "Not account-specific", restores when switching back
TEST_F(test_searchfilterwidget, FestivalOnly_DisablesAccountComboAndShowsNotAccountSpecific)
{
    DComboBox *accountCombo = mFilterWidget->findChild<DComboBox *>("AccountFilterCombo");
    ASSERT_NE(accountCombo, nullptr);

    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    mFilterWidget->setFilter(f);
    EXPECT_FALSE(accountCombo->isEnabled());
    EXPECT_EQ(accountCombo->placeholderText(), QObject::tr("Not account-specific"));

    f.objectType = SearchFilter::All;
    mFilterWidget->setFilter(f);
    EXPECT_TRUE(accountCombo->isEnabled());
    EXPECT_EQ(accountCombo->placeholderText(), QObject::tr("All accounts"));
}

// FestivalOnly ignores account selection in search: festivals are not account-bound (Story #42991)
TEST_F(test_searchfilterwidget, SearchFilter_searchAccountTypes_FestivalOnlyIgnoresAccounts)
{
    SearchFilter f;
    f.reset();
    f.objectType = SearchFilter::FestivalOnly;
    f.selectedAccountTypes.clear();
    f.selectedAccountTypes.insert(DAccount::Account_CalDav);
    f.selectedAccountIds.insert(QStringLiteral("caldav-account-1"));
    const QSet<DAccount::Type> festivalTypes = f.searchAccountTypes();
    EXPECT_EQ(festivalTypes.size(), 1);
    EXPECT_TRUE(festivalTypes.contains(DAccount::Account_Local));

    SearchFilter scheduleOnly;
    scheduleOnly.reset();
    scheduleOnly.objectType = SearchFilter::ScheduleOnly;
    scheduleOnly.selectedAccountTypes.clear();
    scheduleOnly.selectedAccountTypes.insert(DAccount::Account_CalDav);
    const QSet<DAccount::Type> scheduleTypes = scheduleOnly.searchAccountTypes();
    EXPECT_EQ(scheduleTypes.size(), 1);
    EXPECT_TRUE(scheduleTypes.contains(DAccount::Account_CalDav));
}

// Only pure festival filter allows zero accounts selected
TEST_F(test_searchfilterwidget, SelectAllUnchecked_FestivalOnlyValid)
{
    DCheckBox *selectAll = mFilterWidget->findChild<DCheckBox *>("AccountSelectAllCheck");
    ASSERT_NE(selectAll, nullptr);
    QTest::mouseClick(selectAll, Qt::LeftButton);
    EXPECT_FALSE(mFilterWidget->isFilterValid());

    DButtonBox *box = mFilterWidget->findChild<DButtonBox *>("ObjectTypeButtonBox");
    ASSERT_NE(box, nullptr);
    if (QAbstractButton *festival = box->button(SearchFilter::FestivalOnly)) {
        festival->click();
    }
    EXPECT_TRUE(mFilterWidget->isFilterValid());
}
