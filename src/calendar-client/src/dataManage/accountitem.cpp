// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "accountitem.h"
#include "doanetworkdbus.h"
#include "commondef.h"

#include <QSet>
#include <QTimer>

AccountItem::AccountItem(const DAccount::Ptr &account, QObject *parent)
    : QObject(parent)
    , m_account(account)
    , m_dbusRequest(new DbusAccountRequest(account->dbusPath(), account->dbusInterface(), this))
{
    qCDebug(ClientLogger) << "Creating AccountItem for account:" << account->accountName() << "type:" << account->accountType();
    initConnect();
}

void AccountItem::initConnect()
{
    qCDebug(ClientLogger) << "Initializing connections for account:" << m_account->accountName();
    connect(m_dbusRequest, &DbusAccountRequest::signalGetAccountInfoFinish, this, &AccountItem::slotGetAccountInfoFinish);
    connect(m_dbusRequest, &DbusAccountRequest::signalGetScheduleTypeListFinish, this, &AccountItem::slotGetScheduleTypeListFinish);
    connect(m_dbusRequest, &DbusAccountRequest::signalGetScheduleListFinish, this, &AccountItem::slotGetScheduleListFinish);
    connect(m_dbusRequest, &DbusAccountRequest::signalGetSysColorsFinish, this, &AccountItem::slotGetSysColorsFinish);
    connect(m_dbusRequest, &DbusAccountRequest::signalSearchScheduleListFinish, this, &AccountItem::slotSearchScheduleListFinish);
    connect(m_dbusRequest, &DbusAccountRequest::signalDtLastUpdate, this, &AccountItem::signalDtLastUpdate);
    connect(m_dbusRequest, &DbusAccountRequest::signalAccountStateChange, this, &AccountItem::signalAccountStateChange);
    connect(m_dbusRequest, &DbusAccountRequest::signalSyncStateChange, this, &AccountItem::slotSyncStateChange);
    connect(m_dbusRequest, &DbusAccountRequest::signalAccountStateChange, this, &AccountItem::slotAccountStateChange);
    connect(m_dbusRequest, &DbusAccountRequest::signalSearchUpdate, this, &AccountItem::slotSearchUpdata);
    connect(m_dbusRequest, &DbusAccountRequest::signalCalDavScheduleCreateFailed, this,
            [this](int createFailure) {
        emit signalCalDavScheduleCreateFailed(m_account->accountID(), createFailure);
    });
}

/**
 * @brief AccountItem::getSyncMsg
 * 同步状态码转状态说明
 * @param code 状态码
 * @return
 */
QString AccountItem::getSyncMsg(DAccount::AccountSyncState code)
{
    qCDebug(ClientLogger) << "Getting sync message for state code:" << code;
    QString msg = "";
    switch (code) {
    case DAccount::Sync_Normal:
        qCDebug(ClientLogger) << "Sync state: Normal";
        msg = tr("Sync successful");
        break;
    case DAccount::Sync_NetworkAnomaly:
        qCDebug(ClientLogger) << "Sync state: Network anomaly";
        msg = tr("Network error");
        break;
    case DAccount::Sync_ServerException:
        qCDebug(ClientLogger) << "Sync state: Server exception";
        msg = tr("Server exception");
        break;
    case DAccount::Sync_StorageFull:
        qCDebug(ClientLogger) << "Sync state: Storage full";
        msg = tr("Storage full");
        break;
    }
    return msg;
}

/**
 * @brief AccountItem::resetAccount
 * 重新获取帐户相关数据
 */
void AccountItem::resetAccount()
{
    qCDebug(ClientLogger) << "Resetting account data"
                            << "accountId:" << m_account->accountID()
                            << "accountName:" << m_account->accountName();

    // CalDAV data is synchronized only for the rolling window around today.
    QDate currentDate = QDate::currentDate();
    if (!currentDate.isValid()) {
        qCWarning(ClientLogger) << "Current system date is invalid, aborting data load";
        return;
    }

    const bool isCalDav = m_account->accountType() == DAccount::Account_CalDav;
    const int monthsBefore = isCalDav ? 1 : 3;
    const int monthsAfter = isCalDav ? 6 : 3;
    QDate startMonth = currentDate.addMonths(-monthsBefore);
    QDate endMonth = currentDate.addMonths(monthsAfter);
    QDate startDate = isCalDav ? startMonth : QDate(startMonth.year(), startMonth.month(), 1);
    QDate endDate = isCalDav ? endMonth : QDate(endMonth.year(), endMonth.month(), endMonth.daysInMonth());

    QDateTime start(startDate, QTime(0, 0, 0));
    QDateTime end(endDate, QTime(23, 59, 59));

    qCDebug(ClientLogger) << "Loading schedules"
                            << "accountId:" << m_account->accountID()
                            << "start:" << start
                            << "end:" << end;
    querySchedulesWithParameter(start, end);

    m_dbusRequest->getScheduleTypeList();
    m_dbusRequest->getSysColors();
}

