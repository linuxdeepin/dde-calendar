// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_schedulesearchview.h"
#include "../third-party_stub/stub.h"
#include "../third-party_stub/addr_pri.h"
#include "../dialog_stub.h"
#include "dschedule.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QFocusEvent>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QEnterEvent>
#include <QFont>
#include <QColor>
#include <QPixmap>
#include <QTest>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QScrollBar>
#include <QWheelEvent>
#include <iostream>

static int g_loadNextSearchPageCalls = 0;

static void stub_loadNextSearchPage(void *)
{
    ++g_loadNextSearchPageCalls;
}

typedef void (*fptr_loadNextSearchPage)(void *);

class CountingSearchItem : public CScheduleSearchItem
{
public:
    int paintCount = 0;
    using CScheduleSearchItem::focusInEvent;
    using CScheduleSearchItem::focusOutEvent;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        ++paintCount;
        CScheduleSearchItem::paintEvent(event);
    }
};

static DSchedule::Ptr createTestSchedule()
{
    DSchedule::Ptr schedule(new DSchedule);
    schedule->setSummary("test schedule");
    schedule->setDtStart(QDateTime::currentDateTime());
    schedule->setDtEnd(QDateTime::currentDateTime().addSecs(3600));
    schedule->setScheduleTypeID("1");
    return schedule;
}

test_schedulesearchview::test_schedulesearchview()
{
}

test_schedulesearchview::~test_schedulesearchview()
{
}

void test_schedulesearchview::SetUp()
{
    mScheduleSearchItem = new CScheduleSearchItem();
    mScheduleSearchDateItem = new CScheduleSearchDateItem();
    mScheduleListWidget = new CScheduleListWidget();
    mScheduleSearchView = new CScheduleSearchView();
}

void test_schedulesearchview::TearDown()
{
    delete mScheduleSearchView;
    mScheduleSearchView = nullptr;
    delete mScheduleListWidget;
    mScheduleListWidget = nullptr;
    delete mScheduleSearchDateItem;
    mScheduleSearchDateItem = nullptr;
    delete mScheduleSearchItem;
    mScheduleSearchItem = nullptr;
}

// ==================== CScheduleSearchItem tests ====================

// Constructor
TEST_F(test_schedulesearchview, CScheduleSearchItem_Constructor)
{
    CScheduleSearchItem *item = new CScheduleSearchItem();
    delete item;
}

// void setBackgroundColor(QColor color1)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setBackgroundColor)
{
    mScheduleSearchItem->setBackgroundColor(QColor(255, 0, 0));
}

// void setText(QColor tColor, QFont font)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setText)
{
    QFont font;
    mScheduleSearchItem->setText(QColor(0, 0, 255), font);
}

// void setTimeC(QColor tColor, QFont font)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setTimeC)
{
    QFont font;
    mScheduleSearchItem->setTimeC(QColor(0, 255, 0), font);
}

// void setData(DSchedule::Ptr vScheduleInfo, QDate date)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setData)
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    EXPECT_EQ(schedule, mScheduleSearchItem->getData());
}

// const DSchedule::Ptr &getData() const
TEST_F(test_schedulesearchview, CScheduleSearchItem_getData)
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    const DSchedule::Ptr &result = mScheduleSearchItem->getData();
    EXPECT_EQ(result, schedule);
}

// void setRoundtype(int rtype)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setRoundtype)
{
    mScheduleSearchItem->setRoundtype(2);
}

// void setTheMe(int type)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setTheMe)
{
    mScheduleSearchItem->setTheMe(0);
    mScheduleSearchItem->setTheMe(2);
}

// void setDurationSize(QFont font)
TEST_F(test_schedulesearchview, CScheduleSearchItem_setDurationSize)
{
    QFont font;
    mScheduleSearchItem->setDurationSize(font);
}

// void slotEdit()
TEST_F(test_schedulesearchview, CScheduleSearchItem_slotEdit)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    mScheduleSearchItem->slotEdit();
}

