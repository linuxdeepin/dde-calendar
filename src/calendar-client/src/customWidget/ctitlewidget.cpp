// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ctitlewidget.h"

#include "constants.h"
#include "configsettings.h"
#include "commondef.h"

#include <DFontSizeManager>
#include <DGuiApplicationHelper>

#include <QHBoxLayout>
#include <QEvent>
#include <QKeyEvent>
#include <QFocusEvent>
#include <QToolButton>
#include <QLineEdit>
#include <QFrame>
#include <QScreen>
#include <QGuiApplication>
#include <QTimer>

CTitleWidget::CTitleWidget(QWidget *parent)
    : QWidget(parent)
{
    qCDebug(ClientLogger) << "CTitleWidget constructor";
    m_sidebarIcon = new DIconButton(this);
    m_sidebarIcon->setObjectName("SidebarIcon");
    m_sidebarIcon->setAccessibleName("SidebarIcon");
    m_sidebarIcon->setFixedSize(QSize(36, 36));
    m_sidebarIcon->setIconSize(QSize(16, 16));
    connect(m_sidebarIcon, &DIconButton::clicked, this, &CTitleWidget::slotSidebarIconClicked);

    m_buttonBox = new CButtonBox(this);
    m_buttonBox->setObjectName("ButtonBox");
    m_buttonBox->setAccessibleName("ButtonBox");
    m_buttonBox->setAccessibleDescription("Year, month, week, day button box");

    DButtonBoxButton *m_yearButton = new DButtonBoxButton(tr("Y"), this);
    //设置年辅助技术显示名称
    m_yearButton->setObjectName("YearButton");
    m_yearButton->setAccessibleName("YearButton");
    m_yearButton->setFocusPolicy(Qt::TabFocus);
    m_yearButton->installEventFilter(this);

    QFont viewfont;
    viewfont.setWeight(QFont::Medium);
    viewfont.setPixelSize(DDECalendar::FontSizeFourteen);

    m_yearButton->setFixedSize(50, 36);
    DButtonBoxButton *m_monthButton = new DButtonBoxButton(tr("M"), this);
    //设置月辅助技术显示名称
    m_monthButton->setObjectName("MonthButton");
    m_monthButton->setAccessibleName("MonthButton");
    m_monthButton->setFixedSize(50, 36);
    m_monthButton->setFocusPolicy(Qt::TabFocus);
    m_monthButton->installEventFilter(this);

    DButtonBoxButton *m_weekButton = new DButtonBoxButton(tr("W"), this);
    //设置周辅助技术显示名称
    m_weekButton->setObjectName("WeekButton");
    m_weekButton->setAccessibleName("WeekButton");
    m_weekButton->setFixedSize(50, 36);
    m_weekButton->setFocusPolicy(Qt::TabFocus);
    m_weekButton->installEventFilter(this);

    DButtonBoxButton *m_dayButton = new DButtonBoxButton(tr("D"), this);
    //设置日辅助技术显示名称
    m_dayButton->setObjectName("DayButton");
    m_dayButton->setAccessibleName("DayButton");
    m_dayButton->setFixedSize(50, 36);
    m_dayButton->setFocusPolicy(Qt::TabFocus);
    m_dayButton->installEventFilter(this);

    m_yearButton->setFont(viewfont);
    m_monthButton->setFont(viewfont);
    m_weekButton->setFont(viewfont);
    m_dayButton->setFont(viewfont);

    QList<DButtonBoxButton *> btlist;
    btlist.append(m_yearButton);
    btlist.append(m_monthButton);
    btlist.append(m_weekButton);
    btlist.append(m_dayButton);
    m_buttonBox->setButtonList(btlist, true);

    m_buttonBox->setId(m_yearButton, DDECalendar::CalendarYearWindow);
    m_buttonBox->setId(m_monthButton, DDECalendar::CalendarMonthWindow);
    m_buttonBox->setId(m_weekButton, DDECalendar::CalendarWeekWindow);
    m_buttonBox->setId(m_dayButton, DDECalendar::CalendarDayWindow);
    m_buttonBox->setFixedSize(200, 36);

    m_searchEdit = new DSearchEdit(this);
    //设置搜索框辅助技术显示名称
    m_searchEdit->setObjectName("SearchEdit");
    m_searchEdit->setAccessibleName("SearchEdit");
    DFontSizeManager::instance()->bind(m_searchEdit, DFontSizeManager::T6);
    m_searchEdit->setFixedHeight(36);
    m_searchEdit->setFont(viewfont);
    m_searchEdit->lineEdit()->installEventFilter(this);
    m_searchEdit->setPlaceHolder(tr("Search events and festivals"));
    m_searchEdit->setPlaceholderText(tr("Search events and festivals"));

    m_strPlaceHolder = m_searchEdit->placeholderText();
    connect(m_searchEdit, &DSearchEdit::searchAborted, [&] {
        //搜索框关闭按钮，清空数据
        slotSearchEditFocusChanged(false);
    });

    //搜索按钮，在窗口比较小的时候，显示搜索按钮隐藏搜索框
    m_searchPush = new DIconButton(this);

    m_searchPush->setObjectName("SearchPush");
    m_searchPush->setAccessibleName("SearchPush");
    m_searchPush->setFixedSize(36, 36);
    m_searchPush->setIconSize(QSize(16, 16));
    updateSearchIcon();
    connect(m_searchPush, &DIconButton::clicked, this, &CTitleWidget::slotShowSearchEdit);
    //主题切换时更新搜索图标
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged,
            this, &CTitleWidget::updateSearchIcon);

    //新建日程快捷按钮
    m_newScheduleBtn = new DIconButton(this);

    m_newScheduleBtn->setObjectName("NewScheduleBtn");
    m_newScheduleBtn->setAccessibleName("NewScheduleBtn");
    DStyle style;
    m_newScheduleBtn->setFixedSize(36, 36);
    //设置+
    m_newScheduleBtn->setIcon(style.standardIcon(DStyle::SP_IncreaseElement));

    // 浮层打开时焦点转到弹层，搜索框原生焦点蓝边会消失；使用一个透明边框覆盖层保持参考图的蓝色激活边框
    m_searchFocusBorder = new QFrame(m_searchEdit);
    m_searchFocusBorder->setObjectName("SearchFocusBorder");
    m_searchFocusBorder->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_searchFocusBorder->setStyleSheet(QStringLiteral(
        "#SearchFocusBorder { border: 1px solid #0081FF; border-radius: 8px; background: transparent; }"));
    m_searchFocusBorder->setGeometry(m_searchEdit->rect());
    m_searchFocusBorder->raise();
    m_searchFocusBorder->hide();

    //筛选入口：使用 QLineEdit 原生 trailing action 放在搜索框内部右侧
    m_appliedFilter.reset();
    m_filterAction = new QAction(this);
    m_filterAction->setObjectName("FilterBtnAction");
    updateFilterIcon();
    m_searchEdit->lineEdit()->addAction(m_filterAction, QLineEdit::TrailingPosition);
    const QList<QToolButton *> actionButtons = m_searchEdit->lineEdit()->findChildren<QToolButton *>();
    for (QToolButton *button : actionButtons) {
        if (button->defaultAction() == m_filterAction) {
            m_filterBtn = button;
            m_filterBtn->setObjectName("FilterBtn");
            m_filterBtn->setAccessibleName("FilterBtn");
            m_filterBtn->setToolTip(tr("Search filters"));
            // 与搜索框清除按钮（QLineEditIconButton 26x22，y=7）保持同高同中心
            m_filterBtn->setFixedSize(26, 22);
            m_filterBtn->setIconSize(QSize(22, 22));
            m_filterBtn->setCursor(Qt::PointingHandCursor);
            m_filterBtn->setStyleSheet(QString());
            break;
        }
    }
    connect(m_filterAction, &QAction::triggered, this, &CTitleWidget::showFilterWidget);
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged,
            this, &CTitleWidget::updateFilterIcon);
    connect(m_searchEdit, &DLineEdit::focusChanged, this, [this](bool) { updateFilterIcon(); });

    // 筛选弹窗：普通无边框 Popup（无气泡箭头、无关闭按钮，点击外部/Esc 自动关闭）
    m_filterWidget = new SearchFilterWidget(this);
    m_filterWidget->installEventFilter(this);
    connect(m_filterWidget, &SearchFilterWidget::signalFilterConfirmed, this, [this](const SearchFilter &filter) {
        m_appliedFilter = filter;
        updateFilterIcon();
        emit signalFilterChanged(filter);
    });

    //除新建日程按钮外的控件放在这个widget内，因为这些控件会根据窗口的大小显示变化而变化
    QWidget *leftWidget = new QWidget(this);
    {
        QHBoxLayout *layout = new QHBoxLayout;
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addSpacing(10);
        layout->addWidget(m_sidebarIcon, Qt::AlignLeft);
        layout->addSpacing(4);
        layout->addWidget(m_buttonBox, Qt::AlignLeft);
        layout->addStretch();
        layout->addWidget(m_searchEdit, Qt::AlignCenter);
        layout->addStretch();
        layout->addWidget(m_searchPush, Qt::AlignRight);
        leftWidget->setLayout(layout);
    }

    QHBoxLayout *layout = new QHBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(leftWidget);
    layout->addWidget(m_newScheduleBtn, Qt::AlignRight);
    this->setLayout(layout);
    //设置焦点代理为m_sidebarIcon
    setFocusProxy(m_sidebarIcon);
}

