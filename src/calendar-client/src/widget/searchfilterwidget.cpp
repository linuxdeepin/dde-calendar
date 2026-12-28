// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "searchfilterwidget.h"
#include "accountmanager.h"
#include "commondef.h"
#include "constants.h"
#include "dcaldavaccountstatus.h"
#include "dcaldavprofile.h"

#include <DFontSizeManager>
#include <DPalette>
#include <DGuiApplicationHelper>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLayout>
#include <QLocale>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QFontMetrics>
#include <QTimer>
#include <QAbstractButton>
#include <QMetaType>
#include <QStyle>
#include <functional>

DWIDGET_USE_NAMESPACE

namespace {
constexpr int kFilterContentWidth = 360;
constexpr int kControlHeight = 32;
constexpr int kComboHeight = 34;
constexpr int kFilterWidgetWidth = kFilterContentWidth + 40;

// DComboBox 子类：点击只切换内联多选面板，不使用 QComboBox 自带的单选浮动列表。
class AccountFilterComboBox : public DComboBox
{
public:
    explicit AccountFilterComboBox(QWidget *parent = nullptr)
        : DComboBox(parent)
    {
    }

    std::function<void()> popupRequested;

    void showPopup() override
    {
        if (popupRequested)
            popupRequested();
    }
};

// QCheckBox（DTK6 中 DCheckBox 为其别名）：点击“全选账户”时由本类统一驱动全部账户行，
// 避免 QCheckBox 自带的三态循环与“全选/全不选”的预期不符。
class SelectAllCheckBox : public DCheckBox
{
public:
    explicit SelectAllCheckBox(QWidget *parent = nullptr)
        : DCheckBox(parent)
    {
    }

    std::function<void()> onToggle;

protected:
    void nextCheckState() override
    {
        if (onToggle) {
            onToggle();
            return;
        }
        DCheckBox::nextCheckState();
    }
};

QString typeTagText(DAccount::Type type)
{
    switch (type) {
    case DAccount::Account_Local:
        return SearchFilterWidget::tr("Local");
    case DAccount::Account_UnionID:
        return SearchFilterWidget::tr("Cloud sync");
    case DAccount::Account_CalDav:
        return SearchFilterWidget::tr("Third-party");
    default:
        return QString();
    }
}

QString accountDisplayTitle(const DAccount::Ptr &account)
{
    if (account.isNull())
        return QString();

    switch (account->accountType()) {
    case DAccount::Account_Local: {
        const QString name = account->accountName().isEmpty()
            ? account->displayName() : account->accountName();
        return name.isEmpty() ? SearchFilterWidget::tr("Local account") : name;
    }
    case DAccount::Account_UnionID: {
        const QString name = account->accountName().isEmpty()
            ? account->displayName() : account->accountName();
        if (name.isEmpty())
            return SearchFilterWidget::tr("UOS ID");
        if (name.startsWith(QStringLiteral("UOS ID"), Qt::CaseInsensitive))
            return name;
        return SearchFilterWidget::tr("UOS ID") + QStringLiteral(" (%1)").arg(name);
    }
    case DAccount::Account_CalDav: {
        const QString name = account->displayName().isEmpty()
            ? account->accountName() : account->displayName();
        if (name.isEmpty())
            return SearchFilterWidget::tr("Third-party account");
        const DCalDavAccountStatus status = gAccountManager->getCalDavAccountStatus(account->accountID());
        return DCalDavProviderProfile::accountDisplayName(
            static_cast<DCalDavProviderProfile::ProviderType>(status.providerType), name);
    }
    default:
        return account->displayName().isEmpty() ? account->accountName() : account->displayName();
    }
}
}

QSet<DAccount::Type> SearchFilter::searchAccountTypes() const
{
    // PMS Story #42991：仅节日时系统节日不区分账户，忽略账户勾选；
    // 节日由本地账户模块生成，因此查询时固定只查本地账户。
    if (objectType == FestivalOnly)
        return { DAccount::Account_Local };
    return selectedAccountTypes;
}

bool SearchFilter::isDefault() const
{
    if (objectType != All)
        return false;
    if (timeRange != Unlimited)
        return false;
    if (!selectedAccountIds.isEmpty())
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
    selectedAccountIds.clear();
    timeRange = Unlimited;
    customStart = QDate();
    customEnd = QDate();
}