// void slotDelete()
TEST_F(test_schedulesearchview, CScheduleSearchItem_slotDelete)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    QWidget parentWidget;
    CScheduleSearchItem *item = new CScheduleSearchItem(&parentWidget);
    DSchedule::Ptr schedule = createTestSchedule();
    item->setData(schedule, QDate::currentDate());
    item->slotDelete();
    delete item;
}

// void slotTimeFormatChanged(int value)
TEST_F(test_schedulesearchview, CScheduleSearchItem_slotTimeFormatChanged)
{
    mScheduleSearchItem->slotTimeFormatChanged(0);
    mScheduleSearchItem->slotTimeFormatChanged(1);
}

// void slotSchotCutClicked()
TEST_F(test_schedulesearchview, CScheduleSearchItem_slotSchotCutClicked)
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    mScheduleSearchItem->slotSchotCutClicked();
}

// void paintEvent(QPaintEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchItem_paintEvent)
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    mScheduleSearchItem->resize(200, 50);
    mScheduleSearchItem->show();
    QTest::qWait(50);
    mScheduleSearchItem->hide();
}

// void contextMenuEvent(QContextMenuEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_contextMenuEvent)
{
    Stub stub;
    calendarQMenuExecStub(stub);
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(10, 10));
    mScheduleSearchItem->contextMenuEvent(&event);
}

// void mouseDoubleClickEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_mouseDoubleClickEvent)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());
    QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mScheduleSearchItem->mouseDoubleClickEvent(&event);
}

// void mousePressEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_mousePressEvent)
{
    QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                      Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    mScheduleSearchItem->mousePressEvent(&event);
}

