// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "schedulesearchview.h"
#include "schedulectrldlg.h"
#include "myscheduleview.h"
#include "scheduledlg.h"
#include "scheduledatamanage.h"
#include "constants.h"
#include "cscheduleoperation.h"
#include "scheduledaterangeinfo.h"
#include "calendarmanage.h"
#include "calendarglobalenv.h"
#include "commondef.h"
#include "lunarmanager.h"
#include "units.h"


#include <DPalette>
#include <DGuiApplicationHelper>

#include <QAction>
#include <QMenu>
#include <QListWidget>
#include <QPainter>
#include <QHBoxLayout>
#include <QStylePainter>
#include <QRect>
#include <QPainterPath>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QShortcut>
#include <QTime>
#include <QTimer>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QAbstractItemModel>
#include <QShowEvent>

DGUI_USE_NAMESPACE

namespace {
constexpr int kSearchRowHeight = 35;
constexpr int kSearchRowGap = 1;
constexpr int kLunarRowPadding = 6;
}

CScheduleSearchItem::CScheduleSearchItem(QWidget *parent)
    : DLabel(parent)
    , m_timeFormat(CalendarManager::getInstance()->getTimeFormat())
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::CScheduleSearchItem";
    //设置对象名称和辅助显示名称
    this->setObjectName("CScheduleDataItem");
    this->setAccessibleName("CScheduleDataItem");

    // Right-click menu and actions are created lazily: a search may render up
    // to 500 items, and constructing 500 DMenus/QActions up front dominates the
    // search result render time.
    setTheMe(DGuiApplicationHelper::instance()->themeType());
    // Theme rebuilds are handled by CScheduleSearchView::setTheMe(), and a
    // single view-level time-format connection updates every item; per-item
    // connections for up to 500 search results are unnecessarily expensive.
    m_mouseStatus = M_NONE;
    installEventFilter(this);
    //设置焦点类型
    setFocusPolicy(Qt::TabFocus);
}

void CScheduleSearchItem::setBackgroundColor(QColor color1)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setBackgroundColor, color:" << color1;
    m_Backgroundcolor = color1;
}

void CScheduleSearchItem::setText(QColor tColor, QFont font)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setText, color:" << tColor;
    m_tTextColor = tColor;
    m_tFont = font;
    //设置时间显示宽度
    setDurationSize(font);
}

void CScheduleSearchItem::setTimeC(QColor tColor, QFont font)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setTimeC, color:" << tColor;
    m_timecolor = tColor;
    m_timefont = font;
}

void CScheduleSearchItem::setData(DSchedule::Ptr vScheduleInfo, QDate date)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setData, date:" << date;
    m_ScheduleInfo = vScheduleInfo;
    m_date = date;
    update();
}

void CScheduleSearchItem::setLunarDateText(const QString &text)
{
    m_lunarDateText = text;
    update();
}

int CScheduleSearchItem::preferredHeight() const
{
    if (!m_ScheduleInfo || !m_ScheduleInfo->lunar() || !isChineseEnv()) {
        return kSearchRowHeight;
    }
    return kSearchRowHeight + QFontMetrics(m_timefont).height() + kLunarRowPadding;
}

void CScheduleSearchItem::setRoundtype(int rtype)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setRoundtype, rtype:" << rtype;
    m_roundtype = rtype;
    update();
}

void CScheduleSearchItem::setTheMe(int type)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setTheMe, type:" << type;
    if (type == 2) {
        qCDebug(ClientLogger) << "Applying dark theme";
        m_presscolor.background = CScheduleDataManage::getScheduleDataManage()->getSystemActiveColor();
        m_presscolor.background.setAlphaF(1);
        m_presscolor.timeColor = "#FFFFFF";
        m_presscolor.timeColor.setAlphaF(1);
        m_presscolor.textColor = "#FFFFFF";
        m_presscolor.textColor.setAlphaF(1);

        m_hovercolor.background = "#FFFFFF";
        m_hovercolor.background.setAlphaF(0.2);
        m_hovercolor.timeColor = "#FFFFFF";
        m_hovercolor.timeColor.setAlphaF(0.6);
        m_hovercolor.textColor = "#FFFFFF";
        m_hovercolor.textColor.setAlphaF(0.7);
    } else {
        qCDebug(ClientLogger) << "Applying light theme";
        m_presscolor.background = CScheduleDataManage::getScheduleDataManage()->getSystemActiveColor();
        m_presscolor.background.setAlphaF(1);
        m_presscolor.timeColor = "#FFFFFF";
        m_presscolor.timeColor.setAlphaF(1);
        m_presscolor.textColor = "#FFFFFF";
        m_presscolor.textColor.setAlphaF(1);

        m_hovercolor.background = "#000000";
        m_hovercolor.background.setAlphaF(0.2);
        m_hovercolor.timeColor = "#000000";
        m_hovercolor.timeColor.setAlphaF(0.6);
        m_hovercolor.textColor = "#000000";
        m_hovercolor.textColor.setAlphaF(0.7);
    }
}

/**
 * @brief CScheduleSearchItem::setDurationSize 根据时间字体font设置时间宽度
 */
void CScheduleSearchItem::setDurationSize(QFont font)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::setDurationSize";
    QFontMetrics fm1(font);
    QString currentTimeStr = QTime::currentTime().toString("hh:mm");
    //设置时间显示最大宽度
    m_durationSize = fm1.horizontalAdvance(currentTimeStr + "-" + currentTimeStr);
}
void CScheduleSearchItem::slotEdit()
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::slotEdit";
    CScheduleDlg dlg(0, this);
    dlg.setData(m_ScheduleInfo);
    dlg.exec();
}

void CScheduleSearchItem::slotDelete()
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::slotDelete";
    //删除日程
    CScheduleOperation _scheduleOperation(m_ScheduleInfo->scheduleTypeID(), this);
    bool _isDelete = _scheduleOperation.deleteSchedule(m_ScheduleInfo);
    //删除日程后，将焦点设置给父类
    if (_isDelete) {
        qCDebug(ClientLogger) << "Schedule deleted, setting focus to parent";
        parentWidget()->setFocus(Qt::TabFocusReason);
    } else {
        qCDebug(ClientLogger) << "Failed to delete schedule, keeping focus";
        this->setFocus();
    }
}

/**
 * @brief CScheduleSearchItem::slotTimeFormatChanged 更新时间显示格式
 */
void CScheduleSearchItem::slotTimeFormatChanged(int value)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::slotTimeFormatChanged, value:" << value;
    if (value) {
        m_timeFormat = "hh:mm";
    } else {
        m_timeFormat = "h:mm";
    }
    update();
}

void CScheduleSearchItem::ensureContextMenu()
{
    if (m_rightMenu) {
        return;
    }
    m_rightMenu = new DMenu(this);
    m_rightMenu->setObjectName("ScheduleSearchRightMenu");
    m_rightMenu->setAccessibleName("ScheduleSearchRightMenu");
    m_editAction = new QAction(tr("Edit"), this);
    m_editAction->setObjectName("ScheduleSearchEditAction");
    m_deleteAction = new QAction(tr("Delete"), this);
    m_deleteAction->setObjectName("ScheduleSearchDeleteAction");
    connect(m_editAction, SIGNAL(triggered(bool)), this, SLOT(slotEdit()));
    connect(m_deleteAction, SIGNAL(triggered(bool)), this, SLOT(slotDelete()));
}

void CScheduleSearchItem::slotSchotCutClicked()
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::slotSchotCutClicked";
    //选中该item时才可以使用快捷键
    if (m_tabFocus) {
        //节日日程不能使用
        if (CScheduleOperation::isFestival(m_ScheduleInfo)) {
            qCDebug(ClientLogger) << "Festival schedule, cannot use shortcut";
            return;
        }
        ensureContextMenu();
        m_rightMenu->clear();
        m_rightMenu->addAction(m_editAction);
        m_rightMenu->addAction(m_deleteAction);
        //获取item坐标,并转换为全局坐标
        QPointF itemPos = QPointF(this->rect().x() + this->rect().width() / 2,
                                  this->rect().y() + this->rect().height() / 2);
        QPoint shoutCurPos = mapToGlobal(itemPos.toPoint());
        m_rightMenu->exec(shoutCurPos);
    }
}