/**
 * @brief AccountItem::getAccount
 * 获取帐户数据
 * @return
 */
DAccount::Ptr AccountItem::getAccount()
{
    return m_account;
}

void AccountItem::updateAccount(const DAccount::Ptr &account)
{
    if (!account.isNull() && account->accountID() == m_account->accountID()) {
        m_account = account;
        emit signalAccountDataUpdate();
    }
}

//获取日程
QMap<QDate, DSchedule::List> AccountItem::getScheduleMap()
{
    // qCDebug(ClientLogger) << "Getting schedule map with" << m_scheduleMap.size() << "dates for account:" << m_account->accountName();
    return m_scheduleMap;
}

void AccountItem::clearSearchScheduleMap()
{
    m_searchedScheduleMap.clear();
}

QMap<QDate, DSchedule::List> AccountItem::getSearchScheduleMap()
{
    // qCDebug(ClientLogger) << "Getting search schedule map with" << m_searchedScheduleMap.size() << "dates for account:" << m_account->accountName();
    return m_searchedScheduleMap;
}

/**
 * @brief getScheduleTypeList      获取日程类型信息集
 * @return
 */
DScheduleType::List AccountItem::getScheduleTypeList()
{
    qCDebug(ClientLogger) << "Getting schedule type list for account:" << m_account->accountName();
    DScheduleType::List list;
    for (DScheduleType::Ptr p : m_scheduleTypeList) {
        if (p->privilege() != DScheduleType::None) {
            list.push_back(p);
        }
    }
    qCDebug(ClientLogger) << "Returning" << list.size() << "schedule types";
    return list;
}

//根据类型ID获取日程类型
DScheduleType::Ptr AccountItem::getScheduleTypeByID(const QString &typeID)
{
    qCDebug(ClientLogger) << "Getting schedule type by ID:" << typeID;
    for (DScheduleType::Ptr p : m_scheduleTypeList) {
        if (p->typeID() == typeID) {
            qCDebug(ClientLogger) << "Found schedule type:" << p->displayName();
            return p;
        }
    }
    qCDebug(ClientLogger) << "Schedule type not found for ID:" << typeID;
    return nullptr;
}

DScheduleType::Ptr AccountItem::getScheduleTypeByName(const QString &typeName)
{
    qCDebug(ClientLogger) << "Getting schedule type by name:" << typeName;
    for (DScheduleType::Ptr p : m_scheduleTypeList) {
        if (p->typeName() == typeName || p->displayName() == typeName) {
            qCDebug(ClientLogger) << "Found schedule type with ID:" << p->typeID();
            return p;
        }
    }
    qCDebug(ClientLogger) << "Schedule type not found for name:" << typeName;
    return nullptr;
}

DTypeColor::List AccountItem::getColorTypeList()
{
    // qCDebug(ClientLogger) << "Getting color type list with" << m_typeColorList.size() << "colors";
    return m_typeColorList;
}

/**
 * @brief AccountItem::isCanSyncShedule
 * 获取日程是否可以同步
 * @return
 */
bool AccountItem::isCanSyncShedule()
{
    qCDebug(ClientLogger) << "Checking if can sync schedule for account:" << m_account->accountName();
    if (getAccount()->accountType() != DAccount::Account_UnionID) {
        qCDebug(ClientLogger) << "Not a UnionID account, can sync schedule";
        return true;
    }
    DOANetWorkDBus netManger;
    bool canSync = getAccount()->accountState().testFlag(DAccount::Account_Calendar)
           && getAccount()->accountState().testFlag(DAccount::Account_Open) && netManger.getNetWorkState() == DOANetWorkDBus::Active;
    qCDebug(ClientLogger) << "Can sync schedule:" << canSync;
    return canSync;
}

/**
 * @brief AccountItem::isCanSyncSetting
 * 获取通用设置是否可以同步
 * @return
 */