// void mouseReleaseEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_mouseReleaseEvent)
{
    QMouseEvent event(QEvent::MouseButtonRelease, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    mScheduleSearchItem->mouseReleaseEvent(&event);
}

// void enterEvent(QEvent *event) / enterEvent(QEnterEvent*)
TEST_F(test_schedulesearchview, CScheduleSearchItem_enterEvent)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QEnterEvent event(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
    mScheduleSearchItem->enterEvent(&event);
#else
    QEvent event(QEvent::Enter);
    mScheduleSearchItem->enterEvent(&event);
#endif
}

// void leaveEvent(QEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_leaveEvent)
{
    QEvent event(QEvent::Leave);
    mScheduleSearchItem->leaveEvent(&event);
}

// bool eventFilter(QObject *o, QEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchItem_eventFilter)
{
    QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mScheduleSearchItem->eventFilter(mScheduleSearchItem, &event);

    QEvent otherEvent(QEvent::None);
    mScheduleSearchItem->eventFilter(mScheduleSearchItem, &otherEvent);
}

// void focusInEvent(QFocusEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchItem_focusInEvent)
{
    QFocusEvent event(QEvent::FocusIn, Qt::TabFocusReason);
    mScheduleSearchItem->focusInEvent(&event);
}

// void focusOutEvent(QFocusEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchItem_focusOutEvent)
{
    QFocusEvent event(QEvent::FocusOut);
    mScheduleSearchItem->focusOutEvent(&event);
}

// void keyPressEvent(QKeyEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchItem_keyPressEvent)
{
    Stub stub;
    calendarDDialogExecStub(stub);
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchItem->setData(schedule, QDate::currentDate());

    QKeyEvent returnEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    mScheduleSearchItem->keyPressEvent(&returnEvent);

    QKeyEvent altMEvent(QEvent::KeyPress, Qt::Key_M, Qt::AltModifier);
    mScheduleSearchItem->keyPressEvent(&altMEvent);
}

TEST_F(test_schedulesearchview, CScheduleSearchItem_FocusChangesStillRepaint)
{
    CountingSearchItem item;
    item.setData(createTestSchedule(), QDate::currentDate());
    item.resize(200, 50);
    item.show();
    QTest::qWait(50);

    const int beforeFocus = item.paintCount;
    QFocusEvent focusIn(QEvent::FocusIn, Qt::TabFocusReason);
    item.focusInEvent(&focusIn);
    QCoreApplication::processEvents();
    QTest::qWait(20);
    EXPECT_GT(item.paintCount, beforeFocus);

    const int beforeFocusOut = item.paintCount;
    QFocusEvent focusOut(QEvent::FocusOut, Qt::TabFocusReason);
    item.focusOutEvent(&focusOut);
    QCoreApplication::processEvents();
    QTest::qWait(20);
    EXPECT_GT(item.paintCount, beforeFocusOut);
}

TEST_F(test_schedulesearchview, CScheduleSearchItem_DoesNotRepaintContinuously)
{
    CountingSearchItem item;
    item.setData(createTestSchedule(), QDate::currentDate());
    item.resize(200, 50);
    item.show();
    QTest::qWait(100);
    const int paintsAfterShow = item.paintCount;
    QTest::qWait(100);
    EXPECT_LE(item.paintCount - paintsAfterShow, 1)
        << "search row self-triggered a repaint loop";
    item.hide();
}

// ==================== CScheduleSearchView tests ====================

// Constructor
TEST_F(test_schedulesearchview, CScheduleSearchView_Constructor)
{
    CScheduleSearchView *view = new CScheduleSearchView();
    delete view;
}

// void setTheMe(int type)
TEST_F(test_schedulesearchview, CScheduleSearchView_setTheMe)
{
    mScheduleSearchView->setTheMe(0);
    mScheduleSearchView->setTheMe(2);
}

// void clearSearch()
TEST_F(test_schedulesearchview, CScheduleSearchView_clearSearch)
{
    mScheduleSearchView->clearSearch();
}

// void setMaxWidth(const int w)
TEST_F(test_schedulesearchview, CScheduleSearchView_setMaxWidth)
{
    mScheduleSearchView->setMaxWidth(300);
}

// bool getHasScheduleShow()
TEST_F(test_schedulesearchview, CScheduleSearchView_getHasScheduleShow)
{
    mScheduleSearchView->getHasScheduleShow();
}

// bool getScheduleStatus()
TEST_F(test_schedulesearchview, CScheduleSearchView_getScheduleStatus)
{
    mScheduleSearchView->getScheduleStatus();
}

// void deleteSchedule()
TEST_F(test_schedulesearchview, CScheduleSearchView_deleteSchedule)
{
    mScheduleSearchView->deleteSchedule();
}

// void slotsetSearch(QString str)
TEST_F(test_schedulesearchview, CScheduleSearchView_slotsetSearch)
{
    mScheduleSearchView->slotsetSearch("test");
}

// void slotSelectSchedule(const DSchedule::Ptr &scheduleInfo)
TEST_F(test_schedulesearchview, CScheduleSearchView_slotSelectSchedule)
{
    DSchedule::Ptr schedule = createTestSchedule();
    mScheduleSearchView->slotSelectSchedule(schedule);
}

// void updateSearch()
TEST_F(test_schedulesearchview, CScheduleSearchView_updateSearch)
{
    mScheduleSearchView->updateSearch();
}

// void slotSelectCurrentItem(CScheduleSearchItem *item, bool itemFocusOut)
TEST_F(test_schedulesearchview, CScheduleSearchView_slotSelectCurrentItem)
{
    mScheduleSearchView->slotSelectCurrentItem(nullptr, false);
}

// void slotListWidgetClicked()
TEST_F(test_schedulesearchview, CScheduleSearchView_slotListWidgetClicked)
{
    mScheduleSearchView->slotListWidgetClicked();
}

// void slotScearedScheduleUpdate()
TEST_F(test_schedulesearchview, CScheduleSearchView_slotScearedScheduleUpdate)
{
    mScheduleSearchView->slotScearedScheduleUpdate();
}

// void resizeEvent(QResizeEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchView_resizeEvent)
{
    mScheduleSearchView->resize(400, 300);
    QResizeEvent event(QSize(400, 300), QSize(200, 200));
    mScheduleSearchView->resizeEvent(&event);
}

// void mousePressEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchView_mousePressEvent)
{
    QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mScheduleSearchView->mousePressEvent(&event);
}

// void keyPressEvent(QKeyEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchView_keyPressEvent)
{
    QKeyEvent upEvent(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
    mScheduleSearchView->keyPressEvent(&upEvent);

    QKeyEvent downEvent(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    mScheduleSearchView->keyPressEvent(&downEvent);
}

// void focusInEvent(QFocusEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchView_focusInEvent)
{
    QFocusEvent event(QEvent::FocusIn, Qt::TabFocusReason);
    mScheduleSearchView->focusInEvent(&event);
}

// ==================== createItemWidget coverage tests ====================
// Cover createItemWidget(QDate) and createItemWidget(DSchedule::Ptr, QDate, int)
// by populating m_vlistData directly and calling updateDateShow()

// Single schedule -> createItemWidget(DSchedule::Ptr, QDate, 1)
TEST_F(test_schedulesearchview, CScheduleSearchView_updateDateShow_singleSchedule)
{
    Stub stub;
    calendarDDialogExecStub(stub);

    DSchedule::Ptr schedule = createTestSchedule();
    QDate testDate = QDate::currentDate();
    schedule->setDtStart(QDateTime(testDate, QTime(10, 0)));
    schedule->setDtEnd(QDateTime(testDate, QTime(11, 0)));

    DSchedule::List list;
    list.append(schedule);
    mScheduleSearchView->m_vlistData[testDate] = list;

    mScheduleSearchView->updateDateShow();
    mScheduleSearchView->m_vlistData.clear();
}

// Two schedules -> createItemWidget(DSchedule::Ptr, QDate, 3) + (..., 2)
TEST_F(test_schedulesearchview, CScheduleSearchView_updateDateShow_twoSchedules)
{
    Stub stub;
    calendarDDialogExecStub(stub);

    QDate testDate = QDate::currentDate();
    DSchedule::Ptr sched1 = createTestSchedule();
    sched1->setDtStart(QDateTime(testDate, QTime(10, 0)));
    sched1->setDtEnd(QDateTime(testDate, QTime(11, 0)));
    DSchedule::Ptr sched2 = createTestSchedule();
    sched2->setSummary("second schedule");
    sched2->setDtStart(QDateTime(testDate, QTime(14, 0)));
    sched2->setDtEnd(QDateTime(testDate, QTime(15, 0)));

    DSchedule::List list;
    list.append(sched1);
    list.append(sched2);
    mScheduleSearchView->m_vlistData[testDate] = list;

    mScheduleSearchView->updateDateShow();
    mScheduleSearchView->m_vlistData.clear();
}

// Three+ schedules -> createItemWidget(DSchedule::Ptr, QDate, 3) + (..., 0) + (..., 2)
TEST_F(test_schedulesearchview, CScheduleSearchView_updateDateShow_threeSchedules)
{
    Stub stub;
    calendarDDialogExecStub(stub);

    QDate testDate = QDate::currentDate();
    DSchedule::List list;
    for (int i = 0; i < 3; ++i) {
        DSchedule::Ptr s = createTestSchedule();
        s->setSummary(QString("schedule %1").arg(i));
        s->setDtStart(QDateTime(testDate, QTime(8 + i, 0)));
        s->setDtEnd(QDateTime(testDate, QTime(9 + i, 0)));
        list.append(s);
    }
    mScheduleSearchView->m_vlistData[testDate] = list;

    mScheduleSearchView->updateDateShow();
    mScheduleSearchView->m_vlistData.clear();
}

// Cover no-results branch (empty m_vlistData)
TEST_F(test_schedulesearchview, CScheduleSearchView_updateDateShow_noResults)
{
    Stub stub;
    calendarDDialogExecStub(stub);

    mScheduleSearchView->updateDateShow();
}

// Paged rendering must not keep one live QWidget child per result row.
// Thousands of setItemWidget children make Qt walk the full sibling list on
// every repaint (QWidgetPrivate::subtractOpaqueSiblings), which is the remote
// scroll-stall root cause. Only the visible neighborhood should be materialized.
TEST_F(test_schedulesearchview, PagedSearchResetWithOverlappingDatesKeepsDateHeaders)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;
    mScheduleSearchView->m_searchFirstPagePending = false;
    mScheduleSearchView->m_searchHasMore = false;

    QMap<QDate, DSchedule::List> page;
    const QDate firstDate(2030, 1, 1);
    const QDate secondDate(2030, 1, 2);
    page[firstDate].append(createTestSchedule());
    page[firstDate].append(createTestSchedule());
    page[secondDate].append(createTestSchedule());

    mScheduleSearchView->slotSearchPageLoaded(page, false, true);
    QCoreApplication::processEvents();
    ASSERT_EQ(mScheduleSearchView->m_dateGroups.size(), 2);
    ASSERT_TRUE(mScheduleSearchView->m_dateGroups.contains(firstDate));
    ASSERT_TRUE(mScheduleSearchView->m_dateGroups.contains(secondDate));

    // A new search with the same date groups must rebuild headers instead of
    // reusing the previous page's m_dateGroups while it is still populated.
    mScheduleSearchView->slotSearchPageLoaded(page, false, true);
    QCoreApplication::processEvents();
    EXPECT_EQ(mScheduleSearchView->m_dateGroups.size(), 2)
        << "reset with overlapping dates dropped date group records";
    EXPECT_TRUE(mScheduleSearchView->m_dateGroups.contains(firstDate));
    EXPECT_TRUE(mScheduleSearchView->m_dateGroups.contains(secondDate));
}

TEST_F(test_schedulesearchview, PagedSearchEmptyResetClearsPreviousResults)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;
    mScheduleSearchView->m_searchFirstPagePending = false;
    mScheduleSearchView->m_searchHasMore = false;

    QMap<QDate, DSchedule::List> page;
    const QDate date(2030, 1, 1);
    page[date].append(createTestSchedule());
    mScheduleSearchView->slotSearchPageLoaded(page, false, true);
    QCoreApplication::processEvents();
    ASSERT_EQ(mScheduleSearchView->m_dateGroups.size(), 1);
    ASSERT_FALSE(mScheduleSearchView->m_pagedScheduleRows.isEmpty());

    mScheduleSearchView->slotSearchPageLoaded(QMap<QDate, DSchedule::List>(), false, true);
    QCoreApplication::processEvents();

    EXPECT_TRUE(mScheduleSearchView->m_dateGroups.isEmpty())
        << "empty reset left previous date groups in the model";
    EXPECT_TRUE(mScheduleSearchView->m_pagedScheduleRows.isEmpty())
        << "empty reset left previous schedule rows in the model";
    EXPECT_FALSE(mScheduleSearchView->hasScheduleShow)
        << "empty reset kept the previous non-empty state";
    EXPECT_EQ(1, mScheduleSearchView->m_gradientItemList->count())
        << "empty reset should replace old rows with one empty-state item";
}

TEST_F(test_schedulesearchview, PagedSearchKeepsWidgetCountBounded)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;
    mScheduleSearchView->m_searchHasMore = false;

    const QDate baseDate(2030, 1, 1);
    int maxLiveWidgets = 0;
    qint64 maxPageMs = 0;
    QElapsedTimer totalTimer;
    totalTimer.start();
    for (int pageNo = 0; pageNo < 6; ++pageNo) {
        QMap<QDate, DSchedule::List> page;
        for (int i = 0; i < 500; ++i) {
            const int absoluteIndex = pageNo * 500 + i;
            const QDate date = baseDate.addDays(absoluteIndex / 7);
            DSchedule::Ptr schedule(new DSchedule);
            schedule->setSummary(QStringLiteral("schedule %1").arg(absoluteIndex));
            schedule->setDtStart(QDateTime(date, QTime(9, 0)));
            schedule->setDtEnd(QDateTime(date, QTime(10, 0)));
            schedule->setScheduleTypeID(QStringLiteral("1"));
            page[date].append(schedule);
        }

        QElapsedTimer pageTimer;
        pageTimer.start();
        mScheduleSearchView->slotSearchPageLoaded(page, false, pageNo == 0);
        const qint64 appendMs = pageTimer.elapsed();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        const qint64 pageMs = pageTimer.elapsed();

        const int liveScheduleWidgets = mScheduleSearchView->findChildren<CScheduleSearchItem *>().size();
        const int liveDateWidgets = mScheduleSearchView->findChildren<CScheduleSearchDateItem *>().size();
        maxLiveWidgets = qMax(maxLiveWidgets, liveScheduleWidgets);
        maxPageMs = qMax(maxPageMs, pageMs);
        std::cout << "[paged-render-perf] page=" << pageNo
                  << " live_widgets=" << liveScheduleWidgets
                  << " live_date_widgets=" << liveDateWidgets
                  << " append_ms=" << appendMs
                  << " page_ms=" << pageMs << std::endl;
        EXPECT_LE(liveScheduleWidgets, 80)
            << "page " << pageNo << " left too many live schedule widgets";
        EXPECT_GT(liveDateWidgets, 0)
            << "page " << pageNo << " has no materialized date headers";
    }
    EXPECT_EQ(3000, mScheduleSearchView->m_pagedScheduleRows.size());
    const int expectedDateGroups = (2999 / 7) + 1;
    EXPECT_EQ(3000 + expectedDateGroups, mScheduleSearchView->m_gradientItemList->count());
    mScheduleSearchView->m_gradientItemList->verticalScrollBar()->setValue(
        mScheduleSearchView->m_gradientItemList->verticalScrollBar()->maximum());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    const int scrolledWidgets = mScheduleSearchView->findChildren<CScheduleSearchItem *>().size();
    const int scrolledDateWidgets = mScheduleSearchView->findChildren<CScheduleSearchDateItem *>().size();
    std::cout << "[paged-render-perf] max_live_widgets=" << maxLiveWidgets
              << " max_page_ms=" << maxPageMs
              << " scrolled_live_widgets=" << scrolledWidgets
              << " scrolled_date_widgets=" << scrolledDateWidgets
              << " total_ms=" << totalTimer.elapsed() << std::endl;
    EXPECT_GT(scrolledWidgets, 0);
    EXPECT_GT(scrolledDateWidgets, 0);
    EXPECT_LE(scrolledWidgets, 80);
    EXPECT_LT(maxPageMs, 500);

    // Repeated top/bottom scrolling must recycle widgets without leaks or
    // dangling pointers.
    const int topValue = mScheduleSearchView->m_gradientItemList->verticalScrollBar()->minimum();
    const int bottomValue = mScheduleSearchView->m_gradientItemList->verticalScrollBar()->maximum();
    for (int i = 0; i < 10; ++i) {
        mScheduleSearchView->m_gradientItemList->verticalScrollBar()->setValue(
            i % 2 == 0 ? topValue : bottomValue);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        const int liveWidgets = mScheduleSearchView->findChildren<CScheduleSearchItem *>().size();
        EXPECT_GT(liveWidgets, 0);
        EXPECT_LE(liveWidgets, 80);
    }
}