void CScheduleSearchItem::paintEvent(QPaintEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::paintEvent";
    Q_UNUSED(e);
    int labelRightX = width() - 2; //绘制区域x方向右边界坐标点
    int labelBottomY = height();    //绘制区域y方向下边界坐标点
    QPainter painter(this);
    QColor bColor = m_Backgroundcolor;
    QColor textcolor = m_tTextColor;
    QColor timecolor = m_timecolor;

    switch (m_mouseStatus) {
    case M_NONE: {
        bColor = m_Backgroundcolor;
        textcolor = m_tTextColor;
        timecolor = m_timecolor;
    } break;
    case M_HOVER: {
        bColor = m_hovercolor.background;
        textcolor = m_hovercolor.textColor;
        timecolor = m_hovercolor.timeColor;
    } break;
    case M_PRESS: {
        bColor = m_presscolor.background;
        textcolor = m_presscolor.textColor;
        timecolor = m_presscolor.timeColor;
    } break;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing); // 反锯齿;
    painter.setBrush(QBrush(bColor));
    painter.setPen(Qt::NoPen);

    QPainterPath painterPath;
    painterPath.moveTo(m_radius, m_borderframewY);

    if (m_roundtype == 1 || m_roundtype == 3) {
        painterPath.arcTo(QRect(m_borderframewX, m_borderframewY, m_radius * 2, m_radius * 2), 90, 90);
    } else {
        painterPath.lineTo(m_borderframewX, m_borderframewY);
        painterPath.lineTo(m_borderframewX, m_radius);
    }
    painterPath.lineTo(m_borderframewX, labelBottomY - m_radius);

    if (m_roundtype == 1 || m_roundtype == 2) {
        painterPath.arcTo(QRect(m_borderframewX, labelBottomY - m_radius * 2, m_radius * 2, m_radius * 2), 180, 90);
    } else {
        painterPath.lineTo(m_borderframewX, labelBottomY);
        painterPath.lineTo(m_radius, labelBottomY);
    }
    painterPath.lineTo(labelRightX - m_radius, labelBottomY);

    if (m_roundtype == 1 || m_roundtype == 2) {
        painterPath.arcTo(QRect(labelRightX - m_radius * 2, labelBottomY - m_radius * 2, m_radius * 2, m_radius * 2), 270, 90);
    } else {
        painterPath.lineTo(labelRightX, labelBottomY);
        painterPath.lineTo(labelRightX, labelBottomY - m_radius);
    }
    painterPath.lineTo(labelRightX, m_radius);

    if (m_roundtype == 1 || m_roundtype == 3) {
        painterPath.arcTo(QRect(labelRightX - m_radius * 2, m_borderframewY, m_radius * 2, m_radius * 2), 0, 90);

    } else {
        painterPath.lineTo(labelRightX, m_borderframewY);
        painterPath.lineTo(labelRightX - m_radius, m_borderframewY);
    }

    painterPath.lineTo(m_radius, m_borderframewY);
    painterPath.closeSubpath();
    painter.drawPath(painterPath);
    painter.restore();

    painter.setFont(m_timefont);
    painter.setPen(timecolor);

    QString datestr;

    datestr = m_ScheduleInfo->dtStart().toString(m_timeFormat)
              + "-" + m_ScheduleInfo->dtEnd().toString(m_timeFormat);

    int flag = Qt::AlignLeft | Qt::AlignVCenter;

    if (m_ScheduleInfo->allDay()) {
        datestr = tr("All Day");
    }
    painter.drawText(QRect(12, 8, m_durationSize, kSearchRowHeight - 16), flag, datestr);

    painter.save();
    DScheduleType::Ptr type =  gScheduleManager->getScheduleTypeByScheduleId(m_ScheduleInfo->scheduleTypeID());
    if (nullptr != type) {
        bColor = type->typeColor().colorCode();
    }
    QPen pen(bColor);
    pen.setWidth(2);
    painter.setPen(pen);
    //由于绘制的矩形大小的改变，所以需要调整起始和截止y坐标
    painter.drawLine(m_durationSize + 17, m_borderframewY, m_durationSize + 17, kSearchRowHeight);
    painter.restore();

    painter.setFont(m_tFont);
    painter.setPen(textcolor);
    QString ellipsis = "...";
    QFontMetrics fm = painter.fontMetrics();
    //整个label宽度-文字起始位置
    int tilenameW = labelRightX - m_borderframewX - (m_durationSize + 26);
    QString tSTitleName = m_ScheduleInfo->summary();
    tSTitleName.replace("\n", "");
    QString str = tSTitleName;
    QString tStr;

    for (int i = 0; i < str.count(); i++) {
        tStr.append(str.at(i));
        tStr.append(ellipsis);
        int widthT = fm.horizontalAdvance(tStr);
        tStr.remove(ellipsis);
        if (widthT >= tilenameW) {
            tStr.chop(1);
            break;
        }
    }

    if (tStr != str) {
        tStr = tStr + "...";
    }
    setToolTip(m_lunarDateText.isEmpty() ? str : str + QLatin1Char('\n') + m_lunarDateText);
    painter.drawText(QRect(m_durationSize + 17 + 9, 6, tilenameW, kSearchRowHeight - 6), Qt::AlignLeft, tStr);
    if (!m_lunarDateText.isEmpty()) {
        painter.setFont(m_timefont);
        painter.setPen(textcolor);
        painter.drawText(QRect(12, kSearchRowHeight - 2, width() - 24, labelBottomY - kSearchRowHeight),
                         Qt::AlignLeft | Qt::AlignVCenter, m_lunarDateText);
    }

    //存在焦点时绘制边框
    if (m_tabFocus) {
        painter.setPen(Qt::NoPen);
        // 设置画刷颜色
        painter.setBrush(CScheduleDataManage::getScheduleDataManage()->getSystemActiveColor());
        QPainterPath path;
        int w = 2; //边框宽度
        path.addRect(m_borderframewX, m_borderframewY, labelRightX - m_borderframewX, labelBottomY - m_borderframewY);
        path.addRect(m_borderframewX + w, m_borderframewY + w, labelRightX - 2 * w - m_borderframewX, labelBottomY - 2 * w - m_borderframewY);
        painter.drawPath(path);
    }

    painter.end();
}
void CScheduleSearchItem::contextMenuEvent(QContextMenuEvent *event)
{
    qCDebug(ClientLogger) << "CScheduleSearchItem::contextMenuEvent";
    Q_UNUSED(event);
    //判断是否为节假日日程
    if (CScheduleOperation::isFestival(m_ScheduleInfo)) {
        qCDebug(ClientLogger) << "Festival schedule, no context menu";
        return;
    }
    //在有些环境中弹出右击菜单不会触发leaveEvent，主动更新leave对应的事件处理
    m_mouseStatus = M_NONE;
    update();
    ensureContextMenu();
    m_rightMenu->clear();
    m_rightMenu->addAction(m_editAction);
    m_rightMenu->addAction(m_deleteAction);
    //不可修改的日程删除按钮无效
    m_deleteAction->setEnabled(!CScheduleOperation::scheduleIsInvariant(m_ScheduleInfo));
    m_rightMenu->exec(QCursor::pos());
    //恢复按钮状态
    m_deleteAction->setEnabled(true);
}

void CScheduleSearchItem::mouseDoubleClickEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::mouseDoubleClickEvent";
    Q_UNUSED(event);
    CMyScheduleView dlg(m_ScheduleInfo, this);
    dlg.exec();
}

void CScheduleSearchItem::mousePressEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::mousePressEvent";
    //鼠标点击取消焦点显示
    m_tabFocus = false;
    if (event->button() == Qt::LeftButton) {
        //注册为鼠标操作
        if (!CalendarGlobalEnv::getGlobalEnv()->registerKey("SearchItemEvent", "MousePress")) {
            CalendarGlobalEnv::getGlobalEnv()->reviseValue("SearchItemEvent", "MousePress");
        }
        emit signalSelectSchedule(m_ScheduleInfo);
    }
    DLabel::mousePressEvent(event);
}

void CScheduleSearchItem::mouseReleaseEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::mouseReleaseEvent";
    if (event->button() == Qt::LeftButton) {
        m_mouseStatus = M_HOVER;
        update();
    }
    DLabel::mouseReleaseEvent(event);
}
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
void CScheduleSearchItem::enterEvent(QEnterEvent *event)
#else
void CScheduleSearchItem::enterEvent(QEvent *event)
#endif
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::enterEvent";
    DLabel::enterEvent(event);
    m_mouseStatus = M_HOVER;
    update();
}

void CScheduleSearchItem::leaveEvent(QEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::leaveEvent";
    DLabel::leaveEvent(event);
    m_mouseStatus = M_NONE;
    update();
}

bool CScheduleSearchItem::eventFilter(QObject *o, QEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::eventFilter, event type:" << e->type();
    Q_UNUSED(o);

    if (e->type() == QEvent::MouseButtonPress) {
        QMouseEvent *m_press = dynamic_cast<QMouseEvent *>(e);
        if (m_press && m_press->button() == Qt::LeftButton) {
            m_mouseStatus = M_PRESS;
            update();
        }
    }
    // Never call update() for arbitrary events. This filter is installed on
    // the widget itself, so doing so for Paint/UpdateRequest creates a
    // self-sustaining repaint loop (and continuous HarfBuzz text shaping).
    return false;
}

void CScheduleSearchItem::focusInEvent(QFocusEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::focusInEvent, reason:" << e->reason();
    if (e->reason() == Qt::TabFocusReason) {
        //注册为键盘操作
        if (!CalendarGlobalEnv::getGlobalEnv()->registerKey("SearchItemEvent", "Keyboard")) {
            CalendarGlobalEnv::getGlobalEnv()->reviseValue("SearchItemEvent", "Keyboard");
        }
       emit signalSelectSchedule(m_ScheduleInfo);
        emit signalSelectCurrentItem(this, false);
        m_tabFocus = true;
    }
    if (e->reason() == Qt::ActiveWindowFocusReason || e->reason() == Qt::PopupFocusReason) {
        m_tabFocus = m_tabFocusBeforeActive;
    }
    DLabel::focusInEvent(e);
}

