// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <gtest/gtest.h>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <QStringList>

// Test that --quick-add option can be parsed by QCommandLineParser
TEST(test_main_quickadd, QuickAddOptionParsed)
{
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    parser.addOption(QCommandLineOption("quick-add", "Quick add a new event"));

    QStringList args = {"dde-calendar", "--quick-add"};
    parser.parse(args);

    EXPECT_TRUE(parser.isSet("quick-add"));
}

// Test that without --quick-add, the option is not set
TEST(test_main_quickadd, NoQuickAddOption)
{
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    parser.addOption(QCommandLineOption("quick-add", "Quick add a new event"));

    QStringList args = {"dde-calendar"};
    parser.parse(args);

    EXPECT_FALSE(parser.isSet("quick-add"));
}
