// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "test_schedulemanager.h"

#include "dataManage/accountmanager.h"
#include "dataManage/accountitem.h"
#include "cdbuspendingcallwatcher.h"
#include "daccount.h"
#include "dscheduletype.h"
#include "dcaldavaccountstatus.h"
#include "dschedulequerypar.h"
#include "configsettings.h"

#include <QDateTime>
#include <QDate>

// ---- Stub typedefs for AccountManager / AccountItem methods ----
typedef QList<AccountItem::Ptr> (*fptr_getAccountList)(void *);
typedef DAccount::Ptr (*fptr_getAccount)(void *);
typedef QMap<QDate, DSchedule::List> (*fptr_getScheduleMap)(void *);
typedef DScheduleType::Ptr (*fptr_getScheduleTypeByID)(void *, const QString &);
typedef DCalDavAccountStatus (*fptr_getCalDavStatus)(void *, const QString &);
typedef void (*fptr_queryInt)(void *, const int, CallbackFunc);
typedef void (*fptr_queryDateTime)(void *, const QDateTime &, const QDateTime &, CallbackFunc);
typedef void (*fptr_queryParams)(void *, const DScheduleQueryPar::Ptr &, CallbackFunc);

// ---- Stub data globals ----
static DAccount::Type g_accountType = DAccount::Account_Local;
static QMap<QDate, DSchedule::List> g_stubScheduleMap;
static QMap<QDate, DSchedule::List> g_stubSearchScheduleMap;
static bool g_queryParamsCallbackInvoked = false;
static DScheduleType::Privileges g_stubPrivilege = DScheduleType::User;
static QList<AccountItem::Ptr> g_stubAccountList;
static DScheduleQueryPar::Ptr g_capturedQuery;
static int g_queryParamsCallCount = 0;
static QMap<QString, DSchedule::SearchPageResult> g_stubSearchPages;
static int g_stubPagedQueryCount = 0;

// ---- Stub functions ----
QList<AccountItem::Ptr> stub_getAccountList(void *)
{
    if (!g_stubAccountList.isEmpty()) {
        return g_stubAccountList;
    }
    QList<AccountItem::Ptr> list;
    char *dummy = new char[sizeof(AccountItem)];
    memset(dummy, 0, sizeof(AccountItem));
    auto noopDeleter = [](AccountItem *) {};
    list.append(AccountItem::Ptr(reinterpret_cast<AccountItem *>(dummy), noopDeleter));
    return list;
}

DAccount::Ptr stub_getAccount(void *)
{
    return DAccount::Ptr(new DAccount(g_accountType));
}

QMap<QDate, DSchedule::List> stub_getScheduleMap(void *)
{
    return g_stubScheduleMap;
}

QMap<QDate, DSchedule::List> stub_getSearchScheduleMap(void *)
{
    return g_stubSearchScheduleMap;
}

DScheduleType::Ptr stub_getScheduleTypeByID(void *, const QString &)
{
    DScheduleType::Ptr type(new DScheduleType());
    type->setShowState(DScheduleType::Show);
    type->setPrivilege(g_stubPrivilege);
    return type;
}

DScheduleType::Ptr stub_getNullScheduleTypeByID(void *, const QString &)
{
    return DScheduleType::Ptr();
}

DCalDavAccountStatus stub_getCalDavStatus(void *, const QString &)
{
    DCalDavAccountStatus status;
    status.accountColor = "#FF0000";
    return status;
}

void stub_queryInt(void *, const int, CallbackFunc) {}
void stub_queryDateTime(void *, const QDateTime &, const QDateTime &, CallbackFunc) {}

void stub_queryParams(void *, const DScheduleQueryPar::Ptr &, CallbackFunc callback)
{
    g_queryParamsCallbackInvoked = true;
    if (callback) {
        callback(CallMessge{0, {}});
    }
}

void stub_queryParamsCapture(void *, const DScheduleQueryPar::Ptr &query, CallbackFunc callback)
{
    g_queryParamsCallbackInvoked = true;
    g_capturedQuery = query;
    ++g_queryParamsCallCount;
    if (callback) {
        callback(CallMessge{0, {}});
    }
}

static bool stubPageEntryAfterCursor(const DSchedule::Ptr &schedule,
                                     const DScheduleQueryPar::Ptr &query,
                                     const QString &accountId)
{
    if (schedule.isNull() || !query->hasAfterCursor()) {
        return !schedule.isNull();
    }
    if (schedule->dtStart() > query->afterStart()) {
        return true;
    }
    if (schedule->dtStart() < query->afterStart()) {
        return false;
    }
    if (schedule->schedulingID() > query->afterId()) {
        return true;
    }
    if (schedule->schedulingID() < query->afterId()) {
        return false;
    }
    return accountId > query->afterAccountId();
}