bool AccountItem::isCanSyncSetting()
{
    qCDebug(ClientLogger) << "Checking if can sync settings for account:" << m_account->accountName();
    if (!getAccount().isNull() && getAccount()->accountType() != DAccount::Account_UnionID) {
        qCDebug(ClientLogger) << "Not a UnionID account, can sync settings";
        return true;
    }
    DOANetWorkDBus netManger;
    bool canSync = getAccount()->accountState().testFlag(DAccount::Account_Setting)
           && getAccount()->accountState().testFlag(DAccount::Account_Open) && netManger.getNetWorkState() == DOANetWorkDBus::Active;
    qCDebug(ClientLogger) << "Can sync settings:" << canSync;
    return canSync;
}

bool AccountItem::isEnableForUosAccount()
{
    qCDebug(ClientLogger) << "Checking if account is enabled for UOS account:" << m_account->accountName();
    if (getAccount()->accountType() != DAccount::Account_UnionID) {
        qCDebug(ClientLogger) << "Not a UnionID account, not enabled for UOS";
        return false;
    }

    DOANetWorkDBus netManger;
    bool isEnabled = getAccount()->accountState().testFlag(DAccount::Account_Open) && netManger.getNetWorkState() == DOANetWorkDBus::Active;
    qCDebug(ClientLogger) << "Is enabled for UOS account:" << isEnabled;
    return isEnabled;
}

/**
 * @brief AccountItem::setAccountExpandStatus
 * 更新帐户列表展开状态
 * @param expandStatus 展开状态
 */
void AccountItem::setAccountExpandStatus(bool expandStatus)
{
    qCDebug(ClientLogger) << "Setting account expand status to:" << expandStatus << "for account:" << m_account->accountName();
    m_account->setIsExpandDisplay(expandStatus);
    m_dbusRequest->setAccountExpandStatus(expandStatus);
}

void AccountItem::setAccountState(DAccount::AccountStates state)
{
    qCDebug(ClientLogger) << "Setting account state to:" << state << "for account:" << m_account->accountName();
    m_account->setAccountState(state);
    m_dbusRequest->setAccountState(state);
    emit signalAccountStateChange();
}

void AccountItem::setSyncFreq(DAccount::SyncFreqType freq)
{
    qCDebug(ClientLogger) << "Setting sync frequency to:" << freq << "for account:" << m_account->accountName();
    m_account->setSyncFreq(freq);
    QString syncFreq = DAccount::syncFreqToJsonString(m_account);
    m_dbusRequest->setSyncFreq(syncFreq);
}

DAccount::AccountStates AccountItem::getAccountState()
{
    DAccount::AccountStates state = m_dbusRequest->getAccountState();
    // qCDebug(ClientLogger) << "Getting account state:" << state << "for account:" << m_account->accountName();
    return state;
}

bool AccountItem::getSyncState()
{
    bool syncState = m_dbusRequest->getSyncState();
    // qCDebug(ClientLogger) << "Getting sync state:" << syncState << "for account:" << m_account->accountName();
    return syncState;
}

DAccount::SyncFreqType AccountItem::getSyncFreq()
{
    qCDebug(ClientLogger) << "Getting sync frequency for account:" << m_account->accountName();
    QString syncFreq = m_dbusRequest->getSyncFreq();
    DAccount::syncFreqFromJsonString(m_account, syncFreq);
    qCDebug(ClientLogger) << "Sync frequency:" << m_account->syncFreq();
    return m_account->syncFreq();
}

/**
 * @brief AccountItem::createJobType
 * 创建日程类型
 * @param typeInfo 日程类型数据
 * @param callback
 */
void AccountItem::createJobType(const DScheduleType::Ptr &typeInfo, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Creating job type:" << typeInfo->displayName() << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    typeInfo->setPrivilege(DScheduleType::User);
    m_dbusRequest->createScheduleType(typeInfo);
}

/**
 * @brief AccountItem::updateScheduleType
 * 更新类型信息
 * @param typeInfo 新的日程类型数据
 * @param callback
 */
void AccountItem::updateScheduleType(const DScheduleType::Ptr &typeInfo, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Updating schedule type:" << typeInfo->displayName() << "ID:" << typeInfo->typeID() << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->updateScheduleType(typeInfo);
}

/**
 * @brief AccountItem::updateScheduleTypeShowState
 * 更新类型显示状态
 * @param scheduleInfo
 * @param callback
 */
