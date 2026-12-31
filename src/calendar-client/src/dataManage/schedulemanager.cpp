// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "schedulemanager.h"
#include "commondef.h"
#include "dcaldavaccountstatus.h"
#include "configsettings.h"

namespace {

DScheduleType::Ptr scheduleTypeForAccount(const DSchedule::Ptr &schedule,
                                           const AccountItem::Ptr &account)
{
    if (schedule.isNull()) {
        return DScheduleType::Ptr();
    }
    if (!account.isNull()) {
        const DScheduleType::Ptr accountType = account->getScheduleTypeByID(schedule->scheduleTypeID());
        if (!accountType.isNull()) {
            return accountType;
        }
    }
    // Compatibility for snapshots where the account has not loaded its own type
    // metadata yet. The account-scoped lookup above is authoritative when the
    // two accounts happen to reuse the same type ID.
    return gAccountManager->getScheduleTypeByScheduleTypeId(schedule->scheduleTypeID());
}

bool isScheduleVisible(const DSchedule::Ptr &schedule,
                       const AccountItem::Ptr &account = AccountItem::Ptr())
{
    if (schedule.isNull()) {
        return false;
    }

    // 服务端显式标记的系统节假日不依赖类型元数据，避免类型加载未完成时漏过滤。
    if (schedule->isSystemFestival() && !gSetting->getShowFestivalSchedule()) {
        return false;
    }

    const DScheduleType::Ptr type = scheduleTypeForAccount(schedule, account);
    if (type.isNull()) {
        return true;
    }
    if (type->showState() != DScheduleType::Show) {
        return false;
    }
    //兼容旧版服务未携带显式节假日标记时的类型判断
    if (type->privilege() == DScheduleType::Privilege::None
        && !gSetting->getShowFestivalSchedule()) {
        return false;
    }
    return true;
}

DSchedule::List visibleSchedules(const DSchedule::List &schedules,
                                 const AccountItem::Ptr &account = AccountItem::Ptr())
{
    DSchedule::List visible;
    for (const DSchedule::Ptr &schedule : schedules) {
        if (isScheduleVisible(schedule, account)) {
            visible.append(schedule);
        }
    }
    return visible;
}

/**
 * Merge visible schedules from every valid account into a target map.
 * CalDAV schedules receive their account color before being exposed to views.
 */
template<typename ScheduleMapGetter>
void mergeAccountSchedules(QMap<QDate, DSchedule::List> &target,
                           ScheduleMapGetter scheduleMapGetter)
{
    for (const AccountItem::Ptr &account : gAccountManager->getAccountList()) {
        if (account.isNull()) {
            continue;
        }
        const DAccount::Ptr accountData = account->getAccount();
        if (accountData.isNull()) {
            qCWarning(ClientLogger) << "Skipping schedule merge for an account item without account data";
            continue;
        }

        const QMap<QDate, DSchedule::List> scheduleMap = scheduleMapGetter(account);
        const bool isCalDavAccount = accountData->accountType() == DAccount::Account_CalDav;
        const QString accountColor = isCalDavAccount
            ? gAccountManager->getCalDavAccountStatus(accountData->accountID()).accountColor
            : QString();
        for (auto iterator = scheduleMap.cbegin(); iterator != scheduleMap.cend(); ++iterator) {
            DSchedule::List visible = visibleSchedules(iterator.value(), account);
            if (isCalDavAccount) {
                for (const DSchedule::Ptr &schedule : visible) {
                    schedule->setAccountColor(accountColor);
                }
            }
            if (!visible.isEmpty()) {
                target[iterator.key()].append(visible);
            }
        }
    }
}

} // namespace

ScheduleManager::ScheduleManager(QObject *parent) : QObject(parent)
{
    qCDebug(ClientLogger) << "ScheduleManager constructor";
    initconnect();
}

ScheduleManager *ScheduleManager::getInstace()
{
    qCDebug(ClientLogger) << "Getting ScheduleManager instance";
    static ScheduleManager manager;
    return &manager;
}

