// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DACCOUNTDATABASE_H
#define DACCOUNTDATABASE_H

#include "ddatabase.h"
#include "daccount.h"
#include "dschedule.h"
#include "dscheduletype.h"
#include "dreminddata.h"
#include "duploadtaskdata.h"
#include "dtypecolor.h"
#include "dcaldavrecoveryitem.h"

#include <QSharedPointer>

class DAccountDataBase : public DDataBase
{
    Q_OBJECT
public:
    typedef QSharedPointer<DAccountDataBase> Ptr;

    explicit DAccountDataBase(const DAccount::Ptr &account, QObject *parent = nullptr);
    //初始化数据库数据，会创建数据库文件和相关数据表
    void initDBData() override;
    ///////////////日程信息
    //创建日程
    QString createSchedule(const DSchedule::Ptr &schedule);
    bool updateSchedule(const DSchedule::Ptr &schedule);
    bool updateScheduleWithIcs(const DSchedule::Ptr &schedule, const QString &ics);
    //根据日程id获取日程信息
    DSchedule::Ptr getScheduleByScheduleID(const QString &scheduleID);
    bool scheduleExistsByScheduleID(const QString &scheduleID) const;
    bool isScheduleDeletedByScheduleID(const QString &scheduleID) const;

    bool upsertCalDavRecoveryItem(const DCalDavRecoveryItem &item);
    DCalDavRecoveryItem::List getCalDavRecoveryItems(const QString &accountID) const;
    bool deleteCalDavRecoveryItem(const QString &accountID, const QString &localScheduleID);

    //根据日程类型ID获取日程id列表
    QStringList getScheduleIDListByTypeID(const QString &typeID);
    DSchedule::List getScheduleListByTypeID(const QString &typeID);
    bool deleteScheduleByScheduleID(const QString &scheduleID, const int isDeleted = 0);
    bool replaceSchedulesByScheduleTypeID(const QString &typeID, const DSchedule::List &schedules);
    bool deleteSchedulesByScheduleTypeID(const QString &typeID, const int isDeleted = 0);
    bool restoreSchedulesByScheduleTypeID(const QString &typeID);
    //根据关键字查询一定范围内的日程
    DSchedule::List querySchedulesByKey(const QString &key);
    //有界全量搜索：在 [dtStart, dtEnd] 范围内按关键字匹配日程，返回数量不超过 maxResults；
    //重复日程主记录优先保留，避免大量普通日程把无限重复日程挤出结果集。
    DSchedule::List querySchedulesByKeyForSearch(const QString &key, const QDateTime &dtStart,
                                                 const QDateTime &dtEnd, int maxResults);
    // 分页搜索：普通（非重复）日程按 (dtStart, scheduleID, accountID) 游标返回一页
    DSchedule::List queryNonRecurringSchedulesByKeyForSearch(
        const QString &key, const QDateTime &dtStart, const QDateTime &dtEnd, int maxResults,
        const QDateTime &afterStart, const QString &afterId, const QString &afterAccountId);
    // 分页搜索：第一次请求时返回该账户所有匹配的重复主记录，由客户端按范围展开
    DSchedule::List queryRecurringSchedulesByKeyForSearch(const QString &key, const QDateTime &dtStart,
                                                          const QDateTime &dtEnd);
    //根据重复规则查询一定范围内的日程
    DSchedule::List querySchedulesByRRule(const QString &key, const int &rruleType);
    //获取需要提醒的日程信息
    DSchedule::List getRemindSchedule();

    ///////////////类型信息
    /**
     * @brief createScheduleType        创建日程类型
     * @param typeInfo
     * @return
     */
    QString createScheduleType(const DScheduleType::Ptr &scheduleType);
    virtual DScheduleType::Ptr getScheduleTypeByID(const QString &typeID, const int isDeleted = 0);
    virtual DScheduleType::List getScheduleTypeList(const int isDeleted = 0);
    bool scheduleTypeByUsed(const QString &typeID, const int isDeleted = 0);
    bool deleteScheduleTypeByID(const QString &typeID, const int isDeleted = 0);
    bool restoreScheduleTypeByID(const QString &typeID);
    bool updateScheduleType(const DScheduleType::Ptr &scheduleType);

    //获取节假日类型ID
    QString getFestivalTypeID();
    ///////////////帐户信息
    void getAccountInfo(const DAccount::Ptr &account);
    void updateAccountInfo();

    ///////////////////类型颜色
    bool addTypeColor(const DTypeColor::Ptr &typeColor);
    bool addTypeColor(DTypeColor &typeColor);
    void deleteTypeColor(const QString &colorNo);
    //获取内置类型颜色
    DTypeColor::List getSysColor();

    ////////////////////任务
    /**
     * @brief createRemindInfo          存储提醒日程的相关信息
     * @param remind
     */
    void createRemindInfo(const DRemindData::Ptr &remind);

    /**
     * @brief updateRemindJob       更新对应的稍后提醒日程
     * @param job                   日程信息
     */
    void updateRemindInfo(const DRemindData::Ptr &remind);

    void deleteRemindInfoByAlarmID(const QString &alarmID);

    DRemindData::Ptr getRemindData(const QString &alarmID);

    /**
     * @brief getValidRemindJob     获取未提醒的稍后提醒日程
     * @return
     */
    DRemindData::List getValidRemindJob();
    /**
     * @brief clearRemindJobDatabase    清空稍后提醒表
     */
    void clearRemindJobDatabase();

    DRemindData::List getRemindByScheduleID(const QString &scheduleID);

    /**
     * @brief deleteRemindJobs      根据日程id删除提醒日程信息
     * @param Ids                   日程id集
     */
    void deleteRemindInfos(const QStringList &jobIDs);

    //添加上传任务
    void addUploadTask(const DUploadTaskData::Ptr &uploadTask);
    DUploadTaskData::List getUploadTask();
    void deleteUploadTask(const QString &taskID);

protected:
    virtual void initScheduleType();
    //初始化系统类型
    virtual void initSysType();
    void systemTypeTran(const DScheduleType::Ptr &type);

protected:
    void createDB() override;
    //初始化日程数据库
    void initScheduleDB();
    void initTypeColor();
    void initAccountDB();

protected:
    DAccount::Ptr m_account;
};

#endif // DACCOUNTDATABASE_H