void SearchFilter::computeDateRange(QDate &start, QDate &end) const
{
    QDate today = QDate::currentDate();
    switch (timeRange) {
    case Unlimited:
        // 全部历史与未来已入库日程：使用应用支持的有效日期范围
        start = QDate(DDECalendar::QueryEarliestYear, 1, 1);
        end = QDate(DDECalendar::QueryLatestYear, 12, 31);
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
    : DAbstractDialog(parent)
{
    qRegisterMetaType<SearchFilter>("SearchFilter");
    m_filter.reset();

    setObjectName("SearchFilterWidget");
    setAccessibleName("SearchFilterWidget");
    setWindowTitle(tr("Search filters"));
    setFixedWidth(kFilterWidgetWidth);
    // 普通无边框弹窗：点击弹窗外部或按 Esc 自动关闭（无气泡箭头、无关闭按钮）
    setWindowFlags(Qt::Popup);
    setModal(false);
    setAttribute(Qt::WA_DeleteOnClose, false);

    buildUi();

    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged,
            this, [this]() { updateThemeStyles(); });
    connect(gAccountManager, &AccountManager::signalAccountUpdate,
            this, &SearchFilterWidget::refreshAccounts);
    connect(gAccountManager, &AccountManager::signalAccountDataUpdate,
            this, &SearchFilterWidget::refreshAccounts);

    rebuildAccountRows();
    updateThemeStyles();
    setFilter(m_filter);
    adjustSize();
}

void SearchFilterWidget::buildUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(20, 16, 20, 16);
    mainLayout->setSpacing(10);

    // 顶部标题：按原型图放在左上角；无关闭按钮、无“已放宽至全部历史”等说明文案
    m_titleLabel = new DLabel(tr("Search filters"), this);
    m_titleLabel->setObjectName("SearchFilterTitle");
    m_titleLabel->setAccessibleName("SearchFilterTitle");
    DFontSizeManager::instance()->bind(m_titleLabel, DFontSizeManager::T5, QFont::DemiBold);
    mainLayout->addWidget(m_titleLabel);

    // 标题与内容之间的分割线（参考产品弹层在标题下有原生分割线）
    DHorizontalLine *headerLine = new DHorizontalLine(this);
    headerLine->setObjectName("SearchFilterHeaderLine");
    mainLayout->addWidget(headerLine);

    // 对象类型：DTK 原生 DButtonBox 分段控件（与标题栏 年/月/周/日 切换一致）
    QVBoxLayout *objectSection = new QVBoxLayout;
    objectSection->setContentsMargins(0, 0, 0, 0);
    objectSection->setSpacing(6);

    DLabel *objectLabel = new DLabel(tr("Object type"), this);
    objectLabel->setObjectName("ObjectTypeLabel");
    DFontSizeManager::instance()->bind(objectLabel, DFontSizeManager::T7);

    m_objectTypeBox = new DButtonBox(this);
    m_objectTypeBox->setObjectName("ObjectTypeButtonBox");
    m_objectTypeBox->setAccessibleName("ObjectTypeButtonBox");
    m_objectTypeBox->setFixedSize(kFilterContentWidth, kControlHeight);

    DButtonBoxButton *allButton = new DButtonBoxButton(tr("All"), m_objectTypeBox);
    allButton->setObjectName("ObjectTypeAllButton");
    allButton->setAccessibleName("ObjectTypeAllButton");
    DButtonBoxButton *scheduleButton = new DButtonBoxButton(tr("Schedules only"), m_objectTypeBox);
    scheduleButton->setObjectName("ObjectTypeScheduleButton");
    scheduleButton->setAccessibleName("ObjectTypeScheduleButton");
    DButtonBoxButton *festivalButton = new DButtonBoxButton(tr("Festivals only"), m_objectTypeBox);
    festivalButton->setObjectName("ObjectTypeFestivalButton");
    festivalButton->setAccessibleName("ObjectTypeFestivalButton");

    QFont viewFont;
    viewFont.setWeight(QFont::Medium);
    viewFont.setPixelSize(DDECalendar::FontSizeFourteen);
    for (DButtonBoxButton *button : { allButton, scheduleButton, festivalButton }) {
        button->setFixedSize(kFilterContentWidth / 3, kControlHeight);
        button->setFont(viewFont);
        button->setFocusPolicy(Qt::TabFocus);
    }
    m_objectTypeBox->setButtonList({ allButton, scheduleButton, festivalButton }, true);
    m_objectTypeBox->setId(allButton, SearchFilter::All);
    m_objectTypeBox->setId(scheduleButton, SearchFilter::ScheduleOnly);
    m_objectTypeBox->setId(festivalButton, SearchFilter::FestivalOnly);

    objectSection->addWidget(objectLabel);
    objectSection->addWidget(m_objectTypeBox);
    mainLayout->addLayout(objectSection);

    // 账户筛选：DComboBox 头部（显示选中账户摘要）+ 内联可勾选多选面板
    QVBoxLayout *accountSection = new QVBoxLayout;
    accountSection->setContentsMargins(0, 0, 0, 0);
    accountSection->setSpacing(6);

    DLabel *accountLabel = new DLabel(tr("Account filter"), this);
    accountLabel->setObjectName("AccountFilterLabel");
    DFontSizeManager::instance()->bind(accountLabel, DFontSizeManager::T7);

    AccountFilterComboBox *accountCombo = new AccountFilterComboBox(this);
    accountCombo->popupRequested = [this]() { toggleAccountList(); };
    m_accountCombo = accountCombo;
    m_accountCombo->setObjectName("AccountFilterCombo");
    m_accountCombo->setAccessibleName("AccountFilterCombo");
    m_accountCombo->setFixedHeight(kComboHeight);
    m_accountCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_accountCombo->setEditable(false);
    m_accountCombo->setPlaceholderText(tr("All accounts"));

    m_accountPanel = new QWidget(this);
    m_accountPanel->setObjectName("AccountListPanel");
    m_accountPanel->setAccessibleName("AccountListPanel");
    QVBoxLayout *panelLayout = new QVBoxLayout(m_accountPanel);
    panelLayout->setContentsMargins(6, 6, 6, 6);
    panelLayout->setSpacing(2);

    // 与下方账户行使用同样的左/右内边距和高度，保证复选框左边缘对齐
    QWidget *allAccountsRow = new QWidget(m_accountPanel);
    allAccountsRow->setObjectName("AccountSelectAllRow");
    QHBoxLayout *allAccountsRowLayout = new QHBoxLayout(allAccountsRow);
    allAccountsRowLayout->setContentsMargins(8, 2, 10, 2);
    allAccountsRowLayout->setSpacing(8);

    SelectAllCheckBox *allAccountsCheck = new SelectAllCheckBox(allAccountsRow);
    allAccountsCheck->setObjectName("AccountSelectAllCheck");
    allAccountsCheck->setAccessibleName("AccountSelectAllCheck");
    allAccountsCheck->setText(tr("All accounts (selected by default)"));
    allAccountsCheck->setFocusPolicy(Qt::NoFocus);
    allAccountsCheck->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    allAccountsCheck->setMinimumHeight(28);
    allAccountsCheck->onToggle = [this]() { onSelectAllClicked(false); };
    DFontSizeManager::instance()->bind(allAccountsCheck, DFontSizeManager::T6);
    m_allAccountsCheck = allAccountsCheck;
    allAccountsRowLayout->addWidget(allAccountsCheck);
    panelLayout->addWidget(allAccountsRow);

    // 账户列表放入滚动区：绑定多个第三方账户时内部滚动，避免撑破筛选弹窗
    m_accountScroll = new QScrollArea(m_accountPanel);
    m_accountScroll->setObjectName("AccountListScroll");
    m_accountScroll->setWidgetResizable(true);
    m_accountScroll->setFrameShape(QFrame::NoFrame);
    m_accountScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_accountScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_accountScroll->viewport()->setAutoFillBackground(false);
    m_accountRowsContainer = new QWidget(m_accountScroll);
    m_accountRowsContainer->setObjectName("AccountListRows");
    m_accountRowsLayout = new QVBoxLayout(m_accountRowsContainer);
    m_accountRowsLayout->setContentsMargins(0, 0, 0, 0);
    m_accountRowsLayout->setSpacing(2);
    m_accountScroll->setWidget(m_accountRowsContainer);
    panelLayout->addWidget(m_accountScroll);

    accountSection->addWidget(accountLabel);
    accountSection->addWidget(m_accountCombo);
    accountSection->addWidget(m_accountPanel);
    m_accountPanel->hide();
    mainLayout->addLayout(accountSection);

    // 时间范围：DComboBox + 下拉支持项说明
    QVBoxLayout *timeSection = new QVBoxLayout;
    timeSection->setContentsMargins(0, 0, 0, 0);
    timeSection->setSpacing(6);

    DLabel *timeLabel = new DLabel(tr("Time range"), this);
    timeLabel->setObjectName("TimeRangeLabel");
    DFontSizeManager::instance()->bind(timeLabel, DFontSizeManager::T7);

    m_timeRangeCombo = new DComboBox(this);
    m_timeRangeCombo->setObjectName("TimeRangeCombo");
    m_timeRangeCombo->setAccessibleName("TimeRangeCombo");
    m_timeRangeCombo->setFixedHeight(kComboHeight);
    m_timeRangeCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_timeRangeCombo->addItem(tr("Unlimited (all history and future)"), SearchFilter::Unlimited);
    m_timeRangeCombo->addItem(tr("Today"), SearchFilter::Today);
    m_timeRangeCombo->addItem(tr("Within three days"), SearchFilter::ThreeDays);
    m_timeRangeCombo->addItem(tr("Within one week"), SearchFilter::OneWeek);
    m_timeRangeCombo->addItem(tr("Within one month"), SearchFilter::OneMonth);
    m_timeRangeCombo->addItem(tr("Within one year"), SearchFilter::OneYear);
    m_timeRangeCombo->addItem(tr("Custom"), SearchFilter::Custom);

    timeSection->addWidget(timeLabel);
    timeSection->addWidget(m_timeRangeCombo);
    mainLayout->addLayout(timeSection);

    // 自定义日期：DTK 原生 DDateEdit + QFormLayout
    m_customDateContainer = new QWidget(this);
    m_customDateContainer->setObjectName("CustomDateContainer");
    QFormLayout *customLayout = new QFormLayout(m_customDateContainer);
    customLayout->setContentsMargins(0, 0, 0, 0);
    customLayout->setHorizontalSpacing(12);
    customLayout->setVerticalSpacing(8);
    customLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    customLayout->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_customStartLabel = new DLabel(tr("Start date"), m_customDateContainer);
    m_customStartLabel->setObjectName("CustomStartDateLabel");
    DFontSizeManager::instance()->bind(m_customStartLabel, DFontSizeManager::T6);
    m_customStartEdit = new DDateEdit(m_customDateContainer);
    m_customStartEdit->setObjectName("CustomStartDateEdit");
    m_customStartEdit->setAccessibleName("CustomStartDateEdit");
    m_customStartEdit->setCalendarPopup(true);
    m_customStartEdit->setFixedHeight(kComboHeight);
    m_customStartEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_customStartEdit->setDate(QDate::currentDate());

    m_customEndLabel = new DLabel(tr("End date"), m_customDateContainer);
    m_customEndLabel->setObjectName("CustomEndDateLabel");
    DFontSizeManager::instance()->bind(m_customEndLabel, DFontSizeManager::T6);
    m_customEndEdit = new DDateEdit(m_customDateContainer);
    m_customEndEdit->setObjectName("CustomEndDateEdit");
    m_customEndEdit->setAccessibleName("CustomEndDateEdit");
    m_customEndEdit->setCalendarPopup(true);
    m_customEndEdit->setFixedHeight(kComboHeight);
    m_customEndEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_customEndEdit->setDate(QDate::currentDate());

    customLayout->addRow(m_customStartLabel, m_customStartEdit);
    customLayout->addRow(m_customEndLabel, m_customEndEdit);
    m_customDateContainer->setVisible(false);
    mainLayout->addWidget(m_customDateContainer);

    // 校验提示
    m_validationLabel = new DLabel(this);
    m_validationLabel->setObjectName("FilterValidationLabel");
    m_validationLabel->setAccessibleName("FilterValidationLabel");
    m_validationLabel->setWordWrap(true);
    DFontSizeManager::instance()->bind(m_validationLabel, DFontSizeManager::T8);
    m_validationLabel->setVisible(false);
    mainLayout->addWidget(m_validationLabel);

    DHorizontalLine *footerLine = new DHorizontalLine(this);
    footerLine->setObjectName("SearchFilterFooterLine");
    mainLayout->addWidget(footerLine);

    // 底部按钮：DPushButton + DSuggestButton（DTK 原生主次按钮）
    QHBoxLayout *btnLayout = new QHBoxLayout;
    btnLayout->setContentsMargins(0, 0, 0, 0);
    btnLayout->setSpacing(10);
    btnLayout->addStretch();
    m_resetBtn = new DPushButton(tr("Reset"), this);
    m_resetBtn->setObjectName("ResetBtn");
    m_resetBtn->setAccessibleName("ResetBtn");
    m_resetBtn->setFixedSize(84, kControlHeight);
    m_confirmBtn = new DSuggestButton(tr("Confirm"), this);
    m_confirmBtn->setObjectName("ConfirmBtn");
    m_confirmBtn->setAccessibleName("ConfirmBtn");
    m_confirmBtn->setFixedSize(84, kControlHeight);
    btnLayout->addWidget(m_resetBtn);
    btnLayout->addWidget(m_confirmBtn);
    mainLayout->addLayout(btnLayout);

    connect(m_objectTypeBox, &DButtonBox::buttonClicked, this, [this](QAbstractButton *button) {
        if (button)
            onObjectTypeChanged(m_objectTypeBox->id(button));
    });
    connect(m_timeRangeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SearchFilterWidget::onTimeRangeChanged);
    connect(m_resetBtn, &DPushButton::clicked, this, &SearchFilterWidget::onResetClicked);
    connect(m_confirmBtn, &DPushButton::clicked, this, &SearchFilterWidget::onConfirmClicked);
    connect(m_customStartEdit, &DDateEdit::dateChanged, this, &SearchFilterWidget::updateConfirmButtonState);
    connect(m_customEndEdit, &DDateEdit::dateChanged, this, &SearchFilterWidget::updateConfirmButtonState);
}

