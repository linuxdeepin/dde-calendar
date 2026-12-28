// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "dbusaccountrequest.h"
#include "commondef.h"
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtDebug>

namespace {

bool isValidScheduleQueryResult(const QString &payload)
{
    if (payload.isEmpty()) {
        return false;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(payload.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return false;
    }

    const QJsonObject result = document.object();
    if (!result.value(QStringLiteral("query")).isString()
        || !result.value(QStringLiteral("schedules")).isArray()) {
        return false;
    }

    const QString query = result.value(QStringLiteral("query")).toString();
    QJsonParseError queryError;
    const QJsonDocument queryDocument = QJsonDocument::fromJson(query.toUtf8(), &queryError);
    if (queryError.error != QJsonParseError::NoError || !queryDocument.isObject()) {
        return false;
    }

    return !DScheduleQueryPar::fromJsonString(query).isNull();
}

} // namespace

DbusAccountRequest::DbusAccountRequest(const QString &path, const QString &interface, QObject *parent)
    : DbusRequestBase(path, interface, QDBusConnection::sessionBus(), parent)
{
    qRegisterMetaType<DSchedule::SearchPageResult>("DSchedule::SearchPageResult");
    const auto connectSignal = [this](const char *signal, const char *signature) {
        if (!QDBusConnection::sessionBus().connect(this->service(), this->path(),
                                                   this->interface(), signal, signature, this,
                                                   SLOT(slotDbusCall(QDBusMessage)))) {
            qCWarning(ClientLogger) << "Failed to connect account DBus signal:"
                                    << signal << "path:" << this->path();
        }
    };
    connectSignal("scheduleUpdate", "");
    connectSignal("scheduleTypeUpdate", "");
    connectSignal("calDavScheduleCreateFailed", "i");
}

/**
 * @brief getAccountInfo        获取帐户信息
 * @return
 */
void DbusAccountRequest::getAccountInfo()
{
    asyncCall("getAccountInfo");
}

/**
 * @brief DbusAccountRequest::setAccountExpandStatus
 * 设置帐户列表展开状态
 * @param expandStatus 展开状态
 */
void DbusAccountRequest::setAccountExpandStatus(bool expandStatus)
{
    qCDebug(ClientLogger) << "Setting account expand status to:" << expandStatus << "for path:" << this->path();
    QDBusMessage msg = QDBusMessage::createMethodCall(
        this->service(),
        this->path(),
        "org.freedesktop.DBus.Properties",
        "Set"
    );
    msg << this->interface() << "isExpand" << QVariant::fromValue(QDBusVariant(expandStatus));
    QDBusConnection::sessionBus().asyncCall(msg);
}

void DbusAccountRequest::setAccountState(DAccount::AccountStates state)
{
    qCDebug(ClientLogger) << "Setting account state to:" << state << "for path:" << this->path();
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    interface.setProperty("accountState", QVariant(state));
}

void DbusAccountRequest::setSyncFreq(const QString &freq)
{
    qCDebug(ClientLogger) << "Setting sync frequency to:" << freq << "for path:" << this->path();
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    interface.setProperty("syncFreq", QVariant(freq));
}

DAccount::AccountStates DbusAccountRequest::getAccountState()
{
    qCDebug(ClientLogger) << "Getting account state for path:" << this->path();
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    return static_cast<DAccount::AccountStates>(interface.property("accountState").toInt());
}

DAccount::AccountSyncState DbusAccountRequest::getSyncState()
{
    qCDebug(ClientLogger) << "Getting sync state for path:" << this->path();
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    return static_cast<DAccount::AccountSyncState>(interface.property("syncState").toInt());
}

QString DbusAccountRequest::getSyncFreq()
{
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    return interface.property("syncFreq").toString();
}

/**
 * @brief getScheduleTypeList      获取日程类型信息集
 * @return
 */
void DbusAccountRequest::getScheduleTypeList()
{
    asyncCall("getScheduleTypeList");
}

/**
 * @brief getScheduleTypeByID        根据日程类型ID获取日程类型信息
 * @param typeID                日程类型ID
 * @return
 */
void DbusAccountRequest::getScheduleTypeByID(const QString &typeID)
{
    qCDebug(ClientLogger) << "Requesting schedule type by ID:" << typeID << "for path:" << this->path();
    asyncCall("getScheduleTypeByID", {QVariant(typeID)});
}

/**
 * @brief createScheduleType         创建日程类型
 * @param typeInfo              类型信息
 * @return                      日程类型ID
 */
void DbusAccountRequest::createScheduleType(const DScheduleType::Ptr &typeInfo)
{
    qCDebug(ClientLogger) << "Creating schedule type:" << typeInfo->displayName() << "for path:" << this->path();
    QString jsonStr;
    DScheduleType::toJsonString(typeInfo, jsonStr);
    asyncCall("createScheduleType", {QVariant(jsonStr)});
}

/**
 * @brief updateScheduleType         更新日程类型
 * @param typeInfo              类型信息
 * @return                      是否成功，true:更新成功
 */
void DbusAccountRequest::updateScheduleType(const DScheduleType::Ptr &typeInfo)
{
    qCDebug(ClientLogger) << "Updating schedule type:" << typeInfo->displayName() << "ID:" << typeInfo->typeID() << "for path:" << this->path();
    QString jsonStr;
    DScheduleType::toJsonString(typeInfo, jsonStr);
    asyncCall("updateScheduleType", {QVariant(jsonStr)});
}

/**
 * @brief DbusAccountRequest::updateScheduleTypeShowState
 * 更新类型显示状态
 * @param typeInfo
 */
void DbusAccountRequest::updateScheduleTypeShowState(const DScheduleType::Ptr &typeInfo)
{
    qCDebug(ClientLogger) << "Updating schedule type show state for type:" << typeInfo->displayName() << "ID:" << typeInfo->typeID() << "for path:" << this->path();
    QString jsonStr;
    DScheduleType::toJsonString(typeInfo, jsonStr);
    QString callName = "updateScheduleTypeShowState";
    asyncCall("updateScheduleType", callName, {QVariant(jsonStr)});
}

/**
 * @brief deleteScheduleTypeByID     根据日程类型ID删除日程类型
 * @param typeID                日程类型ID
 * @return                      是否成功，true:更新成功
 */
void DbusAccountRequest::deleteScheduleTypeByID(const QString &typeID)
{
    qCDebug(ClientLogger) << "Deleting schedule type ID:" << typeID << "for path:" << this->path();
    QList<QVariant> argumentList;
    asyncCall("deleteScheduleTypeByID", {QVariant(typeID)});
}

/**
 * @brief scheduleTypeByUsed         日程类型是否被使用
 * @param typeID                日程类型ID
 * @return
 */
bool DbusAccountRequest::scheduleTypeByUsed(const QString &typeID)
{
    qCDebug(ClientLogger) << "Checking if schedule type ID:" << typeID << "is in use for path:" << this->path();
    QDBusMessage ret = call("scheduleTypeByUsed", QVariant(typeID));
    return ret.arguments().value(0).toBool();
}

/**
 * @brief createSchedule             创建日程
 * @param ScheduleInfo               日程信息
 * @return                      返回日程ID
 */
void DbusAccountRequest::createSchedule(const DSchedule::Ptr &scheduleInfo)
{
    qCDebug(ClientLogger) << "Creating schedule:" << scheduleInfo->summary() << "for path:" << this->path();
    QString jsonStr;
    DSchedule::toJsonString(scheduleInfo, jsonStr);
    asyncCall("createSchedule", {QVariant(jsonStr)});
}

/**
 * @brief updateSchedule             更新日程
 * @param ScheduleInfo               日程信息
 * @return                      是否成功，true:更新成功
 */
void DbusAccountRequest::updateSchedule(const DSchedule::Ptr &scheduleInfo)
{
    qCDebug(ClientLogger) << "Updating schedule:" << scheduleInfo->summary() << "ID:" << scheduleInfo->schedulingID() << "for path:" << this->path();
    QString jsonStr;
    DSchedule::toJsonString(scheduleInfo, jsonStr);
    asyncCall("updateSchedule", {QVariant(jsonStr)});
}

DSchedule::Ptr DbusAccountRequest::getScheduleByScheduleID(const QString &scheduleID)
{
    qCDebug(ClientLogger) << "Getting schedule by ID:" << scheduleID << "for path:" << this->path();
    QList<QVariant> argumentList;
    argumentList << QVariant::fromValue(scheduleID);
    QDBusPendingCall pCall = asyncCallWithArgumentList(QStringLiteral("getScheduleByScheduleID"), argumentList);
    pCall.waitForFinished();
    QDBusMessage reply = pCall.reply();
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qCWarning(ClientLogger) << "Failed to get schedule by ID:" << scheduleID << "Error:" << reply.errorMessage();
        return nullptr;
    }
    QDBusReply<QString> scheduleReply = reply;
    QString scheduleStr = scheduleReply.value();
    DSchedule::Ptr schedule;
    DSchedule::fromJsonString(schedule, scheduleStr);
    return schedule;
}