void AccountItem::updateScheduleTypeShowState(const DScheduleType::Ptr &scheduleInfo, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Updating schedule type show state for type:" << scheduleInfo->displayName() << "ID:" << scheduleInfo->typeID();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->updateScheduleTypeShowState(scheduleInfo);
}

/**
 * @brief AccountItem::deleteScheduleTypeByID
 * 根据类型ID删除日程类型
 * @param typeID    日程类型id
 * @param callback 回调函数
 */
void AccountItem::deleteScheduleTypeByID(const QString &typeID, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Deleting schedule type ID:" << typeID << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->deleteScheduleTypeByID(typeID);
}

/**
 * @brief AccountItem::scheduleTypeIsUsed
 * 类型是否被日程使用
 * @param typeID 日程类型id
 * @param callback 回调函数
 */
bool AccountItem::scheduleTypeIsUsed(const QString &typeID)
{
    qCDebug(ClientLogger) << "Checking if schedule type is used, ID:" << typeID;
    bool isUsed = m_dbusRequest->scheduleTypeByUsed(typeID);
    qCDebug(ClientLogger) << "Schedule type is used:" << isUsed;
    return isUsed;
}

/**
 * @brief AccountItem::createSchedule
 * 创建日程
 * @param scheduleInfo  日程数据
 * @param callback 回调函数
 */
void AccountItem::createSchedule(const DSchedule::Ptr &scheduleInfo, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Creating schedule:" << scheduleInfo->summary() << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->createSchedule(scheduleInfo);
}

/**
 * @brief AccountItem::updateSchedule
 * 更新日程
 * @param scheduleInfo 新的日程数据
 * @param callback 回调函数
 */
void AccountItem::updateSchedule(const DSchedule::Ptr &scheduleInfo, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Updating schedule:" << scheduleInfo->summary() << "ID:" << scheduleInfo->scheduleTypeID() << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->updateSchedule(scheduleInfo);
}

DSchedule::Ptr AccountItem::getScheduleByScheduleID(const QString &scheduleID)
{
    // qCDebug(ClientLogger) << "Getting schedule by ID:" << scheduleID;
    return m_dbusRequest->getScheduleByScheduleID(scheduleID);
}

/**
 * @brief AccountItem::deleteScheduleByID
 * 根据日程ID删除日程
 * @param schedule ID日程id
 * @param callback 回调函数
 */
void AccountItem::deleteScheduleByID(const QString &scheduleID, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Deleting schedule ID:" << scheduleID << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->deleteScheduleByScheduleID(scheduleID);
}

/**
 * @brief AccountItem::deleteSchedulesByTypeID
 * 根据类型ID删除日程
 * @param typeID 日程类型id
 * @param callback 回调函数
 */
void AccountItem::deleteSchedulesByTypeID(const QString &typeID, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Deleting all schedules for type ID:" << typeID << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->deleteSchedulesByScheduleTypeID(typeID);
}

void AccountItem::querySchedulesWithParameter(const int year, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Querying schedules for year:" << year << "account:" << m_account->accountName();
    QDateTime start(QDate(year, 1, 1), QTime(0, 0, 0));
    QDateTime end(QDate(year, 12, 31), QTime(23, 59, 59));
    querySchedulesWithParameter(start, end, callback);
}

void AccountItem::querySchedulesWithParameter(const QDateTime &start, const QDateTime &end, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Querying schedules from" << start.toString() << "to" << end.toString() << "for account:" << m_account->accountName();
    querySchedulesWithParameter("", start, end, callback);
}

void AccountItem::querySchedulesWithParameter(const QString &key, const QDateTime &start, const QDateTime &end, CallbackFunc callback)
{
    qCDebug(ClientLogger) << "Querying schedules"
                            << "accountId:" << m_account->accountID()
                            << "keyPresent:" << !key.isEmpty()
                            << "start:" << start
                            << "end:" << end;
    DScheduleQueryPar::Ptr ptr;
    ptr.reset(new DScheduleQueryPar);
    ptr->setKey(key);
    ptr->setDtStart(start);
    ptr->setDtEnd(end);
    querySchedulesWithParameter(ptr, callback);
}

/**
 * @brief AccountItem::querySchedulesWithParameter
 * 根据查询条件查询数据
 * @param params 查询条件
 * @param callback 回调函数
 */