void ScheduleManager::initconnect()
{
    qCDebug(ClientLogger) << "Initializing ScheduleManager connections";
    connect(gAccountManager, &AccountManager::signalScheduleUpdate, this, &ScheduleManager::slotScheduleUpdate);
    connect(gAccountManager, &AccountManager::signalScheduleTypeUpdate, this, &ScheduleManager::slotScheduleUpdate);
    connect(gAccountManager, &AccountManager::signalSearchScheduleUpdate, this, &ScheduleManager::slotSearchUpdate);
    connect(gAccountManager, &AccountManager::signalScheduleTypeUpdate, this, &ScheduleManager::slotSearchUpdate);
    connect(gAccountManager, &AccountManager::signalCalDavAccountStatusChanged, this,
            [this](const QString &) { updateSchedule(); updateSearchSchedule(); });
}

/**
 * @brief ScheduleManager::resetSchedule
 * 重新读取日程数据
 * @param year 年
 */
void ScheduleManager::resetSchedule(int year)
{
    qCDebug(ClientLogger) << "Resetting schedule for year:" << year;
    for (AccountItem::Ptr p : gAccountManager->getAccountList()) {
        p->querySchedulesWithParameter(year);
    }
}

void ScheduleManager::resetSchedule(const QDateTime &start, const QDateTime &end)
{
    qCDebug(ClientLogger) << "Resetting schedule from" << start << "to" << end;
    for (AccountItem::Ptr p : gAccountManager->getAccountList()) {
        p->querySchedulesWithParameter(start, end);
    }
}

/**
 * @brief ScheduleManager::updateSchedule
 * 更新日程数据
 */
void ScheduleManager::updateSchedule()
{
    qCDebug(ClientLogger) << "Updating schedule data";
    m_scheduleMap.clear();
    mergeAccountSchedules(m_scheduleMap, [](const AccountItem::Ptr &account) {
        return account->getScheduleMap();
    });
    qCDebug(ClientLogger) << "Schedule update complete"
                            << "dateCount:" << m_scheduleMap.size();
    emit signalScheduleUpdate();
}

/**
 * @brief ScheduleManager::updateSearchSchedule
 * 更新被搜索的日程数据
 */
void ScheduleManager::updateSearchSchedule()
{
    qCDebug(ClientLogger) << "Updating search schedule data";
    m_searchScheduleMap.clear();
    mergeAccountSchedules(m_searchScheduleMap, [](const AccountItem::Ptr &account) {
        return account->getSearchScheduleMap();
    });
    qCDebug(ClientLogger) << "Search schedule update complete with"
                            << m_searchScheduleMap.size() << "dates";
    emit signalSearchScheduleUpdate();
}

/**
 * @brief ScheduleManager::slotScheduleUpdate
 * 日程数据更新事件
 */
void ScheduleManager::slotScheduleUpdate()
{
    qCDebug(ClientLogger) << "Schedule update slot triggered";
    updateSchedule();
    // Account/schedule refreshes can arrive while the user is paging through
    // search results. Restarting the paged search here resets its cursor and
    // makes the list jump back to earlier date headers. Keep the active paged
    // search intact; it is refreshed on the next explicit search/filter change.
    if (m_pagedSearchActive && !m_pagedBaseQuery.isNull()) {
        qCDebug(ClientLogger) << "Keeping active paged search unchanged";
    }
}

void ScheduleManager::slotSearchUpdate()
{
    qCDebug(ClientLogger) << "Search update slot triggered";
    // Paged results are collected from the per-account query callback; account
    // signals emitted during dispatch must not rebuild the legacy search map.
    if (m_pagedSearchActive) {
        return;
    }
    updateSearchSchedule();
}

/**
 * @brief ScheduleManager::getAllScheduleMap
 * 获取所有的日程数据
 * @return
 */
QMap<QDate, DSchedule::List> ScheduleManager::getAllScheduleMap()
{
    qCDebug(ClientLogger) << "Getting all schedule map with" << m_scheduleMap.size() << "dates";
    return m_scheduleMap;
}