/**
 * @brief deleteScheduleByScheduleID      根据日程ID删除日程
 * @param ScheduleID                 日程ID
 * @return                      是否成功，true:删除成功
 */
void DbusAccountRequest::deleteScheduleByScheduleID(const QString &scheduleID)
{
    qCDebug(ClientLogger) << "Deleting schedule ID:" << scheduleID << "for path:" << this->path();
    QList<QVariant> argumentList;
    asyncCall("deleteScheduleByScheduleID", {QVariant(scheduleID)});
}

/**
 * @brief deleteSchedulesByScheduleTypeID 根据日程类型ID删除日程
 * @param typeID                日程类型ID
 * @return                      是否成功，true:删除成功
 */
void DbusAccountRequest::deleteSchedulesByScheduleTypeID(const QString &typeID)
{
    qCDebug(ClientLogger) << "Deleting all schedules for type ID:" << typeID << "for path:" << this->path();
    QList<QVariant> argumentList;
    asyncCall("deleteSchedulesByScheduleTypeID", {QVariant(typeID)});
}

/**
 * @brief querySchedulesWithParameter        根据查询参数查询日程
 * @param params                        具体的查询参数
 * @return                              查询到的日程集
 */
void DbusAccountRequest::querySchedulesWithParameter(const DScheduleQueryPar::Ptr &params)
{
    //key为空为正常日程获取，不为空则为搜索日程
    QString callName = "searchSchedulesWithParameter";
    if (params->key().isEmpty()) {
        callName = "querySchedulesWithParameter";
        m_priParams = params;
        m_primaryScheduleQueryEmpty = false;
    }
    QString jsonStr = DScheduleQueryPar::toJsonString(params);
    asyncCall("querySchedulesWithParameter", callName, {QVariant(jsonStr)});
}

