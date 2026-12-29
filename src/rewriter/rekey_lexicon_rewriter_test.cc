// Copyright 2026 Rekey contributors. See LICENSE.
#include <array>
#include "rewriter/rekey_lexicon_rewriter.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "base/file/temp_dir.h"
#include "base/file_util.h"
#include "composer/composer.h"
#include "composer/table.h"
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

TEST_F(RekeyLexiconRewriterTest, InfrastructureCatalogUsesSecondaryExactCandidates) {
  config_.set_enable_rekey_lexicon(true);
  for(const auto& [reading,surface]:{std::pair{"あっぷろっかー","AppLocker"},
      {"すかいしーくらいあんとびゅー","SKYSEA Client View"},
      {"へんげわん","HENNGE One"},{"にゅーたにくすえーえいちぶい","Nutanix AHV"},
      {"すなっぷしょっとれぷりけーしょん","Snapshot Replication"},
      {"しのろじーどらいぶ","Synology Drive"},{"ふぉーてぃまねーじゃー","FortiManager"},
      {"まいくろそふとすとあ","Microsoft Store"},{"ろぼこぴー","Robocopy"}}){
    Segments rows;auto* part=Add(rows,reading);
    ASSERT_TRUE(rewriter_.Rewrite(Request(reading),&rows));
    ASSERT_EQ(part->candidates_size(),7);
    EXPECT_EQ(part->candidate(0).value,"標準候補0");
    EXPECT_EQ(part->candidate(2).value,surface);
    EXPECT_TRUE(part->candidate(2).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(part->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
    context_.set_is_private_input(true);Segments protected_rows;Add(protected_rows,reading);
    EXPECT_FALSE(rewriter_.Rewrite(Request(reading),&protected_rows));context_.Clear();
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


TEST_F(RekeyLexiconRewriterTest, EmbeddedITRetainsSentenceAndNativeParticle) {
  const std::string reading="きょうあくてぃぶでぃれくとりをかくにんします";
  Segments segments;
  auto* prefix=Add(segments,"きょう");
  auto* first=Add(segments,"あくてぃぶ");
  auto* last=Add(segments,"でぃれくとりを");
  auto* tail=Add(segments,"かくにんします");
  last->mutable_candidate(0)->value="ディレクトリを";
  last->mutable_candidate(0)->content_key="でぃれくとり";
  last->mutable_candidate(0)->content_value="ディレクトリ";
  ASSERT_TRUE(rewriter_.Rewrite(Request(reading),&segments));
  EXPECT_EQ(prefix->candidates_size(),6);
  EXPECT_EQ(tail->candidates_size(),6);
  EXPECT_EQ(last->candidates_size(),6);
  ASSERT_EQ(first->candidates_size(),7);
  EXPECT_EQ(first->candidate(0).value,"標準候補0");
  const auto& added=first->candidate(2);
  EXPECT_EQ(added.key,"あくてぃぶでぃれくとりを");
  EXPECT_EQ(added.value,"Active Directoryを");
  EXPECT_EQ(added.content_key,"あくてぃぶでぃれくとり");
  EXPECT_EQ(added.content_value,"Active Directory");
  EXPECT_EQ(added.effective_converted_segment_count(),2);
  EXPECT_TRUE(added.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(added.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(rewriter_.Rewrite(Request(reading),&segments));
  EXPECT_EQ(first->candidates_size(),7);
}

TEST_F(RekeyLexiconRewriterTest, StrongestTechnicalReadingTypoIsExplicitAndNative) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const std::string key="きょうふぉーてぃげとをかくにんします";
  auto setup=[&](Segments& segments,bool phonetic){
    Add(segments,"きょう")->mutable_candidate(0)->value="今日";
    auto* part=Add(segments,"ふぉーてぃげとを");
    auto* top=part->mutable_candidate(0);
    top->value=phonetic?"フォーティゲトを":"別の用語を";
    top->content_key="ふぉーてぃげと";
    top->content_value=phonetic?"フォーティゲト":"別の用語";
    Add(segments,"かくにんします")->mutable_candidate(0)->value="確認します";
    return part;
  };
  Segments weak;setup(weak,true);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(rewriter_.Rewrite(Request(key),&weak));
  config_.set_rekey_correction_level(4);
  Segments private_request;setup(private_request,true);
  context_.set_is_private_input(true);EXPECT_FALSE(rewriter_.Rewrite(Request(key),&private_request));context_.Clear();
  Segments semantic;setup(semantic,false);
  EXPECT_FALSE(rewriter_.Rewrite(Request(key),&semantic));
  Segments protected_choice;auto* pro=setup(protected_choice,true);
  pro->mutable_candidate(1)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(rewriter_.Rewrite(Request(key),&protected_choice));
  Segments personal;setup(personal,true);
  auto* rule=config_.add_rekey_typo_rules();rule->set_typed("ふぉーてぃげと");
  rule->set_corrected("ふぉーてぃげと");rule->set_surface("個人用");
  EXPECT_FALSE(rewriter_.Rewrite(Request(key),&personal));config_.clear_rekey_typo_rules();
  Segments segments;auto* part=setup(segments,true);
  ASSERT_TRUE(rewriter_.Rewrite(Request(key),&segments));
  EXPECT_EQ(segments.conversion_segment(0).candidate(0).value,"今日");
  EXPECT_EQ(part->candidate(0).value,"フォーティゲトを");
  const auto& fixed=part->candidate(2);
  EXPECT_EQ(fixed.value,"FortiGateを");
  EXPECT_EQ(fixed.key,"ふぉーてぃげとを");
  EXPECT_EQ(fixed.content_key,"ふぉーてぃげと");
  EXPECT_EQ(fixed.content_value,"FortiGate");
  EXPECT_EQ(fixed.description,"Rekey IT（読み補正）");
  EXPECT_TRUE(fixed.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_EQ(segments.conversion_segment(2).candidate(0).value,"確認します");
  EXPECT_FALSE(rewriter_.Rewrite(Request(key),&segments));
}

TEST_F(RekeyLexiconRewriterTest, KanaModifierTechnicalCorrectionsPreserveNativeContext) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  struct Case {const char* key;const char* native;};
  for(const auto& c:std::array<Case,3>{{
      {"ふぉーてぃけーと","フォーティケート"},
      {"ふおーてぃげーと","フオーティゲート"},
      {"ふぉーていげーと","フォーテイゲート"}}}){
    Segments segments;
    Add(segments,"きょう")->mutable_candidate(0)->value="今日";
    const std::string key=std::string(c.key)+"を";
    auto* part=Add(segments,key);
    auto* top=part->mutable_candidate(0);
    top->value=std::string(c.native)+"を";top->content_key=c.key;top->content_value=c.native;
    Add(segments,"かくにんします")->mutable_candidate(0)->value="確認します";
    const std::string all=std::string("きょう")+key+"かくにんします";
    ASSERT_TRUE(rewriter_.Rewrite(Request(all),&segments))<<c.key;
    EXPECT_EQ(part->candidate(0).value,std::string(c.native)+"を");
    const auto& fixed=part->candidate(2);
    EXPECT_EQ(fixed.value,"FortiGateを");
    EXPECT_EQ(fixed.content_key,c.key);
    EXPECT_EQ(fixed.content_value,"FortiGate");
    EXPECT_TRUE(fixed.attributes&converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_EQ(segments.conversion_segment(0).candidate(0).value,"今日");
    EXPECT_EQ(segments.conversion_segment(2).candidate(0).value,"確認します");
  }
}

TEST_F(RekeyLexiconRewriterTest, AttachedNativeParticleSingleSegmentAndProtection) {
  auto prepare=[&](Segments& segments) {
    auto* part=Add(segments,"ふぉーてぃげーとを");
    part->mutable_candidate(0)->value="フォーティゲートを";
    part->mutable_candidate(0)->content_key="ふぉーてぃげーと";
    part->mutable_candidate(0)->content_value="フォーティゲート";
    return part;
  };
  Segments safe;
  auto* part=prepare(safe);
  ASSERT_TRUE(rewriter_.Rewrite(Request("ふぉーてぃげーとを"),&safe));
  EXPECT_EQ(part->candidate(2).value,"FortiGateを");
  EXPECT_EQ(part->candidate(2).effective_converted_segment_count(),1);
  Segments protected_choice;
  auto* protected_part=prepare(protected_choice);
  protected_part->mutable_candidate(3)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(rewriter_.Rewrite(Request("ふぉーてぃげーとを"),&protected_choice));
  Segments private_request;
  prepare(private_request);
  context_.set_is_private_input(true);
  EXPECT_FALSE(rewriter_.Rewrite(Request("ふぉーてぃげーとを"),&private_request));
  context_.Clear();
  Segments wrong_suffix;
  auto* wrong=prepare(wrong_suffix);
  wrong->mutable_candidate(0)->content_value="フォーティゲートを";
  EXPECT_FALSE(rewriter_.Rewrite(Request("ふぉーてぃげーとを"),&wrong_suffix));
  Segments ambiguous;
  Add(ambiguous,"なす");
  Add(ambiguous,"をたべます");
  EXPECT_FALSE(rewriter_.Rewrite(Request("なすをたべます"),&ambiguous));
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

TEST_F(RekeyLexiconRewriterTest, RawTechnicalTokenIsSecondaryWholeSpan) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  const auto table = std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_, config_));
  for (const auto& [raw, want] : {std::pair{"snapshot", "snapshot"},
                                  std::pair{"fortigate", "FortiGate"},
                                  std::pair{"snapsho", ""},
                                  std::pair{"snapshotno", ""}}) {
    composer::Composer composer(table, request_, config_);
    for (char ch : std::string_view(raw)) {
      commands::KeyEvent key;
      key.set_key_code(ch);
      ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
    }
    ASSERT_EQ(composer.GetRawString(), raw);
    const ConversionRequest req = ConversionRequestBuilder()
        .SetComposer(composer).SetConfig(config_).SetContext(context_)
        .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION)
        .Build();
    const std::string key(req.key());
    ASSERT_GT(key.size(),3);
    // The real conversion query, split at its first UTF-8 character boundary.
    size_t split = 1;
    while (split < key.size() &&
           (static_cast<unsigned char>(key[split]) & 0xc0) == 0x80) ++split;
    Segments segments;
    auto* first = Add(segments,key.substr(0,split));
    Add(segments,key.substr(split));
    if (std::string_view(want).empty()) {
      EXPECT_FALSE(rewriter_.Rewrite(req,&segments));
      continue;
    }
    EXPECT_TRUE(rewriter_.Rewrite(req,&segments));
    EXPECT_EQ(first->candidate(0).value,"標準候補0");
    EXPECT_EQ(first->candidate(1).value,want);
    EXPECT_EQ(first->candidate(1).effective_converted_segment_count(),2);
    EXPECT_EQ(first->candidate(1).description,"Rekey 英字復元");
    EXPECT_TRUE(first->candidate(1).attributes & converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(first->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(rewriter_.Rewrite(req,&segments));
  }
  composer::Composer composer(table,request_,config_);
  for (char ch : std::string_view("snapshot")) {
    commands::KeyEvent key; key.set_key_code(ch);
    ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
  }
  const auto check_block = [&] {
    auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
        .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
    Segments rows; Add(rows,std::string(req.key()));
    EXPECT_FALSE(rewriter_.Rewrite(req,&rows));
  };
  config_.set_enable_english_input_exceptions(false);check_block();
  config_.set_enable_english_input_exceptions(true);
  context_.set_is_private_input(true);check_block();
  context_.Clear();
  auto* entry=config_.add_english_input_exceptions();
  entry->set_input("snapshot");entry->set_preferred("SNAPSHOT");entry->set_enabled(false);
  check_block();  // Even disabled custom entries have precedence.
}

TEST_F(RekeyLexiconRewriterTest, RawStructuredTechnicalTokenIsSecondary) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_rekey_correction_level(4);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  for(const auto& [raw,want]:{std::pair{"kb5143579","KB5143579"},
    {"ipv6","IPv6"},{"sha256","SHA256"},{"192.0.2.8","192.0.2.8"},
    {"v7.6.9","v7.6.9"},{"11.39tb","11.39tb"},
    {"001.60gib","001.60gib"},{"250mbps","250mbps"},{"1.5mb/s","1.5mb/s"},{"0x80070005","0x80070005"},
    {"01234567-89ab-cdef-0123-456789abcdef","01234567-89ab-cdef-0123-456789abcdef"},
    {"s-1-5-21-1000-2000-3000-500","s-1-5-21-1000-2000-3000-500"},
    {"2026-12-29t23:35:01z","2026-12-29t23:35:01z"},
    {"192.0.2.8:0443","192.0.2.8:0443"},
    {"[2001:db8::1]:443","[2001:db8::1]:443"},
    {"[::1]:8080","[::1]:8080"},{"tcp/445-449","tcp/445-449"},
    {"53/udp","53/udp"},{"udp/53","udp/53"},
    {R"(C:\Windows\System32)",R"(C:\Windows\System32)"},
    {R"(\\server.example\share\File_001.txt)",R"(\\server.example\share\File_001.txt)"},
    {R"(HKLM\SOFTWARE\Vendor)",R"(HKLM\SOFTWARE\Vendor)"},
    {R"(\\192.0.2.8\C$\Logs)",R"(\\192.0.2.8\C$\Logs)"},
    {"2024-02-29t12:34:56.001+09:00","2024-02-29t12:34:56.001+09:00"}}){
    composer::Composer composer(table,request_,config_);
    for(char ch:std::string_view(raw)){commands::KeyEvent ke;ke.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(ke));}
    ASSERT_EQ(composer.GetRawString(),raw);
    auto run=[&](Segments* segs){
      auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
        .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
      return rewriter_.Rewrite(req,segs);
    };
    const std::string reading=composer.GetQueryForConversion();
    Segments segs;auto* first=Add(segs,reading);
    config_.set_rekey_correction_level(3);EXPECT_FALSE(run(&segs));
    config_.set_rekey_correction_level(4);
    context_.set_is_private_input(true);EXPECT_FALSE(run(&segs));context_.set_is_private_input(false);
    auto* user=config_.add_english_input_exceptions();user->set_input(raw);user->set_preferred(want);user->set_enabled(false);
    EXPECT_FALSE(run(&segs));config_.clear_english_input_exceptions();
    first->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
    EXPECT_FALSE(run(&segs));first->mutable_candidate(0)->attributes=0;
    ASSERT_TRUE(run(&segs))<<raw;
    EXPECT_EQ(first->candidate(0).value,"標準候補0");
    EXPECT_EQ(first->candidate(1).value,want);
    EXPECT_EQ(first->candidate(1).description,"Rekey 技術表記");
    EXPECT_EQ(first->candidate(1).key,reading);
    EXPECT_TRUE(first->candidate(1).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(first->candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(first->candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_FALSE(run(&segs));
  }
}

TEST_F(RekeyLexiconRewriterTest, StructuredTechnicalClauseRetainsEveryTypedDigit) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  for(const auto& [raw,want]:{std::pair{"kb5143579","KB5143579"},
       {"ipv6","IPv6"},{"sha256","SHA256"},{"192.0.2.8","192.0.2.8"},
       {"v7.6.9","v7.6.9"},{"11.39tb","11.39tb"},
       {"001.60gib","001.60gib"},{"2.50gb","2.50gb"},{"0x80070005","0x80070005"},
       {"01234567-89ab-cdef-0123-456789abcdef","01234567-89ab-cdef-0123-456789abcdef"},
       {"s-1-5-21-1000-2000-3000-500","s-1-5-21-1000-2000-3000-500"},
    // A terminal z is exercised in the real fused Roman-composer test below.
    {"192.0.2.8:443","192.0.2.8:443"},
    {"[2001:db8::1]:443","[2001:db8::1]:443"},{"tcp/445-449","tcp/445-449"},
    {"2024-02-29t12:34:56.001+09:00","2024-02-29t12:34:56.001+09:00"}}){
    composer::Composer composer(table,request_,config_);
    for(char ch:std::string_view(raw)){
      commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
    }
    const std::string term=composer.GetQueryForConversion();
    const size_t length=composer.GetLength();
    for(char ch:std::string("wokakuninnsimasu")){
      commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
    }
    ASSERT_EQ(composer.GetQueryForConversion(),term+"をかくにんします");
    ASSERT_EQ(composer.GetRawSubString(0,length),raw);
    ASSERT_EQ(composer.GetRawSubString(length,1),"wo");
    for(bool attached:{false,true}){
      Segments segs;
      auto* first=Add(segs,term+(attached?"を":""));
      auto* native=first->mutable_candidate(0);
      native->value=term+(attached?"を":"");
      native->content_key=native->content_value=term;
      native->attributes|=converter::Attribute::NUMBER;
      if(!attached)Add(segs,"を")->mutable_candidate(0)->value="を";
      auto* tail=Add(segs,"かくにんします");
      tail->mutable_candidate(0)->value="確認します";
      auto run=[&](){
        auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
          .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
        return rewriter_.Rewrite(req,&segs);
      };
      config_.set_rekey_correction_level(3);EXPECT_FALSE(run());
      config_.set_rekey_correction_level(4);
      context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
      auto* entry=config_.add_english_input_exceptions();
      entry->set_input(raw);entry->set_preferred(want);entry->set_enabled(false);
      EXPECT_FALSE(run());config_.clear_english_input_exceptions();
      first->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
      EXPECT_FALSE(run());first->mutable_candidate(1)->attributes=0;
      // Composer conversion queries normalize ASCII numerals and separators.
      // A technical candidate must not duplicate an already-correct native
      // surface (e.g. 192.0.2.8). Exercise that case, then use a legitimate
      // width-variant native surface to require the exact raw restoration.
      std::string native_surface=term;
      if(term==want){
        EXPECT_FALSE(run())<<raw<<" already canonical, attached="<<attached;
        const size_t digit=term.find_first_of("0123456789");
        ASSERT_NE(digit,std::string::npos);
        const std::array<std::string_view,10> wide={
          "０","１","２","３","４","５","６","７","８","９"};
        native_surface.replace(digit,1,wide[term[digit]-'0']);
        native->value=native_surface+(attached?"を":"");
        native->content_value=native_surface;
        config_.set_rekey_correction_level(3);EXPECT_FALSE(run());
        config_.set_rekey_correction_level(4);
        context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
        auto* held=config_.add_english_input_exceptions();
        held->set_input(raw);held->set_preferred(want);held->set_enabled(false);
        EXPECT_FALSE(run());config_.clear_english_input_exceptions();
        first->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
        EXPECT_FALSE(run());first->mutable_candidate(1)->attributes=0;
      }
      SCOPED_TRACE(::testing::Message()<<"raw="<<raw<<" query="<<term
                   <<" native="<<native_surface<<" attached="<<attached);
      ASSERT_TRUE(run());
      EXPECT_EQ(first->candidate(0).value,native_surface+(attached?"を":""));
      EXPECT_EQ(first->candidate(2).value,std::string(want)+(attached?"を":""));
      EXPECT_EQ(first->candidate(2).content_value,want);
      EXPECT_EQ(first->candidate(2).description,"Rekey 技術表記（文中）");
      EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(first->candidate(2).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_EQ(tail->candidate(0).value,"確認します");
      EXPECT_FALSE(run());
    }
  }
}

TEST_F(RekeyLexiconRewriterTest, FusedTimestampObjectRetainsAllPhysicalDigits) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  for(const std::string raw:{"2026-12-29t23:35:01z","2024-02-29t12:34:56.001z"}){
    composer::Composer composer(table,request_,config_);
    for(char ch:raw+"wo"){
      commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
    }
    const std::string observed=composer.GetQueryForConversion();
    ASSERT_TRUE(observed.ends_with("ずぉ"));
    const size_t chars=composer.GetLength();
    for(char ch:std::string("kakuninnsimasu")){
      commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
    }
    ASSERT_EQ(composer.GetQueryForConversion(),observed+"かくにんします");
    ASSERT_EQ(composer.GetRawString(),raw+"wokakuninnsimasu");
    ASSERT_EQ(composer.GetRawSubString(0,chars),raw+"wo");
    ASSERT_GT(chars,2);
    ASSERT_EQ(composer.GetRawSubString(0,chars-2),raw.substr(0,raw.size()-1));
    ASSERT_EQ(composer.GetRawSubString(chars-2,2),"zwo");
    for(bool split:{false,true}){
      Segments segs;
      const std::string prefix=split?observed.substr(0,observed.size()-std::string("ずぉ").size()):observed;
      auto* first=Add(segs,prefix);
      first->mutable_candidate(0)->value=first->mutable_candidate(0)->content_value=prefix;
      first->mutable_candidate(0)->attributes|=converter::Attribute::NUMBER;
      if(split){auto* ending=Add(segs,"ずぉ")->mutable_candidate(0);ending->value=ending->content_value="ずぉ";}
      auto* action=Add(segs,"かくにん");action->mutable_candidate(0)->value="確認";
      auto* end=Add(segs,"します");end->mutable_candidate(0)->value="します";
      auto run=[&](){
        auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
           .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
        return rewriter_.Rewrite(req,&segs);
      };
      config_.set_rekey_correction_level(3);EXPECT_FALSE(run());
      config_.set_rekey_correction_level(4);
      context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
      auto* entry=config_.add_english_input_exceptions();entry->set_input(raw);entry->set_preferred(raw);entry->set_enabled(false);
      EXPECT_FALSE(run());config_.clear_english_input_exceptions();
      first->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
      EXPECT_FALSE(run());first->mutable_candidate(1)->attributes=0;
      action->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
      EXPECT_FALSE(run());action->mutable_candidate(1)->attributes=0;
      action->mutable_candidate(0)->value="かくにん";EXPECT_FALSE(run());
      action->mutable_candidate(0)->value="確認";
      SCOPED_TRACE(::testing::Message()<<raw<<" split="<<split);
      ASSERT_TRUE(run());
      EXPECT_EQ(first->candidate(0).value,prefix);
      EXPECT_EQ(first->candidate(2).value,raw+"を");
      EXPECT_EQ(first->candidate(2).key,observed);
      EXPECT_EQ(first->candidate(2).content_key,observed);
      EXPECT_EQ(first->candidate(2).content_value,raw+"を");
      EXPECT_EQ(first->candidate(2).effective_converted_segment_count(),split?2:1);
      EXPECT_EQ(first->candidate(2).description,"Rekey 技術表記（文中）");
      EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(first->candidate(2).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_EQ(action->candidate(0).value,"確認");EXPECT_EQ(end->candidate(0).value,"します");
      EXPECT_FALSE(run());
    }
  }
}

TEST_F(RekeyLexiconRewriterTest, MixedStructuredListKeepsExistingTechnicalCandidates) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_punctuation_method(config::Config::TOUTEN_KUTEN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  composer::Composer composer(table,request_,config_);
  std::vector<std::string> readings;
  // All segment strings come from the actual default Roman composer;
  // never reconstruct raw token digits from the native candidate.
  for(std::string_view raw:{"fortigate","to","kb5143579",",","cve-2026-1001","wo","kakuninnsimasu"}){
    const std::string before=composer.GetQueryForConversion();
    for(char ch:raw){commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));}
    const std::string after=composer.GetQueryForConversion();
    ASSERT_TRUE(after.starts_with(before))<<raw;
    readings.push_back(after.substr(before.size()));
  }
  ASSERT_EQ(readings[1],"と");
  // The real composer may normalize a numeric-list comma to ASCII;
  // this must be treated as a witnessed separator, never rewritten.
  ASSERT_TRUE(readings[3]==","||readings[3]=="、"||readings[3]=="，");
  ASSERT_EQ(readings[5],"を");
  ASSERT_EQ(composer.GetRawString(),"fortigatetokb5143579,cve-2026-1001wokakuninnsimasu");
  Segments segs;
  for(size_t i=0;i<readings.size();++i){
    auto* c=Add(segs,readings[i])->mutable_candidate(0);
    c->value=readings[i];c->content_value=readings[i];
    if(i==2||i==4)c->attributes|=converter::Attribute::NUMBER;
  }
  auto run=[&](){
    auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
      .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
    return rewriter_.Rewrite(req,&segs);
  };
  context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
  ASSERT_TRUE(run());
  for(const auto& [index,want]:{std::pair{0,"FortiGate"},{2,"KB5143579"},{4,"CVE-2026-1001"}}){
    const auto& part=segs.conversion_segment(index);
    EXPECT_EQ(part.candidate(0).value,readings[index]);
    if(readings[index]==want){
      size_t copies=0;for(const auto& c:part.candidates())if(c->value==want)++copies;
      EXPECT_EQ(copies,1);continue;
    }
    ASSERT_GE(part.candidates_size(),3);
    EXPECT_EQ(part.candidate(2).value,want);
    EXPECT_TRUE(part.candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(part.candidate(2).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_EQ(part.candidate(2).effective_converted_segment_count(),1);
    if(index!=0)EXPECT_EQ(part.candidate(2).description,"Rekey 技術表記（文中）");
  }
  EXPECT_EQ(segs.conversion_segment(3).candidate(0).value,readings[3]);
  EXPECT_EQ(segs.conversion_segment(5).candidate(0).value,"を");
  EXPECT_FALSE(run());
}

TEST_F(RekeyLexiconRewriterTest, PhysicalEmbeddedTechnicalTokenKeepsJapaneseParticle) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  for(const std::string raw:{"fortigate","fortigtae","fortifate"}){
    composer::Composer composer(table,request_,config_);
    for(char ch:raw){commands::KeyEvent key;key.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));}
    const std::string term_key=composer.GetQueryForConversion();
    const size_t term_chars=composer.GetLength();
    for(char ch:std::string("wokakuninnsimasu")){
      commands::KeyEvent key;key.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
    }
    auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_).SetContext(context_)
        .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
    const std::string full(req.key());
    ASSERT_EQ(full,term_key+"をかくにんします");
    ASSERT_EQ(composer.GetRawSubString(0,term_chars),raw);
    ASSERT_EQ(composer.GetRawSubString(term_chars,1),"wo");
    for(bool attached:{false,true}){
      Segments segments;
      auto* first=Add(segments,term_key+(attached?"を":""));
      auto* top=first->mutable_candidate(0);
      top->value=term_key+(attached?"を":"");
      top->content_key=top->content_value=term_key;
      if(!attached)Add(segments,"を")->mutable_candidate(0)->value="を";
      auto* tail=Add(segments,"かくにんします");tail->mutable_candidate(0)->value="確認します";
      if(raw!="fortigate"){
        config_.set_rekey_correction_level(3);
        auto weak=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_).SetContext(context_)
            .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
        EXPECT_FALSE(rewriter_.Rewrite(weak,&segments));config_.set_rekey_correction_level(4);
      }
      ASSERT_TRUE(rewriter_.Rewrite(req,&segments));
      EXPECT_EQ(first->candidate(0).value,term_key+(attached?"を":""));
      EXPECT_EQ(first->candidate(2).value,attached?"FortiGateを":"FortiGate");
      EXPECT_EQ(first->candidate(2).content_value,"FortiGate");
      EXPECT_EQ(first->candidate(2).effective_converted_segment_count(),1);
      EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(tail->candidate(0).value,"確認します");
    }
  }
}

TEST_F(RekeyLexiconRewriterTest, CompactPhysicalTechnicalCompoundExplicitOnly) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  for(const auto& [raw,want]:std::vector<std::pair<std::string,std::string>>{
      {"activedirectory","Active Directory"},{"windowsupdate","Windows Update"},
      {"hyperbackup","Hyper Backup"},{"snapshotreplication","Snapshot Replication"},
      {"microsoftstore","Microsoft Store"},{"skyseaclientview","SKYSEA Client View"}}){
    composer::Composer composer(table,request_,config_);
    for(char ch:raw){commands::KeyEvent key;key.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));}
    ASSERT_EQ(composer.GetRawString(),raw);
    const std::string reading(composer.GetQueryForConversion());
    auto check=[&](bool expected){
      auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_).SetContext(context_)
          .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
      Segments segments;auto* first=Add(segments,reading);
      const auto original=first->candidate(0).value;
      rewriter_.Rewrite(req,&segments);
      const converter::Candidate* found=nullptr;
      for(const auto& c:first->candidates())if(c->value==want)found=c;
      EXPECT_EQ(found!=nullptr,expected)<<raw;
      EXPECT_EQ(first->candidate(0).value,original);
      if(found){EXPECT_EQ(found->key,reading);EXPECT_TRUE(found->ranking_constraints&converter::RankingConstraint::NO_TOP);EXPECT_TRUE(found->attributes&converter::Attribute::NO_LEARNING);}
    };
    check(true);
    config_.set_rekey_correction_level(3);check(false);config_.set_rekey_correction_level(4);
    context_.set_is_private_input(true);check(false);context_.Clear();
    auto* entry=config_.add_english_input_exceptions();entry->set_input("reservedword");entry->set_preferred(want);entry->set_enabled(false);
    check(false);config_.clear_english_input_exceptions();
  }
}
TEST_F(RekeyLexiconRewriterTest, CompactPhysicalCompoundRetainsActualJapaneseParticle) {
  config_.set_enable_rekey_lexicon(true);config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);config_.set_use_spelling_correction(true);config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  composer::Composer composer(table,request_,config_);
  for(char ch:std::string("microsoftstore")){commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));}
  const std::string term=composer.GetQueryForConversion();const size_t chars=composer.GetLength();
  for(char ch:std::string("wokakuninnsimasu")){commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));}
  ASSERT_EQ(composer.GetQueryForConversion(),term+"をかくにんします");ASSERT_EQ(composer.GetRawSubString(0,chars),"microsoftstore");
  for(bool attached:{false,true}){
    auto check=[&](bool expected){
      Segments seg;auto* part=Add(seg,term+(attached?"を":""));auto* top=part->mutable_candidate(0);
      top->value=term+(attached?"を":"");top->content_key=top->content_value=term;
      if(!attached)Add(seg,"を")->mutable_candidate(0)->value="を";
      auto* action=Add(seg,"かくにんします");action->mutable_candidate(0)->value="確認します";
      auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_).SetContext(context_)
          .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
      rewriter_.Rewrite(req,&seg);
      const std::string want=attached?"Microsoft Storeを":"Microsoft Store";
      const converter::Candidate* found=nullptr;
      for(const auto& c:part->candidates())if(c->value==want)found=c;
      EXPECT_EQ(found!=nullptr,expected)<<attached;
      EXPECT_EQ(part->candidate(0).value,term+(attached?"を":""));EXPECT_EQ(action->candidate(0).value,"確認します");
      if(found){EXPECT_EQ(found->content_value,"Microsoft Store");EXPECT_EQ(found->effective_converted_segment_count(),1);EXPECT_TRUE(found->ranking_constraints&converter::RankingConstraint::NO_TOP);EXPECT_TRUE(found->attributes&converter::Attribute::NO_LEARNING);}
    };
    check(true);config_.set_rekey_correction_level(3);check(false);config_.set_rekey_correction_level(4);
    auto* entry=config_.add_english_input_exceptions();entry->set_input("otherword");entry->set_preferred("Microsoft Store");entry->set_enabled(false);
    check(false);config_.clear_english_input_exceptions();
  }
}

