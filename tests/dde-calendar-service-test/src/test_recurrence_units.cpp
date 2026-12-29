// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// CalendarCore::RRule / RepeatInfo 直接单测。
// 此前这两个类只有 kernel-test 的黄金文件对拍覆盖（且 kernel-test 不在
// 流水线统计内），本文件按公开 API 直测核心行为，全部离屏可跑。
// 时间断言统一使用 UTC spec，避免宿主时区影响。

#include "rrule.h"
#include "repeatinfo.h"

#include <QDateTime>
#include <QDate>
#include <gtest/gtest.h>

using CalendarCore::RepeatInfo;
using CalendarCore::RRule;

namespace {

QDateTime utc(int y, int m, int d, int h = 0, int min = 0)
{
    QDateTime t(QDate(y, m, d), QTime(h, min, 0), Qt::UTC);
    return t;
}

} // namespace

// ==================== RRule：解析与基本属性 ====================

TEST(RRuleTest, Parse_DailyCount_ParsesPeriodFrequencyDuration)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=5")));
    EXPECT_EQ(RRule::rDaily, rule.periodType());
    EXPECT_EQ(1, rule.frequency());
    EXPECT_EQ(5, rule.duration());
}

TEST(RRuleTest, Parse_InvalidText_Fails)
{
    RRule rule;
    EXPECT_FALSE(rule.parse(QStringLiteral("not-an-rrule")));
    EXPECT_FALSE(rule.parse(QString()));
}

TEST(RRuleTest, Parse_WeeklyUntil_ParsesUntilBound)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=WEEKLY;UNTIL=20260601T090000Z")));
    EXPECT_EQ(RRule::rWeekly, rule.periodType());
    // UNTIL 有效时 endDt 应为有限值且不早于 UNTIL 附近
    const QDateTime end = rule.endDt();
    EXPECT_TRUE(end.isValid());
    EXPECT_LE(end, utc(2026, 6, 2, 9));
}

TEST(RRuleTest, Parse_InfiniteDaily_EndInvalidOrFar)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY")));
    // 无 COUNT/UNTIL：无限循环，endDt 无有限结果
    EXPECT_FALSE(rule.endDt().isValid());
}

TEST(RRuleTest, Rrule_RoundTrip_KeepsEssentialParts)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=5")));
    const QString text = rule.rrule();
    EXPECT_TRUE(text.contains(QStringLiteral("FREQ=DAILY")));
    EXPECT_FALSE(text.isEmpty());
}

// ==================== RRule：展开与计数 ====================

TEST(RRuleTest, TimesInInterval_DailyCount_ProducesDailySteps)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=5")));
    rule.setStartDt(utc(2026, 1, 1, 9));
    const QList<QDateTime> times = rule.timesInInterval(utc(2026, 1, 1), utc(2026, 1, 31));
    // 5 次发生，逐日递增
    ASSERT_EQ(5, times.size());
    EXPECT_EQ(utc(2026, 1, 1, 9), times.first());
    EXPECT_EQ(times.first().addDays(1), times.at(1));
    EXPECT_EQ(times.first().addDays(4), times.last());
}

TEST(RRuleTest, TimesInInterval_WindowInsideSeries_OnlyWindowHits)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=30")));
    rule.setStartDt(utc(2026, 1, 1, 9));
    const QList<QDateTime> times =
        rule.timesInInterval(utc(2026, 1, 10), utc(2026, 1, 12));
    ASSERT_FALSE(times.isEmpty());
    for (const QDateTime &t : times) {
        EXPECT_GE(t, utc(2026, 1, 10));
        EXPECT_LT(t, utc(2026, 1, 12));
    }
}

TEST(RRuleTest, DurationTo_CountsOccurrencesThroughDate)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=10")));
    rule.setStartDt(utc(2026, 1, 1, 9));
    // 从开始到第 3 天 09:00 共 3 次（1 日、2 日、3 日）
    EXPECT_EQ(3, rule.durationTo(utc(2026, 1, 3, 9)));
    // 超过系列末尾计数封顶为 COUNT
    EXPECT_EQ(10, rule.durationTo(utc(2027, 1, 1)));
}

TEST(RRuleTest, MayInclude_MatchesOnlySeriesWindow)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=3")));
    rule.setStartDt(utc(2026, 1, 1, 9));
    EXPECT_TRUE(rule.mayInclude(utc(2026, 1, 2, 9)));
    EXPECT_FALSE(rule.mayInclude(utc(2026, 2, 1, 9)));
    EXPECT_FALSE(rule.mayInclude(utc(2025, 12, 1, 9)));
}