void SearchFilterWidget::rebuildAccountRows()
{
    if (!m_accountPanel)
        return;

    for (const AccountRow &row : m_accountRows) {
        if (row.container) {
            if (m_accountRowsLayout)
                m_accountRowsLayout->removeWidget(row.container);
            // 立即隐藏并脱离父控件，避免 deleteLater 生效前这些旧行以 (0,0) 几何叠在“全选账户”行上
            row.container->hide();
            row.container->setParent(nullptr);
            row.container->deleteLater();
        }
    }
    m_accountRows.clear();

    struct AccountSeed {
        QString accountId;
        QString displayName;
        DAccount::Type type;
    };
    QList<AccountSeed> seeds;
    const QList<AccountItem::Ptr> accounts = gAccountManager->getAccountList();
    for (const AccountItem::Ptr &item : accounts) {
        if (item.isNull() || item->getAccount().isNull())
            continue;
        const DAccount::Ptr account = item->getAccount();
        seeds.append({ account->accountID(), accountDisplayTitle(account), account->accountType() });
    }
    if (seeds.isEmpty()) {
        // 账户数据尚未加载（或单元测试环境）：退回按账户类型提供多选，保持功能可用
        seeds.append({ QString(), tr("Local account"), DAccount::Account_Local });
        seeds.append({ QString(), tr("UOS ID"), DAccount::Account_UnionID });
        seeds.append({ QString(), tr("Third-party account"), DAccount::Account_CalDav });
    }

    for (const AccountSeed &seed : seeds) {
        QWidget *rowWidget = new QWidget(m_accountPanel);
        rowWidget->setObjectName("AccountRow");
        QHBoxLayout *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(8, 2, 10, 2);
        rowLayout->setSpacing(8);

        DCheckBox *checkBox = new DCheckBox(seed.displayName, rowWidget);
        checkBox->setObjectName("AccountCheckBox");
        checkBox->setAccessibleName(seed.displayName);
        checkBox->setFocusPolicy(Qt::NoFocus);
        checkBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        checkBox->setMinimumHeight(28);
        DFontSizeManager::instance()->bind(checkBox, DFontSizeManager::T6);

        DLabel *tagLabel = new DLabel(typeTagText(seed.type), rowWidget);
        tagLabel->setObjectName("AccountTypeTag");
        tagLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        tagLabel->setFixedWidth(56);
        DFontSizeManager::instance()->bind(tagLabel, DFontSizeManager::T8);

        rowLayout->addWidget(checkBox, 1);
        rowLayout->addWidget(tagLabel, 0, Qt::AlignRight | Qt::AlignVCenter);

        AccountRow row;
        row.accountId = seed.accountId;
        row.displayName = seed.displayName;
        row.type = seed.type;
        row.checkBox = checkBox;
        row.container = rowWidget;
        row.tagLabel = tagLabel;
        m_accountRows.append(row);

        if (m_accountRowsLayout)
            m_accountRowsLayout->addWidget(rowWidget);
        connect(checkBox, &QCheckBox::clicked, this, &SearchFilterWidget::onAccountCheckClicked);
    }

    updateAccountScrollHeight();
    updateThemeStyles();
}