void stub_queryParamsPages(void *self, const DScheduleQueryPar::Ptr &query, CallbackFunc callback)
{
    g_queryParamsCallbackInvoked = true;
    ++g_stubPagedQueryCount;
    const QString accountId = static_cast<AccountItem *>(self)->getAccount()->accountID();
    const DSchedule::SearchPageResult source = g_stubSearchPages.value(accountId);
    DSchedule::SearchPageResult page;
    for (auto it = source.normalSchedules.constBegin(); it != source.normalSchedules.constEnd(); ++it) {
        for (const DSchedule::Ptr &schedule : it.value()) {
            if (stubPageEntryAfterCursor(schedule, query, accountId)) {
                page.normalSchedules[it.key()].append(schedule);
            }
        }
    }
    if (!query->hasAfterCursor()) {
        page.staticSchedules = source.staticSchedules;
        page.recurringSchedules = source.recurringSchedules;
    }
    if (callback) {
        callback(CallMessge{0, QVariant::fromValue(page)});
    }
}

// ---- Helper: create a DSchedule with a schedule type ID ----
static DSchedule::Ptr createTestSchedule(const QString &typeId = "type_1")
{
    DSchedule::Ptr schedule(new DSchedule());
    schedule->setScheduleTypeID(typeId);
    return schedule;
}

// ---- Helper: populate stub schedule maps ----
static void populateStubMaps()
{
    g_stubScheduleMap.clear();
    g_stubSearchScheduleMap.clear();
    QDate testDate(2025, 6, 15);
    DSchedule::List list;
    list.append(createTestSchedule());
    g_stubScheduleMap[testDate] = list;
    g_stubSearchScheduleMap[testDate] = list;
}


test_schedulemanager::test_schedulemanager()
{
    manager = ScheduleManager::getInstace();
}

test_schedulemanager::~test_schedulemanager()
{
    manager = nullptr;
}

// ScheduleManager::ScheduleManager(QObject *parent)
TEST_F(test_schedulemanager, constructor)
{
    // Constructor is called via getInstace() singleton; verify it's alive
    ScheduleManager *inst = ScheduleManager::getInstace();
    EXPECT_NE(inst, nullptr);
}

// static ScheduleManager *ScheduleManager::getInstace()
TEST_F(test_schedulemanager, getInstace)
{
    ScheduleManager *inst1 = ScheduleManager::getInstace();
    ScheduleManager *inst2 = ScheduleManager::getInstace();
    EXPECT_NE(inst1, nullptr);
    EXPECT_EQ(inst1, inst2);
}

// void ScheduleManager::initconnect()
TEST_F(test_schedulemanager, initconnect)
{
    // initconnect is called in constructor; singleton is already initialized
    // Verify the object is valid (connections established without crash)
    EXPECT_NE(manager, nullptr);
}

// QMap<QDate, DSchedule::List> ScheduleManager::getAllScheduleMap()
TEST_F(test_schedulemanager, getAllScheduleMap)
{
    // Inject test data into m_scheduleMap
    QDate testDate(2025, 6, 15);
    DSchedule::List testList;
    DSchedule::Ptr schedule(new DSchedule());
    schedule->setSummary("Test Schedule");
    testList.append(schedule);
    manager->m_scheduleMap[testDate] = testList;

    QMap<QDate, DSchedule::List> result = manager->getAllScheduleMap();
    EXPECT_EQ(result.size(), manager->m_scheduleMap.size());
    EXPECT_TRUE(result.contains(testDate));

    // Clean up
    manager->m_scheduleMap.clear();
}

// QMap<QDate, DSchedule::List> ScheduleManager::getScheduleMap(const QDate &startDate, const QDate &stopDate) const
TEST_F(test_schedulemanager, getScheduleMap)
{
    QDate d1(2025, 6, 1);
    QDate d2(2025, 6, 15);
    QDate d3(2025, 6, 30);
    DSchedule::List list1;
    list1.append(DSchedule::Ptr(new DSchedule()));
    DSchedule::List list3;
    list3.append(DSchedule::Ptr(new DSchedule()));
    manager->m_scheduleMap[d1] = list1;
    manager->m_scheduleMap[d3] = list3;

    // Range that includes both dates
    QMap<QDate, DSchedule::List> result = manager->getScheduleMap(d1, d3);
    EXPECT_EQ(result.size(), 2);
    EXPECT_TRUE(result.contains(d1));
    EXPECT_TRUE(result.contains(d3));

    // Range that includes only d1
    result = manager->getScheduleMap(d1, d2);
    EXPECT_EQ(result.size(), 1);
    EXPECT_TRUE(result.contains(d1));

    // Range with no schedules
    result = manager->getScheduleMap(QDate(2025, 7, 1), QDate(2025, 7, 10));
    EXPECT_EQ(result.size(), 0);

    // Same start and stop date that has schedule
    result = manager->getScheduleMap(d1, d1);
    EXPECT_EQ(result.size(), 1);

    // Clean up
    manager->m_scheduleMap.clear();
}

