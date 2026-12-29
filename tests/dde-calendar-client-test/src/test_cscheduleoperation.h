// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef TEST_CSCHEDULEOPERATION_H
#define TEST_CSCHEDULEOPERATION_H

#include "../third-party_stub/stub.h"
#include "scheduleTask/cscheduleoperation.h"
#include "gtest/gtest.h"

#include <QObject>

// QObject 不可拷贝/赋值，用指针持有并在 SetUp 中于打桩完成后构造
class test_cscheduleoperation : public QObject
    , public ::testing::Test
{
public:
    test_cscheduleoperation() = default;
    ~test_cscheduleoperation() override = default;
    void SetUp() override;
    void TearDown() override;

public:
    CScheduleOperation *operation = nullptr;

public:
    Stub stub;
};

#endif // TEST_CSCHEDULEOPERATION_H
