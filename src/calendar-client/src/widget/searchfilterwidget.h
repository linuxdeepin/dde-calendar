// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef SEARCHFILTERWIDGET_H
#define SEARCHFILTERWIDGET_H

#include "daccount.h"

#include <DAbstractDialog>
#include <DLabel>
#include <DComboBox>
#include <DCheckBox>
#include <DDateEdit>
#include <DPushButton>
#include <DSuggestButton>
#include <DButtonBox>
#include <DFrame>

#include <QDate>
#include <QList>
#include <QSet>
#include <QString>

DWIDGET_USE_NAMESPACE

class QWidget;
class QScrollArea;
class QVBoxLayout;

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
    // 存在多个同类型账户时记录具体勾选的账户ID；为空表示所选类型下全部账户
    QSet<QString> selectedAccountIds;
    TimeRange timeRange = Unlimited;
    QDate customStart;
    QDate customEnd;

    bool isDefault() const;
    void reset();
    void computeDateRange(QDate &start, QDate &end) const;
    // 执行搜索时应使用的账户类型集合；仅节日时系统节日不区分账户（由本地账户模块生成）
    QSet<DAccount::Type> searchAccountTypes() const;
};

/**
 * @brief The SearchFilterWidget class
 * 搜索筛选浮层内容 UI（由 CTitleWidget 放入 DArrowRectangle 原生弹层中）
 */
class SearchFilterWidget : public DAbstractDialog
{
    Q_OBJECT
public:
    explicit SearchFilterWidget(QWidget *parent = nullptr);

    SearchFilter filter() const;
    void setFilter(const SearchFilter &filter);

    bool isFilterValid() const;

    /**
     * @brief refreshAccounts 从 AccountManager 重新读取真实账户列表并重建多选行
     */
    void refreshAccounts();

    /**
     * @brief expandAccountList 控制账户多选面板展开/收起（打开浮层时收起）
     */
    void expandAccountList(bool expand);

signals:
    void signalFilterConfirmed(const SearchFilter &filter);
    // 控件显隐导致尺寸变化时通知外层弹层重新计算大小
    void signalLayoutChanged();

private slots:
    void onObjectTypeChanged(int id);
    void onTimeRangeChanged(int index);
    void onResetClicked();
    void onConfirmClicked();
    void onAccountCheckClicked();
    void onSelectAllClicked(bool checked);

private:
    DLabel *m_titleLabel = nullptr;
    struct AccountRow {
        QString accountId;
        QString displayName;
        DAccount::Type type = DAccount::Account_Local;
        DCheckBox *checkBox = nullptr;
        QWidget *container = nullptr;
        DLabel *tagLabel = nullptr;
    };

    void buildUi();
    void rebuildAccountRows();
    void toggleAccountList();
    void updateAccountControlsEnabled();
    void updateCustomDateVisible();
    void updateConfirmButtonState();
    void updateThemeStyles();
    void updateAccountSummary();
    void updateAccountScrollHeight();
    void syncAllAccountsCheck();
    int checkedAccountCount() const;
    void setAllAccountsChecked(bool checked);
    SearchFilter collectFilter() const;
    QString accountSummaryText() const;

private:
    DButtonBox *m_objectTypeBox = nullptr;

    DComboBox *m_accountCombo = nullptr;
    QWidget *m_accountPanel = nullptr;
    QScrollArea *m_accountScroll = nullptr;
    QWidget *m_accountRowsContainer = nullptr;
    QVBoxLayout *m_accountRowsLayout = nullptr;
    DCheckBox *m_allAccountsCheck = nullptr;
    QList<AccountRow> m_accountRows;

    DComboBox *m_timeRangeCombo = nullptr;
    QWidget *m_customDateContainer = nullptr;
    DLabel *m_customStartLabel = nullptr;
    DDateEdit *m_customStartEdit = nullptr;
    DLabel *m_customEndLabel = nullptr;
    DDateEdit *m_customEndEdit = nullptr;
    DLabel *m_validationLabel = nullptr;

    DPushButton *m_resetBtn = nullptr;
    DSuggestButton *m_confirmBtn = nullptr;

    SearchFilter m_filter;
};

#endif // SEARCHFILTERWIDGET_H