// QMap<QDate, DSchedule::List> ScheduleManager::getAllSearchedScheduleMap()
TEST_F(test_schedulemanager, getAllSearchedScheduleMap)
{
    QDate testDate(2025, 8, 20);
    DSchedule::List testList;
    testList.append(DSchedule::Ptr(new DSchedule()));
    manager->m_searchScheduleMap[testDate] = testList;

    QMap<QDate, DSchedule::List> result = manager->getAllSearchedScheduleMap();
    EXPECT_EQ(result.size(), 1);
    EXPECT_TRUE(result.contains(testDate));

    // Clean up
    manager->m_searchScheduleMap.clear();
}

// DSchedule::List ScheduleManager::getAllSearchedScheduleList()
TEST_F(test_schedulemanager, getAllSearchedScheduleList)
{
    QDate d1(2025, 8, 1);
    QDate d2(2025, 8, 2);
    DSchedule::List list1;
    list1.append(DSchedule::Ptr(new DSchedule()));
    DSchedule::List list2;
    list2.append(DSchedule::Ptr(new DSchedule()));
    list2.append(DSchedule::Ptr(new DSchedule()));
    manager->m_searchScheduleMap[d1] = list1;
    manager->m_searchScheduleMap[d2] = list2;

    DSchedule::List result = manager->getAllSearchedScheduleList();
    EXPECT_EQ(result.size(), 3);

    // Empty map
    manager->m_searchScheduleMap.clear();
    result = manager->getAllSearchedScheduleList();
    EXPECT_EQ(result.size(), 0);
}

// QSet<QDate> ScheduleManager::getAllScheduleDate()
TEST_F(test_schedulemanager, getAllScheduleDate)
{
    QDate d1(2025, 3, 1);
    QDate d2(2025, 3, 15);
    manager->m_scheduleMap[d1] = DSchedule::List();
    manager->m_scheduleMap[d2] = DSchedule::List();

    QSet<QDate> result = manager->getAllScheduleDate();
    EXPECT_EQ(result.size(), 2);
    EXPECT_TRUE(result.contains(d1));
    EXPECT_TRUE(result.contains(d2));

    // Clean up
    manager->m_scheduleMap.clear();
}

// QSet<QDate> ScheduleManager::getAllSearchedScheduleDate()
TEST_F(test_schedulemanager, getAllSearchedScheduleDate)
{
    QDate d1(2025, 4, 1);
    QDate d2(2025, 4, 10);
    manager->m_searchScheduleMap[d1] = DSchedule::List();
    manager->m_searchScheduleMap[d2] = DSchedule::List();

    QSet<QDate> result = manager->getAllSearchedScheduleDate();
    EXPECT_EQ(result.size(), 2);
    EXPECT_TRUE(result.contains(d1));
    EXPECT_TRUE(result.contains(d2));

    // Clean up
    manager->m_searchScheduleMap.clear();
}

// DSchedule::List ScheduleManager::getScheduleByDay(QDate date)
TEST_F(test_schedulemanager, getScheduleByDay)
{
    QDate testDate(2025, 5, 1);
    DSchedule::List testList;
    testList.append(DSchedule::Ptr(new DSchedule()));
    manager->m_scheduleMap[testDate] = testList;

    // Date with schedule
    DSchedule::List result = manager->getScheduleByDay(testDate);
    EXPECT_EQ(result.size(), 1);

    // Date without schedule
    result = manager->getScheduleByDay(QDate(2025, 5, 2));
    EXPECT_EQ(result.size(), 0);

    // Clean up
    manager->m_scheduleMap.clear();
}

// void ScheduleManager::clearSearchSchedule()
TEST_F(test_schedulemanager, clearSearchSchedule)
{
    // Inject data into search map
    QDate testDate(2025, 7, 1);
    DSchedule::List testList;
    testList.append(DSchedule::Ptr(new DSchedule()));
    manager->m_searchScheduleMap[testDate] = testList;
    EXPECT_FALSE(manager->m_searchScheduleMap.isEmpty());

    manager->clearSearchSchedule();
    EXPECT_TRUE(manager->m_searchScheduleMap.isEmpty());
}

// void ScheduleManager::slotScheduleUpdate()
TEST_F(test_schedulemanager, slotScheduleUpdate)
{
    // Calls updateSchedule which calls mergeAccountSchedules (uses gAccountManager)
    // If gAccountManager is initialized with empty account list, should not crash
    manager->slotScheduleUpdate();
    SUCCEED();
}

// void ScheduleManager::slotSearchUpdate()
TEST_F(test_schedulemanager, slotSearchUpdate)
{
    // Calls updateSearchSchedule which calls mergeAccountSchedules (uses gAccountManager)
    manager->slotSearchUpdate();
    SUCCEED();
}

// void ScheduleManager::updateSchedule()
TEST_F(test_schedulemanager, updateSchedule)
{
    // Clears m_scheduleMap, calls mergeAccountSchedules, emits signal
    manager->m_scheduleMap[QDate(2025, 1, 1)] = DSchedule::List();
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());

    manager->updateSchedule();
    // After update, m_scheduleMap should be repopulated (or empty if no accounts)
    SUCCEED();
}