/**
 * @brief ScheduleManager::getScheduleMap
 * 获取一定时间范围内的日程
 * @param startDate 开始时间
 * @param stopDate 结束时间
 * @return
 */
QMap<QDate, DSchedule::List> ScheduleManager::getScheduleMap(const QDate &startDate, const QDate &stopDate) const
{
    qCDebug(ClientLogger) << "Getting schedule map from" << startDate << "to" << stopDate;
    QMap<QDate, DSchedule::List> map;
    QDate date = startDate;
    while (date != stopDate) {
        if (m_scheduleMap.contains(date)) {
            map[date] = m_scheduleMap[date];
        }
        date = date.addDays(1);
    }

    if (m_scheduleMap.contains(date)) {
        map[date] = m_scheduleMap[date];
    }
    qCDebug(ClientLogger) << "Found schedules for" << map.size() << "dates in the requested range";
    return map;
}

/**
 * @brief ScheduleManager::getAllSearchedScheduleMap
 * 获取所有的被搜索的日程数据
 * @return
 */
QMap<QDate, DSchedule::List> ScheduleManager::getAllSearchedScheduleMap()
{
    qCDebug(ClientLogger) << "Getting all searched schedule map with" << m_searchScheduleMap.size() << "dates";
    return m_searchScheduleMap;
}

/**
 * @brief ScheduleManager::getAllSearchedScheduleList
 * 获取所有的被搜索的日程数据
 * @return
 */
DSchedule::List ScheduleManager::getAllSearchedScheduleList()
{
    qCDebug(ClientLogger) << "Getting all searched schedule list";
    DSchedule::List list;
    for (DSchedule::List l : m_searchScheduleMap.values()) {
        list.append(l);
    }
    qCDebug(ClientLogger) << "Found" << list.size() << "searched schedules";
    return list;
}

/**
 * @brief ScheduleManager::getAllScheduleDate
 * 获取所有的有日程的时间
 * @return
 */
QSet<QDate> ScheduleManager::getAllScheduleDate()
{
    qCDebug(ClientLogger) << "Getting all schedule dates";
    QSet<QDate> set;
    for (QDate date : m_scheduleMap.keys()) {
        set.insert(date);
    }
    qCDebug(ClientLogger) << "Found" << set.size() << "dates with schedules";
    return set;
}

/**
 * @brief ScheduleManager::getAllSearchedScheduleDate
 * 获取所有有被搜索日程的时间
 * @return
 */
QSet<QDate> ScheduleManager::getAllSearchedScheduleDate()
{
    qCDebug(ClientLogger) << "Getting all searched schedule dates";
    QSet<QDate> set;
    for (QDate date : m_searchScheduleMap.keys()) {
        set.insert(date);
    }
    qCDebug(ClientLogger) << "Found" << set.size() << "dates with searched schedules";
    return set;
}

/**
 * @brief ScheduleManager::getScheduleByDay
 * 获取某天的日程
 * @param date 需要获取日程的日期
 * @return
 */
DSchedule::List ScheduleManager::getScheduleByDay(QDate date)
{
    qCDebug(ClientLogger) << "Getting schedules for date:" << date;
    if (m_scheduleMap.contains(date)) {
        qCDebug(ClientLogger) << "Found" << m_scheduleMap[date].size() << "schedules for" << date;
        return m_scheduleMap[date];
    }
    qCDebug(ClientLogger) << "No schedules found for" << date;
    return DSchedule::List();
}

/**
 * @brief ScheduleManager::getScheduleTypeByScheduleId
 * 根据日程类型id获取日程类型
 * @param id
 * @return
 */
DScheduleType::Ptr ScheduleManager::getScheduleTypeByScheduleId(const QString &id)
{
    qCDebug(ClientLogger) << "Getting schedule type by schedule ID:" << id;
    DScheduleType::Ptr type = nullptr;
    for (AccountItem::Ptr p : gAccountManager->getAccountList()) {
        type = p->getScheduleTypeByID(id);
        if (nullptr != type) {
            qCDebug(ClientLogger) << "Found schedule type for ID:" << id;
            break;
        }
    }
    if (type == nullptr) {
        qCDebug(ClientLogger) << "No schedule type found for ID:" << id;
    }
    return type;
}

