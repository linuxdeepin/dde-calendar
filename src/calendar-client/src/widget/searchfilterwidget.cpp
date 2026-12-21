// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "searchfilterwidget.h"
#include "commondef.h"

#include <DFontSizeManager>
#include <DGuiApplicationHelper>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QStandardItemModel>
#include <QMetaType>

bool SearchFilter::isDefault() const
{
    if (objectType != All)
        return false;
    if (timeRange != Unlimited)
        return false;
    if (selectedAccountTypes.size() != 3)
        return false;
    if (!selectedAccountTypes.contains(DAccount::Account_Local))
        return false;
    if (!selectedAccountTypes.contains(DAccount::Account_UnionID))
        return false;
    if (!selectedAccountTypes.contains(DAccount::Account_CalDav))
        return false;
    return true;
}

void SearchFilter::reset()
{
    objectType = All;
    selectedAccountTypes.clear();
    selectedAccountTypes.insert(DAccount::Account_Local);
    selectedAccountTypes.insert(DAccount::Account_UnionID);
    selectedAccountTypes.insert(DAccount::Account_CalDav);
    timeRange = Unlimited;
    customStart = QDate();
    customEnd = QDate();
}

void SearchFilter::computeDateRange(QDate &start, QDate &end) const
{
    QDate today = QDate::currentDate();
    switch (timeRange) {
    case Unlimited:
        start = QDate(1900, 1, 1);
        end = QDate(2099, 12, 31);
        break;
    case Today:
        start = today;
        end = today;
        break;
    case ThreeDays:
        start = today;
        end = today.addDays(3);
        break;
    case OneWeek:
        start = today;
        end = today.addDays(7);
        break;
    case OneMonth:
        start = today;
        end = today.addMonths(1);
        break;
    case OneYear:
        start = today;
        end = today.addYears(1);
        break;
    case Custom:
        start = customStart;
        end = customEnd;
        break;
    }
}