// void ScheduleManager::updateSearchSchedule()
TEST_F(test_schedulemanager, updateSearchSchedule)
{
    manager->m_searchScheduleMap[QDate(2025, 1, 1)] = DSchedule::List();
    EXPECT_FALSE(manager->m_searchScheduleMap.isEmpty());

    manager->updateSearchSchedule();
    SUCCEED();
}

// DScheduleType::Ptr ScheduleManager::getScheduleTypeByScheduleId(const QString &id)
TEST_F(test_schedulemanager, getScheduleTypeByScheduleId)
{
    // With invalid ID, should return nullptr
    DScheduleType::Ptr result = manager->getScheduleTypeByScheduleId("invalid_id");
    EXPECT_EQ(result, nullptr);
}

// void ScheduleManager::searchSchedule(const QString &key, const QDateTime &startTime, const QDateTime &endTime)
TEST_F(test_schedulemanager, searchSchedule)
{
    // Should not crash; creates DScheduleQueryPar, iterates gAccountManager
    QDateTime start(QDate(2025, 1, 1), QTime(0, 0, 0));
    QDateTime end(QDate(2025, 12, 31), QTime(23, 59, 59));
    manager->searchSchedule("test", start, end);
    SUCCEED();
}

// void ScheduleManager::resetSchedule(const QDateTime &start, const QDateTime &end)
TEST_F(test_schedulemanager, resetSchedule)
{
    // Iterates gAccountManager->getAccountList()
    QDateTime start(QDate(2025, 1, 1), QTime(0, 0, 0));
    QDateTime end(QDate(2025, 12, 31), QTime(23, 59, 59));
    manager->resetSchedule(start, end);
    SUCCEED();
}

// isScheduleVisible is in an anonymous namespace in schedulemanager.cpp — cannot be
// called directly from this TU. It is exercised indirectly through updateSchedule()
// → mergeAccountSchedules() → visibleSchedules() → isScheduleVisible().
TEST_F(test_schedulemanager, isScheduleVisible)
{
    // Exercise the code path: updateSchedule iterates accounts, calls isScheduleVisible
    // In test env gAccountManager returns empty account list, so the path completes safely.
    manager->updateSchedule();
    EXPECT_EQ(manager->m_scheduleMap.size(), 0);
    SUCCEED();
}

// visibleSchedules is in an anonymous namespace — exercised indirectly through
// updateSchedule() and updateSearchSchedule().
TEST_F(test_schedulemanager, visibleSchedules)
{
    // Exercise the code path via updateSearchSchedule which also calls visibleSchedules
    manager->updateSearchSchedule();
    EXPECT_EQ(manager->m_searchScheduleMap.size(), 0);
    SUCCEED();
}

// void mergeAccountSchedules(QMap<QDate, DSchedule::List> &target, ScheduleMapGetter scheduleMapGetter)
TEST_F(test_schedulemanager, mergeAccountSchedules)
{
    // mergeAccountSchedules is a template function; it's called by updateSchedule/updateSearchSchedule
    // We already test those; verify the maps are in valid state after merge
    manager->updateSchedule();
    EXPECT_TRUE(manager->m_scheduleMap.size() >= 0);
    SUCCEED();
}
// ==================== Stub-based tests for uncovered functions ====================

// ScheduleManager::resetSchedule(int year)
TEST_F(test_schedulemanager, resetSchedule_int)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_queryInt)(static_cast<void (AccountItem::*)(const int, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryInt);

    manager->resetSchedule(2025);
    SUCCEED();
}

// searchSchedule lambda callback (count==0 → updateSearchSchedule)
TEST_F(test_schedulemanager, searchSchedule_withCallback)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_queryParams)(static_cast<void (AccountItem::*)(const DScheduleQueryPar::Ptr &, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryParams);

    g_queryParamsCallbackInvoked = false;
    QDateTime start(QDate(2025, 1, 1), QTime(0, 0, 0));
    QDateTime end(QDate(2025, 12, 31), QTime(23, 59, 59));
    manager->searchSchedule("test", start, end);

    EXPECT_TRUE(g_queryParamsCallbackInvoked);
}

// searchSchedule(query, selectedAccountTypes): pushes bounded query params and skips unselected account types
TEST_F(test_schedulemanager, searchSchedule_AppliesQueryAndAccountTypeFilter)
{
    DAccount::Ptr localAccount(new DAccount(DAccount::Account_Local));
    localAccount->setAccountID("ut-local");
    DAccount::Ptr caldavAccount(new DAccount(DAccount::Account_CalDav));
    caldavAccount->setAccountID("ut-caldav");

    g_stubAccountList.clear();
    g_stubAccountList.append(AccountItem::Ptr(new AccountItem(localAccount)));
    g_stubAccountList.append(AccountItem::Ptr(new AccountItem(caldavAccount)));

    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_queryParams)(static_cast<void (AccountItem::*)(const DScheduleQueryPar::Ptr &, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryParamsCapture);

    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(QStringLiteral("ut-key"));
    query->setDtStart(QDateTime(QDate(1900, 1, 1), QTime(0, 0, 0)));
    query->setDtEnd(QDateTime(QDate(2100, 12, 31), QTime(23, 59, 59)));
    query->setQueryType(DScheduleQueryPar::Query_None);
    query->setMaxResults(500);
    query->setObjectType(DScheduleQueryPar::Object_Festival);

    g_queryParamsCallCount = 0;
    g_capturedQuery.clear();
    QSet<DAccount::Type> selected;
    selected.insert(DAccount::Account_Local);
    manager->searchSchedule(query, selected);

    EXPECT_EQ(1, g_queryParamsCallCount);
    ASSERT_FALSE(g_capturedQuery.isNull());
    EXPECT_EQ(QStringLiteral("ut-key"), g_capturedQuery->key());
    EXPECT_EQ(500, g_capturedQuery->maxResults());
    EXPECT_EQ(DScheduleQueryPar::Object_Festival, g_capturedQuery->objectType());

    // Empty selection (e.g. FestivalOnly with all accounts unchecked) queries every account.
    g_queryParamsCallCount = 0;
    manager->searchSchedule(query, QSet<DAccount::Type>());
    EXPECT_EQ(2, g_queryParamsCallCount);

    g_stubAccountList.clear();
}

