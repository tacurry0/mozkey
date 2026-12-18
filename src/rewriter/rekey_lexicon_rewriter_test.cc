// Copyright 2026 Rekey contributors. See LICENSE.
#include "rewriter/rekey_lexicon_rewriter.h"

#include <cstdint>
#include <string>
#include <string_view>

#include "base/file/temp_dir.h"
#include "base/file_util.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "rewriter/rekey_lexicon.h"
#include "rewriter/rekey_lexicon_store.h"
#include "testing/gunit.h"
#include "testing/mozctest.h"

namespace mozc {
namespace {

constexpr char kReading[] = "あくてぃぶでぃれくとり";

class RekeyLexiconRewriterTest : public ::testing::Test {
 protected:
  ConversionRequest Request(std::string_view key = kReading) const {
    return ConversionRequestBuilder()
        .SetRequest(request_)
        .SetContext(context_)
        .SetConfig(config_)
        .SetRequestType(ConversionRequest::CONVERSION)
        .SetKey(key)
        .Build();
  }

  static Segment* Add(Segments& segments, const std::string& key) {
    Segment* part = segments.push_back_segment();
    part->set_key(key);
    for (int i = 0; i < 6; ++i) {
      auto* c = part->add_candidate();
      c->content_key = c->key = key;
      c->content_value = c->value = "標準候補" + std::to_string(i);
    }
    return part;
  }

  static void Select(Segments& segments, int index, uint64_t revert_id) {
    auto* part = segments.mutable_conversion_segment(0);
    part->move_candidate(index, 0);
    part->mutable_candidate(0)->attributes |= converter::Attribute::RERANKED;
    part->set_segment_type(Segment::FIXED_VALUE);
    segments.set_revert_id(revert_id);
  }

