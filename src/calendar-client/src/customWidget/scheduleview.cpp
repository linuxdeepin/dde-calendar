// SPDX-FileCopyrightText: 2017 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "scheduleview.h"
#include "alldayeventview.h"
#include "graphicsview.h"
#include "scheduledlg.h"
#include "schedulecoormanage.h"
#include "scheduledatamanage.h"
#include "constants.h"
#include "calendarmanage.h"
#include "calendarglobalenv.h"
#include "commondef.h"
#include "units.h"

#include <DPalette>
#include <DHorizontalLine>
#include <QPainterPath>

#include <QGridLayout>
#include <QShortcut>
#include <QVBoxLayout>
#include <QApplication>

DGUI_USE_NAMESPACE

static bool containsScheduleInstance(const DSchedule::List &schedules, const DSchedule::Ptr &schedule)
{
    for (const DSchedule::Ptr &existing : schedules) {
        if (existing.data() == schedule.data()) {
            return true;
        }
    }
    return false;
}

static int hourTextWidth = 50;
static int hourTextHeight = 20;

static QString timeAxisLabel(const QTime &time, const QString &timeFormat)
{
    const QString format = timeFormat.contains(QStringLiteral("AP"), Qt::CaseInsensitive)
        ? QStringLiteral("AP h 时") : timeFormat;
    return timeToString(time, format);
}

CScheduleView::CScheduleView(QWidget *parent, ScheduleViewPos viewType)
    : DFrame(parent)
    , m_viewPos(viewType)
    , m_touchGesture(this)
    , m_timeFormat(CalendarManager::getInstance()->getDisplayTimeFormat())
{
    qCDebug(ClientLogger) << "Creating CScheduleView with viewType:" << viewType;
    initUI();
    initConnection();
    setLineWidth(0);
    setFocusPolicy(Qt::TabFocus);
}

CScheduleView::~CScheduleView()
{
    qCDebug(ClientLogger) << "Destroying CScheduleView";
}

void CScheduleView::setviewMargin(int left, int top, int right, int bottom)
{
    qCDebug(ClientLogger) << "Setting view margins:" << left << top << right << bottom;
    m_leftMargin = left;
    m_topMargin = top;
    m_rightMargin = right;
    m_layout->setContentsMargins(left, 0, 0, 0);
    m_graphicsView->setMargins(0, 0, right, bottom);
    m_alldaylist->setMargins(0, 0, 0, 0);
}

void CScheduleView::setRange(int w, int h, QDate begin, QDate end)
{
    Q_UNUSED(h);

    qCDebug(ClientLogger) << "Setting range with width:" << w << "begin date:" << begin << "end date:" << end;
    if (!(w > 0)) {
        qCDebug(ClientLogger) << "Invalid width, returning";
        return;
    }
    m_beginDate = begin;
    m_endDate = end;
    m_TotalDay = begin.daysTo(end) + 1;
    m_graphicsView->setRange(w, scheduleViewHeight(), begin, end, m_rightMargin);
    m_alldaylist->setRange(w, 22, m_beginDate, m_endDate, m_rightMargin);

    if (m_viewPos == ScheduleViewPos::DayPos)
        m_currteDate = begin;
    update();
}

void CScheduleView::setRange(QDate begin, QDate end)
{
    qCDebug(ClientLogger) << "Setting date range:" << begin << "to" << end;
    m_TotalDay = begin.daysTo(end) + 1;
    m_graphicsView->setRange(begin, end);
    m_alldaylist->setRange(begin, end);
    m_beginDate = begin;
    m_endDate = end;
    updateSchedule();
}

