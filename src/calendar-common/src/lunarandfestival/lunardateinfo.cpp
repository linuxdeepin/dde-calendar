// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "lunardateinfo.h"
#include "lunarcalendar.h"
#include "commondef.h"

#include <QDebug>

#define RECURENCELIMIT 3650 //递归次数限制
//农历一年最少有363天
const int LunarYearMiniDays = 353;

LunarDateInfo::LunarDateInfo(const CalendarCore::RRule *rruleStr, const qint64 interval)
    : m_recurenceRule(rruleStr)
    , m_dateInterval(interval)
{
    // qCDebug(CommonLogger) << "LunarDateInfo constructor called.";
    m_rruleType = m_recurenceRule ? ParseRRule(m_recurenceRule->rrule()) : RRule_None;
}

QMap<int, QDate> LunarDateInfo::getRRuleStartDate(const QDate &beginDate, const QDate &endDate, const QDate &solarDate)
{
    // qCDebug(CommonLogger) << "Getting RRule start date for solar date:" << solarDate << "within range" << beginDate << "to" << endDate;
    QMap<int, QDate> solar;
    //不在范围内直接返回,开始时间小于结束时间或者需要计算的起始时间晚于结束时间
    if (endDate < beginDate || solarDate > endDate) {
        qCWarning(CommonLogger) << "Invalid date range: end date" << endDate.toString() 
                                << "is before begin date" << beginDate.toString() 
                                << "or solar date" << solarDate.toString() << "is after end date";
        return solar;
    }

    m_queryStartDate = beginDate;
    m_queryEndDate = endDate;
    //如果日程开始时间在查询起始时间之前
    if (solarDate > m_queryStartDate) {
        m_queryStartDate = solarDate;
        qCDebug(CommonLogger) << "Adjusted query start date to solar date:" << solarDate.toString();
    }
    //如果是农历日程
    //TODO: 重复类型
    switch (m_rruleType) {
    case RRule_Month:
        //每月
        solar = getAllNextMonthLunarDayBySolar(solarDate);
        break;
    case RRule_Year:
        //每年
        solar = getAllNextYearLunarDayBySolar(solarDate);
        break;
    default:
        //默认不重复
        break;
    }

    // qCDebug(CommonLogger) << "Found" << solar.size() << "RRule start dates.";
    return solar;
}

//通过公历时间获取范围内该时间的农历天的具体公历日期
QMap<int, QDate> LunarDateInfo::getAllNextMonthLunarDayBySolar(const QDate &solarDate)
{
    qCDebug(CommonLogger) << "Getting next month lunar days for solar date:" << solarDate.toString();
    QMap<int, QDate> solar;
    //如果需要通过公历信息获取下一个对应农历信息对应的天

    LunarCalendar *lunc = LunarCalendar::GetLunarCalendar(solarDate.year());
    lunarInfo info = lunc->SolarDayToLunarDay(solarDate.month(), solarDate.day());
    //计算时间为日程开始时间
    QDate nextSolar = solarDate;
    int count = 0;
    while (true) {
        info = getNextMonthLunarDay(nextSolar, info);

        //如果超过范围则退出
        if (addSolarMap(solar, nextSolar, count, info.LunarMonthDays)) {
            qCDebug(CommonLogger) << "Month recurrence calculation completed. Found" << solar.size() << "dates";
            break;
        }
    }
    return solar;
}

QMap<int, QDate> LunarDateInfo::getAllNextYearLunarDayBySolar(const QDate &solarDate)
{
    qCDebug(CommonLogger) << "Getting next year lunar days for solar date:" << solarDate.toString();
    QMap<int, QDate> solar;
    if (!solarDate.isValid() || !m_queryEndDate.isValid() || !m_recurenceRule) {
        return solar;
    }

    LunarCalendar *lunar = LunarCalendar::GetLunarCalendar(solarDate.year());
    const lunarInfo target = lunar->SolarDayToLunarDay(solarDate.month(), solarDate.day());
    if (target.LunarMonthName <= 0 || target.LunarDay <= 0) {
        return solar;
    }

    const QDate untilDate = m_recurenceRule->duration() == 0 && m_recurenceRule->endDt().isValid()
                                ? m_recurenceRule->endDt().date()
                                : QDate();
    const QDate endDate = untilDate.isValid() ? qMin(m_queryEndDate, untilDate) : m_queryEndDate;
    int count = 0;

    const auto addOccurrence = [&](const QDate &date) -> bool {
        if (!date.isValid() || date > endDate) {
            return false;
        }
        if (isWithinTimeFrame(date)) {
            solar.insert(count, date);
        }
        ++count;
        if (m_recurenceRule->duration() > 0 && count >= m_recurenceRule->duration()) {
            return false;
        }
        return count <= RECURENCELIMIT;
    };

    // Include the current occurrence and then walk real lunar months. Unlike
    // fixed-length day jumps, this preserves lunar January and leap months.
    if (!addOccurrence(solarDate)) {
        return solar;
    }

    const QDate currentMonthStart = solarDate.addDays(1 - target.LunarDay);
    if (!currentMonthStart.isValid()) {
        return solar;
    }
    LunarCalendar *currentMonthCalendar = LunarCalendar::GetLunarCalendar(currentMonthStart.year());
    const lunarInfo currentMonth = currentMonthCalendar->SolarDayToLunarDay(
        currentMonthStart.month(), currentMonthStart.day());
    if (currentMonth.LunarMonthDays <= 0) {
        return solar;
    }

    QDate monthStart = currentMonthStart.addDays(currentMonth.LunarMonthDays);
    while (monthStart.isValid() && monthStart <= endDate) {
        LunarCalendar *monthCalendar = LunarCalendar::GetLunarCalendar(monthStart.year());
        const lunarInfo monthInfo = monthCalendar->SolarDayToLunarDay(monthStart.month(), monthStart.day());
        if (monthInfo.LunarMonthName <= 0 || monthInfo.LunarMonthDays <= 0) {
            break;
        }

        if (monthInfo.LunarMonthName == target.LunarMonthName
            && monthInfo.IsLeap == target.IsLeap
            && target.LunarDay <= monthInfo.LunarMonthDays) {
            const QDate occurrence = monthStart.addDays(target.LunarDay - 1);
            if (!addOccurrence(occurrence)) {
                break;
            }
        }

        monthStart = monthStart.addDays(monthInfo.LunarMonthDays);
    }

    qCDebug(CommonLogger) << "Year recurrence calculation completed. Found" << solar.size() << "dates";
    return solar;
}