TEST_F(RekeyLexiconRewriterTest, FusedPhysicalObjectMarkerOnlyWithCompletedNativePredicate) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  composer::Composer composer(table,request_,config_);
  for(char ch:std::string("snapshotwo")){
    commands::KeyEvent key;key.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
  }
  const std::string term_key(composer.GetQueryForConversion());
  ASSERT_TRUE(term_key.ends_with("とぉ"));
  const size_t term_chars=composer.GetLength();
  for(char ch:std::string("kakuninnsimasu")){
    commands::KeyEvent key;key.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
  }
  ASSERT_EQ(composer.GetQueryForConversion(),term_key+"かくにんします");
  ASSERT_EQ(composer.GetRawSubString(0,term_chars),"snapshotwo");
  auto check=[&](bool expected,bool protected_predicate=false){
    Segments seg;
    auto* first=Add(seg,term_key);first->mutable_candidate(0)->value=term_key;
    auto* action=Add(seg,"かくにん");action->mutable_candidate(0)->value="確認";
    auto* end=Add(seg,"します");end->mutable_candidate(0)->value="します";
    if(protected_predicate)action->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
    auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_).SetContext(context_)
        .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
    EXPECT_EQ(rewriter_.Rewrite(req,&seg),expected);
    EXPECT_EQ(first->candidate(0).value,term_key);
    EXPECT_EQ(action->candidate(0).value,"確認");
    if(expected){
      EXPECT_EQ(first->candidate(2).value,"snapshotを");
      EXPECT_EQ(first->candidate(2).key,term_key);
      EXPECT_EQ(first->candidate(2).content_key,term_key);
      EXPECT_EQ(first->candidate(2).content_value,"snapshotを");
      EXPECT_EQ(first->candidate(2).effective_converted_segment_count(),1);
      EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(first->candidate(2).attributes&converter::Attribute::NO_LEARNING);
    }
  };
  check(true);check(false,true);
  config_.set_rekey_correction_level(3);check(false);
  config_.set_rekey_correction_level(4);
  context_.set_is_private_input(true);check(false);context_.Clear();
  auto* user=config_.add_english_input_exceptions();
  user->set_input("snapshot");user->set_preferred("Snapshot");user->set_enabled(false);
  check(false);
}