TEST(RRuleTest, SetDuration_AndSetStartDt_ResetEndCache)
{
    RRule rule;
    ASSERT_TRUE(rule.parse(QStringLiteral("FREQ=DAILY;COUNT=2")));
    rule.setStartDt(utc(2026, 1, 1, 9));
    EXPECT_TRUE(rule.endDt().isValid());
    rule.setDuration(4);
    // 扩大 COUNT 后末尾应后移
    const QDateTime end = rule.endDt();
    EXPECT_TRUE(end.isValid());
    EXPECT_GE(end, utc(2026, 1, 3));
}

// ==================== RepeatInfo：规则与日期集合 ====================

TEST(RepeatInfoTest, DefaultConstructed_DoesNotRecurs)
{
    RepeatInfo info;
    EXPECT_FALSE(info.recurs());
    EXPECT_EQ(RepeatInfo::rNone, info.periodType());
    EXPECT_EQ(0, info.frequency());
    EXPECT_FALSE(info.endDateTime().isValid());
}

TEST(RepeatInfoTest, SetDaily_RecursWithInterval)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    info.setDaily(2);
    EXPECT_TRUE(info.recurs());
    EXPECT_EQ(RepeatInfo::rDaily, info.periodType());
    EXPECT_EQ(2, info.frequency());
    EXPECT_NE(nullptr, info.defaultRRuleConst());
}

TEST(RepeatInfoTest, SetDuration_AndEndDateTime)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    info.setDaily(1);
    info.setDuration(3);
    const QDateTime end = info.endDateTime();
    EXPECT_TRUE(end.isValid());
    // 3 次按日循环的结束时间应落在第 3 次发生附近（不会早于第 2 天）
    EXPECT_GE(end, utc(2026, 1, 2));
    EXPECT_LE(end, utc(2026, 1, 5));
    info.setEndDateTime(utc(2026, 2, 1));
    EXPECT_EQ(utc(2026, 2, 1), info.endDateTime());
    EXPECT_EQ(QDate(2026, 2, 1), info.endDate());
    info.setEndDate(QDate(2026, 3, 1));
    EXPECT_EQ(QDate(2026, 3, 1), info.endDate());
}

TEST(RepeatInfoTest, RDateExDate_AddAndList)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    info.addRDate(QDate(2026, 1, 5));
    info.addRDate(QDate(2026, 1, 6));
    info.addExDate(QDate(2026, 1, 6));
    info.addRDateTime(utc(2026, 1, 10, 8));
    info.addExDateTime(utc(2026, 1, 11, 8));
    EXPECT_EQ(2, info.rDates().size());
    EXPECT_EQ(1, info.exDates().size());
    EXPECT_EQ(1, info.rDateTimes().size());
    EXPECT_EQ(1, info.exDateTimes().size());
    EXPECT_TRUE(info.hasAdditionalRecurrenceData());
    info.setRDateTimes(QList<QDateTime>{utc(2026, 2, 1, 8)});
    info.setExDateTimes(QList<QDateTime>{utc(2026, 2, 2, 8)});
    EXPECT_EQ(1, info.rDateTimes().size());
    EXPECT_EQ(1, info.exDateTimes().size());
}

TEST(RepeatInfoTest, AddRRule_AndTimesInInterval)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    CalendarCore::RRule *rule = new CalendarCore::RRule;
    ASSERT_TRUE(rule->parse(QStringLiteral("FREQ=DAILY;COUNT=3")));
    info.addRRule(rule);
    EXPECT_TRUE(info.recurs());
    const QList<QDateTime> times = info.timesInInterval(utc(2026, 1, 1), utc(2026, 1, 31));
    ASSERT_EQ(3, times.size());
    EXPECT_EQ(utc(2026, 1, 1, 9), times.first());
}

TEST(RepeatInfoTest, AddExRule_RemovesOccurrences)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    CalendarCore::RRule *rule = new CalendarCore::RRule;
    ASSERT_TRUE(rule->parse(QStringLiteral("FREQ=DAILY;COUNT=3")));
    info.addRRule(rule);
    CalendarCore::RRule *exRule = new CalendarCore::RRule;
    ASSERT_TRUE(exRule->parse(QStringLiteral("FREQ=DAILY;COUNT=1")));
    info.addExRule(exRule);
    // 例外规则的锚点跟随 RepeatInfo 起点：首个发生（1/1 09:00）被剔除
    const QList<QDateTime> times = info.timesInInterval(utc(2026, 1, 1), utc(2026, 1, 31));
    ASSERT_EQ(2, times.size());
    for (const QDateTime &t : times) {
        EXPECT_NE(utc(2026, 1, 1, 9), t);
    }
}