void CScheduleView::setTheMe(int type)
{
    qCDebug(ClientLogger) << "Setting theme type:" << type;
    if (type == 0 || type == 1) {
        qCDebug(ClientLogger) << "Setting light theme colors";
        m_linecolor = "#000000";
        m_linecolor.setAlphaF(0.1);
        m_dividingLineColor = QColor(0, 0, 0, 13);
        m_ALLDayColor = "#303030";
        m_timeColor = "#7D7D7D";
    } else if (type == 2) {
        qCDebug(ClientLogger) << "Setting dark theme colors";
        m_linecolor = "#000000";
        m_linecolor.setAlphaF(0.1);
        m_dividingLineColor = QColor(255, 255, 255, 10);
        m_ALLDayColor = "#7D7D7D";
        m_timeColor = "#7D7D7D";
    }
    DPalette _painte;
    //获取外框背景色
    m_outerBorderColor = _painte.color(QPalette::Active, QPalette::Window);
    m_graphicsView->setTheMe(type);
    m_alldaylist->setTheMe(type);
    update();
}

void CScheduleView::setLunarVisible(bool state)
{
    // qCDebug(ClientLogger) << "Setting lunar visible:" << state;
    Q_UNUSED(state);
}

void CScheduleView::setTime(QTime time)
{
    // qCDebug(ClientLogger) << "Setting time:" << time;
    m_graphicsView->setTime(time);
}

void CScheduleView::setSelectSchedule(const DSchedule::Ptr &scheduleInfo)
{
    qCDebug(ClientLogger) << "Setting selected schedule ID:" << scheduleInfo->uid();
    if (scheduleInfo->allDay()) {
        qCDebug(ClientLogger) << "Schedule is all day event";
        m_alldaylist->setSelectSearchSchedule(scheduleInfo);
    } else {
        qCDebug(ClientLogger) << "Schedule is not all day event";
        m_graphicsView->setSelectSearchSchedule(scheduleInfo);
    }
}

void CScheduleView::updateHeight()
{
    qCDebug(ClientLogger) << "Updating height";
    m_graphicsView->updateHeight();
    m_alldaylist->updateHeight();
}

bool CScheduleView::IsDragging()
{
    bool isDragging = (m_graphicsView->getDragStatus() != 4) || (m_alldaylist->getDragStatus() != 4);
    qCDebug(ClientLogger) << "Checking drag status:" << isDragging;
    return isDragging;
}

void CScheduleView::setCurrentDate(const QDateTime &currentDate)
{
    qCDebug(ClientLogger) << "Setting current date:" << currentDate;
    m_graphicsView->setCurrentDate(currentDate);
}

/**
 * @brief CScheduleView::setShowScheduleInfo        设置显示日程
 * @param scheduleInfo
 */
void CScheduleView::setShowScheduleInfo(const QMap<QDate, DSchedule::List> &scheduleInfo)
{
    qCDebug(ClientLogger) << "Setting show schedule info with" << scheduleInfo.size() << "dates";
    m_showSchedule = scheduleInfo;
    updateSchedule();
}

/**
 * @brief CScheduleView::setTimeFormat 设置日期显示格式
 * @param timeformat 日期格式
 */
void CScheduleView::setTimeFormat(QString timeformat)
{
    qCDebug(ClientLogger) << "Setting time format:" << timeformat;
    m_timeFormat = timeformat;
    m_ScheduleRemindWidget->setTimeFormat(timeformat);
}

void CScheduleView::setDate(QDate date)
{
    qCDebug(ClientLogger) << "Setting date:" << date;
    m_currteDate = date;
    updateAllday();
}

void CScheduleView::slotupdateSchedule()
{
    qCDebug(ClientLogger) << "Slot update schedule called";
    updateSchedule();
}

void CScheduleView::slotPosHours(QVector<int> vPos, QVector<int> vHours, int currentTimeType)
{
    qCDebug(ClientLogger) << "Setting position hours, time type:" << currentTimeType;
    m_vHours = vHours;
    m_vPos = vPos;
    m_currentTimeType = currentTimeType;
    update();
}

