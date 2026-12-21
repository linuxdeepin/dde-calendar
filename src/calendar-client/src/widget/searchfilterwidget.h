// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef SEARCHFILTERWIDGET_H
#define SEARCHFILTERWIDGET_H

#include "daccount.h"

#include <DWidget>
#include <DLabel>
#include <DComboBox>
#include <DDateEdit>
#include <DPushButton>
#include <DRadioButton>

#include <QDate>
#include <QSet>
#include <QButtonGroup>

DWIDGET_USE_NAMESPACE

/**
 * @brief The SearchFilter struct
 * 搜索筛选条件数据结构
 */
struct SearchFilter
{
    enum ObjectType { All, ScheduleOnly, FestivalOnly };
    enum TimeRange { Unlimited, Today, ThreeDays, OneWeek, OneMonth, OneYear, Custom };

    ObjectType objectType = All;
    QSet<DAccount::Type> selectedAccountTypes;
    TimeRange timeRange = Unlimited;
    QDate customStart;
    QDate customEnd;

    bool isDefault() const;
    void reset();
    void computeDateRange(QDate &start, QDate &end) const;
};

/**
 * @brief The SearchFilterWidget class
 * 搜索筛选浮层 UI
 */
class SearchFilterWidget : public DWidget
{
    Q_OBJECT
public:
    explicit SearchFilterWidget(QWidget *parent = nullptr);

    SearchFilter filter() const;
    void setFilter(const SearchFilter &filter);

    bool isFilterValid() const;

signals:
    void signalFilterConfirmed(const SearchFilter &filter);

private slots:
    void onObjectTypeChanged(int id);
    void onTimeRangeChanged(int index);
    void onAccountItemChanged();
    void onResetClicked();
    void onConfirmClicked();

private:
    void updateAccountControlsEnabled();
    void updateCustomDateVisible();
    void updateConfirmButtonState();
    void updateAccountSummary();
    SearchFilter collectFilter() const;

private:
    DRadioButton *m_allRadio = nullptr;
    DRadioButton *m_scheduleOnlyRadio = nullptr;
    DRadioButton *m_festivalOnlyRadio = nullptr;
    QButtonGroup *m_objectTypeGroup = nullptr;

    DComboBox *m_accountCombo = nullptr;
    DLabel *m_accountSummaryLabel = nullptr;

    DComboBox *m_timeRangeCombo = nullptr;
    DLabel *m_customStartLabel = nullptr;
    DDateEdit *m_customStartEdit = nullptr;
    DLabel *m_customEndLabel = nullptr;
    DDateEdit *m_customEndEdit = nullptr;
    DLabel *m_validationLabel = nullptr;

    DPushButton *m_resetBtn = nullptr;
    DPushButton *m_confirmBtn = nullptr;

    SearchFilter m_filter;
};

#endif // SEARCHFILTERWIDGET_H
