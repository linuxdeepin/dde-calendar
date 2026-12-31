// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "daccountmodule.h"
#include "units.h"
#include "dscheduletype.h"
#include "dschedulequerypar.h"
#include "memcalstore.h"
#include "lunarandfestival/lunardateinfo.h"
#include "lunarandfestival/lunarmanager.h"
#include "dbus/dbusuiopenschedule.h"
#include "dalarmmanager.h"
#include "syncfilemanage.h"
#include "csystemdtimercontrol.h"
#include "dsyncdatafactory.h"
#include "unionIDDav/dunioniddav.h"
#include "ddatasyncbase.h"
#include "dbusnotify.h"
#include "daccountmanagerdatabase.h"
#include "dcaldavoutboxenqueuer.h"
#include "dcaldavrecoveryhandler.h"
#include "dcaldavaccountinfo.h"
#include "dcaldavvalidationerror.h"
#include "dcaldavcredentialstore.h"
#include "dcaldavcalendarinfo.h"
#include "dcaldavcalendardeletehelper.h"
#include "dcaldavcategoryinfo.h"
#include "dcaldavprofile.h"
#include "dcaldavxmlreader.h"
#include "dcaldavscheduletypefilter.h"

#include <QHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <memory>

#define UPDATEREMINDJOBTIMEINTERVAL 1000 * 60 * 10 //提醒任务更新时间间隔毫秒数（10分钟）

namespace {

bool usesLegacyNetworkSync(const DAccount::Ptr &account)
{
    return account->isNetWorkAccount() && account->accountType() != DAccount::Account_CalDav;
}

bool isCalDavRemoteScheduleType(const DScheduleType &scheduleType)
{
    return scheduleType.description() == QStringLiteral("CalDAV calendar")
        || scheduleType.description() == QStringLiteral("CalDAV category");
}

DCalDavCalendarInfo calDavCalendarForScheduleType(DAccountManagerDataBase *database,
                                                  const QString &accountID,
                                                  const QString &scheduleTypeID)
{
    DCalDavCalendarInfo calendar =
        database->getCalDavCalendarByScheduleTypeIDIncludingDisabled(accountID, scheduleTypeID);
    if (calendar.calendarId.isEmpty()) {
        const DCalDavCategoryInfo category =
            database->getCalDavCategoryMappingByScheduleTypeID(accountID, scheduleTypeID);
        if (!category.calendarId.isEmpty()) {
            calendar = database->getCalDavCalendarByIDIncludingDisabled(accountID, category.calendarId);
        }
    }
    return calendar;
}

DCalDavCalendarInfo writableCalDavCalendar(DAccountManagerDataBase *database,
                                           const QString &accountID,
                                           const QString &scheduleTypeID)
{
    DCalDavCalendarInfo calendar = database->getCalDavCalendarByScheduleTypeID(accountID, scheduleTypeID);
    if (calendar.calendarId.isEmpty()) {
        const DCalDavCategoryInfo category =
            database->getCalDavCategoryMappingByScheduleTypeID(accountID, scheduleTypeID);
        if (!category.calendarId.isEmpty()) {
            const DCalDavCalendarInfo::List calendars = database->getCalDavCalendarList(accountID);
            for (const DCalDavCalendarInfo &candidate : calendars) {
                if (candidate.enabled && candidate.calendarId == category.calendarId) {
                    calendar = candidate;
                    break;
                }
            }
        }
    }
    if (calendar.calendarId.isEmpty()
        || !(calendar.privileges & DCalDavXmlReader::WritePrivilege)) {
        return DCalDavCalendarInfo();
    }
    return calendar;
}

QUrl calDavEventUrl(const DCalDavCalendarInfo &calendar, const QString &uid)
{
    QUrl url(calendar.href);
    QString path = url.path();
    if (!path.endsWith(QLatin1Char('/'))) {
        path.append(QLatin1Char('/'));
    }
    path.append(QString::fromLatin1(QUrl::toPercentEncoding(uid)));
    path.append(QStringLiteral(".ics"));
    url.setPath(path);
    return url;
}

/**
 * @brief Builds the durable record used to recover a partially applied CalDAV change.
 * @param account Owning CalDAV account of the local schedule.
 * @param schedule Current local schedule serialized for recovery.
 * @param operation Intended local Create, Modify, or Delete operation.
 * @param mapping Persisted remote mapping, when an event already exists remotely.
 * @param calendar Writable calendar used to derive a new event URL when needed.
 * @return A recovery item sufficient to recreate the Outbox operation after restart.
 */
DCalDavRecoveryItem makeCalDavRecoveryItem(const DAccount::Ptr &account,
                                           const DSchedule::Ptr &schedule,
                                           DCalDavRecoveryItem::OperationType operation,
                                           const DCalDavEventMappingInfo &mapping,
                                           const DCalDavCalendarInfo &calendar)
{
    DCalDavRecoveryItem item;
    item.accountID = account->accountID();
    item.localScheduleID = schedule->uid();
    item.operationType = operation;
    item.scheduleIcs = DSchedule::toIcsString(schedule);
    item.calendarID = !mapping.calendarID.isEmpty() ? mapping.calendarID : calendar.calendarId;
    item.href = mapping.href;
    // A remote-first creation has a deterministic resource URL before the
    // local schedule is committed. Existing events without a mapping must not
    // invent one during recovery: the outbox can still reconcile a pending
    // Create/Modify operation using its normal mapping lookup.
    if (operation == DCalDavRecoveryItem::CreateOperation && item.href.isEmpty()
        && !calendar.calendarId.isEmpty()) {
        item.href = calDavEventUrl(calendar, schedule->uid()).toString();
    }
    item.etag = mapping.etag;
    item.originalIcs = mapping.originalIcs;
    item.createdAt = QDateTime::currentDateTimeUtc();
    return item;
}

} // namespace

DAccountModule::DAccountModule(const DAccount::Ptr &account,
                               DAccountManagerDataBase *calDavAccountManagerDatabase,
                               QObject *parent)
    : QObject(parent)
    , m_account(account)
    , m_accountDB(new DAccountDataBase(account))
    , m_alarm(new DAlarmManager)
    , m_dataSync(DSyncDataFactory::createDataSync(m_account))
    , m_calDavAccountManagerDatabase(calDavAccountManagerDatabase)
{
    qCDebug(ServiceLogger) << "DAccountModule constructor called for account:" << account->accountID();
    QString newDbPath = getDBPath();
    m_accountDB->setDBPath(newDbPath + "/" + account->dbName());
    m_accountDB->initDBData();
    m_accountDB->getAccountInfo(m_account);
    recoverPendingCalDavOperations();

    //关联打开日历界面
    connect(m_alarm.data(), &DAlarmManager::signalCallOpenCalendarUI, this, &DAccountModule::slotOpenCalendar);
    if (m_dataSync != nullptr) {
        connect(m_dataSync, &DDataSyncBase::signalSyncState, this, &DAccountModule::slotSyncState);
        connect(m_dataSync, &DDataSyncBase::signalUpdate, this, &DAccountModule::slotDateUpdate);
    }
    //关联关闭提醒弹窗
    connect(this, &DAccountModule::signalCloseNotification, m_alarm->getdbusnotify(), &DBusNotify::closeNotification);
    qCDebug(ServiceLogger) << "DAccountModule constructed for account:" << account->accountID();
}

DAccountModule::~DAccountModule()
{
    qCDebug(ServiceLogger) << "DAccountModule destructor called for account:" << (m_account ? m_account->accountID() : "unknown");
    if (m_dataSync != nullptr) {
        delete m_dataSync;
        m_dataSync = nullptr;
    }
}

QString DAccountModule::getAccountInfo()
{
    // qCDebug(ServiceLogger) << "Getting account info for:" << m_account->accountID();
    QString accountInfo;
    DAccount::toJsonString(m_account, accountInfo);
    return accountInfo;
}

bool DAccountModule::getExpand()
{
    // qCDebug(ServiceLogger) << "Getting expand state for account:" << m_account->accountID();
    return m_account->isExpandDisplay();
}

void DAccountModule::setExpand(const bool &isExpand)
{
    qCDebug(ServiceLogger) << "Setting expand state to" << isExpand << "for account:" << m_account->accountID();
    if (m_account->isExpandDisplay() != isExpand) {
        m_account->setIsExpandDisplay(isExpand);
        m_accountDB->updateAccountInfo();
    }
}

int DAccountModule::getAccountState()
{
    // qCDebug(ServiceLogger) << "Getting account state for:" << m_account->accountID();
    return int(m_account->accountState());
}

void DAccountModule::setAccountState(const int accountState)
{
    qCDebug(ServiceLogger) << "Setting account state to" << accountState << "for account:" << m_account->accountID();
    if (int(m_account->accountState()) != accountState) {
        m_account->setAccountState(static_cast<DAccount::AccountState>(accountState));
        m_accountDB->updateAccountInfo();
    }
}

int DAccountModule::getSyncState()
{
    // qCDebug(ServiceLogger) << "Getting sync state for account:" << m_account->accountID();
    return m_account->syncState();
}

QString DAccountModule::getSyncFreq()
{
    // qCDebug(ServiceLogger) << "Getting sync frequency for account:" << m_account->accountID();
    return DAccount::syncFreqToJsonString(m_account);
}

void DAccountModule::setSyncFreq(const QString &freq)
{
    qCDebug(ServiceLogger) << "Setting sync frequency for account:" << m_account->accountID() << "freq:" << freq;
    DAccount::SyncFreqType syncType = m_account->syncFreq();
    DAccount::syncFreqFromJsonString(m_account, freq);
    if (syncType == m_account->syncFreq()) {
        qCDebug(ServiceLogger) << "Sync frequency unchanged for account:" << m_account->accountID();
        return;
    }
    m_accountDB->updateAccountInfo();
    downloadTaskhanding(1);
}

QString DAccountModule::getScheduleTypeList()
{
    qCDebug(ServiceLogger) << "Getting schedule type list for account:" << m_account->accountID();
    DScheduleType::List typeList = m_accountDB->getScheduleTypeList();
    if (m_account->accountType() == DAccount::Account_CalDav
        && m_calDavAccountManagerDatabase != nullptr) {
        DCalDavAccountInfo calDavAccountInfo;
        if (m_calDavAccountManagerDatabase->getCalDavAccountInfo(m_account->accountID(), calDavAccountInfo)) {
            DCalDavScheduleTypeFilter::filter(
                static_cast<DCalDavProviderProfile::ProviderType>(calDavAccountInfo.providerType),
                m_account->accountID(), typeList, m_calDavAccountManagerDatabase);
        }
    }
    //排序
    std::sort(typeList.begin(), typeList.end());
    QString typeListStr;
    DScheduleType::toJsonListString(typeList, typeListStr);
    return typeListStr;
}

QString DAccountModule::getScheduleTypeByID(const QString &typeID)
{
    qCDebug(ServiceLogger) << "Getting schedule type by ID:" << typeID << "for account:" << m_account->accountID();
    DScheduleType::Ptr scheduleType = m_accountDB->getScheduleTypeByID(typeID);
    QString typeStr;
    DScheduleType::toJsonString(scheduleType, typeStr);
    return typeStr;
}