void CScheduleView::paintEvent(QPaintEvent *event)
{
    // qCDebug(ClientLogger) << "Paint event triggered";
    DFrame::paintEvent(event);
    QPainter painter(this);
    font.setWeight(QFont::Normal);
    font.setPixelSize(DDECalendar::FontSizeEleven);
    if (m_vPos.isEmpty())
        return;
    QLocale locale;

    if (locale.language() == QLocale::Chinese) {
        // qDebug() << "Chinese";
        QRect tinrect((m_leftMargin - hourTextWidth) / 2 - 5,
                      m_topMargin - 8 + m_vPos[m_vPos.count() - 1], hourTextWidth, hourTextHeight);

        if (m_currentTimeType == 0) {
            // qDebug() << "Chinese current time type 0";
            painter.save();
            painter.setFont(font);
            painter.setPen(m_timeColor);
            for (int i = 0; i < m_vPos.size(); i++) {
                if (m_vHours[i] == 0)
                    continue;
                if (m_vHours[i] == 24)
                    continue;
                if (m_topMargin - 8 + m_vPos[i] < m_topMargin)
                    continue;
                painter.drawText(
                    QRect((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                          hourTextWidth, hourTextHeight),
                    Qt::AlignCenter, timeAxisLabel(QTime(m_vHours[i], 0), m_timeFormat));
            }
            painter.restore();
        } else {
            // qDebug() << "Chinese current time type 1";
            painter.save();
            painter.setFont(font);
            painter.setPen(m_timeColor);

            for (int i = 0; i < m_vPos.size() - 1; i++) {
                if (m_vHours[i] == 0)
                    continue;
                if (m_vHours[i] == 24)
                    continue;
                if (m_topMargin - 8 + m_vPos[i] < m_topMargin)
                    continue;
                QRect rr((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                         hourTextWidth, hourTextHeight);
                if (rr.intersects(tinrect) && m_viewPos == ScheduleViewPos::DayPos && m_beginDate == QDate::currentDate()) {
                    continue;
                }
                painter.drawText(
                    QRect((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                          hourTextWidth, hourTextHeight),
                    Qt::AlignCenter, timeAxisLabel(QTime(m_vHours[i], 0), m_timeFormat));
            }
            painter.restore();

            if (m_viewPos == ScheduleViewPos::DayPos && m_beginDate == QDate::currentDate()) {
                // qDebug() << "Chinese current time type 1 draw current time";
                painter.save();
                painter.setFont(font);
                painter.setPen(m_currenttimecolor);
                QString str = timeToString(QTime::currentTime(), m_timeFormat);
                painter.drawText(QRect((m_leftMargin - hourTextWidth) / 2 - 5,
                                       m_topMargin - 8 + m_vPos[m_vPos.count() - 1], hourTextWidth + 1,
                                       hourTextHeight),
                                 Qt::AlignCenter, str);
                painter.restore();
            }
        }
    } else {
        // qDebug() << "English";
        if (m_currentTimeType == 0) {
            painter.save();
            painter.setFont(font);
            painter.setPen(m_timeColor);

            for (int i = 0; i < m_vPos.size(); i++) {
                if (m_vHours[i] == 0)
                    continue;
                if (m_vHours[i] == 24)
                    continue;
                if (m_topMargin - 8 + m_vPos[i] < m_topMargin)
                    continue;
                painter.drawText(
                    QRect((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                          hourTextWidth + 2, hourTextHeight),
                    Qt::AlignCenter, timeToString(QTime(m_vHours[i], 0), m_timeFormat));
            }
            painter.restore();
        } else {
            // qDebug() << "English current time type 1";
            painter.save();
            painter.setFont(font);
            painter.setPen(m_timeColor);
            QRect tinrect((m_leftMargin - hourTextWidth) / 2 - 5,
                          m_topMargin - 8 + m_vPos[m_vPos.count() - 1], hourTextWidth + 2,
                          hourTextHeight);

            for (int i = 0; i < m_vPos.size() - 1; i++) {
                if (m_vHours[i] == 0)
                    continue;
                if (m_vHours[i] == 24)
                    continue;
                if (m_topMargin - 8 + m_vPos[i] < m_topMargin)
                    continue;
                QRect rr((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                         hourTextWidth + 2, hourTextHeight);

                if (rr.intersects(tinrect) && m_viewPos == ScheduleViewPos::DayPos && m_beginDate == QDate::currentDate())
                    continue;

                painter.drawText(
                    QRect((m_leftMargin - hourTextWidth) / 2 - 5, m_topMargin - 8 + m_vPos[i],
                          hourTextWidth + 2, hourTextHeight),
                    Qt::AlignCenter, timeToString(QTime(m_vHours[i], 0), m_timeFormat));
            }
            painter.restore();

            if (m_viewPos == ScheduleViewPos::DayPos && m_beginDate == QDate::currentDate()) {
                painter.save();
                painter.setFont(font);
                painter.setPen(m_currenttimecolor);
                QString str = timeToString(QTime::currentTime(), m_timeFormat);

                if (m_topMargin - 8 + m_vPos[m_vPos.count() - 1] >= m_topMargin)
                    painter.drawText(QRect((m_leftMargin - hourTextWidth) / 2 - 5,
                                           m_topMargin - 8 + m_vPos[m_vPos.count() - 1],
                                           hourTextWidth + 2, hourTextHeight),
                                     Qt::AlignCenter, str);
                painter.restore();
            }
        }
    }

    painter.save();
    QFont alldayfont;
    alldayfont.setWeight(QFont::Medium);
    alldayfont.setPixelSize(DDECalendar::FontSizeFourteen);
    painter.setFont(alldayfont);
    painter.setPen(m_ALLDayColor);
    painter.drawText(QRect(0, 0, m_leftMargin - 2, m_topMargin - 2), Qt::AlignCenter, tr("ALL DAY"));
    painter.restore();

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_dividingLineColor);
    painter.drawRect(QRect(0, m_topMargin, width() - m_rightMargin, 1));
    painter.restore();

    if (m_viewPos == ScheduleViewPos::WeekPos) {
        // qDebug() << "WeekPos";
        //如果为周视图绘制右侧背景色（否则会有一个竖线的白色背景，不协调）
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_outerBorderColor);
        painter.drawRect(QRectF(this->width() - 1, 0, this->width(), this->height()));
        //绘制个三角遮住左上角圆角
        QPainterPath path;
        path.moveTo(0,0);
        path.lineTo(m_radius, 0);
        path.lineTo(0, m_radius);
        path.lineTo(0, 0);
        painter.fillPath(path, palette().color(backgroundRole()));
    }
    // qDebug() << "Paint event end";
}

void CScheduleView::resizeEvent(QResizeEvent *event)
{
    // qCDebug(ClientLogger) << "Resize event triggered, new size:" << width() << "x" << height();
    if (m_viewPos == ScheduleViewPos::WeekPos) {
        m_sMaxNum = ((width() - m_leftMargin) / 7) / 27;
        if (m_sMaxNum < 4) {
            // qCDebug(ClientLogger) << "Adjusting m_sMaxNum to minimum value 4";
            m_sMaxNum = 4;
        }
    }
    m_graphicsView->setMaxNum(m_sMaxNum);
    m_graphicsView->setRange(width() - m_leftMargin,
                             scheduleViewHeight(), m_beginDate, m_endDate, m_rightMargin);
    m_alldaylist->setRange(width() - m_leftMargin, 22, m_beginDate, m_endDate, m_rightMargin);
    update();
    QFrame::resizeEvent(event);
    updateAllday();
    m_graphicsView->updateInfo();
    m_graphicsView->keepCenterOnScene();
}

void CScheduleView::wheelEvent(QWheelEvent *e)
{
    // qCDebug(ClientLogger) << "Wheel event, delta x:" << e->angleDelta().x();
    if (e->angleDelta().x() != 0) {
        emit signalAngleDelta(e->angleDelta().x());
    }
}

bool CScheduleView::event(QEvent *e)
{
    // qDebug() << "Event";
    if (m_touchGesture.event(e)) {
        // qCDebug(ClientLogger) << "Touch gesture event detected";
        //获取触摸状态
        switch (m_touchGesture.getTouchState()) {
        case touchGestureOperation::T_SLIDE: {
            qCDebug(ClientLogger) << "Touch slide state detected";
            //在滑动状态如果可以更新数据则切换月份
            if (m_touchGesture.isUpdate()) {
                qCDebug(ClientLogger) << "Touch gesture update is true";
                m_touchGesture.setUpdate(false);
                switch (m_touchGesture.getMovingDir()) {
                case touchGestureOperation::T_LEFT:
                    qCDebug(ClientLogger) << "Touch moving left";
                    emit signalAngleDelta(-1);
                    break;
                case touchGestureOperation::T_RIGHT:
                    qCDebug(ClientLogger) << "Touch moving right";
                    emit signalAngleDelta(1);
                    break;
                default:
                    qCDebug(ClientLogger) << "Touch moving in other direction";
                    break;
                }
            }
            break;
        }
        default:
            // qCDebug(ClientLogger) << "Other touch state detected";
            break;
        }
        return true;
    } else {
        return DFrame::event(e);
    }
}

void CScheduleView::initUI()
{
    qCDebug(ClientLogger) << "Initializing UI";
    m_layout = new QVBoxLayout;
    m_layout->setSpacing(0);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_alldaylist = new CAllDayEventWeekView(this, m_viewPos);
    m_layout->addWidget(m_alldaylist);
    m_graphicsView = new CGraphicsView(this, m_viewPos);
    const int miniHeight = m_viewPos == ScheduleViewPos::WeekPos ? 300 : 380;
    qCDebug(ClientLogger) << "Setting minimum height:" << miniHeight;
    m_graphicsView->setMinimumHeight(miniHeight);
    connect(m_graphicsView, SIGNAL(signalsPosHours(QVector<int>, QVector<int>, int)), this,
            SLOT(slotPosHours(QVector<int>, QVector<int>, int)));
    m_layout->addWidget(m_graphicsView);
    setLayout(m_layout);
    m_graphicsView->scrollBarValueChangedSlot();

    m_ScheduleRemindWidget = new ScheduleRemindWidget(this);
    // move focus to m_graphicsView
    setFocusProxy(m_graphicsView);
}

void CScheduleView::initConnection()
{
    qCDebug(ClientLogger) << "Initializing connections";
    connect(m_graphicsView, &CGraphicsView::signalsUpdateSchedule, this,
            &CScheduleView::slotupdateSchedule);
    connect(m_alldaylist, &CAllDayEventWeekView::signalsUpdateSchedule, this,
            &CScheduleView::slotupdateSchedule);
    connect(m_graphicsView, &CGraphicsView::signalsCurrentScheduleDate, this,
            &CScheduleView::slotCurrentScheduleDate);
    connect(m_graphicsView, &CGraphicsView::signalGotoDayView, this,
            &CScheduleView::slotCurrentScheduleDate);

    //切换前后时间信号关联
    connect(m_graphicsView, &CAllDayEventWeekView::signalAngleDelta, this, &CScheduleView::signalAngleDelta);
    connect(m_alldaylist, &CAllDayEventWeekView::signalAngleDelta, this, &CScheduleView::signalAngleDelta);

    connect(m_graphicsView, &CGraphicsView::signalScheduleShow, this, &CScheduleView::slotScheduleShow);

    connect(m_alldaylist, &CAllDayEventWeekView::signalScheduleShow, this, &CScheduleView::slotScheduleShow);

    connect(m_alldaylist, &CAllDayEventWeekView::signalUpdatePaint,
            this, &CScheduleView::slotUpdatePaint);
    connect(m_alldaylist, &CAllDayEventWeekView::signalSceneUpdate,
            this, &CScheduleView::slotUpdateScene);
    connect(m_graphicsView, &CGraphicsView::signalSceneUpdate,
            this, &CScheduleView::slotUpdateScene);


    connect(m_alldaylist, &CAllDayEventWeekView::signaleSwitchToView, this, &CScheduleView::slotSwitchView);
    connect(m_graphicsView, &CGraphicsView::signaleSwitchToView, this, &CScheduleView::slotSwitchView);

    connect(m_alldaylist, &CAllDayEventWeekView::signalViewFocusInit, m_graphicsView, &CGraphicsView::slotViewInit);

    connect(m_alldaylist, &CAllDayEventWeekView::signalSwitchPrePage, this, &CScheduleView::signalSwitchPrePage);
    connect(m_alldaylist, &CAllDayEventWeekView::signalSwitchNextPage, this, &CScheduleView::signalSwitchNextPage);
    connect(m_graphicsView, &CAllDayEventWeekView::signalSwitchPrePage, this, &CScheduleView::signalSwitchPrePage);
    connect(m_graphicsView, &CAllDayEventWeekView::signalSwitchNextPage, this, &CScheduleView::signalSwitchNextPage);
}

/**
 * @brief CScheduleView::slotDeleteitem     快捷键删除日程
 */
void CScheduleView::slotDeleteitem()
{
    qCDebug(ClientLogger) << "Delete item slot called";
    //"delete"快捷键删除日程，因为只有一个点击选中日程所以全天或非全天只需要有一个删除就可以了
    m_graphicsView->slotDeleteItem();
    //因添加了对焦点选中item的快捷删除，添加对全天选中日程的删除
    m_alldaylist->slotDeleteItem();
}

void CScheduleView::slotCurrentScheduleDate(QDate date)
{
    qCDebug(ClientLogger) << "Current schedule date slot called with date:" << date;
    if (m_viewPos == ScheduleViewPos::DayPos) {
        qCDebug(ClientLogger) << "In day position, returning";
        return;
    }
    emit signalsCurrentScheduleDate(date);
}

void CScheduleView::slotScheduleShow(const bool isShow, const DSchedule::Ptr &out)
{
    // qCDebug(ClientLogger) << "Schedule show slot called, isShow:" << isShow;
    if (isShow) {
        qCDebug(ClientLogger) << "Showing schedule with ID:" << out->uid();
        QVariant variant;
        CalendarGlobalEnv::getGlobalEnv()->getValueByKey(DDECalendar::CursorPointKey, variant);
        QPoint pos22 = variant.value<QPoint>();
        //根据日程类型获取颜色
        CSchedulesColor gdColor = CScheduleDataManage::getScheduleDataManage()->getScheduleColorByType(
            out->scheduleTypeID());

        m_ScheduleRemindWidget->setData(out, gdColor);
        const auto rPos = this->mapFromGlobal(pos22);
        const int offsetPx = 15; // 逻辑像素偏移，与 rPos 同一坐标系
        //rPos 相对于 CScheduleView，边界判断也用 CScheduleView 自身宽度，
        //避免日视图右侧有迷你日历时浮窗超出视图右边界被裁剪
        const int popupW = m_ScheduleRemindWidget->width();
        const int popupH = m_ScheduleRemindWidget->height();
        //箭头垂直居中，计算浮窗上下边界以防止纵向溢出
        const int arrowY = (popupH - m_ScheduleRemindWidget->arrowWidth()) / 2;
        int showY = rPos.y();
        if (showY - arrowY < 0)
            showY = arrowY;
        else if (showY - arrowY + popupH > this->height())
            showY = this->height() - popupH + arrowY;

        if ((rPos.x() + popupW + offsetPx) > this->width()) {
            qCDebug(ClientLogger) << "Positioning widget to the right";
            m_ScheduleRemindWidget->setDirection(DArrowRectangle::ArrowRight);
            m_ScheduleRemindWidget->show(rPos.x() - offsetPx, showY);
        } else {
            qCDebug(ClientLogger) << "Positioning widget to the left";
            m_ScheduleRemindWidget->setDirection(DArrowRectangle::ArrowLeft);
            m_ScheduleRemindWidget->show(rPos.x() + offsetPx, showY);
        }
    } else {
        // qCDebug(ClientLogger) << "Hiding schedule widget";
        //记录浮窗位置用于隐藏后刷新阴影残留区域
        const QRect popupRect = m_ScheduleRemindWidget->geometry();
        m_ScheduleRemindWidget->hide();
        //清除日程条选中高亮状态并强制重绘，消除浮窗与日程条重合处的颜色割裂
        if (m_graphicsView)
            m_graphicsView->resetPressState();
        if (m_alldaylist)
            m_alldaylist->resetPressState();
        //刷新浮窗周围区域以清除阴影/模糊残留
        this->update(popupRect.adjusted(-20, -20, 20, 20));
    }
}

void CScheduleView::slotUpdatePaint(const int topM)
{
    qCDebug(ClientLogger) << "Update paint slot called with topMargin:" << topM;
    m_topMargin = topM;
    update();
}

void CScheduleView::slotUpdateScene()
{
    qCDebug(ClientLogger) << "Update scene slot called";
    m_graphicsView->slotUpdateScene();
    m_alldaylist->slotUpdateScene();
}

/**
 * @brief CScheduleView::slotSwitchView     焦点切换到某个视图
 * @param viewtype
 */
void CScheduleView::slotSwitchView(const QDate &focusDate, CWeekDayGraphicsview::ViewType viewtype, bool setItemFocus)
{
    qCDebug(ClientLogger) << "Switch view slot called with date:" << focusDate << "viewtype:" << viewtype << "setItemFocus:" << setItemFocus;
    if (viewtype == CWeekDayGraphicsview::ALLDayView) {
        qCDebug(ClientLogger) << "Switching to all day view";
        m_alldaylist->setCurrentFocusItem(focusDate, setItemFocus);
        m_alldaylist->setFocus(Qt::TabFocusReason);
    } else {
        qCDebug(ClientLogger) << "Switching to regular view";
        m_graphicsView->setCurrentFocusItem(focusDate, setItemFocus);
        m_graphicsView->setFocus(Qt::TabFocusReason);
    }
}

/**
 * @brief CScheduleView::updateSchedule         更新日程显示
 */
void CScheduleView::updateSchedule()
{
    qCDebug(ClientLogger) << "Updating schedule";
    //获取一个月的日程信息
    m_graphicsView->clearSchedule();
    DSchedule::List allInfo;
    DSchedule::List nonAllInfo;

    QMap<QDate, DSchedule::List>::const_iterator _iterator = m_showSchedule.constBegin();
    for (; _iterator != m_showSchedule.constEnd(); ++_iterator) {
        for (int i = 0; i < _iterator->size(); ++i) {
            if (_iterator.value().at(i)->allDay()) {
                //过滤
                if (!containsScheduleInstance(allInfo, _iterator.value().at(i))) {
                    // qCDebug(ClientLogger) << "Adding all-day schedule with ID:" << _iterator.value().at(i)->uid();
                    allInfo.append(_iterator.value().at(i));
                }
            } else {
                //过滤
                if (!containsScheduleInstance(nonAllInfo, _iterator.value().at(i))) {
                    // qCDebug(ClientLogger) << "Adding non-all-day schedule with ID:" << _iterator.value().at(i)->uid();
                    nonAllInfo.append(_iterator.value().at(i));
                }
            }
        }
    }
    qCDebug(ClientLogger) << "Setting all-day info with" << allInfo.size() << "schedules";
    m_alldaylist->setInfo(allInfo);
    qCDebug(ClientLogger) << "Setting non-all-day info with" << nonAllInfo.size() << "schedules";
    m_graphicsView->setInfo(nonAllInfo);
    updateAllday();
    m_graphicsView->updateInfo();
    m_graphicsView->update();
    m_graphicsView->scene()->update();
}

void CScheduleView::updateAllday()
{
    qCDebug(ClientLogger) << "Updating all day view";
    m_alldaylist->updateInfo();
    update();
    m_graphicsView->resize(m_graphicsView->width(), this->height() - m_alldaylist->height());
}

int CScheduleView::scheduleViewHeight()
{
    qCDebug(ClientLogger) << "Calculating schedule view height";
    qreal mHeight = 0;

    if (m_viewPos == ScheduleViewPos::DayPos) {
        mHeight = 24 * (0.0968 * height() + 0.5);
    } else {
        mHeight = 24 * (0.083 * height() + 0.5);
    }
    //现在最小高度为20;
    mHeight = mHeight < 500 ? 1035 : mHeight;
    int m_minTime = qRound((20.0 / mHeight) * 86400);
    m_graphicsView->setMinTime(m_minTime);
    qCDebug(ClientLogger) << "Calculated height:" << qRound(mHeight) << "minTime:" << m_minTime;
    return qRound(mHeight);
}
