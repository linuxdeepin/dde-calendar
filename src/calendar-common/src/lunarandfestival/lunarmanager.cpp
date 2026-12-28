// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "lunarmanager.h"
#include "lunarcalendar.h"
#include "lunarfestivalindex.h"
#include "commondef.h"
#include "pinyin/pinyinsearch.h"

#include <QDebug>
#include <QMutex>
#include <QMutexLocker>

stLunarDayInfo SolarToLunar(qint32 year, qint32 month, qint32 day)
{
    // qCDebug(CommonLogger) << "Converting solar to lunar for date:" << year << month << day;
    stLunarDayInfo info;
    LunarCalendar *pcalendar = LunarCalendar::GetLunarCalendar(year);
    lunarInfo lday = pcalendar->SolarDayToLunarDay(month, day);
    info.GanZhiYear = GetGanZhiYear(lday.LunarYear);
    info.GanZhiMonth = GetGanZhiMonth(year, lday.MonthZhi);
    info.GanZhiDay = GetGanZhiDay(year, month, day);
    info.LunarMonthName = GetLunarMonthName(lday.LunarMonthName, lday.IsLeap);
    info.LunarDayName = GetLunarDayName(lday.LunarDay);
    info.Term = GetSolarTermName(lday.SolarTerm);
    info.SolarFestival = GetSolarDayFestival(year, month, day);
    info.LunarFestival = GetLunarDayFestival(lday.LunarMonthName, lday.LunarDay, lday.LunarMonthDays, lday.SolarTerm);
    info.Zodiac = GetYearZodiac(lday.LunarYear);
    return info;
}

/**
 * 获取指定公历月份的农历数据
 * year,month 公历年，月
 * fill 是否用上下月数据补齐首尾空缺，首例数据从周日开始
 */
LunarMonthInfo GetLunarMonthCalendar(qint32 year, qint32 month, bool fill)
{
    // qCDebug(CommonLogger) << "Getting lunar month calendar for:" << year << month << "with fill:" << fill;
    SolarMonthInfo solarMonth = GetSolarMonthCalendar(year, month, fill);
    return GetLunarMonthCalendar(solarMonth);
}

LunarMonthInfo GetLunarMonthCalendar(const SolarMonthInfo &solarMonth)
{
    // qCDebug(CommonLogger) << "Converting solar month calendar to lunar month calendar.";
    LunarMonthInfo lunarmonth;
    lunarmonth.FirstDayWeek = solarMonth.FirstDayWeek;
    lunarmonth.Days = solarMonth.Days;
    foreach (stDay d, solarMonth.Datas) {
        stLunarDayInfo info = SolarToLunar(d.Year, d.Month, d.Day);
        lunarmonth.Datas.append(info);
    }
    return lunarmonth;
}

/**
 * 公历某月日历
 * year,month 公历年，月
 * fill 是否用上下月数据补齐首尾空缺，首例数据从周日开始(7*6阵列)
 */
SolarMonthInfo GetSolarMonthCalendar(qint32 year, qint32 month, bool fill)
{
    qCDebug(CommonLogger) << "Getting solar month calendar for:" << year << month << "with fill:" << fill;
    SolarMonthInfo solarMonth;
    // 月份取值范围为 1~12，非法输入返回空结果，避免 month=13/-1 等伪日期继续传到下游
    if (month < 1 || month > 12) {
        return solarMonth;
    }
    int weekday = GetWeekday(year, month);
    int daycount = GetSolarMonthDays(year, month);
    // 本月的数据
    QList<stDay> daysData = GetMonthDays(year, month, 1, daycount);
    QList<int> YearMonth;
    if (fill) {
        if (weekday > 0) {
            //获取前一个月所在年份及月份（如果当前月份为1月则为前一年的十二月）
            YearMonth = GetPreMonth(year, month);
            int premonthyear = YearMonth.at(0);
            int premonth = YearMonth.at(1);
            GetSolarMonthDays(premonthyear, premonth);
            // 前一个月的天数
            int preMonthDays = GetSolarMonthDays(premonthyear, premonth);
            // 要补充上去的前一个月的数据
            QList<stDay> preMonthCompleteDaysData = GetMonthDays(premonthyear, premonth, preMonthDays - weekday + 1, preMonthDays);
            preMonthCompleteDaysData.append(daysData);
            daysData = preMonthCompleteDaysData;
        }
        YearMonth = GetNextMonth(year, month);
        int nextmonthyear = YearMonth.at(0);
        int nextmonth = YearMonth.at(1);
        int count = 6 * 7 - (weekday + daycount);
        // 要补充上去的下一个月的数据
        QList<stDay> nextMonthCompleteDaysData = GetMonthDays(nextmonthyear, nextmonth, 1, count);
        daysData.append(nextMonthCompleteDaysData);
    }
    solarMonth.FirstDayWeek = weekday;
    solarMonth.Days = daycount;
    solarMonth.Datas = daysData;
    return solarMonth;
}