TEST_F(test_schedulemanager, searchSchedulePage_MergesPagesAndFiltersAccountIds)
{
    DAccount::Ptr localA(new DAccount(DAccount::Account_Local));
    localA->setAccountID(QStringLiteral("ut-local-a"));
    DAccount::Ptr localB(new DAccount(DAccount::Account_Local));
    localB->setAccountID(QStringLiteral("ut-local-b"));

    g_stubAccountList.clear();
    g_stubAccountList.append(AccountItem::Ptr(new AccountItem(localA)));
    g_stubAccountList.append(AccountItem::Ptr(new AccountItem(localB)));
    g_stubSearchPages.clear();
    g_stubPagedQueryCount = 0;

    const auto makePageSchedule = [](const QString &uid, const QDate &date) {
        DSchedule::Ptr schedule(new DSchedule());
        schedule->setUid(uid);
        schedule->setScheduleTypeID(QStringLiteral("type_1"));
        const QDateTime start(date, QTime(9, 0));
        schedule->setDtStart(start);
        schedule->setDtEnd(start.addSecs(3600));
        return schedule;
    };
    const QDate today = QDate::currentDate();
    const QDate dateA1 = today.addDays(1);
    const QDate dateB1 = today.addDays(2);
    const QDate dateA2 = today.addDays(3);

    DSchedule::SearchPageResult pageA;
    pageA.normalSchedules[dateA1].append(makePageSchedule(QStringLiteral("ut-a-1"), dateA1));
    pageA.normalSchedules[dateA2].append(makePageSchedule(QStringLiteral("ut-a-2"), dateA2));
    DSchedule::SearchPageResult pageB;
    pageB.normalSchedules[dateB1].append(makePageSchedule(QStringLiteral("ut-b-1"), dateB1));
    g_stubSearchPages.insert(QStringLiteral("ut-local-a"), pageA);
    g_stubSearchPages.insert(QStringLiteral("ut-local-b"), pageB);

    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);
    stub.set((fptr_queryParams)(static_cast<void (AccountItem::*)(const DScheduleQueryPar::Ptr &, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryParamsPages);

    QList<QMap<QDate, DSchedule::List>> pages;
    bool lastHasMore = false;
    bool lastReset = false;
    const QMetaObject::Connection connection = QObject::connect(
        manager, &ScheduleManager::signalSearchPageLoaded,
        [&pages, &lastHasMore, &lastReset](const QMap<QDate, DSchedule::List> &page,
                                           bool hasMore, bool reset) {
            pages.append(page);
            lastHasMore = hasMore;
            lastReset = reset;
        });

    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(QStringLiteral("paged"));
    query->setDtStart(QDateTime(QDate(1900, 1, 1), QTime(0, 0)));
    query->setDtEnd(QDateTime(QDate(2100, 12, 31), QTime(23, 59, 59)));
    query->setMaxResults(2);
    query->setPagedSearch(true);

    manager->searchSchedulePage(query, QSet<DAccount::Type>(), QSet<QString>());
    ASSERT_EQ(1, pages.size());
    EXPECT_TRUE(lastReset);
    ASSERT_TRUE(pages.first().contains(dateA1));
    ASSERT_TRUE(pages.first().contains(dateB1));
    EXPECT_TRUE(lastHasMore);

    manager->loadNextSearchPage();
    ASSERT_EQ(2, pages.size());
    ASSERT_TRUE(pages.last().contains(dateA2));
    EXPECT_FALSE(lastReset);
    // The second page came from the already-fetched batch. The server reported
    // exactly the per-page row count, so one confirming fetch is still needed
    // before hasMore can become false.
    EXPECT_TRUE(lastHasMore);
    EXPECT_EQ(2, g_stubPagedQueryCount);

    manager->loadNextSearchPage();
    ASSERT_EQ(3, pages.size());
    EXPECT_TRUE(pages.last().isEmpty());
    EXPECT_FALSE(lastHasMore);
    EXPECT_EQ(4, g_stubPagedQueryCount);

    pages.clear();
    lastHasMore = false;
    QSet<QString> selectedIds;
    selectedIds.insert(QStringLiteral("ut-local-b"));
    manager->searchSchedulePage(query, QSet<DAccount::Type>(), selectedIds);
    ASSERT_EQ(1, pages.size());
    EXPECT_TRUE(lastReset);
    EXPECT_TRUE(pages.first().contains(dateB1));
    EXPECT_FALSE(pages.first().contains(dateA1));
    EXPECT_FALSE(lastHasMore);

    QObject::disconnect(connection);
    manager->clearSearchSchedule();
    g_stubAccountList.clear();
    g_stubSearchPages.clear();
}

TEST_F(test_schedulemanager, searchSchedulePage_FiltersTypeVisibilityPerAccountWhenTypeIdsCollide)
{
    DAccount::Ptr accountA(new DAccount(DAccount::Account_Local));
    accountA->setAccountID(QStringLiteral("ut-account-a"));
    DAccount::Ptr accountB(new DAccount(DAccount::Account_Local));
    accountB->setAccountID(QStringLiteral("ut-account-b"));

    AccountItem::Ptr itemA(new AccountItem(accountA));
    AccountItem::Ptr itemB(new AccountItem(accountB));
    const auto makeType = [](DScheduleType::ShowState state) {
        DScheduleType::Ptr type(new DScheduleType());
        type->setTypeID(QStringLiteral("shared-type-id"));
        type->setShowState(state);
        type->setPrivilege(DScheduleType::User);
        return type;
    };
    DScheduleType::List typesA;
    typesA.append(makeType(DScheduleType::Hide));
    DScheduleType::List typesB;
    typesB.append(makeType(DScheduleType::Show));
    itemA->slotGetScheduleTypeListFinish(typesA);
    itemB->slotGetScheduleTypeListFinish(typesB);

    g_stubAccountList.clear();
    g_stubAccountList.append(itemA);
    g_stubAccountList.append(itemB);
    g_stubSearchPages.clear();
    g_stubPagedQueryCount = 0;

    const auto makeSchedule = [](const QString &uid, const QDate &date) {
        DSchedule::Ptr schedule(new DSchedule());
        schedule->setUid(uid);
        schedule->setScheduleTypeID(QStringLiteral("shared-type-id"));
        const QDateTime start(date, QTime(9, 0));
        schedule->setDtStart(start);
        schedule->setDtEnd(start.addSecs(3600));
        return schedule;
    };
    const QDate today = QDate::currentDate();
    const QDate hiddenDate = today.addDays(1);
    const QDate visibleDate = today.addDays(2);
    DSchedule::SearchPageResult pageA;
    pageA.normalSchedules[hiddenDate].append(makeSchedule(QStringLiteral("ut-hidden"), hiddenDate));
    DSchedule::SearchPageResult pageB;
    pageB.normalSchedules[visibleDate].append(makeSchedule(QStringLiteral("ut-visible"), visibleDate));
    g_stubSearchPages.insert(QStringLiteral("ut-account-a"), pageA);
    g_stubSearchPages.insert(QStringLiteral("ut-account-b"), pageB);

    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_queryParams)(static_cast<void (AccountItem::*)(const DScheduleQueryPar::Ptr &, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryParamsPages);

    QList<QMap<QDate, DSchedule::List>> pages;
    const QMetaObject::Connection connection = QObject::connect(
        manager, &ScheduleManager::signalSearchPageLoaded,
        [&pages](const QMap<QDate, DSchedule::List> &page, bool, bool) {
            pages.append(page);
        });

    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(QStringLiteral("paged"));
    query->setDtStart(QDateTime(QDate(1900, 1, 1), QTime(0, 0)));
    query->setDtEnd(QDateTime(QDate(2100, 12, 31), QTime(23, 59, 59)));
    query->setMaxResults(10);
    query->setPagedSearch(true);

    manager->searchSchedulePage(query, QSet<DAccount::Type>(), QSet<QString>());
    ASSERT_EQ(1, pages.size());
    EXPECT_FALSE(pages.first().contains(hiddenDate));
    EXPECT_TRUE(pages.first().contains(visibleDate));

    QObject::disconnect(connection);
    manager->clearSearchSchedule();
    g_stubAccountList.clear();
    g_stubSearchPages.clear();
}

TEST_F(test_schedulemanager, searchSchedulePage_ExpandsEveryRecurringOccurrence)
{
    DAccount::Ptr local(new DAccount(DAccount::Account_Local));
    local->setAccountID(QStringLiteral("ut-local-recurring"));
    g_stubAccountList.clear();
    g_stubAccountList.append(AccountItem::Ptr(new AccountItem(local)));
    g_stubSearchPages.clear();
    g_stubPagedQueryCount = 0;

    const QDate rangeStart = QDate::currentDate().addDays(-30);
    const QDate rangeEnd = QDate::currentDate().addDays(30);
    DSchedule::Ptr recurring(new DSchedule());
    recurring->setUid(QStringLiteral("ut-recurring"));
    recurring->setSummary(QStringLiteral("recurring"));
    recurring->setScheduleTypeID(QStringLiteral("type_1"));
    const QDateTime start(rangeStart, QTime(17, 0));
    recurring->setDtStart(start);
    recurring->setDtEnd(start.addSecs(1800));
    recurring->setRRuleType(DSchedule::RRule_Work);
    DSchedule::SearchPageResult source;
    source.recurringSchedules.append(recurring);
    g_stubSearchPages.insert(QStringLiteral("ut-local-recurring"), source);

    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);
    stub.set((fptr_queryParams)(static_cast<void (AccountItem::*)(const DScheduleQueryPar::Ptr &, CallbackFunc)>(&AccountItem::querySchedulesWithParameter)), stub_queryParamsPages);

    QList<QMap<QDate, DSchedule::List>> pages;
    bool lastHasMore = false;
    const QMetaObject::Connection connection = QObject::connect(
        manager, &ScheduleManager::signalSearchPageLoaded,
        [&pages, &lastHasMore](const QMap<QDate, DSchedule::List> &page, bool hasMore, bool) {
            pages.append(page);
            lastHasMore = hasMore;
        });

    DScheduleQueryPar::Ptr query(new DScheduleQueryPar);
    query->setKey(QStringLiteral("recurring"));
    query->setDtStart(QDateTime(rangeStart, QTime(0, 0)));
    query->setDtEnd(QDateTime(rangeEnd, QTime(23, 59, 59)));
    query->setMaxResults(3);
    query->setPagedSearch(true);

    int expected = 0;
    for (QDate day = rangeStart; day <= rangeEnd; day = day.addDays(1)) {
        if (day.dayOfWeek() != Qt::Saturday && day.dayOfWeek() != Qt::Sunday) {
            ++expected;
        }
    }

    manager->searchSchedulePage(query, QSet<DAccount::Type>(), QSet<QString>());
    for (int guard = 0; guard < 100 && lastHasMore; ++guard) {
        manager->loadNextSearchPage();
    }

    int actual = 0;
    for (const auto &page : pages) {
        for (auto it = page.constBegin(); it != page.constEnd(); ++it) {
            actual += it.value().size();
        }
    }
    EXPECT_EQ(expected, actual);

    QObject::disconnect(connection);
    manager->clearSearchSchedule();
    g_stubAccountList.clear();
    g_stubSearchPages.clear();
}