void AccountItem::querySchedulesWithParameter(const DScheduleQueryPar::Ptr &params, CallbackFunc callback)
{
    DScheduleQueryPar::Ptr effectiveParams = params;
    if (m_account->accountType() == DAccount::Account_CalDav
        && params->queryType() == DScheduleQueryPar::Query_None
        && params->key().isEmpty()) {
        const QDateTime now = QDateTime::currentDateTime();
        const QDateTime rangeStart(now.date().addMonths(-1), QTime(0, 0), now.timeZone());
        const QDateTime rangeEnd(now.date().addMonths(6), QTime(23, 59, 59, 999), now.timeZone());

        effectiveParams.reset(new DScheduleQueryPar);
        effectiveParams->setKey(params->key());
        effectiveParams->setQueryType(params->queryType());
        effectiveParams->setQueryTop(params->queryTop());
        effectiveParams->setRruleType(params->rruleType());
        effectiveParams->setDtStart(qMax(params->dtStart(), rangeStart));
        effectiveParams->setDtEnd(qMin(params->dtEnd(), rangeEnd));
        if (effectiveParams->dtStart() > effectiveParams->dtEnd()) {
            m_preQuery = effectiveParams;
            QTimer::singleShot(0, this, [this, effectiveParams, callback]() {
                if (effectiveParams->key().isEmpty()) {
                    m_dbusRequest->completeEmptyScheduleQuery(effectiveParams);
                } else {
                    m_dbusRequest->completeEmptyScheduleSearchQuery();
                }
                if (callback) {
                    callback({0, QVariant()});
                }
            });
            return;
        }
    }

    qCDebug(ClientLogger) << "Querying schedules with parameters"
                            << "accountId:" << m_account->accountID()
                            << "keyPresent:" << !effectiveParams->key().isEmpty()
                            << "start:" << effectiveParams->dtStart()
                            << "end:" << effectiveParams->dtEnd();
    m_preQuery = effectiveParams;
    m_dbusRequest->setCallbackFunc(callback);
    m_dbusRequest->querySchedulesWithParameter(effectiveParams);
}

QString AccountItem::querySchedulesByExternal(const QString &key, const QDateTime &start, const QDateTime &end)
{
    qCDebug(ClientLogger) << "Querying schedules by external with key:" << key << "from" << start.toString() << "to" << end.toString() << "for account:" << m_account->accountName();
    DScheduleQueryPar::Ptr ptr;
    ptr.reset(new DScheduleQueryPar);
    ptr->setKey(key);
    ptr->setDtStart(start);
    ptr->setDtEnd(end);
    QString json;
    m_dbusRequest->querySchedulesByExternal(ptr, json);
    return json;
}

bool AccountItem::querySchedulesByExternal(const QString &key, const QDateTime &start, const QDateTime &end, QMap<QDate, DSchedule::List> &out)
{
    qCDebug(ClientLogger) << "Querying schedules by external with key:" << key << "from" << start.toString() << "to" << end.toString() << "for account:" << m_account->accountName();
    DScheduleQueryPar::Ptr ptr;
    ptr.reset(new DScheduleQueryPar);
    ptr->setKey(key);
    ptr->setDtStart(start);
    ptr->setDtEnd(end);
    QString json;
    if (m_dbusRequest->querySchedulesByExternal(ptr, json)) {
        out = DSchedule::fromQueryResult(json);
        qCDebug(ClientLogger) << "Successfully queried external schedules, got" << out.size() << "dates";
        return true;
    }
    qCDebug(ClientLogger) << "Failed to query external schedules";
    return false;
}

/**
 * @brief AccountItem::slotGetAccountInfoFinish
 * 获取帐户信息完成事件
 * @param account 帐户数据
 */
void AccountItem::slotGetAccountInfoFinish(DAccount::Ptr account)
{
    qCDebug(ClientLogger) << "Received account info update for:" << account->accountName() << "type:" << account->accountType();
    m_account = account;
    emit signalAccountDataUpdate();
}

/**
 * @brief AccountItem::slotGetScheduleTypeListFinish
 * 获取日程类型数据完成事件
 * @param scheduleTypeList 日程类型数据
 */