QString DAccountModule::createScheduleType(const QString &typeInfo)
{
    qCDebug(ServiceLogger) << "Creating schedule type for account:" << m_account->accountID() << "with info:" << typeInfo;
    DScheduleType::Ptr scheduleType;
    if (!DScheduleType::fromJsonString(scheduleType, typeInfo) || scheduleType.isNull()) {
        qCWarning(ServiceLogger) << "Failed to parse schedule type creation payload.";
        return QString();
    }

    DCalDavCalendarInfo selectedCalendar;
    const bool isCalDav = m_account->accountType() == DAccount::Account_CalDav;
    std::unique_ptr<SqlTransactionLocker> calDavTransaction;
    if (isCalDav) {
        if (m_calDavAccountManagerDatabase == nullptr) {
            return QString();
        }
        const DCalDavCalendarInfo::List calendars =
            m_calDavAccountManagerDatabase->getCalDavCalendarList(m_account->accountID());
        for (const DCalDavCalendarInfo &calendar : calendars) {
            if (!calendar.enabled || !(calendar.privileges & DCalDavXmlReader::WritePrivilege)) {
                continue;
            }
            if (!scheduleType->typePath().isEmpty() && scheduleType->typePath() != calendar.calendarId) {
                continue;
            }
            selectedCalendar = calendar;
            break;
        }
        if (selectedCalendar.calendarId.isEmpty()) {
            qCWarning(ServiceLogger) << "No writable CalDAV calendar is available for a new schedule type.";
            return QString();
        }
        calDavTransaction.reset(new SqlTransactionLocker(
            {m_accountDB->getConnectionName(), DDataBase::NameAccountManager}));
        if (!calDavTransaction->isValid()) {
            return QString();
        }
        scheduleType->setTypePath(selectedCalendar.calendarId);
        scheduleType->setPrivilege(DScheduleType::User);
    }
    QString createdColorID;
    //如果颜色为用户自定义则需要在数据库中记录
    if (scheduleType->typeColor().colorID() == "") {
        scheduleType->setColorID(DDataBase::createUuid());
        createdColorID = scheduleType->typeColor().colorID();
        DTypeColor::Ptr typeColor(new DTypeColor(scheduleType->typeColor()));
        typeColor->setPrivilege(DTypeColor::PriUser);
        m_accountDB->addTypeColor(typeColor);
        qCDebug(ServiceLogger) << "Added custom color for schedule type:" << typeColor->colorID();
        
        //添加创建颜色任务
        if (usesLegacyNetworkSync(m_account)) {
            DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
            uploadTask->setTaskType(DUploadTaskData::TaskType::Create);
            uploadTask->setTaskObject(DUploadTaskData::Task_Color);
            uploadTask->setObjectId(typeColor->colorID());
            m_accountDB->addUploadTask(uploadTask);
            qCDebug(ServiceLogger) << "Added color upload task for network account";
        }
    }
    //设置创建时间
    scheduleType->setDtCreate(QDateTime::currentDateTime());
    QString scheduleTypeID = m_accountDB->createScheduleType(scheduleType);
    if (scheduleTypeID.isEmpty()) {
        if (calDavTransaction) {
            calDavTransaction->rollback();
        }
        return QString();
    }
    if (isCalDav) {
        QJsonArray categories;
        categories.append(scheduleType->typeName().trimmed());
        DCalDavCategoryInfo categoryMapping;
        categoryMapping.accountId = m_account->accountID();
        categoryMapping.calendarId = selectedCalendar.calendarId;
        categoryMapping.categoryKey = QString::fromUtf8(
            QJsonDocument(categories).toJson(QJsonDocument::Compact));
        categoryMapping.scheduleTypeId = scheduleTypeID;
        if (!m_calDavAccountManagerDatabase->upsertCalDavCategoryMapping(categoryMapping)
            || !calDavTransaction->commit()) {
            if (calDavTransaction) {
                calDavTransaction->rollback();
            }
            m_accountDB->deleteScheduleTypeByID(scheduleTypeID, 1);
            if (!createdColorID.isEmpty()) {
                m_accountDB->deleteTypeColor(createdColorID);
            }
            return QString();
        }
        emit signalScheduleTypeUpdate();
        return scheduleTypeID;
    }
    //如果为网络日程则需要上传任务
    if (usesLegacyNetworkSync(m_account)) {
        DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
        uploadTask->setTaskType(DUploadTaskData::TaskType::Create);
        uploadTask->setTaskObject(DUploadTaskData::Task_ScheduleType);
        uploadTask->setObjectId(scheduleTypeID);
        m_accountDB->addUploadTask(uploadTask);
        qCDebug(ServiceLogger) << "Added schedule type upload task for network account";
        //开启上传任务
        uploadNetWorkAccountData();
    }
    emit signalScheduleTypeUpdate();
    return scheduleTypeID;
}

bool DAccountModule::deleteCalDavCalendarByScheduleTypeID(const QString &typeID)
{
    if (m_calDavAccountManagerDatabase == nullptr) {
        qCWarning(ServiceLogger) << "CalDAV account database is unavailable.";
        return false;
    }

    const DCalDavCalendarInfo calendar =
        m_calDavAccountManagerDatabase->getCalDavCalendarByScheduleTypeIDIncludingDisabled(
            m_account->accountID(), typeID);
    if (calendar.calendarId.isEmpty()) {
        qCWarning(ServiceLogger) << "CalDAV calendar metadata is unavailable for type:" << typeID;
        return false;
    }

    const DCalDavCategoryInfo::List categories =
        m_calDavAccountManagerDatabase->getCalDavCategoryMappings(
            m_account->accountID(), calendar.calendarId);
    const QStringList typeIDs = DCalDavCalendarDeleteHelper::collectTypeIDs(typeID, categories);
    const QStringList scheduleIDs = DCalDavCalendarDeleteHelper::collectScheduleIDs(
        m_accountDB.data(), typeIDs);
    if (!persistCalDavCalendarDeleteRecovery(calendar, typeIDs)
        || !commitCalDavCalendarDelete(calendar, typeIDs, scheduleIDs)) {
        return false;
    }

    for (const QString &scheduleID : scheduleIDs) {
        closeNotification(scheduleID);
    }
    updateRemindSchedules(false);
    emit signalScheduleUpdate();
    emit signalScheduleTypeUpdate();
    emit signalCalDavLocalChange();
    return true;
}

bool DAccountModule::persistCalDavCalendarDeleteRecovery(
    const DCalDavCalendarInfo &calendar, const QStringList &typeIDs)
{
    // Read-only calendars never need a recovery record: the local delete is
    // permanent (hide only) and no remote DELETE should ever be enqueued on
    // restart.  Skipping the record prevents recoverCalendarDelete from
    // queuing a doomed DELETE that would fail and restore the deleted type.
    if (calendar.privilegesKnown
        && !(calendar.privileges & DCalDavXmlReader::WritePrivilege)) {
        return true;
    }

    QJsonArray recoveryTypeIDs;
    for (const QString &typeID : typeIDs) {
        recoveryTypeIDs.append(typeID);
    }

    DCalDavRecoveryItem recoveryItem;
    recoveryItem.accountID = m_account->accountID();
    recoveryItem.localScheduleID = calendar.scheduleTypeID;
    recoveryItem.operationType = DCalDavRecoveryItem::DeleteCalendarOperation;
    recoveryItem.scheduleIcs = QStringLiteral("CALDAV-CALENDAR-DELETE");
    recoveryItem.calendarID = calendar.calendarId;
    recoveryItem.href = calendar.href;
    recoveryItem.originalIcs = QString::fromUtf8(
        QJsonDocument(recoveryTypeIDs).toJson(QJsonDocument::Compact));
    recoveryItem.createdAt = QDateTime::currentDateTimeUtc();
    if (m_accountDB->upsertCalDavRecoveryItem(recoveryItem)) {
        return true;
    }

    qCWarning(ServiceLogger) << "Failed to persist CalDAV calendar deletion recovery record.";
    return false;
}

bool DAccountModule::commitCalDavCalendarDelete(
    const DCalDavCalendarInfo &calendar, const QStringList &typeIDs,
    const QStringList &scheduleIDs)
{
    const QString accountID = m_account->accountID();
    const QString primaryTypeID = calendar.scheduleTypeID;
    const auto clearRecovery = [this, &accountID, &primaryTypeID]() {
        return m_accountDB->deleteCalDavRecoveryItem(accountID, primaryTypeID);
    };
    std::unique_ptr<SqlTransactionLocker> transaction(new SqlTransactionLocker(
        {m_accountDB->getConnectionName(), DDataBase::NameAccountManager}));
    if (!transaction->isValid()) {
        clearRecovery();
        return false;
    }

    if (!DCalDavCalendarDeleteHelper::deleteScheduleTypes(
            m_accountDB.data(), typeIDs, false, false)) {
        transaction->rollback();
        clearRecovery();
        return false;
    }

    const auto persistDeleteState = [this, &accountID, &calendar, &scheduleIDs]() {
        return DCalDavCalendarDeleteHelper::persistLocalDeleteState(
            m_calDavAccountManagerDatabase, accountID, calendar, scheduleIDs);
    };
    if (!persistDeleteState()) {
        transaction->rollback();
        clearRecovery();
        return false;
    }

    if (!transaction->commit()) {
        bool repaired = false;
        if (transaction->hasPartialCommit()
            && transaction->committedConnectionNames().contains(
                m_accountDB->getConnectionName())) {
            SqlTransactionLocker repairTransaction({DDataBase::NameAccountManager});
            repaired = repairTransaction.isValid()
                && persistDeleteState()
                && repairTransaction.commit();
        }
        if (!repaired) {
            if (!transaction->hasPartialCommit()) {
                clearRecovery();
            }
            return false;
        }
    }
    return true;
}

bool DAccountModule::deleteScheduleTypeByID(const QString &typeID)
{
    DScheduleType::Ptr scheduleType = m_accountDB->getScheduleTypeByID(typeID);
    if (scheduleType.isNull()) {
        qCWarning(ServiceLogger) << "scheduleType isNull, typeID:" << typeID;
        return false;
    }
    if (m_account->accountType() == DAccount::Account_CalDav
        && scheduleType->description() == QStringLiteral("CalDAV calendar")) {
        return deleteCalDavCalendarByScheduleTypeID(typeID);
    }
    // CalDAV category types: allow local soft-delete only.
    // The remote category is not modified; the type is hidden locally.
    // Next sync may re-create it if the remote category still exists.
    qCDebug(ServiceLogger) << "Deleting schedule type by ID:" << typeID << "for account:" << m_account->accountID();
    //如果日程类型被使用需要删除对应到日程信息
    if (m_accountDB->scheduleTypeByUsed(typeID)) {
        qCDebug(ServiceLogger) << "Schedule type" << typeID << "is in use, deleting associated schedules.";
        QStringList scheduleIDList = m_accountDB->getScheduleIDListByTypeID(typeID);
        foreach (auto scheduleID, scheduleIDList) {
            closeNotification(scheduleID);
            //添加删除日程任务
            if (usesLegacyNetworkSync(m_account)) {
                DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
                uploadTask->setTaskType(DUploadTaskData::TaskType::Delete);
                uploadTask->setTaskObject(DUploadTaskData::Task_Schedule);
                uploadTask->setObjectId(scheduleID);
                m_accountDB->addUploadTask(uploadTask);
            }
        }
        //更新提醒任务
        updateRemindSchedules(false);
        m_accountDB->deleteSchedulesByScheduleTypeID(typeID, m_account->accountType() == DAccount::Account_Local);
        emit signalScheduleUpdate();
    }
    //根据帐户是否为网络帐户需要添加任务列表中,并设置弱删除
    if (usesLegacyNetworkSync(m_account)) {
        QStringList scheduleIDList = m_accountDB->getScheduleIDListByTypeID(typeID);
        //弱删除
        m_accountDB->deleteScheduleTypeByID(typeID);

        //发送操作内容给任务列表
        DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
        uploadTask->setTaskType(DUploadTaskData::TaskType::Delete);
        uploadTask->setTaskObject(DUploadTaskData::Task_ScheduleType);
        uploadTask->setObjectId(typeID);
        m_accountDB->addUploadTask(uploadTask);

        //如果颜色不为系统类型则删除
        if(scheduleType->typeColor().privilege() != DTypeColor::PriSystem){
            m_accountDB->deleteTypeColor(scheduleType->typeColor().colorID());
            DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
            uploadTask->setTaskType(DUploadTaskData::TaskType::Delete);
            uploadTask->setTaskObject(DUploadTaskData::Task_Color);
            uploadTask->setObjectId(scheduleType->typeColor().colorID());
            m_accountDB->addUploadTask(uploadTask);
        }

        //开启上传任务
        uploadNetWorkAccountData();
    } else {
        m_accountDB->deleteScheduleTypeByID(typeID, 1);
        if(scheduleType->typeColor().privilege() != DTypeColor::PriSystem){
            m_accountDB->deleteTypeColor(scheduleType->typeColor().colorID());
        }
        if (m_account->accountType() == DAccount::Account_CalDav
            && m_calDavAccountManagerDatabase != nullptr) {
            // Mark the CalDAV category mapping as suppressed (tombstone) instead
            // of deleting it. This prevents the next sync from re-creating the
            // schedule type when the remote category still exists.
            DCalDavCategoryInfo mapping =
                m_calDavAccountManagerDatabase->getCalDavCategoryMappingByScheduleTypeID(
                    m_account->accountID(), typeID);
            if (!mapping.scheduleTypeId.isEmpty()) {
                mapping.suppressed = true;
                if (!m_calDavAccountManagerDatabase->upsertCalDavCategoryMapping(mapping)) {
                    qCWarning(ServiceLogger) << "Failed to mark CalDAV category mapping as suppressed for schedule type:" << typeID;
                }
            }
        }
    }
    if (scheduleType.isNull()) {
        qCWarning(ServiceLogger) << "scheduleType isNull, typeID:" << typeID;
        return false;
    }

    //如果为用户颜色则删除颜色
    if (scheduleType->typeColor().privilege() > 1) {
        m_accountDB->deleteTypeColor(scheduleType->typeColor().colorID());
    }
    emit signalScheduleTypeUpdate();
    return true;
}