void SearchFilterWidget::updateAccountScrollHeight()
{
    if (!m_accountScroll)
        return;
    const int count = m_accountRows.size();
    constexpr int rowHeight = 32;
    constexpr int spacing = 2;
    constexpr int maxVisibleRows = 5;
    const int contentHeight = qMax(rowHeight, count * rowHeight + qMax(0, count - 1) * spacing);
    const int maxHeight = maxVisibleRows * rowHeight + (maxVisibleRows - 1) * spacing;
    m_accountScroll->setFixedHeight(qMin(contentHeight, maxHeight));
}

void SearchFilterWidget::refreshAccounts()
{
    rebuildAccountRows();
    setFilter(m_filter);
}

void SearchFilterWidget::expandAccountList(bool expand)
{
    if (!m_accountPanel)
        return;
    if (!m_accountPanel->isHidden() == expand)
        return;
    m_accountPanel->setVisible(expand);
    if (m_accountCombo && expand)
        m_accountCombo->setFocus();

    if (QLayout *layout = this->layout())
        layout->activate();
    adjustSize();
    emit signalLayoutChanged();
}

void SearchFilterWidget::toggleAccountList()
{
    if (!m_accountPanel)
        return;
    expandAccountList(m_accountPanel->isHidden());
}

SearchFilter SearchFilterWidget::filter() const
{
    return m_filter;
}

