// Licensed under the same terms as Mozc.
#include "engine/rekey_mixed_romaji.h"
#include "gtest/gtest.h"
namespace mozc::engine::rekey_mixed {
TEST(RekeyMixedRomajiTest, PhysicalReadingAndGrammar) {
  for(const auto& [reading,raw,expected]:std::array<std::array<View,3>,5>{{
    {"yろしく","yroshiku","よろしく"},
    {"あrがとうございます","argatougozaimasu","ありがとうございます"},
    {"かくにんしてくdさい","kakuninshitekudsai","確認してください"},
    {"ほうこkしました","houkoksimasita","報告しました"},
    {"かくにんしないでくdさい","kakuninshinaidekudsai","確認しないでください"},
  }}){
    auto found=Find(reading,raw);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->surface,expected);
  }
}
TEST(RekeyMixedRomajiTest, TwoConsonantPhysicalOnsets) {
  for(const auto& [reading,raw,surface,onset]:std::array<std::array<View,4>,3>{{
    {"かくにんshてください","kakuninnshtekudasai","確認してください","sh"},
    {"かくにんshないでください","kakuninnshnaidekudasai","確認しないでください","sh"},
    {"syつりょくします","sytsuryokushimasu","出力します","sy"},
  }}) {
    const auto repair=Find(reading,raw);
    ASSERT_TRUE(repair);
    EXPECT_EQ(repair->surface,surface);
    EXPECT_EQ(repair->literal,onset);
  }
  EXPECT_FALSE(Find("かくにんsてkください","kakuninste kkudasai"));
  EXPECT_FALSE(Find("かくにんshてください","kakuninnshitekudasai"));
  EXPECT_FALSE(Find("かくにんshて","kakuninnshte"));
  EXPECT_FALSE(Find("かくにんshてくださいx","kakuninnshtekudasaix"));
}
TEST(RekeyMixedRomajiTest, TwoSeparatedOmissionsRequireExactNativeRuns) {
  const auto r=Find("かくにんshてくdさい","kakuninnshtekudsai");
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"確認してください");
  ASSERT_EQ(r->onset_count,2);
  EXPECT_EQ(r->onsets[0],"sh");EXPECT_EQ(r->onsets[1],"d");
  EXPECT_TRUE(NativeOnsetsMatch("確認shてくdさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認shdてください",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認sてhくdさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認dてくshさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認shてくdさいx",*r));
  EXPECT_TRUE(NativeAsciiRunsEqual("かくにんshて","確認shて"));
  EXPECT_FALSE(NativeAsciiRunsEqual("かくにん","確認sh"));
  EXPECT_FALSE(NativeAsciiRunsEqual("shて","て"));
  EXPECT_FALSE(Find("かくにんshてくdさい","kakuninnshitekudsai"));
  EXPECT_FALSE(Find("かくにんshてくdさい","kakuninnshtekudasai"));
  EXPECT_FALSE(Find("yろsく","yrosku"));
}

TEST(RekeyMixedRomajiTest, SessionRawShapeAdmitsSettledDigraphAndTwoOnsets) {
  EXPECT_TRUE(EligibleRawReadingShape("yろしく"));
  EXPECT_TRUE(EligibleRawReadingShape("かくにんshてください"));
  EXPECT_TRUE(EligibleRawReadingShape("かくにんshてくdさい"));
  EXPECT_TRUE(EligibleRawReadingShape("せっていないようをかくにんshてくdさい"));
  EXPECT_FALSE(EligibleRawReadingShape("確認shてください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshてk"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんsh0てください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshてくdさiい"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshdてください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんしてくだい"));
}
TEST(RekeyMixedRomajiTest, MixedSuffixRequiresCleanParticleAndExactRawSplit) {
  const std::string prefix="せっていないようを";
  const std::string reading=prefix+"かくにんshてくdさい";
  const std::string raw="setteinaiyouwokakuninnshtekudsai";
  const auto result=FindSuffixAtBoundary(reading,raw,prefix.size());
  ASSERT_TRUE(result);
  EXPECT_EQ(result->surface,"確認してください");
  EXPECT_EQ(result->onset_count,2);
  EXPECT_FALSE(Find(reading,raw));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw,prefix.size()-3));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw,prefix.size()+1));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,"setteinaiyougakakuninnshtekudsai",prefix.size()));
  EXPECT_FALSE(FindSuffixAtBoundary("せっていないようがかくにんshてくdさい","setteinaiyougakakuninnshtekudsai",prefix.size()));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw+"0",prefix.size()));
}
TEST(RekeyMixedRomajiTest, NoGuessOnPartialOrProtectedReading) {
  EXPECT_FALSE(Find("yろしく","yoroshiku"));
  EXPECT_FALSE(Find("よろしk","yoroshik"));
  EXPECT_FALSE(Find("yろしく","yroshiku1"));
  EXPECT_FALSE(Find("yろしく","yroshikufunction"));
  EXPECT_FALSE(Find("かくにんしてくdさい","kakuninshitekudasai"));
  EXPECT_FALSE(Find("yろsく","yrosku"));
  EXPECT_FALSE(Find("かくにんしてくdさい","kakuninshitekutsai"));
  EXPECT_FALSE(Find("nろしく","nroshiku"));
}
}  // namespace mozc::engine::rekey_mixed