TEST_F(RekeyLexiconRewriterTest, CandidateOnlyRegisteredEnglishKeepsExactJapaneseParticle) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_rekey_correction_level(3);
  config_.set_rekey_custom_english_typo_candidates(false);
  auto* entry=config_.add_english_input_exceptions();
  entry->set_input("labroutera");entry->set_preferred("LabRouterA");
  entry->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
  entry->set_enabled(true);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  composer::Composer composer(table,request_,config_);
  for(char ch:std::string("labroutera")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  const std::string term=composer.GetQueryForConversion();
  const size_t length=composer.GetLength();
  for(char ch:std::string("wokakuninnsimasu")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  ASSERT_EQ(composer.GetQueryForConversion(),term+"をかくにんします");
  ASSERT_EQ(composer.GetRawSubString(0,length),"labroutera");
  ASSERT_EQ(composer.GetRawSubString(length,1),"wo");
  for(bool attached:{false,true}){
    Segments segments;
    auto* first=Add(segments,term+(attached?"を":""));
    auto* native=first->mutable_candidate(0);
    native->value=term+(attached?"を":"");
    native->content_key=native->content_value=term;
    if(!attached)Add(segments,"を")->mutable_candidate(0)->value="を";
    auto* tail=Add(segments,"かくにんします");tail->mutable_candidate(0)->value="確認します";
    const auto run=[&](){
      const auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
        .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
      return rewriter_.Rewrite(req,&segments);
    };
    context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
    config_.mutable_english_input_exceptions(0)->set_enabled(false);EXPECT_FALSE(run());
    config_.mutable_english_input_exceptions(0)->set_enabled(true);
    config_.mutable_english_input_exceptions(0)->set_behavior(config::Config::EnglishInputException::AUTO_ASCII);
    EXPECT_FALSE(run());
    config_.mutable_english_input_exceptions(0)->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
    auto* alias=config_.add_english_input_exceptions();
    alias->set_input("unrelatedalias");alias->set_preferred("LabRouterA");
    alias->set_enabled(true);alias->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
    EXPECT_FALSE(run());config_.mutable_english_input_exceptions()->RemoveLast();
    first->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
    EXPECT_FALSE(run());first->mutable_candidate(1)->attributes=0;
    ASSERT_TRUE(run())<<term<<" attached="<<attached;
    EXPECT_EQ(first->candidate(0).value,term+(attached?"を":""));
    EXPECT_EQ(first->candidate(2).value,attached?"LabRouterAを":"LabRouterA");
    EXPECT_EQ(first->candidate(2).content_value,"LabRouterA");
    EXPECT_EQ(first->candidate(2).description,"Rekey 英字表記（個人・文中）");
    EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(first->candidate(2).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_EQ(tail->candidate(0).value,"確認します");
    EXPECT_FALSE(run());
  }
  // An explicitly registered technical surface is exact only. The
  // same physical term/particle is preserved, including the chosen ID.
  config_.mutable_english_input_exceptions(0)->set_preferred("LAB-0017");
  Segments notation;
  auto* first=Add(notation,term+"を");
  first->mutable_candidate(0)->value=term+"を";
  first->mutable_candidate(0)->content_key=term;
  first->mutable_candidate(0)->content_value=term;
  auto* tail=Add(notation,"かくにんします");tail->mutable_candidate(0)->value="確認します";
  const auto run_notation=[&](){
    const auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
        .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
    return rewriter_.Rewrite(req,&notation);
  };
  config_.mutable_english_input_exceptions(0)->set_preferred("https://x.invalid");
  EXPECT_FALSE(run_notation());
  config_.mutable_english_input_exceptions(0)->set_preferred("LAB-0017");
  ASSERT_TRUE(run_notation());
  EXPECT_EQ(first->candidate(0).value,term+"を");
  EXPECT_EQ(first->candidate(2).value,"LAB-0017を");
  EXPECT_EQ(first->candidate(2).content_value,"LAB-0017");
  EXPECT_EQ(tail->candidate(0).value,"確認します");
  EXPECT_FALSE(run_notation());
}

TEST_F(RekeyLexiconRewriterTest, UserOwnedEnglishTypoInJapaneseClauseUsesExactOwner) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  config_.set_use_spelling_correction(true);
  config_.set_rekey_correction_level(4);
  auto* entry=config_.add_english_input_exceptions();
  entry->set_input("labroutera");entry->set_preferred("LabRouterA");
  entry->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
  entry->set_enabled(true);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  composer::Composer composer(table,request_,config_);
  for(char ch:std::string("labrotuera")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  const std::string term=composer.GetQueryForConversion();
  const size_t length=composer.GetLength();
  for(char ch:std::string("wokakuninnsimasu")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  ASSERT_EQ(composer.GetQueryForConversion(),term+"をかくにんします");
  ASSERT_EQ(composer.GetRawSubString(0,length),"labrotuera");
  ASSERT_EQ(composer.GetRawSubString(length,1),"wo");
  for(bool attached:{false,true}){
    Segments segments;
    auto* first=Add(segments,term+(attached?"を":""));
    auto* native=first->mutable_candidate(0);
    native->value=term+(attached?"を":"");
    native->content_key=native->content_value=term;
    if(!attached)Add(segments,"を")->mutable_candidate(0)->value="を";
    auto* tail=Add(segments,"かくにんします");tail->mutable_candidate(0)->value="確認します";
    const auto run=[&](){
      const auto req=ConversionRequestBuilder().SetComposer(composer).SetConfig(config_)
        .SetContext(context_).SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION).Build();
      return rewriter_.Rewrite(req,&segments);
    };
    config_.set_rekey_custom_english_typo_candidates(false);EXPECT_FALSE(run());
    config_.set_rekey_custom_english_typo_candidates(true);
    config_.set_rekey_correction_level(3);EXPECT_FALSE(run());
    config_.set_rekey_correction_level(4);
    context_.set_is_private_input(true);EXPECT_FALSE(run());context_.Clear();
    config_.mutable_english_input_exceptions(0)->set_enabled(false);EXPECT_FALSE(run());
    config_.mutable_english_input_exceptions(0)->set_enabled(true);
    auto* alias=config_.add_english_input_exceptions();
    alias->set_input("unrelatedalias");alias->set_preferred("LabRouterA");
    alias->set_enabled(true);alias->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
    EXPECT_FALSE(run());config_.mutable_english_input_exceptions()->RemoveLast();
    first->mutable_candidate(1)->attributes|=converter::Attribute::NO_MODIFICATION;
    EXPECT_FALSE(run());first->mutable_candidate(1)->attributes=0;
    ASSERT_TRUE(run())<<term<<" attached="<<attached;
    EXPECT_EQ(first->candidate(0).value,term+(attached?"を":""));
    EXPECT_EQ(first->candidate(2).value,attached?"LabRouterAを":"LabRouterA");
    EXPECT_EQ(first->candidate(2).content_value,"LabRouterA");
    EXPECT_EQ(first->candidate(2).description,"Rekey 英字補正（個人・文中）");
    EXPECT_TRUE(first->candidate(2).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(first->candidate(2).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_EQ(tail->candidate(0).value,"確認します");
    EXPECT_FALSE(run());
  }
}

TEST_F(RekeyLexiconRewriterTest, UserOwnedEnglishTypoRequiresExplicitOptIn) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  auto* entry=config_.add_english_input_exceptions();
  entry->set_input("labrouter");
  entry->set_preferred("LabRouter");
  entry->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_,config_));
  const auto check=[&](std::string_view raw,std::string_view expected){
    composer::Composer composer(table,request_,config_);
    for(char ch:raw){
      commands::KeyEvent key;
      key.set_key_code(ch);
      ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
    }
    ASSERT_EQ(composer.GetRawString(),raw);
    const auto req=ConversionRequestBuilder().SetComposer(composer)
      .SetConfig(config_).SetContext(context_).SetRequest(request_)
      .SetRequestType(ConversionRequest::CONVERSION).Build();
    Segments segments;
    auto* first=Add(segments,std::string(req.key()));
    if(expected.empty()){EXPECT_FALSE(rewriter_.Rewrite(req,&segments));return;}
    ASSERT_TRUE(rewriter_.Rewrite(req,&segments));
    EXPECT_EQ(first->candidate(0).value,"標準候補0");
    EXPECT_EQ(first->candidate(1).value,expected);
    EXPECT_EQ(first->candidate(1).description,"Rekey 英字補正");
    EXPECT_TRUE(first->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(first->candidate(1).attributes & converter::Attribute::NO_LEARNING);
  };
  config_.set_rekey_correction_level(4);
  check("labruoter","");
  check("labrputer","");
  config_.set_rekey_custom_english_typo_candidates(true);
  config_.set_rekey_correction_level(3);
  check("labruoter","");
  config_.set_rekey_correction_level(4);
  check("labruoter","LabRouter");
  check("labrouer","LabRouter");
  check("labrputer","LabRouter");
  context_.set_is_private_input(true);
  check("labruoter","");
  context_.set_is_private_input(false);
  entry=config_.mutable_english_input_exceptions(0);
  entry->set_enabled(false);check("labruoter","");check("labrputer","");
  entry->set_enabled(true);entry->set_system_preset_id("labrouter");check("labruoter","");
  entry->clear_system_preset_id();
  auto* other=config_.add_english_input_exceptions();
  other->set_input("labrouver");other->set_preferred("LabRouver");
  other->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
  check("labrouer",""); // competing user-owned targets
}

TEST_F(RekeyLexiconRewriterTest, TechnicalTypoRequiresStrongestAndSelection) {
  config_.set_enable_rekey_lexicon(true);
  config_.set_enable_english_input_exceptions(true);
  config_.set_preedit_method(config::Config::ROMAN);
  config_.set_auto_switch_composition_mode(false);
  config_.set_shift_key_mode_switch(config::Config::OFF);
  const auto table = std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(request_, config_));
  const auto check = [&](std::string_view raw, std::string_view want,
                         bool protected_candidate = false) {
    composer::Composer composer(table, request_, config_);
    for (char ch : raw) {
      commands::KeyEvent key;
      key.set_key_code(ch);
      ASSERT_TRUE(composer.InsertCharacterKeyEvent(key));
    }
    ASSERT_EQ(composer.GetRawString(), raw);
    const std::string preedit_before = composer.GetStringForPreedit();
    const ConversionRequest req = ConversionRequestBuilder()
        .SetComposer(composer).SetConfig(config_).SetContext(context_)
        .SetRequest(request_).SetRequestType(ConversionRequest::CONVERSION)
        .Build();
    const std::string key(req.key());
    size_t split = 1;
    while (split < key.size() &&
           (static_cast<unsigned char>(key[split]) & 0xc0) == 0x80) ++split;
    Segments segments;
    auto* first = Add(segments, key.substr(0, split));
    Add(segments, key.substr(split));
    if (protected_candidate)
      first->mutable_candidate(0)->attributes |= converter::Attribute::USER_DICTIONARY;
    if (want.empty()) {
      EXPECT_FALSE(rewriter_.Rewrite(req, &segments));
      EXPECT_EQ(composer.GetStringForPreedit(), preedit_before);
      return;
    }
    ASSERT_TRUE(rewriter_.Rewrite(req, &segments));
    EXPECT_EQ(first->candidate(0).value, "標準候補0");
    EXPECT_EQ(first->candidate(1).value, want);
    EXPECT_EQ(first->candidate(1).description, "Rekey 英字補正");
    EXPECT_EQ(first->candidate(1).effective_converted_segment_count(), 2);
    EXPECT_TRUE(first->candidate(1).attributes & converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(first->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(rewriter_.Rewrite(req, &segments));
    EXPECT_EQ(composer.GetStringForPreedit(), preedit_before);
    EXPECT_EQ(composer.GetRawString(), raw);
  };
  for (int level : {0, 1, 2, 3}) {
    config_.set_rekey_correction_level(level);
    check("snaphsot", "");
    check("snapsjot", "");
  }
  config_.set_rekey_correction_level(4);
  check("snaphsot", "snapshot");
  check("snappshot", "snapshot");
  check("snapsjot", "snapshot");
  check("fortifate", "FortiGate");
  check("microsift", "Microsoft");
  check("poweeshell", "PowerShell");
  check("snapmhot", "");
  check("snapsjot", "", true);
  check("fortigtae", "FortiGate");
  check("direcotry", "Directory");
  check("widnows", "Windows");
  check("mcirosoft", "Microsoft");
  check("snapsho", "");
  check("snapshotno", "");
  check("snaphsot", "", true);
  context_.set_is_private_input(true);
  check("snaphsot", "");
  check("snapsjot", "");
  context_.Clear();
  auto* exception = config_.add_english_input_exceptions();
  exception->set_input("snapshot");
  exception->set_preferred("SNAPSHOT");
  exception->set_enabled(false);
  check("snaphsot", "");
  check("snapsjot", "");
  // A disposable profile matching the earlier candidate-only spelling pack.
  // Owning an exact spelling suppresses the built-in fuzzy fallback even
  // when enabled; the new personal typo option is separate and default off.
  exception->set_preferred("snapshot");
  exception->set_behavior(config::Config::EnglishInputException::CANDIDATE_ONLY);
  exception->set_enabled(true);
  EXPECT_FALSE(config_.rekey_custom_english_typo_candidates());
  check("snaphsot", "");
  config_.set_rekey_custom_english_typo_candidates(true);
  check("snaphsot", "snapshot");
  check("snappshot", "snapshot");
  check("snapsjot", "snapshot");
  exception->set_enabled(false);
  check("snaphsot", "");
  exception->set_input("snaphsot");
  check("snaphsot", "");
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