void CTitleWidget::setShowState(CTitleWidget::Title_State state)
{
    qCDebug(ClientLogger) << "CTitleWidget::setShowState state:" << state;
    m_showState = state;
    stateUpdate();
}

void CTitleWidget::setSidebarStatus(bool status)
{
    qCDebug(ClientLogger) << "CTitleWidget::setSidebarStatus status:" << status;
    m_sidebarstatus = status;
    updateSidebarIconStatus();
    m_clickShowLeft = status;
    emit signalSidebarStatusChange(m_sidebarstatus & m_sidebarCanDisplay);
    //将状态保存在配置文件中
    gSetting->setUserSidebarStatus(status);
}

void CTitleWidget::setSidebarCanDisplay(bool can)
{
    qCDebug(ClientLogger) << "CTitleWidget::setSidebarCanDisplay can:" << can;
    m_sidebarCanDisplay = can;
}

bool CTitleWidget::getSidevarStatus()
{
    qCDebug(ClientLogger) << "CTitleWidget::getSidevarStatus returning:" << m_sidebarstatus;
    return m_sidebarstatus;
}

DButtonBox *CTitleWidget::buttonBox() const
{
    return m_buttonBox;
}

DSearchEdit *CTitleWidget::searchEdit() const
{
    return m_searchEdit;
}

