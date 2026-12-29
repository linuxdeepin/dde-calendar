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

// Test that parse() does not exit on --help (unlike process())
TEST(test_main_quickadd, ParseDoesNotExitOnHelp)
{
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    parser.addOption(QCommandLineOption("quick-add", "Quick add a new event"));

    QStringList args = {"dde-calendar", "--help"};
    bool ok = parser.parse(args);
    // parse() returns false for unknown options but does not exit
    // --help is handled by parse() by setting isSet("help")
    EXPECT_TRUE(parser.isSet("help"));
}

// Test quick-add option has the correct description
TEST(test_main_quickadd, QuickAddOptionDescription)
{
    QCommandLineOption quickAddOption("quick-add", "Quick add a new event");
    EXPECT_EQ(quickAddOption.description(), QString("Quick add a new event"));
    EXPECT_TRUE(quickAddOption.names().contains("quick-add"));
}
