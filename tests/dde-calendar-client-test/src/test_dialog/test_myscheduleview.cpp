// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_myscheduleview.h"

#include "../dialog_stub.h"

#include <QEvent>
#include <QApplication>
#include <QFont>
#include <QDate>
#include <QDateTime>

static DSchedule::Ptr createTestSchedule()
{
    DSchedule::Ptr schedule(new DSchedule());
    schedule->setSummary("Test Schedule");
    QDateTime dt = QDateTime::currentDateTime();
    schedule->setDtStart(dt);
    schedule->setDtEnd(dt.addDays(1));
    schedule->setAllDay(true);
    schedule->setLunar(false);
    schedule->setScheduleTypeID("1");
    return schedule;
}

test_myscheduleview::test_myscheduleview()
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleView = new CMyScheduleView(schedule);
}

test_myscheduleview::~test_myscheduleview()
{
    delete mScheduleView;
    mScheduleView = nullptr;
}

//CMyScheduleView constructor
TEST_F(test_myscheduleview, Constructor)
{
    DSchedule::Ptr schedule = createTestSchedule();
    CMyScheduleView view(schedule);
}

//void CMyScheduleView::setLabelTextColor(const int type)
TEST_F(test_myscheduleview, setLabelTextColor)
{
    mScheduleView->setLabelTextColor(1);
    mScheduleView->setLabelTextColor(2);
}

//void CMyScheduleView::setPaletteTextColor(QWidget *widget, QColor textColor)
TEST_F(test_myscheduleview, setPaletteTextColor)
{
    QWidget *widget = new QWidget();
    mScheduleView->setPaletteTextColor(widget, QColor(255, 0, 0));
    mScheduleView->setPaletteTextColor(nullptr, QColor(255, 0, 0));
    delete widget;
}

//void CMyScheduleView::setSchedules(const DSchedule::Ptr &schduleInfo)
TEST_F(test_myscheduleview, setSchedules)
{
    DSchedule::Ptr schedule = createTestSchedule();
    schedule->setSummary("Updated Schedule");
    mScheduleView->setSchedules(schedule);
}

//QString CMyScheduleView::getDataByFormat(const QDate &date, QString format)
TEST_F(test_myscheduleview, getDataByFormat)
{
    QDate date = QDate::currentDate();
    QString result = mScheduleView->getDataByFormat(date, "yyyy-MM-dd");
    EXPECT_FALSE(result.isEmpty());
}

//void CMyScheduleView::updateDialogIcon()
TEST_F(test_myscheduleview, updateDialogIcon)
{
    mScheduleView->updateDialogIcon();
}

//void CMyScheduleView::updateDateTimeFormat()
TEST_F(test_myscheduleview, updateDateTimeFormat)
{
    mScheduleView->updateDateTimeFormat();
}

//void CMyScheduleView::updateFormat()
TEST_F(test_myscheduleview, updateFormat)
{
    mScheduleView->updateFormat();
}

//void CMyScheduleView::slotAutoFeed(const QFont &font)
TEST_F(test_myscheduleview, slotAutoFeed)
{
    QFont font;
    mScheduleView->slotAutoFeed(font);
}

//void CMyScheduleView::slotBtClick(int buttonIndex, const QString &buttonName)
TEST_F(test_myscheduleview, slotBtClick)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    mScheduleView->slotBtClick(1, "edit");
}

//FontChange
TEST_F(test_myscheduleview, FontChange)
{
    QEvent event(QEvent::FontChange);
    QApplication::sendEvent(mScheduleView, &event);
}

//void CMyScheduleView::initUI()
TEST_F(test_myscheduleview, initUI)
{
    mScheduleView->initUI();
}

//void CMyScheduleView::initConnection()
TEST_F(test_myscheduleview, initConnection)
{
    mScheduleView->initConnection();
}

//void CMyScheduleView::slotAccountStateChange()
TEST_F(test_myscheduleview, slotAccountStateChange)
{
    mScheduleView->slotAccountStateChange();
}

// PMS383739: Long schedule text should enable scrollbar (ScrollBarAsNeeded) and set content margins
TEST_F(test_myscheduleview, slotAutoFeed_LongText_EnableScroll)
{
    DSchedule::Ptr schedule(new DSchedule());
    QString longText = QStringLiteral("这是一段非常长的日程描述文本用于测试当日程描述内容超出显示区域时是否能够正确启用滚动条功能需要超过最大行数限制才能触发溢出逻辑所以这里需要足够长的文字来确保文本会换行成多行从而超出kMaxContentHeight限制");
    schedule->setSummary(longText);
    QDateTime dt = QDateTime::currentDateTime();
    schedule->setDtStart(dt);
    schedule->setDtEnd(dt.addDays(1));
    schedule->setAllDay(true);
    schedule->setLunar(false);
    schedule->setScheduleTypeID("1");

    mScheduleView->setSchedules(schedule);

    // slotAutoFeed 按 m_scheduleLabel 的 contentsRect 宽度逐字符换行,对话框未 show 时
    // 该宽度取决于环境布局几何与字体度量,CI 上可能整段只折成少数几行而不触发溢出。
    // 固定一个足够窄的换行宽度,保证任意字体下都换出超过 kMaxContentHeight(100)/行高 的行数。
    mScheduleView->m_scheduleLabel->setFixedWidth(60);

    QFont font;
    mScheduleView->slotAutoFeed(font);

    // When content overflows, scrollbar should be enabled
    EXPECT_EQ(mScheduleView->area->verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    // Content margins should be (0, 8, 0, 8) when overflowing
    QMargins margins = mScheduleView->m_scheduleLabel->contentsMargins();
    EXPECT_EQ(margins.top(), 8);
    EXPECT_EQ(margins.bottom(), 8);
    // Label height should be full content height, not clamped to kMaxContentHeight(100)
    EXPECT_GT(mScheduleView->m_scheduleLabel->height(), 100);
}

// PMS383739: Short schedule text should keep scrollbar off (ScrollBarAlwaysOff) and zero margins
TEST_F(test_myscheduleview, slotAutoFeed_ShortText_NoScroll)
{
    QFont font;
    mScheduleView->slotAutoFeed(font);

    // When content fits, scrollbar should be off
    EXPECT_EQ(mScheduleView->area->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    // Content margins should be (0, 0, 0, 0) when not overflowing
    QMargins margins = mScheduleView->m_scheduleLabel->contentsMargins();
    EXPECT_EQ(margins.top(), 0);
    EXPECT_EQ(margins.bottom(), 0);
}