SearchFilterWidget::SearchFilterWidget(QWidget *parent)
    : DWidget(parent)
{
    qRegisterMetaType<SearchFilter>("SearchFilter");
    m_filter.reset();

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 12, 16, 12);
    mainLayout->setSpacing(10);

    // 对象类型
    DLabel *objectLabel = new DLabel(tr("Object type"), this);
    DFontSizeManager::instance()->bind(objectLabel, DFontSizeManager::T6);
    mainLayout->addWidget(objectLabel);

    m_allRadio = new DRadioButton(tr("All"), this);
    m_scheduleOnlyRadio = new DRadioButton(tr("Schedules only"), this);
    m_festivalOnlyRadio = new DRadioButton(tr("Festivals only"), this);
    m_allRadio->setChecked(true);

    m_objectTypeGroup = new QButtonGroup(this);
    m_objectTypeGroup->addButton(m_allRadio, SearchFilter::All);
    m_objectTypeGroup->addButton(m_scheduleOnlyRadio, SearchFilter::ScheduleOnly);
    m_objectTypeGroup->addButton(m_festivalOnlyRadio, SearchFilter::FestivalOnly);

    QHBoxLayout *objectLayout = new QHBoxLayout;
    objectLayout->setSpacing(12);
    objectLayout->addWidget(m_allRadio);
    objectLayout->addWidget(m_scheduleOnlyRadio);
    objectLayout->addWidget(m_festivalOnlyRadio);
    objectLayout->addStretch();
    mainLayout->addLayout(objectLayout);

    // 账户筛选
    DLabel *accountLabel = new DLabel(tr("Account filter"), this);
    DFontSizeManager::instance()->bind(accountLabel, DFontSizeManager::T6);
    mainLayout->addWidget(accountLabel);

    m_accountCombo = new DComboBox(this);
    QStandardItemModel *accountModel = new QStandardItemModel(this);
    QList<QPair<QString, DAccount::Type>> accountItems = {
        {tr("Local account"), DAccount::Account_Local},
        {tr("UOS ID"), DAccount::Account_UnionID},
        {tr("Third-party account"), DAccount::Account_CalDav}
    };
    for (const auto &item : accountItems) {
        QStandardItem *modelItem = new QStandardItem(item.first);
        modelItem->setCheckable(true);
        modelItem->setCheckState(Qt::Checked);
        modelItem->setData(item.second, Qt::UserRole);
        accountModel->appendRow(modelItem);
    }
    m_accountCombo->setModel(accountModel);
    m_accountCombo->setEditable(false);
    mainLayout->addWidget(m_accountCombo);

    m_accountSummaryLabel = new DLabel(this);
    mainLayout->addWidget(m_accountSummaryLabel);

    // 时间范围
    DLabel *timeLabel = new DLabel(tr("Time range"), this);
    DFontSizeManager::instance()->bind(timeLabel, DFontSizeManager::T6);
    mainLayout->addWidget(timeLabel);

    m_timeRangeCombo = new DComboBox(this);
    m_timeRangeCombo->addItem(tr("Unlimited"), SearchFilter::Unlimited);
    m_timeRangeCombo->addItem(tr("Today"), SearchFilter::Today);
    m_timeRangeCombo->addItem(tr("Within three days"), SearchFilter::ThreeDays);
    m_timeRangeCombo->addItem(tr("Within one week"), SearchFilter::OneWeek);
    m_timeRangeCombo->addItem(tr("Within one month"), SearchFilter::OneMonth);
    m_timeRangeCombo->addItem(tr("Within one year"), SearchFilter::OneYear);
    m_timeRangeCombo->addItem(tr("Custom"), SearchFilter::Custom);
    mainLayout->addWidget(m_timeRangeCombo);

    // 自定义日期
    QHBoxLayout *customStartLayout = new QHBoxLayout;
    m_customStartLabel = new DLabel(tr("Start date"), this);
    m_customStartEdit = new DDateEdit(this);
    m_customStartEdit->setCalendarPopup(true);
    customStartLayout->addWidget(m_customStartLabel);
    customStartLayout->addWidget(m_customStartEdit);
    mainLayout->addLayout(customStartLayout);

    QHBoxLayout *customEndLayout = new QHBoxLayout;
    m_customEndLabel = new DLabel(tr("End date"), this);
    m_customEndEdit = new DDateEdit(this);
    m_customEndEdit->setCalendarPopup(true);
    customEndLayout->addWidget(m_customEndLabel);
    customEndLayout->addWidget(m_customEndEdit);
    mainLayout->addLayout(customEndLayout);

    m_validationLabel = new DLabel(this);
    m_validationLabel->setWordWrap(true);
    m_validationLabel->setVisible(false);
    mainLayout->addWidget(m_validationLabel);

    // 底部按钮
    QHBoxLayout *btnLayout = new QHBoxLayout;
    btnLayout->addStretch();
    m_resetBtn = new DPushButton(tr("Reset"), this);
    m_confirmBtn = new DPushButton(tr("Confirm"), this);
    btnLayout->addWidget(m_resetBtn);
    btnLayout->addWidget(m_confirmBtn);
    mainLayout->addLayout(btnLayout);

    updateCustomDateVisible();
    updateAccountSummary();

    connect(m_objectTypeGroup, &QButtonGroup::idClicked, this, &SearchFilterWidget::onObjectTypeChanged);
    connect(m_timeRangeCombo, QOverload<int>::of(&DComboBox::currentIndexChanged), this, &SearchFilterWidget::onTimeRangeChanged);
    connect(accountModel, &QStandardItemModel::itemChanged, this, &SearchFilterWidget::onAccountItemChanged);
    connect(m_resetBtn, &DPushButton::clicked, this, &SearchFilterWidget::onResetClicked);
    connect(m_confirmBtn, &DPushButton::clicked, this, &SearchFilterWidget::onConfirmClicked);
}

SearchFilter SearchFilterWidget::filter() const
{
    return m_filter;
}

void SearchFilterWidget::setFilter(const SearchFilter &filter)
{
    m_filter = filter;

    m_objectTypeGroup->button(filter.objectType)->setChecked(true);

    m_timeRangeCombo->setCurrentIndex(filter.timeRange);

    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_accountCombo->model())) {
        for (int i = 0; i < model->rowCount(); ++i) {
            QStandardItem *item = model->item(i);
            DAccount::Type type = static_cast<DAccount::Type>(item->data(Qt::UserRole).toInt());
            item->setCheckState(filter.selectedAccountTypes.contains(type) ? Qt::Checked : Qt::Unchecked);
        }
    }

    if (filter.customStart.isValid())
        m_customStartEdit->setDate(filter.customStart);
    if (filter.customEnd.isValid())
        m_customEndEdit->setDate(filter.customEnd);

    updateAccountControlsEnabled();
    updateCustomDateVisible();
    updateAccountSummary();
    updateConfirmButtonState();
}

bool SearchFilterWidget::isFilterValid() const
{
    SearchFilter f = collectFilter();
    if (f.timeRange == SearchFilter::Custom) {
        if (!f.customStart.isValid() || !f.customEnd.isValid())
            return false;
        if (f.customEnd < f.customStart)
            return false;
    }
    if (f.selectedAccountTypes.isEmpty())
        return false;
    return true;
}