TEST_F(test_schedulesearchview, PagedKeyboardNavigationStaysOnLastRow)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;
    mScheduleSearchView->m_searchHasMore = false;

    const QDate date = QDate::currentDate();
    QMap<QDate, DSchedule::List> page;
    for (int i = 0; i < 5; ++i) {
        DSchedule::Ptr schedule(new DSchedule);
        schedule->setSummary(QStringLiteral("keyboard %1").arg(i));
        schedule->setDtStart(QDateTime(date, QTime(9 + i, 0)));
        schedule->setDtEnd(QDateTime(date, QTime(10 + i, 0)));
        schedule->setScheduleTypeID(QStringLiteral("1"));
        page[date].append(schedule);
    }
    mScheduleSearchView->slotSearchPageLoaded(page, false, true);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

    QFocusEvent focusEvent(QEvent::FocusIn, Qt::TabFocusReason);
    mScheduleSearchView->focusInEvent(&focusEvent);
    QCoreApplication::processEvents();
    ASSERT_NE(nullptr, mScheduleSearchView->m_selectItem);

    for (int i = 0; i < 10; ++i) {
        QKeyEvent downEvent(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        mScheduleSearchView->keyPressEvent(&downEvent);
        QCoreApplication::processEvents();
    }

    ASSERT_NE(nullptr, mScheduleSearchView->m_selectItem);
    QListWidgetItem *selectedRow = mScheduleSearchView->m_widgetRows.value(
        mScheduleSearchView->m_selectItem, nullptr);
    ASSERT_NE(nullptr, selectedRow);
    EXPECT_EQ(mScheduleSearchView->m_gradientItemList->row(selectedRow),
              mScheduleSearchView->m_gradientItemList->count() - 1);
    EXPECT_LE(mScheduleSearchView->findChildren<CScheduleSearchItem *>().size(), 80);
}

