// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef LUNARFESTIVALINDEX_H
#define LUNARFESTIVALINDEX_H

#include <QDate>
#include <QMap>
#include <QStringList>

// Precomputed lunar-festival dates for the supported 1900-2100 search range.
// The index is generated from the existing LunarCalendar implementation and
// keeps full-history festival search independent of astronomical calculations.
bool HasPrecomputedLunarFestivals(int year);
QMap<QDate, QStringList> PrecomputedLunarFestivalsForYear(int year);

#endif // LUNARFESTIVALINDEX_H