SearchFilter SearchFilterWidget::collectFilter() const
{
    SearchFilter f;

    f.objectType = static_cast<SearchFilter::ObjectType>(m_objectTypeGroup->checkedId());

    f.timeRange = static_cast<SearchFilter::TimeRange>(m_timeRangeCombo->currentData().toInt());

    f.selectedAccountTypes.clear();
    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(m_accountCombo->model())) {
        for (int i = 0; i < model->rowCount(); ++i) {
            QStandardItem *item = model->item(i);
            if (item->checkState() == Qt::Checked) {
                DAccount::Type type = static_cast<DAccount::Type>(item->data(Qt::UserRole).toInt());
                f.selectedAccountTypes.insert(type);
            }
        }
    }

    if (f.timeRange == SearchFilter::Custom) {
        f.customStart = m_customStartEdit->date();
        f.customEnd = m_customEndEdit->date();
    }

    return f;
}

void SearchFilterWidget::onObjectTypeChanged(int id)
{
    m_filter.objectType = static_cast<SearchFilter::ObjectType>(id);
    updateAccountControlsEnabled();
    updateConfirmButtonState();
}

void SearchFilterWidget::onTimeRangeChanged(int index)
{
    m_filter.timeRange = static_cast<SearchFilter::TimeRange>(m_timeRangeCombo->itemData(index).toInt());
    if (m_filter.timeRange == SearchFilter::Custom) {
        m_filter.customStart = m_customStartEdit->date();
        m_filter.customEnd = m_customEndEdit->date();
    }
    updateCustomDateVisible();
    updateConfirmButtonState();
}

void SearchFilterWidget::onAccountItemChanged()
{
    m_filter = collectFilter();
    updateAccountSummary();
    updateConfirmButtonState();
}

void SearchFilterWidget::onResetClicked()
{
    m_filter.reset();
    setFilter(m_filter);
}

void SearchFilterWidget::onConfirmClicked()
{
    m_filter = collectFilter();
    if (isFilterValid()) {
        emit signalFilterConfirmed(m_filter);
    }
}

void SearchFilterWidget::updateAccountControlsEnabled()
{
    bool isFestivalOnly = (m_objectTypeGroup->checkedId() == SearchFilter::FestivalOnly);
    m_accountCombo->setEnabled(!isFestivalOnly);
    m_accountSummaryLabel->setEnabled(!isFestivalOnly);
}

void SearchFilterWidget::updateCustomDateVisible()
{
    bool isCustom = (m_timeRangeCombo->currentData().toInt() == SearchFilter::Custom);
    m_customStartLabel->setVisible(isCustom);
    m_customStartEdit->setVisible(isCustom);
    m_customEndLabel->setVisible(isCustom);
    m_customEndEdit->setVisible(isCustom);
}

void SearchFilterWidget::updateConfirmButtonState()
{
    m_filter = collectFilter();
    SearchFilter f = m_filter;

    bool valid = true;
    if (f.timeRange == SearchFilter::Custom) {
        if (!f.customStart.isValid() || !f.customEnd.isValid()) {
            valid = false;
            m_validationLabel->setText(tr("Please select both start and end dates"));
        } else if (f.customEnd < f.customStart) {
            valid = false;
            m_validationLabel->setText(tr("End date cannot be earlier than start date"));
        } else {
            m_validationLabel->setText("");
        }
    } else {
        m_validationLabel->setText("");
    }

    if (f.selectedAccountTypes.isEmpty()) {
        valid = false;
        m_validationLabel->setText(tr("At least one account must be selected"));
    }

    m_validationLabel->setVisible(!m_validationLabel->text().isEmpty());
    m_confirmBtn->setEnabled(valid);
}

void SearchFilterWidget::updateAccountSummary()
{
    SearchFilter f = collectFilter();
    if (f.selectedAccountTypes.size() == 3) {
        m_accountSummaryLabel->setText(tr("All accounts"));
    } else if (f.selectedAccountTypes.isEmpty()) {
        m_accountSummaryLabel->setText(tr("No account selected"));
    } else {
        QStringList parts;
        if (f.selectedAccountTypes.contains(DAccount::Account_Local))
            parts << tr("Local account");
        if (f.selectedAccountTypes.contains(DAccount::Account_UnionID))
            parts << tr("UOS ID");
        if (f.selectedAccountTypes.contains(DAccount::Account_CalDav))
            parts << tr("Third-party account");
        m_accountSummaryLabel->setText(parts.join(", "));
    }
}