bool DAccountModule::scheduleTypeByUsed(const QString &typeID)
{
    // qCDebug(ServiceLogger) << "Checking if schedule type" << typeID << "is used for account:" << m_account->accountID();
    return m_accountDB->scheduleTypeByUsed(typeID);
}

bool DAccountModule::updateScheduleType(const QString &typeInfo)
{
    qCDebug(ServiceLogger) << "Updating schedule type for account:" << m_account->accountID() << "with info:" << typeInfo;
    DScheduleType::Ptr scheduleType;
    if (!DScheduleType::fromJsonString(scheduleType, typeInfo) || scheduleType.isNull()) {
        qCWarning(ServiceLogger) << "Failed to parse schedule type update payload.";
        return false;
    }

    DScheduleType::Ptr oldScheduleType = m_accountDB->getScheduleTypeByID(scheduleType->typeID());
    if (oldScheduleType.isNull()) {
        qCWarning(ServiceLogger) << "Schedule type not found, typeID:" << scheduleType->typeID();
        return false;
    }

    // Remote CalDAV collection/category metadata is read-only, but the local
    // displayName, typeColor and showState must remain user-configurable and
    // persistent across restarts. Only local fields are updated; the remote
    // protocol fields (typeName, typePath, description) are never modified.
    if (m_account->accountType() == DAccount::Account_CalDav
        && isCalDavRemoteScheduleType(*oldScheduleType)) {
        const DScheduleType::ShowState oldShowState = oldScheduleType->showState();
        oldScheduleType->setDisplayName(scheduleType->displayName());

        // CalDAV palette buttons carry only a colorCode, not a persistent
        // colorID. Preserve the existing colorID when the color is unchanged;
        // otherwise create a new typeColor record so the scheduleType row
        // always joins to a valid typeColor row and the type never disappears.
        DTypeColor newColor = scheduleType->typeColor();
        if (newColor.colorID().isEmpty()) {
            if (newColor.colorCode().compare(
                    oldScheduleType->typeColor().colorCode(), Qt::CaseInsensitive) == 0) {
                newColor.setColorID(oldScheduleType->typeColor().colorID());
            } else {
                DTypeColor::Ptr typeColor(new DTypeColor(newColor));
                typeColor->setPrivilege(DTypeColor::PriSystem);
                m_accountDB->addTypeColor(typeColor);
                newColor.setColorID(typeColor->colorID());
                newColor.setPrivilege(DTypeColor::PriSystem);
            }
        }
        oldScheduleType->setTypeColor(newColor);

        oldScheduleType->setShowState(scheduleType->showState());
        oldScheduleType->setDtUpdate(QDateTime::currentDateTime());
        const bool isSucc = m_accountDB->updateScheduleType(oldScheduleType);
        if (isSucc) {
            if (oldShowState == oldScheduleType->showState()) {
                emit signalScheduleTypeUpdate();
            } else {
                emit signalScheduleUpdate();
            }
        }
        qCDebug(ServiceLogger) << "CalDAV schedule type local update result:" << isSucc;
        return isSucc;
    }
    qCDebug(ServiceLogger) << "oldScheduleType:" << oldScheduleType->typeID();
    //如果颜色有改动
    if (oldScheduleType->typeColor() != scheduleType->typeColor()) {
        if (!oldScheduleType->typeColor().isSysColorInfo()) {
            m_accountDB->deleteTypeColor(oldScheduleType->typeColor().colorID());
            //添加删除颜色任务
            if (usesLegacyNetworkSync(m_account)) {
                DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
                uploadTask->setTaskType(DUploadTaskData::TaskType::Delete);
                uploadTask->setTaskObject(DUploadTaskData::Task_Color);
                uploadTask->setObjectId(oldScheduleType->typeColor().colorID());
                m_accountDB->addUploadTask(uploadTask);
            }
        }
        if (!scheduleType->typeColor().isSysColorInfo()) {
            DTypeColor::Ptr typeColor(new DTypeColor(scheduleType->typeColor()));
            typeColor->setPrivilege(DTypeColor::PriUser);
            m_accountDB->addTypeColor(typeColor);
            scheduleType->setColorID(typeColor->colorID());
            //添加创建颜色任务
            if (usesLegacyNetworkSync(m_account)) {
                DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
                uploadTask->setTaskType(DUploadTaskData::TaskType::Create);
                uploadTask->setTaskObject(DUploadTaskData::Task_Color);
                uploadTask->setObjectId(typeColor->colorID());
                m_accountDB->addUploadTask(uploadTask);
            }
        }
    }
    scheduleType->setDtUpdate(QDateTime::currentDateTime());
    bool isSucc = m_accountDB->updateScheduleType(scheduleType);

    if (isSucc) {
        qCDebug(ServiceLogger) << "Schedule type updated successfully";
        if (usesLegacyNetworkSync(m_account)) {
            DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
            uploadTask->setTaskType(DUploadTaskData::TaskType::Modify);
            uploadTask->setTaskObject(DUploadTaskData::Task_ScheduleType);
            uploadTask->setObjectId(scheduleType->typeID());
            m_accountDB->addUploadTask(uploadTask);
            //开启上传任务
            uploadNetWorkAccountData();
        }
        //如果不是修改显示状态则发送日程类型改变信号
        if (oldScheduleType->showState() == scheduleType->showState()) {
            qCDebug(ServiceLogger) << "Schedule type show state unchanged";
            emit signalScheduleTypeUpdate();
        } else {
            qCDebug(ServiceLogger) << "Schedule type show state changed";
            //日程改变信号
            emit signalScheduleUpdate();
        }
    }
    qCDebug(ServiceLogger) << "Schedule type update result:" << isSucc;
    return isSucc;
}

void DAccountModule::notifyCalDavScheduleCreateFailed(int createFailure)
{
    emit signalCalDavScheduleCreateFailed(createFailure);
}

void DAccountModule::recoverPendingCalDavOperations()
{
    if (m_account.isNull() || m_account->accountType() != DAccount::Account_CalDav) {
        return;
    }
    DCalDavRecoveryHandler::recover(m_accountDB.data(), m_calDavAccountManagerDatabase,
                                    m_account->accountID());
}

QString DAccountModule::createSchedule(const QString &scheduleInfo)
{
    qCDebug(ServiceLogger) << "Creating schedule for account:" << m_account->accountID()
                             << "payloadLength:" << scheduleInfo.size();
    DSchedule::Ptr schedule;
    if (!DSchedule::fromJsonString(schedule, scheduleInfo) || schedule.isNull()) {
        qCWarning(ServiceLogger) << "Failed to parse schedule creation payload.";
        return QString();
    }
    schedule->setCreated(QDateTime::currentDateTime());

    DCalDavRecoveryItem recoveryItem;
    bool hasRecoveryItem = false;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        if (m_calDavAccountManagerDatabase == nullptr) {
            return QString();
        }
        DCalDavAccountInfo accountInfo;
        const DCalDavCalendarInfo targetCalendar =
            calDavCalendarForScheduleType(m_calDavAccountManagerDatabase,
                                          m_account->accountID(), schedule->scheduleTypeID());
        const bool haveAccountInfo = m_calDavAccountManagerDatabase->getCalDavAccountInfo(
            m_account->accountID(), accountInfo);
        const auto providerType = static_cast<DCalDavProviderProfile::ProviderType>(
            accountInfo.providerType);
        const DScheduleType::Ptr scheduleType =
            m_accountDB->getScheduleTypeByID(schedule->scheduleTypeID());
        const bool providerReadOnly = haveAccountInfo
            && !DCalDavProviderProfile::forProvider(providerType).supportsWrite;
        const bool scheduleTypeReadOnly = !scheduleType.isNull()
            && !(scheduleType->privilege() & DScheduleType::Write);
        const bool calendarReadOnly = !targetCalendar.calendarId.isEmpty()
            && targetCalendar.privilegesKnown
            && !(targetCalendar.privileges & DCalDavXmlReader::WritePrivilege);
        if (providerReadOnly || scheduleTypeReadOnly || calendarReadOnly) {
            qCWarning(ServiceLogger) << "Rejected local schedule creation in a read-only CalDAV calendar."
                                     << "calendar:" << targetCalendar.displayName;
            notifyCalDavScheduleCreateFailed(DCalDavScheduleCreateError::PermissionDenied);
            return QString();
        }
        if (!targetCalendar.calendarId.isEmpty() && haveAccountInfo
            && DCalDavProviderProfile::isQQMailAggregateCalendar(
                providerType,
                accountInfo.username, QUrl(targetCalendar.href))) {
            qCWarning(ServiceLogger) << "Rejected schedule creation in QQ Mail aggregate calendar.";
            return QString();
        }
        schedule->setUid(DDataBase::createUuid());
        recoveryItem.accountID = m_account->accountID();
        recoveryItem.localScheduleID = schedule->uid();
        recoveryItem.operationType = DCalDavRecoveryItem::LocalCreateOperation;
        recoveryItem.scheduleIcs = DSchedule::toIcsString(schedule);
        recoveryItem.createdAt = QDateTime::currentDateTimeUtc();
        if (!m_accountDB->upsertCalDavRecoveryItem(recoveryItem)) {
            qCWarning(ServiceLogger) << "Failed to persist CalDAV local creation recovery record.";
            return QString();
        }
        hasRecoveryItem = true;
    }

    std::unique_ptr<SqlTransactionLocker> calDavTransaction;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        calDavTransaction.reset(new SqlTransactionLocker(
            {m_accountDB->getConnectionName(), DDataBase::NameAccountManager}));
        if (!calDavTransaction->isValid()) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
            return QString();
        }
    }

    const QString scheduleID = m_accountDB->createSchedule(schedule);
    if (scheduleID.isEmpty()) {
        if (calDavTransaction) {
            calDavTransaction->rollback();
        }
        if (hasRecoveryItem) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
        }
        return QString();
    }

    bool calDavOutboxQueued = false;
    if (usesLegacyNetworkSync(m_account)) {
        DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
        uploadTask->setTaskType(DUploadTaskData::TaskType::Create);
        uploadTask->setTaskObject(DUploadTaskData::Task_Schedule);
        uploadTask->setObjectId(scheduleID);
        m_accountDB->addUploadTask(uploadTask);
        uploadNetWorkAccountData();
    } else if (m_account->accountType() == DAccount::Account_CalDav) {
        calDavOutboxQueued = DCalDavOutboxEnqueuer::enqueue(
            m_calDavAccountManagerDatabase, m_account->accountID(), schedule,
            DCalDavOutboxEnqueuer::CreateChange);
        if (!calDavOutboxQueued) {
            // The requirement is local-first: a permission/configuration
            // failure must not discard the event the user just saved.
            qCWarning(ServiceLogger) << "CalDAV creation was saved locally but could not be queued.";
        }
    }

    if (calDavTransaction && !calDavTransaction->commit()) {
        qCWarning(ServiceLogger) << "Failed to commit CalDAV local creation transaction.";
        // Keep the recovery record. If the local database committed before the
        // account-manager database, startup will recreate the Create Outbox.
        return QString();
    }
    if (hasRecoveryItem
        && !m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid())) {
        qCWarning(ServiceLogger) << "Failed to clear completed CalDAV local creation recovery record.";
    }

    if (schedule->alarms().size() > 0) {
        updateRemindSchedules(false);
    }
    if (m_account->accountType() == DAccount::Account_CalDav) {
        if (calDavOutboxQueued) {
            emit signalCalDavLocalChange();
        } else {
            qCWarning(ServiceLogger) << "CalDAV creation was saved locally but could not be queued.";
        }
    }
    emit signalScheduleUpdate();
    return scheduleID;
}

