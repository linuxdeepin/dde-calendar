// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// queryScheduleTask::setDateTime / queryOverDueDate 的分支矩阵直测。
// 两方法为 private，本目标以 -fno-access-control 直调；全部时间断言
// 使用基于当前时间的动态值（过去/今天/未来/+6 个月边界），避免时间炸弹。
// 纯 QDateTime 逻辑，离屏安全。

#include "queryscheduletask.h"
#include "jsondata.h"
#include "timedatastruct.h"

#include <QDate>
#include <QDateTime>
#include <QTime>
#include <gtest/gtest.h>

namespace {

// 构造带 suggestDatetime 的 QueryJsonData
QueryJsonData makeQueryData(QVector<SuggestDatetimeInfo> suggestions)
{
    QueryJsonData data;
    SemanticsDateTime dt;
    dt.suggestDatetime = suggestions;
    data.setDateTime(dt);
    return data;
}

SuggestDatetimeInfo sug(const QDateTime &time, bool hasTime)
{
    SuggestDatetimeInfo info;
    info.datetime = time;
    info.hasTime = hasTime;
    return info;
}

} // namespace

// ==================== setDateTime：单时间点 ====================

TEST(QueryScheduleTaskEdges, SetDateTime_SingleWithTime_KeepsValue)
{
    queryScheduleTask task;
    const QDateTime t = QDateTime::currentDateTime().addDays(3);
    QueryJsonData data = makeQueryData({sug(t, true)});
    task.setDateTime(&data);
    EXPECT_EQ(t, task.m_BeginDateTime);
    EXPECT_EQ(t, task.m_EndDateTime);
}

TEST(QueryScheduleTaskEdges, SetDateTime_SingleTodayNoTime_UsesCurrentTime)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({sug(QDateTime(QDate::currentDate(), QTime(9, 0)), false)});
    task.setDateTime(&data);
    // 今天且无具体时间：开始时间取当前时间，结束时间取当天最晚
    EXPECT_EQ(QDate::currentDate(), task.m_BeginDateTime.date());
    EXPECT_LE(task.m_BeginDateTime.time(), QTime(23, 59, 59));
    EXPECT_EQ(QTime(23, 59, 59), task.m_EndDateTime.time());
}

TEST(QueryScheduleTaskEdges, SetDateTime_SingleFutureNoTime_StartOfDayToEndOfDay)
{
    queryScheduleTask task;
    const QDate future = QDate::currentDate().addDays(5);
    QueryJsonData data = makeQueryData({sug(QDateTime(future, QTime(15, 0)), false)});
    task.setDateTime(&data);
    EXPECT_EQ(future, task.m_BeginDateTime.date());
    EXPECT_EQ(QTime(0, 0, 0), task.m_BeginDateTime.time());
    EXPECT_EQ(QTime(23, 59, 59), task.m_EndDateTime.time());
}

// ==================== setDateTime：时间区间 ====================

TEST(QueryScheduleTaskEdges, SetDateTime_RangeBeginInPast_AdjustsToNow)
{
    queryScheduleTask task;
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime end = now.addDays(2);
    QueryJsonData data = makeQueryData({sug(now.addDays(-2), true), sug(end, true)});
    task.setDateTime(&data);
    // 开始时间被调整为当前时间（秒级精度内），结束时间保持
    EXPECT_LE(qAbs(task.m_BeginDateTime.secsTo(QDateTime::currentDateTime())), 5);
    EXPECT_EQ(end, task.m_EndDateTime);
}

TEST(QueryScheduleTaskEdges, SetDateTime_RangeEndBeyondSixMonths_Clamped)
{
    queryScheduleTask task;
    const QDateTime begin = QDateTime::currentDateTime().addDays(1);
    const QDateTime farEnd = QDateTime::currentDateTime().addMonths(8);
    QueryJsonData data = makeQueryData({sug(begin, true), sug(farEnd, true)});
    task.setDateTime(&data);
    EXPECT_EQ(QDate::currentDate().addMonths(6), task.m_EndDateTime.date());
    EXPECT_EQ(QTime(23, 59, 59), task.m_EndDateTime.time());
}