DIconButton *CTitleWidget::newScheduleBtn() const
{
    return m_newScheduleBtn;
}

void CTitleWidget::stateUpdate()
{
    qCDebug(ClientLogger) << "CTitleWidget::stateUpdate showState:" << m_showState;
    switch (m_showState) {
    case Title_State_Mini: {
        //如果搜索框没有焦点且搜索框内没有内容则隐藏搜索框显示搜索图标按钮
        if (m_searchEdit->text().isEmpty() && !m_searchEdit->lineEdit()->hasFocus()) {
            m_searchPush->show();
            m_searchEdit->hide();
        } else {
            miniStateShowSearchEdit();
        }
    } break;
    default: {
        m_searchEdit->show();
        if (m_searchPush->hasFocus()) {
            m_searchEdit->setFocus();
        }
        m_buttonBox->show();
        m_searchPush->hide();
        normalStateUpdateSearchEditWidth();
    } break;
    }
}

void CTitleWidget::miniStateShowSearchEdit()
{
    qCDebug(ClientLogger) << "CTitleWidget::miniStateShowSearchEdit";
    m_buttonBox->hide();
    m_searchPush->hide();
    m_searchEdit->setMaximumWidth(width());
    m_searchEdit->show();

    m_searchEdit->setPlaceHolder(m_strPlaceHolder);
    m_searchEdit->setPlaceholderText(m_strPlaceHolder);
}