void CScheduleSearchItem::focusOutEvent(QFocusEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::focusOutEvent, reason:" << e->reason();
   //只针对tab的情况生效
    if (e->reason() == Qt::TabFocusReason){
        emit signalSelectCurrentItem(this, true);
    }
   DLabel::focusOutEvent(e);
   m_tabFocusBeforeActive = m_tabFocus;
   m_tabFocus = false;
}

void CScheduleSearchItem::keyPressEvent(QKeyEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchItem::keyPressEvent, key:" << event->key();
    //回车显示我的日程详情
    if (event->key() == Qt::Key_Return) {
        CMyScheduleView dlg(m_ScheduleInfo, this);
        dlg.exec();
    }
    //获取Alt+m显示右击菜单
    if (event->modifiers() == Qt::ALT && event->key() == Qt::Key_M) {
        slotSchotCutClicked();
    }
    DLabel::keyPressEvent(event);
}

CScheduleSearchView::CScheduleSearchView(QWidget *parent)
    : DWidget(parent)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::CScheduleSearchView";
    QVBoxLayout *layout = new QVBoxLayout;
    layout->setSpacing(0);
    m_gradientItemList = new CScheduleListWidget(parent);
    m_gradientItemList->setObjectName("GradientItemList");
    m_gradientItemList->setAccessibleName("GradientItemList");
    m_gradientItemList->setAlternatingRowColors(true);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_gradientItemList);
    // set default row
    m_gradientItemList->setCurrentRow(0);
    setLayout(layout);
    setMouseTracking(true);
    m_bBackgroundcolor.setAlphaF(0.03);
    m_gradientItemList->setLineWidth(0);
    m_labellist.clear();

    connect(m_gradientItemList, &CScheduleListWidget::signalListWidgetClicked, this, &CScheduleSearchView::slotListWidgetClicked);
    connect(gScheduleManager, &ScheduleManager::signalSearchScheduleUpdate, this, &CScheduleSearchView::slotScearedScheduleUpdate);
    connect(gScheduleManager, &ScheduleManager::signalSearchPageLoaded, this, &CScheduleSearchView::slotSearchPageLoaded);
    connect(m_gradientItemList->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        // Range/value changes also happen when rows are inserted or the
        // scrollbar is repositioned programmatically. They must only refresh
        // the materialized viewport, never start another page load.
        updateVisibleSearchWidgets();
    });
    connect(m_gradientItemList->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) {
        updateVisibleSearchWidgets();
    });
    // Page loading is driven only by real scrollbar/slider user actions.
    // Treating valueChanged as user intent causes an append -> range adjust ->
    // valueChanged -> append feedback loop when the view is at the bottom.
    connect(m_gradientItemList->verticalScrollBar(), &QScrollBar::sliderMoved, this, [this](int) {
        maybeLoadNextSearchPage();
    });
    connect(m_gradientItemList->verticalScrollBar(), &QScrollBar::actionTriggered, this, [this](int) {
        maybeLoadNextSearchPage();
    });

    m_searchDebounceTimer = new QTimer(this);
    m_searchDebounceTimer->setSingleShot(true);
    m_searchDebounceTimer->setInterval(150);
    connect(m_searchDebounceTimer, &QTimer::timeout, this, &CScheduleSearchView::startPagedSearch);

    connect(CalendarManager::getInstance(), &CalendarManager::signalTimeFormatChanged, this, [this](int value) {
        for (CScheduleSearchItem *item : m_scheduleSearchItem) {
            if (item) {
                item->slotTimeFormatChanged(value);
            }
        }
    });
    connect(gLunarManager, &LunarManager::lunarInfoReady, this, &CScheduleSearchView::updateLunarSearchItems);
    connect(gLunarManager, &LunarManager::huangLiDayReady, this, [this](const QDate &date) {
        updateLunarSearchItems(date, date);
    });
}

CScheduleSearchView::~CScheduleSearchView()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::~CScheduleSearchView";
    for (int i = 0; i < m_gradientItemList->count(); i++) {
        QListWidgetItem *item11 = m_gradientItemList->takeItem(i);
        m_gradientItemList->removeItemWidget(item11);
        delete item11;
        item11 = nullptr;
    }
    m_gradientItemList->clear();
}

void CScheduleSearchView::setTheMe(int type)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::setTheMe, type:" << type;
    if (type == 0 || type == 1) {
        qCDebug(ClientLogger) << "Applying light theme";
        m_bBackgroundcolor = "#000000";
        m_bBackgroundcolor.setAlphaF(0.03);
        m_btimecolor = "#000000";
        m_btimecolor.setAlphaF(0.6);
        m_btTextColor = "#000000";
        m_btTextColor.setAlphaF(0.7);
        m_lBackgroundcolor = Qt::white;
        m_lTextColor = "#001A2E";
    } else if (type == 2) {
        qCDebug(ClientLogger) << "Applying dark theme";
        m_bBackgroundcolor = "#FFFFFF";
        m_bBackgroundcolor.setAlphaF(0.05);
        m_btimecolor = "#FFFFFF";
        m_btimecolor.setAlphaF(0.6);
        m_btTextColor = "#FFFFFF";
        m_btTextColor.setAlphaF(0.7);
        m_lBackgroundcolor = "#FFFFFF";
        m_lBackgroundcolor.setAlphaF(0.0);
        m_lTextColor = "#C0C6D4";
    }
    if (m_pagedSearchMode) {
        if (!m_searchStr.isEmpty()) {
            m_searchFirstPagePending = true;
            m_searchLoading = true;
            gScheduleManager->refreshSearchScheduleAfterFilterChange();
        }
        return;
    }
    updateDateShow();
}

/**
 * @brief CScheduleSearchView::clearSearch      清空搜索
 */
void CScheduleSearchView::clearSearch()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::clearSearch";
    if (m_searchDebounceTimer) {
        m_searchDebounceTimer->stop();
    }
    m_searchStr.clear();
    m_vlistData.clear();
    m_pagedSearchMode = false;
    m_searchLoading = false;
    m_searchHasMore = false;
    m_searchFirstPagePending = false;
    m_currentItem = nullptr;
    m_selectItem = nullptr;
    currentDItemIndex = -1;
    clearResultWidgets();
    //清空搜索数据；避免 clearSearchSchedule 的旧信号把分页列表再重建一次。
    m_suppressLegacySearchUpdate = true;
    gScheduleManager->clearSearchSchedule();
    m_suppressLegacySearchUpdate = false;
}

void CScheduleSearchView::setMaxWidth(const int w)
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::setMaxWidth, width:" << w;
    m_maxWidth = w;
}

/**
 * @brief CScheduleSearchView::getHasScheduleShow 是否搜索到日程
 */
bool CScheduleSearchView::getHasScheduleShow()
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::getHasScheduleShow, hasScheduleShow:" << hasScheduleShow;
    return hasScheduleShow;
}

/**
 * @brief CScheduleSearchView::getScheduleStatus 获取当前item是否有焦点
 */
bool CScheduleSearchView::getScheduleStatus()
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::getScheduleStatus";
    return m_scheduleSearchItem.contains(m_selectItem);
}

/**
 * @brief CScheduleSearchView::deleteSchedule 删除选中item
 */
void CScheduleSearchView::deleteSchedule()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::deleteSchedule";
    currentDItemIndex = m_scheduleSearchItem.indexOf(m_selectItem);
    //如果存在该item且为节日日程不可操作
    if (currentDItemIndex >= 0 && !CScheduleOperation::isFestival(m_selectItem->getData())) {
        qCDebug(ClientLogger) << "Deleting item at index:" << currentDItemIndex;
        m_selectItem->slotDelete();
    }
}

void CScheduleSearchView::clearResultWidgets()
{
    for (CScheduleSearchItem *widget : m_scheduleSearchItem) {
        if (widget) {
            widget->disconnect();
        }
    }
    for (auto it = m_pagedRowInfo.cbegin(); it != m_pagedRowInfo.cend(); ++it) {
        if (it->widget) {
            it->widget->disconnect();
        }
    }
    m_gradientItemList->setUpdatesEnabled(false);
    m_gradientItemList->hide();
    m_gradientItemList->clear();
    m_dateGroups.clear();
    m_pagedRowInfo.clear();
    m_pagedScheduleRows.clear();
    m_materializedRows.clear();
    m_widgetRows.clear();
    m_labellist.clear();
    m_scheduleSearchItem.clear();
    m_lunarSearchItems.clear();
    m_currentItem = nullptr;
    m_selectItem = nullptr;
    hasScheduleShow = false;
    m_gradientItemList->setUpdatesEnabled(true);
}

void CScheduleSearchView::showEmptyResultState()
{
    if (m_gradientItemList->count() != 0) {
        return;
    }
    qCDebug(ClientLogger) << "No search results";
    QListWidgetItem *listItem = new QListWidgetItem(m_gradientItemList);
    DLabel *gwi = new DLabel();
    gwi->setWordWrap(true);
    QFont font;
    font.setPixelSize(DDECalendar::FontSizeTwenty);
    gwi->setAlignment(Qt::AlignCenter);
    DPalette dayPalette = gwi->palette();
    QColor textcolor;
    int themtype = CScheduleDataManage::getScheduleDataManage()->getTheme();
    if (themtype == 2) {
        textcolor = "#C0C6D4";
        textcolor.setAlphaF(0.4);
    } else {
        textcolor = "#000000";
        textcolor.setAlphaF(0.3);
    }
    dayPalette.setColor(DPalette::WindowText, textcolor);
    dayPalette.setColor(DPalette::Window, m_lBackgroundcolor);
    gwi->setPalette(dayPalette);
    gwi->setForegroundRole(DPalette::WindowText);
    gwi->setFont(font);
    gwi->move(this->width() - 70, this->height() - 196);
    gwi->setText(tr("No search results"));
    gwi->setFixedSize(m_maxWidth - 20, 450);
    listItem->setSizeHint(QSize(m_maxWidth - 20, 450));
    listItem->setFlags(Qt::ItemIsAutoTristate);
    m_gradientItemList->addItem(listItem);
    m_gradientItemList->setItemWidget(listItem, gwi);
    m_labellist.append(gwi);
    hasScheduleShow = false;
}