bool DAccountModule::updateSchedule(const QString &scheduleInfo)
{
    qCDebug(ServiceLogger) << "Updating schedule for account:" << m_account->accountID()
                             << "payloadLength:" << scheduleInfo.size();
    //根据是否为提醒日程更新提醒任务
    DSchedule::Ptr schedule;
    if (!DSchedule::fromJsonString(schedule, scheduleInfo) || schedule.isNull()) {
        qCWarning(ServiceLogger) << "Failed to parse schedule update payload.";
        return false;
    }
    DSchedule::Ptr oldSchedule = m_accountDB->getScheduleByScheduleID(schedule->uid());
    if (oldSchedule.isNull() || oldSchedule->uid().isEmpty()) {
        qCWarning(ServiceLogger) << "Schedule to update was not found.";
        return false;
    }
    const auto editedId = schedule->recurrenceId();
    const bool editsFutureOccurrences = schedule->thisAndFuture();
    const auto original = schedule->hasRecurrenceId() ? oldSchedule->recurrenceException(editedId) : DSchedule::Ptr();
    const bool editingException = !original.isNull();
    if (editedId.isValid() && !schedule->recurs() && !editingException && editedId != oldSchedule->recurrenceId()) {
        qCWarning(ServiceLogger) << "Detached occurrence no longer exists for schedule:" << schedule->uid();
        return false;
    }
    if (editingException) {
        const bool cancelled = schedule->cancelled();
        if (!cancelled) {
            if (!schedule->dtStart().isValid() || !schedule->dtEnd().isValid() || schedule->dtEnd() < schedule->dtStart()) {
                qCWarning(ServiceLogger) << "Invalid dates for detached occurrence of schedule:" << schedule->uid();
                return false;
            }
            original->setSummary(schedule->summary());
            original->setDescription(schedule->description());
            if (!schedule->location().isNull()) {
                original->setLocation(schedule->location());
            }
            original->setDtStart(schedule->dtStart());
            original->setDtEnd(schedule->dtEnd());
            const auto oldAlarms = original->alarms();
            const auto newAlarms = schedule->alarms();
            if (oldAlarms.size() != newAlarms.size()
                || !std::equal(oldAlarms.cbegin(), oldAlarms.cend(), newAlarms.cbegin(), [](const auto &first, const auto &second) {
                    return first->hasSameTrigger(*second);
                })) {
                original->clearAlarms();
                for (const auto &alarm : newAlarms) {
                    original->addAlarm(alarm);
                }
            }
        }
        original->setCancelled(cancelled);
        original->setThisAndFuture(schedule->thisAndFuture());
        original->setRevision(original->revision() + 1);
        original->setLastModified(QDateTime::currentDateTimeUtc());
        schedule = DSchedule::Ptr(oldSchedule->clone());
        schedule->updateRecurrenceException(*original);
    } else if (!schedule->hasRecurrenceId() && !schedule->hasStoredRecurrenceExceptions()
               && oldSchedule->hasRecurrenceExceptions()) {
        if (!schedule->inheritRecurrenceExceptions(*oldSchedule)) {
            qCWarning(ServiceLogger) << "Cannot rebase detached occurrences of schedule:" << schedule->uid();
            return false;
        }
    }
    if (oldSchedule->hasStoredRecurrenceExceptions()) {
        schedule->setRecurrenceExceptionsStored(true);
    }
    if (!editingException && schedule->hasRecurrenceExceptions() && !schedule->hasRecurrenceId()) {
        const auto oldRule = oldSchedule->recurrence()->defaultRRuleConst();
        const auto rule = schedule->recurrence()->defaultRRuleConst();
        if (oldRule && rule
            && (oldRule->duration() != rule->duration() || oldRule->rrule() != rule->rrule())) {
            schedule->pruneRecurrenceExceptionsAfter(rule->endDt());
        } else if (!rule && (oldRule || (oldSchedule->recurs() && !schedule->recurs()))) {
            schedule->pruneRecurrenceExceptionsAfter(schedule->dtStart());
        }
    }
    schedule->setLastModified(QDateTime::currentDateTime());
    schedule->setRevision(schedule->revision() + 1);

    DCalDavRecoveryItem recoveryItem;
    bool hasRecoveryItem = false;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        if (m_calDavAccountManagerDatabase == nullptr) {
            return false;
        }
        const DCalDavEventMappingInfo mapping =
            m_calDavAccountManagerDatabase->getCalDavEventMappingByLocalScheduleID(
                m_account->accountID(), schedule->uid());
        const DCalDavCalendarInfo calendar = writableCalDavCalendar(
            m_calDavAccountManagerDatabase, m_account->accountID(), schedule->scheduleTypeID());
        recoveryItem = makeCalDavRecoveryItem(
            m_account, schedule, DCalDavRecoveryItem::ModifyOperation, mapping, calendar);
        if (!m_accountDB->upsertCalDavRecoveryItem(recoveryItem)) {
            qCWarning(ServiceLogger) << "Failed to persist CalDAV update recovery record.";
            return false;
        }
        hasRecoveryItem = true;
    }

    std::unique_ptr<SqlTransactionLocker> calDavTransaction;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        calDavTransaction.reset(new SqlTransactionLocker(
            {m_accountDB->getConnectionName(), DDataBase::NameAccountManager}));
        if (!calDavTransaction->isValid()) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
            return false;
        }
    }

    bool ok = m_accountDB->updateSchedule(schedule);
    if (!ok) {
        if (calDavTransaction) {
            calDavTransaction->rollback();
        }
        if (hasRecoveryItem) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
        }
        return false;
    }

    //根据账户类型分别记录旧网络同步任务或 CalDAV Outbox。
    if (usesLegacyNetworkSync(m_account)) {
        qCDebug(ServiceLogger) << "Schedule is network account";
        DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
        uploadTask->setTaskType(DUploadTaskData::TaskType::Modify);
        uploadTask->setTaskObject(DUploadTaskData::Task_Schedule);
        uploadTask->setObjectId(schedule->uid());
        m_accountDB->addUploadTask(uploadTask);
        uploadNetWorkAccountData();
    } else if (ok && m_account->accountType() == DAccount::Account_CalDav
               && !DCalDavOutboxEnqueuer::enqueue(m_calDavAccountManagerDatabase,
                                                   m_account->accountID(), schedule,
                                                   DCalDavOutboxEnqueuer::ModifyChange)) {
        qCWarning(ServiceLogger) << "Failed to enqueue CalDAV schedule update.";
        if (calDavTransaction) {
            calDavTransaction->rollback();
        }
        if (hasRecoveryItem) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
        }
        return false;
    }
    if (calDavTransaction && !calDavTransaction->commit()) {
        qCWarning(ServiceLogger) << "Failed to commit CalDAV schedule update transaction.";
        // SqlTransactionLocker coordinates two independent SQLite
        // connections and cannot provide a true cross-database atomic commit.
        // If the local connection committed before the account-manager
        // connection failed, restore the pre-update row so the next retry does
        // not lose the user's pending change without an outbox item.
        const bool restored = m_accountDB->updateSchedule(oldSchedule);
        if (!restored) {
            qCWarning(ServiceLogger) << "Failed to restore schedule after CalDAV transaction failure.";
        } else if (hasRecoveryItem) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid());
        }
        if (oldSchedule->alarms().size() > 0 || schedule->alarms().size() > 0) {
            updateRemindSchedules(false);
        }
        return false;
    }
    if (hasRecoveryItem
        && !m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), schedule->uid())) {
        qCWarning(ServiceLogger) << "Failed to clear completed CalDAV update recovery record.";
    }
    //如果旧日程为提醒日程
    if (oldSchedule->hasEnabledAlarms()) {
        qCDebug(ServiceLogger) << "Old schedule had alarms, checking for reminders to update/delete.";
        //根据日程ID获取提醒日程信息
        DRemindData::List remindList = m_accountDB->getRemindByScheduleID(schedule->schedulingID());

        DRemindData::List deleteRemind;

        if (editingException) {
            for (const auto &remind : remindList) {
                const auto id = remind->recurrenceId();
                bool changed = id == editedId;
                if (editsFutureOccurrences && id.isValid() && id >= editedId) {
                    const auto previous = oldSchedule->hasRecurrenceOverride(id)
                        ? oldSchedule->recurrenceException(id) : oldSchedule;
                    const auto updated = schedule->recurrenceException(id);
                    const auto previousAlarm = previous ? previous->firstEnabledAlarm() : CalendarCore::Remind::Ptr();
                    const auto updatedAlarm = updated ? updated->firstEnabledAlarm() : CalendarCore::Remind::Ptr();
                    changed = !updatedAlarm || !previousAlarm
                        || updated->dtStart() != remind->dtStart() || updated->dtEnd() != remind->dtEnd()
                        || !updatedAlarm->hasSameTrigger(*previousAlarm);
                }
                if (changed) {
                    if (remind->notifyid() > 0) {
                        emit signalCloseNotification(static_cast<quint64>(remind->notifyid()));
                    }
                    deleteRemind.append(remind);
                }
            }
        //如果是重复日程且重复规则不一样
        } else if ((schedule->recurs() || oldSchedule->recurs()) && *schedule->recurrence() != *oldSchedule->recurrence()) {
            QDateTime dtEnd = schedule->dtStart();
            for (int i = remindList.size() - 1; i >= 0; --i) {
                dtEnd = dtEnd > remindList.at(i)->dtStart() ? dtEnd : remindList.at(i)->dtStart();
            }

            if (remindList.size() > 0) {
                //获取新日程的重复时间
                QList<QDateTime> dtList = schedule->recurrence()->timesInInterval(schedule->dtStart(), dtEnd);
                foreach (auto remind, remindList) {
                    //如果生成的开始时间列表内不包含提醒日程的开始时间，则表示该重复日程被删除
                    const auto exception = schedule->recurrenceException(remind->recurrenceId());
                    if (!dtList.contains(remind->dtStart()) && !exception) {
                        //如果改日程已经提醒，且通知弹框未操作
                        if (remind->notifyid() > 0) {
                            emit signalCloseNotification(static_cast<quint64>(remind->notifyid()));
                            deleteRemind.append(remind);
                        } else if (remind->dtRemind() > QDateTime::currentDateTime()) {
                            //删除没有触发的提醒日程
                            deleteRemind.append(remind);
                        }
                    }
                }
            }
        } else {
            qCDebug(ServiceLogger) << "Not a repeat schedule";
            //不是重复日程
            if (remindList.size() > 0 && remindList.at(0)->notifyid() > 0) {
                deleteRemind.append(remindList.at(0));
            }
        }
        for (const auto &reminder : deleteRemind) {
            reminder->setAccountID(m_account->accountID());
            m_accountDB->deleteRemindInfoByAlarmID(reminder->alarmID());
        }
        m_alarm->notifyJobsChanged(deleteRemind);
    }

    if (oldSchedule->hasEnabledAlarms() || schedule->hasEnabledAlarms()) {
        updateRemindSchedules(false);
    }
    emit signalScheduleUpdate();
    return ok;
}