/**
 * @brief ScheduleManager::searchSchedule
 * 搜索日程
 * @param key   搜索关键字
 * @param startTime 开始时间
 * @param endTime   结束时间
 */
void ScheduleManager::searchSchedule(const QString &key, const QDateTime &startTime, const QDateTime &endTime)
{
    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(key);
    query->setDtStart(startTime);
    query->setDtEnd(endTime);
    searchSchedule(query, QSet<DAccount::Type>());
}

void ScheduleManager::searchSchedule(const DScheduleQueryPar::Ptr &query, const QSet<DAccount::Type> &selectedAccountTypes)
{
    if (m_pagedSearchActive) {
        ++m_searchPageGeneration;
        m_pagedSearchActive = false;
        m_searchPageLoading = false;
        m_searchHasMore = false;
        m_pagedNormalFetchHasMore = false;
        m_pagedNormalEntries.clear();
        m_pagedStaticEntries.clear();
        m_pagedRecurringSources.clear();
        m_pagedBaseQuery.reset();
    }
    qCDebug(ClientLogger) << "Searching schedules with key:" << query->key() << "from" << query->dtStart()
                          << "to" << query->dtEnd() << "maxResults:" << query->maxResults()
                          << "objectType:" << query->objectType()
                          << "accountTypeFilterCount:" << selectedAccountTypes.size();
    m_searchScheduleMap.clear();
    m_searchQuery = query;

    struct SearchDispatchState {
        int pending = 0;
        bool dispatching = true;
    };
    QSharedPointer<SearchDispatchState> state = QSharedPointer<SearchDispatchState>::create();
    for (AccountItem::Ptr p : gAccountManager->getAccountList()) {
        if (p.isNull()) {
            continue;
        }
        if (!selectedAccountTypes.isEmpty()) {
            const DAccount::Ptr account = p->getAccount();
            if (account && !selectedAccountTypes.contains(account->accountType())) {
                qCDebug(ClientLogger) << "Skipping unselected account type:" << account->accountType();
                p->clearSearchScheduleMap();
                continue;
            }
        }
        ++state->pending;
        p->querySchedulesWithParameter(m_searchQuery, [this, state](CallMessge) {
            if (--state->pending == 0 && !state->dispatching) {
                updateSearchSchedule();
            }
        });
    }
    state->dispatching = false;
    if (state->pending == 0) {
        updateSearchSchedule();
    }
}

/**
 * @brief ScheduleManager::clearSearchSchedule
 * 情况已搜索的如此数据
 */
void ScheduleManager::clearSearchSchedule()
{
    qCDebug(ClientLogger) << "Clearing search schedule";
    ++m_searchPageGeneration;
    m_pagedSearchActive = false;
    m_searchPageLoading = false;
    m_searchHasMore = false;
    m_pagedBaseQuery.reset();
    m_pagedAccountTypes.clear();
    m_pagedAccountIds.clear();
    m_pagedCursorStart = QDateTime();
    m_pagedCursorId.clear();
    m_pagedCursorAccountId.clear();
    m_pagedNormalEntries.clear();
    m_pagedStaticEntries.clear();
    m_pagedRecurringSources.clear();
    m_pagedNormalFetchHasMore = false;
    m_searchScheduleMap.clear();
    m_searchQuery.reset(nullptr);
    emit signalSearchScheduleUpdate();
}

void ScheduleManager::refreshSearchScheduleAfterFilterChange()
{
    if (m_pagedSearchActive && !m_pagedBaseQuery.isNull()) {
        searchSchedulePage(m_pagedBaseQuery, m_pagedAccountTypes, m_pagedAccountIds);
        return;
    }
    if (m_searchQuery.isNull()) {
        return;
    }
    updateSearchSchedule();
}