TEST_F(test_schedulesearchview, PagedSearchDoesNotAutoLoadOnProgrammaticScroll)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;

    Stub stub;
    stub.set((fptr_loadNextSearchPage)(&ScheduleManager::loadNextSearchPage), stub_loadNextSearchPage);
    g_loadNextSearchPageCalls = 0;

    const QDate baseDate(2030, 1, 1);
    QMap<QDate, DSchedule::List> firstPage;
    for (int i = 0; i < 500; ++i) {
        const QDate date = baseDate.addDays(i / 10);
        DSchedule::Ptr schedule(new DSchedule);
        schedule->setSummary(QStringLiteral("auto-load %1").arg(i));
        schedule->setDtStart(QDateTime(date, QTime(9, 0)));
        schedule->setDtEnd(QDateTime(date, QTime(10, 0)));
        schedule->setScheduleTypeID(QStringLiteral("1"));
        firstPage[date].append(schedule);
    }
    mScheduleSearchView->slotSearchPageLoaded(firstPage, true, true);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

    QScrollBar *bar = mScheduleSearchView->m_gradientItemList->verticalScrollBar();
    bar->setValue(bar->maximum());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    EXPECT_EQ(0, g_loadNextSearchPageCalls)
        << "programmatic scrollbar changes must not load another page";

    // Explicit user action at the bottom still triggers the next page.
    bar->triggerAction(QAbstractSlider::SliderToMaximum);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    EXPECT_EQ(1, g_loadNextSearchPageCalls);

    QMap<QDate, DSchedule::List> nextPage;
    for (int i = 0; i < 500; ++i) {
        const QDate date = baseDate.addDays(50 + i / 10);
        DSchedule::Ptr schedule(new DSchedule);
        schedule->setSummary(QStringLiteral("next %1").arg(i));
        schedule->setDtStart(QDateTime(date, QTime(9, 0)));
        schedule->setDtEnd(QDateTime(date, QTime(10, 0)));
        schedule->setScheduleTypeID(QStringLiteral("1"));
        nextPage[date].append(schedule);
    }
    mScheduleSearchView->slotSearchPageLoaded(nextPage, true, false);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 150);
    EXPECT_EQ(1, g_loadNextSearchPageCalls)
        << "appending a page must not feed back into another page load";

    // A real wheel event at the bottom remains a valid user trigger.
    bar->setValue(bar->maximum());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    EXPECT_EQ(1, g_loadNextSearchPageCalls);
    QWheelEvent wheelEvent(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0),
                           QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                           Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(mScheduleSearchView->m_gradientItemList->viewport(), &wheelEvent);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    EXPECT_EQ(2, g_loadNextSearchPageCalls);
}