void SearchFilterWidget::setFilter(const SearchFilter &filter)
{
    m_filter = filter;

    if (QAbstractButton *button = m_objectTypeBox->button(filter.objectType)) {
        button->setChecked(true);
    }

    if (filter.timeRange >= SearchFilter::Unlimited && filter.timeRange <= SearchFilter::Custom) {
        const QSignalBlocker blocker(m_timeRangeCombo);
        m_timeRangeCombo->setCurrentIndex(filter.timeRange);
    }

    const bool allTypesSelected =
        filter.selectedAccountTypes.contains(DAccount::Account_Local)
        && filter.selectedAccountTypes.contains(DAccount::Account_UnionID)
        && filter.selectedAccountTypes.contains(DAccount::Account_CalDav);
    const bool selectAll = filter.selectedAccountIds.isEmpty() && allTypesSelected;

    for (const AccountRow &row : m_accountRows) {
        if (!row.checkBox)
            continue;
        bool checked = false;
        if (selectAll) {
            checked = true;
        } else if (!filter.selectedAccountIds.isEmpty() && !row.accountId.isEmpty()) {
            checked = filter.selectedAccountIds.contains(row.accountId);
        } else {
            checked = filter.selectedAccountTypes.contains(row.type);
        }
        const QSignalBlocker blocker(row.checkBox);
        row.checkBox->setChecked(checked);
    }
    syncAllAccountsCheck();

    if (filter.customStart.isValid())
        m_customStartEdit->setDate(filter.customStart);
    if (filter.customEnd.isValid())
        m_customEndEdit->setDate(filter.customEnd);

    updateAccountControlsEnabled();
    updateCustomDateVisible();
    updateAccountSummary();
    updateThemeStyles();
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
    if (f.selectedAccountTypes.isEmpty() && f.objectType != SearchFilter::FestivalOnly)
        return false;
    return true;
}