QString DAccountModule::getScheduleByScheduleID(const QString &scheduleID)
{
    qCDebug(ServiceLogger) << "Getting schedule by ID:" << scheduleID << "for account:" << m_account->accountID();
    DSchedule::Ptr schedule = m_accountDB->getScheduleByScheduleID(scheduleID);
    QString scheduleStr;
    DSchedule::toJsonString(schedule, scheduleStr);
    return scheduleStr;
}

bool DAccountModule::deleteScheduleByScheduleID(const QString &scheduleID)
{
    qCDebug(ServiceLogger) << "Deleting schedule by ID:" << scheduleID << "for account:" << m_account->accountID();
    //根据是否为网络判断是否需要弱删除
    bool isOK;
    DSchedule::Ptr schedule = m_accountDB->getScheduleByScheduleID(scheduleID);
    if (schedule.isNull() || schedule->uid().isEmpty()) {
        qCWarning(ServiceLogger) << "Schedule to delete was not found.";
        return false;
    }

    DCalDavRecoveryItem recoveryItem;
    DCalDavEventMappingInfo calDavMapping;
    bool hasRecoveryItem = false;
    bool shouldSyncCalDav = false;
    bool cancelledPendingCreate = false;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        if (m_calDavAccountManagerDatabase == nullptr) {
            return false;
        }
        calDavMapping = m_calDavAccountManagerDatabase->getCalDavEventMappingByLocalScheduleID(
            m_account->accountID(), scheduleID);
        const DCalDavCalendarInfo calendar = writableCalDavCalendar(
            m_calDavAccountManagerDatabase, m_account->accountID(), schedule->scheduleTypeID());
        recoveryItem = makeCalDavRecoveryItem(
            m_account, schedule, DCalDavRecoveryItem::DeleteOperation, calDavMapping, calendar);
        if (!m_accountDB->upsertCalDavRecoveryItem(recoveryItem)) {
            qCWarning(ServiceLogger) << "Failed to persist CalDAV deletion recovery record.";
            return false;
        }
        hasRecoveryItem = true;
    }

    std::unique_ptr<SqlTransactionLocker> calDavTransaction;
    if (m_account->accountType() == DAccount::Account_CalDav) {
        calDavTransaction.reset(new SqlTransactionLocker(
            {m_accountDB->getConnectionName(), DDataBase::NameAccountManager}));
        if (!calDavTransaction->isValid()) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), scheduleID);
            return false;
        }
    }
    if (usesLegacyNetworkSync(m_account)) {
        qCDebug(ServiceLogger) << "Schedule is network account";
        isOK = m_accountDB->deleteScheduleByScheduleID(scheduleID);
        DUploadTaskData::Ptr uploadTask(new DUploadTaskData);
        uploadTask->setTaskType(DUploadTaskData::TaskType::Delete);
        uploadTask->setTaskObject(DUploadTaskData::Task_Schedule);
        uploadTask->setObjectId(scheduleID);
        m_accountDB->addUploadTask(uploadTask);
        uploadNetWorkAccountData();
    } else if (m_account->accountType() == DAccount::Account_CalDav) {
        if (calDavMapping.href.isEmpty()) {
            const DCalDavOutboxItem outboxItem =
                m_calDavAccountManagerDatabase->getCalDavOutboxItem(m_account->accountID(), scheduleID);
            cancelledPendingCreate =
                outboxItem.operationType == DCalDavOutboxItem::CreateOperation
                && !outboxItem.operationID.isEmpty();
            // A schedule without a remote mapping cannot be addressed with a
            // CalDAV DELETE. It is a local-only/orphaned row, so remove it and
            // cancel any unsent local operation instead of rolling the delete
            // back and making the event reappear in the UI.
            isOK = m_accountDB->deleteScheduleByScheduleID(scheduleID, 1)
                && m_calDavAccountManagerDatabase->deleteCalDavOutboxItem(
                       m_account->accountID(), scheduleID);
        } else {
            isOK = m_accountDB->deleteScheduleByScheduleID(scheduleID);
            if (isOK) {
                isOK = DCalDavOutboxEnqueuer::enqueue(
                    m_calDavAccountManagerDatabase, m_account->accountID(), schedule,
                    DCalDavOutboxEnqueuer::DeleteChange);
                shouldSyncCalDav = isOK;
            }
        }
        if (!isOK) {
            qCWarning(ServiceLogger) << "Failed to persist CalDAV schedule deletion.";
            if (calDavTransaction) {
                calDavTransaction->rollback();
            }
            if (hasRecoveryItem) {
                m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), scheduleID);
            }
            return false;
        }
    } else {
        qCDebug(ServiceLogger) << "Schedule is not network account";
        isOK = m_accountDB->deleteScheduleByScheduleID(scheduleID, 1);
    }
    //如果删除的是提醒日程
    if (schedule->alarms().size() > 0) {
        qCDebug(ServiceLogger) << "Schedule has alarms, closing notification and updating remind schedules";
        //关闭提醒消息和对应的通知弹框
        closeNotification(scheduleID);
        updateRemindSchedules(false);
    }
    if (calDavTransaction && !calDavTransaction->commit()) {
        qCWarning(ServiceLogger) << "Failed to commit CalDAV schedule deletion transaction.";
        // The two database files are committed independently.  If the local
        // deletion was committed but the outbox transaction was not, restore
        // the original schedule; otherwise the remote DELETE could never be
        // retried after restart.
        const bool restored = m_accountDB->scheduleExistsByScheduleID(scheduleID)
            ? m_accountDB->updateSchedule(schedule)
            : !m_accountDB->createSchedule(schedule).isEmpty();
        if (!restored) {
            qCWarning(ServiceLogger) << "Failed to restore schedule after CalDAV deletion transaction failure.";
        } else if (hasRecoveryItem) {
            m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), scheduleID);
        }
        if (schedule->alarms().size() > 0) {
            updateRemindSchedules(false);
        }
        return false;
    }
    if (hasRecoveryItem
        && !m_accountDB->deleteCalDavRecoveryItem(m_account->accountID(), scheduleID)) {
        qCWarning(ServiceLogger) << "Failed to clear completed CalDAV deletion recovery record.";
    }
    if (cancelledPendingCreate
        && !m_calDavAccountManagerDatabase->removePendingCalDavScheduleSyncNotificationIfNoCreates(
            m_account->accountID())) {
        qCWarning(ServiceLogger) << "Failed to clear stale CalDAV schedule sync notification after deleting an unsent create.";
    }
    if (shouldSyncCalDav) {
        // Only mapped schedules have a remote DELETE to process. A local-only
        // schedule is already fully removed and must not start an unnecessary
        // CalDAV sync and a second full UI refresh.
        emit signalCalDavLocalChange();
    }
    emit signalScheduleUpdate();
    return isOK;
}

QString DAccountModule::querySchedulesWithParameter(const QString &params)
{
    qCDebug(ServiceLogger) << "Querying schedules for account:" << m_account->accountID() << "with params:" << params;
    DScheduleQueryPar::Ptr queryPar = DScheduleQueryPar::fromJsonString(params);
    if (queryPar.isNull()) {
        qCWarning(ServiceLogger) << "Failed to parse query parameters.";
        return QString();
    }

    const bool extend = queryPar->queryType() == DScheduleQueryPar::Query_None;
    const int maxResults = queryPar->maxResults();
    const bool boundedSearch = extend && !queryPar->key().isEmpty() && maxResults > 0;
    const DScheduleQueryPar::ObjectType objectType = queryPar->objectType();
    const bool includeSchedules = !(boundedSearch && objectType == DScheduleQueryPar::Object_Festival);
    const bool includeFestivals = !(boundedSearch && objectType == DScheduleQueryPar::Object_Schedule);

    // 分页搜索：普通记录按游标分页；重复主记录和节日只在第一页返回，
    // 客户端按搜索范围逐页展开重复实例，不折叠、不丢结果。
    if (queryPar->pagedSearch() && boundedSearch) {
        DSchedule::List normalSchedules;
        DSchedule::List staticSchedules;
        if (includeSchedules) {
            normalSchedules = m_accountDB->queryNonRecurringSchedulesByKeyForSearch(
                queryPar->key(), queryPar->dtStart(), queryPar->dtEnd(), maxResults,
                queryPar->afterStart(), queryPar->afterId(), queryPar->afterAccountId());
            if (!queryPar->hasAfterCursor()) {
                staticSchedules.append(m_accountDB->queryRecurringSchedulesByKeyForSearch(
                    queryPar->key(), queryPar->dtStart(), queryPar->dtEnd()));
            }
        }
        if (!queryPar->hasAfterCursor() && includeFestivals && isChineseEnv()
            && extend && m_account->accountType() == DAccount::Account_Local) {
            staticSchedules.append(getFestivalSchedule(queryPar->dtStart(), queryPar->dtEnd(), queryPar->key()));
        }
        return DSchedule::toSearchPageString(params, normalSchedules, staticSchedules);
    }

    DSchedule::List scheduleList;

    // Generated festival entries are appended first so they cannot be crowded
    // out by the bounded schedule query; the search result limit covers both.
    if (includeFestivals && isChineseEnv() && extend && m_account->accountType() == DAccount::Account_Local) {
        const QDateTime festivalStart = queryPar->dtStart();
        const QDateTime festivalEnd = queryPar->dtEnd();
        const bool festivalWindowValid = festivalStart.isValid() && festivalEnd.isValid() && festivalStart <= festivalEnd;
        if (festivalWindowValid) {
            qCDebug(ServiceLogger) << "Querying festival schedules from" << festivalStart << "to" << festivalEnd;
            DSchedule::List festivals = getFestivalSchedule(festivalStart, festivalEnd, queryPar->key());
            if (boundedSearch && festivals.size() > maxResults) {
                festivals = festivals.mid(0, maxResults);
            }
            scheduleList.append(festivals);
        }
    }

    if (includeSchedules) {
        const int scheduleBudget = boundedSearch ? qMax(0, maxResults - scheduleList.size()) : maxResults;
        if (!boundedSearch || scheduleBudget > 0) {
            if (queryPar->queryType() == DScheduleQueryPar::Query_RRule) {
                qCDebug(ServiceLogger) << "Querying schedules by RRule";
                scheduleList.append(m_accountDB->querySchedulesByRRule(queryPar->key(), queryPar->rruleType()));
            } else if (queryPar->queryType() == DScheduleQueryPar::Query_ScheduleID) {
                qCDebug(ServiceLogger) << "Querying schedule by ScheduleID";
                DSchedule::Ptr schedule = m_accountDB->getScheduleByScheduleID(queryPar->key());
                if (schedule.isNull()) {
                    return QString();
                }
                scheduleList.append(schedule);
            } else if (boundedSearch) {
                qCDebug(ServiceLogger) << "Querying bounded search schedules by key with limit" << scheduleBudget;
                scheduleList.append(m_accountDB->querySchedulesByKeyForSearch(
                    queryPar->key(), queryPar->dtStart(), queryPar->dtEnd(), scheduleBudget));
            } else {
                qCDebug(ServiceLogger) << "Querying schedules by key";
                scheduleList.append(m_accountDB->querySchedulesByKey(queryPar->key()));
            }
        }
    }

    if (boundedSearch && scheduleList.size() > maxResults) {
        scheduleList = scheduleList.mid(0, maxResults);
    }

    qCDebug(ServiceLogger) << "Querying schedules result:" << scheduleList.size();
    return DSchedule::toListString(params, scheduleList);
}