void CScheduleSearchView::updateDateRoundTypes(const QDate &date)
{
    auto groupIt = m_dateGroups.find(date);
    if (groupIt == m_dateGroups.end()) {
        return;
    }
    const int count = groupIt->rows.size();
    for (int i = 0; i < count; ++i) {
        int rtype = 0;
        if (count == 1) {
            rtype = 1;
        } else if (i == 0) {
            rtype = 3;
        } else if (i == count - 1) {
            rtype = 2;
        }
        auto rowInfoIt = m_pagedRowInfo.find(groupIt->rows.at(i));
        if (rowInfoIt == m_pagedRowInfo.end()) {
            continue;
        }
        rowInfoIt->roundType = rtype;
        if (CScheduleSearchItem *widget = qobject_cast<CScheduleSearchItem *>(rowInfoIt->widget.data())) {
            widget->setRoundtype(rtype);
        }
    }
}

void CScheduleSearchView::rebuildSearchItemOrder()
{
    m_pagedScheduleRows.clear();
    for (auto groupIt = m_dateGroups.cbegin(); groupIt != m_dateGroups.cend(); ++groupIt) {
        for (QListWidgetItem *row : groupIt->rows) {
            if (row) {
                m_pagedScheduleRows.append(row);
            }
        }
    }

    if (!m_pagedSearchMode) {
        return;
    }
    // Keep the compatibility vector ordered by row for the legacy callers.
    m_scheduleSearchItem.clear();
    QVector<QListWidgetItem *> materialized = m_materializedRows.values();
    std::sort(materialized.begin(), materialized.end(), [this](QListWidgetItem *left, QListWidgetItem *right) {
        return m_gradientItemList->row(left) < m_gradientItemList->row(right);
    });
    for (QListWidgetItem *row : materialized) {
        if (CScheduleSearchItem *widget = qobject_cast<CScheduleSearchItem *>(m_gradientItemList->itemWidget(row))) {
            m_scheduleSearchItem.append(widget);
        }
    }
}

int CScheduleSearchView::searchRowHeight(const DSchedule::Ptr &schedule) const
{
    if (schedule.isNull() || !schedule->lunar() || !isChineseEnv()) {
        return kSearchRowHeight;
    }
    QFont timeFont;
    timeFont.setPixelSize(DDECalendar::FontSizeTwelve);
    timeFont.setWeight(QFont::Light);
    return kSearchRowHeight + QFontMetrics(timeFont).height() + kLunarRowPadding;
}

void CScheduleSearchView::configurePagedDateRow(QListWidgetItem *rowItem, const QDate &date)
{
    if (!rowItem) {
        return;
    }
    rowItem->setSizeHint(QSize(m_maxWidth - 15, 36));
    rowItem->setFlags(Qt::ItemIsAutoTristate);
    rowItem->setData(Qt::AccessibleTextRole, date.toString(QStringLiteral("yyyy/M/d")));

    PagedRowInfo info;
    info.header = true;
    info.date = date;
    m_pagedRowInfo.insert(rowItem, info);
}

void CScheduleSearchView::configurePagedScheduleRow(QListWidgetItem *rowItem,
                                                    const DSchedule::Ptr &schedule,
                                                    const QDate &date,
                                                    int rtype)
{
    if (!rowItem) {
        return;
    }
    rowItem->setSizeHint(QSize(m_maxWidth - 15, searchRowHeight(schedule) + kSearchRowGap));
    rowItem->setFlags(Qt::ItemIsAutoTristate);
    rowItem->setData(Qt::AccessibleTextRole, schedule ? schedule->summary() : QString());

    PagedRowInfo info;
    info.header = false;
    info.date = date;
    info.schedule = schedule;
    info.roundType = rtype;
    m_pagedRowInfo.insert(rowItem, info);
}

void CScheduleSearchView::ensureSearchRowWidget(QListWidgetItem *rowItem)
{
    if (!rowItem || !m_gradientItemList) {
        return;
    }
    auto rowInfoIt = m_pagedRowInfo.find(rowItem);
    if (rowInfoIt == m_pagedRowInfo.end() || !rowInfoIt->widget.isNull()) {
        return;
    }

    if (rowInfoIt->header) {
        CScheduleSearchDateItem *gwi = new CScheduleSearchDateItem();
        QFont font;
        font.setWeight(QFont::Medium);
        font.setPixelSize(DDECalendar::FontSizeSixteen);
        gwi->setBackgroundColor(m_lBackgroundcolor);
        gwi->setText(m_lTextColor, font);
        if (rowInfoIt->date == QDate::currentDate()) {
            gwi->setText(CScheduleDataManage::getScheduleDataManage()->getSystemActiveColor(), font);
        }
        gwi->setFixedSize(m_maxWidth - 15, 35);
        gwi->setDate(rowInfoIt->date);
        connect(gwi,
                &CScheduleSearchDateItem::signalLabelScheduleHide,
                this,
                &CScheduleSearchView::signalScheduleHide);
        m_gradientItemList->setItemWidget(rowItem, gwi);
        gwi->show();
        rowInfoIt->widget = gwi;
        m_labellist.append(gwi);
    } else {
        const DSchedule::Ptr schedule = rowInfoIt->schedule;
        CScheduleSearchItem *gwi = new CScheduleSearchItem(this);
        QFont font;
        font.setPixelSize(DDECalendar::FontSizeFourteen);
        font.setWeight(QFont::Normal);
        gwi->setBackgroundColor(m_bBackgroundcolor);
        gwi->setText(m_btTextColor, font);
        QFont timeFont = font;
        timeFont.setPixelSize(DDECalendar::FontSizeTwelve);
        timeFont.setWeight(QFont::Light);
        gwi->setTimeC(m_btimecolor, timeFont);
        gwi->setData(schedule, rowInfoIt->date);
        const int rowHeight = gwi->preferredHeight();
        gwi->setFixedSize(m_maxWidth - 15, rowHeight);
        if (schedule && schedule->lunar() && isChineseEnv()) {
            const bool firstItemForDate = !m_lunarSearchItems.contains(rowInfoIt->date);
            m_lunarSearchItems.insert(rowInfoIt->date, gwi);
            if (gLunarManager->hasHuangLiDay(rowInfoIt->date)) {
                gwi->setLunarDateText(gLunarManager->getHuangLiFullName(rowInfoIt->date));
            } else if (firstItemForDate) {
                gLunarManager->getHuangLiDayAsync(rowInfoIt->date);
            }
        }
        gwi->setRoundtype(rowInfoIt->roundType);
        connect(gwi, &CScheduleSearchItem::signalSelectSchedule, this, &CScheduleSearchView::slotSelectSchedule);
        connect(gwi, &CScheduleSearchItem::signalSelectCurrentItem, this, &CScheduleSearchView::slotSelectCurrentItem);
        m_gradientItemList->setItemWidget(rowItem, gwi);
        gwi->show();
        rowInfoIt->widget = gwi;
        m_widgetRows.insert(gwi, rowItem);
        m_scheduleSearchItem.append(gwi);
        m_labellist.append(gwi);
    }
    m_materializedRows.insert(rowItem);
}

void CScheduleSearchView::releaseSearchRowWidget(QListWidgetItem *rowItem)
{
    auto rowInfoIt = m_pagedRowInfo.find(rowItem);
    if (rowInfoIt == m_pagedRowInfo.end() || rowInfoIt->widget.isNull()) {
        m_materializedRows.remove(rowItem);
        return;
    }
    QWidget *widget = rowInfoIt->widget.data();
    if (widget->hasFocus()) {
        return;
    }

    if (CScheduleSearchItem *scheduleItem = qobject_cast<CScheduleSearchItem *>(widget)) {
        if (m_selectItem == scheduleItem) {
            m_selectItem = nullptr;
        }
        m_scheduleSearchItem.removeAll(scheduleItem);
        m_widgetRows.remove(scheduleItem);
        m_lunarSearchItems.remove(rowInfoIt->date, scheduleItem);
    }
    if (DLabel *label = qobject_cast<DLabel *>(widget)) {
        m_labellist.removeAll(label);
    }

    QPointer<QWidget> guard(widget);
    widget->disconnect();
    m_gradientItemList->removeItemWidget(rowItem);
    if (guard) {
        guard->hide();
        guard->setParent(nullptr);
        guard->deleteLater();
    }
    rowInfoIt->widget.clear();
    m_materializedRows.remove(rowItem);
}