SearchFilter SearchFilterWidget::collectFilter() const
{
    SearchFilter f;

    f.objectType = static_cast<SearchFilter::ObjectType>(m_objectTypeBox->checkedId());
    if (f.objectType != SearchFilter::All
        && f.objectType != SearchFilter::ScheduleOnly
        && f.objectType != SearchFilter::FestivalOnly) {
        f.objectType = SearchFilter::All;
    }

    f.timeRange = static_cast<SearchFilter::TimeRange>(m_timeRangeCombo->currentData().toInt());

    int checkedCount = 0;
    for (const AccountRow &row : m_accountRows) {
        if (row.checkBox && row.checkBox->isChecked()) {
            ++checkedCount;
            f.selectedAccountTypes.insert(row.type);
            if (!row.accountId.isEmpty())
                f.selectedAccountIds.insert(row.accountId);
        }
    }
    if (!m_accountRows.isEmpty() && checkedCount == m_accountRows.size()) {
        // 全部账户均勾选：保持默认“全部账户类型”，不做账户ID级收窄
        f.selectedAccountTypes = { DAccount::Account_Local,
                                   DAccount::Account_UnionID,
                                   DAccount::Account_CalDav };
        f.selectedAccountIds.clear();
    } else if (checkedCount == 0) {
        f.selectedAccountIds.clear();
    }

    if (f.timeRange == SearchFilter::Custom) {
        f.customStart = m_customStartEdit->date();
        f.customEnd = m_customEndEdit->date();
    }

    return f;
}

QString SearchFilterWidget::accountSummaryText() const
{
    if (m_accountRows.isEmpty())
        return tr("All accounts");

    QStringList names;
    for (const AccountRow &row : m_accountRows) {
        if (row.checkBox && row.checkBox->isChecked())
            names << row.displayName;
    }
    if (names.isEmpty())
        return tr("No account selected");

    // PMS Story #42991：默认全选时回显“全部账户”
    if (names.size() == m_accountRows.size())
        return tr("All accounts");

    const QLocale locale;
    const bool chinese = locale.language() == QLocale::Chinese;
    const QString separator = chinese ? QStringLiteral("、") : QStringLiteral(", ");
    const QString fullText = names.join(separator);

    // PMS Story #42991：部分选中回显名称；超出宽度时回显“<首个账户> 等 N 个账户”
    const int comboWidth = (m_accountCombo && m_accountCombo->width() > 0)
        ? m_accountCombo->width() : kFilterContentWidth;
    const int maxTextWidth = qMax(120, comboWidth - 56);
    const QFontMetrics fm(m_accountCombo ? m_accountCombo->font() : QFont());
    if (names.size() > 1 && fm.horizontalAdvance(fullText) > maxTextWidth) {
        const int displayCount = chinese ? names.size() : names.size() - 1;
        return tr("%1 + %2 more").arg(names.first()).arg(displayCount);
    }
    return fullText;
}

