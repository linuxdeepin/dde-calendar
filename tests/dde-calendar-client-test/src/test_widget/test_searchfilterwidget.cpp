// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_searchfilterwidget.h"

#include <QTest>
#include <QSignalSpy>
#include <QDate>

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

// Unlimited range should produce 1900-01-01 to 2099-12-31
TEST_F(test_searchfilterwidget, SearchFilter_computeDateRange_Unlimited)
{
    SearchFilter f;
    f.reset();
    QDate start, end;
    f.computeDateRange(start, end);
    EXPECT_EQ(start, QDate(1900, 1, 1));
    EXPECT_EQ(end, QDate(2099, 12, 31));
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