void CScheduleSearchView::updateVisibleSearchWidgets()
{
    if (!m_pagedSearchMode || !m_gradientItemList || m_pagedRowInfo.isEmpty()) {
        return;
    }
    const int count = m_gradientItemList->count();
    if (count <= 0) {
        return;
    }

    QWidget *viewport = m_gradientItemList->viewport();
    if (!viewport) {
        return;
    }

    const int visibleRows = qMax(1, viewport->height() / kSearchRowHeight);
    int firstRow = 0;
    int lastRow = qMin(count - 1, 20);
    QListWidgetItem *topItem = m_gradientItemList->itemAt(QPoint(2, viewport->rect().top()));
    QListWidgetItem *bottomItem = m_gradientItemList->itemAt(
        QPoint(2, qMax(viewport->rect().top(), viewport->rect().bottom())));
    if (topItem) {
        const int topRow = m_gradientItemList->row(topItem);
        firstRow = qMax(0, topRow - 4);
        lastRow = qMin(count - 1, topRow + visibleRows + 4);
    }
    if (bottomItem) {
        const int bottomRow = m_gradientItemList->row(bottomItem);
        lastRow = qMin(count - 1, bottomRow + 4);
        if (!topItem) {
            firstRow = qMax(0, bottomRow - visibleRows - 4);
        }
    }
    if (!topItem && !bottomItem) {
        const int currentRow = m_currentItem ? qMax(0, m_gradientItemList->row(m_currentItem)) : 0;
        firstRow = qMax(0, currentRow - 4);
        lastRow = qMin(count - 1, currentRow + 20);
    }

    QSignalBlocker blocker(m_gradientItemList->verticalScrollBar());
    const QVector<QListWidgetItem *> materialized = m_materializedRows.values();
    for (QListWidgetItem *row : materialized) {
        const int rowIndex = m_gradientItemList->row(row);
        if (rowIndex < firstRow || rowIndex > lastRow) {
            releaseSearchRowWidget(row);
        }
    }
    for (int row = firstRow; row <= lastRow; ++row) {
        ensureSearchRowWidget(m_gradientItemList->item(row));
    }
    viewport->update();
}

void CScheduleSearchView::appendSearchPage(const QMap<QDate, DSchedule::List> &page, bool reset)
{
    struct PendingRow {
        bool header = false;
        QDate date;
        DSchedule::Ptr schedule;
    };

    QVector<PendingRow> pendingRows;
    QVector<QDate> pendingDates;
    const bool treatAsReset = reset || m_pagedRowInfo.isEmpty();
    for (auto pageIt = page.cbegin(); pageIt != page.cend(); ++pageIt) {
        DSchedule::List visible;
        for (const DSchedule::Ptr &schedule : pageIt.value()) {
            if (shouldShowSchedule(schedule)) {
                visible.append(schedule);
            }
        }
        if (visible.isEmpty()) {
            continue;
        }
        const QDate date = pageIt.key();
        pendingDates.append(date);
        if (treatAsReset || !m_dateGroups.contains(date)) {
            PendingRow header;
            header.header = true;
            header.date = date;
            pendingRows.append(header);
        }
        for (const DSchedule::Ptr &schedule : visible) {
            PendingRow row;
            row.date = date;
            row.schedule = schedule;
            pendingRows.append(row);
        }
    }
    if (pendingRows.isEmpty()) {
        if (treatAsReset) {
            clearResultWidgets();
            showEmptyResultState();
            m_gradientItemList->setUpdatesEnabled(true);
            m_gradientItemList->show();
            m_gradientItemList->refreshLayout();
            updateVisibleSearchWidgets();
        }
        return;
    }

    QSignalBlocker scrollBarBlocker(m_gradientItemList->verticalScrollBar());
    const int scrollValue = m_gradientItemList->verticalScrollBar()->value();
    if (treatAsReset) {
        clearResultWidgets();
        m_gradientItemList->setUpdatesEnabled(false);
        m_gradientItemList->hide();
    } else {
        m_gradientItemList->setUpdatesEnabled(false);
    }

    // Search pages are emitted in chronological order, so normal scrolling
    // appends at the end. Insert all rows in one model operation instead of
    // calling insertItem 500 times, which re-runs view layout per item.
    const QDate firstPendingDate = pendingRows.first().date;
    const bool appendAtEnd = m_dateGroups.isEmpty()
        || firstPendingDate >= m_dateGroups.lastKey();
    if (appendAtEnd) {
        const int baseRow = m_gradientItemList->count();
        if (m_gradientItemList->model()->insertRows(baseRow, pendingRows.size())) {
            int rowCursor = baseRow;
            for (const PendingRow &pending : pendingRows) {
                QListWidgetItem *rowItem = m_gradientItemList->item(rowCursor++);
                if (pending.header) {
                    configurePagedDateRow(rowItem, pending.date);
                    DateGroup group;
                    group.header = rowItem;
                    m_dateGroups.insert(pending.date, group);
                } else {
                    configurePagedScheduleRow(rowItem, pending.schedule, pending.date, 0);
                    auto groupIt = m_dateGroups.find(pending.date);
                    if (groupIt != m_dateGroups.end()) {
                        groupIt->rows.append(rowItem);
                    }
                }
            }
        }
    } else {
        for (auto pageIt = page.cbegin(); pageIt != page.cend(); ++pageIt) {
            DSchedule::List visible;
            for (const DSchedule::Ptr &schedule : pageIt.value()) {
                if (shouldShowSchedule(schedule)) {
                    visible.append(schedule);
                }
            }
            if (visible.isEmpty()) {
                continue;
            }
            const QDate date = pageIt.key();
            auto groupIt = m_dateGroups.find(date);
            int insertRow = -1;
            if (groupIt == m_dateGroups.end()) {
                for (auto later = m_dateGroups.constBegin(); later != m_dateGroups.constEnd(); ++later) {
                    if (later.key() > date) {
                        insertRow = m_gradientItemList->row(later->header);
                        break;
                    }
                }
                if (!m_gradientItemList->model()->insertRows(insertRow < 0 ? m_gradientItemList->count() : insertRow,
                                                             1 + visible.size())) {
                    continue;
                }
                QListWidgetItem *header = m_gradientItemList->item(insertRow < 0
                    ? m_gradientItemList->count() - visible.size() - 1
                    : insertRow);
                configurePagedDateRow(header, date);
                DateGroup group;
                group.header = header;
                groupIt = m_dateGroups.insert(date, group);
                insertRow = m_gradientItemList->row(header) + 1;
            } else {
                insertRow = (!groupIt->rows.isEmpty()
                    ? m_gradientItemList->row(groupIt->rows.last())
                    : m_gradientItemList->row(groupIt->header)) + 1;
                if (!m_gradientItemList->model()->insertRows(insertRow, visible.size())) {
                    continue;
                }
            }
            for (const DSchedule::Ptr &schedule : visible) {
                QListWidgetItem *rowItem = m_gradientItemList->item(insertRow++);
                configurePagedScheduleRow(rowItem, schedule, date, 0);
                groupIt->rows.append(rowItem);
            }
        }
    }

    for (const QDate &date : pendingDates) {
        updateDateRoundTypes(date);
    }
    rebuildSearchItemOrder();
    m_gradientItemList->setUpdatesEnabled(true);
    m_gradientItemList->show();
    for (DLabel *widget : m_labellist) {
        if (widget) {
            widget->show();
        }
    }

    hasScheduleShow = !m_dateGroups.isEmpty();
    if (hasScheduleShow) {
        QDate today = QDate::currentDate();
        qint64 bestDistance = -1;
        QListWidgetItem *bestItem = nullptr;
        for (auto groupIt = m_dateGroups.cbegin(); groupIt != m_dateGroups.cend(); ++groupIt) {
            const qint64 distance = qAbs(groupIt.key().daysTo(today));
            if (bestDistance < 0 || distance < bestDistance) {
                bestDistance = distance;
                bestItem = groupIt->header;
            }
        }
        m_currentItem = bestItem;
        if (treatAsReset) {
            if (m_currentItem) {
                m_gradientItemList->scrollToItem(m_currentItem, QAbstractItemView::PositionAtTop);
            } else {
                m_gradientItemList->verticalScrollBar()->setValue(0);
            }
        } else {
            m_gradientItemList->verticalScrollBar()->setValue(scrollValue);
        }
    } else if (treatAsReset) {
        showEmptyResultState();
        m_gradientItemList->refreshLayout();
    }

    updateVisibleSearchWidgets();
    QTimer::singleShot(0, this, [this]() {
        updateVisibleSearchWidgets();
    });
}

/**
 * @brief CScheduleSearchView::updateDateShow   更新搜索日程显示
 */