DSchedule::List DAccountModule::getRemindScheduleList(const QDateTime &dtStart, const QDateTime &dtEnd)
{
    qCDebug(ServiceLogger) << "Getting remind schedule list for account:" << m_account->accountID() << "from" << dtStart << "to" << dtEnd;
    //获取范围内需要提醒的日程信息
    DSchedule::List scheduleList;
    //当前最多提前一周提醒。所以结束时间+8天
    QMap<QDate, DSchedule::List> scheduleMap = getScheduleTimesOn(dtStart, dtEnd.addDays(8), m_accountDB->getRemindSchedule(), false);
    QMap<QDate, DSchedule::List>::const_iterator iter = scheduleMap.constBegin();
    for (; iter != scheduleMap.constEnd(); ++iter) {
        foreach (auto schedule, iter.value()) {
            const auto alarm = schedule->firstEnabledAlarm();
            if (!alarm) {
                continue;
            }
            const auto trigger = alarm->triggerTime(schedule->dtStart(), schedule->dtEnd());
            if (trigger.isValid() && trigger >= dtStart && trigger <= dtEnd) {
                scheduleList.append(schedule);
            }
        }
    }
    qCDebug(ServiceLogger) << "Remind schedule list size:" << scheduleList.size();
    return scheduleList;
}

QString DAccountModule::getSysColors()
{
    qCDebug(ServiceLogger) << "Getting system colors for account:" << m_account->accountID();
    DTypeColor::List colorList = m_accountDB->getSysColor();
    std::sort(colorList.begin(), colorList.end());
    return DTypeColor::toJsonString(colorList);
}

DAccount::Ptr DAccountModule::account() const
{
    // qCDebug(ServiceLogger) << "Getting account object.";
    return m_account;
}


DAccountDataBase *DAccountModule::accountDatabase() const
{
    return m_accountDB.data();
}

void DAccountModule::notifyScheduleDataChanged()
{
    updateRemindSchedules(false);
    emit signalScheduleTypeUpdate();
    emit signalScheduleUpdate();
}
void DAccountModule::updateRemindSchedules(bool isClear)
{
    qCDebug(ServiceLogger) << "Updating remind schedules for account:" << m_account->accountID() << "isClear:" << isClear;
    //全天日程的当天提醒发生在开始时间后9小时，保留回溯范围以便补发尚未执行的提醒
    QDateTime dtCurrent = QDateTime::currentDateTime();
    QDateTime dtStart = dtCurrent.addSecs(-9 * 60 * 60);
    QDateTime dtEnd = dtCurrent.addMSecs(UPDATEREMINDJOBTIMEINTERVAL);

    //获取未提醒的日程相关信息
    DRemindData::List noRemindList = m_accountDB->getValidRemindJob();
    for (auto reminder = noRemindList.begin(); reminder != noRemindList.end();) {
        const QString scheduleID = (*reminder)->scheduleID();
        if (m_accountDB->scheduleExistsByScheduleID(scheduleID)
            && !m_accountDB->isScheduleDeletedByScheduleID(scheduleID)) {
            ++reminder;
            continue;
        }
        if ((*reminder)->notifyid() > 0) {
            emit signalCloseNotification(static_cast<quint32>((*reminder)->notifyid()));
        }
        m_accountDB->deleteRemindInfoByAlarmID((*reminder)->alarmID());
        reminder = noRemindList.erase(reminder);
    }

    //获取每个账户下需要提醒的日程信息
    DRemindData::List accountRemind;
    DRemindData::List newRemindList;

    DSchedule::List scheduleList = getRemindScheduleList(dtStart, dtEnd);
    foreach (auto &remind, scheduleList) {
        const auto trigger = remind->firstEnabledAlarm()->triggerTime(remind->dtStart(), remind->dtEnd());
        DRemindData::Ptr existingRemind;
        bool hasTriggeredRemind = false;
        if (!isClear) {
            const DRemindData::List existingReminds = m_accountDB->getRemindByScheduleID(remind->uid());
            foreach (const auto &storedRemind, existingReminds) {
                if (storedRemind->recurrenceId() != remind->recurrenceId()
                        || storedRemind->dtRemind() != trigger) {
                    continue;
                }
                if (storedRemind->notifyid() > 0) {
                    // 系统时间回拨到原提醒时间之前时，重新挂起该提醒，
                    // 使再次调到提醒时间时可以正常触发通知。
                    if (dtCurrent < storedRemind->dtRemind()) {
                        storedRemind->setNotifyid(0);
                        m_accountDB->updateRemindInfo(storedRemind);
                    } else {
                        hasTriggeredRemind = true;
                        break;
                    }
                }
                if (existingRemind.isNull()) {
                    existingRemind = storedRemind;
                }
            }
        }

        if (hasTriggeredRemind) {
            continue;
        }

        if (existingRemind.isNull()) {
            existingRemind = DRemindData::Ptr(new DRemindData);
            existingRemind->setScheduleID(remind->uid());
            existingRemind->setAccountID(m_account->accountID());
            existingRemind->setDtStart(remind->dtStart());
            existingRemind->setDtEnd(remind->dtEnd());
            existingRemind->setRecurrenceId(remind->recurrenceId());
            //由于获取的都是需要提醒的日程,所以日程的提醒列表size必然是大于0的
            existingRemind->setDtRemind(trigger);
            existingRemind->setNotifyid(0);
            existingRemind->setRemindCount(0);
            newRemindList.append(existingRemind);
        }
        accountRemind.append(existingRemind);
    }

    //保留未触发的稍后提醒，避免刷新时恢复同一日程的原始提醒时间
    for (int i = 0; i < noRemindList.size(); i++) {
        for (int j = accountRemind.size() - 1; j >= 0; j--) {
            if (accountRemind.at(j)->scheduleID() == noRemindList.at(i)->scheduleID()
                    && accountRemind.at(j)->recurrenceId() == noRemindList.at(i)->recurrenceId()) {
                accountRemind.removeAt(j);
            }
        }
        for (int j = newRemindList.size() - 1; j >= 0; j--) {
            if (newRemindList.at(j)->scheduleID() == noRemindList.at(i)->scheduleID()
                    && newRemindList.at(j)->recurrenceId() == noRemindList.at(i)->recurrenceId()) {
                newRemindList.removeAt(j);
            }
        }
    }

    if (isClear) {
        qCDebug(ServiceLogger) << "Clearing remind job database";
        //清空数据库
        m_accountDB->clearRemindJobDatabase();

        foreach (auto remind, noRemindList) {
            m_accountDB->createRemindInfo(remind);
        }
    }
    //只为没有持久化提醒记录的日程创建新记录
    foreach (auto remind, newRemindList) {
        m_accountDB->createRemindInfo(remind);
    }
    accountRemind.append(noRemindList);
    //更新提醒任务
    m_alarm->updateRemind(accountRemind);
}

void DAccountModule::notifyMsgHanding(const QString &alarmID, const qint32 operationNum)
{
    qCDebug(ServiceLogger) << "Handling notification message for alarm:" << alarmID << "operation:" << operationNum;
    DRemindData::Ptr remindData = m_accountDB->getRemindData(alarmID);
    //如果相应的日程被删除,则不做处理
    if (remindData.isNull()) {
        qCDebug(ServiceLogger) << "Remind data is null, skipping notification handling";
        return;
    }
    remindData->setAccountID(m_account->accountID());
    //如果为稍后提醒操作则需要更新对应的重复次数和提醒时间
    qint64 Minute = 60 * 1000;
    qint64 Hour = Minute * 60;
    switch (operationNum) {
    case 2: { //稍后提醒
        remindData->setRemindCount(remindData->remindCount() + 1);
        remindData->updateRemindTimeByCount();
        m_accountDB->updateRemindInfo(remindData);
    } break;
    case 21: { //15min后提醒
        remindData->updateRemindTimeByMesc(15 * Minute);
        m_accountDB->updateRemindInfo(remindData);
    } break;
    case 22: { //一个小时后提醒
        remindData->updateRemindTimeByMesc(Hour);
        m_accountDB->updateRemindInfo(remindData);
    } break;
    case 23: { //四个小时后提醒
        remindData->updateRemindTimeByMesc(4 * Hour);
        m_accountDB->updateRemindInfo(remindData);
    } break;
    case 3: { //明天提醒
        remindData->updateRemindTimeByMesc(24 * Hour);
        m_accountDB->updateRemindInfo(remindData);
    } break;
    case 1: { //打开日历
    } break;
    case 4: { //提前1天提醒
        DSchedule::Ptr schedule = getScheduleByRemind(remindData);
        if (!schedule) {
            m_accountDB->deleteRemindInfoByAlarmID(alarmID);
            return;
        }
        //TODO:如果是重复日程是否需要修改所有日程的提醒？还是只修改此日程？
        if (schedule->allDay()) {
            schedule->setAlarmType(DSchedule::Alarm_15Min_Front);
        } else {
            schedule->setAlarmType(DSchedule::Alarm_1Day_Front);
        }
        const auto master = m_accountDB->getScheduleByScheduleID(remindData->scheduleID());
        if (master && master->hasRecurrenceException(schedule->recurrenceId())) {
            QString json;
            if (!DSchedule::toJsonString(schedule, json) || !updateSchedule(json)) {
                return;
            }
        } else if (!m_accountDB->updateSchedule(schedule)) {
            return;
        }
        //删除对应提醒任务数据
        m_accountDB->deleteRemindInfoByAlarmID(alarmID);
        emit signalScheduleUpdate();
    } break;
    default:
        //删除对应提醒任务数据
        m_accountDB->deleteRemindInfoByAlarmID(alarmID);
        break;
    }

    m_alarm->notifyMsgHanding(remindData, operationNum);
}

void DAccountModule::remindJob(const QString &alarmID)
{
    qCDebug(ServiceLogger) << "Executing remind job for alarm:" << alarmID;
    DRemindData::Ptr remindData = m_accountDB->getRemindData(alarmID);
    if (!remindData) {
        return;
    }
    remindData->setAccountID(m_account->accountID());
    DSchedule::Ptr schedule = getScheduleByRemind(remindData);
    if (!schedule) {
        m_accountDB->deleteRemindInfoByAlarmID(alarmID);
        return;
    }

    int notifyid = m_alarm->remindJob(remindData, schedule);
    remindData->setNotifyid(notifyid);
    m_accountDB->updateRemindInfo(remindData);
}

