// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef TEST_SEARCHFILTERWIDGET_H
#define TEST_SEARCHFILTERWIDGET_H

#include "widget/searchfilterwidget.h"
#include "widget/schedulesearchview.h"
#include "gtest/gtest.h"
#include <QObject>

class test_searchfilterwidget : public QObject
    , public ::testing::Test
{
public:
    test_searchfilterwidget();
    ~test_searchfilterwidget();
    void SetUp() override;
    void TearDown() override;

protected:
    SearchFilterWidget *mFilterWidget = nullptr;
};

#endif // TEST_SEARCHFILTERWIDGET_H