void DbusAccountRequest::completeEmptyScheduleQuery(const DScheduleQueryPar::Ptr &params)
{
    m_priParams = params;
    m_primaryScheduleQueryEmpty = true;
    emit signalGetScheduleListFinish(QMap<QDate, DSchedule::List>());
}

void DbusAccountRequest::completeEmptyScheduleSearchQuery()
{
    emit signalSearchScheduleListFinish(QMap<QDate, DSchedule::List>());
}

bool DbusAccountRequest::querySchedulesByExternal(const DScheduleQueryPar::Ptr &params, QString &json)
{
    const QString query = DScheduleQueryPar::toJsonString(params);
    if (query.isEmpty()) {
        qCWarning(ClientLogger) << "Cannot query schedules externally with empty parameters";
        return false;
    }

    QDBusPendingReply<QString> reply = call("querySchedulesWithParameter", QVariant(query));
    if (reply.isError()) {
        qCWarning(ClientLogger) << "External schedule query failed:" << reply.error().message();
        return false;
    }
    json = reply.argumentAt<0>();
    if (!isValidScheduleQueryResult(json)) {
        qCWarning(ClientLogger) << "Invalid external schedule query result for path:" << this->path();
        json.clear();
        return false;
    }
    return true;
}

void DbusAccountRequest::getSysColors()
{
    asyncCall("getSysColors");
}

QString DbusAccountRequest::getDtLastUpdate()
{
    qCDebug(ClientLogger) << "Getting last update time for path:" << this->path();
    QDBusInterface interface(this->service(), this->path(), this->interface(), QDBusConnection::sessionBus(), this);
    QString datetime = interface.property("dtLastUpdate").toString();
    return datetime;
}