TEST_F(test_schedulesearchview, PagedOnePerDateKeepsHeadersAtBottom)
{
    mScheduleSearchView->resize(400, 600);
    mScheduleSearchView->setMaxWidth(400);
    mScheduleSearchView->show();
    QCoreApplication::processEvents();
    mScheduleSearchView->m_pagedSearchMode = true;
    mScheduleSearchView->m_searchHasMore = false;

    const QDate baseDate(2030, 1, 1);
    for (int pageNo = 0; pageNo < 6; ++pageNo) {
        QMap<QDate, DSchedule::List> page;
        for (int i = 0; i < 500; ++i) {
            const int absoluteIndex = pageNo * 500 + i;
            const QDate date = baseDate.addDays(absoluteIndex);
            DSchedule::Ptr schedule(new DSchedule);
            schedule->setSummary(QStringLiteral("one-per-date %1").arg(absoluteIndex));
            schedule->setDtStart(QDateTime(date, QTime(17, 0)));
            schedule->setDtEnd(QDateTime(date, QTime(17, 30)));
            schedule->setScheduleTypeID(QStringLiteral("1"));
            page[date].append(schedule);
        }
        mScheduleSearchView->slotSearchPageLoaded(page, false, pageNo == 0);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QScrollBar *bar = mScheduleSearchView->m_gradientItemList->verticalScrollBar();
        bar->setValue(bar->maximum());
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        const int dateWidgets = mScheduleSearchView->findChildren<CScheduleSearchDateItem *>().size();
        const int scheduleWidgets = mScheduleSearchView->findChildren<CScheduleSearchItem *>().size();
        EXPECT_GT(dateWidgets, 0) << "page " << pageNo;
        EXPECT_GT(scheduleWidgets, 0) << "page " << pageNo;
    }

    EXPECT_EQ(6000, mScheduleSearchView->m_gradientItemList->count());
    EXPECT_EQ(3000, mScheduleSearchView->m_pagedScheduleRows.size());
    const int dateWidgets = mScheduleSearchView->findChildren<CScheduleSearchDateItem *>().size();
    const int scheduleWidgets = mScheduleSearchView->findChildren<CScheduleSearchItem *>().size();
    EXPECT_GT(dateWidgets, 0);
    EXPECT_GT(scheduleWidgets, 0);
}

