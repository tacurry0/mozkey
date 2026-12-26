// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#include "renderer/win32/rekey_candidate_label.h"

#include "testing/gunit.h"

namespace mozc::renderer::win32 {
namespace {
TEST(RekeyCandidateLabel, KeepsLegacyLayoutAndScalesWithMonitorDpi) {
  EXPECT_EQ(RekeyExtraPadding(0, 96), 0);
  EXPECT_EQ(RekeyExtraPadding(0, 192), 0);
  EXPECT_EQ(RekeyExtraPadding(4, 96), 4);
  EXPECT_EQ(RekeyExtraPadding(4, 120), 5);
  EXPECT_EQ(RekeyExtraPadding(4, 144), 6);
  EXPECT_EQ(RekeyExtraPadding(4, 192), 8);
  EXPECT_EQ(RekeyExtraPadding(2, 120), 3);
  EXPECT_EQ(RekeyExtraPadding(999, 192), 12);
}

TEST(RekeyCandidateLabel, PreservesOrdinaryDescriptions) {
  EXPECT_EQ(RekeyCandidateLabel(""), "");
  EXPECT_EQ(RekeyCandidateLabel("人名"), "人名");
  EXPECT_EQ(RekeyCandidateLabel("絵文字 さくら"), "絵文字 さくら");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 読み補正 例外"), "Rekey 読み補正 例外");
}

TEST(RekeyCandidateLabel, DistinguishesTheSourceWithoutChangingShortcuts) {
  EXPECT_EQ(RekeyCandidateLabel("Zenz 学習"), "AI 学習");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 読み補正"), "読み補正");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 予測"), "文の予測");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 表現"), "表現提案");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 定型文"), "定型文");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 顔文字"), "顔文字");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 絵文字"), "絵文字");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 日付"), "日付");
  EXPECT_EQ(RekeyCandidateLabel("Rekey 計算・単位"), "計算・単位");
}
}  // namespace
}  // namespace mozc::renderer::win32