TEST(QueryScheduleTaskEdges, SetDateTime_RangeEndInPast_InvalidTimes)
{
    queryScheduleTask task;
    const QDateTime begin = QDateTime::currentDateTime().addDays(-10);
    const QDateTime end = QDateTime::currentDateTime().addDays(-5);
    QueryJsonData data = makeQueryData({sug(begin, true), sug(end, true)});
    task.setDateTime(&data);
    // 结束时间早于今天：开始/结束均置为无效时间（QDate(0,0,0)）
    EXPECT_FALSE(task.m_BeginDateTime.isValid());
    EXPECT_FALSE(task.m_EndDateTime.isValid());
}

TEST(QueryScheduleTaskEdges, SetDateTime_RangeBeginBeyondSixMonths_InvalidTimes)
{
    queryScheduleTask task;
    const QDateTime begin = QDateTime::currentDateTime().addMonths(7);
    const QDateTime end = QDateTime::currentDateTime().addMonths(8);
    QueryJsonData data = makeQueryData({sug(begin, true), sug(end, true)});
    task.setDateTime(&data);
    EXPECT_FALSE(task.m_BeginDateTime.isValid());
    EXPECT_FALSE(task.m_EndDateTime.isValid());
}

TEST(QueryScheduleTaskEdges, SetDateTime_RangeNoTimes_EndOfDayForBoth)
{
    queryScheduleTask task;
    const QDateTime begin = QDateTime::currentDateTime().addDays(2);
    const QDateTime end = QDateTime::currentDateTime().addDays(4);
    QueryJsonData data = makeQueryData({sug(begin, false), sug(end, false)});
    task.setDateTime(&data);
    EXPECT_EQ(QTime(0, 0, 0), task.m_BeginDateTime.time());
    EXPECT_EQ(QTime(23, 59, 59), task.m_EndDateTime.time());
}

// ==================== setDateTime：退化分支 ====================

TEST(QueryScheduleTaskEdges, SetDateTime_EmptySuggestions_InvalidTimes)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({});
    task.setDateTime(&data);
    EXPECT_FALSE(task.m_BeginDateTime.isValid());
    EXPECT_FALSE(task.m_EndDateTime.isValid());
}

TEST(QueryScheduleTaskEdges, SetDateTime_MoreThanTwoSuggestions_InvalidTimes)
{
    queryScheduleTask task;
    const QDateTime base = QDateTime::currentDateTime().addDays(1);
    QueryJsonData data = makeQueryData({sug(base, true), sug(base.addDays(1), true),
                                        sug(base.addDays(2), true)});
    task.setDateTime(&data);
    EXPECT_FALSE(task.m_BeginDateTime.isValid());
    EXPECT_FALSE(task.m_EndDateTime.isValid());
}

// ==================== queryOverDueDate ====================

TEST(QueryScheduleTaskEdges, Overdue_PastDate_ReturnsTrue)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({sug(QDateTime::currentDateTime().addDays(-1), true)});
    EXPECT_TRUE(task.queryOverDueDate(&data));
}

TEST(QueryScheduleTaskEdges, Overdue_TodayEarlyTime_ReturnsTrue)
{
    queryScheduleTask task;
    // 今天 00:00:01 几乎必然早于当前时间（仅午夜前后 1 秒内可能误判）
    QueryJsonData data = makeQueryData({sug(QDateTime(QDate::currentDate(), QTime(0, 0, 1)), true)});
    EXPECT_TRUE(task.queryOverDueDate(&data));
}

TEST(QueryScheduleTaskEdges, Overdue_FutureDate_ReturnsFalse)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({sug(QDateTime::currentDateTime().addDays(3), true)});
    EXPECT_FALSE(task.queryOverDueDate(&data));
}

TEST(QueryScheduleTaskEdges, Overdue_TodayWithoutTime_ReturnsFalse)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({sug(QDateTime(QDate::currentDate(), QTime(9, 0)), false)});
    EXPECT_FALSE(task.queryOverDueDate(&data));
}

TEST(QueryScheduleTaskEdges, Overdue_RangeSecondEntryInPast_ReturnsTrue)
{
    queryScheduleTask task;
    const QDateTime begin = QDateTime::currentDateTime().addDays(-3);
    const QDateTime end = QDateTime::currentDateTime().addDays(-1);
    QueryJsonData data = makeQueryData({sug(begin, true), sug(end, true)});
    // 区间查询时以第二个时间点为准
    EXPECT_TRUE(task.queryOverDueDate(&data));
}

TEST(QueryScheduleTaskEdges, Overdue_NoSuggestions_ReturnsFalse)
{
    queryScheduleTask task;
    QueryJsonData data = makeQueryData({});
    EXPECT_FALSE(task.queryOverDueDate(&data));
}