lunarInfo LunarDateInfo::getNextMonthLunarDay(QDate &nextDate, const lunarInfo &info)
{
    qCDebug(CommonLogger) << "Getting next month lunar day for date:" << nextDate.toString();
    LunarCalendar *lunc = LunarCalendar::GetLunarCalendar(nextDate.year());
    lunarInfo nextinfo = lunc->SolarDayToLunarDay(nextDate.month(), nextDate.day());
    //判断农历的天是否为重复的天，比如一月初一，加上一月份的天数应该为二月初一
    //如果不一样，则说明这个月没有这一天，比如正月三十，加上正月的月份天数，到了二月份是没有三十的，
    if (nextinfo.LunarDay != info.LunarDay) {
        qCDebug(CommonLogger) << "Adjusting date due to lunar day mismatch. Expected:" << info.LunarDay 
                              << "Got:" << nextinfo.LunarDay;
        nextDate = nextDate.addDays(info.LunarDay - nextinfo.LunarDay);
        return getNextMonthLunarDay(nextDate, info);
    }
    return nextinfo;
}

/**
 * @brief  ParseRRule 解析重复规则
 * @param rule 规则字符串
 * @return stRRuleOptions 包含重复规则相关字段的结构体
 */
LunarDateInfo::LunnarRRule LunarDateInfo::ParseRRule(const QString &rule)
{
    //无规则的不走这里判断所以此处默认rule不为空
    //局部变量初始化
    qCDebug(CommonLogger) << "Parsing recurrence rule:" << rule;
    LunnarRRule options = RRule_None;
    QStringList rruleslist = rule.split(";", QT_SKIP_EMPTY_PARTS);
    //rpeat重复规则 0 无  1 每天 2 每个工作日 3 每周 4每月 5每年
    //type结束重复类型 0 永不 1  多少次结束  2 结束日期
    if (rruleslist.contains("FREQ=MONTHLY")) {
        options = RRule_Month;
        qCDebug(CommonLogger) << "Detected monthly recurrence rule";
    } else if (rruleslist.contains("FREQ=YEARLY")) {
        options = RRule_Year;
        qCDebug(CommonLogger) << "Detected yearly recurrence rule";
    } else {
        qCDebug(CommonLogger) << "No specific recurrence rule detected";
    }
    return options;
}

bool LunarDateInfo::isWithinTimeFrame(const QDate &solarDate)
{
    // qCDebug(CommonLogger) << "Checking if" << solarDate << "is within the time frame.";
    QDate endDate = solarDate.addDays(m_dateInterval);
    //如果日程结束时间在查询起始时间之前，或者日程开始时间在查询截止时间之后，说明不在获取范围内
    return !(endDate < m_queryStartDate || solarDate > m_queryEndDate);
}

bool LunarDateInfo::addSolarMap(QMap<int, QDate> &solarMap, QDate &nextDate, int &count, const int addDays)
{
    qCDebug(CommonLogger) << "Attempting to add" << nextDate << "to solar map. Count:" << count;
    //如果获取到的时间在查询范围内
    if (isWithinTimeFrame(nextDate)) {
        qCDebug(CommonLogger) << "Adding" << nextDate << "to solar map. Count:" << count;
        solarMap[count] = nextDate;
    }
    count++;
    //    当结束重复为按多少次结束判断时，检查重复次数是否达到，达到则退出
    //    当重复次数达到最大限制直接返回
    //    duration > 0 表示结束与次数
    if ((m_recurenceRule->duration() > 0 && (m_recurenceRule->duration() - 1) < count) || count > RECURENCELIMIT) {
        qCDebug(CommonLogger) << "Stopping recurrence due to limit reached.";
        return true;
    }

    //更新查询开始时间
    nextDate = nextDate.addDays(addDays);

    //判断next是否有效,时间大于RRule的until
    //判断next是否大于查询的截止时间,这里应该比较date，而不是datetime，如果是非全天的日程，这个设计具体时间的问题，会导致返回的job个数出现问题
    if ((m_recurenceRule->duration() == 0 && nextDate > m_recurenceRule->endDt().date())
            || nextDate > m_queryEndDate) {
        qCDebug(CommonLogger) << "Stopping recurrence due to end date reached.";
        return true;
    }
    return false;
}