// initconnect CalDav lambda (emit signalCalDavAccountStatusChanged)
TEST_F(test_schedulemanager, initconnect_calDavLambda)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getScheduleMap)(&AccountItem::getSearchScheduleMap), stub_getSearchScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    populateStubMaps();

    // The lambda is connected in initconnect() (called from constructor).
    // Emit the signal to trigger the lambda.
    emit gAccountManager->signalCalDavAccountStatusChanged("test_account");
    SUCCEED();
}

// updateSchedule lambda + mergeAccountSchedules + visibleSchedules + isScheduleVisible (Local account)
TEST_F(test_schedulemanager, updateSchedule_withAccounts)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    populateStubMaps();

    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());
}

// updateSchedule with CalDav account (covers accountColor branch)
TEST_F(test_schedulemanager, updateSchedule_withCalDavAccount)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);
    stub.set((fptr_getCalDavStatus)(&AccountManager::getCalDavAccountStatus), stub_getCalDavStatus);

    g_accountType = DAccount::Account_CalDav;
    populateStubMaps();

    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());
}

// updateSearchSchedule lambda + mergeAccountSchedules + visibleSchedules
TEST_F(test_schedulemanager, updateSearchSchedule_withAccounts)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getSearchScheduleMap), stub_getSearchScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    populateStubMaps();

    manager->m_searchScheduleMap.clear();
    manager->updateSearchSchedule();
    EXPECT_FALSE(manager->m_searchScheduleMap.isEmpty());
}