void CScheduleSearchView::updateDateShow()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::updateDateShow";
    m_currentItem = nullptr;
    //是否搜索到日程标志
    hasScheduleShow = true;

    //清空列表之前先断开信号响应
    for(auto widget : m_scheduleSearchItem){
        if(nullptr != widget){
            widget->disconnect();
        }
    }

    m_lunarSearchItems.clear();
    // Batch the whole rebuild: creating up to 500 item widgets with repaints
    // enabled makes the search result render several times slower.
    m_gradientItemList->setUpdatesEnabled(false);
    m_gradientItemList->hide();
    m_gradientItemList->clear();
    m_labellist.clear();
    m_scheduleSearchItem.clear();
    //找最近日程
    QDate tCurrentData = QDate::currentDate();
    //搜索日程过滤排序
    QMap<QDate, DSchedule::List> m_showData;
    qint64 offset = 1000;
    QDate topdate = tCurrentData;
    QMap<QDate, DSchedule::List>::const_iterator _iterator = m_vlistData.constBegin();
    DSchedule::List _showInfo {};
    for (; _iterator != m_vlistData.constEnd(); ++_iterator) {
        qint64 d = qAbs(_iterator.key().daysTo(tCurrentData));
        _showInfo.clear();
        for (int i = 0 ; i < _iterator.value().size(); ++i) {
            //如果开始时间日期为显示日期则显示,跨天日程只显示一个
            if (_iterator.value().at(i)->dtStart().date() == _iterator.key() || _iterator == m_vlistData.constBegin()) {
                if (shouldShowSchedule(_iterator.value().at(i))) {
                    _showInfo.append(_iterator.value().at(i));
                }
            }
        }
        if (_showInfo.size() > 0) {
            // qCDebug(ClientLogger) << "Found" << _showInfo.size() << "schedules for date" << _iterator.key();
            //获取跟当前时间最近的日程时间
            if (d < offset) {
                offset = d;
                topdate = _iterator.key();
            }
            //排序
            std::sort(_showInfo.begin(), _showInfo.end());
            m_showData[_iterator.key()] = _showInfo;
        }
    }
    tCurrentData = topdate;
    QMap<QDate, DSchedule::List>::const_iterator _showIterator = m_showData.constBegin();
    int remainingItems = MaxSearchResultItems;
    for (; _showIterator != m_showData.constEnd() && remainingItems > 0; ++_showIterator) {
        //创建显示日期项
        QListWidgetItem *dateItem = createItemWidget(_showIterator.key());
        if (_showIterator.key() == tCurrentData) {
            m_currentItem = dateItem;
        }
        const DSchedule::List &schedules = _showIterator.value();
        const int showCount = qMin(schedules.size(), remainingItems);
        if (showCount < schedules.size()) {
            qCWarning(ClientLogger) << "Search results exceeded max limit" << MaxSearchResultItems << ", truncating display";
        }
        for (int i = 0; i < showCount; ++i) {
            int rtype = 0;
            if (showCount == 1) {
                rtype = 1;
            } else if (i == 0) {
                rtype = 3;
            } else if (i == showCount - 1) {
                rtype = 2;
            }
            createItemWidget(schedules.at(i), _showIterator.key(), rtype);
        }
        remainingItems -= showCount;
    }
    if (m_gradientItemList->count() == 0) {
        qCDebug(ClientLogger) << "No search results";
        hasScheduleShow = false;
        QListWidgetItem *listItem = new QListWidgetItem(m_gradientItemList);
        DLabel *gwi = new DLabel();
        gwi->setWordWrap(true);
        QFont font;
        font.setPixelSize(DDECalendar::FontSizeTwenty);
        gwi->setAlignment(Qt::AlignCenter);
        DPalette dayPalette = gwi->palette();
        QColor textcolor;
        int themtype = CScheduleDataManage::getScheduleDataManage()->getTheme();
        if (themtype == 2) {
            textcolor = "#C0C6D4";
            textcolor.setAlphaF(0.4);
        } else {
            textcolor = "#000000";
            textcolor.setAlphaF(0.3);
        }
        dayPalette.setColor(DPalette::WindowText, textcolor);
        dayPalette.setColor(DPalette::Window, m_lBackgroundcolor);
        gwi->setPalette(dayPalette);
        gwi->setForegroundRole(DPalette::WindowText);
        gwi->setFont(font);
        gwi->move(this->width() - 70, this->height() - 196);
        gwi->setText(tr("No search results"));
        gwi->setFixedSize(m_maxWidth - 20, 450);
        listItem->setSizeHint(QSize(m_maxWidth - 20, 450)); //每次改变Item的高度
        listItem->setFlags(Qt::ItemIsAutoTristate);
        m_gradientItemList->addItem(listItem);
        m_gradientItemList->setItemWidget(listItem, gwi);
        m_labellist.append(gwi);
    }

    m_gradientItemList->setUpdatesEnabled(true);
    // The list may not have been shown yet when the first search results
    // arrive; always show it and refresh the batched item geometries once.
    m_gradientItemList->show();
    for (QWidget *widget : m_labellist) {
        if (widget) {
            widget->show();
        }
    }
    m_gradientItemList->refreshLayout();

    if (m_currentItem != nullptr) {
        m_gradientItemList->scrollToItem(m_currentItem, QAbstractItemView::PositionAtTop);
    }

    if (currentDItemIndex >= 0 && m_scheduleSearchItem.size() > 0) {
        qCDebug(ClientLogger) << "Restoring focus after deletion";
        //删除日程后,重新设置焦点
        if (currentDItemIndex < m_scheduleSearchItem.size()) {
            m_scheduleSearchItem.at(currentDItemIndex)->setFocus(Qt::TabFocusReason);
            m_selectItem = m_scheduleSearchItem.at(currentDItemIndex);
        } else {
            m_scheduleSearchItem.last()->setFocus(Qt::TabFocusReason);
            m_selectItem = m_scheduleSearchItem.last();
        }
        currentDItemIndex = -1;
    }
}

QListWidgetItem *CScheduleSearchView::createItemWidget(DSchedule::Ptr info, QDate date, int rtype, int insertRow)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::createItemWidget (schedule), date:" << date << "rtype:" << rtype;
    DSchedule::Ptr &gd = info;

    CScheduleSearchItem *gwi = new CScheduleSearchItem(this);
    QFont font;
    font.setPixelSize(DDECalendar::FontSizeFourteen);
    font.setWeight(QFont::Normal);
    gwi->setBackgroundColor(m_bBackgroundcolor);
    gwi->setText(m_btTextColor, font);
    QFont timeFont = font;
    timeFont.setPixelSize(DDECalendar::FontSizeTwelve);
    timeFont.setWeight(QFont::Light);

    gwi->setTimeC(m_btimecolor, timeFont);
    gwi->setData(gd, date);
    const int rowHeight = gwi->preferredHeight();
    gwi->setFixedSize(m_maxWidth - 15, rowHeight);
    if (gd->lunar() && isChineseEnv()) {
        const bool firstItemForDate = !m_lunarSearchItems.contains(date);
        m_lunarSearchItems.insert(date, gwi);
        if (gLunarManager->hasHuangLiDay(date)) {
            gwi->setLunarDateText(gLunarManager->getHuangLiFullName(date));
        } else if (firstItemForDate) {
            gLunarManager->getHuangLiDayAsync(date);
        }
    }
    gwi->setRoundtype(rtype);
    //将搜索到的日程添加到容器
    m_scheduleSearchItem.append(gwi);
    connect(gwi, &CScheduleSearchItem::signalSelectSchedule, this, &CScheduleSearchView::slotSelectSchedule);
    connect(gwi, &CScheduleSearchItem::signalSelectCurrentItem, this, &CScheduleSearchView::slotSelectCurrentItem);

    QListWidgetItem *listItem = new QListWidgetItem;
    listItem->setSizeHint(QSize(m_maxWidth - 15, rowHeight + kSearchRowGap));
    listItem->setFlags(Qt::ItemIsAutoTristate);
    if (insertRow >= 0) {
        m_gradientItemList->insertItem(insertRow, listItem);
    } else {
        m_gradientItemList->addItem(listItem);
    }
    m_gradientItemList->setItemWidget(listItem, gwi);
    m_labellist.append(gwi);
    return listItem;
}

void CScheduleSearchView::updateLunarSearchItems(const QDate &start, const QDate &end)
{
    const auto updateDate = [this](const QDate &date) {
        auto it = m_lunarSearchItems.constFind(date);
        if (it == m_lunarSearchItems.constEnd() || !gLunarManager->hasHuangLiDay(date)) {
            return;
        }
        const QString text = gLunarManager->getHuangLiFullName(date);
        for (; it != m_lunarSearchItems.constEnd() && it.key() == date; ++it) {
            it.value()->setLunarDateText(text);
        }
    };
    if (start == end) {
        updateDate(start);
        return;
    }
    for (const QDate &date : m_lunarSearchItems.uniqueKeys()) {
        if (date >= start && date <= end) {
            updateDate(date);
        }
    }
}

QListWidgetItem *CScheduleSearchView::createItemWidget(QDate date, int insertRow)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::createItemWidget (date), date:" << date;
    CScheduleSearchDateItem *gwi = new CScheduleSearchDateItem();
    QFont font;
    font.setWeight(QFont::Medium);
    font.setPixelSize(DDECalendar::FontSizeSixteen);
    gwi->setBackgroundColor(m_lBackgroundcolor);
    gwi->setText(m_lTextColor, font);

    if (date == QDate::currentDate()) {
        gwi->setText(CScheduleDataManage::getScheduleDataManage()->getSystemActiveColor(), font);
    }
    gwi->setFixedSize(m_maxWidth - 15, 35);
    gwi->setDate(date);
    connect(gwi,
            &CScheduleSearchDateItem::signalLabelScheduleHide,
            this,
            &CScheduleSearchView::signalScheduleHide);
    QListWidgetItem *listItem = new QListWidgetItem;
    listItem->setSizeHint(QSize(m_maxWidth - 15, 36)); //每次改变Item的高度
    listItem->setFlags(Qt::ItemIsAutoTristate);
    if (insertRow >= 0) {
        m_gradientItemList->insertItem(insertRow, listItem);
    } else {
        m_gradientItemList->addItem(listItem);
    }
    m_gradientItemList->setItemWidget(listItem, gwi);
    m_labellist.append(gwi);
    return listItem;
}