void AccountItem::slotGetScheduleTypeListFinish(DScheduleType::List scheduleTypeList)
{
    qCDebug(ClientLogger) << "Received" << scheduleTypeList.size() << "schedule types for account:" << m_account->accountName();
    m_scheduleTypeList = scheduleTypeList;

    // Keep already loaded schedules for other types while the asynchronous
    // type query completes, but remove schedules belonging to a deleted type
    // immediately. This prevents a local deletion from blanking or restoring
    // unrelated calendars during a refresh.
    QSet<QString> activeTypeIDs;
    for (const DScheduleType::Ptr &type : m_scheduleTypeList) {
        if (!type.isNull()) {
            activeTypeIDs.insert(type->typeID());
        }
    }
    const auto removeDeletedSchedules = [&activeTypeIDs](QMap<QDate, DSchedule::List> &scheduleMap) {
        for (auto iterator = scheduleMap.begin(); iterator != scheduleMap.end();) {
            DSchedule::List &schedules = iterator.value();
            for (auto schedule = schedules.begin(); schedule != schedules.end();) {
                if ((*schedule).isNull() || !activeTypeIDs.contains((*schedule)->scheduleTypeID())) {
                    schedule = schedules.erase(schedule);
                } else {
                    ++schedule;
                }
            }
            if (schedules.isEmpty()) {
                iterator = scheduleMap.erase(iterator);
            } else {
                ++iterator;
            }
        }
    };
    removeDeletedSchedules(m_scheduleMap);
    removeDeletedSchedules(m_searchedScheduleMap);

    emit signalScheduleTypeUpdate();
    emit signalAccountScheduleTypeUpdate(m_account->accountID());
}

/**
 * @brief AccountItem::slotGetScheduleListFinish
 * 获取日程数据完成事件
 * @param map 日程数据
 */
void AccountItem::slotGetScheduleListFinish(QMap<QDate, DSchedule::List> map)
{
    int scheduleCount = 0;
    for (const DSchedule::List &schedules : map) {
        scheduleCount += schedules.size();
    }
    qCDebug(ClientLogger) << "Received schedule list"
                            << "accountId:" << m_account->accountID()
                            << "dateCount:" << map.size()
                            << "scheduleCount:" << scheduleCount;
    m_scheduleMap = map;
    emit signalScheduleUpdate();
}

/**
 * @brief AccountItem::slotSearchScheduleListFinish
 * 搜索日程数据完成事件
 * @param map 日程数据
 */
void AccountItem::slotSearchScheduleListFinish(QMap<QDate, DSchedule::List> map)
{
    qCDebug(ClientLogger) << "Received search schedule list with" << map.size() << "dates for account:" << m_account->accountName();
    m_searchedScheduleMap = map;
    emit signalSearchScheduleUpdate();
}

/**
 * @brief AccountItem::slotGetSysColorsFinish
 * 获取系统颜色完成事件
 */
void AccountItem::slotGetSysColorsFinish(DTypeColor::List typeColorList)
{
    qCDebug(ClientLogger) << "Received" << typeColorList.size() << "system colors for account:" << m_account->accountName();
    m_typeColorList = typeColorList;
}

void AccountItem::slotAccountStateChange(DAccount::AccountStates state)
{
    qCDebug(ClientLogger) << "Account state changed to" << state << "for account:" << m_account->accountName();
    getAccount()->setAccountState(state);
    emit signalAccountStateChange();
}

void AccountItem::slotSyncStateChange(DAccount::AccountSyncState state)
{
    qCDebug(ClientLogger) << "Sync state changed to:" << state << "for account:" << m_account->accountName();
    getAccount()->setSyncState(state);
    emit signalSyncStateChange(state);
}

QString AccountItem::getDtLastUpdate()
{
    QString lastUpdate = m_dbusRequest->getDtLastUpdate();
    // qCDebug(ClientLogger) << "Getting last update time:" << lastUpdate << "for account:" << m_account->accountName();
    return lastUpdate;
}

void AccountItem::slotSearchUpdata()
{
    //如果存在查询则更新查询
    if (nullptr != m_preQuery) {
        qCDebug(ClientLogger) << "Updating search results for account:" << m_account->accountName();
        querySchedulesWithParameter(m_preQuery);
    }
}

void AccountItem::importSchedule(QString icsFilePath, QString typeID, bool cleanExists, CallbackFunc func)
{
    qCDebug(ClientLogger) << "Importing schedule from file:" << icsFilePath << "to type:" << typeID << "clean exists:" << cleanExists << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(func);
    m_dbusRequest->importSchedule(icsFilePath, typeID, cleanExists);
}

void AccountItem::exportSchedule(QString icsFilePath, QString typeID, CallbackFunc func)
{
    qCDebug(ClientLogger) << "Exporting schedule to file:" << icsFilePath << "from type:" << typeID << "for account:" << m_account->accountName();
    m_dbusRequest->setCallbackFunc(func);
    m_dbusRequest->exportSchedule(icsFilePath, typeID);
}