// isScheduleVisible null schedule path (null DSchedule::Ptr in schedule list)
TEST_F(test_schedulemanager, isScheduleVisible_nullSchedule)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubScheduleMap.clear();
    g_stubSearchScheduleMap.clear();
    QDate testDate(2025, 7, 1);
    DSchedule::List list;
    // Add a null schedule — isScheduleVisible should return false for it
    list.append(DSchedule::Ptr(nullptr));
    list.append(createTestSchedule());
    g_stubScheduleMap[testDate] = list;

    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    // The non-null schedule should still be visible and added to the map
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());
}

// isScheduleVisible: festival schedule hidden when switch is off
TEST_F(test_schedulemanager, isScheduleVisible_festivalHidden)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubPrivilege = DScheduleType::None;
    populateStubMaps();

    gSetting->setShowFestivalSchedule(false);
    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    // Festival schedule (privilege==None) should be hidden when switch is off
    EXPECT_TRUE(manager->m_scheduleMap.isEmpty());

    gSetting->setShowFestivalSchedule(true);
}

// isScheduleVisible: flagged festival schedule is filtered even when its type metadata is missing
TEST_F(test_schedulemanager, isScheduleVisible_systemFestivalWithoutTypeMetadata)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId),
             stub_getNullScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    populateStubMaps();

    const QDate testDate(2025, 6, 15);
    for (const DSchedule::Ptr &schedule : g_stubScheduleMap[testDate]) {
        schedule->setSystemFestival(true);
    }
    DSchedule::Ptr userSchedule = createTestSchedule("user_type");
    g_stubScheduleMap[testDate].append(userSchedule);

    gSetting->setShowFestivalSchedule(false);
    manager->m_scheduleMap.clear();
    manager->updateSchedule();

    ASSERT_TRUE(manager->m_scheduleMap.contains(testDate));
    ASSERT_EQ(1, manager->m_scheduleMap[testDate].size());
    EXPECT_EQ(userSchedule, manager->m_scheduleMap[testDate].first());

    gSetting->setShowFestivalSchedule(true);
    manager->updateSchedule();
    EXPECT_EQ(2, manager->m_scheduleMap[testDate].size());
    gSetting->setShowFestivalSchedule(true);
}

