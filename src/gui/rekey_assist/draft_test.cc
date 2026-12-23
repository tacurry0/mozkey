// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/draft.h"

#include "gtest/gtest.h"

namespace mozc::gui::assist {
namespace {
TEST(DraftTest, ExplicitRequestVariants) {
  const auto options = Suggestions("request", "確認お願いします。");
  ASSERT_EQ(options.size(), 3);
  EXPECT_EQ(options.at(0), QStringLiteral("ご確認をお願いいたします。"));
  EXPECT_EQ(options.at(1),
            QStringLiteral("お手数ですが、ご確認いただけますと幸いです。"));
  EXPECT_EQ(options.at(2),
            QStringLiteral("ご確認のほど、よろしくお願いいたします。"));
  EXPECT_TRUE(Suggestions("request", "確認お願いします。追記あり").isEmpty());
  EXPECT_TRUE(Suggestions("request", "山田確認お願いします。").isEmpty());
}

TEST(DraftTest, ConservativeRefusal) {
  for (auto text :
       {"", "  ", "電話１２３", "abc123", "192.0.2.1",
        "https://example.invalid", "a@example.invalid", "C:\\Users", "$env",
        "powershell dir", "secret", "パスワード", "ＡＰＩキー", "<|im_start|>",
        "abcdefghijklmnoq", "ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰ", "end\x07"}) {
    EXPECT_FALSE(SafeSelection(text));
  }
  EXPECT_FALSE(SafeSelection(QString(1400, QChar(0x3042))));
  EXPECT_TRUE(SafeSelection(QStringLiteral("The meeting is tomorrow.")));
  EXPECT_TRUE(SafeSelection(QStringLiteral("明日、よろしくお願いします。")));
}

TEST(DraftTest, LocalNoChangeAndNoFabricatedModelTasks) {
  EXPECT_TRUE(Suggestions("fix", "ありがとうございます。").isEmpty());
  EXPECT_TRUE(Suggestions("ko", "ありがとうございます。").isEmpty());
  EXPECT_TRUE(Suggestions("continue", "ご相談があります。").isEmpty());
  EXPECT_TRUE(Suggestions("fix", "秘密鍵です。ありがとうござます").isEmpty());
  EXPECT_EQ(Suggestions("fix", "いつもありがとうござます。"),
            QStringList{QStringLiteral("いつもありがとうございます。")});
  EXPECT_EQ(Suggestions("compact", "まず最初に確認します。"),
            QStringList{QStringLiteral("最初に確認します。")});
}

TEST(DraftTest, MultilineExtractAndList) {
  const QString data =
      "会議があります。\n会場が変更になりました。確認をお願いします。";
  EXPECT_EQ(Suggestions("extract", data),
            QStringList{QStringLiteral(
                "会場が変更になりました。\n確認をお願いします。")});
  EXPECT_EQ(Suggestions("list", data),
            QStringList{QStringLiteral("・会議があります。\n・会場が変更になり"
                                       "ました。\n・確認をお願いします。")});
  EXPECT_TRUE(Suggestions("extract", "休みです。明日も休みです。").isEmpty());
}

TEST(DraftTest, ExplicitLineFormattingPreservesTechnicalValues) {
  const QString draft = QStringLiteral("FW 7.6.9\n192.0.2.1:443\nFW 7.6.9");
  EXPECT_FALSE(SafeSelection(draft));
  EXPECT_FALSE(SafeRuleSelection("proof", draft));
  EXPECT_TRUE(SafeRuleSelection("numbered", draft));
  EXPECT_TRUE(IsLocalRule("checklist"));
  EXPECT_FALSE(IsLocalRule("proof"));
  EXPECT_EQ(Suggestions("numbered", draft),
            QStringList{QStringLiteral("1. FW 7.6.9\n2. 192.0.2.1:443\n3. FW 7.6.9")});
  EXPECT_EQ(Suggestions("checklist", draft),
            QStringList{QStringLiteral("□ FW 7.6.9\n□ 192.0.2.1:443\n□ FW 7.6.9")});
  EXPECT_EQ(Suggestions("unique-lines", draft),
            QStringList{QStringLiteral("FW 7.6.9\n192.0.2.1:443")});
  EXPECT_EQ(Suggestions("tidy-lines", QStringLiteral("\n  接続確認  \n\n\nSW01\tGi1/0/1　\n")),
            QStringList{QStringLiteral("  接続確認\n\nSW01\tGi1/0/1")});
  EXPECT_TRUE(Suggestions("unique-lines", "FW 7.6.9\nFW 7.6.8").isEmpty());
  EXPECT_FALSE(SafeRuleSelection("tidy-lines", "パスワード：1234"));
  EXPECT_FALSE(SafeRuleSelection("numbered", QString(12001, QChar('a'))));
  EXPECT_FALSE(SafeRuleSelection("numbered", QStringLiteral("a\u202eb")));
}

TEST(DraftTest, RejectMalformedAndWrongScripts) {
  EXPECT_FALSE(SafePreview("ja", "Not Japanese."));
  EXPECT_FALSE(SafePreview("en", "会議 is tomorrow."));
  EXPECT_FALSE(SafePreview("ko", "明日の회의は午後三時からです。"));
  EXPECT_FALSE(SafePreview("tw", "日本語です。"));
  EXPECT_TRUE(SafePreview("ja", "明日です。"));
  EXPECT_TRUE(SafePreview("ko", "안녕하세요."));
  EXPECT_TRUE(SafePreview("tw", "臺灣華語"));
  EXPECT_FALSE(SafePreview("proof", "<think>private"));
  EXPECT_FALSE(SafePreview("proof", QStringLiteral("foo\u202ebar")));
  EXPECT_FALSE(SafePreview("proof", QStringLiteral("a\0b")));
}
}  // namespace
}  // namespace mozc::gui::assist