  TempDirectory dir_ = testing::MakeTempDirectoryOrDie();
  rekey::LexiconStore store_{dir_.path()};
  RekeyLexiconRewriter rewriter_{store_};
  commands::Request request_;
  commands::Context context_;
  config::Config config_;
};

TEST_F(RekeyLexiconRewriterTest, SecondaryOnlyExactMatchingAndLocalPreference) {
  for (int style : {0, 4}) {
    request_.set_rekey_app_style(style);
    Segments segments;
    auto* part = Add(segments, kReading);
    EXPECT_FALSE(rewriter_.Rewrite(Request("あくてぃぶ"), &segments));
    EXPECT_TRUE(rewriter_.Rewrite(Request(), &segments));
    ASSERT_EQ(part->candidates_size(), 7);
    EXPECT_EQ(part->candidate(0).value, "標準候補0");
    const auto& term = part->candidate(style == 4 ? 1 : 2);
    EXPECT_EQ(term.value, "Active Directory");
    EXPECT_EQ(term.description, "Rekey IT");
    EXPECT_TRUE(term.attributes & converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(term.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(rewriter_.Rewrite(Request(), &segments));
    EXPECT_EQ(part->candidates_size(), 7);
  }
}

TEST_F(RekeyLexiconRewriterTest, RespectsBoundariesAndExplicitUserChoices) {
  Segments segments;
  auto* head = Add(segments, "あくてぃぶ");
  auto* tail = Add(segments, "でぃれくとり");
  tail->mutable_candidate(0)->attributes |= converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(rewriter_.Rewrite(Request(), &segments));
  tail->mutable_candidate(0)->attributes = 0;
  segments.set_resized(true);
  EXPECT_FALSE(rewriter_.Rewrite(Request(), &segments));
  segments.set_resized(false);
  head->mutable_candidate(2)->attributes |= converter::Attribute::NO_MODIFICATION;
  ASSERT_TRUE(rewriter_.Rewrite(Request(), &segments));
  EXPECT_EQ(segments.conversion_segments_size(), 2);
  EXPECT_EQ(head->candidate(2).value, "標準候補2");
  EXPECT_EQ(head->candidate(3).value, "Active Directory");
  EXPECT_EQ(head->candidate(3).effective_converted_segment_count(), 2);
  EXPECT_EQ(tail->candidate(0).value, "標準候補0");
}

TEST_F(RekeyLexiconRewriterTest, NoRewritingOrLearningInProtectedRequests) {
  config_.set_learn_rekey_lexicon(true);
  Segments selected;
  Add(selected, kReading);
  ASSERT_TRUE(rewriter_.Rewrite(Request(), &selected));
  Select(selected, 2, 1);
  auto check = [&](const ConversionRequest& request) {
    Segments untouched;
    Add(untouched, kReading);
    EXPECT_FALSE(rewriter_.Rewrite(request, &untouched));
    rewriter_.Finish(request, selected);
    EXPECT_EQ(store_.Count({0, 1001}), 0);
  };
  context_.set_is_private_input(true);
  check(Request());
  context_.Clear();
  context_.set_input_field_type(commands::Context::PASSWORD);
  check(Request());
  context_.Clear();
  config_.set_incognito_mode(true);
  check(Request());
  config_.set_incognito_mode(false);
  request_.set_is_incognito_mode(true);
  check(Request());
  request_.Clear();
  config_.set_enable_rekey_lexicon(false);
  check(Request());
  config_.set_enable_rekey_lexicon(true);
  check(ConversionRequestBuilder().SetConfig(config_)
            .SetRequestType(ConversionRequest::PREDICTION).SetKey(kReading)
            .Build());
  for (auto mode : {config::Config::READ_ONLY, config::Config::NO_HISTORY}) {
    config_.set_history_learning_level(mode);
    rewriter_.Finish(Request(), selected);
    EXPECT_EQ(store_.Count({0, 1001}), 0);
  }
}

TEST_F(RekeyLexiconRewriterTest, OptInUndoDiscardPauseAndScope) {
  request_.set_rekey_app_scope(101);
  Segments selected;
  Add(selected, kReading);
  ASSERT_TRUE(rewriter_.Rewrite(Request(), &selected));
  Select(selected, 2, 100);
  rewriter_.Finish(Request(), selected);
  EXPECT_EQ(store_.Count({101, 1001}), 0);
  config_.set_learn_rekey_lexicon(true);
  rewriter_.Finish(Request(), selected);
  EXPECT_EQ(store_.Count({101, 1001}), 1);
  rewriter_.Revert(selected);
  EXPECT_EQ(store_.Count({101, 1001}), 0);
  for (int n = 0; n < 3; ++n) {
    selected.set_revert_id(101 + n);
    rewriter_.Finish(Request(), selected);
    rewriter_.DiscardRevert(selected);
    rewriter_.Revert(selected);
  }
  ASSERT_EQ(store_.Count({101, 1001}), 3);
  auto check_rank = [&](int index) {
    Segments untouched;
    auto* part = Add(untouched, kReading);
    ASSERT_TRUE(rewriter_.Rewrite(Request(), &untouched));
    EXPECT_EQ(part->candidate(index).value, "Active Directory");
    EXPECT_EQ(part->candidate(0).value, "標準候補0");
  };
  check_rank(1);
  request_.set_rekey_app_scope(102);
  check_rank(2);
  request_.set_rekey_app_scope(101);
  config_.set_history_learning_level(config::Config::READ_ONLY);
  check_rank(1);
  config_.set_history_learning_level(config::Config::NO_HISTORY);
  check_rank(2);
  config_.set_learn_rekey_lexicon(false);
  check_rank(2);
}

TEST_F(RekeyLexiconRewriterTest, ExcludesNamesAndAmbiguousReadingsRankLow) {
  config_.set_learn_rekey_lexicon(true);
  request_.set_rekey_app_style(4);
  Segments ambiguous;
  auto* part = Add(ambiguous, "なす");
  ASSERT_TRUE(rewriter_.Rewrite(Request("なす"), &ambiguous));
  EXPECT_EQ(part->candidate(5).value, "NAS");
  Segments names;
  auto* place = Add(names, "にいがたし");
  ASSERT_TRUE(rewriter_.Rewrite(Request("にいがたし"), &names));
  EXPECT_EQ(place->candidate(6).value, "新潟市");
  Select(names, 6, 99);
  rewriter_.Finish(Request("にいがたし"), names);
  EXPECT_EQ(store_.Count({0, 4009}), 0);
}

TEST_F(RekeyLexiconRewriterTest, SyncRestoreRejectStaleAndDelete) {
  const std::string empty = rekey::EncodeCounts({});
  ASSERT_EQ(store_.Snapshot(), empty);
  store_.Learn({0, 1001}, 1);
  auto backup = store_.Snapshot();
  ASSERT_TRUE(backup.has_value());
  EXPECT_EQ(backup->find(kReading), std::string::npos);
  EXPECT_EQ(backup->find("Active Directory"), std::string::npos);
  ASSERT_TRUE(rewriter_.Sync());
  rekey::LexiconStore reopened(dir_.path());
  EXPECT_EQ(reopened.Count({0, 1001}), 1);
  EXPECT_FALSE(store_.Replace(empty, empty));
  EXPECT_FALSE(store_.Replace(*backup, backup->substr(1)));
  EXPECT_EQ(store_.Snapshot(), backup);
  EXPECT_TRUE(store_.Replace(*backup, empty));
  EXPECT_TRUE(store_.Replace(empty, *backup));
  EXPECT_EQ(store_.Snapshot(), backup);
  rewriter_.Clear();
  EXPECT_EQ(store_.Snapshot(), empty);
  EXPECT_EQ(rekey::LexiconStore(dir_.path()).Snapshot(), empty);
}

TEST_F(RekeyLexiconRewriterTest, CorruptFilePreservedUntilExplicitClear) {
  const auto path = FileUtil::JoinPath(dir_.path(), "rekey_lexicon_v1.dat");
  ASSERT_TRUE(FileUtil::SetContents(path, "synthetic-invalid").ok());
  rekey::LexiconStore broken(dir_.path());
  EXPECT_FALSE(broken.Snapshot().has_value());
  broken.Learn({0, 1001}, 1);
  EXPECT_FALSE(broken.Sync());
  EXPECT_EQ(broken.Count({0, 1001}), 0);
  EXPECT_TRUE(FileUtil::FileExists(path).ok());
  ASSERT_TRUE(broken.Clear());
  EXPECT_FALSE(FileUtil::FileExists(path).ok());
}

}  // namespace
}  // namespace mozc