bool ScheduleManager::searchPageEntryLess(const SearchPageEntry &left, const SearchPageEntry &right)
{
    if (left.schedule.isNull() || right.schedule.isNull()) {
        return left.schedule.isNull() && !right.schedule.isNull();
    }
    const QDateTime leftStart = left.schedule->dtStart();
    const QDateTime rightStart = right.schedule->dtStart();
    if (leftStart != rightStart) {
        return leftStart < rightStart;
    }
    const QString leftId = left.schedule->schedulingID();
    const QString rightId = right.schedule->schedulingID();
    if (leftId != rightId) {
        return leftId < rightId;
    }
    if (left.accountId != right.accountId) {
        return left.accountId < right.accountId;
    }
    return left.schedule->instanceIdentifier() < right.schedule->instanceIdentifier();
}

void ScheduleManager::searchSchedulePage(const DScheduleQueryPar::Ptr &query,
                                         const QSet<DAccount::Type> &selectedAccountTypes,
                                         const QSet<QString> &selectedAccountIds)
{
    if (query.isNull()) {
        return;
    }
    ++m_searchPageGeneration;
    m_pagedSearchActive = true;
    m_pagedAccountTypes = selectedAccountTypes;
    m_pagedAccountIds = selectedAccountIds;
    m_pagedBaseQuery.reset(new DScheduleQueryPar(*query));
    m_pagedBaseQuery->setPagedSearch(true);
    if (m_pagedBaseQuery->maxResults() <= 0) {
        m_pagedBaseQuery->setMaxResults(500);
    }
    m_searchQuery = m_pagedBaseQuery;
    m_searchPageLoading = true;
    m_searchHasMore = true;
    m_pagedCursorStart = QDateTime();
    m_pagedCursorId.clear();
    m_pagedCursorAccountId.clear();
    m_pagedNormalEntries.clear();
    m_pagedStaticEntries.clear();
    m_pagedRecurringSources.clear();
    m_pagedNormalFetchHasMore = false;
    m_searchScheduleMap.clear();
    dispatchSearchPage(true);
}

void ScheduleManager::loadNextSearchPage()
{
    if (!m_pagedSearchActive || m_searchPageLoading || !m_searchHasMore || m_pagedBaseQuery.isNull()) {
        return;
    }
    m_searchPageLoading = true;
    if (!m_pagedNormalEntries.isEmpty() || !m_pagedStaticEntries.isEmpty() || hasRecurringWork()) {
        emitSearchPageFromPending(false);
        return;
    }
    if (m_pagedNormalFetchHasMore) {
        dispatchSearchPage(false);
        return;
    }
    m_searchPageLoading = false;
    m_searchHasMore = false;
}

void ScheduleManager::cancelSearchPage()
{
    ++m_searchPageGeneration;
    m_searchPageLoading = false;
    m_searchHasMore = false;
}

bool ScheduleManager::isSearchPageLoading() const
{
    return m_searchPageLoading;
}

bool ScheduleManager::hasMoreSearchPages() const
{
    return m_searchHasMore;
}

