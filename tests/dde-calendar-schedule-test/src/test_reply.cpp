// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// interface/reply.h 的纯值类单测：全部构造/拷贝/赋值、getter/setter、
// update 三种重载、无效 QVariant 分支与 operator int。
// 纯 QString/QVariant 逻辑，无 GUI/DBus 依赖，离屏安全。

#include <gtest/gtest.h>
#include "reply.h"
#include "globaldef.h"

namespace {

// 无效 QVariant 分支只能通过直接改私有成员触达（-fno-access-control）
Reply makeInvalidReply()
{
    Reply r;
    r.code(5);
    r.displayMessage("disp");
    r.ttsMessage("tts");
    r.messageCode = QVariant();
    r.messageDisplay = QVariant();
    r.messageTTS = QVariant();
    return r;
}

} // namespace

TEST(ReplyTest, DefaultCtor_HasFailCodeAndEmptyMessages)
{
    Reply r;
    EXPECT_EQ(ERR_FAIL, r.code());
    EXPECT_TRUE(r.displayMessage().isEmpty());
    EXPECT_TRUE(r.ttsMessage().isEmpty());
    EXPECT_EQ(0, r.getReplyType());
    EXPECT_TRUE(r.getShouldEndSession());
    EXPECT_EQ(nullptr, r.getReplyWidget());
}

TEST(ReplyTest, MessageCtor_SetsDisplayTtsAndType)
{
    Reply r(ERR_SUCCESS, "hello", Reply::RT_STRING_TTS | Reply::RT_STRING_DISPLAY);
    EXPECT_EQ(ERR_SUCCESS, r.code());
    EXPECT_EQ("hello", r.displayMessage());
    EXPECT_EQ("hello", r.ttsMessage());
    EXPECT_EQ(Reply::RT_STRING_TTS | Reply::RT_STRING_DISPLAY, r.getReplyType());
}

TEST(ReplyTest, FullCtor_SeparatesDisplayAndTts)
{
    QWidget parent;
    Reply r(ERR_SUCCESS, "display text", "tts text",
            Reply::RT_POP_WIDGET | Reply::RT_INNER_WIDGET, &parent);
    EXPECT_EQ(ERR_SUCCESS, r.code());
    EXPECT_EQ("display text", r.displayMessage());
    EXPECT_EQ("tts text", r.ttsMessage());
    EXPECT_EQ(Reply::RT_POP_WIDGET | Reply::RT_INNER_WIDGET, r.getReplyType());
    EXPECT_EQ(&parent, r.getReplyWidget());
    EXPECT_TRUE(r.getShouldEndSession());
}

TEST(ReplyTest, CopyCtor_CopiesAllFields)
{
    Reply src(ERR_SUCCESS, "d", "t", Reply::RT_POP_WIDGET, nullptr);
    src.setShouldEndSession(false);
    Reply dst(src);
    EXPECT_EQ(src.code(), dst.code());
    EXPECT_EQ(src.displayMessage(), dst.displayMessage());
    EXPECT_EQ(src.ttsMessage(), dst.ttsMessage());
    EXPECT_EQ(src.getReplyType(), dst.getReplyType());
    EXPECT_EQ(src.getShouldEndSession(), dst.getShouldEndSession());
    // 拷贝是深拷贝：修改副本不影响原对象
    dst.displayMessage("changed");
    EXPECT_EQ("d", src.displayMessage());
}

TEST(ReplyTest, AssignOperator_CopiesAllFields)
{
    Reply src(ERR_SUCCESS, "d", "t", Reply::RT_STRING_TTS, nullptr);
    Reply dst;
    dst = src;
    EXPECT_EQ(src.code(), dst.code());
    EXPECT_EQ(src.displayMessage(), dst.displayMessage());
    EXPECT_EQ(src.ttsMessage(), dst.ttsMessage());
    EXPECT_EQ(src.getReplyType(), dst.getReplyType());
    // 自赋值安全
    dst = dst;
    EXPECT_EQ("d", dst.displayMessage());
}

TEST(ReplyTest, CodeSetterGetter_RoundTrip)
{
    Reply r;
    r.code(ERR_NOT_FOUND);
    EXPECT_EQ(ERR_NOT_FOUND, r.code());
    r.code(ERR_PARAM);
    EXPECT_EQ(ERR_PARAM, r.code());
}

TEST(ReplyTest, MessageSetters_OverrideCtorValues)
{
    Reply r(ERR_FAIL, "old");
    r.displayMessage("new display");
    r.ttsMessage("new tts");
    EXPECT_EQ("new display", r.displayMessage());
    EXPECT_EQ("new tts", r.ttsMessage());
}