int SearchFilterWidget::checkedAccountCount() const
{
    int count = 0;
    for (const AccountRow &row : m_accountRows) {
        if (row.checkBox && row.checkBox->isChecked())
            ++count;
    }
    return count;
}

void SearchFilterWidget::syncAllAccountsCheck()
{
    if (!m_allAccountsCheck)
        return;
    const int total = m_accountRows.size();
    const int checked = checkedAccountCount();
    const QSignalBlocker blocker(m_allAccountsCheck);
    if (total > 0 && checked == total)
        m_allAccountsCheck->setCheckState(Qt::Checked);
    else if (checked == 0)
        m_allAccountsCheck->setCheckState(Qt::Unchecked);
    else
        m_allAccountsCheck->setCheckState(Qt::PartiallyChecked);
}

void SearchFilterWidget::setAllAccountsChecked(bool checked)
{
    for (const AccountRow &row : m_accountRows) {
        if (!row.checkBox)
            continue;
        const QSignalBlocker blocker(row.checkBox);
        row.checkBox->setChecked(checked);
    }
    syncAllAccountsCheck();
}

void SearchFilterWidget::onAccountCheckClicked()
{
    syncAllAccountsCheck();
    m_filter = collectFilter();
    updateAccountSummary();
    updateConfirmButtonState();
    updateThemeStyles();
}

void SearchFilterWidget::onSelectAllClicked(bool checked)
{
    Q_UNUSED(checked);
    const bool willCheck = checkedAccountCount() != m_accountRows.size();
    setAllAccountsChecked(willCheck);
    updateAccountSummary();
    updateConfirmButtonState();
    updateThemeStyles();
}

void SearchFilterWidget::updateAccountSummary()
{
    if (!m_accountCombo)
        return;
    // 不使用 QComboBox 的当前项，头部始终显示多选摘要
    const QSignalBlocker blocker(m_accountCombo);
    m_accountCombo->setCurrentIndex(-1);
    // PMS Story #42991：仅节日时账户筛选整体置灰禁用并显示“不区分账户”
    if (m_objectTypeBox && m_objectTypeBox->checkedId() == SearchFilter::FestivalOnly)
        m_accountCombo->setPlaceholderText(tr("Not account-specific"));
    else
        m_accountCombo->setPlaceholderText(accountSummaryText());
}

void SearchFilterWidget::onObjectTypeChanged(int id)
{
    m_filter.objectType = static_cast<SearchFilter::ObjectType>(id);
    updateAccountControlsEnabled();
    updateAccountSummary();
    updateConfirmButtonState();
}

void SearchFilterWidget::onTimeRangeChanged(int index)
{
    Q_UNUSED(index);
    m_filter.timeRange = static_cast<SearchFilter::TimeRange>(m_timeRangeCombo->currentData().toInt());
    if (m_filter.timeRange == SearchFilter::Custom) {
        m_filter.customStart = m_customStartEdit->date();
        m_filter.customEnd = m_customEndEdit->date();
    }
    updateCustomDateVisible();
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
        accept();
    }
}

void SearchFilterWidget::updateAccountControlsEnabled()
{
    const bool isFestivalOnly = (m_objectTypeBox->checkedId() == SearchFilter::FestivalOnly);
    m_accountCombo->setEnabled(!isFestivalOnly);
    m_accountPanel->setEnabled(!isFestivalOnly);
    if (isFestivalOnly && !m_accountPanel->isHidden())
        expandAccountList(false);
}

void SearchFilterWidget::updateCustomDateVisible()
{
    const bool isCustom = (m_timeRangeCombo->currentData().toInt() == SearchFilter::Custom);
    const bool currentlyVisible = !m_customDateContainer->isHidden();
    if (currentlyVisible != isCustom) {
        m_customDateContainer->setVisible(isCustom);
        if (QLayout *mainLayout = layout())
            mainLayout->activate();
        adjustSize();
        emit signalLayoutChanged();
    }
}