void ScheduleManager::dispatchSearchPage(bool reset)
{
    if (!m_pagedSearchActive || m_pagedBaseQuery.isNull()) {
        return;
    }
    DScheduleQueryPar::Ptr pageQuery(new DScheduleQueryPar(*m_pagedBaseQuery));
    pageQuery->setPagedSearch(true);
    if (reset) {
        pageQuery->clearAfterCursor();
    } else if (m_pagedCursorStart.isValid()) {
        pageQuery->setAfterStart(m_pagedCursorStart);
        pageQuery->setAfterId(m_pagedCursorId);
        pageQuery->setAfterAccountId(m_pagedCursorAccountId);
    } else {
        pageQuery->clearAfterCursor();
    }

    const int pageSize = qMax(1, pageQuery->maxResults());
    QSharedPointer<SearchPageRequest> request = QSharedPointer<SearchPageRequest>::create();
    request->generation = m_searchPageGeneration;
    request->dispatching = true;

    for (AccountItem::Ptr p : gAccountManager->getAccountList()) {
        if (p.isNull()) {
            continue;
        }
        const DAccount::Ptr account = p->getAccount();
        if (account.isNull()) {
            continue;
        }
        if (!m_pagedAccountTypes.isEmpty() && !m_pagedAccountTypes.contains(account->accountType())) {
            p->clearSearchScheduleMap();
            continue;
        }
        if (!m_pagedAccountIds.isEmpty() && !m_pagedAccountIds.contains(account->accountID())) {
            p->clearSearchScheduleMap();
            continue;
        }
        const QString accountId = account->accountID();
        const DAccount::Type accountType = account->accountType();
        ++request->pending;
        p->querySchedulesWithParameter(pageQuery,
                                       [this, request, reset, accountId, accountType, pageSize](CallMessge message) {
            SearchAccountPage page;
            page.accountId = accountId;
            page.accountType = accountType;
            if (message.code == 0 && message.msg.canConvert<DSchedule::SearchPageResult>()) {
                const DSchedule::SearchPageResult result =
                    message.msg.value<DSchedule::SearchPageResult>();
                page.normalSchedules = result.normalSchedules;
                page.staticSchedules = result.staticSchedules;
                page.recurringSchedules = result.recurringSchedules;
                int normalCount = result.normalRecordCount;
                if (normalCount < 0) {
                    // Legacy service payload: no cursor support, so this is a
                    // final local batch and must not be fetched again.
                    page.normalCountReachedLimit = false;
                } else {
                    if (normalCount == 0 && !page.normalSchedules.isEmpty()) {
                        // Compatibility for test doubles that do not populate
                        // normalRecordCount.
                        for (auto it = page.normalSchedules.constBegin();
                             it != page.normalSchedules.constEnd(); ++it) {
                            normalCount += it.value().size();
                        }
                    }
                    page.normalCountReachedLimit = normalCount >= pageSize;
                }
            }
            request->pages.append(page);
            const bool stillDispatching = request->dispatching;
            --request->pending;
            if (!stillDispatching && request->pending == 0) {
                finishSearchPage(request, reset);
            }
        });
    }
    request->dispatching = false;
    if (request->pending == 0) {
        finishSearchPage(request, reset);
    }
}

void ScheduleManager::finishSearchPage(const QSharedPointer<SearchPageRequest> &request, bool reset)
{
    if (request->generation != m_searchPageGeneration || !m_pagedSearchActive) {
        return;
    }

    if (reset) {
        m_pagedNormalEntries.clear();
        m_pagedStaticEntries.clear();
        m_pagedRecurringSources.clear();
        m_pagedCursorStart = QDateTime();
        m_pagedCursorId.clear();
        m_pagedCursorAccountId.clear();
        m_pagedNormalFetchHasMore = false;
    }

    const auto appendEntries = [](const SearchAccountPage &page,
                                  const QMap<QDate, DSchedule::List> &map,
                                  QVector<SearchPageEntry> &target) {
        const bool isCalDav = page.accountType == DAccount::Account_CalDav;
        const QString accountColor = isCalDav
            ? gAccountManager->getCalDavAccountStatus(page.accountId).accountColor
            : QString();
        const AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(page.accountId);
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            for (const DSchedule::Ptr &schedule : it.value()) {
                if (schedule.isNull()) {
                    continue;
                }
                const bool visible = isScheduleVisible(schedule, account);
                if (visible && isCalDav) {
                    schedule->setAccountColor(accountColor);
                }
                // Keep hidden records as invisible cursor anchors. A page made
                // entirely of hidden records must still advance past them.
                target.append({ it.key(), schedule, page.accountId, visible });
            }
        }
    };

    bool anyNormalPageAtLimit = false;
    for (const SearchAccountPage &page : request->pages) {
        appendEntries(page, page.staticSchedules, m_pagedStaticEntries);
        appendEntries(page, page.normalSchedules, m_pagedNormalEntries);
        for (const DSchedule::Ptr &recurring : page.recurringSchedules) {
            if (recurring.isNull()) {
                continue;
            }
            RecurringSearchSource source;
            source.schedule = recurring;
            source.accountId = page.accountId;
            source.accountType = page.accountType;
            source.nextFrom = m_pagedBaseQuery.isNull()
                ? recurring->dtStart()
                : qMax(m_pagedBaseQuery->dtStart(), recurring->dtStart());
            m_pagedRecurringSources.append(source);
        }
        anyNormalPageAtLimit = anyNormalPageAtLimit || page.normalCountReachedLimit;
    }
    std::sort(m_pagedStaticEntries.begin(), m_pagedStaticEntries.end(), searchPageEntryLess);
    std::sort(m_pagedNormalEntries.begin(), m_pagedNormalEntries.end(), searchPageEntryLess);
    m_pagedNormalFetchHasMore = anyNormalPageAtLimit;

    ensureRecurringBuffers();
    emitSearchPageFromPending(reset);
}