TEST(ReplyTest, UpdateCode_OnlyChangesCode)
{
    Reply r(ERR_SUCCESS, "d", "t", Reply::RT_POP_WIDGET, nullptr);
    r.update(ERR_CONFIG);
    EXPECT_EQ(ERR_CONFIG, r.code());
    EXPECT_EQ("d", r.displayMessage());
    EXPECT_EQ("t", r.ttsMessage());
    EXPECT_EQ(Reply::RT_POP_WIDGET, r.getReplyType());
}

TEST(ReplyTest, UpdateWithMessage_SetsCodeDisplayTtsAndType)
{
    Reply r;
    r.update(ERR_UNSUPPORT_INTENT, "msg", Reply::RT_STRING_DISPLAY);
    EXPECT_EQ(ERR_UNSUPPORT_INTENT, r.code());
    EXPECT_EQ("msg", r.displayMessage());
    EXPECT_EQ("msg", r.ttsMessage());
    EXPECT_EQ(Reply::RT_STRING_DISPLAY, r.getReplyType());
}

TEST(ReplyTest, UpdateWithSeparateMessages_KeepsDisplayTtsDistinct)
{
    Reply r;
    r.update(ERR_CLOUD_SERVICE, "display part", "tts part", Reply::RT_INNER_WIDGET);
    EXPECT_EQ(ERR_CLOUD_SERVICE, r.code());
    EXPECT_EQ("display part", r.displayMessage());
    EXPECT_EQ("tts part", r.ttsMessage());
    EXPECT_EQ(Reply::RT_INNER_WIDGET, r.getReplyType());
}

TEST(ReplyTest, OperatorInt_ReturnsCodeValue)
{
    Reply r;
    r.code(ERR_SUCCESS);
    EXPECT_EQ(ERR_SUCCESS, static_cast<int>(r));
    r.code(ERR_FAIL);
    EXPECT_EQ(ERR_FAIL, static_cast<int>(r));
}

TEST(ReplyTest, ValidityChecks_TrueWhenSet)
{
    Reply r(ERR_SUCCESS, "d", "t", Reply::RT_STRING_TTS, nullptr);
    EXPECT_TRUE(r.isCodeValid());
    EXPECT_TRUE(r.isDisplayMessageValid());
    EXPECT_TRUE(r.isSynthesisMessageValid());
}

TEST(ReplyTest, InvalidVariantBranches_ReturnDefaults)
{
    Reply r = makeInvalidReply();
    // code() 无效时回退 ERR_SUCCESS
    EXPECT_EQ(ERR_SUCCESS, r.code());
    // display/tts 无效时回退空串
    EXPECT_TRUE(r.displayMessage().isEmpty());
    EXPECT_TRUE(r.ttsMessage().isEmpty());
    EXPECT_FALSE(r.isCodeValid());
    EXPECT_FALSE(r.isDisplayMessageValid());
    EXPECT_FALSE(r.isSynthesisMessageValid());
    // operator int 对无效 QVariant 返回 0
    EXPECT_EQ(0, static_cast<int>(r));
}

TEST(ReplyTest, WidgetAndTypeSetters_RoundTrip)
{
    Reply r;
    QWidget w;
    r.setReplyWidget(&w);
    EXPECT_EQ(&w, r.getReplyWidget());
    r.setReplyType(Reply::RT_STRING_TTS);
    EXPECT_EQ(Reply::RT_STRING_TTS, r.getReplyType());
    r.setShouldEndSession(false);
    EXPECT_FALSE(r.getShouldEndSession());
    r.setShouldEndSession(true);
    EXPECT_TRUE(r.getShouldEndSession());
}

TEST(ReplyTest, REPLY_ONLY_TTS_Macro_BuildsTtsOnlyReply)
{
    Reply r;
    REPLY_ONLY_TTS(r, "tts content", "display content", true);
    EXPECT_EQ("tts content", r.ttsMessage());
    EXPECT_EQ("display content", r.displayMessage());
    EXPECT_EQ(0, r.code());
    EXPECT_TRUE(r.getShouldEndSession());
    EXPECT_EQ(Reply::RT_STRING_TTS | Reply::RT_STRING_DISPLAY, r.getReplyType());
}

TEST(ReplyTest, REPLY_WIDGET_TTS_Macro_AttachesWidget)
{
    Reply r;
    QWidget w;
    REPLY_WIDGET_TTS(r, &w, "tts content", "display content", true);
    EXPECT_EQ("tts content", r.ttsMessage());
    EXPECT_EQ("display content", r.displayMessage());
    EXPECT_EQ(&w, r.getReplyWidget());
    EXPECT_EQ(0, r.code());
    EXPECT_TRUE(r.getShouldEndSession());
    EXPECT_EQ(Reply::RT_INNER_WIDGET | Reply::RT_STRING_TTS | Reply::RT_STRING_DISPLAY,
              r.getReplyType());
}