QList<stDay> GetMonthDays(qint32 year, qint32 month, qint32 start, qint32 days)
{
    // qCDebug(CommonLogger) << "Getting month days for:" << year << month << "from" << start << "to" << days;
    QList<stDay> DayInfo;
    for (int day = start; day <= days; day++) {
        stDay stday = {year, month, day};
        DayInfo.append(stday);
    }
    return DayInfo;
}

QList<int> GetPreMonth(qint32 year, qint32 month)
{
    // qCDebug(CommonLogger) << "Getting previous month for:" << year << month;
    QList<int> datas;
    int preYear, preMonth;
    if (month == 1) {
        preYear = year - 1;
        preMonth = 12;
    } else {
        preYear = year;
        preMonth = month - 1;
    }
    datas.append(preYear);
    datas.append(preMonth);
    return datas;
}

QList<int> GetNextMonth(qint32 year, qint32 month)
{
    // qCDebug(CommonLogger) << "Getting next month for:" << year << month;
    QList<int> datas;
    int nextYear, nextMonth;
    if (month == 12) {
        nextYear = year + 1;
        nextMonth = 1;
    } else {
        nextYear = year;
        nextMonth = month + 1;
    }
    datas.append(nextYear);
    datas.append(nextMonth);
    return datas;
}

namespace {

QMap<int, QList<stDayFestival>> &festivalYearCache()
{
    static QMap<int, QList<stDayFestival>> cache;
    return cache;
}

QMutex &festivalYearCacheMutex()
{
    static QMutex mutex;
    return mutex;
}

void appendFestivalNames(QMap<QDate, QStringList> &target, const QDate &date, const QString &names)
{
    if (!date.isValid() || names.isEmpty()) {
        return;
    }
    for (const QString &name : names.split(',')) {
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        QStringList &dateNames = target[date];
        if (!dateNames.contains(trimmed)) {
            dateNames.append(trimmed);
        }
    }
}

QList<stDayFestival> buildFestivalsForYear(int year)
{
    QMap<QDate, QStringList> solar;
    for (auto it = solarFestivals.cbegin(); it != solarFestivals.cend(); ++it) {
        const int key = it.key();
        const int month = key / 100;
        const int day = key % 100;
        appendFestivalNames(solar, QDate(year, month, day), GetSolarDayFestival(year, month, day));
    }

    // These two movable festivals are not in the fixed-date map. The possible
    // 7-day windows are [8,14] in May and [15,21] in June.
    for (int day = 8; day <= 14; ++day) {
        appendFestivalNames(solar, QDate(year, 5, day), GetSolarDayFestival(year, 5, day));
    }
    for (int day = 15; day <= 21; ++day) {
        appendFestivalNames(solar, QDate(year, 6, day), GetSolarDayFestival(year, 6, day));
    }

    const QMap<QDate, QStringList> lunar = HasPrecomputedLunarFestivals(year)
        ? PrecomputedLunarFestivalsForYear(year)
        : LunarCalendar::GetLunarCalendar(year)->GetLunarFestivalDays();
    QMap<QDate, QStringList> festivals = solar;
    for (auto it = lunar.cbegin(); it != lunar.cend(); ++it) {
        for (const QString &name : it.value()) {
            QStringList &dateNames = festivals[it.key()];
            if (!dateNames.contains(name)) {
                dateNames.append(name);
            }
        }
    }

    QList<stDayFestival> result;
    for (auto it = festivals.cbegin(); it != festivals.cend(); ++it) {
        if (it.value().isEmpty()) {
            continue;
        }
        stDayFestival day;
        day.date = QDateTime(it.key(), QTime(0, 0), Qt::UTC);
        day.Festivals = it.value();
        result.append(day);
    }
    return result;
}

QList<stDayFestival> cachedFestivalsForYear(int year)
{
    QMutexLocker locker(&festivalYearCacheMutex());
    auto it = festivalYearCache().constFind(year);
    if (it != festivalYearCache().constEnd()) {
        return it.value();
    }
    locker.unlock();

    const QList<stDayFestival> built = buildFestivalsForYear(year);
    locker.relock();
    festivalYearCache().insert(year, built);
    return built;
}

void clearFestivalYearCache()
{
    QMutexLocker locker(&festivalYearCacheMutex());
    festivalYearCache().clear();
}

} // namespace