void ScheduleManager::refillRecurringSource(RecurringSearchSource &source)
{
    source.buffer.clear();
    source.bufferIndex = 0;
    if (source.done || source.schedule.isNull() || m_pagedBaseQuery.isNull()) {
        source.done = true;
        return;
    }

    const QDateTime end = m_pagedBaseQuery->dtEnd();
    const QDateTime from = source.nextFrom.isValid()
        ? source.nextFrom
        : qMax(m_pagedBaseQuery->dtStart(), source.schedule->dtStart());
    if (!from.isValid() || !end.isValid() || from > end) {
        source.done = true;
        return;
    }

    const int pageSize = qMax(1, m_pagedBaseQuery->maxResults());
    const QMap<QDate, DSchedule::List> occurrences = DSchedule::expandRecurrencePage(
        source.schedule, m_pagedBaseQuery->key(), from, end, pageSize);
    if (occurrences.isEmpty()) {
        source.done = true;
        return;
    }

    const bool isCalDav = source.accountType == DAccount::Account_CalDav;
    const QString accountColor = isCalDav
        ? gAccountManager->getCalDavAccountStatus(source.accountId).accountColor
        : QString();
    const AccountItem::Ptr account = gAccountManager->getAccountItemByAccountId(source.accountId);
    QDateTime lastStart;
    int count = 0;
    for (auto it = occurrences.constBegin(); it != occurrences.constEnd(); ++it) {
        for (const DSchedule::Ptr &occurrence : it.value()) {
            if (occurrence.isNull()) {
                continue;
            }
            const bool visible = isScheduleVisible(occurrence, account);
            if (visible && isCalDav) {
                occurrence->setAccountColor(accountColor);
            }
            source.buffer.append({ it.key(), occurrence, source.accountId, visible });
            if (!lastStart.isValid() || occurrence->dtStart() > lastStart) {
                lastStart = occurrence->dtStart();
            }
            ++count;
        }
    }
    std::sort(source.buffer.begin(), source.buffer.end(), searchPageEntryLess);
    if (lastStart.isValid()) {
        source.nextFrom = lastStart.addSecs(1);
    } else {
        source.done = true;
    }
    if (count < pageSize) {
        source.done = true;
    }
}

void ScheduleManager::ensureRecurringBuffers()
{
    for (RecurringSearchSource &source : m_pagedRecurringSources) {
        if (source.done || source.bufferIndex < source.buffer.size()) {
            continue;
        }
        refillRecurringSource(source);
    }
}

bool ScheduleManager::hasRecurringWork() const
{
    for (const RecurringSearchSource &source : m_pagedRecurringSources) {
        if (!source.done || source.bufferIndex < source.buffer.size()) {
            return true;
        }
    }
    return false;
}