/**
 * @brief CScheduleSearchView::slotsetSearch        需要搜索日程关键字
 * @param str
 */
void CScheduleSearchView::slotsetSearch(QString str)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::slotsetSearch, search string:" << str;
    if (str.isEmpty()) {
        return;
    }
    m_searchStr = str;
    m_pagedSearchMode = true;
    m_searchLoading = true;
    m_searchHasMore = true;
    m_searchFirstPagePending = true;
    // 新输入先让旧请求失效，再等待防抖时间结束；避免连续输入时旧结果覆盖新搜索。
    gScheduleManager->cancelSearchPage();
    if (m_searchDebounceTimer) {
        m_searchDebounceTimer->start();
    }
}

void CScheduleSearchView::startPagedSearch()
{
    if (m_searchStr.isEmpty()) {
        return;
    }
    QDate startDate, endDate;
    m_filter.computeDateRange(startDate, endDate);
    QDateTime bDate(startDate, QTime(0, 0));
    QDateTime eDate(endDate, QTime(23, 59, 59, 999));

    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(m_searchStr);
    query->setDtStart(bDate);
    query->setDtEnd(eDate);
    query->setMaxResults(SearchPageSize);
    query->setPagedSearch(true);
    switch (m_filter.objectType) {
    case SearchFilter::ScheduleOnly:
        query->setObjectType(DScheduleQueryPar::Object_Schedule);
        break;
    case SearchFilter::FestivalOnly:
        query->setObjectType(DScheduleQueryPar::Object_Festival);
        break;
    case SearchFilter::All:
    default:
        query->setObjectType(DScheduleQueryPar::Object_All);
        break;
    }
    QSet<QString> accountIds;
    if (m_filter.objectType != SearchFilter::FestivalOnly) {
        accountIds = m_filter.selectedAccountIds;
    }
    gScheduleManager->searchSchedulePage(query, m_filter.searchAccountTypes(), accountIds);
}

void CScheduleSearchView::maybeLoadNextSearchPage()
{
    if (m_appendingSearchPage || !m_pagedSearchMode || m_searchLoading || !m_searchHasMore
        || !m_gradientItemList) {
        return;
    }
    if (gScheduleManager->isSearchPageLoading()) {
        return;
    }
    QScrollBar *bar = m_gradientItemList->verticalScrollBar();
    if (bar && bar->maximum() > 0 && bar->maximum() - bar->value() > 200) {
        return;
    }
    m_searchLoading = true;
    gScheduleManager->loadNextSearchPage();
    if (!gScheduleManager->isSearchPageLoading()) {
        m_searchLoading = false;
    }
}

void CScheduleSearchView::slotSearchPageLoaded(const QMap<QDate, DSchedule::List> &page, bool hasMore, bool reset)
{
    if (!m_pagedSearchMode) {
        return;
    }
    const bool firstPage = reset || m_searchFirstPagePending;
    m_searchFirstPagePending = false;
    m_searchLoading = false;
    m_searchHasMore = hasMore;
    m_appendingSearchPage = true;
    appendSearchPage(page, firstPage);
    m_appendingSearchPage = false;
    m_vlistData = gScheduleManager->getAllSearchedScheduleMap();
    const bool pageIsEmpty = page.isEmpty();
    if (hasMore) {
        // A normal user-triggered page fills the viewport and must stop here:
        // the user continues scrolling when another page is needed. Only an
        // empty page or a list without a scroll range needs an automatic
        // follow-up to avoid a dead-ended viewport.
        QTimer::singleShot(100, this, [this, pageIsEmpty]() {
            if (!m_pagedSearchMode || m_searchLoading || !m_searchHasMore || m_appendingSearchPage) {
                return;
            }
            QScrollBar *bar = m_gradientItemList ? m_gradientItemList->verticalScrollBar() : nullptr;
            if (!pageIsEmpty && bar && bar->maximum() > 0) {
                return;
            }
            maybeLoadNextSearchPage();
        });
    }
}

void CScheduleSearchView::slotScearedScheduleUpdate()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::slotScearedScheduleUpdate";
    if (m_suppressLegacySearchUpdate || m_pagedSearchMode) {
        return;
    }
    m_vlistData = gScheduleManager->getAllSearchedScheduleMap();
    // Account updates and the per-search completion callback can both fire for
    // the same result set. Coalesce them into a single rebuild.
    if (m_updateDateShowPending) {
        return;
    }
    m_updateDateShowPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_updateDateShowPending = false;
        updateDateShow();
    });
}

void CScheduleSearchView::slotSelectSchedule(const DSchedule::Ptr &scheduleInfo)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::slotSelectSchedule";
    emit signalSelectSchedule(scheduleInfo);
}

void CScheduleSearchView::setFilter(const SearchFilter &filter)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::setFilter";
    m_filter = filter;
}

SearchFilter CScheduleSearchView::getFilter() const
{
    return m_filter;
}

bool CScheduleSearchView::shouldShowSchedule(const DSchedule::Ptr &schedule) const
{
    if (schedule.isNull())
        return false;

    if (m_filter.objectType == SearchFilter::FestivalOnly) {
        // PMS Story #42991：仅节日时系统节日不区分账户，不再应用账户筛选
        return CScheduleOperation::isFestival(schedule);
    } else if (m_filter.objectType == SearchFilter::ScheduleOnly) {
        if (CScheduleOperation::isFestival(schedule))
            return false;
    }

    if (!m_filter.selectedAccountTypes.isEmpty()) {
        AccountItem::Ptr account = gAccountManager->getAccountItemByScheduleTypeId(schedule->scheduleTypeID());
        if (account && account->getAccount()) {
            if (!m_filter.selectedAccountTypes.contains(account->getAccount()->accountType()))
                return false;
            if (!m_filter.selectedAccountIds.isEmpty()
                && !m_filter.selectedAccountIds.contains(account->getAccount()->accountID()))
                return false;
        }
    }

    return true;
}

/**
 * @brief CScheduleSearchView::updateSearch     更新搜索信息
 */
void CScheduleSearchView::updateSearch()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::updateSearch";
    if (isVisible()) {
        qCDebug(ClientLogger) << "View is visible, performing search";
        slotsetSearch(m_searchStr);
    }
}

/**
 * @brief CScheduleSearchView::slotSelectCurrentItem 设置选中的item为嘴上面一个,实现滚动效果
 * @param item 选中的item
 * @param itemFocusOut 是否是focusout事件
 */
void CScheduleSearchView::slotSelectCurrentItem(CScheduleSearchItem *item, bool itemFocusOut)
{
    qCDebug(ClientLogger) << "CScheduleSearchView::slotSelectCurrentItem, itemFocusOut:" << itemFocusOut;
    QListWidgetItem *rowItem = item ? m_widgetRows.value(item, nullptr) : nullptr;
    if (!rowItem && item) {
        // Legacy path: updateDateShow still owns one widget per row.
        for (int i = 0; i < m_gradientItemList->count(); ++i) {
            QListWidgetItem *candidate = m_gradientItemList->item(i);
            if (item == m_gradientItemList->itemWidget(candidate)) {
                rowItem = candidate;
                break;
            }
        }
    }
    if (rowItem) {
        m_selectItem = item;
        //设置选中的item为最上面一个
        m_gradientItemList->scrollToItem(rowItem, QAbstractItemView::PositionAtTop);
        updateVisibleSearchWidgets();
        if (m_gradientItemList->row(rowItem) == m_gradientItemList->count() - 1
            && itemFocusOut && !keyPressUP) {
            //最后一个item,发送信号将焦点传递给搜索框
            qCDebug(ClientLogger) << "Last item focus out, emitting signal";
            emit signalSelectCurrentItem();
        }
    }
    keyPressUP = false;
}

/**
 * @brief CScheduleSearchView::slotListWidgetClicked
 * 根据listwidget点击事件对当前tab焦点item做对应的处理
 */
void CScheduleSearchView::slotListWidgetClicked()
{
    qCDebug(ClientLogger) << "CScheduleSearchView::slotListWidgetClicked";
    //取消当前tab选中item
    m_selectItem = nullptr;
    emit signalScheduleHide();
}

void CScheduleSearchView::showEvent(QShowEvent *event)
{
    DWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        updateVisibleSearchWidgets();
    });
}