void CTitleWidget::normalStateUpdateSearchEditWidth()
{
    qCDebug(ClientLogger) << "CTitleWidget::normalStateUpdateSearchEditWidth";
    int padding = qMax(m_buttonBox->width(), m_newScheduleBtn->width());
    //更加widget宽度设置搜索框宽度
    int searchWidth = width() - 2 * padding;
    //参考其他应用设置宽度范围为 240～354
    if (searchWidth < 240) {
        searchWidth = 240;
    } else if (searchWidth > 354) {
        searchWidth = 354;
    }
    m_searchEdit->setMaximumWidth(searchWidth);
    m_searchEdit->setPlaceHolder(m_strPlaceHolder);
    m_searchEdit->setPlaceholderText(m_strPlaceHolder);
}

void CTitleWidget::updateSearchIcon()
{
    qCDebug(ClientLogger) << "CTitleWidget::updateSearchIcon";
    if (DGuiApplicationHelper::instance()->themeType() == DGuiApplicationHelper::DarkType) {
        m_searchPush->setIcon(QIcon(":/icons/deepin/builtin/icons/dde_calendar_search_dark_32px.svg"));
    } else {
        m_searchPush->setIcon(QIcon(":/icons/deepin/builtin/icons/dde_calendar_search_light_32px.svg"));
    }
}

void CTitleWidget::updateSidebarIconStatus()
{
    qCDebug(ClientLogger) << "CTitleWidget::updateSidebarIconStatus";
    m_sidebarIcon->setIcon(QIcon::fromTheme("dde_calendar_sidebar"));
}

void CTitleWidget::updateFilterIcon()
{
    qCDebug(ClientLogger) << "CTitleWidget::updateFilterIcon";
    if (!m_filterAction) {
        return;
    }
    const bool isDark = DGuiApplicationHelper::instance()->themeType() == DGuiApplicationHelper::DarkType;
    const bool filterActive = !m_appliedFilter.isDefault();
    const bool searchFocused = m_searchEdit && m_searchEdit->lineEdit()->hasFocus();
    const bool dialogOpen = m_filterDialogOpen;

    // PMS Story #42991：存在任意非默认筛选条件（对象/账户/时间）生效时，
    // 筛选按钮高亮并显示橙色激活点；搜索框聚焦或打开弹窗本身不改变按钮图标（保持 deepin-mail 扁平风格）。
    QString iconPath;
    if (filterActive) {
        iconPath = QStringLiteral(":/icons/deepin/builtin/icons/dde_calendar_filter_btn_active_26px.svg");
    } else {
        iconPath = isDark
            ? QStringLiteral(":/icons/deepin/builtin/dark/icons/dde_calendar_filter_btn_26px.svg")
            : QStringLiteral(":/icons/deepin/builtin/light/icons/dde_calendar_filter_btn_26px.svg");
    }
    m_filterAction->setIcon(QIcon(iconPath));
    if (m_filterBtn && !m_filterBtn->styleSheet().isEmpty())
        m_filterBtn->setStyleSheet(QString());

    if (m_searchFocusBorder && m_searchEdit) {
        m_searchFocusBorder->setGeometry(m_searchEdit->rect());
        const bool showPopupRing = dialogOpen && !searchFocused;
        m_searchFocusBorder->setVisible(showPopupRing);
        if (showPopupRing)
            m_searchFocusBorder->raise();
    }
}