TEST(RepeatInfoTest, CopyAndAssign_AreIndependent)
{
    RepeatInfo src;
    src.setAnchor(utc(2026, 1, 1, 9), false);
    src.setDaily(2);
    src.addRDate(QDate(2026, 1, 5));
    RepeatInfo copy(src);
    EXPECT_TRUE(copy != RepeatInfo());
    copy.addRDate(QDate(2026, 1, 7));
    EXPECT_EQ(1, src.rDates().size());
    RepeatInfo assigned;
    assigned = src;
    EXPECT_EQ(1, assigned.rDates().size());
    assigned.clear();
    EXPECT_FALSE(assigned.recurs());
}

TEST(RepeatInfoTest, RebaseRecurrenceId_SameStartReturnsId)
{
    const QDateTime id = utc(2026, 1, 2, 9);
    EXPECT_EQ(id, RepeatInfo::rebaseRecurrenceId(id, utc(2026, 1, 1, 9), utc(2026, 1, 1, 9),
                                                 false, false));
}

TEST(RepeatInfoTest, RebaseRecurrenceId_ShiftsWithStartDelta)
{
    const QDateTime id = utc(2026, 1, 2, 9);
    // 起点后移 2 天，recurrence-id 同步后移 2 天
    const QDateTime rebased = RepeatInfo::rebaseRecurrenceId(
        id, utc(2026, 1, 1, 9), utc(2026, 1, 3, 9), false, false);
    EXPECT_EQ(utc(2026, 1, 4, 9), rebased);
}

TEST(RepeatInfoTest, RebaseRecurrenceId_AllDayZeroesTime)
{
    const QDateTime id = utc(2026, 1, 2, 9);
    const QDateTime rebased = RepeatInfo::rebaseRecurrenceId(
        id, utc(2026, 1, 1, 9), utc(2026, 1, 3, 10), false, true);
    // 新系列为全天：时间归零、日期随偏移
    EXPECT_EQ(QTime(0, 0), rebased.time());
    EXPECT_EQ(QDate(2026, 1, 4), rebased.date());
}

TEST(RepeatInfoTest, PartitionDatesAt_MovesLaterDatesToTail)
{
    RepeatInfo head;
    head.setAnchor(utc(2026, 1, 1, 9), false);
    head.addRDate(QDate(2026, 1, 5));
    head.addRDate(QDate(2026, 1, 20));
    head.addExDate(QDate(2026, 1, 25));

    RepeatInfo tail;
    tail.setAnchor(utc(2026, 1, 15, 9), false);
    head.partitionDatesAt(utc(2026, 1, 15), &tail);

    // RDATE 与 EXDATE 中晚于 cutoff 的 1/20、1/25 全部移入 tail（按 tail
    // 锚点重排），head 仅剩 1/5 的 RDATE，无剩余 EXDATE
    EXPECT_EQ(1, head.rDates().size());
    EXPECT_EQ(QDate(2026, 1, 5), head.rDates().first());
    EXPECT_EQ(0, head.exDates().size());
    EXPECT_EQ(1, tail.rDates().size());
    EXPECT_EQ(1, tail.exDates().size());
    // 无效 cutoff 无操作
    head.partitionDatesAt(QDateTime(), nullptr);
    EXPECT_EQ(1, head.rDates().size());
}

TEST(RepeatInfoTest, MayIncludeRecurrenceId_WithinSeriesWindow)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    info.setDaily(1);
    info.setDuration(5);
    EXPECT_TRUE(info.mayIncludeRecurrenceId(utc(2026, 1, 3, 9)));
    EXPECT_FALSE(info.mayIncludeRecurrenceId(utc(2026, 2, 3, 9)));
}

TEST(RepeatInfoTest, SetCustomTimeZone_AcceptsComponent)
{
    RepeatInfo info;
    info.setAnchor(utc(2026, 1, 1, 9), false);
    info.setDaily(1);
    info.setCustomTimeZone(QByteArray("Custom-Zone"), QByteArray("BEGIN:VTIMEZONE\nEND:VTIMEZONE"));
    EXPECT_TRUE(info.recurs());
    info.clear();
    EXPECT_FALSE(info.recurs());
}