void CScheduleSearchView::resizeEvent(QResizeEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::resizeEvent";
    if (m_pagedSearchMode && !m_pagedRowInfo.isEmpty()) {
        for (int i = 0; i < m_gradientItemList->count(); ++i) {
            QListWidgetItem *row = m_gradientItemList->item(i);
            auto rowInfoIt = m_pagedRowInfo.find(row);
            if (rowInfoIt == m_pagedRowInfo.end()) {
                continue;
            }
            const int rowHeight = !hasScheduleShow
                ? qRound(height() * 0.7978)
                : (rowInfoIt->header ? kSearchRowHeight : searchRowHeight(rowInfoIt->schedule));
            row->setSizeHint(QSize(m_maxWidth - 5, rowHeight + kSearchRowGap));
            if (QWidget *widget = rowInfoIt->widget.data()) {
                widget->setFixedSize(m_maxWidth - 20, rowHeight);
                widget->update();
            }
        }
        m_gradientItemList->refreshLayout();
    } else {
        for (int i = 0; i < m_gradientItemList->count(); ++i) {
            auto *row = m_gradientItemList->item(i);
            auto *widget = m_gradientItemList->itemWidget(row);
            if (!widget) {
                continue;
            }
            const auto *scheduleItem = qobject_cast<CScheduleSearchItem *>(widget);
            const int rowHeight = !hasScheduleShow ? qRound(height() * 0.7978)
                                                  : (scheduleItem ? scheduleItem->preferredHeight() : kSearchRowHeight);
            row->setSizeHint(QSize(m_maxWidth - 5, rowHeight + kSearchRowGap));
            widget->setFixedSize(m_maxWidth - 20, rowHeight);
            widget->update();
        }
    }
    if (m_gradientItemList->count() > 1) {
        if (m_currentItem != nullptr) {
            m_gradientItemList->scrollToItem(m_currentItem, QAbstractItemView::PositionAtTop);
        }
    }
    updateVisibleSearchWidgets();
    DWidget::resizeEvent(event);
}

void CScheduleSearchView::mousePressEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::mousePressEvent";
    DWidget::mousePressEvent(event);
}

void CScheduleSearchView::keyPressEvent(QKeyEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::keyPressEvent, key:" << event->key();
    if (m_pagedSearchMode && !m_pagedScheduleRows.isEmpty()) {
        if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
            QListWidgetItem *currentRowItem = m_selectItem ? m_widgetRows.value(m_selectItem, nullptr) : nullptr;
            int index = currentRowItem ? m_pagedScheduleRows.indexOf(currentRowItem) : -1;
            if (event->key() == Qt::Key_Up) {
                keyPressUP = true;
                index = index > 0 ? index - 1 : 0;
            } else if (index < 0) {
                index = 0;
            } else if (index < m_pagedScheduleRows.size() - 1) {
                ++index;
            }
            QListWidgetItem *target = m_pagedScheduleRows.at(index);
            if (target) {
                m_gradientItemList->scrollToItem(target, QAbstractItemView::EnsureVisible);
                updateVisibleSearchWidgets();
                if (CScheduleSearchItem *widget = qobject_cast<CScheduleSearchItem *>(m_gradientItemList->itemWidget(target))) {
                    m_selectItem = widget;
                    widget->setFocus(Qt::TabFocusReason);
                }
            }
            event->accept();
            return;
        }
    } else {
        if (event->key() == Qt::Key_Up) {
            //上键,选中上一个item
            keyPressUP = true;
            int selectNum = m_scheduleSearchItem.indexOf(m_selectItem);
            if (selectNum > 0)
                m_scheduleSearchItem.at(selectNum - 1)->setFocus(Qt::TabFocusReason);
        }
        if (event->key() == Qt::Key_Down) {
            //下键,选中下一个item
            int selectNum = m_scheduleSearchItem.indexOf(m_selectItem);
            if (selectNum < m_scheduleSearchItem.count() - 1)
                m_scheduleSearchItem.at(selectNum + 1)->setFocus(Qt::TabFocusReason);
        }
    }
    DWidget::keyPressEvent(event);
}

void CScheduleSearchView::focusInEvent(QFocusEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchView::focusInEvent, reason:" << e->reason();
    DWidget::focusInEvent(e);
    if (e->reason() != Qt::TabFocusReason) {
        return;
    }
    if (m_pagedSearchMode && !m_pagedScheduleRows.isEmpty()) {
        QListWidgetItem *target = m_pagedScheduleRows.first();
        QWidget *viewport = m_gradientItemList->viewport();
        QListWidgetItem *topItem = viewport
            ? m_gradientItemList->itemAt(QPoint(2, viewport->rect().top()))
            : nullptr;
        if (topItem) {
            const int topRow = m_gradientItemList->row(topItem);
            for (QListWidgetItem *row : m_pagedScheduleRows) {
                if (m_gradientItemList->row(row) >= topRow) {
                    target = row;
                    break;
                }
            }
        }
        m_gradientItemList->scrollToItem(target, QAbstractItemView::EnsureVisible);
        updateVisibleSearchWidgets();
        if (CScheduleSearchItem *widget = qobject_cast<CScheduleSearchItem *>(m_gradientItemList->itemWidget(target))) {
            m_selectItem = widget;
            widget->setFocus(Qt::TabFocusReason);
        }
        return;
    }
    if (m_scheduleSearchItem.size() > 0) {
        m_scheduleSearchItem.first()->setFocus(Qt::TabFocusReason);
    }
}

CScheduleSearchDateItem::CScheduleSearchDateItem(QWidget *parent)
    : DLabel(parent)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::CScheduleSearchDateItem";
    //设置对象名称和辅助显示名称
    this->setObjectName("CScheduleDateItem");
    this->setAccessibleName("CScheduleDateItem");
    setAutoFillBackground(true);
}

void CScheduleSearchDateItem::setBackgroundColor(QColor color1)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::setBackgroundColor, color:" << color1;
    m_Backgroundcolor = color1;
}

void CScheduleSearchDateItem::setText(QColor tColor, QFont font)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::setText, color:" << tColor;
    m_textcolor = tColor;
    m_font = font;
}

void CScheduleSearchDateItem::setDate(QDate date)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::setDate, date:" << date;
    m_date = date;
}

void CScheduleSearchDateItem::paintEvent(QPaintEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::paintEvent";
    Q_UNUSED(e);
    int labelwidth = width();
    int labelheight = height();

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing);
    painter.setBrush(QBrush(m_Backgroundcolor));
    painter.setPen(Qt::NoPen);
    painter.drawRect(this->rect());

    painter.setFont(m_font);
    painter.setPen(m_textcolor);

    QLocale locale;
    QString datestr;

    if (locale.language() == QLocale::Chinese) {
        datestr = QString::number(m_date.year()) + tr("Y") + QString::number(m_date.month()) + tr("M") + QString::number(m_date.day()) + tr("D");
    } else {
        datestr = m_date.toString("yyyy/M/d");
    }
    painter.drawText(QRect(12, 8, labelwidth, labelheight - 8), Qt::AlignLeft, datestr);
    painter.end();
}

void CScheduleSearchDateItem::mousePressEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleSearchDateItem::mousePressEvent";
    emit signalLabelScheduleHide();
    DLabel::mousePressEvent(event);
}

CScheduleListWidget::CScheduleListWidget(QWidget *parent)
    : DListWidget(parent)
{
    qCDebug(ClientLogger) << "CScheduleListWidget::CScheduleListWidget";
    //设置对象名称和辅助显示名称
    this->setObjectName("CScheduleListWidget");
    this->setAccessibleName("CScheduleListWidget");
    //接受触摸事件
    setAttribute(Qt::WA_AcceptTouchEvents);
    //截获相应的gesture手势
    grabGesture(Qt::TapGesture);
    grabGesture(Qt::TapAndHoldGesture);
    grabGesture(Qt::PanGesture);

    //日程类型发生改变，刷新界面
    connect(gAccountManager, &AccountManager::signalScheduleTypeUpdate, [&]() {
        this->viewport()->update();
    });
}

CScheduleListWidget::~CScheduleListWidget()
{
    qCDebug(ClientLogger) << "CScheduleListWidget::~CScheduleListWidget";
}

void CScheduleListWidget::refreshLayout()
{
    doItemsLayout();
    updateGeometries();
    viewport()->update();
}

void CScheduleListWidget::mousePressEvent(QMouseEvent *event)
{
    // qCDebug(ClientLogger) << "CScheduleListWidget::mousePressEvent";
    DListWidget::mousePressEvent(event);
    emit signalListWidgetClicked();
}

void CScheduleListWidget::paintEvent(QPaintEvent *e)
{
    // qCDebug(ClientLogger) << "CScheduleListWidget::paintEvent";
    DListWidget::paintEvent(e);
    QPainter painter(this->viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    //绘制背景色
    DPalette _backgroundP;
    QColor _backgroundColor = _backgroundP.color(QPalette::Active, QPalette::Base);
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(_backgroundColor);
    painter.drawRect(this->rect());
    painter.restore();
    //绘制搜索右侧圆角效果
    QColor _outBorderColor = _backgroundP.color(QPalette::Active, QPalette::Window);
    const qreal _radios = 8;
    painter.setPen(Qt::NoPen);
    painter.setBrush(_outBorderColor);

//    const qreal _outWidth = 10;
    //不需要outwidth
    const qreal _outWidth = 0;
    const qreal _rectX = this->width() - _outWidth;
    QPainterPath _showPath;
    _showPath.moveTo(_rectX - _radios, 0);
    _showPath.lineTo(this->width(), 0);
    _showPath.lineTo(this->width(), this->height());
    _showPath.lineTo(_rectX - _radios, this->height());
    _showPath.arcTo(_rectX - _radios * 2, this->height() - _radios * 2, _radios * 2, _radios * 2, 270, 90);
    _showPath.lineTo(_rectX, _radios);
    _showPath.arcTo(_rectX - _radios * 2, 0, _radios * 2, _radios * 2, 0, 90);
    painter.drawPath(_showPath);
    painter.end();
}