void SearchFilterWidget::updateThemeStyles()
{
    const bool isDark = DGuiApplicationHelper::instance()->themeType() == DGuiApplicationHelper::DarkType;
    QColor accent = DGuiApplicationHelper::instance()->applicationPalette().color(QPalette::Highlight);
    if (!accent.isValid())
        accent = QColor(QStringLiteral("#0081FF"));
    const QColor text = isDark ? QColor(0xF2, 0xF2, 0xF2) : QColor(0x1A, 0x1A, 0x1A);
    const QColor secondary = isDark ? QColor(0x9E, 0x9E, 0x9E) : QColor(0x6C, 0x6C, 0x6C);
    const QColor divider = isDark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 20);

    if (m_titleLabel) {
        m_titleLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(text.name()));
    }

    if (m_accountCombo) {
        // 账户摘要通过 placeholderText 显示，使用主文本色而不是弱化的占位色
        QPalette comboPalette = m_accountCombo->palette();
        comboPalette.setColor(QPalette::PlaceholderText, text);
        comboPalette.setColor(QPalette::Text, text);
        m_accountCombo->setPalette(comboPalette);
    }

    if (m_validationLabel) {
        const QColor warn = DGuiApplicationHelper::instance()->applicationPalette().color(DPalette::TextWarning);
        m_validationLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; }")
            .arg((warn.isValid() ? warn : QColor(QStringLiteral("#FF4D4F"))).name()));
    }

    if (m_accountPanel) {
        const QColor panelBg = isDark ? QColor(0, 0, 0, 46) : QColor(255, 255, 255, 150);
        const QColor panelBorder = isDark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 28);
        m_accountPanel->setStyleSheet(QStringLiteral(
            "#AccountListPanel { background-color: rgba(%1,%2,%3,%4); border: 1px solid rgba(%5,%6,%7,%8); border-radius: 8px; }")
            .arg(panelBg.red()).arg(panelBg.green()).arg(panelBg.blue()).arg(panelBg.alpha())
            .arg(panelBorder.red()).arg(panelBorder.green()).arg(panelBorder.blue()).arg(panelBorder.alpha()));
    }
    if (m_accountScroll) {
        m_accountScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    }
    if (m_accountRowsContainer) {
        m_accountRowsContainer->setStyleSheet(QStringLiteral("QWidget#AccountListRows { background: transparent; }"));
    }

    for (const AccountRow &row : m_accountRows) {
        if (!row.container || !row.checkBox)
            continue;
        const bool checked = row.checkBox->isChecked();
        const QColor rowBg(accent.red(), accent.green(), accent.blue(), checked ? (isDark ? 44 : 24) : 0);
        row.container->setStyleSheet(QStringLiteral(
            "QWidget#AccountRow { background-color: rgba(%1,%2,%3,%4); border-radius: 5px; }")
            .arg(rowBg.red()).arg(rowBg.green()).arg(rowBg.blue()).arg(rowBg.alpha()));
        if (row.tagLabel) {
            const QColor tagColor = checked ? accent : secondary;
            row.tagLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(tagColor.name()));
        }
        QPalette p = row.checkBox->palette();
        p.setColor(QPalette::WindowText, text);
        row.checkBox->setPalette(p);
    }

    if (m_allAccountsCheck) {
        QPalette p = m_allAccountsCheck->palette();
        p.setColor(QPalette::WindowText, text);
        m_allAccountsCheck->setPalette(p);
    }

    for (DHorizontalLine *line : findChildren<DHorizontalLine *>()) {
        line->setFixedHeight(1);
        line->setStyleSheet(QStringLiteral("QFrame { border: none; background-color: rgba(%1,%2,%3,%4); }")
            .arg(divider.red()).arg(divider.green()).arg(divider.blue()).arg(divider.alpha()));
    }
}

void SearchFilterWidget::updateConfirmButtonState()
{
    m_filter = collectFilter();
    const SearchFilter f = m_filter;

    bool valid = true;
    QString validationText;
    if (f.timeRange == SearchFilter::Custom) {
        if (!f.customStart.isValid() || !f.customEnd.isValid()) {
            valid = false;
            validationText = tr("Please select both start and end dates");
        } else if (f.customEnd < f.customStart) {
            valid = false;
            validationText = tr("End date cannot be earlier than start date");
        }
    }
    if (f.selectedAccountTypes.isEmpty() && f.objectType != SearchFilter::FestivalOnly) {
        valid = false;
        validationText = tr("At least one account must be selected");
    }

    const bool currentlyVisible = !m_validationLabel->isHidden();
    const bool shouldBeVisible = !validationText.isEmpty();
    m_validationLabel->setText(validationText);
    m_validationLabel->setVisible(shouldBeVisible);
    const bool visibilityChanged = (currentlyVisible != shouldBeVisible);
    m_confirmBtn->setEnabled(valid);
    if (visibilityChanged) {
        if (QLayout *mainLayout = layout())
            mainLayout->activate();
        adjustSize();
        emit signalLayoutChanged();
    }
}