void CTitleWidget::showFilterWidget()
{
    qCDebug(ClientLogger) << "CTitleWidget::showFilterWidget";
    if (!m_filterWidget)
        return;
    if (m_filterWidget->isVisible()) {
        m_filterWidget->hide();
        return;
    }
    // 每次打开都以已应用的筛选条件为准，刷新真实账户并收起账户多选面板，取消的临时修改不生效
    m_filterWidget->refreshAccounts();
    m_filterWidget->expandAccountList(false);
    m_filterWidget->setFilter(m_appliedFilter);
    m_filterWidget->adjustSize();
    // 弹窗位置：紧贴搜索框下方、左边缘与搜索框对齐（按 Owner 原型图与截图反馈）；
    // 不使用气泡箭头，采用普通对话框窗口（带原生 DTitlebar 关闭按钮）。
    int dialogX = 0;
    int dialogY = 0;
    bool hasPosition = false;
    if (m_searchEdit) {
        const QPoint topLeft = m_searchEdit->mapToGlobal(QPoint(0, 0));
        dialogX = topLeft.x();
        dialogY = topLeft.y() + m_searchEdit->height() + 6;
        const QScreen *screen = window() ? window()->screen() : QGuiApplication::primaryScreen();
        if (screen) {
            const QRect avail = screen->availableGeometry();
            if (dialogX + m_filterWidget->width() > avail.right() + 1)
                dialogX = avail.right() + 1 - m_filterWidget->width();
            if (dialogY + m_filterWidget->height() > avail.bottom() + 1)
                dialogY = avail.bottom() + 1 - m_filterWidget->height();
            dialogX = qMax(avail.left(), dialogX);
            dialogY = qMax(avail.top(), dialogY);
        }
        hasPosition = true;
    }

    m_filterDialogOpen = true;
    updateFilterIcon();
    if (hasPosition) {
        m_filterWidget->move(dialogX, dialogY);
        // DAbstractDialog::showEvent 可能按自身 displayPosition 重新定位，show 后再校正一次
        const int targetX = dialogX;
        const int targetY = dialogY;
        QTimer::singleShot(0, m_filterWidget, [this, targetX, targetY]() {
            if (m_filterWidget) {
                m_filterWidget->move(targetX, targetY);
                m_filterWidget->raise();
            }
        });
    } else {
        m_filterWidget->moveToCenter();
    }
    m_filterWidget->show();
}

void CTitleWidget::resizeEvent(QResizeEvent *event)
{
    // qCDebug(ClientLogger) << "CTitleWidget::resizeEvent";
    QWidget::resizeEvent(event);
    if (m_showState == Title_State_Normal) {
        normalStateUpdateSearchEditWidth();
    }
    if (m_searchFocusBorder && m_searchEdit) {
        m_searchFocusBorder->setGeometry(m_searchEdit->rect());
        if (m_searchFocusBorder->isVisible())
            m_searchFocusBorder->raise();
    }
    QString str  = m_strPlaceHolder;
    QFontMetrics fontMetrice(m_searchEdit->font());
    if (fontMetrice.horizontalAdvance(str) > (m_searchEdit->width() - 30) && m_clickShowLeft == false && !m_buttonBox->isHidden()) {
        str = fontMetrice.elidedText(str, Qt::ElideRight, m_searchEdit->width() - 30);
        m_searchEdit->setPlaceHolder(str);
        m_searchEdit->setPlaceholderText(str);
    } else {
        m_searchEdit->setPlaceHolder(m_strPlaceHolder);
        m_searchEdit->setPlaceholderText(m_strPlaceHolder);
        m_clickShowLeft = false;
    }
}

void CTitleWidget::changeEvent(QEvent *e)
{
    // qCDebug(ClientLogger) << "CTitleWidget::changeEvent";
    QWidget::changeEvent(e);
    if (e->type() == QEvent::FontChange) {
        updateSearchEditPlaceHolder();
    }
}

