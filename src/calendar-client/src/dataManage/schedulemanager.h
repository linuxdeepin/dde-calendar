// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef SCHEDULEMANAGER_H
#define SCHEDULEMANAGER_H

#include "accountmanager.h"
#include "dschedulequerypar.h"
#include "lunarmanager.h"
#include <QObject>
#include <QSet>

class ScheduleManager : public QObject
{
    Q_OBJECT
public:
    explicit ScheduleManager(QObject *parent = nullptr);

    static ScheduleManager* getInstace();

    //获取一年的所有日程
    QMap<QDate, DSchedule::List> getAllScheduleMap();
    //根据起始时间和结束时间获取日程
    QMap<QDate, DSchedule::List> getScheduleMap(const QDate &startDate, const QDate &stopDate) const;
    //获取所有的搜索到的日程（按日期分类）
    QMap<QDate, DSchedule::List> getAllSearchedScheduleMap();
    //获取所有搜索到的日程
    DSchedule::List getAllSearchedScheduleList();

    //获取所有有日程的时间
    QSet<QDate> getAllScheduleDate();
    //获取所有有被搜索日程的时间
    QSet<QDate> getAllSearchedScheduleDate();
    //获取某一天的日程
    DSchedule::List getScheduleByDay(QDate);

    //根据日程id获取日程类型
    DScheduleType::Ptr getAccountByScheduleId(const QString& id);
    DScheduleType::Ptr getScheduleTypeByScheduleId(const QString& id);

    //搜索日程
    void searchSchedule(const QString &key, const QDateTime &startTime, const QDateTime &endTime);
    //带完整查询参数（最大结果数、对象类型）与账户类型过滤的搜索（旧的非分页路径，保留兼容）
    void searchSchedule(const DScheduleQueryPar::Ptr &query, const QSet<DAccount::Type> &selectedAccountTypes);
    //分页搜索：第一页加载后，滚动到底部调用 loadNextSearchPage 继续取下一页
    void searchSchedulePage(const DScheduleQueryPar::Ptr &query,
                            const QSet<DAccount::Type> &selectedAccountTypes,
                            const QSet<QString> &selectedAccountIds);
    void loadNextSearchPage();
    void cancelSearchPage();
    bool isSearchPageLoading() const;
    bool hasMoreSearchPages() const;
    //清空搜索的日程
    void clearSearchSchedule();

    //过滤条件变化后立即刷新已缓存的搜索结果
    void refreshSearchScheduleAfterFilterChange();

    //重置一年的日程信息
    void resetSchedule(int year);
    void resetSchedule(const QDateTime& start, const QDateTime& end);

signals:
    //日程数据更新信号
    void signalScheduleUpdate();
    //被搜索日程数据更新信号
    void signalSearchScheduleUpdate();
    //分页搜索结果：page 为本页新增结果，hasMore 表示后面可能还有下一页，reset 表示这是新一轮搜索的第一页
    void signalSearchPageLoaded(const QMap<QDate, DSchedule::List> &page, bool hasMore, bool reset);

public slots:
    //日程数据更新事件
    void slotScheduleUpdate();
    void slotSearchUpdate();

private:
    void initconnect();

    //更新日程
    void updateSchedule();
    //更新被搜索的日程
    void updateSearchSchedule();

    struct SearchPageEntry {
        QDate date;
        DSchedule::Ptr schedule;
        QString accountId;
        bool visible = true;
    };
    struct SearchAccountPage {
        QString accountId;
        DAccount::Type accountType = DAccount::Account_Local;
        QMap<QDate, DSchedule::List> normalSchedules;
        QMap<QDate, DSchedule::List> staticSchedules;
        DSchedule::List recurringSchedules;
        bool normalCountReachedLimit = false;
    };
    struct RecurringSearchSource {
        DSchedule::Ptr schedule;
        QString accountId;
        DAccount::Type accountType = DAccount::Account_Local;
        QDateTime nextFrom;
        QVector<SearchPageEntry> buffer;
        int bufferIndex = 0;
        bool done = false;
    };
    struct SearchPageRequest {
        quint64 generation = 0;
        int pending = 0;
        bool dispatching = true;
        QVector<SearchAccountPage> pages;
    };

    static bool searchPageEntryLess(const SearchPageEntry &left, const SearchPageEntry &right);
    void dispatchSearchPage(bool reset);
    void finishSearchPage(const QSharedPointer<SearchPageRequest> &request, bool reset);
    void emitSearchPageFromPending(bool reset);
    void ensureRecurringBuffers();
    void refillRecurringSource(RecurringSearchSource &source);
    bool hasRecurringWork() const;

private:
    QMap<QDate, DSchedule::List> m_scheduleMap;     //一年的日程数据
    QMap<QDate, DSchedule::List> m_searchScheduleMap;   //被搜索的日程数据
    DScheduleQueryPar::Ptr m_searchQuery;   //上一次搜索的条件

    bool m_pagedSearchActive = false;
    bool m_searchPageLoading = false;
    bool m_searchHasMore = false;
    quint64 m_searchPageGeneration = 0;
    QSet<DAccount::Type> m_pagedAccountTypes;
    QSet<QString> m_pagedAccountIds;
    DScheduleQueryPar::Ptr m_pagedBaseQuery;
    QDateTime m_pagedCursorStart;
    QString m_pagedCursorId;
    QString m_pagedCursorAccountId;
    QVector<SearchPageEntry> m_pagedNormalEntries;
    QVector<SearchPageEntry> m_pagedStaticEntries;
    QVector<RecurringSearchSource> m_pagedRecurringSources;
    bool m_pagedNormalFetchHasMore = false;

    LunarManager m_lunarManager;
};
#define gScheduleManager ScheduleManager::getInstace()
#endif // SCHEDULEMANAGER_H