void ScheduleManager::emitSearchPageFromPending(bool reset)
{
    if (!m_pagedSearchActive) {
        return;
    }

    const int pageSize = qMax(1, m_pagedBaseQuery.isNull() ? 500 : m_pagedBaseQuery->maxResults());
    QMap<QDate, DSchedule::List> pageMap;
    int normalIndex = 0;
    int staticIndex = 0;
    int added = 0;

    while (added < pageSize) {
        ensureRecurringBuffers();

        const bool haveNormal = normalIndex < m_pagedNormalEntries.size();
        const bool haveStatic = staticIndex < m_pagedStaticEntries.size();
        int recurringSourceIndex = -1;
        for (int i = 0; i < m_pagedRecurringSources.size(); ++i) {
            const RecurringSearchSource &source = m_pagedRecurringSources.at(i);
            if (source.bufferIndex >= source.buffer.size()) {
                continue;
            }
            if (recurringSourceIndex < 0
                || searchPageEntryLess(source.buffer.at(source.bufferIndex),
                                       m_pagedRecurringSources.at(recurringSourceIndex)
                                           .buffer.at(m_pagedRecurringSources.at(recurringSourceIndex).bufferIndex))) {
                recurringSourceIndex = i;
            }
        }
        if (!haveNormal && !haveStatic && recurringSourceIndex < 0) {
            break;
        }

        bool takeStatic = haveStatic
            && (!haveNormal || searchPageEntryLess(m_pagedStaticEntries.at(staticIndex),
                                                    m_pagedNormalEntries.at(normalIndex)));
        bool takeRecurring = recurringSourceIndex >= 0;
        if (takeStatic && takeRecurring) {
            takeStatic = searchPageEntryLess(
                m_pagedStaticEntries.at(staticIndex),
                m_pagedRecurringSources.at(recurringSourceIndex).buffer.at(
                    m_pagedRecurringSources.at(recurringSourceIndex).bufferIndex));
        }
        if (takeStatic && haveNormal) {
            takeStatic = searchPageEntryLess(m_pagedStaticEntries.at(staticIndex),
                                              m_pagedNormalEntries.at(normalIndex));
        }
        if (takeRecurring && haveNormal) {
            takeRecurring = searchPageEntryLess(
                m_pagedRecurringSources.at(recurringSourceIndex).buffer.at(
                    m_pagedRecurringSources.at(recurringSourceIndex).bufferIndex),
                m_pagedNormalEntries.at(normalIndex));
        }

        if (takeStatic) {
            const SearchPageEntry &entry = m_pagedStaticEntries.at(staticIndex++);
            if (entry.visible) {
                pageMap[entry.date].append(entry.schedule);
                ++added;
            }
            continue;
        }
        if (takeRecurring) {
            RecurringSearchSource &source = m_pagedRecurringSources[recurringSourceIndex];
            SearchPageEntry entry = source.buffer.at(source.bufferIndex++);
            if (entry.visible) {
                pageMap[entry.date].append(entry.schedule);
                ++added;
            }
            source.nextFrom = entry.schedule->dtStart().addSecs(1);
            continue;
        }

        const SearchPageEntry &entry = m_pagedNormalEntries.at(normalIndex++);
        // Update the DB cursor even for hidden rows. Without this a page of
        // filtered rows would be fetched again forever.
        m_pagedCursorStart = entry.schedule->dtStart();
        m_pagedCursorId = entry.schedule->schedulingID();
        m_pagedCursorAccountId = entry.accountId;
        if (entry.visible) {
            pageMap[entry.date].append(entry.schedule);
            ++added;
        }
    }

    if (normalIndex > 0) {
        m_pagedNormalEntries.remove(0, normalIndex);
    }
    if (staticIndex > 0) {
        m_pagedStaticEntries.remove(0, staticIndex);
    }

    const bool hasMore = !m_pagedNormalEntries.isEmpty()
        || !m_pagedStaticEntries.isEmpty()
        || hasRecurringWork()
        || m_pagedNormalFetchHasMore;

    for (auto it = pageMap.constBegin(); it != pageMap.constEnd(); ++it) {
        m_searchScheduleMap[it.key()].append(it.value());
    }
    m_searchPageLoading = false;
    m_searchHasMore = hasMore;
    emit signalSearchPageLoaded(pageMap, hasMore, reset);
}
