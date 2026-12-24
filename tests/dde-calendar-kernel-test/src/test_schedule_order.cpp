// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <gtest/gtest.h>

#include <QDateTime>

#include "dschedule.h"
#include "dscheduletype.h"
#include "dtypecolor.h"

TEST(ScheduleOrder, ScheduleLessThanIsStrictWeakOrdering)
{
    DSchedule first;
    DSchedule second;
    const QDateTime start(QDate(2026, 1, 1), QTime(10, 0));
    const QDateTime end(QDate(2026, 1, 1), QTime(11, 0));
    first.setSummary(QStringLiteral("same"));
    second.setSummary(QStringLiteral("same"));
    first.setDtStart(start);
    second.setDtStart(start);
    first.setDtEnd(end);
    second.setDtEnd(end);

    EXPECT_FALSE(first < first);
    EXPECT_FALSE((first < second) && (second < first));
}

TEST(ScheduleOrder, ScheduleTypeLessThanIsStrictWeakOrdering)
{
    const DScheduleType::Ptr first(new DScheduleType);
    const DScheduleType::Ptr second(new DScheduleType);

    EXPECT_FALSE(first < first);
    EXPECT_FALSE((first < second) && (second < first));
}

TEST(ScheduleOrder, TypeColorLessThanIsStrictWeakOrdering)
{
    const DTypeColor::Ptr first(new DTypeColor);
    const DTypeColor::Ptr second(new DTypeColor);

    EXPECT_FALSE(first < first);
    EXPECT_FALSE((first < second) && (second < first));
}