void DAccountModule::accountDownload()
{
    qCDebug(ServiceLogger) << "Account download triggered for account:" << m_account->accountID();
    if (m_dataSync != nullptr) {
        qCInfo(ServiceLogger) << "Starting data download for account:" << m_account->accountID();
        m_dataSync->syncData(this->account()->accountID(), m_accountDB->getConnectionName(),
                            (int)this->account()->accountState(),
                            DDataSyncBase::Sync_Upload | DDataSyncBase::Sync_Download);
    } else {
        qCWarning(ServiceLogger) << "Cannot download data - sync not available for account:" 
                                << m_account->accountID();
    }
}

void DAccountModule::uploadNetWorkAccountData()
{
    qCDebug(ServiceLogger) << "Upload network account data triggered for account:" << m_account->accountID();
    if (m_dataSync != nullptr) {
        qCInfo(ServiceLogger) << "Starting data upload for account:" << m_account->accountID();
        m_dataSync->syncData(this->account()->accountID(), m_accountDB->getConnectionName(),
                            (int)this->account()->accountState(),
                            DDataSyncBase::Sync_Upload);
    } else {
        qCWarning(ServiceLogger) << "Cannot upload data - sync not available for account:" 
                                << m_account->accountID();
    }
}

QString DAccountModule::getDtLastUpdate()
{
    // qCDebug(ServiceLogger) << "Getting last update time for account:" << m_account->accountID();
    return dtToString(m_account->dtLastSync());
}

bool DAccountModule::removeDB()
{
    qCDebug(ServiceLogger) << "Removing database for account:" << m_account->accountID();
    bool removed = m_accountDB->removeDB();
    //如果为uid帐户退出则清空目录下所有关于uid的数据库文件
    //解决在某些条件下数据库没有被移除的问题（自测未发现）
    if(account()->accountType() == DAccount::Type::Account_UnionID){
        QString dbPatch = getHomeConfigPath().append(QString("/deepin/dde-calendar-service/"));
        QDir dir(dbPatch);
        if (dir.exists()) {
            qCDebug(ServiceLogger) << "Removing all UID account DB files from:" << dbPatch;
            QStringList filters;
            filters << QString("account_uid_*");
            dir.setFilter(QDir::Files | QDir::NoSymLinks);
            dir.setNameFilters(filters);
            for (uint i = 0; i < dir.count(); ++i) {
                if (!QFile::remove(dbPatch + dir[i])) {
                    removed = false;
                    qCWarning(ServiceLogger) << "Failed to remove UID account database file:"
                                             << dbPatch + dir[i];
                }
            }
        }
    }
    return removed;
}

QMap<QDate, DSchedule::List> DAccountModule::getScheduleTimesOn(const QDateTime &dtStart, const QDateTime &dtEnd, const DSchedule::List &scheduleList, bool extend)
{
    qCDebug(ServiceLogger) << "Getting scheduled times on for" << scheduleList.size() << "schedules, from" << dtStart << "to" << dtEnd << "extend:" << extend;
    QMap<QDate, DSchedule::List> m_scheduleMap;
    //相差多少天
    int days = static_cast<int>(dtStart.daysTo(dtEnd));
    for (int i = 0; i <= days; ++i) {
        DSchedule::List scheduleList;
        m_scheduleMap[dtStart.addDays(i).date()] = scheduleList;
    }

    foreach (auto &schedule, scheduleList) {
        if (schedule->cancelled() && !schedule->hasRecurrenceId()) {
            continue;
        }
        for (const auto &exception : schedule->recurrenceExceptionsInInterval(dtStart, dtEnd)) {
            const auto startDay = exception->dtStart().date();
            const auto endDay = extend ? qMin(exception->dtEnd().date(), dtEnd.date()) : startDay;
            const auto firstDay = extend ? qMax(startDay, dtStart.date()) : startDay;
            for (auto day = firstDay; day <= endDay && day.isValid(); day = day.addDays(1)) {
                m_scheduleMap[day].append(exception);
            }
        }
        if (schedule->cancelled()) {
            continue;
        }
        //获取日程的开始结束时间差
        qint64 interval = schedule->dtStart().secsTo(schedule->dtEnd());
        //如果存在重复日程
        if (schedule->recurs()) {
            //如果为农历日程
            if (schedule->lunar() && schedule->recurrence()->defaultRRuleConst()) {
                //农历重复日程计算
                const qint64 intervalDays = qMax<qint64>(
                    0, schedule->dtStart().date().daysTo(schedule->dtEnd().date()));
                LunarDateInfo lunardate(schedule->recurrence()->defaultRRuleConst(), intervalDays);

                QMap<int, QDate> ruleStartDate = lunardate.getRRuleStartDate(dtStart.date(), dtEnd.date(), schedule->dtStart().date());

                QDateTime recurDateTime;
                recurDateTime.setTime(schedule->dtStart().time());
                QDateTime copyEnd;
                QMap<int, QDate>::ConstIterator iter = ruleStartDate.constBegin();
                for (; iter != ruleStartDate.constEnd(); iter++) {
                    recurDateTime.setDate(iter.value());
                    //如果在忽略时间列表中,则忽略
                    if (schedule->hasRecurrenceOverride(recurDateTime)
                        || schedule->recurrence()->exDateTimes().contains(recurDateTime))
                        continue;
                    copyEnd = recurDateTime.addSecs(interval);
                    DSchedule::Ptr newSchedule = DSchedule::Ptr(new DSchedule(*schedule.data()));
                    newSchedule->setDtStart(recurDateTime);
                    newSchedule->setDtEnd(copyEnd);
                    //只有重复日程设置RecurrenceId
                    if (schedule->dtStart() != recurDateTime) {
                        newSchedule->setRecurrenceId(recurDateTime);
                    }

                    if (extend) {
                        //需要扩展的天数
                        int extenddays = static_cast<int>(recurDateTime.daysTo(copyEnd));
                        for (int i = 0; i <= extenddays; ++i) {
                            m_scheduleMap[recurDateTime.date().addDays(i)].append(newSchedule);
                        }

                    } else {
                        m_scheduleMap[recurDateTime.date()].append(newSchedule);
                    }
                }
            } else {
                //非农历日程
                extendRecurrence(m_scheduleMap, schedule, dtStart, dtEnd, extend);
            }
        } else {
            //普通日程
            //如果在查询时间范围内
            QDateTime queryDtStart = dtStart;
            //如果日程为全天日程，则查询的开始时间设置为0点，因为全天日程的开始和结束时间都是0点
            if(schedule->allDay()){
                queryDtStart.setTime(QTime(0,0,0));
            }
            if (!schedule->hasRecurrenceException(schedule->dtStart())
                && !(schedule->dtEnd() < queryDtStart || schedule->dtStart() > dtEnd)) {
                if (extend && schedule->isMultiDay()) {
                    //需要扩展的天数
                    int extenddays = static_cast<int>(schedule->dtStart().daysTo(schedule->dtEnd()));
                    for (int i = 0; i <= extenddays; ++i) {
                        //如果扩展的日期在查询范围内则添加，否则退出
                        if(m_scheduleMap.contains(schedule->dtStart().date().addDays(i))){
                            m_scheduleMap[schedule->dtStart().date().addDays(i)].append(schedule);
                        } else {
                            break;
                        }
                    }
                } else {
                    m_scheduleMap[schedule->dtStart().date()].append(schedule);
                }
            }
        }
    }
    qCDebug(ServiceLogger) << "Getting scheduled times on result:" << m_scheduleMap.size();
    return m_scheduleMap;
}

DSchedule::List DAccountModule::getFestivalSchedule(const QDateTime &dtStart, const QDateTime &dtEnd, const QString &key)
{
    qCDebug(ServiceLogger) << "Getting festival schedules from" << dtStart << "to" << dtEnd << "with key:" << key;
    if (!key.isEmpty() && !CanQueryFestival(key)) {
        qCDebug(ServiceLogger) << "Query key cannot match any festival, skipping festival generation";
        return {};
    }
    QList<stDayFestival> festivaldays = GetFestivalsInRange(dtStart, dtEnd);
    if (!key.isEmpty()) {
        festivaldays = FilterDayFestival(festivaldays, key);
    }
    DSchedule::List scheduleList;
    foreach (stDayFestival festivalDay, festivaldays) {
        foreach (QString festival, festivalDay.Festivals) {
            if (!festival.isEmpty()) {
                DSchedule::Ptr schedule = DSchedule::Ptr(new DSchedule);
                schedule->setSummary(festival);
                schedule->setAllDay(true);
                schedule->setDtStart(QDateTime(QDate(festivalDay.date.date()), QTime(0, 0)));
                schedule->setDtEnd(QDateTime(QDate(festivalDay.date.date()), QTime(23, 59)));
                //设置UID为开始时间+内容
                schedule->setUid(dtToString(schedule->dtStart()) + schedule->summary());
                schedule->setScheduleTypeID(m_accountDB->getFestivalTypeID());
                schedule->setSystemFestival(true);
                scheduleList.append(schedule);
            }
        }
    }
    qCDebug(ServiceLogger) << "Getting festival schedules result:" << scheduleList.size();
    return scheduleList;
}

void DAccountModule::extendRecurrence(DSchedule::Map &scheduleMap, const DSchedule::Ptr &schedule, const QDateTime &dtStart, const QDateTime &dtEnd, bool extend)
{
    // qCDebug(ServiceLogger) << "Extending recurrence for schedule:" << schedule->summary() << "from" << dtStart << "to" << dtEnd << "extend:" << extend;
    QDateTime queryDtStart = dtStart;
    //如果日程为全天日程，则查询的开始时间设置为0点，因为全天日程的开始和结束时间都是0点
    if(schedule->allDay()){
        qCDebug(ServiceLogger) << "Schedule is all day";
        queryDtStart.setTime(QTime(0,0,0));
    }
    if (schedule->recurs()) {
        qCDebug(ServiceLogger) << "Schedule is recursive";
        //获取日程的开始结束时间差
        qint64 interval = schedule->dtStart().secsTo(schedule->dtEnd());
        QList<QDateTime> dtList = schedule->recurrence()->timesInInterval(queryDtStart, dtEnd);
        foreach (auto &dt, dtList) {
            if (schedule->hasRecurrenceOverride(dt)) {
                continue;
            }
            QDateTime scheduleDtEnd = dt.addSecs(interval);
            DSchedule::Ptr newSchedule = DSchedule::Ptr(schedule->clone());
            newSchedule->setDtStart(dt);
            newSchedule->setDtEnd(scheduleDtEnd);

            //只有重复日程设置RecurrenceId
            if (schedule->dtStart() != dt) {
                newSchedule->setRecurrenceId(dt);
            }
            if (extend) {
                //需要扩展的天数
                int extenddays = static_cast<int>(dt.daysTo(scheduleDtEnd));
                for (int i = 0; i <= extenddays; ++i) {
                    scheduleMap[dt.date().addDays(i)].append(newSchedule);
                }
            } else {
                scheduleMap[dt.date()].append(newSchedule);
            }
        }
    } else {
        qCDebug(ServiceLogger) << "Schedule is not recursive";
        if (!(schedule->dtStart() > dtEnd || schedule->dtEnd() < queryDtStart)) {
            scheduleMap[schedule->dtStart().date()].append(schedule);
        }
    }
}

