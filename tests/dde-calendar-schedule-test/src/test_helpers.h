// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef SCHEDULE_TEST_TEST_HELPERS_H
#define SCHEDULE_TEST_TEST_HELPERS_H

// 本目标（dde-calendar-schedule-test）专用测试助手。
// 历史上 test_schedulebasetask.cpp 直接复用 plugin-test 目录下的 test_helpers.h，
// 其 MockScheduleBaseTask 与本目录 mock_schedulebasetask.h 的同名类布局不同，
// 同一二进制内两份定义触发 ODR 冲突（链接器折叠符号后构造/析构踩内存，
// 表现为 PC=0 段错误，正是当年整套用例被硬编码跳过的根因）。
// 此处通过同目录同名头文件优先解析，将助手统一绑定到本地 mock，
// 保证本目标内 MockScheduleBaseTask 只有这一份定义。

#include "mock_schedulebasetask.h"
#include "dschedule.h"

// 可配置返回值的 scheduleState 测试替身（成员语义与 plugin-test 助手保持一致）
class TestableScheduleState : public scheduleState
{
public:
    explicit TestableScheduleState(scheduleBaseTask *task)
        : scheduleState(task)
    {
    }

    Filter_Flag m_filterResult = Fileter_Normal;
    Reply m_errReply;
    Reply m_normalReply;
    Reply m_intentReply;
    bool m_errCalled = false;
    bool m_normalCalled = false;

    Reply getReplyByIntent(bool isOK) override
    {
        Q_UNUSED(isOK);
        return m_intentReply;
    }

    Filter_Flag eventFilter(const JsonData *jsonData) override
    {
        Q_UNUSED(jsonData);
        return m_filterResult;
    }

    Reply ErrEvent() override
    {
        m_errCalled = true;
        return m_errReply;
    }

    Reply normalEvent(const JsonData *jsonData) override
    {
        Q_UNUSED(jsonData);
        m_normalCalled = true;
        return m_normalReply;
    }
};

// 构造 n 条空日程的辅助函数
inline DSchedule::List makeScheduleList(int count)
{
    DSchedule::List list;
    for (int i = 0; i < count; ++i) {
        list.append(DSchedule::Ptr(new DSchedule()));
    }
    return list;
}

#endif // SCHEDULE_TEST_TEST_HELPERS_H