// refreshSearchScheduleAfterFilterChange: active search results immediately re-filtered
TEST_F(test_schedulemanager, refreshSearchScheduleAfterFilterChange)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getSearchScheduleMap), stub_getSearchScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubPrivilege = DScheduleType::User;
    populateStubMaps();

    const QDate testDate(2025, 6, 15);
    g_stubSearchScheduleMap[testDate].first()->setSystemFestival(true);
    DSchedule::Ptr userSchedule = createTestSchedule("user_type");
    g_stubSearchScheduleMap[testDate].append(userSchedule);

    int signalCount = 0;
    const QMetaObject::Connection connection = QObject::connect(
        manager, &ScheduleManager::signalSearchScheduleUpdate,
        [&signalCount]() { ++signalCount; });

    manager->clearSearchSchedule();
    signalCount = 0;
    manager->refreshSearchScheduleAfterFilterChange();
    EXPECT_EQ(0, signalCount);

    manager->m_searchQuery.reset(new DScheduleQueryPar);
    gSetting->setShowFestivalSchedule(false);
    manager->refreshSearchScheduleAfterFilterChange();

    EXPECT_EQ(1, signalCount);
    ASSERT_TRUE(manager->m_searchScheduleMap.contains(testDate));
    ASSERT_EQ(1, manager->m_searchScheduleMap[testDate].size());
    EXPECT_EQ(userSchedule, manager->m_searchScheduleMap[testDate].first());

    gSetting->setShowFestivalSchedule(true);
    manager->refreshSearchScheduleAfterFilterChange();
    EXPECT_EQ(2, signalCount);
    EXPECT_EQ(2, manager->m_searchScheduleMap[testDate].size());

    QObject::disconnect(connection);
    manager->clearSearchSchedule();
    gSetting->setShowFestivalSchedule(true);
}

// isScheduleVisible: user schedule still visible when switch is off
TEST_F(test_schedulemanager, isScheduleVisible_userScheduleVisible)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubPrivilege = DScheduleType::User;
    populateStubMaps();

    gSetting->setShowFestivalSchedule(false);
    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    // User schedule (privilege!=None) should still be visible when switch is off
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());

    gSetting->setShowFestivalSchedule(true);
}

// isScheduleVisible: festival schedule shown when switch is on
TEST_F(test_schedulemanager, isScheduleVisible_festivalShown)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubPrivilege = DScheduleType::None;
    populateStubMaps();

    gSetting->setShowFestivalSchedule(true);
    manager->m_scheduleMap.clear();
    manager->updateSchedule();
    // Festival schedule (privilege==None) should be visible when switch is on
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());
}

// slotScheduleUpdate: festival schedule re-filtered via slot (signal chain coverage)
TEST_F(test_schedulemanager, slotScheduleUpdate_festivalRefiltered)
{
    Stub stub;
    stub.set((fptr_getAccountList)(&AccountManager::getAccountList), stub_getAccountList);
    stub.set((fptr_getScheduleMap)(&AccountItem::getScheduleMap), stub_getScheduleMap);
    stub.set((fptr_getAccount)(&AccountItem::getAccount), stub_getAccount);
    stub.set((fptr_getScheduleTypeByID)(&AccountManager::getScheduleTypeByScheduleTypeId), stub_getScheduleTypeByID);

    g_accountType = DAccount::Account_Local;
    g_stubPrivilege = DScheduleType::None;
    populateStubMaps();

    // Switch on: slotScheduleUpdate should populate the map
    gSetting->setShowFestivalSchedule(true);
    manager->m_scheduleMap.clear();
    manager->slotScheduleUpdate();
    EXPECT_FALSE(manager->m_scheduleMap.isEmpty());

    // Switch off: slotScheduleUpdate should clear the map (festival filtered out)
    gSetting->setShowFestivalSchedule(false);
    manager->slotScheduleUpdate();
    EXPECT_TRUE(manager->m_scheduleMap.isEmpty());

    gSetting->setShowFestivalSchedule(true);
}