void DAccountModule::closeNotification(const QString &scheduleId)
{
    qCDebug(ServiceLogger) << "Closing notifications for schedule ID:" << scheduleId;
    //根据日程ID获取提醒日程信息
    DRemindData::List remindList = m_accountDB->getRemindByScheduleID(scheduleId);
    foreach (auto remind, remindList) {
        m_accountDB->deleteRemindInfoByAlarmID(remind->alarmID());
        emit signalCloseNotification(static_cast<quint32>(remind->notifyid()));
    }
}

DSchedule::Ptr DAccountModule::getScheduleByRemind(const DRemindData::Ptr &remindData)
{
    // qCDebug(ServiceLogger) << "Getting schedule by reminder data for schedule ID:" << remindData->scheduleID();
    DSchedule::Ptr schedule = m_accountDB->getScheduleByScheduleID(remindData->scheduleID());
    if (schedule && schedule->hasRecurrenceOverride(remindData->recurrenceId())) {
        return schedule->recurrenceException(remindData->recurrenceId());
    }
    if (!schedule.isNull() && schedule->dtStart() != remindData->dtStart()) {
        schedule->setDtStart(remindData->dtStart());
        schedule->setDtEnd(remindData->dtEnd());
        schedule->setRecurrenceId(remindData->recurrenceId());
    }
    return schedule;
}

void DAccountModule::downloadTaskhanding(int index)
{
    qCDebug(ServiceLogger) << "Handling download task for account:" << m_account->accountID() << "index:" << index;
    //index: 0:帐户登录 1：修改同步频率 2：帐户登出
    CSystemdTimerControl sysControl;
    if (index > 0) {
        qCDebug(ServiceLogger) << "Stopping download task for account:" << m_account->accountID();
        //修改和停止都需要停止定时任务
        sysControl.stopDownloadTask(m_account->accountID());
    }
    if (index != 2) {
        qCDebug(ServiceLogger) << "Starting download task for account:" << m_account->accountID();
        //如果帐户刚刚登录开启定时任务
        //设置同步频率
        if (usesLegacyNetworkSync(m_account)) {
            int sync = -1;
            switch (m_account->syncFreq()) {
            case DAccount::SyncFreq_15Mins:
                sync = 15;
                break;
            case DAccount::SyncFreq_30Mins:
                sync = 30;
                break;
            case DAccount::SyncFreq_1hour:
                sync = 60;
                break;
            case DAccount::SyncFreq_24hour:
                sync = 24 * 60;
                break;
            default:
                break;
            }
            if (sync > 0) {
                sysControl.startDownloadTask(m_account->accountID(), sync);
            }
        }
    }
}

void DAccountModule::uploadTaskHanding(int open)
{
    qCDebug(ServiceLogger) << "Handling upload task for account:" << m_account->accountID() << "open:" << open;
    CSystemdTimerControl sysControl;
    if (1 == open) {
        qCDebug(ServiceLogger) << "Starting upload task for account:" << m_account->accountID();
        sysControl.startUploadTask(15);
        return;
    }
    if (0 == open) {
        qCDebug(ServiceLogger) << "Stopping upload task for account:" << m_account->accountID();
        //TODO:需要考虑多个帐户情况
        sysControl.stopUploadTask();
        return;
    }
}

void DAccountModule::slotOpenCalendar(const QString &alarmID)
{
    qCDebug(ServiceLogger) << "Slot: Open calendar requested for alarm ID:" << alarmID;
    DbusUIOpenSchedule openCalendar("com.deepin.Calendar",
                                    "/com/deepin/Calendar",
                                    QDBusConnection::sessionBus(),
                                    this);
    DRemindData::Ptr remindData = m_accountDB->getRemindData(alarmID);
    if (remindData.isNull()) {
        qCWarning(ServiceLogger) << "No corresponding reminder ID found";
        return;
    }
    DSchedule::Ptr schedule = getScheduleByRemind(remindData);
    QString scheduleStr;
    if (DSchedule::toJsonString(schedule, scheduleStr)) {
        openCalendar.OpenSchedule(scheduleStr);
    }
    //删除对应提醒任务数据
    m_accountDB->deleteRemindInfoByAlarmID(alarmID);
}

void DAccountModule::slotSyncState(const int syncState)
{
    qCDebug(ServiceLogger) << "Slot: Sync state changed for account:" << m_account->accountID() << "New state:" << syncState;
    m_account->setDtLastSync(QDateTime::currentDateTime());
    switch (syncState) {
    case 0:
        //执行正常
        m_account->setSyncState(DAccount::Sync_Normal);
        m_accountDB->updateAccountInfo();
        qCDebug(ServiceLogger) << "Sync completed successfully for account:" << m_account->accountID();
        //同步成功后更新提醒任务
        updateRemindSchedules(false);
        break;
    case 7506:
        //网络异常
        m_account->setSyncState(DAccount::Sync_NetworkAnomaly);
        qCWarning(ServiceLogger) << "Network anomaly during sync for account:" << m_account->accountID();
        break;
    case 7508:
        //存储已满
        m_account->setSyncState(DAccount::Sync_StorageFull);
        qCWarning(ServiceLogger) << "Storage full during sync for account:" << m_account->accountID();
        break;
    default:
        qCWarning(ServiceLogger) << "Server exception during sync for account:" << m_account->accountID() 
                                << "Error code:" << syncState;
        //默认服务器异常
        m_account->setSyncState(DAccount::Sync_ServerException);
        break;
    }

    emit signalDtLastUpdate();
    //错误处理
    emit signalSyncState();
}

void DAccountModule::slotDateUpdate(const DDataSyncBase::UpdateTypes updateType)
{
    qCDebug(ServiceLogger) << "Slot: Data update notification received. Type:" << updateType;
    if (updateType.testFlag(DDataSyncBase::Update_Setting)) {
        qCDebug(ServiceLogger) << "Updating setting change";
        emit signalSettingChange();
    }
    if (updateType.testFlag(DDataSyncBase::Update_Schedule)) {
        qCDebug(ServiceLogger) << "Updating schedule change";
        emit signalScheduleUpdate();
    }
    if (updateType.testFlag(DDataSyncBase::Update_ScheduleType)) {
        qCDebug(ServiceLogger) << "Updating schedule type change";
        emit signalScheduleTypeUpdate();
    }
}

// 导入日程
bool DAccountModule::importSchedule(const QString &icsFilePath, const QString &typeID, const bool cleanExists)
{
    qCDebug(ServiceLogger) << "Importing schedules from" << icsFilePath << "into type" << typeID << "Clean exists:" << cleanExists;
    CalendarCore::IcsCodec icalformat;
    QTimeZone timezone = QDateTime::currentDateTime().timeZone();
    CalendarCore::MemCalStore::Ptr cal(new CalendarCore::MemCalStore(timezone));
    QString diagnostic;
    auto ok = icalformat.load(cal, icsFilePath, &diagnostic);
    if (!ok) {
        qCWarning(ServiceLogger) << "Failed to load ICS file:" << icsFilePath << diagnostic;
        return false;
    }
    const auto events = cal->events();
    if (events.isEmpty()) {
        qCWarning(ServiceLogger) << "No events to import from ICS file:" << icsFilePath;
        return false;
    }

    CalendarCore::CalEvent::List selectedEvents;
    selectedEvents.reserve(events.size());
    QHash<QString, qsizetype> indices;
    QMultiHash<QString, CalendarCore::CalEvent::Ptr> exceptions;
    for (const auto &event : events) {
        const QString id = event->schedulingID();
        const auto existing = indices.constFind(id);
        if (existing == indices.cend()) {
            indices.insert(id, selectedEvents.size());
            selectedEvents.append(event);
            continue;
        }

        auto &selected = selectedEvents[existing.value()];
        if (selected->uid() != event->uid() || (!selected->hasRecurrenceId() && !event->hasRecurrenceId())) {
            qCWarning(ServiceLogger) << "Cannot import conflicting calendar events with schedule ID:" << id;
            return false;
        }
        if (event->hasRecurrenceId()) {
            exceptions.insert(id, event);
        } else {
            exceptions.insert(id, selected);
            selected = event;
        }
    }

    DSchedule::List schedules;
    schedules.reserve(selectedEvents.size());
    for (const auto &event : selectedEvents) {
        if (!event->dtStart().isValid() || !event->dtEnd().isValid() || event->dtEnd() < event->dtStart()) {
            qCWarning(ServiceLogger) << "Cannot import schedule with invalid dates:" << event->schedulingID();
            return false;
        }
        auto schedule = DSchedule::Ptr(new DSchedule(*event));
        schedule->setScheduleTypeID(typeID);
        for (const auto &exception : exceptions.values(event->schedulingID())) {
            if (!exception->cancelled() && (!exception->dtStart().isValid() || !exception->dtEnd().isValid()
                || exception->dtEnd() < exception->dtStart())) {
                qCWarning(ServiceLogger) << "Cannot import a detached occurrence with invalid dates:" << event->uid();
                return false;
            }
            schedule->setRecurrenceException(*exception);
        }
        schedules.append(schedule);
    }
    if (cleanExists) {
        if (!m_accountDB->replaceSchedulesByScheduleTypeID(typeID, schedules)) {
            qCWarning(ServiceLogger) << "Failed to replace schedules for type:" << typeID;
            return false;
        }
        emit signalScheduleUpdate();
        return true;
    }

    int importedCount = 0;
    for (const auto &sch : schedules) {
        QString scheduleID = m_accountDB->createSchedule(sch);
        if (!scheduleID.isEmpty()) {
            importedCount++;
            qCDebug(ServiceLogger) << "Successfully imported schedule:" << sch->summary()
                                   << "Start:" << sch->dtStart().toString()
                                   << "ID:" << scheduleID;
        } else {
            qCWarning(ServiceLogger) << "Failed to import schedule:" << sch->summary()
                                     << "Start:" << sch->dtStart().toString();
        }
    }
    qCInfo(ServiceLogger) << "Import completed: " << importedCount << " out of " << schedules.size() << " events successfully imported for type " << typeID;
    if (importedCount == 0) {
        qCWarning(ServiceLogger) << "WARNING: No schedules were successfully imported, despite having " << schedules.size() << " events in ICS file: " << icsFilePath;
    }
    // 发送日程更新信号
    emit signalScheduleUpdate();
    return importedCount > 0;
}

// 导出日程
bool DAccountModule::exportSchedule(const QString &icsFilePath, const QString &typeID)
{
    qCDebug(ServiceLogger) << "Exporting schedules to" << icsFilePath << "from type" << typeID;
    auto typeInfo = m_accountDB->getScheduleTypeByID(typeID);
    CalendarCore::MemCalStore::Ptr cal(new CalendarCore::MemCalStore(nullptr));
    // 附加扩展信息
    cal->setNonKDECustomProperty("X-DDE-CALENDAR-TYPE-ID", typeID);
    cal->setNonKDECustomProperty("X-DDE-CALENDAR-TYPE-NAME", typeInfo->displayName());
    cal->setNonKDECustomProperty("X-DDE-CALENDAR-TYPE-COLOR", typeInfo->getColorCode());
    cal->setNonKDECustomProperty("X-WR-CALNAME", typeInfo->displayName());

    auto ids = m_accountDB->getScheduleIDListByTypeID(typeID);
    foreach (auto id, ids) {
        auto schedule = m_accountDB->getScheduleByScheduleID(id);
        if (!schedule) {
            continue;
        }
        schedule->setRecurrenceExceptionsStored(false);
        cal->addEvent(schedule);
        for (const auto &exception : schedule->recurrenceExceptions()) {
            cal->addEvent(exception);
        }
    }
    qCDebug(ServiceLogger) << "Exporting" << cal->events().count() << "schedules.";
    CalendarCore::IcsCodec icalformat;
    return icalformat.save(cal, icsFilePath);
}
