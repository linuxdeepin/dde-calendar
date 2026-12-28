// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DSCHEDULEQUERYPAR_H
#define DSCHEDULEQUERYPAR_H

#include <QDateTime>
#include <QString>
#include <QSharedPointer>

//查询日程相关参数
class DScheduleQueryPar
{
public:
    typedef QSharedPointer<DScheduleQueryPar> Ptr;

    enum QueryType {
        Query_None,
        Query_RRule, //查询重复规则
        Query_Top, //查询前多少个
        Query_ScheduleID //查询日程ID
    };

    enum RRuleType {
        RRule_None, //从不
        RRule_Day, //每天
        RRule_Work, //每工作日
        RRule_Week, //每周
        RRule_Month, //每月
        RRule_Year, //每年
    };

    // 搜索结果的日程对象类型筛选；默认全部
    enum ObjectType {
        Object_All = 0,
        Object_Schedule = 1, //仅日程
        Object_Festival = 2, //仅节日
    };

    DScheduleQueryPar();

    QDateTime dtStart() const;
    void setDtStart(const QDateTime &dtStart);

    QDateTime dtEnd() const;
    void setDtEnd(const QDateTime &dtEnd);

    QString key() const;
    void setKey(const QString &key);

    static DScheduleQueryPar::Ptr fromJsonString(const QString &queryStr);
    static QString toJsonString(const DScheduleQueryPar::Ptr &queryPar);

    QueryType queryType() const;
    void setQueryType(const QueryType &queryType);

    int queryTop() const;
    void setQueryTop(int queryTop);

    RRuleType rruleType() const;
    void setRruleType(const RRuleType &rruleType);

    // 搜索最大结果数（0 表示不限制，保持兼容旧协议）
    int maxResults() const;
    void setMaxResults(int maxResults);

    // 搜索结果对象类型筛选（默认全部）
    ObjectType objectType() const;
    void setObjectType(const ObjectType &objectType);

    // 分页搜索：页面结果按 master 的 (dtStart, scheduleID, accountID) 游标继续加载
    bool pagedSearch() const;
    void setPagedSearch(bool pagedSearch);

    QDateTime afterStart() const;
    void setAfterStart(const QDateTime &afterStart);
    bool hasAfterCursor() const;

    QString afterId() const;
    void setAfterId(const QString &afterId);

    QString afterAccountId() const;
    void setAfterAccountId(const QString &afterAccountId);

    void clearAfterCursor();

private:
    QString m_key; //查询关键字，如果查询类型为日程ID，则表示日程ID
    int m_queryTop; //查询范围内前多少个日程
    RRuleType m_rruleType; //查询对应重复规则的日程
    QueryType m_queryType; //查询的类型
    QDateTime m_dtStart; //查询的起始时间
    QDateTime m_dtEnd; //查询的截止时间
    int m_maxResults; //搜索结果最大返回数，0 表示不限制
    ObjectType m_objectType; //搜索结果对象类型
    bool m_pagedSearch = false; //分页搜索响应，重复主记录按搜索范围逐页展开
    QDateTime m_afterStart; //下一页起始：上一页最后一条主日程的 dtStart
    QString m_afterId; //下一页起始：上一页最后一条主日程的 scheduleID
    QString m_afterAccountId; //下一页起始：上一页最后一条主日程的 accountID
};

Q_DECLARE_METATYPE(DScheduleQueryPar)
Q_DECLARE_METATYPE(DScheduleQueryPar::Ptr)

#endif // DSCHEDULEQUERYPAR_H