void DbusAccountRequest::slotCallFinished(CDBusPendingCallWatcher *call)
{
    qCDebug(ClientLogger) << "DBus account call finished"
                            << "method:" << call->getmember()
                            << "path:" << this->path()
                            << "error:" << call->isError();
    int ret = 0;
    bool canCall = true;
    QVariant msg;

    if (call->isError()) {
        qCWarning(ClientLogger) << "DBus call error - Method:" << call->reply().member() 
                                << "Error:" << call->error().message()
                                << "Path:" << this->path();
        ret = 1;
    } else {
        if (call->getmember() == "getAccountInfo") {
            qCDebug(ClientLogger) << "Processing account info response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString str = reply.argumentAt<0>();
            DAccount::Ptr ptr;
            ptr.reset(new DAccount());
            if (DAccount::fromJsonString(ptr, str)) {
                qCDebug(ClientLogger) << "Successfully parsed account info for:" << ptr->accountName();
                emit signalGetAccountInfoFinish(ptr);
            } else {
                qCWarning(ClientLogger) << "Failed to parse account info JSON for path:" << this->path();
                ret = 2;
            }
        } else if (call->getmember() == "getScheduleTypeList") {
            qCDebug(ClientLogger) << "Processing schedule type list response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString str = reply.argumentAt<0>();
            DScheduleType::List stList;
            if (DScheduleType::fromJsonListString(stList, str)) {
                qCDebug(ClientLogger) << "Successfully parsed" << stList.size() << "schedule types";
                emit signalGetScheduleTypeListFinish(stList);
            } else {
                qCWarning(ClientLogger) << "Failed to parse schedule type list JSON for path:" << this->path();
                ret = 2;
            }
        } else if (call->getmember() == "querySchedulesWithParameter") {
            qCDebug(ClientLogger) << "Processing schedule query response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString str = reply.argumentAt<0>();
            // An invalid payload is not a valid query result: the service
            // returns an empty string when the call is rejected or parameters
            // are invalid, while a legitimate empty result is still valid JSON.
            // Emitting an empty map here would wipe the loaded schedules.
            if (!isValidScheduleQueryResult(str)) {
                qCWarning(ClientLogger) << "Invalid schedule query result for path:" << this->path();
                ret = 2;
            } else {
                QMap<QDate, DSchedule::List> map = DSchedule::fromQueryResult(str);
                int scheduleCount = 0;
                for (const DSchedule::List &schedules : map) {
                    scheduleCount += schedules.size();
                }
                qCDebug(ClientLogger) << "Query returned schedules"
                                        << "path:" << this->path()
                                        << "dateCount:" << map.size()
                                        << "scheduleCount:" << scheduleCount;
                emit signalGetScheduleListFinish(map);
            }
        } else if (call->getmember() == "searchSchedulesWithParameter") {
            qCDebug(ClientLogger) << "Processing schedule search response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString str = reply.argumentAt<0>();
            if (!isValidScheduleQueryResult(str)) {
                qCWarning(ClientLogger) << "Invalid schedule search result for path:" << this->path();
                ret = 2;
            } else {
                DSchedule::SearchPageResult page;
                if (DSchedule::fromSearchPageResult(str, page)) {
                    QMap<QDate, DSchedule::List> combined = page.normalSchedules;
                    for (auto it = page.staticSchedules.constBegin(); it != page.staticSchedules.constEnd(); ++it) {
                        combined[it.key()].append(it.value());
                    }
                    qCDebug(ClientLogger) << "Paged search returned schedules for" << combined.size() << "dates";
                    msg = QVariant::fromValue(page);
                    emit signalSearchScheduleListFinish(combined);
                } else {
                    // Compatibility with an older service that ignores the
                    // pagedSearch flag and returns the legacy list payload.
                    QMap<QDate, DSchedule::List> map = DSchedule::fromQueryResult(str);
                    DSchedule::SearchPageResult legacyPage;
                    legacyPage.normalSchedules = map;
                    // Negative means this response has no paging protocol: the
                    // client may drain it locally but must not request it again.
                    legacyPage.normalRecordCount = -1;
                    msg = QVariant::fromValue(legacyPage);
                    qCDebug(ClientLogger) << "Search returned schedules for" << map.size() << "dates";
                    emit signalSearchScheduleListFinish(map);
                }
            }
        } else if (call->getmember() == "getSysColors") {
            qCDebug(ClientLogger) << "Processing system colors response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString str = reply.argumentAt<0>();
            DTypeColor::List list = DTypeColor::fromJsonString(str);
            qCDebug(ClientLogger) << "Successfully parsed" << list.size() << "system colors";
            emit signalGetSysColorsFinish(list);
        } else if (call->getmember() == "createScheduleType") {
            //创建日程类型结束
            qCDebug(ClientLogger) << "Processing create schedule type response for path:" << this->path();
            QDBusPendingReply<QString> reply = *call;
            QString scheduleTypeId = reply.argumentAt<0>();
            qCDebug(ClientLogger) << "Created schedule type with ID:" << scheduleTypeId;
            msg = scheduleTypeId;
        } else if (call->getmember() == "createSchedule") {
            const QDBusPendingReply<QString> reply = *call;
            if (reply.isError()) {
                ret = 1;
            } else {
                msg = reply.value();
            }
        } else if (call->getmember() == "importSchedule" || call->getmember() == "deleteScheduleTypeByID") {
            const QDBusPendingReply<bool> reply = *call;
            if (reply.isError()) {
                ret = 1;
                qCWarning(ClientLogger) << "Invalid response to" << call->getmember() << reply.error().message();
            } else {
                msg = reply.value();
            }
        } else if (call->getmember() == "updateScheduleTypeShowState") {
            //更新日程类型显示状态结束
            qCDebug(ClientLogger) << "Processing update schedule type show state response for path:" << this->path();
            canCall = false;
            //重新读取日程数据
            setCallbackFunc(call->getCallbackFunc());
            querySchedulesWithParameter(m_priParams);
        }
    }
    if (canCall && call->getCallbackFunc() != nullptr) {
        qCDebug(ClientLogger) << "Executing callback for method:" << call->getmember() << "with ret:" << ret;
        call->getCallbackFunc()({ret, msg});
    }
    call->deleteLater();
}