/**
 * @brief  GetFestivalsInRange 获取指定范围内的节日信息集合
 * @param start 起始时间
 * @param end 结束时间
 */
QList<stDayFestival> GetFestivalsInRange(const QDateTime &start, const QDateTime &end)
{
    qCDebug(CommonLogger) << "Getting festivals in range:" << start.toString() << "to" << end.toString();
    QList<stDayFestival> festivaldays;
    if (start <= end) {
        const QDate startDate = start.date();
        const QDate endDate = end.date();
        const int days = static_cast<int>(start.daysTo(end) + 1);

        for (int year = startDate.year(); year <= endDate.year(); ++year) {
            const QList<stDayFestival> yearFestivals = cachedFestivalsForYear(year);
            for (const stDayFestival &festival : yearFestivals) {
                const QDate date = festival.date.date();
                if (date < startDate || date > endDate) {
                    continue;
                }
                festivaldays.append(festival);
            }
        }
    } else {
        qCWarning(CommonLogger) << "Invalid date range: start date" << start.toString() << "is later than end date" << end.toString();
    }
    qCDebug(CommonLogger) << "Found" << festivaldays.size() << "days in the specified range";
    return festivaldays;
}
/**
 * @brief FilterDayFestival 过滤节日信息
 * @param festivaldays 节日信息
 * @param querykey 拼音
 * @return 节日信息
 */
namespace {

bool festivalNameMatches(const QString &name, const QString &querykey, bool canPinyin)
{
    if (name.contains(querykey)) {
        return true;
    }
    if (canPinyin && pinyinsearch::getPinPinSearch()->PinyinMatch(name, querykey)) {
        return true;
    }
    return false;
}

} // namespace

bool CanQueryFestival(const QString &querykey)
{
    if (querykey.isEmpty()) {
        return true;
    }
    pinyinsearch *search = pinyinsearch::getPinPinSearch();
    const bool canPinyin = search->CanQueryByPinyin(querykey);
    for (auto it = solarFestivals.cbegin(); it != solarFestivals.cend(); ++it) {
        const QStringList names = it.value().split(',');
        for (const QString &name : names) {
            if (!name.isEmpty() && festivalNameMatches(name, querykey, canPinyin)) {
                return true;
            }
        }
    }
    for (auto it = lunarFestival.cbegin(); it != lunarFestival.cend(); ++it) {
        if (festivalNameMatches(it.value(), querykey, canPinyin)) {
            return true;
        }
    }
    const QStringList extraNames = {
        QStringLiteral("除夕"),
        QStringLiteral("清明节"),
        QStringLiteral("母亲节"),
        QStringLiteral("父亲节"),
    };
    for (const QString &name : extraNames) {
        if (festivalNameMatches(name, querykey, canPinyin)) {
            return true;
        }
    }
    return false;
}

QList<stDayFestival> FilterDayFestival(QList<stDayFestival> &festivaldays, const QString &querykey)
{
    qCDebug(CommonLogger) << "Filtering festivals with query key:" << querykey;
    QList<stDayFestival> m_festivaldays;
    if (!querykey.isEmpty() && !CanQueryFestival(querykey)) {
        qCDebug(CommonLogger) << "Query key cannot match any festival, skipping day scan";
        return m_festivaldays;
    }
    pinyinsearch *search = pinyinsearch::getPinPinSearch();
    const bool canPinyin = querykey.isEmpty() ? false : search->CanQueryByPinyin(querykey);

    for (int i = 0; i < festivaldays.size(); i++) {
        stDayFestival m_festivals{};
        QStringList festivals = festivaldays.at(i).Festivals;
        QDateTime festivalsdate = festivaldays.at(i).date;

        for (int j = 0; j < festivals.size(); j++) {
            if (festivals.at(j).contains(querykey))
                m_festivals.Festivals.append(festivals.at(j));
            if (canPinyin && search->PinyinMatch(festivals.at(j), querykey))
                m_festivals.Festivals.append(festivals.at(j));
        }

        if (m_festivals.Festivals.isEmpty())
            continue;

        m_festivals.date = festivalsdate;
        m_festivaldays.append(m_festivals);
    }
    qCDebug(CommonLogger) << "Filtered festivals count:" << m_festivaldays.size();
    return m_festivaldays;
}

void logOffEmptyData()
{
    // qCDebug(CommonLogger) << "Logging off empty data from LunarCalendar.";
    clearFestivalYearCache();
    LunarCalendar::LogOffEmptyData();
}