void  CTitleWidget::updateSearchEditPlaceHolder()
{
    qCDebug(ClientLogger) << "CTitleWidget::updateSearchEditPlaceHolder";
    QString str  = m_strPlaceHolder;
    QFontMetrics fontMetrice(m_searchEdit->font());
    if (fontMetrice.horizontalAdvance(str) > (m_searchEdit->width() - 30)) {
        str = fontMetrice.elidedText(str, Qt::ElideRight, m_searchEdit->width() - 30);
        m_searchEdit->setPlaceHolder(str);
        m_searchEdit->setPlaceholderText(str);
    } else {
        m_searchEdit->setPlaceHolder(m_strPlaceHolder);
        m_searchEdit->setPlaceholderText(m_strPlaceHolder);
    }
}

bool CTitleWidget::eventFilter(QObject *o, QEvent *e)
{
    // qCDebug(ClientLogger) << "CTitleWidget::eventFilter";
    DButtonBoxButton *btn = qobject_cast<DButtonBoxButton *>(o);
    if (btn != nullptr && e->type() == QEvent::KeyPress) {
        QKeyEvent *keyEvent = dynamic_cast<QKeyEvent *>(e);
        if (keyEvent != nullptr && (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Space)) {
            qCDebug(ClientLogger) << "CTitleWidget::eventFilter button key press:" << keyEvent->key();
            emit signalSetButtonFocus();
        }
    }

    if (m_filterWidget != nullptr && o == m_filterWidget
        && (e->type() == QEvent::Hide || e->type() == QEvent::Close)) {
        m_filterDialogOpen = false;
        updateFilterIcon();
    }

    if (m_searchEdit != nullptr && m_searchEdit->lineEdit() == o) {
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut) {
            updateFilterIcon();
        }
        if (e->type() == QEvent::FocusOut) {
            QFocusEvent *focusOutEvent = dynamic_cast<QFocusEvent *>(e);
            //如果为tab切换焦点则发送焦点切换信号
            if (focusOutEvent->reason() == Qt::TabFocusReason) {
                qCDebug(ClientLogger) << "CTitleWidget::eventFilter search edit tab focus out";
                emit signalSearchFocusSwitch();
            }
            //根据焦点离开原因，决定是否隐藏搜索框
            if (focusOutEvent->reason() == Qt::TabFocusReason
                    || focusOutEvent->reason() == Qt::MouseFocusReason) {
                slotSearchEditFocusChanged(false);
            }
        }
    }
    return QWidget::eventFilter(o, e);
}

void CTitleWidget::slotShowSearchEdit()
{
    qCDebug(ClientLogger) << "CTitleWidget::slotShowSearchEdit";
    miniStateShowSearchEdit();
    m_searchEdit->setFocus();

}

void CTitleWidget::slotSearchEditFocusChanged(bool onFocus)
{
    qCDebug(ClientLogger) << "CTitleWidget::slotSearchEditFocusChanged onFocus:" << onFocus;
    //如果获取焦点，或者搜索编辑框内容不为空则不处理
    if (onFocus || !m_searchEdit->text().isEmpty()) {
        qCDebug(ClientLogger) << "CTitleWidget::slotSearchEditFocusChanged onFocus or search edit text is not empty, returning";
        return;
    }
    //如果为小窗口模式则隐藏部分控件
    if (m_showState == Title_State_Mini) {
        m_buttonBox->show();
        m_searchEdit->hide();
        m_searchPush->show();
    }
}

void CTitleWidget::slotSidebarIconClicked()
{
    qCDebug(ClientLogger) << "CTitleWidget::slotSidebarIconClicked";
    //获取当前侧边栏显示状态
    bool display = m_sidebarCanDisplay & m_sidebarstatus;
    //点击按钮后侧边栏状态重新恢复为可显示状态
    m_sidebarCanDisplay = true;
    setSidebarStatus(!display); //切换显示状态
}