void DbusAccountRequest::slotDbusCall(const QDBusMessage &msg)
{
    qCDebug(ClientLogger) << "Received DBus signal:" << msg.member() << "for path:" << this->path();
    if (msg.member() == "PropertiesChanged") {
        qCDebug(ClientLogger) << "Processing properties changed signal";
        QDBusPendingReply<QString, QVariantMap, QStringList> reply = msg;
        onPropertiesChanged(reply.argumentAt<0>(), reply.argumentAt<1>(), reply.argumentAt<2>());
    } else if (msg.member() == "scheduleTypeUpdate") {
        qCDebug(ClientLogger) << "Schedule type update signal received, refreshing type list";
        getScheduleTypeList();
    } else if (msg.member() == "calDavScheduleCreateFailed") {
        const int createFailure = msg.arguments().value(0).toInt();
        qCWarning(ClientLogger) << "CalDAV schedule creation failed"
                                << "path:" << this->path()
                                << "createFailure:" << createFailure;
        emit signalCalDavScheduleCreateFailed(createFailure);
    } else if (msg.member() == "scheduleUpdate") {
        //更新全局数据
        qCDebug(ClientLogger) << "Schedule update signal received, refreshing data";
        if (m_primaryScheduleQueryEmpty) {
            emit signalGetScheduleListFinish(QMap<QDate, DSchedule::List>());
            emit signalSearchUpdate();
            return;
        }
        if (m_priParams.isNull()) {
            const QDate currentDate = QDate::currentDate();
            const QDate startDate = currentDate.addMonths(-3);
            const QDate endDate = currentDate.addMonths(3);
            m_priParams.reset(new DScheduleQueryPar);
            m_priParams->setDtStart(QDateTime(startDate, QTime(0, 0, 0)));
            m_priParams->setDtEnd(QDateTime(endDate, QTime(23, 59, 59)));
            qCWarning(ClientLogger) << "Schedule update arrived before initial query; using default refresh range"
                                    << m_priParams->dtStart() << m_priParams->dtEnd();
        }
        querySchedulesWithParameter(m_priParams);
        //更新搜索数据
        emit signalSearchUpdate();
    }
}

void DbusAccountRequest::onPropertiesChanged(const QString &, const QVariantMap &changedProperties, const QStringList &)
{
    qCDebug(ClientLogger) << "Processing" << changedProperties.size() << "property changes for path:" << this->path();
    for (QVariantMap::const_iterator it = changedProperties.cbegin(), end = changedProperties.cend(); it != end; ++it) {
        if (it.key() == "syncState") {
            int state = it.value().toInt();
            qCDebug(ClientLogger) << "Sync state changed to:" << state;
            emit signalSyncStateChange(static_cast<DAccount::AccountSyncState>(state));
        } else if (it.key() == "accountState") {
            int state = it.value().toInt();
            qCDebug(ClientLogger) << "Account state changed to:" << state;
            emit signalAccountStateChange(static_cast<DAccount::AccountStates>(state));
        }
        if (it.key() == "dtLastUpdate") {
            qCDebug(ClientLogger) << "Last update time changed";
            emit signalDtLastUpdate(getDtLastUpdate());
        }
        if (it.key() == "accountState") {
            emit signalAccountStateChange(getAccountState());
        }
        if (it.key() == "dtLastUpdate") {
            emit signalDtLastUpdate(getDtLastUpdate());
        }
        if (it.key() == "accountState") {
            emit signalAccountStateChange(getAccountState());
        }
    }
}

void DbusAccountRequest::importSchedule(QString icsFilePath, QString typeID, bool cleanExists)
{
    asyncCall("importSchedule", {QVariant(icsFilePath), QVariant(typeID), QVariant(cleanExists)});
}

void DbusAccountRequest::exportSchedule(QString icsFilePath, QString typeID)
{
    asyncCall("exportSchedule", {QVariant(icsFilePath), QVariant(typeID)});
}