// ==================== CScheduleSearchDateItem tests ====================

// Constructor
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_Constructor)
{
    CScheduleSearchDateItem *item = new CScheduleSearchDateItem();
    delete item;
}

// void setBackgroundColor(QColor color1)
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_setBackgroundColor)
{
    mScheduleSearchDateItem->setBackgroundColor(QColor(255, 0, 0));
}

// void setText(QColor tColor, QFont font)
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_setText)
{
    QFont font;
    mScheduleSearchDateItem->setText(QColor(0, 0, 255), font);
}

// void setDate(QDate date)
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_setDate)
{
    mScheduleSearchDateItem->setDate(QDate::currentDate());
}

// void paintEvent(QPaintEvent *e)
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_paintEvent)
{
    mScheduleSearchDateItem->resize(200, 30);
    mScheduleSearchDateItem->show();
    QTest::qWait(50);
    mScheduleSearchDateItem->hide();
}

// void mousePressEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleSearchDateItem_mousePressEvent)
{
    QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mScheduleSearchDateItem->mousePressEvent(&event);
}

// ==================== CScheduleListWidget tests ====================

// Constructor
TEST_F(test_schedulesearchview, CScheduleListWidget_Constructor)
{
    CScheduleListWidget *widget = new CScheduleListWidget();
    delete widget;
}

// Destructor
TEST_F(test_schedulesearchview, CScheduleListWidget_Destructor)
{
    CScheduleListWidget *widget = new CScheduleListWidget();
    delete widget;
}

// void mousePressEvent(QMouseEvent *event)
TEST_F(test_schedulesearchview, CScheduleListWidget_mousePressEvent)
{
    QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mScheduleListWidget->mousePressEvent(&event);
}

// void paintEvent(QPaintEvent *e)
TEST_F(test_schedulesearchview, CScheduleListWidget_paintEvent)
{
    mScheduleListWidget->resize(200, 200);
    mScheduleListWidget->show();
    QTest::qWait(50);
    mScheduleListWidget->hide();
}
