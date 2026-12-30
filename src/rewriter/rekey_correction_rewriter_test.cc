// Licensed under the same terms as Mozc.
#include "rewriter/rekey_correction_rewriter.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "absl/strings/string_view.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/inner_segment.h"
#include "converter/segments.h"
#include "data_manager/testing/mock_data_manager.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/dictionary_token.h"
#include "dictionary/pos_matcher.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "request/options.h"
#include "rewriter/rekey_kana.h"
#include "testing/gunit.h"

namespace mozc {
namespace {

class TestDictionary final : public dictionary::DictionaryInterface {
 public:
  TestDictionary(uint16_t action, uint16_t prefix, uint16_t proper)
      : action_(action), prefix_(prefix), proper_(proper) {}
  void LookupExact(absl::string_view key, const ConversionOptions& options,
                   Callback* callback) const override {
    ++lookups;
    EXPECT_FALSE(options.kana_modifier_insensitive_conversion);
    EXPECT_FALSE(options.enable_hyphenless_zipcode_alias);
    for(const auto& token:extra_tokens)if(token.key==key&&callback->OnToken(key,key,token)==Callback::TRAVERSE_DONE)return;
    if (key == "かくにん" || key == "ていしゅつ") {
      callback->OnToken(key, key, dictionary::Token(
          key, key == "かくにん" ? "確認" : "提出", 2300, action_, action_,
          dictionary::Token::NONE));
    }
    if (auxiliary_fixtures && key == "さいせつぞく") {
      if (callback->OnToken(key, key, dictionary::Token(
              key, "再接続", 2560, prefix_, action_, dictionary::Token::NONE)) ==
          Callback::TRAVERSE_DONE) {
        return;
      }
      if (conflicting_proper) {
        callback->OnToken(key, key, dictionary::Token(
            key, "才瀬続", 2500, proper_, proper_, dictionary::Token::NONE));
      }
    }
  }
  std::vector<dictionary::Token> extra_tokens;
  mutable int lookups = 0;
  bool auxiliary_fixtures = false;
  bool conflicting_proper = false;

 private:
  uint16_t action_;
  uint16_t prefix_;
  uint16_t proper_;
};

class RekeyCorrectionTest : public ::testing::Test {
 protected:
  mozc::testing::MockDataManager manager_;
  dictionary::PosMatcher pos_{manager_.GetPosMatcherData()};
  TestDictionary dictionary_{pos_.GetUnknownId(), pos_.GetNounPrefixId(),
                             pos_.GetUniqueNounId()};
  RekeyCorrectionRewriter rewriter_{dictionary_, pos_};
  config::Config config_;
  commands::Request request_;
  commands::Context context_;
  ConversionOptions options_;
  Segments segments_;

  converter::Candidate* Add(absl::string_view key, absl::string_view value) {
    auto* segment = segments_.push_back_segment();
    segment->set_key(key);
    auto* candidate = segment->add_candidate();
    candidate->key = candidate->content_key = std::string(key);
    candidate->value = candidate->content_value = std::string(value);
    return candidate;
  }

  bool Run(absl::string_view key) {
    const auto request = ConversionRequestBuilder()
                             .SetRequest(request_)
                             .SetContext(context_)
                             .SetConfig(config_)
                             .SetOptions(options_)
                             .SetKey(key)
                             .Build();
    return rewriter_.Rewrite(request, &segments_);
  }
};

TEST_F(RekeyCorrectionTest, PersonalRuleExactWholeReadingAndReversiblePreview) {
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("くたさい");
  rule->set_corrected("ください");
  config_.set_rekey_correction_level(4);
  Add("くた", "くた");
  Add("さい", "さい");
  ASSERT_TRUE(Run("くたさい"));
  const auto& first = segments_.conversion_segment(0);
  ASSERT_EQ(first.candidates_size(), 2);
  EXPECT_EQ(first.candidate(0).value, "くた");
  EXPECT_EQ(first.candidate(1).key, "くたさい");
  EXPECT_EQ(first.candidate(1).value, "ください");
  EXPECT_EQ(first.candidate(1).effective_converted_segment_count(), 2);
  EXPECT_TRUE(first.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(first.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run("くたさい"));
  EXPECT_EQ(dictionary_.lookups, 0);
}

TEST_F(RekeyCorrectionTest, PersonalRuleExplicitKanjiSurface) {
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("かくにんしてくたさい");
  rule->set_corrected("かくにんしてください");
  rule->set_surface("確認してください");
  config_.set_rekey_correction_level(4);
  Add("かくにん", "確認");
  Add("してくたさい", "してくたさい");
  ASSERT_TRUE(Run("かくにんしてくたさい"));
  const auto& first = segments_.conversion_segment(0);
  ASSERT_EQ(first.candidates_size(), 2);
  EXPECT_EQ(first.candidate(0).value, "確認");
  EXPECT_EQ(first.candidate(1).key, "かくにんしてくたさい");
  EXPECT_EQ(first.candidate(1).value, "確認してください");
  EXPECT_EQ(first.candidate(1).effective_converted_segment_count(), 2);
  EXPECT_TRUE(first.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_EQ(dictionary_.lookups, 0);
}

TEST_F(RekeyCorrectionTest, OptInPersonalSuffixPreservesNativePrefix) {
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("かくんにして");
  rule->set_corrected("かくにんして");
  rule->set_surface("確認して");
  config_.set_rekey_correction_level(4);
  Add("おしらせを", "お知らせを");
  Add("かくんに", "かくんに");
  Add("して", "して");
  EXPECT_FALSE(Run("おしらせをかくんにして"));
  rule->set_allow_suffix(true);
  ASSERT_TRUE(Run("おしらせをかくんにして"));
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(), 1);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value, "お知らせを");
  const auto& tail = segments_.conversion_segment(1);
  ASSERT_EQ(tail.candidates_size(), 2);
  EXPECT_EQ(tail.candidate(0).value, "かくんに");
  EXPECT_EQ(tail.candidate(1).key, "かくんにして");
  EXPECT_EQ(tail.candidate(1).value, "確認して");
  EXPECT_EQ(tail.candidate(1).effective_converted_segment_count(), 2);
  EXPECT_TRUE(tail.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_FALSE(Run("おしらせをかくんにして"));
}

TEST_F(RekeyCorrectionTest, OptInSuffixRequiresExactNativeBoundaryAndScope) {
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("ぬぬめれ");
  rule->set_corrected("ぬぬめり");
  rule->set_allow_suffix(true);
  config_.set_rekey_correction_level(4);
  Add("あぬぬめれ","あぬぬめれ");
  EXPECT_FALSE(Run("あぬぬめれ"));
  segments_.Clear();
  Add("おしらせを","お知らせを");
  Add("ぬぬめれか","ぬぬめれか");
  EXPECT_FALSE(Run("おしらせをぬぬめれか"));
  segments_.Clear();
  Add("おしらせを","お知らせを");
  auto* tail = Add("ぬぬめれ","ぬぬめれ");
  tail->key = "ぬぬめ";
  EXPECT_FALSE(Run("おしらせをぬぬめれ"));
  tail->key = "ぬぬめれ";
  tail->attributes = converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("おしらせをぬぬめれ"));
  tail->attributes = 0;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おしらせをぬぬめれ"));
  context_.set_is_private_input(false);
  options_.request_type = RequestType::PREDICTION;
  EXPECT_FALSE(Run("おしらせをぬぬめれ"));
  options_.request_type = RequestType::CONVERSION;
  ASSERT_TRUE(Run("おしらせをぬぬめれ"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value, "ぬぬめり");
}

TEST_F(RekeyCorrectionTest, RegisteredNativeUnitsKeepUnchangedText) {
  auto* a = config_.add_rekey_typo_rules();
  a->set_typed("かくんに");
  a->set_corrected("かくにん");
  a->set_surface("確認");
  a->set_allow_segments(true);
  auto* b = config_.add_rekey_typo_rules();
  b->set_typed("くたさい");
  b->set_corrected("ください");
  b->set_allow_segments(true);
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  Add("かくんに","かくんに");
  Add("して","して");
  Add("くたさい","くたさい");
  ASSERT_TRUE(Run("しりょうをかくんにしてくたさい"));
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  const auto& unit=segments_.conversion_segment(1);
  ASSERT_EQ(unit.candidates_size(),2);
  EXPECT_EQ(unit.candidate(0).value,"かくんに");
  EXPECT_EQ(unit.candidate(1).key,"かくんにしてくたさい");
  EXPECT_EQ(unit.candidate(1).value,"確認してください");
  EXPECT_EQ(unit.candidate(1).effective_converted_segment_count(),3);
  EXPECT_TRUE(unit.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_FALSE(Run("しりょうをかくんにしてくたさい"));
}

TEST_F(RekeyCorrectionTest, RegisteredUnitsAcrossPunctuationRemainExplicit) {
  config_.set_rekey_correction_level(4);
  auto* rule=config_.add_rekey_typo_rules();
  rule->set_typed("かくんに");rule->set_corrected("かくにん");
  rule->set_surface("確認");rule->set_allow_segments(true);
  auto* second=config_.add_rekey_typo_rules();
  second->set_typed("くたさい");second->set_corrected("ください");second->set_allow_segments(true);
  const auto build=[&](const char* mark){
    segments_.Clear();Add("しりょうを","資料を");
    Add("かくん","かくん");Add("に","に");
    Add(mark,mark);Add("くたさい","くたさい");Add("。","。");
  };
  for(const char* mark:{"、","。","！","？"}){
    build(mark);
    const std::string reading=std::string("しりょうをかくんに")+mark+"くたさい。";
    ASSERT_TRUE(Run(reading));
    const auto& candidate=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(candidate.value,std::string("確認")+mark+"ください。");
    EXPECT_EQ(candidate.key,std::string("かくんに")+mark+"くたさい。");
    EXPECT_EQ(candidate.effective_converted_segment_count(),5);
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    EXPECT_TRUE(candidate.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(candidate.attributes&converter::Attribute::NO_LEARNING);
    EXPECT_FALSE(candidate.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  segments_.Clear();Add("かくんに","かくんに");Add("。","。");
  ASSERT_TRUE(Run("かくんに。"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(1).value,"確認。");
  EXPECT_EQ(segments_.conversion_segment(0).candidate(1).effective_converted_segment_count(),2);
  segments_.Clear();Add("かくん","かくん");Add("、","、");Add("に","に");
  EXPECT_FALSE(Run("かくん、に"));
  build("、");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをかくんに、くたさい。"));context_.Clear();
  build("、");segments_.mutable_conversion_segment(4)->mutable_candidate(0)->attributes|=converter::Attribute::NO_MODIFICATION;
  EXPECT_FALSE(Run("しりょうをかくんに、くたさい。"));
  build("、");config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run("しりょうをかくんに、くたさい。"));
  config_.set_rekey_correction_level(4);build("、");options_.request_type=RequestType::PREDICTION;
  EXPECT_FALSE(Run("しりょうをかくんに、くたさい。"));
  options_.request_type=RequestType::CONVERSION;
  auto* duplicate=config_.add_rekey_typo_rules();duplicate->set_typed("かくんに");
  duplicate->set_corrected("かくにん");
  build("、");EXPECT_FALSE(Run("しりょうをかくんに、くたさい。"));
}

TEST_F(RekeyCorrectionTest, RegisteredNativeUnitNeedsBoundariesAndProtectedContext) {
  auto* a=config_.add_rekey_typo_rules();
  a->set_typed("ぬぬめれ");
  a->set_corrected("ぬぬめり");
  a->set_allow_segments(true);
  config_.set_rekey_correction_level(4);
  Add("あぬぬめれ","あぬぬめれ");
  Add("です","です");
  EXPECT_FALSE(Run("あぬぬめれです"));
  segments_.Clear();
  Add("ぬぬめれ","ぬぬめれ");
  auto* suffix=Add("です","です");
  suffix->attributes=converter::Attribute::NO_MODIFICATION;
  EXPECT_FALSE(Run("ぬぬめれです"));
  suffix->attributes=0;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("ぬぬめれです"));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run("ぬぬめれです"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(1).value,"ぬぬめりです");
}

TEST_F(RekeyCorrectionTest, PersonalRulePreservesProtectedAndPrivateInput) {
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("ぬぬめれ");
  rule->set_corrected("ぬぬめり");
  config_.set_rekey_correction_level(4);
  auto* native = Add("ぬぬめれ","ぬぬめれ");
  native->attributes |= converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("ぬぬめれ"));
  native->attributes = 0;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("ぬぬめれ"));
  context_.set_is_private_input(false);
  config_.set_rekey_correction_level(2);
  ASSERT_TRUE(Run("ぬぬめれ"));
  EXPECT_FALSE(segments_.conversion_segment(0).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_EQ(dictionary_.lookups, 0);
}

TEST_F(RekeyCorrectionTest, PersonalRuleDuplicateAndPartialNeverMatch) {
  config_.set_rekey_correction_level(4);
  auto* rule = config_.add_rekey_typo_rules();
  rule->set_typed("ぬぬめれ");
  rule->set_corrected("ぬぬめり");
  Add("ぬぬめれか", "ぬぬめれか");
  EXPECT_FALSE(Run("ぬぬめれか"));
  segments_.Clear();
  Add("ぬぬめれ", "ぬぬめれ");
  auto* duplicate = config_.add_rekey_typo_rules();
  duplicate->set_typed("ぬぬめれ");
  duplicate->set_corrected("ぬぬめろ");
  EXPECT_FALSE(Run("ぬぬめれ"));
}

TEST_F(RekeyCorrectionTest, AlternativesAreExplicitAndDoNotLearn) {
  const std::string reading = "ていしゅつおねがします";
  Add(reading, reading);
  EXPECT_FALSE(Run(reading));  // Pre-upgrade settings.
  for (int level : {0, 1, 5}) {
    config_.set_rekey_correction_level(level);
    EXPECT_FALSE(Run(reading));
  }
  EXPECT_EQ(dictionary_.lookups, 0);
  config_.set_rekey_correction_level(2);
  ASSERT_TRUE(Run(reading));
  EXPECT_FALSE(Run(reading));  // No duplicates on second rewrite.
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, reading);
  const auto& candidate = segment.candidate(1);
  EXPECT_EQ(candidate.key, reading);
  EXPECT_EQ(candidate.value, "提出お願いします");
  EXPECT_EQ(candidate.description, "Rekey 読み補正");
  EXPECT_TRUE(candidate.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_EQ(candidate.attributes & converter::Attribute::NO_LEARNING,
            converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, RepeatedPotentialAuxiliaryRetainsCompoundSubject) {
  const std::string reading = "さいせつぞくができきました";
  dictionary_.auxiliary_fixtures = true;
  auto* subject = Add("さいせつぞくが", "再接続が");
  subject->lid = pos_.GetNounPrefixId();
  Add("できき", "出来き");
  Add("ました", "ました");
  for (int level : {0, 1, 2, 3}) {
    config_.set_rekey_correction_level(level);
    EXPECT_FALSE(Run(reading));
  }
  config_.set_rekey_correction_level(4);
  ASSERT_TRUE(Run(reading));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value, "再接続が");
  const auto& tail = segments_.conversion_segment(1);
  ASSERT_EQ(tail.candidates_size(), 2);
  EXPECT_EQ(tail.candidate(0).value, "出来き");
  EXPECT_EQ(tail.candidate(1).value, "できました");
  EXPECT_EQ(tail.candidate(1).key, "でききました");
  EXPECT_EQ(tail.candidate(1).effective_converted_segment_count(), 2);
  EXPECT_TRUE(tail.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(tail.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run(reading));
}

TEST_F(RekeyCorrectionTest, RepeatedAuxiliaryHonorsReadingAndPrivacyGuards) {
  constexpr std::string_view reading = "さいせつぞくができきました";
  dictionary_.auxiliary_fixtures = true;
  Add("さいせつぞくが", "再接続が")->lid = pos_.GetNounPrefixId();
  Add("でききました", "出来きました");
  config_.set_rekey_correction_level(4);
  for (auto type : {RequestType::SUGGESTION, RequestType::PREDICTION}) {
    options_.request_type = type;
    EXPECT_FALSE(Run(reading));
  }
  options_.request_type = RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(reading));
  context_.set_is_private_input(false);
  context_.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(Run(reading));
  context_.set_input_field_type(commands::Context::NORMAL);
  config_.set_incognito_mode(true);
  EXPECT_FALSE(Run(reading));
  config_.set_incognito_mode(false);
  request_.set_rekey_app_style(4);
  EXPECT_FALSE(Run(reading));
  request_.set_rekey_app_style(0);
  config_.set_use_spelling_correction(false);
  EXPECT_FALSE(Run(reading));
  config_.set_use_spelling_correction(true);
  dictionary_.conflicting_proper = true;
  EXPECT_FALSE(Run(reading));
  dictionary_.conflicting_proper = false;
  auto* additional = segments_.mutable_conversion_segment(0)->add_candidate();
  additional->attributes = converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(reading));
}

TEST_F(RekeyCorrectionTest, MixedCodeDoesNotTriggerAuxiliaryRepair) {
  dictionary_.auxiliary_fixtures = true;
  Add("vlan", "VLAN");
  Add("さいせつぞくが", "再接続が")->lid = pos_.GetNounPrefixId();
  Add("でききました", "出来きました");
  config_.set_rekey_correction_level(4);
  EXPECT_FALSE(Run("vlanさいせつぞくができきました"));
}

TEST_F(RekeyCorrectionTest, ValidLocativeHearingDoesNotUseSubjectPath) {
  const std::string reading = "みせでききました";
  dictionary_.auxiliary_fixtures = true;
  Add("みせで", "店で");
  Add("ききました", "聞きました");
  for (int level : {2, 3, 4}) {
    config_.set_rekey_correction_level(level);
    EXPECT_FALSE(Run(reading));
  }
  const auto& last = segments_.conversion_segment(1);
  ASSERT_EQ(last.candidates_size(), 1);
  EXPECT_EQ(last.candidate(0).value, "聞きました");
}

TEST(RekeyCorrectionRewriterTest, ExactRepeatedGrammaticalOpening) {
  bool preview=false;
  auto r=rekey::RepairNativeTerminalClause("かどうかをかどうかをかくにんします","かどうかをかどうかをかくにんします",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"かどうかをかくにんします");EXPECT_TRUE(preview);
  r=rekey::RepairNativeNegativeAuxiliary("ないことをことをほうこくしました","ないことをことをほうこくしました",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"ないことをほうこくしました");EXPECT_TRUE(preview);
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("かどうかをかどうかをかくにんし","かどうかをかどうかをかくにんし"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ことをことがかくにんします","ことをことがかくにんします"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ことをことをかくにんします","別の読み"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ことをことをことをかくにんします","ことをことをことをかくにんします"));
  r=rekey::RepairTeFormAuxiliary("いただけいただけますでしょうか","いただけいただけますでしょうか",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"いただけますでしょうか");EXPECT_TRUE(preview);
}

TEST(RekeyCorrectionRewriterTest, ProductiveWorkPlanKanaSlipsAndExactForms) {
  class PlanDictionary : public rekey::StemDictionary {
   public:
    rekey::Stem Lookup(std::string_view key)const override{
      return key=="けんさく"?rekey::Stem{true,"検索",2300}:rekey::Stem{};
    }
  } dict;
  for(const auto& [bad,good,expected]:std::array<std::array<std::string_view,3>,10>{{
    {"するよてていです","するよていです","する予定です"},
    {"するひつようはありりません","するひつようはありません","する必要はありません"},
    {"することができきませんでした","することができませんでした","することができませんでした"},
    {"してもよろろしいでしょうか","してもよろしいでしょうか","してもよろしいでしょうか"},
    {"しておききます","しておきます","しておきます"},
    {"しなければなりりません","しなければなりません","しなければなりません"},
    {"してはいけけません","してはいけません","してはいけません"},
    {"しなくてもだいじょうぶぶです","しなくてもだいじょうぶです","しなくても大丈夫です"},
    {"するよようにしてください","するようにしてください","するようにしてください"},
    {"してしまいもうしわけありりません","してしまいもうしわけありません","してしまい申し訳ありません"}
  }}){
    const std::string typed="けんさく"+std::string(bad),correct="けんさく"+std::string(good);
    const auto result=rekey::Suggest({typed,{true,4},false,0,false,{}},dict);
    ASSERT_TRUE(result);EXPECT_EQ(result->value,"検索"+std::string(expected));
    const auto after=rekey::Suggest({"しりょうを"+typed,{true,4},false,0,false,"検索"+std::string(bad)},dict);
    ASSERT_TRUE(after);EXPECT_TRUE(after->after_object);EXPECT_EQ(after->value,result->value);
    const auto exact=rekey::Suggest({correct,{true,4},false,0,false,{}},dict);
    EXPECT_FALSE(exact&&exact->kind==rekey::Kind::kReading);
    EXPECT_FALSE(rekey::Suggest({typed,{true,4},false,4,false,{}},dict));
  }
}
TEST(RekeyCorrectionRewriterTest, ProductiveHumbleDecisionsAndOngoingKana) {
  class Dict : public rekey::StemDictionary {
   public:
    rekey::Stem Lookup(std::string_view key)const override{
      return key=="けんさく"?rekey::Stem{true,"検索",2300}:rekey::Stem{};
    }
  } dict;
  for(const auto& [bad,good,expected]:std::array<std::array<std::string_view,3>,12>{{
    {"させていただききます","させていただきます","させていただきます"},
    {"させていただききました","させていただきました","させていただきました"},
    {"させていただいておりります","させていただいております","させていただいております"},
    {"させていただければささいわいです","させていただければさいわいです","させていただければ幸いです"},
    {"させていただいてもよろろしいでしょうか","させていただいてもよろしいでしょうか","させていただいてもよろしいでしょうか"},
    {"することになりりました","することになりました","することになりました"},
    {"することにししました","することにしました","することにしました"},
    {"することはでききません","することはできません","することはできません"},
    {"してまいりります","してまいります","してまいります"},
    {"していくよてていです","していくよていです","していく予定です"},
    {"していきたいとおももいます","していきたいとおもいます","していきたいと思います"},
    {"していただいておりります","していただいております","していただいております"},
  }}){
    const std::string typed="けんさく"+std::string(bad),correct="けんさく"+std::string(good);
    const auto got=rekey::Suggest({typed,{true,4},false,0,false,{}},dict);
    ASSERT_TRUE(got)<<bad;EXPECT_EQ(got->value,"検索"+std::string(expected));
    const auto exact=rekey::Suggest({correct,{true,4},false,0,false,{}},dict);
    EXPECT_FALSE(exact&&exact->kind==rekey::Kind::kReading);
    EXPECT_FALSE(rekey::Suggest({typed,{true,4},false,4,false,{}},dict));
  }
}
TEST(RekeyCorrectionRewriterTest, EarlyAdjacentKanaSwapAfterNativePredicate) {
  bool preview=false;
  auto r=rekey::RepairNativeTerminalClause("どかうかをかくにんします","どかうかをかくにんします",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"かどうかをかくにんします");EXPECT_TRUE(preview);
  r=rekey::RepairNativeTerminalClause("かうどかをけんしょうしました","かうどかをけんしょうしました",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"かどうかをけんしょうしました");EXPECT_TRUE(preview);
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("どかうかをかくにんし","どかうかをかくにんし"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("どかうかをかくにんします","別の変換"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("かどうかをかくにんします","かどうかをかくにんします"));
  r=rekey::RepairTeFormAuxiliary("いただけますでしょうか","いただけますでしょうか",&preview);
  EXPECT_FALSE(r);
  r=rekey::RepairTeFormAuxiliary("たいだけますでしょうか","たいだけますでしょうか",&preview);
  ASSERT_TRUE(r);EXPECT_EQ(*r,"いただけますでしょうか");EXPECT_TRUE(preview);
}

TEST(RekeyCorrectionRewriterTest, OperationalConstraintRepairRetainsScope) {
  EXPECT_EQ(rekey::RepairNativeTerminalClause("ばあいにかぎぎり","ばあいにかぎぎり"),"ばあいにかぎり");
  EXPECT_EQ(rekey::RepairNativeNegativeAuxiliary("ないばあいをのぞぞき","ないばあいをのぞぞき"),"ないばあいをのぞき");
  EXPECT_EQ(rekey::RepairNativePastClause("ことをぜんていいとして","ことをぜんていいとして"),"ことをぜんていとして");
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ばあいにかぎ","ばあいにかぎ"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ばあいにかぎり","ばあいにかぎり"));
}

TEST(RekeyCorrectionRewriterTest, QualifiedConclusionRepairPreservesNegation) {
  auto a=rekey::RepairTeFormAuxiliary("いるとはかぎりませせん","いるとはかぎりませせん");
  ASSERT_TRUE(a);EXPECT_EQ(*a,"いるとはかぎりません");
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いるとはかぎりませ","いるとはかぎりませ"));
}
TEST(RekeyCorrectionRewriterTest, TemporalStateRepairDoesNotChangeTiming) {
  auto a=rekey::RepairTeFormAuxiliary("いないままのじょうたたいで","いないままのじょうたたいで");
  ASSERT_TRUE(a);EXPECT_EQ(*a,"いないままのじょうたいで");
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いないままのじょうた","いないままのじょうた"));
}
TEST(RekeyCorrectionRewriterTest, IndirectQuestionActionNoAssertedTruth) {
  auto a=rekey::RepairTeFormAuxiliary("いないかどうかをちょうさししました","いないかどうかをちょうさししました");
  ASSERT_TRUE(a);EXPECT_EQ(*a,"いないかどうかをちょうさしました");
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いるかどうかをけんしょうしま","いるかどうかをけんしょうしま"));
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いるかどうかをけんしょうしました","いるかどうかをけんしょうしました"));
}

TEST(RekeyCorrectionRewriterTest, AspectTemporalRepairNoGuess) {
  auto a=rekey::RepairTeFormAuxiliary("いることをかくにんししました","いることをかくにんししました");
  ASSERT_TRUE(a);EXPECT_EQ(*a,"いることをかくにんしました");
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いないかどうか","いないかどうか"));
  EXPECT_FALSE(rekey::RepairTeFormAuxiliary("いたことをほうこくしま","いたことをほうこくしま"));
}

TEST(RekeyCorrectionRewriterTest, AdjectiveFormalNegationAndTransitionRepair) {
  auto a=rekey::RepairNativeAdjectiveKu("ないかのうせいがああります","ないかのうせいがああります");
  ASSERT_TRUE(a);EXPECT_EQ(*a,"ないかのうせいがあります");
  EXPECT_FALSE(rekey::RepairNativeAdjectiveKu("なったことをかくにんしま","なったことをかくにんしま"));
  EXPECT_FALSE(rekey::RepairNativeAdjectiveKu("ないかのうせいがありますか","ないかのうせいがありますか"));
}

TEST(RekeyCorrectionRewriterTest, WitnessedReportActionGrammarRepair) {
  bool preview=false;
  auto a=rekey::RepairNativeTerminalClause("ことをかくにんししま","ことをかくにんししま",&preview);
  EXPECT_FALSE(a);  // incomplete action is not automatically finished
  a=rekey::RepairNativeTerminalClause("ことをかくにんししました","ことをかくにんししました",&preview);
  ASSERT_TRUE(a);EXPECT_EQ(*a,"ことをかくにんしました");
  EXPECT_TRUE(preview);
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ことをかくにんしました","ことをかくにんしました"));
  EXPECT_FALSE(rekey::RepairNativeTerminalClause("ことをかくにんししました","ことを確認しました"));
}

TEST(RekeyPotentialAuxiliaryTest, AllowsOnlyAnInternalExactRepetition) {
  EXPECT_EQ(rekey::RepairRepeatedPotentialAuxiliary("でできました"),
            "できました");
  EXPECT_EQ(rekey::RepairRepeatedPotentialAuxiliary("でききます"), "できます");
  EXPECT_EQ(rekey::RepairRepeatedPotentialAuxiliary("できましした"),
            "できました");
  EXPECT_EQ(rekey::RepairRepeatedPotentialAuxiliary("でききませんでした"),
            "できませんでした");
  for (const std::string_view negative : {"できました", "できませんん", "でした",
                                        "でかきました", "でききまし", "できましでた"}) {
    EXPECT_FALSE(rekey::RepairRepeatedPotentialAuxiliary(negative)) << negative;
  }
}

TEST_F(RekeyCorrectionTest, StyleDoesNotCollapseNativeSegments) {
  Add("かくにん", "確認");
  Add("おねがいします", "お願いします");
  config_.set_rekey_correction_level(2);
  EXPECT_FALSE(Run("かくにんおねがいします"));
  config_.set_rekey_correction_level(3);
  ASSERT_TRUE(Run("かくにんおねがいします"));
  ASSERT_EQ(segments_.conversion_segments_size(), 2);
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(), 1);
  const auto& segment = segments_.conversion_segment(1);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, "お願いします");
  EXPECT_EQ(segment.candidate(1).value, "をお願いいたします");
  EXPECT_EQ(segment.candidate(1).description, "Rekey 表現");
}

TEST_F(RekeyCorrectionTest, PredictionFollowsApplicationAndPrivacyControls) {
  const std::string key = "かくにんおね";
  auto* top = Add(key, "確認おね");
  config_.set_rekey_correction_level(2);
  options_.request_type = RequestType::SUGGESTION;
  for (auto field : {commands::Context::PASSWORD, commands::Context::TEL,
                     commands::Context::NUMBER}) {
    context_.set_input_field_type(field);
    EXPECT_FALSE(Run(key));
  }
  context_.set_input_field_type(commands::Context::NORMAL);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  request_.set_is_incognito_mode(true);
  EXPECT_FALSE(Run(key));
  request_.set_is_incognito_mode(false);
  config_.set_use_dictionary_suggest(false);
  EXPECT_FALSE(Run(key));
  config_.set_use_dictionary_suggest(true);
  config_.set_use_spelling_correction(false);
  EXPECT_FALSE(Run(key));
  config_.set_use_spelling_correction(true);
  request_.set_rekey_app_style(4);
  EXPECT_FALSE(Run(key));
  request_.set_rekey_app_style(1);
  top->attributes |= converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));
  top->attributes = 0;
  top->proper_noun_spans.emplace_back();
  EXPECT_FALSE(Run(key));
  top->proper_noun_spans.clear();
  EXPECT_FALSE(Run("ほかのよみ"));
  EXPECT_EQ(dictionary_.lookups, 0);
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(1).value, "確認お願いいたします");
  EXPECT_EQ(segment.candidate(1).description, "Rekey 予測");
}

TEST_F(RekeyCorrectionTest, MistypedWorkPrefixOffersOnlyExplicitPrediction) {
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  const std::string fixed="おてすううをおかけいたしま";
  auto* top=Add(fixed,fixed);
  context_.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(Run(fixed));
  context_.set_input_field_type(commands::Context::NORMAL);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(fixed));
  context_.set_is_private_input(false);
  request_.set_is_incognito_mode(true);
  EXPECT_FALSE(Run(fixed));
  request_.set_is_incognito_mode(false);
  top->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(fixed));
  top->attributes=0;
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(fixed));
  config_.set_rekey_correction_level(4);
  ASSERT_TRUE(Run(fixed));
  const auto& segment=segments_.conversion_segment(0);
  EXPECT_EQ(segment.candidate(0).value,fixed);
  EXPECT_EQ(segment.candidate(1).value,"お手数をおかけいたしますが");
  EXPECT_EQ(segment.candidate(1).description,"Rekey 予測");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(segment.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(segment.candidate(1).attributes&converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add("かくにん","確認");
  const std::string tail="してかられんんらく";
  Add(tail,tail);
  ASSERT_TRUE(Run("かくにん"+tail));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"確認");
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  const auto& action=segments_.conversion_segment(1);
  EXPECT_EQ(action.candidate(0).value,tail);
  EXPECT_EQ(action.candidate(1).value,"してから連絡します");
  EXPECT_EQ(action.candidate(1).description,"Rekey 予測");
  EXPECT_FALSE(action.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("おてすううをおか","おてすううをおか");
  EXPECT_FALSE(Run("おてすううをおか"));
}

TEST_F(RekeyCorrectionTest, ProductiveExactActionPrefixCompletesOnlyUniqueGrammar) {
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  const std::string tail="してかられんらくし";
  const std::string key="かくにん"+tail;
  Add("かくにん","確認");
  auto* top=Add(tail,tail);
  context_.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(Run(key));
  context_.set_input_field_type(commands::Context::NORMAL);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  request_.set_is_incognito_mode(true);
  EXPECT_FALSE(Run(key));
  request_.set_is_incognito_mode(false);
  top->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));
  top->attributes=0;
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  ASSERT_TRUE(Run(key));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"確認");
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  const auto& result=segments_.conversion_segment(1);
  ASSERT_EQ(result.candidates_size(),2);
  EXPECT_EQ(result.candidate(0).value,tail);
  EXPECT_EQ(result.candidate(1).value,"してから連絡します");
  EXPECT_EQ(result.candidate(1).description,"Rekey 予測");
  EXPECT_TRUE(result.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(result.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(result.candidate(1).attributes&converter::Attribute::NO_LEARNING);
  for(const std::string reading:{"かくにんしていただけま","かくにんしていません","かくにんしてかられんらくします"}){
    segments_.Clear();Add(reading,reading);EXPECT_FALSE(Run(reading));
  }
  segments_.Clear();
  const std::string honorific="ごかくにんいただければさいわい";
  Add(honorific,honorific);
  ASSERT_TRUE(Run(honorific));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(1).value,"ご確認いただければ幸いです");
}

TEST_F(RekeyCorrectionTest, NativeCaseWorkPredictionPreservesEarlierUnits) {
  const std::string noun="しりょう",noun_value="資料",marker="を",head="かくにん",stem="確認";
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool collapsed:{false,true})for(bool merged:{false,true})for(int mode=0;mode<10;++mode){
    dictionary_.extra_tokens.clear();segments_.Clear();
    config_.set_rekey_correction_level(mode==4?3:4);
    options_.request_type=mode==5?RequestType::CONVERSION:RequestType::SUGGESTION;
    context_.set_is_private_input(mode==6);
    dictionary_.extra_tokens.emplace_back(noun,noun_value,1300,
       mode==1?pos_.GetFunctionalId():nominal,mode==1?pos_.GetFunctionalId():nominal,dictionary::Token::NONE);
    if(mode!=2)dictionary_.extra_tokens.emplace_back(marker,marker,100,particle,particle,dictionary::Token::NONE);
    const std::string tail=mode==3?"していただけま":mode==9?"してかられんらくします":"してかられんらくし";
    const std::string native_stem=mode==7?"確任":stem;
    const std::string key=noun+marker+head+tail,value=noun_value+marker+native_stem+tail;
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      auto unit=[&](size_t k,size_t v,size_t ck,size_t cv){
        const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
        if(len)top->inner_segment_boundary.push_back(*len);
      };
      if(merged)unit(noun.size()+marker.size(),noun_value.size()+marker.size(),noun.size(),noun_value.size());
      else{unit(noun.size(),noun_value.size(),noun.size(),noun_value.size());unit(marker.size(),marker.size(),0,0);}
      unit(head.size(),native_stem.size(),head.size(),native_stem.size());
      unit(tail.size(),tail.size(),0,0);
      if(mode==8)top->attributes|=converter::Attribute::USER_DICTIONARY;
    }else{
      auto* top=Add(merged?noun+marker:noun,merged?noun_value+marker:noun_value);
      top->content_key=noun;top->content_value=noun_value;top->lid=nominal;top->rid=merged?particle:nominal;
      if(!merged){auto* m=Add(marker,marker);m->content_key.clear();m->content_value.clear();m->lid=m->rid=particle;}
      auto* action=Add(head,native_stem);action->lid=action->rid=pos_.GetUnknownId();
      Add(tail,tail);
      if(mode==8)top->attributes|=converter::Attribute::USER_DICTIONARY;
    }
    EXPECT_EQ(Run(key),mode==0)<<collapsed<<"/"<<merged<<"/"<<mode;
    const auto& last=segments_.conversion_segment(segments_.conversion_segments_size()-1);
    if(mode==0){
      ASSERT_EQ(last.candidates_size(),2);
      EXPECT_EQ(last.candidate(1).value,collapsed?"資料を確認してから連絡します":"してから連絡します");
      EXPECT_EQ(last.candidate(1).description,"Rekey 予測");
      EXPECT_TRUE(last.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(last.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(last.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_EQ(last.candidate(1).effective_converted_segment_count(),1);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(last.candidates_size(),1);
    if(collapsed)EXPECT_EQ(last.candidate(0).value,value);
    else{
      EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,merged?noun_value+marker:noun_value);
      EXPECT_EQ(last.candidate(0).value,tail);
    }
  }
}

TEST_F(RekeyCorrectionTest, ChainedWorkPredictionPreservesTwoNativeActions) {
  const std::string noun="しりょう",noun_value="資料",marker="を";
  const std::string first="かくにん",second="ていしゅつ",connector="してから";
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool merged:{false,true})for(bool collapsed:{false,true})for(int mode=0;mode<8;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.set_rekey_correction_level(mode==1?3:4);
    options_.request_type=mode==2?RequestType::CONVERSION:RequestType::SUGGESTION;
    context_.set_is_private_input(mode==3);
    dictionary_.extra_tokens.emplace_back(noun,noun_value,1200,nominal,nominal,dictionary::Token::NONE);
    if(mode!=4)dictionary_.extra_tokens.emplace_back(marker,marker,100,particle,particle,dictionary::Token::NONE);
    const std::string first_value=mode==5?"確任":"確認";
    const std::string second_value=mode==6?"提術":"提出";
    const std::string tail=mode==7?"しておいてください":"しておいてくだ";
    const std::string key=noun+marker+first+connector+second+tail;
    const std::string value=noun_value+marker+first_value+connector+second_value+tail;
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      auto unit=[&](size_t k,size_t v,size_t ck,size_t cv){
        const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);if(len)top->inner_segment_boundary.push_back(*len);
      };
      if(merged)unit(noun.size()+marker.size(),noun_value.size()+marker.size(),noun.size(),noun_value.size());
      else{unit(noun.size(),noun_value.size(),noun.size(),noun_value.size());unit(marker.size(),marker.size(),0,0);}
      unit(first.size()+connector.size(),first_value.size()+connector.size(),first.size(),first_value.size());
      unit(second.size(),second_value.size(),second.size(),second_value.size());unit(tail.size(),tail.size(),0,0);
    }else{
      auto* n=Add(merged?noun+marker:noun,merged?noun_value+marker:noun_value);
      n->content_key=noun;n->content_value=noun_value;n->lid=nominal;n->rid=merged?particle:nominal;
      if(!merged){auto* m=Add(marker,marker);m->content_key.clear();m->content_value.clear();m->lid=m->rid=particle;}
      auto* a=Add(first+connector,first_value+connector);a->content_key=first;a->content_value=first_value;a->lid=a->rid=pos_.GetUnknownId();
      auto* b=Add(second,second_value);b->lid=b->rid=pos_.GetUnknownId();
      Add(tail,tail);
    }
    EXPECT_EQ(Run(key),mode==0)<<merged<<"/"<<collapsed<<"/"<<mode;
    const auto& last=segments_.conversion_segment(segments_.conversion_segments_size()-1);
    if(mode==0){
      ASSERT_EQ(last.candidates_size(),2);
      EXPECT_EQ(last.candidate(1).value,collapsed?"資料を確認してから提出しておいてください":"しておいてください");
      EXPECT_EQ(last.candidate(1).description,"Rekey 予測");
      EXPECT_TRUE(last.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(last.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(last.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_EQ(last.candidate(1).effective_converted_segment_count(),1);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(last.candidates_size(),1);
    EXPECT_EQ(last.candidate(0).value,collapsed?value:tail);
  }
}

TEST_F(RekeyCorrectionTest, ChainedWorkPredictionPreservesFourProcedureSteps) {
  const std::string noun="しりょう",marker="を",noun_surface="資料";
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  const auto action=pos_.GetUnknownId();
  const std::array<std::pair<std::string,std::string>,4> readings{{
    {"かくにん","確認"},{"せってい","設定"},{"けんしょう","検証"},{"ていしゅつ","提出"}}};
  const std::array<std::string,3> connectors{"してから","したうえで","したあとで"};
  for(bool collapsed:{false,true})for(int mode=0;mode<8;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();dictionary_.lookups=0;
    config_.set_rekey_correction_level(mode==1?3:4);
    options_.request_type=mode==2?RequestType::CONVERSION:RequestType::SUGGESTION;
    context_.set_is_private_input(mode==3);
    dictionary_.extra_tokens.emplace_back(noun,noun_surface,1200,nominal,nominal,dictionary::Token::NONE);
    if(mode!=4)dictionary_.extra_tokens.emplace_back(marker,marker,100,particle,particle,dictionary::Token::NONE);
    if(mode!=5)dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("けんしょう","検証",2400,action,action,dictionary::Token::NONE);
    const std::string tail=mode==7?"しておいてください":"しておいてくだ";
    std::string key=noun+marker,value=noun_surface+marker;
    for(size_t i=0;i<readings.size();++i){
      key+=readings[i].first;
      value+=i==1&&mode==6?"設計":readings[i].second;
      if(i<connectors.size()){key+=connectors[i];value+=connectors[i];}
    }
    key+=tail;value+=tail;
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      auto unit=[&](size_t k,size_t v,size_t ck,size_t cv){
        const auto len=converter::EncodeLengths(k,v,ck,cv);ASSERT_TRUE(len);
        top->inner_segment_boundary.push_back(*len);
      };
      unit(noun.size()+marker.size(),noun_surface.size()+marker.size(),noun.size(),noun_surface.size());
      for(size_t i=0;i<readings.size();++i){
        const auto& [k,v]=readings[i];const size_t c=i<connectors.size()?connectors[i].size():0;
        unit(k.size()+c,v.size()+c,k.size(),v.size());
      }
      unit(tail.size(),tail.size(),0,0);
    }else{
      auto* n=Add(noun+marker,noun_surface+marker);n->content_key=noun;n->content_value=noun_surface;
      n->lid=nominal;n->rid=particle;
      for(size_t i=0;i<readings.size();++i){
        const auto& [k,v]=readings[i];const std::string c=i<connectors.size()?connectors[i]:"";
        const std::string surface=i==1&&mode==6?"設計":v;
        auto* a=Add(k+c,surface+c);a->content_key=k;a->content_value=surface;a->lid=a->rid=action;
      }
      Add(tail,tail);
    }
    EXPECT_EQ(Run(key),mode==0)<<collapsed<<"/"<<mode;
    const auto& last=segments_.conversion_segment(segments_.conversion_segments_size()-1);
    if(mode==0){
      ASSERT_EQ(last.candidates_size(),2);
      EXPECT_EQ(last.candidate(1).value,collapsed?value+"さい":"しておいてください");
      EXPECT_EQ(last.candidate(1).description,"Rekey 予測");
      EXPECT_TRUE(last.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(last.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(last.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(last.candidates_size(),1);
    EXPECT_EQ(last.candidate(0).value,collapsed?value:tail);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedProcedureRepairsOnlyFinalRawAuxiliary) {
  const auto action=pos_.GetUnknownId(),nominal=pos_.GetGeneralNounId();
  for(bool attached:{false,true})for(bool private_input:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    context_.set_is_private_input(private_input);
    options_.request_type=RequestType::CONVERSION;
    config_.set_rekey_correction_level(4);
    const std::string bad="してくたさい";
    const std::string key="しりょうをかくにんしてからせっていしたうえでていしゅつ"+bad;
    const std::string value="資料を確認してから設定したうえで提出"+bad;
    auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
    auto unit=[&](std::string_view key,std::string_view value,std::string_view ck,std::string_view cv){
      const auto len=converter::EncodeLengths(key.size(),value.size(),ck.size(),cv.size());
      ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
    };
    unit("しりょうを","資料を","しりょう","資料");
    unit("かくにんしてから","確認してから","かくにん","確認");
    unit("せっていしたうえで","設定したうえで","せってい","設定");
    if(attached)unit("ていしゅつ"+bad,"提出"+bad,"ていしゅつ","提出");
    else{unit("ていしゅつ","提出","ていしゅつ","提出");unit(bad,bad,"","");}
    EXPECT_EQ(Run(key),!private_input);
    const auto& part=segments_.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,value);
    if(private_input)EXPECT_EQ(part.candidates_size(),1);
    else{
      ASSERT_EQ(part.candidates_size(),2);
      EXPECT_EQ(part.candidate(1).value,"資料を確認してから設定したうえで提出してください");
      EXPECT_TRUE(part.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(part.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(part.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }
  }
}

TEST_F(RekeyCorrectionTest, ProcedureLivePreviewRequiresIndependentCaseAndSingleRawEdit) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),action=pos_.GetUnknownId();
  for(bool collapsed:{false,true})for(bool witnessed:{false,true})for(bool private_input:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    if(witnessed){
      dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
      dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    }
    context_.set_is_private_input(private_input);config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::CONVERSION;
    const std::string key="しりょうをかくにんしたうえでせっていしたあとでていしゅつしてくたさい";
    const std::string value="資料を確認した上で設定した後で提出してくたさい";
    const std::array<std::array<std::string,4>,5> units{{
      {{"しりょうを","資料を","しりょう","資料"}},
      {{"かくにんしたうえで","確認した上で","かくにん","確認"}},
      {{"せっていしたあとで","設定した後で","せってい","設定"}},
      {{"ていしゅつ","提出","ていしゅつ","提出"}},
      {{"してくたさい","してくたさい","",""}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
    }else{
      for(size_t i=0;i<units.size();++i){
        const auto& u=units[i];auto* top=Add(u[0],u[1]);
        top->content_key=u[2];top->content_value=u[3];
        top->lid=i==0?nominal:action;top->rid=i==0?particle:pos_.GetFunctionalId();
      }
    }
    EXPECT_EQ(Run(key),!private_input);
    const auto& part=segments_.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,collapsed?value:"資料を");
    if(private_input)EXPECT_EQ(part.candidates_size(),1);
    else{
      ASSERT_EQ(part.candidates_size(),2);
      const auto& candidate=part.candidate(1);
      EXPECT_EQ(candidate.value,"資料を確認した上で設定した後で提出してください");
      EXPECT_EQ(candidate.effective_converted_segment_count(),collapsed?1:5);
      EXPECT_TRUE(candidate.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(bool(candidate.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),witnessed);
      EXPECT_TRUE(candidate.attributes&converter::Attribute::NO_LEARNING);
    }
  }
}

TEST_F(RekeyCorrectionTest, ProcedureWithSeparateObjectPreservesAllNativeWords) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),action=pos_.GetUnknownId();
  for(bool collapsed:{false,true})for(bool private_input:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("けんしょう","検証",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("せってい","設定",1300,nominal,nominal,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    context_.set_is_private_input(private_input);config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::CONVERSION;
    const std::string key="しりょうをかくにんしたうえでせっていをけんしょうしたあとでていしゅつしてくたさい";
    const std::string value="資料を確認した上で設定を検証した後で提出してくたさい";
    const std::array<std::array<std::string,4>,6> units{{
      {{"しりょうを","資料を","しりょう","資料"}},
      {{"かくにんしたうえで","確認した上で","かくにん","確認"}},
      {{"せっていを","設定を","せってい","設定"}},
      {{"けんしょうしたあとで","検証した後で","けんしょう","検証"}},
      {{"ていしゅつ","提出","ていしゅつ","提出"}},
      {{"してくたさい","してくたさい","",""}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){const auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);}
    }else for(size_t i=0;i<units.size();++i){
      const auto& u=units[i];auto* top=Add(u[0],u[1]);top->content_key=u[2];top->content_value=u[3];
      top->lid=(i==0||i==2)?nominal:action;top->rid=(i==0||i==2)?particle:pos_.GetFunctionalId();
    }
    EXPECT_EQ(Run(key),!private_input);
    const auto& part=segments_.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,collapsed?value:"資料を");
    if(private_input)EXPECT_EQ(part.candidates_size(),1);
    else{
      ASSERT_EQ(part.candidates_size(),2);const auto& result=part.candidate(1);
      EXPECT_EQ(result.value,"資料を確認した上で設定を検証した後で提出してください");
      EXPECT_EQ(result.effective_converted_segment_count(),collapsed?1:6);
      EXPECT_TRUE(result.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(result.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(result.attributes&converter::Attribute::NO_LEARNING);
    }
  }
}

TEST_F(RekeyCorrectionTest, ConditionalProcedureKeepsNativeCaseAndConnector) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),action=pos_.GetUnknownId();
  for(bool collapsed:{false,true})for(bool private_input:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("けんしょう","検証",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("せってい","設定",1300,nominal,nominal,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    context_.set_is_private_input(private_input);config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::CONVERSION;
    const std::string key="かくにんしたばあいはせっていをけんしょうしたのでていしゅつしてくたさい";
    const std::string value="確認した場合は設定を検証したので提出してくたさい";
    const std::array<std::array<std::string,4>,6> units{{
      {{"かくにんした","確認した","かくにん","確認"}},
      {{"ばあいは","場合は","ばあい","場合"}},
      {{"せっていを","設定を","せってい","設定"}},
      {{"けんしょうしたので","検証したので","けんしょう","検証"}},
      {{"ていしゅつ","提出","ていしゅつ","提出"}},
      {{"してくたさい","してくたさい","",""}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){const auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);}
    }else for(size_t i=0;i<units.size();++i){
      const auto& u=units[i];auto* top=Add(u[0],u[1]);top->content_key=u[2];top->content_value=u[3];
      top->lid=(i==1||i==2)?nominal:action;top->rid=(i==1||i==2)?particle:pos_.GetFunctionalId();
    }
    EXPECT_EQ(Run(key),!private_input);
    const auto& part=segments_.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,collapsed?value:"確認した");
    if(private_input)EXPECT_EQ(part.candidates_size(),1);
    else{
      ASSERT_EQ(part.candidates_size(),2);const auto& result=part.candidate(1);
      EXPECT_EQ(result.value,"確認した場合は設定を検証したので提出してください");
      EXPECT_EQ(result.effective_converted_segment_count(),collapsed?1:6);
      EXPECT_TRUE(result.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(result.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(result.attributes&converter::Attribute::NO_LEARNING);
    }
  }
}

TEST_F(RekeyCorrectionTest, InternalProcedureKeepsFinalGrammarAndIndependentObjects) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),action=pos_.GetUnknownId();
  for(bool collapsed:{false,true})for(bool private_input:{false,true})for(bool witnessed:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    if(witnessed){
      dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
      dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    }
    context_.set_is_private_input(private_input);
    config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::CONVERSION;
    const std::string key="かくにんしてかからしりょうをせっていしたううえでていしゅつします";
    const std::string value="確認してかから資料を設定したううえで提出します";
    const std::string corrected="確認してから資料を設定したうえで提出します";
    const std::array<std::array<std::string,4>,5> units{{
      {{"かくにんしてかから","確認してかから","かくにん","確認"}},
      {{"しりょうを","資料を","しりょう","資料"}},
      {{"せってい","設定","せってい","設定"}},
      {{"したううえで","したううえで","",""}},
      {{"ていしゅつします","提出します","ていしゅつ","提出"}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(auto& u:units){
        auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
    }else for(size_t i=0;i<units.size();++i){
      const auto& u=units[i];auto* top=Add(u[0],u[1]);
      top->content_key=u[2];top->content_value=u[3];
      top->lid=i==1?nominal:action;top->rid=i==1?particle:pos_.GetFunctionalId();
    }
    Run(key);
    const auto& first=segments_.conversion_segment(0);
    EXPECT_EQ(first.candidate(0).value,collapsed?value:units[0][1]);
    size_t count=0;
    for(const auto& c:first.candidates())if(c->value==corrected){
      ++count;EXPECT_EQ(c->effective_converted_segment_count(),collapsed?1:5);
      EXPECT_TRUE(c->ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(c->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(c->attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_EQ(count,private_input||!witnessed?0:1);
  }
}

TEST_F(RekeyCorrectionTest, NativeInternalProcedurePreviewAndIndependentFinalRepair) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),action=pos_.GetUnknownId();
  for(bool collapsed:{false,true})for(bool compound:{false,true})for(bool private_input:{false,true})for(bool witnessed:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    if(witnessed){
      dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
      dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    }
    context_.set_is_private_input(private_input);
    config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::CONVERSION;
    const std::string tail=compound?"してくたさい":"しませんでした";
    const std::string end=compound?"してください":"しませんでした";
    const std::string key="かくにんしたうえでせっていしてかからしりょうをていしゅつ"+tail;
    const std::string value="確認した上で設定してかから資料を提出"+tail;
    const std::string corrected="確認した上で設定してから資料を提出"+end;
    const std::array<std::array<std::string,4>,5> units{{
      {{"かくにんしたうえで","確認した上で","かくにん","確認"}},
      {{"せっていしてかから","設定してかから","せってい","設定"}},
      {{"しりょうを","資料を","しりょう","資料"}},
      {{"ていしゅつ","提出","ていしゅつ","提出"}},
      {{tail,tail,"",""}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(auto& u:units){
        auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
    }else for(size_t i=0;i<units.size();++i){
      const auto& u=units[i];auto* top=Add(u[0],u[1]);
      top->content_key=u[2];top->content_value=u[3];
      top->lid=i==2?nominal:action;top->rid=i==2?particle:pos_.GetFunctionalId();
    }
    Run(key);
    const auto& first=segments_.conversion_segment(0);
    EXPECT_EQ(first.candidate(0).value,collapsed?value:units[0][1]);
    size_t count=0;
    for(const auto& c:first.candidates())if(c->value==corrected){
      ++count;
      EXPECT_EQ(c->key,key);
      EXPECT_EQ(c->effective_converted_segment_count(),collapsed?1:5);
      EXPECT_TRUE(c->ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(bool(c->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!compound);
      EXPECT_TRUE(c->attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_EQ(count,private_input||!witnessed?0:1)<<collapsed<<compound<<private_input<<witnessed;
  }
}

TEST_F(RekeyCorrectionTest, NativeProcedureKeepsConvertedConnectorSpellings) {
  const auto action=pos_.GetUnknownId(),nominal=pos_.GetGeneralNounId();
  for(bool collapsed:{false,true})for(bool private_input:{false,true}){
    segments_.Clear();dictionary_.extra_tokens.clear();
    dictionary_.extra_tokens.emplace_back("せってい","設定",2300,action,action,dictionary::Token::NONE);
    context_.set_is_private_input(private_input);
    config_.set_rekey_correction_level(4);
    options_.request_type=RequestType::SUGGESTION;
    const std::string key="かくにんしたうえでせっていしたあとでていしゅつしておいてくだ";
    const std::string value="確認した上で設定した後で提出しておいてくだ";
    const std::array<std::array<std::string,4>,6> units{{
      {{"かくにんした","確認した","かくにん","確認"}},
      {{"うえで","上で","うえ","上"}},
      {{"せっていした","設定した","せってい","設定"}},
      {{"あとで","後で","あと","後"}},
      {{"ていしゅつ","提出","ていしゅつ","提出"}},
      {{"しておいてくだ","しておいてくだ","",""}}}};
    if(collapsed){
      auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto len=converter::EncodeLengths(u[0].size(),u[1].size(),u[2].size(),u[3].size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
    }else for(const auto& u:units){
      auto* top=Add(u[0],u[1]);top->content_key=u[2];top->content_value=u[3];
      top->lid=nominal;top->rid=pos_.GetFunctionalId();
    }
    EXPECT_EQ(Run(key),!private_input);
    const auto& part=segments_.conversion_segment(segments_.conversion_segments_size()-1);
    EXPECT_EQ(part.candidate(0).value,collapsed?value:"しておいてくだ");
    if(private_input)EXPECT_EQ(part.candidates_size(),1);
    else{
      ASSERT_EQ(part.candidates_size(),2);
      EXPECT_EQ(part.candidate(1).value,collapsed?value+"さい":"しておいてください");
      EXPECT_EQ(part.candidate(1).description,"Rekey 予測");
      EXPECT_TRUE(part.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(part.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }
  }
}

TEST_F(RekeyCorrectionTest, TechnicalWorkPredictionPreservesExactNativeTerms) {
  const std::string term="ふぉーてぃげーと", value="FortiGate", head="かくにん", stem="確認";
  const auto nominal_pos=pos_.GetGeneralNounId(),particle_pos=pos_.GetAdverbSegmentSuffixId();
  for(bool collapsed:{false,true})for(bool merged:{false,true})for(bool with_noun:{false,true})
   for(int mode=0;mode<12;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(mode!=2);
    request_.set_rekey_app_style(mode==3?2:0);
    context_.set_is_private_input(mode==4);
    options_.request_type=mode==5?RequestType::CONVERSION:RequestType::SUGGESTION;
    if(mode!=7)dictionary_.extra_tokens.emplace_back("を","を",100,particle_pos,particle_pos,dictionary::Token::NONE);
    if(mode!=8)dictionary_.extra_tokens.emplace_back("せってい","設定",1300,nominal_pos,nominal_pos,dictionary::Token::NONE);
    std::string technical=mode==6?"Unknown":value;
    const std::string marker=with_noun?"の":"を";
    const std::string tail=mode==9?"してかられんらくします":"してかられんらくし";
    const std::string native_head=mode==10?"確任":stem;
    const std::string key=term+marker+(with_noun?"せっていを":"")+head+tail;
    const std::string shown=technical+marker+(with_noun?"設定を":"")+native_head+tail;
    struct Unit{std::string k,v,ck,cv;};
    std::vector<Unit> units;
    if(merged)units.push_back({term+marker,technical+marker,term,technical});
    else{units.push_back({term,technical,term,technical});units.push_back({marker,marker,marker,marker});}
    if(with_noun)units.push_back({"せっていを","設定を","せってい","設定"});
    units.push_back({head,native_head,head,native_head});
    units.push_back({tail,tail,tail,tail});
    if(collapsed){
      auto* top=Add(key,shown);top->lid=nominal_pos;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto len=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
      if(mode==11)top->attributes|=converter::Attribute::USER_DICTIONARY;
    }else{
      for(const auto& u:units){
        auto* top=Add(u.k,u.v);top->content_key=u.ck;top->content_value=u.cv;
        top->lid=top->rid=nominal_pos;
        if(mode==11&&u.ck==term)top->attributes|=converter::Attribute::USER_DICTIONARY;
      }
    }
    const bool valid=mode==0||(mode==8&&!with_noun);
    EXPECT_EQ(Run(key),valid)<<collapsed<<"/"<<merged<<"/"<<with_noun<<"/"<<mode;
    const auto& last=segments_.conversion_segment(segments_.conversion_segments_size()-1);
    EXPECT_EQ(last.candidate(0).value,collapsed?shown:tail);
    if(valid){
      ASSERT_EQ(last.candidates_size(),2);
      const std::string target=collapsed?technical+marker+(with_noun?"設定を":"")+stem+"してから連絡します":"してから連絡します";
      EXPECT_EQ(last.candidate(1).value,target);
      EXPECT_EQ(last.candidate(1).effective_converted_segment_count(),1);
      EXPECT_EQ(last.candidate(1).description,"Rekey 予測");
      EXPECT_TRUE(last.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(last.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(last.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(last.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, NoProjectionAcrossAnUnverifiedPrefix) {
  config_.set_rekey_correction_level(3);
  auto* front = Add("かくにん", "確任");
  Add("おねがいします", "お願いします");
  EXPECT_FALSE(Run("かくにんおねがいします"));
  front->value = "確認";
  segments_.mutable_conversion_segment(0)->set_segment_type(Segment::FIXED_VALUE);
  EXPECT_FALSE(Run("かくにんおねがいします"));
  EXPECT_EQ(segments_.conversion_segment(1).candidates_size(), 1);
}

TEST_F(RekeyCorrectionTest, ExplicitStandaloneMissingWorkStemDoesNotPreview) {
  const std::string key="ていゅつ";  // one missing interior kana
  Add(key,key);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type=RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  context_.set_input_field_type(commands::Context::NORMAL);
  ASSERT_TRUE(Run(key));
  const auto& segment=segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(),2);
  EXPECT_EQ(segment.candidate(0).value,key);
  EXPECT_EQ(segment.candidate(1).value,"提出");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(segment.candidate(1).attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(segment.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
}

TEST_F(RekeyCorrectionTest, StrongReadingRepairCanSpanNativeSegments) {
  const std::string key = "おせわになております";
  Add("おせわになて", "お世話に名手");
  Add("おります", "おります");
  config_.set_rekey_correction_level(2);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(3);
  options_.request_type = RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type = RequestType::CONVERSION;
  auto* protected_alt = segments_.mutable_conversion_segment(0)->add_candidate();
  protected_alt->attributes = converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));
  protected_alt->attributes = 0;
  ASSERT_TRUE(Run(key));
  EXPECT_FALSE(Run(key));
  ASSERT_EQ(segments_.conversion_segments_size(), 2);
  const auto& first = segments_.conversion_segment(0);
  EXPECT_EQ(first.candidate(0).value, "お世話に名手");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value, "おります");
  const auto& repair = first.candidate(1);
  EXPECT_EQ(repair.key, key);
  EXPECT_EQ(repair.value, "お世話になっております");
  EXPECT_EQ(repair.effective_converted_segment_count(), 2);
  EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, MaximumRepairsMultipleSlipsOnlyOnExplicitConvert) {
  const std::string key = "おせわになておりります";
  Add(key, key);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  options_.request_type = RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type = RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  context_.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(Run(key));
  context_.set_input_field_type(commands::Context::NORMAL);
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(0);
  EXPECT_EQ(segment.candidate(0).value, key);
  EXPECT_EQ(segment.candidate(1).value, "お世話になっております");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
}

TEST_F(RekeyCorrectionTest, MissingDakutenPreviewKeepsOriginalUntilChosen) {
  constexpr absl::string_view key = "かくにんしてくたさい";
  Add(key, "確認してくたさい");
  config_.set_rekey_correction_level(3);
  ASSERT_TRUE(Run(key));
  EXPECT_FALSE(segments_.conversion_segment(0).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add(key, "確認してくたさい");
  config_.set_rekey_correction_level(4);
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, "確認してくたさい");
  const auto& repair = segment.candidate(1);
  EXPECT_EQ(repair.key, key);
  EXPECT_EQ(repair.value, "確認してください");
  EXPECT_TRUE(repair.ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_EQ(repair.attributes & converter::Attribute::NO_LEARNING,
            converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, RepeatedShiInPoliteEndingRequiresMaximum) {
  constexpr absl::string_view key = "かくにんしましす";
  constexpr absl::string_view raw = "確認しましす";
  Add(key, raw);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, raw);
  const auto& repair = segment.candidate(1);
  EXPECT_EQ(repair.key, key);
  EXPECT_EQ(repair.value, "確認します");
  EXPECT_TRUE(repair.ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, ExtendedPoliteAuxiliaryKeepsNegationAndOriginal) {
  config_.set_rekey_correction_level(4);
  Add("かくにんしていただけまますか", "確認していただけまますか");
  ASSERT_TRUE(Run("かくにんしていただけまますか"));
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, "確認していただけまますか");
  EXPECT_EQ(segment.candidate(1).value, "確認していただけますか");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(segment.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  segments_.Clear();
  Add("かくにんしていただけせんか", "確認していただけせんか");
  ASSERT_TRUE(Run("かくにんしていただけせんか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(1).value,
            "確認していただけませんか");
  for (const auto input : {"かくにんしていただけませんか", "かくにんしていただけま",
                           "ぐふわりしていただけまますか"}) {
    segments_.Clear();
    Add(input,input);
    EXPECT_FALSE(Run(input));
  }
}

TEST_F(RekeyCorrectionTest, FormalRequestFamiliesKeepNativeHeadAndNegation) {
  config_.set_rekey_correction_level(4);
  constexpr absl::string_view key = "ごかくにんいただけないでしょか";
  Add(key, "ご確認いただけないでしょか");
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(),2);
  EXPECT_EQ(segment.candidate(0).value,"ご確認いただけないでしょか");
  EXPECT_EQ(segment.candidate(1).value,"ご確認いただけないでしょうか");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(segment.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(segment.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  constexpr absl::string_view object = "しりょうをかくにんしておいてくたさい";
  Add("しりょうを","資料を");
  Add("かくにんして","確認して");
  Add("おいてくたさい","おいてくたさい");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(object));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run(object));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  const auto& repair=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repair.effective_converted_segment_count(),2);
  EXPECT_EQ(repair.value,"確認しておいてください");
  EXPECT_TRUE(repair.ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  constexpr absl::string_view ambiguous = "かくにんしていただけますでしょか";
  Add(ambiguous,"確認書していただけますでしょか");
  ASSERT_TRUE(Run(ambiguous));
  EXPECT_FALSE(segments_.conversion_segment(0).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
}

TEST_F(RekeyCorrectionTest, HonorificRequestsPreserveObjectAndNativeHead) {
  config_.set_rekey_correction_level(4);
  for (const auto typo : {"くたさい", "くだい", "くさだい", "くだささい",
                          "くください", "くだださい"}) {
    segments_.Clear();
    const std::string key = std::string("ごかくにん") + typo;
    const std::string original = std::string("ご確認") + typo;
    Add(key,original);
    ASSERT_TRUE(Run(key)) << typo;
    const auto& s=segments_.conversion_segment(0);
    EXPECT_EQ(s.candidate(0).value,original);
    EXPECT_EQ(s.candidate(1).value,"ご確認ください");
    EXPECT_TRUE(s.candidate(1).ranking_constraints &
                converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(s.candidate(1).ranking_constraints &
                converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(s.candidate(1).attributes & converter::Attribute::NO_LEARNING);
    segments_.Clear();
    Add("しりょうを","資料を");
    Add("ごかくにん","ご確認");
    Add(typo,typo);
    ASSERT_TRUE(Run(std::string("しりょうを") + key));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    const auto& repair=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(repair.value,"ご確認ください");
    EXPECT_EQ(repair.effective_converted_segment_count(),2);
    EXPECT_TRUE(repair.ranking_constraints &
                converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("ごかくにん","ご確認");
  Add("いただけないでしょか","いただけないでしょか");
  ASSERT_TRUE(Run("しりょうをごかくにんいただけないでしょか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  const auto& repair=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repair.value,"ご確認いただけないでしょうか");
  EXPECT_TRUE(repair.ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("ごかくにん","ご確認書");
  Add("くだい","くだい");
  EXPECT_FALSE(Run("しりょうをごかくにんくだい"));
  for (const auto tail : {"ください","くださ"}) {
    segments_.Clear();
    Add("しりょうを","資料を");
    Add("ごかくにん","ご確認");
    Add(tail,tail);
    EXPECT_FALSE(Run(std::string("しりょうをごかくにん")+tail));
  }
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("ごかくにん","ご確認");
  Add("くだい","くだい");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをごかくにんくだい"));
}

TEST_F(RekeyCorrectionTest, StandaloneAndLongLexicalRepairIsExplicitOnly) {
  config_.set_rekey_correction_level(4);
  constexpr absl::string_view reading = "かくんに";
  constexpr absl::string_view ending = "していただけませんか";
  Add(reading, reading);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(reading));
  config_.set_rekey_correction_level(4);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(reading));
  context_.set_is_private_input(false);
  options_.request_type = RequestType::SUGGESTION;
  EXPECT_FALSE(Run(reading));
  options_.request_type = RequestType::CONVERSION;
  ASSERT_TRUE(Run(reading));
  const auto& single = segments_.conversion_segment(0);
  ASSERT_EQ(single.candidates_size(), 2);
  EXPECT_EQ(single.candidate(0).value, reading);
  EXPECT_EQ(single.candidate(1).value, "確認");
  EXPECT_TRUE(single.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(single.candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(single.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add(reading, reading);
  Add(ending, ending);
  const std::string full = std::string(reading) + std::string(ending);
  ASSERT_TRUE(Run(full));
  const auto& first = segments_.conversion_segment(0);
  ASSERT_EQ(first.candidates_size(), 2);
  EXPECT_EQ(first.candidate(0).value, reading);
  EXPECT_EQ(first.candidate(1).value, "確認していただけませんか");
  EXPECT_EQ(first.candidate(1).effective_converted_segment_count(), 2);
  EXPECT_TRUE(first.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(first.candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value, ending);
  segments_.Clear();
  Add("かくにん", "確認");
  EXPECT_FALSE(Run("かくにん"));
}

TEST_F(RekeyCorrectionTest, MissingInteriorActionKanaIsExplicitOnly) {
  constexpr absl::string_view stem = "かにん";
  constexpr absl::string_view ending = "していただけますか";
  std::string key=std::string(stem)+std::string(ending);
  config_.set_rekey_correction_level(3);
  Add(stem,stem);
  Add(ending,ending);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type=RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run(key));
  const auto& first=segments_.conversion_segment(0);
  ASSERT_EQ(first.candidates_size(),2);
  EXPECT_EQ(first.candidate(0).value,stem);
  EXPECT_EQ(first.candidate(1).value,"確認していただけますか");
  EXPECT_EQ(first.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(first.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(first.candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(first.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add(stem,stem);
  EXPECT_FALSE(Run(stem));
}
TEST_F(RekeyCorrectionTest, BareVowelInBusinessStemIsExplicitOnly) {
  constexpr absl::string_view stem="かうにん";
  constexpr absl::string_view ending="していただけますか";
  const std::string key=std::string(stem)+std::string(ending);
  Add(stem,stem);
  Add(ending,ending);
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type=RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run(key));
  const auto& seg=segments_.conversion_segment(0);
  EXPECT_EQ(seg.candidate(0).value,stem);
  EXPECT_EQ(seg.candidate(1).value,"確認していただけますか");
  EXPECT_EQ(seg.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(seg.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(seg.candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(seg.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add(stem,stem);
  Add(ending,ending);
  ASSERT_TRUE(Run(std::string("しりょうを")+key));
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  const auto& repair=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repair.value,"確認していただけますか");
  EXPECT_FALSE(repair.ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add(stem,"買う人");
  Add(ending,ending);
  EXPECT_FALSE(Run(std::string("しりょうを")+key));
  segments_.Clear();
  Add(stem,stem);
  // Standalone missing-work-stem repair is now explicitly selectable at
  // maximum strength. Keep the original top and all live/privacy guards.
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(stem));
  config_.set_rekey_correction_level(4);
  options_.request_type=RequestType::SUGGESTION;
  EXPECT_FALSE(Run(stem));
  options_.request_type=RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(stem));
  context_.set_is_private_input(false);
  ASSERT_TRUE(Run(stem));
  const auto& standalone=segments_.conversion_segment(0);
  ASSERT_EQ(standalone.candidates_size(),2);
  EXPECT_EQ(standalone.candidate(0).value,stem);
  EXPECT_EQ(standalone.candidate(1).value,"確認");
  EXPECT_TRUE(standalone.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(standalone.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(standalone.candidate(1).attributes&converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, ShortPoliteEndingIsNotACompletionOrGeneralEdit) {
  config_.set_rekey_correction_level(4);
  for (const auto input : {"かくにんします", "かくにんしまし",
                           "かくにんしましあす", "ぐふわりしましす"}) {
    SCOPED_TRACE(input);
    segments_.Clear();
    Add(input, input);
    EXPECT_FALSE(Run(input));
  }
}

TEST_F(RekeyCorrectionTest, MissingActionKanaAfterObjectKeepsOriginalObject) {
  config_.set_rekey_correction_level(4);
  constexpr absl::string_view reading="しりょうをかにんしていただけますか";
  Add("しりょうを","資料を");
  Add("かにん","かにん");
  Add("していただけますか","していただけますか");
  ASSERT_TRUE(Run(reading));
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  const auto& action=segments_.conversion_segment(1);
  ASSERT_EQ(action.candidates_size(),2);
  EXPECT_EQ(action.candidate(0).value,"かにん");
  EXPECT_EQ(action.candidate(1).value,"確認していただけますか");
  EXPECT_EQ(action.candidate(1).key,"かにんしていただけますか");
  EXPECT_EQ(action.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(action.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(action.candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(action.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("かにん","加人");
  Add("していただけますか","していただけますか");
  EXPECT_FALSE(Run(reading));
  segments_.Clear();
  Add("しりょうを","資料を")->attributes |= converter::Attribute::USER_DICTIONARY;
  Add("かにん","かにん");
  Add("していただけますか","していただけますか");
  EXPECT_FALSE(Run(reading));
}
TEST_F(RekeyCorrectionTest, MaximumPreservesObjectsAndOnlyCoversAction) {
  const std::string key = "きのうのせっていをかくにんしてくたさい";
  Add("きのうの", "昨日の");
  Add("せっていを", "設定を");
  Add("かくにんして", "確認して");
  Add("くたさい", "くたさい");
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  options_.request_type = RequestType::SUGGESTION;
  EXPECT_FALSE(Run(key));
  options_.request_type = RequestType::CONVERSION;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run(key));
  context_.set_is_private_input(false);
  context_.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(Run(key));
  context_.set_input_field_type(commands::Context::NORMAL);
  auto* alternative = segments_.mutable_conversion_segment(1)->add_candidate();
  alternative->attributes = converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));
  alternative->attributes = converter::Attribute::NO_MODIFICATION;
  EXPECT_FALSE(Run(key));
  alternative->attributes = 0;
  ASSERT_TRUE(Run(key));
  EXPECT_FALSE(Run(key));
  ASSERT_EQ(segments_.conversion_segments_size(), 4);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value, "昨日の");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value, "設定を");
  EXPECT_EQ(segments_.conversion_segment(3).candidate(0).value, "くたさい");
  const auto& segment = segments_.conversion_segment(2);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(0).value, "確認して");
  const auto& repair = segment.candidate(1);
  EXPECT_EQ(repair.key, "かくにんしてくたさい");
  EXPECT_EQ(repair.value, "確認してください");
  EXPECT_EQ(repair.effective_converted_segment_count(), 2);
  EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(repair.ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
}

TEST_F(RekeyCorrectionTest, LastNativeObjectKeepsEarlierClausesVerbatim) {
  config_.set_rekey_correction_level(4);
  const std::string key="ろぐをしゅとくしてしりょうをかくにんしてくたさい";
  auto* first=Add("ろぐを","ログを");
  Add("しゅとくして","取得して");
  auto* object=Add("しりょうを","資料を");
  auto* action=Add("かくにんして","確認して");
  Add("くたさい","くたさい");
  object->value="資料";
  EXPECT_FALSE(Run(key));  // Native final object was not verified.
  object->value="資料を";
  action->key="かくにん";
  EXPECT_FALSE(Run(key));  // Exact native segment keys are required.
  action->key="かくにんして";
  first->attributes=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));
  first->attributes=0;
  config_.set_rekey_correction_level(3);
  EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);
  ASSERT_TRUE(Run(key));
  for(size_t i=0;i<3;++i)
    EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"ログを");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"取得して");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(0).value,"資料を");
  const auto& repaired=segments_.conversion_segment(3);
  ASSERT_EQ(repaired.candidates_size(),2);
  EXPECT_EQ(repaired.candidate(0).value,"確認して");
  EXPECT_EQ(repaired.candidate(1).key,"かくにんしてくたさい");
  EXPECT_EQ(repaired.candidate(1).value,"確認してください");
  EXPECT_EQ(repaired.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(repaired.candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(repaired.candidate(1).ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.candidate(1).attributes & converter::Attribute::NO_LEARNING);
}
TEST_F(RekeyCorrectionTest, MaximumRejectsUnverifiedOrCorrectNativeAction) {
  config_.set_rekey_correction_level(4);
  const std::string key = "しりょうをていしゅつしてくたさい";
  auto* object = Add("しりょうを", "資料を");
  auto* verb = Add("ていしゅつ", "提出");
  auto* tail = Add("してくたさい", "してください");
  EXPECT_FALSE(Run(key));  // Already the native surface across segments.
  tail->value = "してくたさい";
  verb->value = "ていしゅつ";
  EXPECT_FALSE(Run(key));  // No verified kanji stem.
  verb->value = "提出者";
  EXPECT_FALSE(Run(key));  // A common prefix is not enough.
  verb->value = "提出";
  object->value = "資料";
  EXPECT_FALSE(Run(key));  // Missing native particle.
  object->value = "資料を";
  verb->key = "ていしゅ";
  EXPECT_FALSE(Run(key));  // Native action reading does not match.
  verb->key = "ていしゅつ";
  ASSERT_TRUE(Run(key));
  const auto& segment = segments_.conversion_segment(1);
  ASSERT_EQ(segment.candidates_size(), 2);
  EXPECT_EQ(segment.candidate(1).value, "提出してください");
}

TEST_F(RekeyCorrectionTest, NativeHonorificRequestsKeepNativeHeadAndObject) {
  config_.set_rekey_correction_level(4);
  Add("おしらせ", "お知らせ");
  Add("くたさい", "くたさい");
  ASSERT_TRUE(Run("おしらせくたさい"));
  const auto& direct=segments_.conversion_segment(1);
  ASSERT_EQ(direct.candidates_size(),2);
  EXPECT_EQ(direct.candidate(0).value,"くたさい");
  EXPECT_EQ(direct.candidate(1).value,"ください");
  EXPECT_TRUE(direct.candidate(1).ranking_constraints &
              converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(direct.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(direct.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("おおくり","お送り");
  Add("いただけまませんか","いただけまませんか");
  const std::string reading="しりょうをおおくりいただけまませんか";
  ASSERT_TRUE(Run(reading));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  const auto& action=segments_.conversion_segment(1);
  ASSERT_EQ(action.candidates_size(),2);
  EXPECT_EQ(action.candidate(1).value,"お送りいただけませんか");
  EXPECT_EQ(action.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(action.candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("しりょうを","資料を");
  Add("おおくり","お送り状");
  Add("いただけまませんか","いただけまませんか");
  EXPECT_FALSE(Run(reading)); // longer native compound is not a witness.
  segments_.Clear();
  Add("しりょうを","資料を")->attributes=converter::Attribute::USER_DICTIONARY;
  Add("おおくり","お送り");
  Add("いただけまませんか","いただけまませんか");
  EXPECT_FALSE(Run(reading));
  segments_.Clear();
  Add("おしらせ","お知らせ");
  Add("くたさい","区多才");
  ASSERT_TRUE(Run("おしらせくたさい"));
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("おしらせ","お知らせ");
  Add("くたさい","くたさい");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おしらせくたさい"));
}

TEST_F(RekeyCorrectionTest, NativeTeFormRecoveryMergedAndSplitPreview) {
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  auto* verb=Add("おくって","送って");
  verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
  Add("いただけまま","いただけまま");Add("せんか","せんか");
  ASSERT_TRUE(Run("しりょうをおくっていただけまませんか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送って");
  const auto& tail=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(tail.value,"いただけませんか");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  verb=Add("よん","読ん");verb->lid=verb->rid=pos_.GetWeakCompoundVerbSuffixId();
  auto* connector=Add("で","で");connector->lid=connector->rid=pos_.GetVerbSuffixId();
  Add("くたさい","くたさい");
  ASSERT_TRUE(Run("よんでくたさい"));
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"ください");
  EXPECT_TRUE(segments_.conversion_segment(2).candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  auto* noun=Add("かいぎ","会議");noun->lid=noun->rid=pos_.GetGeneralNounId();
  connector=Add("で","で");connector->lid=connector->rid=pos_.GetVerbSuffixId();
  Add("くたさい","くたさい");
  EXPECT_FALSE(Run("かいぎでくたさい"));
}
TEST_F(RekeyCorrectionTest, NativeSeparatedOmissionsPreserveVerbAndQuestion) {
  config_.set_rekey_correction_level(4);
  for(const auto& [good,bad]:std::array<std::array<std::string_view,2>,4>{{
      {"いただけますでしょうか","いただますでしょか"},
      {"いただけないでしょうか","いたけないでしょか"},
      {"おいていただけますでしょうか","おいていただますでしょか"},
      {"いただいてもよろしいでしょうか","いただいもよろしいでしょか"},
  }}){
    segments_.Clear();
    Add("しりょうを","資料を");
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("しりょうをおくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(2).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
  }
  segments_.Clear();
  auto* noun=Add("かいぎ","会議");noun->lid=noun->rid=pos_.GetGeneralNounId();
  auto* link=Add("で","で");link->lid=link->rid=pos_.GetVerbSuffixId();
  Add("いただますでしょか","いただますでしょか");
  EXPECT_FALSE(Run("かいぎでいただますでしょか"));
}

TEST_F(RekeyCorrectionTest, NativeCompoundFormalClosingPreviewWithUnchangedHead) {
  config_.set_rekey_correction_level(4);
  for(const auto& [good,bad]:std::array<std::array<std::string_view,2>,4>{{
      {"いただけますでしょうか","いたたけますでしょか"},
      {"いただけないでしょうか","いたたけないでしょか"},
      {"おいていただけますでしょうか","おいていたたけますでしょか"},
      {"みていただけますでしょうか","みていたたけますでしょか"},
  }}){
    segments_.Clear();
    Add("しりょうを","資料を");
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("しりょうをおくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(2).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
  }
  auto split=[&](bool noun){
    segments_.Clear();
    auto* verb=Add("よん","読ん");
    verb->lid=verb->rid=noun?pos_.GetGeneralNounId():pos_.GetWeakCompoundVerbSuffixId();
    auto* link=Add("で","で");link->lid=link->rid=pos_.GetVerbSuffixId();
    Add("いたたけます","いたたけます");Add("でしょか","でしょか");
  };
  split(false);
  ASSERT_TRUE(Run("よんでいたたけますでしょか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読ん");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"いただけますでしょうか");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).effective_converted_segment_count(),2);
  split(true);EXPECT_FALSE(Run("よんでいたたけますでしょか"));
  split(false);context_.set_is_private_input(true);EXPECT_FALSE(Run("よんでいたたけますでしょか"));
}

TEST_F(RekeyCorrectionTest, NativeTeRequestNearEdgeOmissionExplicitOnly) {
  config_.set_rekey_correction_level(4);
  const auto setup = [&](const char* typed,bool verb) {
    Add("しりょうを","資料を");
    auto* head=Add("おくって","送って");
    head->lid=verb?pos_.GetWeakCompoundVerbSuffixId():pos_.GetGeneralNounId();
    head->rid=verb?pos_.GetTeSuffixId():pos_.GetGeneralNounId();
    Add(typed,typed);
  };
  for(const auto& [typed,want]:{std::pair{"いだけますか","いただけますか"},
       {"いただけまか","いただけますか"},{"おていただけますか","おいていただけますか"}}){
    segments_.Clear();setup(typed,true);
    ASSERT_TRUE(Run(std::string("しりょうをおくって")+typed))<<typed;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送って");
    const auto& target=segments_.conversion_segment(2);
    EXPECT_EQ(target.candidate(0).value,typed);
    ASSERT_GE(target.candidates_size(),2);
    EXPECT_EQ(target.candidate(1).value,want);
    EXPECT_TRUE(target.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(target.candidate(1).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_FALSE(target.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  for(const char* typed:{"いただけますか","いただけます","ただけますか","おいてもらえまか"}){
    segments_.Clear();setup(typed,true);
    EXPECT_FALSE(Run(std::string("しりょうをおくって")+typed))<<typed;
  }
  segments_.Clear();setup("いだけますか",false);
  EXPECT_FALSE(Run("しりょうをおくっていだけますか"));
  segments_.Clear();setup("いだけますか",true);
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをおくっていだけますか"));
}

TEST_F(RekeyCorrectionTest, NativeTeReceiptPreparationProgressAndPermission) {
  config_.set_rekey_correction_level(4);
  for(const auto& [good,bad]:std::array<std::array<std::string_view,2>,16>{{
    {"いただいております","いただいておりります"},
    {"いただいていました","いただいていまました"},
    {"いただいていません","いただいていまません"},
    {"いただいてもよろしいでしょうか","いただいてもよろろしいでしょうか"},
    {"いただきたいです","いただききたいです"},
    {"いただけるとありがたいです","いただけるとありががたいです"},
    {"おくひつようがあります","おくひつようがありります"},
    {"おくひつようはありません","おくひつようはありりません"},
    {"おくことができます","おくことができきます"},
    {"おくことができません","おくことができきません"},
    {"いくよていです","いくよてていです"},
    {"いきたいとおもいます","いきたいとおももいます"},
    {"いるところです","いるとところです"},
    {"いるさいちゅうです","いるさいちゅううです"},
    {"もよろしいでしょうか","もよろろしいでしょうか"},
    {"もかまいませんか","もかままいませんか"},
  }}){
    segments_.Clear();
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("おくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
    bool preview=false;EXPECT_FALSE(rekey::RepairTeFormAuxiliary(good,good,&preview));
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(bad,"別の読み",&preview));
  }
  segments_.Clear();
  auto* verb=Add("よん","読ん");verb->lid=verb->rid=pos_.GetWeakCompoundVerbSuffixId();
  auto* connector=Add("で","で");connector->lid=connector->rid=pos_.GetVerbSuffixId();
  Add("おくひつようがありります","おくひつようがありります");
  ASSERT_TRUE(Run("よんでおくひつようがありります"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読ん");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"おくひつようがあります");
}
TEST_F(RekeyCorrectionTest, NativeTePreparationTrialAndPrerequisite) {
  config_.set_rekey_correction_level(4);
  for (const auto& [good,bad] : std::vector<std::pair<std::string_view,std::string_view>>{
    {"おかなければなりません","おかなければばなりません"},
    {"おかなければなりません","おかなけれなりません"},
    {"おかなければいけません","おかなければばいけません"},
    {"おかなければいけません","おかなけれいけません"},
    {"おかなくてはいけません","おかなくてははいけません"},
    {"おかなくてはいけません","おかなくていけません"},
    {"おかなくてもだいじょうぶです","おかなくてもだいいじょうぶです"},
    {"おかなくてもだいじょうぶです","おかなくてもだじょうぶです"},
    {"おかないほうがよいです","おかないほううがよいです"},
    {"おかないほうがよいです","おかないほがよいです"},
    {"みないとわかりません","みないとわかかりません"},
    {"みないとわかりません","みないとわりません"},
    {"みなければわかりません","みなければわわかりません"},
    {"みなければわかりません","みなければかりません"},
    {"みたところもんだいありませんでした","みたところもんだいいありませんでした"},
    {"みたところもんだいありませんでした","みたところもんだありませんでした"},
    {"みたところかいぜんしました","みたところかいいぜんしました"},
    {"みたところかいぜんしました","みたところかぜんしました"},
    {"みたところかわりませんでした","みたところかわりりませんでした"},
    {"みたところかわりませんでした","みたところかわませんでした"},
    {"からでないとわかりません","からでないとわわかりません"},
    {"からでないとわかりません","からでないとかりません"},
    {"からでないとできません","からでないととできません"},
    {"からでないとできません","からでないできません"},
    {"からでなければはんだんできません","からでなければはんんだんできません"},
    {"からでなければはんだんできません","からでなければはだんできません"},
    {"おいたほうがよいでしょうか","おいたほうがよよいでしょうか"},
    {"おいたほうがよいでしょうか","おいたほうがいでしょうか"},
    {"おいたほうがよいです","おいたほうががよいです"},
    {"おいたほうがよいです","おいたほうよいです"},
    {"みたほうがよいでしょうか","みたほうがよいいでしょうか"},
    {"みたほうがよいでしょうか","みたほうがよでしょうか"},
    {"みてもよろしいでしょうか","みてもよろしいいでしょうか"},
    {"みてもよろしいでしょうか","みてもよろしでしょうか"},
    {"みてもかまいませんか","みてもかまいいませんか"},
    {"みてもかまいませんか","みてもかまませんか"},
  }){
    segments_.Clear();
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("おくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
    bool preview=false;
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(good,good,&preview));
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(bad,"別の読み",&preview));
  }
}
TEST_F(RekeyCorrectionTest, NativeTeCasualRequestsPreserveStyleAndRepeatOnly) {
  config_.set_rekey_correction_level(4);
  for (const auto& [good,bad] : std::vector<std::pair<std::string_view,std::string_view>>{
    {"もらえるかな","もらええるかな"},
    {"もらえないかな","もらええないかな"},
    {"くれるかな","くれるるかな"},
    {"くれないかな","くれなないかな"},
    {"もらってもいいかな","もらっってもいいかな"},
    {"もらってもいいですか","もらっってもいいですか"},
    {"もらってもだいじょうぶですか","もらっってもだいじょうぶですか"},
    {"おいてもらえるかな","おいててもらえるかな"},
    {"おいてもらえないかな","おいててもらえないかな"},
    {"おいてくれるかな","おいててくれるかな"},
    {"おいてくれないかな","おいててくれないかな"},
    {"おいてもらえますか","おいててもらえますか"},
    {"おいてもらえませんか","おいててもらえませんか"},
    {"おいてもらってもいいですか","おいててもらってもいいですか"},
    {"みてもらえるかな","みてももらえるかな"},
    {"みてもらえないかな","みてももらえないかな"},
    {"みてくれるかな","みてくくれるかな"},
    {"みてくれないかな","みてくくれないかな"},
    {"みてもらえますか","みてももらえますか"},
    {"みてもらえませんか","みてももらえませんか"},
    {"もらえたらうれしいです","もらええたらうれしいです"},
    {"くれたらうれしいです","くれたたらうれしいです"},
    {"もらえるとありがたいです","もらええるとありがたいです"},
    {"くれるとありがたいです","くれるるとありがたいです"},
    {"もらってからでいいですか","もらっってからでいいですか"},
    {"もらってからでだいじょうぶですか","もらっってからでだいじょうぶですか"},
    {"おいてくれるとたすかります","おいててくれるとたすかります"},
    {"みてくれるとたすかります","みてくくれるとたすかります"},
    {"からでもいいですか","からででもいいですか"},
    {"からでもだいじょうぶですか","からででもだいじょうぶですか"},
  }){
    segments_.Clear();
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("おくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.attributes & converter::Attribute::NO_LEARNING);
    bool preview=false;
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(good,good,&preview));
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(bad,"別の読み",&preview));
  }
}
TEST_F(RekeyCorrectionTest, CasualRequestOmissionsAreNotGuessed) {
  config_.set_rekey_correction_level(4);
  for (std::string_view tail : {"みてれるかな", "みてれないかな",
                                "もらないかな", "からもいいですか"}) {
    bool preview=false;
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(tail,tail,&preview));
    EXPECT_FALSE(preview);
  }
}
TEST_F(RekeyCorrectionTest, ReportedPerceptionKeepsOriginalPredicateAndStance) {
  config_.set_rekey_correction_level(4);
  for(const auto& [good,bad]:std::vector<std::pair<std::string_view,std::string_view>>{
      {"いるとにんしきしています","いるとにんんしきしています"},
      {"いたとりかいしておりました","いたとりいかしておりました"},
      {"いないとはあくしています","いないとはああくしています"},
      {"いなかったとそうていしていません","いなかったとそてういしていません"},
      {"いるとしょうちしております","いるとしょょうちしております"},
      {"いないとよそくしていました","いないとよくそしていました"},
  }){
    segments_.Clear();
    auto* verb=Add("おくって","送って");
    verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
    Add(std::string(bad),std::string(bad));
    ASSERT_TRUE(Run("おくって"+std::string(bad)))<<bad;
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送って");
    const auto& repair=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(repair.value,good);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
    bool preview=false;
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(good,good,&preview));
    EXPECT_FALSE(rekey::RepairTeFormAuxiliary(bad,"別の読み",&preview));
  }
}
TEST_F(RekeyCorrectionTest, NativeTeRecoveryRespectsProtectedAndWeakChoices) {
  config_.set_rekey_correction_level(4);
  auto* verb=Add("おくって","送って");
  verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
  Add("いただければさいいわいです","いただければさいいわいです");
  ASSERT_TRUE(Run("おくっていただければさいいわいです"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"いただければ幸いです");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  verb=Add("おくって","送って");
  verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
  Add("くたさい","くたさい");
  auto* protected_choice=segments_.mutable_conversion_segment(1)->add_candidate();
  protected_choice->key=protected_choice->content_key="くたさい";
  protected_choice->value=protected_choice->content_value="区多才";
  protected_choice->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("おくってくたさい"));
  segments_.Clear();
  verb=Add("おくって","送って");verb->lid=pos_.GetWeakCompoundVerbSuffixId();verb->rid=pos_.GetTeSuffixId();
  Add("くたさい","くたさい");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくってくたさい"));
}
TEST_F(RekeyCorrectionTest, NativeVerbPoliteAuxiliaryKeepsLexicalHead) {
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  auto* stem=Add("おくり","送り");
  stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("まま","まま");Add("せん","せん");
  ASSERT_TRUE(Run("しりょうをおくりまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送り");
  const auto& tail=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(tail.value,"ません");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("まません","まません");
  EXPECT_FALSE(Run("おくりまません"));
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("まません","まません");
  EXPECT_FALSE(Run("おくるまません"));
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("ます","ます");
  EXPECT_FALSE(Run("おくります"));
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("まません","まません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくりまません"));
}

TEST_F(RekeyCorrectionTest, CollapsedNativeGrammarUsesIndependentDictionaryWitness) {
  config_.set_rekey_correction_level(4);
  const auto polite=pos_.GetRekeyDesireVerbStemId(), negative=pos_.GetRekeyNegativeVerbStemId();
  const auto terminal=pos_.GetRekeyTerminalVerbId(), adjective=pos_.GetRekeyContinuativeAdjectiveId();
  dictionary_.extra_tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("おくら","送ら",500,negative,negative,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("おくる","送る",500,terminal,terminal,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("むずかしく","難しく",500,adjective,adjective,dictionary::Token::NONE);
  const auto check=[&](std::string stem,std::string surface,std::string first,std::string second,
      std::string corrected,bool preview,bool malformed=false,uint32_t attrs=0){
    segments_.Clear();
    const std::string prefix="しりょうを",converted="資料を";
    const std::string key=prefix+stem+first+second,native=converted+surface+first+second;
    auto* top=Add(key,native);
    top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();top->attributes=attrs;
    const auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(prefix.size(),converted.size(),prefix.size(),converted.size());
    add(stem.size(),surface.size(),stem.size(),surface.size());
    add(first.size(),first.size(),first.size(),first.size());
    add(second.size()-(malformed?1:0),second.size(),0,0);
    const bool result=Run(key);
    EXPECT_EQ(result,!corrected.empty())<<key;
    const auto& seg=segments_.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,native);
    if(corrected.empty()){EXPECT_EQ(seg.candidates_size(),1);return;}
    ASSERT_EQ(seg.candidates_size(),2);
    const auto& c=seg.candidate(1);
    EXPECT_EQ(c.value,converted+surface+corrected);
    EXPECT_EQ(c.key,key);EXPECT_EQ(c.effective_converted_segment_count(),1);
    EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_EQ(bool(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),preview);
    EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
  };
  check("おくり","送り","ませんでした","のて","ませんでしたので",true);
  check("おくら","送ら","なか","かった","なかった",true);
  check("おくる","送る","ようにして","いただけまませんか","ようにしていただけませんか",true);
  check("むずかしく","難しく","ありません","ででした","ありませんでした",true);
  check("おくり","送り","ませんでした","ので","",false);
  check("おくり","贈り","ませんでした","のて","",false);
  check("おくり","送り","ませんでした","のて","",false,true);
  check("おくり","送り","ませんでした","のて","",false,false,converter::Attribute::USER_DICTIONARY);
  context_.set_is_private_input(true);
  check("おくり","送り","ませんでした","のて","",false);context_.set_is_private_input(false);
  options_.request_type=RequestType::SUGGESTION;
  check("おくり","送り","ませんでした","のて","",false);options_.request_type=RequestType::CONVERSION;
  dictionary_.extra_tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::USER_DICTIONARY);
  check("おくり","送り","ませんでした","のて","",false);
}

TEST_F(RekeyCorrectionTest, PunctuatedMixedClausesKeepMarksAndLaterConversionsIndependent) {
  const auto action=pos_.GetUnknownId(),nominal=pos_.GetGeneralNounId();
  const auto particle=pos_.GetAdverbSegmentSuffixId();
  for(int grouping=0;grouping<2;++grouping)for(int mode=0;mode<12;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==1?3:4);config_.set_enable_rekey_lexicon(mode!=2);
    context_.set_is_private_input(mode==3);request_.set_rekey_app_style(mode==4?2:0);
    options_.request_type=mode==5?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.emplace_back("かくにん","確認",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("けんしょう","検証",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    struct Unit{std::string k,v,ck,cv;};
    const std::string bad=mode==6?"してください":"してくたさい";
    auto clause=[&](std::string tech_k,std::string tech_v){
      return std::vector<Unit>{{tech_k+"を",tech_v+"を",tech_k,tech_v},
        {"かくにんしたので","確認したので","かくにん","確認"},
        {"けんしょう","検証","けんしょう","検証"},{bad,bad,"",""}};
    };
    const auto first=clause("ふぉーてぃげーと",mode==7?"Unknown":"FortiGate");
    const auto second=clause("しのろじー","Synology");
    std::string key,native;std::vector<size_t> starts,marks;
    auto group=[&](const std::vector<Unit>& units,size_t begin,size_t end){
      std::string k,v;for(size_t i=begin;i<end;++i){k+=units[i].k;v+=units[i].v;}
      key+=k;native+=v;
      auto* top=Add(k,v);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      if(end==begin+1){top->content_key=units[begin].ck;top->content_value=units[begin].cv;}
      else for(size_t i=begin;i<end;++i){
        const auto& u=units[i];const auto len=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }
    };
    auto append_clause=[&](const std::vector<Unit>& units){
      const size_t begin=segments_.conversion_segments_size();
      if(grouping==0) group(units,0,units.size());
      else for(size_t i=0;i<units.size();++i)group(units,i,i+1);
      starts.push_back(grouping==0?begin:segments_.conversion_segments_size()-1);
    };
    auto mark=[&](const std::string& m,bool protected_mark){
      marks.push_back(segments_.conversion_segments_size());key+=m;native+=m;
      auto* c=Add(m,m);c->lid=c->rid=pos_.GetFunctionalId();
      if(protected_mark)c->attributes|=converter::Attribute::USER_DICTIONARY;
    };
    append_clause(first);mark("。",mode==8);append_clause(second);mark("！",false);mark("？",false);
    if(mode==9)segments_.mutable_conversion_segment(starts.back())->mutable_candidate(0)->attributes|=converter::Attribute::NO_MODIFICATION;
    if(mode==10)segments_.mutable_conversion_segment(starts.back())->mutable_candidate(0)->key+="あ";
    if(mode==11){auto* rule=config_.add_rekey_typo_rules();rule->set_typed("してくたさい");rule->set_corrected("してください");}
    const bool expected=mode==0;
    const bool result=Run(key);
    if(expected){
      EXPECT_TRUE(result)<<grouping;
      for(size_t i=0;i<starts.size();++i){
        const auto& row=segments_.conversion_segment(starts[i]);ASSERT_EQ(row.candidates_size(),2);
        const auto& c=row.candidate(1);
        EXPECT_EQ(c.value,grouping==0?(i==0?"FortiGateを確認したので検証してください":"Synologyを確認したので検証してください"):"してください");
        EXPECT_EQ(c.effective_converted_segment_count(),1);
        EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
        EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
        EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      }
      for(auto i:marks)EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
      EXPECT_FALSE(Run(key));
    }else{
      // Other existing lanes may offer their own candidates, but never
      // the independently scoped mixed repair at either location in these cases.
      for(auto i:starts){
        const auto& row=segments_.conversion_segment(i);
        for(size_t j=1;j<row.candidates_size();++j)
          EXPECT_FALSE(row.candidate(j).description=="Rekey 読み補正"&&
              (row.candidate(j).value=="してください"||row.candidate(j).value.ends_with("を確認したので検証してください")))<<grouping<<"/"<<mode;
      }
    }
    std::string actual;for(size_t i=0;i<segments_.conversion_segments_size();++i)actual+=segments_.conversion_segment(i).candidate(0).value;
    EXPECT_EQ(actual,native);
  }
  config_.clear_rekey_typo_rules();context_.set_is_private_input(false);request_.set_rekey_app_style(0);
  options_.request_type=RequestType::CONVERSION;
}
TEST_F(RekeyCorrectionTest, MixedNativeCorrectionKeepsEarlierOuterSegments) {
  const auto action=pos_.GetUnknownId(),nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(int grouping=0;grouping<4;++grouping)for(int mode=0;mode<10;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(mode!=2);
    request_.set_rekey_app_style(mode==3?2:0);context_.set_is_private_input(mode==4);
    options_.request_type=mode==5?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.emplace_back("せってい","設定",1300,nominal,nominal,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("かくにん","確認",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("けんしょう","検証",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("ていしゅつ","提出",2300,action,action,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    std::string tech=mode==6?"Unknown":"FortiGate";
    std::string bad=mode==7?"してください":"してくたさい";
    struct Unit{std::string k,v,ck,cv;};
    std::vector<Unit> units{{"ふぉーてぃげーとを",tech+"を","ふぉーてぃげーと",tech},
      {"かくにんしたうえで","確認した上で","かくにん","確認"},
      {"せっていを","設定を","せってい","設定"},
      {"けんしょうしたので","検証したので","けんしょう","検証"},
      {"ていしゅつ","提出","ていしゅつ","提出"},{bad,bad,"",""}};
    if(grouping==3){units.pop_back();const auto head=bad.substr(0,bad.size()-6),tail=bad.substr(bad.size()-6);
      units.push_back({head,head,"",""});units.push_back({tail,tail,"",""});}
    std::string key,native;for(auto& u:units){key+=u.k;native+=u.v;}
    auto group=[&](size_t begin,size_t end){
      std::string k,v;for(size_t i=begin;i<end;++i){k+=units[i].k;v+=units[i].v;}
      auto* top=Add(k,v);top->lid=nominal;top->rid=pos_.GetFunctionalId();
      if(end==begin+1){top->content_key=units[begin].ck;top->content_value=units[begin].cv;}
      else for(size_t i=begin;i<end;++i){
        const auto& u=units[i];const auto len=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());ASSERT_TRUE(len);
        top->inner_segment_boundary.push_back(*len);
      }
      if(mode==8&&begin==0)top->attributes|=converter::Attribute::USER_DICTIONARY;
      if(mode==9&&end==units.size())top->key+="あ";
    };
    if(grouping==0)group(0,units.size());
    else if(grouping==1||grouping==3)for(size_t i=0;i<units.size();++i)group(i,i+1);
    else{group(0,3);group(3,4);group(4,6);}
    const bool expected=mode==0;
    EXPECT_EQ(Run(key),expected)<<grouping<<"/"<<mode;
    std::string shown;for(size_t i=0;i<segments_.conversion_segments_size();++i)shown+=segments_.conversion_segment(i).candidate(0).value;
    EXPECT_EQ(shown,native);
    if(expected){
      const size_t target=grouping==0?0:segments_.conversion_segments_size()-(grouping==3?2:1);
      const auto& row=segments_.conversion_segment(target);
      ASSERT_EQ(row.candidates_size(),2);
      const auto& c=row.candidate(1);
      const std::string full=tech+"を確認した上で設定を検証したので提出してください";
      EXPECT_EQ(c.value,grouping==0?full:(grouping==1||grouping==3)?"してください":"提出してください");
      EXPECT_EQ(c.key,grouping==0?key:(grouping==1||grouping==3)?bad:"ていしゅつ"+bad);
      EXPECT_EQ(c.effective_converted_segment_count(),grouping==3?2:1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      for(size_t i=0;i<target;++i)EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
      EXPECT_FALSE(Run(key));
    }
  }
  request_.set_rekey_app_style(0);context_.set_is_private_input(false);
}
TEST_F(RekeyCorrectionTest, CollapsedGrammarPreservesExactEarlierMixedNativePrefix) {
  config_.set_rekey_correction_level(4);
  config_.set_enable_rekey_lexicon(true);
  const auto polite=pos_.GetRekeyDesireVerbStemId(),negative=pos_.GetRekeyNegativeVerbStemId();
  const auto terminal=pos_.GetRekeyTerminalVerbId(),adjective=pos_.GetRekeyContinuativeAdjectiveId();
  dictionary_.extra_tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("おくら","送ら",500,negative,negative,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("おくる","送る",500,terminal,terminal,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("むずかしく","難しく",500,adjective,adjective,dictionary::Token::NONE);
  struct Grammar{std::string stem,surface,first,second,corrected;};
  for(const Grammar& g:{Grammar{"おくり","送り","ませんでした","のて","ませんでしたので"},
       Grammar{"おくら","送ら","なか","かった","なかった"},
       Grammar{"おくる","送る","ようにして","いただけまませんか","ようにしていただけませんか"},
       Grammar{"むずかしく","難しく","ありません","ででした","ありませんでした"}})
   for(int prefix=0;prefix<4;++prefix)for(int mode=0;mode<10;++mode){
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(mode!=2);
    request_.set_rekey_app_style(mode==7?2:0);
    context_.set_is_private_input(mode==6);
    options_.request_type=mode==8?RequestType::SUGGESTION:RequestType::CONVERSION;
    segments_.Clear();
    const bool technical=prefix<2;
    const std::string pk=prefix==0?"ふぉーてぃげーと":prefix==1?"あいえすしーえすあい":"じゅうにがついつか";
    const std::string pv=technical?(mode==3?"Unknown":prefix==0?"FortiGate":"iSCSI"):(prefix==2?"12月5日":"１２月５日");
    const std::string particle=technical?"を":"までに";
    const auto head=pk+particle,shown=pv+particle;
    const std::string key=head+g.stem+g.first+g.second;
    const std::string value=shown+g.surface+g.first+(mode==5?"別語":g.second);
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==9)top->attributes=converter::Attribute::USER_DICTIONARY;
    const auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(head.size(),shown.size(),pk.size(),pv.size());
    add(g.stem.size(),g.surface.size(),g.stem.size(),g.surface.size());
    add(g.first.size(),g.first.size(),g.first.size(),g.first.size());
    add(g.second.size()-(mode==4?1:0),(mode==5?std::string("別語"):g.second).size(),0,0);
    const bool valid=mode==0||(!technical&&(mode==2||mode==3));
    EXPECT_EQ(Run(key),valid)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(valid){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,shown+g.surface+g.corrected);
      EXPECT_EQ(c.key,key);EXPECT_EQ(c.effective_converted_segment_count(),1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedTeGrammarRequiresIndependentVerbAndConnector) {
  constexpr uint16_t kMockGodanTaStem=1023;  // data/test/dictionary/id.def
  ASSERT_TRUE(pos_.IsRekeyTeVerbStem(kMockGodanTaStem));
  ASSERT_TRUE(pos_.IsRekeyTeGenericTaStem(kMockGodanTaStem));
  for(int prefix=0;prefix<2;++prefix)for(int verb=0;verb<2;++verb)
   for(bool split:{false,true})for(int mode=0;mode<12;++mode){
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==2);
    options_.request_type=mode==3?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string sk=verb==0?"おくっ":"よん",sv=verb==0?"送っ":"読ん";
    const std::string marker=(verb==0)!=(mode==7)?"て":"で";
    const std::string raw=mode==8?"ください":"くたさい";
    const std::string tail=mode==9?"区多才":raw;
    const auto verb_id=mode==4?pos_.GetGeneralNounId():kMockGodanTaStem;
    const auto marker_id=mode==5?pos_.GetGeneralNounId():
        (marker=="て"?pos_.GetTeSuffixId():pos_.GetVerbSuffixId());
    dictionary_.extra_tokens.emplace_back(sk,sv,500,verb_id,verb_id,dictionary::Token::NONE);
    if(mode!=6)dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+tail;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==10)top->attributes=converter::Attribute::USER_DICTIONARY;
    const auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto lengths=converter::EncodeLengths(k,v,ck,cv);
      EXPECT_TRUE(lengths);if(lengths)top->inner_segment_boundary.push_back(*lengths);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){
      add(sk.size(),sv.size(),sk.size(),sv.size());
      if(mode==11)add(marker.size()+raw.size(),marker.size()+tail.size(),0,0);
      else {add(marker.size(),marker.size(),0,0);add(raw.size(),tail.size(),0,0);}
    }else{
      add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size()+(mode==11?marker.size():0),
          sv.size()+(mode==11?marker.size():0));
      add(raw.size(),tail.size(),0,0);
    }
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);
      const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+"ください");
      EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedHonorificRequiresIndependentPrefixAndStem) {
  for(int prefix=0;prefix<2;++prefix)for(int form=0;form<2;++form)
   for(int mode=0;mode<10;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==8);options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string sk="きき",sv="聞き",hon=mode==6?"ご":"お";
    const std::string good=form==0?"ください":"いただけませんか";
    const std::string raw=mode==7?good:form==0?"くたさい":"いただけまませんか";
    const auto pre=mode==2?pos_.GetGeneralNounId():pos_.GetWeakCompoundVerbPrefixId();
    if(mode!=1)dictionary_.extra_tokens.emplace_back(hon,hon,100,pre,pre,
       mode==3?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const auto id=mode==4?pos_.GetGeneralNounId():pos_.GetRekeyDesireVerbStemId();
    if(mode!=5)dictionary_.extra_tokens.emplace_back(sk,sv,500,id,id,dictionary::Token::NONE);
    const std::string key=pk+particle+hon+sk+raw,value=pv+particle+hon+sv+raw;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==9)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    add(hon.size(),hon.size(),0,0);add(sk.size(),sv.size(),sk.size(),sv.size());
    add(raw.size(),raw.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+hon+sv+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedPureHonorificSupportsReversiblePreview) {
  for(int form=0;form<2;++form)for(int mode=0;mode<6;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==3);
    options_.request_type=mode==4?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string prekey="お",sk="よみ",sv="読み";
    const std::string raw=mode==2?"いただけませんか":"いただけまませんか";
    const auto pre=pos_.GetWeakCompoundVerbPrefixId(),verb=pos_.GetRekeyDesireVerbStemId();
    const auto noun=pos_.GetGeneralNounId();
    dictionary_.extra_tokens.emplace_back(prekey,prekey,100,pre,pre,dictionary::Token::NONE);
    if(mode!=1)dictionary_.extra_tokens.emplace_back(sk,sv,500,verb,verb,dictionary::Token::NONE);
    if(form==0)dictionary_.extra_tokens.emplace_back(prekey+sk,prekey+sv,100,pre,verb,dictionary::Token::NONE);
    if(mode==5)dictionary_.extra_tokens.emplace_back(sk,sv,500,verb,verb,dictionary::Token::USER_DICTIONARY);
    const std::string pk="しりょうを",pv="資料を",key=pk+prekey+sk+raw,value=pv+prekey+sv+raw;
    auto* top=Add(key,value);top->lid=noun;top->rid=pos_.GetFunctionalId();
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size(),pv.size(),pk.size(),pv.size());
    if(form==0)add(prekey.size()+sk.size(),prekey.size()+sv.size(),prekey.size()+sk.size(),prekey.size()+sv.size());
    else{add(prekey.size(),prekey.size(),0,0);add(sk.size(),sv.size(),sk.size(),sv.size());}
    add(raw.size(),raw.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<form<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+prekey+sv+"いただけませんか");
      EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedMergedHonorificRequiresExactTwoTokenWitness) {
  for(int prefix=0;prefix<2;++prefix)for(int form=0;form<2;++form)
   for(int mode=0;mode<12;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==10);options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string sk="よみ",sv="読み",hon=mode==8?"ご":"お";
    const std::string mk=hon+sk,mv=hon+sv;
    const std::string good=form==0?"ください":"いただけませんか";
    const std::string raw=mode==9?good:form==0?"くたさい":"いただけまませんか";
    const auto pre=pos_.GetWeakCompoundVerbPrefixId(),verb=pos_.GetRekeyDesireVerbStemId();
    const auto noun=pos_.GetGeneralNounId();
    if(mode!=1)dictionary_.extra_tokens.emplace_back(mk,mv,100,mode==2?noun:pre,
        mode==3?noun:verb,mode==4?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    if(mode==5)dictionary_.extra_tokens.emplace_back(mk,mv,100,noun,noun,dictionary::Token::NONE);
    if(mode!=6)dictionary_.extra_tokens.emplace_back(sk,sv,500,verb,verb,
        mode==7?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    // An ordinary noun homograph of 読み is allowed when the exact fused
    // prefix/verb entry and its independent verb stem agree.
    dictionary_.extra_tokens.emplace_back(sk,sv,500,noun,noun,dictionary::Token::NONE);
    const std::string key=pk+particle+mk+raw,value=pv+particle+mv+raw;
    auto* top=Add(key,value);top->lid=noun;top->rid=pos_.GetFunctionalId();
    if(mode==11)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    add(mk.size(),mv.size(),mk.size(),mv.size());add(raw.size(),raw.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+mv+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedAdjectivePastPreservesTaMarker) {
  constexpr uint16_t kAdjectivePast=2420;  // data/test/dictionary/id.def
  ASSERT_TRUE(pos_.IsRekeyPastStem(kAdjectivePast));
  config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
  for(bool split:{false,true})for(int mode=0;mode<4;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();context_.set_is_private_input(mode==3);
    const std::string pk="じゅうにがついつか",pv="12月5日",particle="までに";
    const std::string sk="むずかしかっ",sv="難しかっ",marker=mode==1?"だ":"た",raw="かもしれまません";
    const auto id=mode==2?pos_.GetGeneralNounId():kAdjectivePast;
    dictionary_.extra_tokens.emplace_back(sk,sv,500,id,id,dictionary::Token::NONE);
    const auto marker_id=pos_.GetRekeyPastMarkerId();
    dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+raw;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){add(sk.size(),sv.size(),sk.size(),sv.size());add(marker.size(),marker.size(),0,0);}
    else add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size(),sv.size());
    add(raw.size(),raw.size(),0,0);
    EXPECT_EQ(Run(key),mode==0);
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+"かもしれません");
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedReportGrammarRequiresWholeOrdinaryNominal) {
  for(int prefix=0;prefix<2;++prefix)for(bool copula:{false,true})for(int mode=0;mode<8;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==5);options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"は":"までに";
    const std::string sk=copula?"たいしょう":"しょうがい",sv=copula?"対象":"障害";
    const std::string good=copula?"ではありません":"によって";
    const std::string raw=mode==4?good:copula?"ではありまません":"によよって";
    const std::string fill=mode==6?"別語":raw;
    const auto pos_id=mode==1?pos_.GetUniqueNounId():mode==2?pos_.GetFunctionalId():pos_.GetGeneralNounId();
    if(mode!=3)dictionary_.extra_tokens.emplace_back(sk,sv,500,pos_id,pos_id,
       mode==7?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const std::string key=pk+particle+sk+raw,value=pv+particle+sv+fill;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    add(sk.size(),sv.size(),sk.size(),sv.size());add(raw.size(),fill.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedAspectNeedsAnIndependentAuxiliaryAndMarker) {
  constexpr uint16_t kMockGodanTaStem=1023;
  for(int prefix=0;prefix<2;++prefix)for(bool voiced:{false,true})
   for(bool split:{false,true})for(int mode=0;mode<10;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==8);options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string sk=voiced?"よん":"おくっ",sv=voiced?"読ん":"送っ";
    const bool use_voice=voiced!=(mode==6);
    const std::string marker=use_voice?"で":"て",aux="いる";
    const std::string raw=mode==7?"かもしれません":"かもしれまません";
    const std::string good="かもしれません";
    const auto marker_id=use_voice?pos_.GetVerbSuffixId():pos_.GetTeSuffixId();
    dictionary_.extra_tokens.emplace_back(sk,sv,500,kMockGodanTaStem,kMockGodanTaStem,dictionary::Token::NONE);
    if(mode!=5)dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    const auto aux_id=mode==2?pos_.GetGeneralNounId():pos_.GetRekeyAspectAuxiliaryId();
    if(mode!=1)dictionary_.extra_tokens.emplace_back(aux,aux,500,aux_id,aux_id,
        mode==3?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const std::string key=pk+particle+sk+marker+aux+raw,value=pv+particle+sv+marker+aux+raw;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==9)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto lengths=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(lengths);
      if(lengths)top->inner_segment_boundary.push_back(*lengths);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){add(sk.size(),sv.size(),sk.size(),sv.size());add(marker.size(),marker.size(),0,0);}
    else add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size(),sv.size());
    if(mode==4)add(aux.size()+raw.size(),aux.size()+raw.size(),0,0);
    else {add(aux.size(),aux.size(),0,0);add(raw.size(),raw.size(),0,0);}
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+aux+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedIOnbinRequiresExclusiveTerminalDictionaryEvidence) {
  constexpr uint16_t kMockGodanTaStem=1023;
  const auto terminal=pos_.GetRekeyTerminalVerbId();
  for(int prefix=0;prefix<2;++prefix)for(bool voiced:{false,true})
   for(bool past:{false,true})for(bool split:{false,true})for(int mode=0;mode<10;++mode){
    config_.set_rekey_correction_level(4);config_.set_enable_rekey_lexicon(mode!=9);
    context_.set_is_private_input(mode==8);
    options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string rootk=voiced?"およ":"か",rootv=voiced?"泳":"書";
    const std::string sk=rootk+"い",sv=rootv+"い";
    const bool use_voice=voiced!=(mode==1);
    const std::string marker=past?(use_voice?"だ":"た"):(use_voice?"で":"て");
    const std::string good=past?"かもしれません":"ください";
    const std::string raw=past?"かもしれまません":"くたさい";
    const std::string correct_end=voiced?"ぐ":"く",other_end=voiced?"く":"ぐ";
    const auto marker_id=past?pos_.GetRekeyPastMarkerId():
        (marker=="て"?pos_.GetTeSuffixId():pos_.GetVerbSuffixId());
    dictionary_.extra_tokens.emplace_back(sk,sv,500,kMockGodanTaStem,kMockGodanTaStem,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    if(mode!=2)dictionary_.extra_tokens.emplace_back(rootk+correct_end,rootv+(mode==3?"別":correct_end),500,
        mode==4?pos_.GetGeneralNounId():terminal,mode==4?pos_.GetGeneralNounId():terminal,dictionary::Token::NONE);
    if(mode==5||mode==6)dictionary_.extra_tokens.emplace_back(rootk+other_end,rootv+other_end,500,terminal,terminal,
        mode==6?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    if(mode==7)for(int i=0;i<97;++i)
      dictionary_.extra_tokens.emplace_back(rootk+other_end,"別語",500,terminal,terminal,dictionary::Token::NONE);
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+raw;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto lengths=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(lengths);
      if(lengths)top->inner_segment_boundary.push_back(*lengths);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){add(sk.size(),sv.size(),sk.size(),sv.size());add(marker.size(),marker.size(),0,0);}
    else add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size(),sv.size());
    add(raw.size(),raw.size(),0,0);
    const bool expected=mode==0||(mode==9&&prefix==1);
    EXPECT_EQ(Run(key),expected)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(expected){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedRepeatedConnectiveRetainsFollowingObjectAndLocation) {
 for(bool mixed:{false,true})for(bool split:{false,true})for(bool two:{false,true})
  for(bool final_joined:{false,true})for(int mode=0;mode<12;++mode){
   config_.set_rekey_correction_level(mode==6?3:4);config_.set_enable_rekey_lexicon(true);
   context_.set_is_private_input(mode==5);options_.request_type=mode==7?RequestType::SUGGESTION:RequestType::CONVERSION;
   dictionary_.extra_tokens.clear();segments_.Clear();
   const auto nominal=pos_.GetGeneralNounId(),pred=pos_.GetUnknownId(),particle=pos_.GetAdverbSegmentSuffixId(),func=pos_.GetFunctionalId();
   for(const auto& [k,v]:std::array<std::pair<std::string,std::string>,2>{{{"せってい","設定"},{"しゅうせい","修正"}}})
     dictionary_.extra_tokens.emplace_back(k,v,1300,pred,pred,dictionary::Token::NONE);
   dictionary_.extra_tokens.emplace_back("しりょう","資料",1300,mode==1?func:nominal,mode==1?func:nominal,mode==9?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
   dictionary_.extra_tokens.emplace_back("かいぎ","会議",1300,nominal,nominal,dictionary::Token::NONE);
   if(mode!=2)dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
   dictionary_.extra_tokens.emplace_back("で","で",100,particle,particle,dictionary::Token::NONE);
   if(mode!=3)dictionary_.extra_tokens.emplace_back("ので","ので",100,func,func,dictionary::Token::NONE);
   const std::string pk=mixed?"ふぉーてぃげーとで":"きょう",pv=mixed?"FortiGateで":"今日";
   const std::string inner_key=(two?std::string("かいぎで"):"")+"しりょうを";
   const std::string inner_value=(two?std::string("会議で"):"")+(mode==4?"書類":"資料")+"を";
   const std::string ending=mode==8?"し":"します";
   const auto key=pk+"せっていしましたのでので"+inner_key+"しゅうせい"+ending;
   const auto value=pv+"設定しましたのでので"+inner_value+"修正"+ending;
   auto* top=Add(key,value);top->lid=nominal;top->rid=func;
   if(mode==10)top->attributes=converter::Attribute::USER_DICTIONARY;
   auto add=[&](size_t k,size_t v,size_t ck,size_t cv){const auto len=converter::EncodeLengths(k,v,ck,cv);ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);};
   add(pk.size(),pv.size(),mixed?pk.size()-3:pk.size(),mixed?pv.size()-3:pv.size());
   add(std::string("せっていしましたのでので").size(),std::string("設定しましたのでので").size(),std::string("せってい").size(),std::string("設定").size());
   auto phrase=[&](std::string k,std::string v,std::string m){
     if(split){add(k.size(),v.size(),k.size(),v.size());add(m.size(),m.size(),0,0);}
     else add(k.size()+m.size(),v.size()+m.size(),k.size(),v.size());
   };
   if(two)phrase("かいぎ","会議","で");phrase("しりょう",mode==4?"書類":"資料","を");
   if(final_joined)add(std::string("しゅうせい").size()+ending.size(),std::string("修正").size()+ending.size(),std::string("しゅうせい").size(),std::string("修正").size());
   else{add(std::string("しゅうせい").size(),std::string("修正").size(),std::string("しゅうせい").size(),std::string("修正").size());add(ending.size(),ending.size(),0,0);}
   if(mode==11)top->inner_segment_boundary[1]=0;
   if(top->inner_segment_boundary.size()>rekey::kShortClauseUnits)continue;
   EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
   if(mode==0){
     const auto& seg=segments_.conversion_segment(0);ASSERT_EQ(seg.candidates_size(),2);
     const auto& c=seg.candidate(1);EXPECT_EQ(c.value,pv+"設定しましたので"+inner_value+"修正"+ending);
     EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
     EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
     EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);EXPECT_FALSE(Run(key));
   }
 }
}

TEST_F(RekeyCorrectionTest, NativeMultiBoundaryRepeatedConnectiveAcrossOuterSegments) {
  struct Unit{std::string key,value,ck,cv;};
  for(int shape=0;shape<8;++shape)for(bool second_joined:{false,true})
   for(bool collapse_outer:{false,true})for(int mode=0;mode<14;++mode){
    if(mode==13&&!collapse_outer)continue;
    config_.set_rekey_correction_level(mode==5?3:4);
    context_.set_is_private_input(mode==4);
    options_.request_type=mode==6?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string a="せってい",av="設定",b="しゅうせい",bv="修正",e=mode==8?"し":"しました",m="ので",last=mode==9?"し":"します";
    const auto noun=pos_.GetGeneralNounId(),pred=pos_.GetUnknownId(),func=pos_.GetFunctionalId();
    dictionary_.extra_tokens.emplace_back(a,av,1300,mode==1?noun:pred,mode==1?noun:pred,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(b,bv,1300,mode==2?noun:pred,mode==2?noun:pred,dictionary::Token::NONE);
    if(mode!=3)dictionary_.extra_tokens.emplace_back(m,m,100,func,func,mode==10?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    std::vector<Unit> units{{"きょう","今日","きょう","今日"}};
    auto raw=[&](const std::string& x){units.push_back({x,x,x,x});};
    const std::string suffix=shape==0?e+m+m:shape==1?e+m:shape<4?e:"";
    units.push_back({a+suffix,av+suffix,a,av});
    if(shape==1)raw(m);
    if(shape==2)raw(m+m);
    if(shape==3){raw(m);raw(m);}
    if(shape==4)raw(e+m+m);
    if(shape==5){raw(e+m);raw(m);}
    if(shape==6){raw(e);raw(m+m);}
    if(shape==7){raw(e);raw(m);raw(m);}
    if(mode==7)raw(m);
    units.push_back({b+(second_joined?last:""),bv+(second_joined?last:""),b,bv});
    if(!second_joined)raw(last);
    std::string key,value;for(const auto& u:units){key+=u.key;value+=u.value;}
    const std::string mark=mode==11?"。":"";
    auto add_outer=[&](size_t begin,size_t end){
      std::string k,v;for(size_t i=begin;i<end;++i){k+=units[i].key;v+=units[i].value;}
      auto* top=Add(k,v);top->lid=noun;top->rid=func;
      if(end-begin==1){top->content_key=units[begin].ck;top->content_value=units[begin].cv;}
      else for(size_t i=begin;i<end;++i){
        const auto& u=units[i];const auto len=converter::EncodeLengths(u.key.size(),u.value.size(),u.ck.size(),u.cv.size());
        EXPECT_TRUE(len);if(len)top->inner_segment_boundary.push_back(*len);
      }
    };
    if(collapse_outer) {
      size_t mid=units.size()/2;add_outer(0,mid);add_outer(mid,units.size());
    }else for(size_t i=0;i<units.size();++i)add_outer(i,i+1);
    if(mode==12){
      auto* alt=segments_.mutable_conversion_segment(0)->add_candidate();ASSERT_TRUE(alt);
      alt->key=alt->content_key=units[0].key;alt->value=alt->content_value=units[0].value;
      alt->attributes=converter::Attribute::USER_DICTIONARY;
    }
    if(mode==13)segments_.mutable_conversion_segment(0)->mutable_candidate(0)->inner_segment_boundary={0};
    if(!mark.empty())Add(mark,mark);
    const size_t outer=segments_.conversion_segments_size();
    if(outer>rekey::kShortClauseUnits||units.size()>rekey::kShortClauseUnits)continue;
    const auto expected=mode==0||mode==11;
    EXPECT_EQ(Run(key+mark),expected)<<key<<"/"<<shape<<"/"<<mode;
    if(expected){
      const auto& seg=segments_.conversion_segment(0);
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,"今日"+av+e+m+bv+last+mark);EXPECT_EQ(c.key,key+mark);
      EXPECT_EQ(c.effective_converted_segment_count(),outer);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key+mark));
    }
  }
}

TEST_F(RekeyCorrectionTest, CollapsedDuplicateConnectiveCopulaAndPoliteEndingWitnesses) {
  for(bool mixed:{false,true})for(bool copula_first:{false,true})for(bool copula_last:{false,true})
   for(bool split:{false,true})for(int mode=0;mode<12;++mode){
    config_.set_rekey_correction_level(mode==5?3:4);config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==4);options_.request_type=mode==6?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const auto nominal=pos_.GetGeneralNounId(),predicate=pos_.GetUnknownId(),func=pos_.GetFunctionalId(),particle=pos_.GetAdverbSegmentSuffixId();
    const std::string pk=mixed?"ふぉーてぃげーとで":"きょう",pv=mixed?"FortiGateで":"今日";
    const std::string a=copula_first?"ひつよう":"せってい",av=copula_first?"必要":"設定";
    const std::string b=copula_last?"かのう":"しゅうせい",bv=copula_last?"可能":"修正";
    const std::string e=copula_first?"です":"したいです",m="けれども",last=mode==8?"で":copula_last?"ではありません":"していただけませんか";
    auto pa=copula_first?nominal:predicate,pb=copula_last?nominal:predicate;
    if(mode==1)pa=copula_first?func:nominal;if(mode==2)pb=copula_last?func:nominal;
    dictionary_.extra_tokens.emplace_back(a,av,1300,pa,pa,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(b,bv,1300,pb,pb,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1300,nominal,nominal,dictionary::Token::NONE);
    if(mode!=7)dictionary_.extra_tokens.emplace_back("は","は",100,particle,particle,dictionary::Token::NONE);
    if(mode!=3)dictionary_.extra_tokens.emplace_back(m,m,100,func,func,mode==9?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const auto key=pk+a+e+m+m+"しりょうは"+b+last;
    const auto value=pv+av+e+m+m+"資料は"+bv+last;
    auto* top=Add(key,value);top->lid=nominal;top->rid=func;
    if(mode==10)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){auto len=converter::EncodeLengths(k,v,ck,cv);ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);};
    add(pk.size(),pv.size(),mixed?pk.size()-3:pk.size(),mixed?pv.size()-3:pv.size());
    add(a.size()+e.size()+2*m.size(),av.size()+e.size()+2*m.size(),a.size(),av.size());
    add(std::string("しりょうは").size(),std::string("資料は").size(),std::string("しりょう").size(),std::string("資料").size());
    if(split){add(b.size(),bv.size(),b.size(),bv.size());add(last.size(),last.size(),0,0);}
    else add(b.size()+last.size(),bv.size()+last.size(),b.size(),bv.size());
    if(mode==11)top->inner_segment_boundary[1]=0;
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    if(mode==0){
      const auto& seg=segments_.conversion_segment(0);ASSERT_EQ(seg.candidates_size(),2);
      const auto& c=seg.candidate(1);EXPECT_EQ(c.value,pv+av+e+m+"資料は"+bv+last);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
   }
}

TEST_F(RekeyCorrectionTest, CollapsedDuplicateConnectiveRequiresTwoFinitePredicates) {
  for(bool mixed:{false,true})for(int shape=0;shape<8;++shape)for(bool joined:{false,true})
   for(int mode=0;mode<12;++mode){
    config_.set_rekey_correction_level(mode==5?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==4);
    options_.request_type=mode==6?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=mixed?"ふぉーてぃげーと":"きょう",pv=mixed?"FortiGate":"今日",prefix=mixed?"で":"";
    const std::string a="かくにん",av="確認",b="しゅうせい",bv="修正",e=mode==8?"し":"しました",m="ので",last=mode==9?"し":"します";
    const auto noun=pos_.GetGeneralNounId(),pred=pos_.GetUnknownId(),func=pos_.GetFunctionalId();
    dictionary_.extra_tokens.emplace_back(a,av,1300,mode==1?noun:pred,mode==1?noun:pred,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(b,bv,1300,mode==2?noun:pred,mode==2?noun:pred,dictionary::Token::NONE);
    if(mode!=3)dictionary_.extra_tokens.emplace_back(m,m,100,func,func,mode==10?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const std::string triple=mode==7?m:"";
    const auto key=pk+prefix+a+e+m+m+triple+b+last;
    const auto value=pv+prefix+av+e+m+m+triple+bv+last;
    auto* top=Add(key,value);top->lid=noun;top->rid=func;
    if(mode==11)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    auto raw=[&](const std::string& x){add(x.size(),x.size(),0,0);};
    add(pk.size()+prefix.size(),pv.size()+prefix.size(),pk.size(),pv.size());
    const std::string suffix=shape==0?e+m+m:shape==1?e+m:shape<4?e:"";
    add(a.size()+suffix.size(),av.size()+suffix.size(),a.size(),av.size());
    if(shape==1)raw(m);
    if(shape==2)raw(m+m);
    if(shape==3){raw(m);raw(m);}
    if(shape==4)raw(e+m+m);
    if(shape==5){raw(e+m);raw(m);}
    if(shape==6){raw(e);raw(m+m);}
    if(shape==7){raw(e);raw(m);raw(m);}
    if(!triple.empty())raw(triple);
    if(joined)add(b.size()+last.size(),bv.size()+last.size(),b.size(),bv.size());
    else{add(b.size(),bv.size(),b.size(),bv.size());raw(last);}
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+prefix+av+e+m+bv+last);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedDuplicateParticleUsesExactWitnessedBoundaries) {
  for(bool mixed:{false,true})for(int shape=0;shape<4;++shape)for(bool joined:{false,true})
   for(int mode=0;mode<13;++mode){
    config_.set_rekey_correction_level(mode==6?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==5);
    options_.request_type=mode==7?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=mixed?"ふぉーてぃげーと":"きょう",pv=mixed?"FortiGate":"今日",prefix=mixed?"で":"";
    const std::string noun="しりょう",surface=mode==10?"書類":"資料",marker="を",verb="せってい",verb_value="設定";
    const std::string ending=mode==9?"し":"しませんでした";
    const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),predicate=pos_.GetUnknownId();
    dictionary_.extra_tokens.emplace_back(noun,"資料",1300,mode==1?pos_.GetFunctionalId():nominal,
        mode==1?pos_.GetFunctionalId():nominal,mode==4?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    if(mode!=2)dictionary_.extra_tokens.emplace_back(marker,marker,100,particle,particle,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(verb,verb_value,1300,mode==3?nominal:predicate,mode==3?nominal:predicate,dictionary::Token::NONE);
    const std::string third=mode==8?marker:"";
    const auto key=pk+prefix+noun+marker+marker+third+verb+ending;
    const auto value=pv+prefix+surface+marker+marker+third+verb_value+ending;
    auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
    if(mode==11)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+prefix.size(),pv.size()+prefix.size(),pk.size(),pv.size());
    if(shape==0)add(noun.size()+2*marker.size(),surface.size()+2*marker.size(),noun.size(),surface.size());
    else if(shape==1){add(noun.size()+marker.size(),surface.size()+marker.size(),noun.size(),surface.size());add(marker.size(),marker.size(),0,0);}
    else if(shape==2){add(noun.size(),surface.size(),noun.size(),surface.size());add(2*marker.size(),2*marker.size(),0,0);}
    else{add(noun.size(),surface.size(),noun.size(),surface.size());add(marker.size(),marker.size(),0,0);add(marker.size(),marker.size(),0,0);}
    if(!third.empty())add(marker.size(),marker.size(),0,0);
    if(joined)add(verb.size()+ending.size(),verb_value.size()+ending.size(),verb.size(),verb_value.size());
    else{add(verb.size(),verb_value.size(),verb.size(),verb_value.size());add(ending.size(),ending.size(),0,0);}
    if(mode==12){
      auto* alternative=segments_.mutable_conversion_segment(0)->add_candidate();
      ASSERT_TRUE(alternative);alternative->key=alternative->content_key=key;
      alternative->value=alternative->content_value=value+"候補";
      alternative->lid=nominal;alternative->rid=pos_.GetFunctionalId();
      alternative->attributes=converter::Attribute::USER_DICTIONARY;
    }
    EXPECT_EQ(Run(key),mode==0||(mode==12&&!mixed))<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0||(mode==12&&!mixed)){
      ASSERT_EQ(seg.candidates_size(),mode==12?3:2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+prefix+surface+marker+verb_value+ending);EXPECT_EQ(c.key,key);
      EXPECT_EQ(c.effective_converted_segment_count(),1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_EQ(bool(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!mixed&&mode==0);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),mode==12?2:1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedRepeatedCasePhraseUsesThreeExactWitnesses) {
  for(bool mixed:{false,true})for(bool left:{false,true})for(bool right:{false,true})
   for(bool joined:{false,true})for(int mode=0;mode<11;++mode){
    config_.set_rekey_correction_level(mode==6?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==5);
    options_.request_type=mode==7?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=mixed?"ふぉーてぃげーと":"きょう",pv=mixed?"FortiGate":"今日",prefix=mixed?"で":"";
    const std::string noun="しりょう",surface="資料",marker="を",verb="せってい",verb_value="設定";
    const std::string ending=mode==9?"し":"しませんでした";
    const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId(),predicate=pos_.GetUnknownId();
    dictionary_.extra_tokens.emplace_back(noun,surface,1300,mode==1?pos_.GetFunctionalId():nominal,
        mode==1?pos_.GetFunctionalId():nominal,mode==4?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    if(mode!=2)dictionary_.extra_tokens.emplace_back(marker,marker,100,particle,particle,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(verb,verb_value,1300,mode==3?nominal:predicate,mode==3?nominal:predicate,dictionary::Token::NONE);
    const std::string third=mode==8?noun+marker:"",third_value=mode==8?surface+marker:"";
    const std::string second=mode==10?"書類":surface;
    const auto key=pk+prefix+third+noun+marker+noun+marker+verb+ending;
    const auto value=pv+prefix+third_value+surface+marker+second+marker+verb_value+ending;
    auto* top=Add(key,value);top->lid=nominal;top->rid=pos_.GetFunctionalId();
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+prefix.size(),pv.size()+prefix.size(),pk.size(),pv.size());
    auto phrase=[&](bool merged,const std::string& v){
      if(merged)add(noun.size()+marker.size(),v.size()+marker.size(),noun.size(),v.size());
      else{add(noun.size(),v.size(),noun.size(),v.size());add(marker.size(),marker.size(),0,0);}
    };
    if(!third.empty())phrase(true,surface);
    phrase(left,surface);phrase(right,second);
    if(joined)add(verb.size()+ending.size(),verb_value.size()+ending.size(),verb.size(),verb_value.size());
    else{add(verb.size(),verb_value.size(),verb.size(),verb_value.size());add(ending.size(),ending.size(),0,0);}
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+prefix+surface+marker+verb_value+ending);EXPECT_EQ(c.key,key);
      EXPECT_EQ(c.effective_converted_segment_count(),1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedRepeatedSystemActionUsesExactInnerPair) {
  for(bool mixed:{false,true})for(bool merged:{false,true})
   for(int mode=0;mode<9;++mode){
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==3);
    options_.request_type=mode==2?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=mixed?"ふぉーてぃげーと":"しりょう",pv=mixed?"FortiGate":"資料",particle="を";
    const std::string sk="せってい",sv="設定",ending=mode==6?"し":"しませんでした";
    const auto action=pos_.GetUnknownId();
    dictionary_.extra_tokens.emplace_back(sk,sv,1300,action,action,
       mode==4?dictionary::Token::USER_DICTIONARY:dictionary::Token::NONE);
    const std::string second=mode==8?"設計":sv;
    const std::string third=mode==7?sk:"",third_value=mode==7?sv:"";
    const auto key=pk+particle+third+sk+sk+ending;
    const auto value=pv+particle+third_value+sv+second+ending;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==5)top->attributes=converter::Attribute::USER_DICTIONARY;
    const auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(!third.empty())add(sk.size(),sv.size(),sk.size(),sv.size());
    add(sk.size(),sv.size(),sk.size(),sv.size());
    if(merged)add(sk.size()+ending.size(),second.size()+ending.size(),sk.size(),second.size());
    else{add(sk.size(),second.size(),sk.size(),second.size());add(ending.size(),ending.size(),0,0);}
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+ending);EXPECT_EQ(c.key,key);
      EXPECT_EQ(c.effective_converted_segment_count(),1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedRepeatedCompletedEndingExplicitOnly) {
  constexpr uint16_t kMockGodanTaStem=1023;
  for(bool mixed:{false,true})for(int family=0;family<5;++family)
   for(bool split:{false,true})for(int mode=0;mode<9;++mode){
    if(split&&family!=1&&family!=2)continue;
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(true);
    options_.request_type=mode==2?RequestType::SUGGESTION:RequestType::CONVERSION;
    context_.set_is_private_input(mode==3);
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=mixed?"ふぉーてぃげーと":family==3?"しすてむ":"しりょう";
    const std::string pv=mixed?"FortiGate":family==3?"システム":"資料",particle=family==3?"は":"を";
    const std::array<std::string,5> keys={"さがし","ぬっ","あん","たいしょう","およみ"};
    const std::array<std::string,5> values={"探し","塗っ","編ん","対象","お読み"};
    const std::array<std::string,5> endings={"ませんでした","いただけますか","ください","ではありません","ください"};
    const auto& sk=keys[family];const auto& sv=values[family];const auto& complete=endings[family];
    const std::string marker=family==1?"て":family==2?"で":"";
    const auto verb=pos_.GetRekeyDesireVerbStemId();
    const auto noun=pos_.GetGeneralNounId();
    const uint16_t id=family==1||family==2?kMockGodanTaStem:family==3?noun:verb;
    if(mode!=4){
      if(family==4){
        dictionary_.extra_tokens.emplace_back(sk,sv,500,pos_.GetWeakCompoundVerbPrefixId(),verb,dictionary::Token::NONE);
        dictionary_.extra_tokens.emplace_back("よみ","読み",500,verb,verb,dictionary::Token::NONE);
      }else dictionary_.extra_tokens.emplace_back(sk,sv,500,id,id,dictionary::Token::NONE);
    }
    if(!marker.empty()&&mode!=5){
      const auto mark=marker=="て"?pos_.GetTeSuffixId():pos_.GetVerbSuffixId();
      dictionary_.extra_tokens.emplace_back(marker,marker,100,mark,mark,dictionary::Token::NONE);
    }
    // For non-marker lanes mode 5 protects the head instead.
    const std::string raw=mode==7?complete:mode==8?complete+complete+complete:complete+complete;
    const std::string native_tail=mode==6?"別語":raw;
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+native_tail;
    auto* top=Add(key,value);top->lid=noun;top->rid=pos_.GetFunctionalId();
    if(mode==5&&marker.empty())top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto len=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(len);
      if(len)top->inner_segment_boundary.push_back(*len);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){add(sk.size(),sv.size(),sk.size(),sv.size());add(marker.size(),marker.size(),0,0);}
    else add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size(),sv.size());
    add(raw.size(),native_tail.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+complete);EXPECT_EQ(c.key,key);
      EXPECT_EQ(c.effective_converted_segment_count(),1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedPureConnectivesPreserveExactNativeMarker) {
  constexpr uint16_t kMockGodanTaStem=1023;
  for(int family=0;family<5;++family)for(bool split:{false,true})
   for(int mode=0;mode<7;++mode){
    config_.set_rekey_correction_level(4);options_.request_type=RequestType::CONVERSION;
    context_.set_is_private_input(mode==4);
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk="かいぎ",pv="会議",particle="で";
    const std::string sk=family==0||family==3?"ぬっ":family==1||family==4?"あん":"たずねれ";
    const std::string sv=family==0||family==3?"塗っ":family==1||family==4?"編ん":"尋ねれ";
    const std::string marker=family==0?"て":family==1?"で":family==2?"ば":family==3?"た":"だ";
    const std::string good=family<=1?"ください":family==2?"よいでしょうか":"かもしれません";
    const std::string raw=mode==3?good:family<=1?"くたさい":family==2?"よいでしょか":"かもしれまません";
    const auto stem_id=mode==1?pos_.GetGeneralNounId():
        family==2?pos_.GetRekeyConditionalStemId():kMockGodanTaStem;
    const auto marker_id=marker=="ば"?pos_.GetRekeyConditionalMarkerId():
        marker=="て"?pos_.GetTeSuffixId():marker=="で"?pos_.GetVerbSuffixId():pos_.GetRekeyPastMarkerId();
    dictionary_.extra_tokens.emplace_back(sk,sv,500,stem_id,stem_id,dictionary::Token::NONE);
    if(mode!=2)dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    if(mode==6)dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::USER_DICTIONARY);
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+raw;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==5)top->attributes=converter::Attribute::USER_DICTIONARY;
    auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      auto lengths=converter::EncodeLengths(k,v,ck,cv);EXPECT_TRUE(lengths);
      if(lengths)top->inner_segment_boundary.push_back(*lengths);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){add(sk.size(),sv.size(),sk.size(),sv.size());add(marker.size(),marker.size(),0,0);}
    else add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size(),sv.size());
    add(raw.size(),raw.size(),0,0);
    EXPECT_EQ(Run(key),mode==0)<<key<<"/"<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);const auto& c=seg.candidate(1);
      EXPECT_EQ(c.value,pv+particle+sv+marker+good);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      bool reversible=false;
      const auto repaired=family<=1?rekey::RepairTeFormAuxiliary(raw,raw,&reversible):
          family==2?rekey::RepairNativeConditionalClause(raw,raw,&reversible):
                    rekey::RepairNativePastClause(raw,raw,&reversible);
      ASSERT_TRUE(repaired);EXPECT_EQ(*repaired,good);
      EXPECT_EQ(bool(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),
                reversible&&rekey::IsReversibleLiveReadingEdit(raw,good));
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, CollapsedMixedPastAndConditionalRequireExactMarkers) {
  constexpr uint16_t kMockGodanTaStem=1023;
  ASSERT_TRUE(pos_.IsRekeyPastStem(kMockGodanTaStem));
  ASSERT_TRUE(pos_.IsRekeyTeVerbStem(kMockGodanTaStem));
  for(int prefix=0;prefix<2;++prefix)for(int family=0;family<3;++family)
   for(bool split:{false,true})for(int mode=0;mode<12;++mode){
    config_.set_rekey_correction_level(mode==1?3:4);
    config_.set_enable_rekey_lexicon(true);
    context_.set_is_private_input(mode==2);
    options_.request_type=mode==3?RequestType::SUGGESTION:RequestType::CONVERSION;
    dictionary_.extra_tokens.clear();segments_.Clear();
    const std::string pk=prefix==0?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix==0?"FortiGate":"12月5日",particle=prefix==0?"を":"までに";
    const std::string sk=family==0?"おくっ":family==1?"よん":"しらべれ";
    const std::string sv=family==0?"送っ":family==1?"読ん":"調べれ";
    const std::string marker=family==2?(mode==7?"た":"ば"):(family==0)!=(mode==7)?"た":"だ";
    const std::string good=family==2?"よいでしょうか":"かもしれません";
    const std::string raw=mode==8?good:family==2?"よいでしょか":"かもしれまません";
    const std::string tail=mode==9?"別語":raw;
    const auto verb_id=mode==4?pos_.GetGeneralNounId():
        family==2?pos_.GetRekeyConditionalStemId():kMockGodanTaStem;
    const auto marker_id=mode==5?pos_.GetGeneralNounId():
        marker=="ば"?pos_.GetRekeyConditionalMarkerId():pos_.GetRekeyPastMarkerId();
    dictionary_.extra_tokens.emplace_back(sk,sv,500,verb_id,verb_id,dictionary::Token::NONE);
    if(mode!=6)dictionary_.extra_tokens.emplace_back(marker,marker,100,marker_id,marker_id,dictionary::Token::NONE);
    const std::string key=pk+particle+sk+marker+raw,value=pv+particle+sv+marker+tail;
    auto* top=Add(key,value);top->lid=pos_.GetGeneralNounId();top->rid=pos_.GetFunctionalId();
    if(mode==10)top->attributes=converter::Attribute::USER_DICTIONARY;
    const auto add=[&](size_t k,size_t v,size_t ck,size_t cv){
      const auto lengths=converter::EncodeLengths(k,v,ck,cv);
      EXPECT_TRUE(lengths);if(lengths)top->inner_segment_boundary.push_back(*lengths);
    };
    add(pk.size()+particle.size(),pv.size()+particle.size(),pk.size(),pv.size());
    if(split){
      add(sk.size(),sv.size(),sk.size(),sv.size());
      if(mode==11)add(marker.size()+raw.size(),marker.size()+tail.size(),0,0);
      else {add(marker.size(),marker.size(),0,0);add(raw.size(),tail.size(),0,0);}
    }else{
      add(sk.size()+marker.size(),sv.size()+marker.size(),sk.size()+(mode==11?marker.size():0),
          sv.size()+(mode==11?marker.size():0));
      add(raw.size(),tail.size(),0,0);
    }
    EXPECT_EQ(Run(key),mode==0)<<key<<" / "<<mode;
    const auto& seg=segments_.conversion_segment(0);EXPECT_EQ(seg.candidate(0).value,value);
    if(mode==0){
      ASSERT_EQ(seg.candidates_size(),2);
      const auto& c=seg.candidate(1);EXPECT_EQ(c.value,pv+particle+sv+marker+good);
      EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(seg.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, NativePoliteDependentClauseKeepsTenseNegationAndVerb) {
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  auto* stem=Add("おくり","送り");
  stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("ませんでした","ませんでした");
  Add("のて","のて");
  ASSERT_TRUE(Run("しりょうをおくりませんでしたのて"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送り");
  const auto& tail=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(tail.value,"ませんでしたので");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(tail.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes&converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("ましたのて","ましたのて");Add("、","、");Add("かくにん","確認");
  ASSERT_TRUE(Run("おくりましたのて、かくにん"));
  const auto& inner=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(inner.value,"ましたので、確認");
  EXPECT_FALSE(inner.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_EQ(segments_.conversion_segment(3).candidate(0).value,"確認");
  for(const char* ending:{"ますか","ますの","ましたので","ませんでしたけれど"}){
    segments_.Clear();stem=Add("おくり","送り");
    stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
    Add(ending,ending);EXPECT_FALSE(Run(std::string("おくり")+ending));
  }
  segments_.Clear();stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("ますのて","ますのて");EXPECT_FALSE(Run("おくりますのて"));
  segments_.Clear();stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("ますのて","ますのて");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくりますのて"));
}

TEST_F(RekeyCorrectionTest, NativeNegativeDesireAndPlainConnectorsPreserveMeaning) {
  config_.set_rekey_correction_level(4);
  struct Example {const char* key;const char* value;uint16_t pos;const char* typo;const char* corrected;bool preview;};
  const Example cases[]={
    {"おくら","送ら",pos_.GetRekeyNegativeVerbStemId(),"ないのて","ないので",true},
    {"おくら","送ら",pos_.GetRekeyNegativeVerbStemId(),"なかったけれとも","なかったけれども",true},
    {"おくり","送り",pos_.GetRekeyDesireVerbStemId(),"たいのて","たいので",true},
    {"おくり","送り",pos_.GetRekeyDesireVerbStemId(),"たくないけと","たくないけど",true},
    {"しらべる","調べる",pos_.GetRekeyTerminalVerbId(),"のて","ので",false},
    {"むずかしい","難しい",pos_.GetRekeyTerminalAdjectiveId(),"けれと","けれど",false}
  };
  for(const auto& e:cases){
    segments_.Clear();auto* stem=Add(e.key,e.value);stem->lid=stem->rid=e.pos;
    stem->content_key=e.key;stem->content_value=e.value;Add(e.typo,e.typo);
    ASSERT_TRUE(Run(std::string(e.key)+e.typo)) << e.typo;
    const auto& c=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(c.value,e.corrected);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_EQ(bool(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),e.preview);
    EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,e.value);
  }
  for(const char* ending:{"ないので","なかったけれど","ないの","ないか"}){
    segments_.Clear();auto* stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
    Add(ending,ending);EXPECT_FALSE(Run(std::string("おくら")+ending));
  }
  segments_.Clear();auto* stem=Add("しらべる","調べる");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("のて","のて");EXPECT_FALSE(Run("しらべるのて"));
  segments_.Clear();stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  Add("ないのて","ないのて");Add("、","、");Add("かくにん","確認");
  ASSERT_TRUE(Run("おくらないのて、かくにん"));
  const auto& inner=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(inner.value,"ないので、確認");
  EXPECT_FALSE(inner.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
}
TEST_F(RekeyCorrectionTest, NativeHonorificArbitraryStemPreservesPrefix) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("およみ","お読み");
  stem->lid=pos_.GetWeakCompoundVerbPrefixId();stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("いただけまませんか","いただけまませんか");
  ASSERT_TRUE(Run("およみいただけまませんか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"お読み");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"いただけませんか");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
              converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  auto* prefix=Add("お","お");prefix->lid=prefix->rid=pos_.GetWeakCompoundVerbPrefixId();
  stem=Add("かえり","帰り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("くたさい","くたさい");
  ASSERT_TRUE(Run("おかえりくたさい"));
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"ください");
  segments_.Clear();
  prefix=Add("お","お");prefix->lid=prefix->rid=pos_.GetGeneralNounId();
  stem=Add("かえり","帰り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("くたさい","くたさい");
  EXPECT_FALSE(Run("おかえりくたさい"));
}

TEST_F(RekeyCorrectionTest, MixedGrammarTailRetainsUnchangedNativeKanji) {
  config_.set_rekey_correction_level(4);
  auto* verb=Add("よむ","読む");verb->lid=verb->rid=pos_.GetRekeyTerminalVerbId();
  verb->content_key="よむ";verb->content_value="読む";
  Add("と","と");Add("おもい","思い");Add("まます","まます");
  ASSERT_TRUE(Run("よむとおもいまます"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読む");
  const auto& candidate=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(candidate.value,"と思います");
  EXPECT_EQ(candidate.effective_converted_segment_count(),3);
  EXPECT_TRUE(candidate.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(candidate.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  verb=Add("よむ","読む");verb->lid=verb->rid=pos_.GetRekeyTerminalVerbId();
  verb->content_key="よむ";verb->content_value="読む";
  Add("と","と");Add("おもいまます","思いまます");
  EXPECT_FALSE(Run("よむとおもいまます"));
}
TEST_F(RekeyCorrectionTest, FixedSokuonRepairPreservesTenseAndRequiresSelection) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  stem->content_key="おくら";stem->content_value="送ら";
  Add("なかた","なかた");
  ASSERT_TRUE(Run("おくらなかた"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送ら");
  const auto& repaired=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repaired.value,"なかった");
  EXPECT_FALSE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::NO_TOP);
  segments_.Clear();
  stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  stem->content_key="おくら";stem->content_value="送ら";
  Add("なかた","中田");
  EXPECT_FALSE(Run("おくらなかた"));
  segments_.Clear();
  stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  stem->content_key="おくら";stem->content_value="送ら";
  Add("なかた","なかた");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくらなかた"));
}
TEST_F(RekeyCorrectionTest, NativeNegativeAuxiliaryPreservesVerbAndNegation) {
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  auto* stem=Add("おくら","送ら");
  stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  Add("なかか","なかか");Add("った","った");
  ASSERT_TRUE(Run("しりょうをおくらなかかった"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送ら");
  const auto& tail=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(tail.value,"なかった");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("しらべ","調べ");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  Add("なない","なない");
  ASSERT_TRUE(Run("しらべなない"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"ない");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("なかかった","なかかった");
  EXPECT_FALSE(Run("おくらなかかった"));
  segments_.Clear();
  stem=Add("おくった","送った");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("なかかった","なかかった");
  EXPECT_FALSE(Run("おくったなかかった"));
  segments_.Clear();
  stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  Add("なかった","なかった");
  EXPECT_FALSE(Run("おくらなかった"));
  segments_.Clear();
  stem=Add("おくら","送ら");stem->lid=stem->rid=pos_.GetRekeyNegativeVerbStemId();
  Add("なかかった","なかかった");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくらなかかった"));
}

TEST_F(RekeyCorrectionTest, NativeDesireAuxiliaryKeepsVerbAndPolarity) {
  config_.set_rekey_correction_level(4);
  Add("しりょうを","資料を");
  auto* stem=Add("おくり","送り");
  stem->lid=stem->rid=pos_.GetRekeyDesireVerbStemId();
  Add("たくく","たくく");Add("なかった","なかった");
  ASSERT_TRUE(Run("しりょうをおくりたくくなかった"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"送り");
  const auto& tail=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(tail.value,"たくなかった");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("しらべ","調べ");stem->lid=stem->rid=pos_.GetRekeyDesireVerbStemId();
  Add("たたい","たたい");
  ASSERT_TRUE(Run("しらべたたい"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"たい");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("たくくなかった","たくくなかった");
  EXPECT_FALSE(Run("おくりたくくなかった"));
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetRekeyDesireVerbStemId();
  Add("たくなかった","たくなかった");
  EXPECT_FALSE(Run("おくりたくなかった"));
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetRekeyDesireVerbStemId();
  Add("たくくなかった","たくくなかった");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくりたくくなかった"));
}

TEST_F(RekeyCorrectionTest, NativeCopulaKeepsNominalPredicate) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("たいしょう","対象");
  stem->lid=stem->rid=pos_.GetRekeyCopulaNominalId();
  Add("ではあり","ではあり");Add("まません","まません");
  ASSERT_TRUE(Run("たいしょうではありまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"対象");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"ではありません");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("たいしょう","対象");stem->lid=stem->rid=pos_.GetRekeyCopulaNominalId();
  Add("でです","でです");
  ASSERT_TRUE(Run("たいしょうでです"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"です");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetRekeyDesireVerbStemId();
  Add("ではありまません","ではありまません");
  EXPECT_FALSE(Run("おくりではありまません"));
  segments_.Clear();
  stem=Add("たいしょう","対象");stem->lid=stem->rid=pos_.GetRekeyCopulaNominalId();
  Add("ではありません","ではありません");
  EXPECT_FALSE(Run("たいしょうではありません"));
  segments_.Clear();
  stem=Add("たいしょう","対象");stem->lid=stem->rid=pos_.GetRekeyCopulaNominalId();
  Add("ではありまません","ではありまません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("たいしょうではありまません"));
}

TEST_F(RekeyCorrectionTest, NativeNaAdjectivePoliteTail) {
  constexpr uint16_t kMockNaAdjective=2018;  // data/test/dictionary/id.def
  ASSERT_TRUE(pos_.IsRekeyCopulaNominal(kMockNaAdjective));
  config_.set_rekey_correction_level(4);
  auto* stem=Add("かのう","可能");
  stem->lid=stem->rid=kMockNaAdjective;
  Add("ではあり","ではあり");Add("まません","まません");
  ASSERT_TRUE(Run("かのうではありまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"可能");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"ではありません");
  segments_.Clear();
  stem=Add("ひつよう","必要");
  stem->lid=kMockNaAdjective;stem->rid=pos_.GetUniqueNounId();
  Add("ではありまません","ではありまません");
  EXPECT_FALSE(Run("ひつようではありまません"));
  segments_.Clear();
  stem=Add("あんぜん","安全");stem->lid=stem->rid=kMockNaAdjective;
  Add("ではありません","ではありません");
  EXPECT_FALSE(Run("あんぜんではありません"));
  segments_.Clear();
  stem=Add("かのう","可能");stem->lid=stem->rid=kMockNaAdjective;
  Add("ではありまません","ではありまません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("かのうではありまません"));
}

TEST_F(RekeyCorrectionTest, NounReportConnectorKeepsNativeHead) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をふままえて","をふままえて");
  ASSERT_TRUE(Run("しりょうをふままえて"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"をふまえて");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).attributes&converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();noun=Add("しょうがい","障害");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("によよって","によよって");
  ASSERT_TRUE(Run("しょうがいによよって"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"によって");
  segments_.Clear();noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetUniqueNounId();
  Add("をふままえて","をふままえて");
  EXPECT_FALSE(Run("しりょうをふままえて"));
  segments_.Clear();noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をふまえて","をふまえて");EXPECT_FALSE(Run("しりょうをふまえて"));
  segments_.Clear();noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をふままえて","をふままえて");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをふままえて"));
}

TEST_F(RekeyCorrectionTest, NounReportConnectorInteriorEditsStayAnchored) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("しりょう","資料");
  noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をたいしょとうして","をたいしょとうして");
  ASSERT_TRUE(Run("しりょうをたいしょとうして"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料");
  const auto& swap=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(swap.value,"をたいしょうとして");
  EXPECT_TRUE(swap.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(swap.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("のじょうきょにおうじて","のじょうきょにおうじて");
  ASSERT_TRUE(Run("しりょうのじょうきょにおうじて"));
  const auto& omission=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(omission.value,"のじょうきょうにおうじて");
  EXPECT_TRUE(omission.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(omission.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetUniqueNounId();
  Add("をたいしょとうして","をたいしょとうして");
  EXPECT_FALSE(Run("しりょうをたいしょとうして"));
  segments_.Clear();
  noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をたいしょうとして","をたいしょうとして");
  EXPECT_FALSE(Run("しりょうをたいしょうとして"));
  segments_.Clear();
  noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("をたいしょとうして","をたいしょとうして");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをたいしょとうして"));
}

TEST_F(RekeyCorrectionTest, NounAttributiveConnectorOnlyRepairsWitnessedTail) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("しょうがい","障害");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("にきいいんする","にきいいんする");
  ASSERT_TRUE(Run("しょうがいにきいいんする"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"障害");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"にきいんする");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).attributes&converter::Attribute::NO_LEARNING);
  segments_.Clear();noun=Add("しょうがい","障害");noun->lid=noun->rid=pos_.GetUniqueNounId();
  Add("にきいいんする","にきいいんする");EXPECT_FALSE(Run("しょうがいにきいいんする"));
}

TEST_F(RekeyCorrectionTest, NounReportConnectorVettedDakuonAndSokuon) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("にもとついて","にもとついて");
  ASSERT_TRUE(Run("しりょうにもとついて"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料");
  const auto& repaired=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repaired.value,"にもとづいて");
  EXPECT_TRUE(repaired.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();noun=Add("しょうがい","障害");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("によて","によて");
  ASSERT_TRUE(Run("しょうがいによて"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"によって");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetGeneralNounId();
  Add("にしたかい","にしたかい");EXPECT_FALSE(Run("しりょうにしたかい"));
  segments_.Clear();noun=Add("しりょう","資料");noun->lid=noun->rid=pos_.GetUniqueNounId();
  Add("にもとついて","にもとついて");EXPECT_FALSE(Run("しりょうにもとついて"));
}

TEST_F(RekeyCorrectionTest, NativeAdjectiveKuRepairsNegativeAndTransition) {
  config_.set_rekey_correction_level(4);
  auto* adj=Add("むずかしく","難しく");adj->lid=adj->rid=pos_.GetRekeyContinuativeAdjectiveId();
  Add("ありませんででした","ありませんででした");
  ASSERT_TRUE(Run("むずかしくありませんででした"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"難しく");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"ありませんでした");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).attributes&converter::Attribute::NO_LEARNING);
  segments_.Clear();adj=Add("おそく","遅く");adj->lid=adj->rid=pos_.GetRekeyContinuativeAdjectiveId();
  Add("なりまましいた","なりまましいた"); // not a vetted grammar error
  EXPECT_FALSE(Run("おそくなりまましいた"));
  segments_.Clear();adj=Add("おそく","遅く");adj->lid=adj->rid=pos_.GetGeneralNounId();
  Add("ありませんででした","ありませんででした");EXPECT_FALSE(Run("おそくありませんででした"));
  segments_.Clear();adj=Add("むずかしく","難しく");adj->lid=adj->rid=pos_.GetRekeyContinuativeAdjectiveId();
  Add("なかった","なかった");EXPECT_FALSE(Run("むずかしくなかった"));
}

TEST_F(RekeyCorrectionTest, PlainFormalNominalCopulaPreservesNativePolarity) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("たいしょう","対象");noun->lid=noun->rid=pos_.GetRekeyCopulaNominalId();
  Add("であったたため","であったたため");
  ASSERT_TRUE(Run("たいしょうであったたため"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"対象");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"であったため");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).attributes&converter::Attribute::NO_LEARNING);
  segments_.Clear();noun=Add("ひつよう","必要");noun->lid=noun->rid=pos_.GetRekeyCopulaNominalId();
  Add("ではなかっったため","ではなかっったため");
  ASSERT_TRUE(Run("ひつようではなかっったため"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"ではなかったため");
  segments_.Clear();noun=Add("たいしょう","対象");noun->lid=noun->rid=pos_.GetRekeyCopulaNominalId();
  Add("であれば","であれば");EXPECT_FALSE(Run("たいしょうであれば"));
  segments_.Clear();noun=Add("むずかしい","難しい");noun->lid=noun->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("であったたため","であったたため");EXPECT_FALSE(Run("むずかしいであったたため"));
}

TEST_F(RekeyCorrectionTest, FormalReportGrammarRepairsOnlyProvenPredicate) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("おくる","送る");
  stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("かのうせせいがあります","かのうせせいがあります");
  ASSERT_TRUE(Run("おくるかのうせせいがあります"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送る");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"かのうせいがあります");
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("むずかしい","難しい");stem->lid=stem->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("おそれがああります","おそれがああります");
  ASSERT_TRUE(Run("むずかしいおそれがああります"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"おそれがあります");
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("かのうせせいがあります","かのうせせいがあります");
  EXPECT_FALSE(Run("おくるかのうせせいがあります"));
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("かのうせいがあります","かのうせいがあります");
  EXPECT_FALSE(Run("おくるかのうせいがあります"));
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("かのうせせいがあります","かのうせせいがあります");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくるかのうせせいがあります"));
}

TEST_F(RekeyCorrectionTest, NativeTerminalClauseKeepsOriginalVerbAndMeaning) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("おくる","送る");
  stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("ようにして","ようにして");Add("いただけまませんか","いただけまませんか");
  ASSERT_TRUE(Run("おくるようにしていただけまませんか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送る");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"ようにしていただけませんか");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("よむ","読む");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("ことができまませんでした","ことができまませんでした");
  ASSERT_TRUE(Run("よむことができまませんでした"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"ことができませんでした");
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetGeneralNounId();
  Add("ようにしていただけまませんか","ようにしていただけまませんか");
  EXPECT_FALSE(Run("おくるようにしていただけまませんか"));
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("ようにしていただけませんか","ようにしていただけませんか");
  EXPECT_FALSE(Run("おくるようにしていただけませんか"));
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("ようにしていただけまませんか","ようにしていただけまませんか");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくるようにしていただけまませんか"));
}

TEST_F(RekeyCorrectionTest, NativeJudgementPreservesOriginalPredicateAndUncertainty) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("むずかしい","難しい");
  stem->lid=stem->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("かもしれ","かもしれ");Add("まません","まません");
  ASSERT_TRUE(Run("むずかしいかもしれまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"難しい");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"かもしれません");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("おくる","送る");stem->lid=stem->rid=pos_.GetRekeyTerminalVerbId();
  Add("とはおもいまませんでした","とはおもいまませんでした");
  ASSERT_TRUE(Run("おくるとはおもいまませんでした"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"とはおもいませんでした");
  segments_.Clear();
  stem=Add("むずかしい","難しい");stem->lid=stem->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("でです","でです");
  ASSERT_TRUE(Run("むずかしいでです"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"です");
  EXPECT_FALSE(segments_.conversion_segment(1).candidate(1).ranking_constraints &
               converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  stem=Add("むずかしい","難しい");stem->lid=pos_.GetRekeyTerminalAdjectiveId();stem->rid=pos_.GetGeneralNounId();
  Add("かもしれまません","かもしれまません");
  EXPECT_FALSE(Run("むずかしいかもしれまません"));
  segments_.Clear();
  stem=Add("むずかしい","難しい");stem->lid=stem->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("かもしれません","かもしれません");
  EXPECT_FALSE(Run("むずかしいかもしれません"));
  segments_.Clear();
  stem=Add("むずかしい","難しい");stem->lid=stem->rid=pos_.GetRekeyTerminalAdjectiveId();
  Add("かもしれまません","かもしれまません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("むずかしいかもしれまません"));
}

TEST_F(RekeyCorrectionTest, NativePastClauseKeepsPastTenseAndOriginalPredicate) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("おくった","送った");
  stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyPastMarkerId();
  stem->content_key="おくっ";stem->content_value="送っ";
  Add("かもしれ","かもしれ");Add("まません","まません");
  ASSERT_TRUE(Run("おくったかもしれまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送った");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"かもしれません");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("よん","読ん");stem->lid=stem->rid=pos_.GetRekeyPastStemId();
  auto* past=Add("だ","だ");past->lid=past->rid=pos_.GetRekeyPastMarkerId();
  Add("ことがありまました","ことがありまました");
  ASSERT_TRUE(Run("よんだことがありまました"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読ん");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"だ");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"ことがありました");
  segments_.Clear();
  stem=Add("よん","読ん");stem->lid=stem->rid=pos_.GetGeneralNounId();
  past=Add("だ","だ");past->lid=past->rid=pos_.GetRekeyPastMarkerId();
  Add("ことがありまました","ことがありまました");
  EXPECT_FALSE(Run("よんだことがありまました"));
  segments_.Clear();
  stem=Add("おくった","送った");stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyPastMarkerId();
  Add("かもしれません","かもしれません");
  EXPECT_FALSE(Run("おくったかもしれません"));
  segments_.Clear();
  stem=Add("おくった","送った");stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyPastMarkerId();
  Add("かもしれまません","かもしれまません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくったかもしれまません"));
}

TEST_F(RekeyCorrectionTest, NativeAspectKeepsContinuousAndBenefactiveMeaning) {
  config_.set_rekey_correction_level(4);
  auto* stem=Add("おくっている","送っている");
  stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyAspectAuxiliaryId();
  stem->content_key="おくっ";stem->content_value="送っ";
  Add("かもしれ","かもしれ");Add("まません","まません");
  ASSERT_TRUE(Run("おくっているかもしれまません"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"送っている");
  const auto& tail=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(tail.value,"かもしれません");
  EXPECT_EQ(tail.effective_converted_segment_count(),2);
  EXPECT_TRUE(tail.ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(tail.attributes & converter::Attribute::NO_LEARNING);
  segments_.Clear();
  stem=Add("よんで","読んで");stem->lid=pos_.GetWeakCompoundVerbSuffixId();stem->rid=pos_.GetVerbSuffixId();
  stem->content_key="よん";stem->content_value="読ん";
  auto* aux=Add("いただく","頂く");aux->lid=aux->rid=pos_.GetRekeyAspectAuxiliaryId();
  Add("とはおもいまませんでした","とはおもいまませんでした");
  ASSERT_TRUE(Run("よんでいただくとはおもいまませんでした"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読んで");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"頂く");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"とはおもいませんでした");
  segments_.Clear();
  stem=Add("おくっている","送っている");stem->lid=pos_.GetGeneralNounId();stem->rid=pos_.GetRekeyAspectAuxiliaryId();
  Add("かもしれまません","かもしれまません");
  EXPECT_FALSE(Run("おくっているかもしれまません"));
  segments_.Clear();
  stem=Add("おくっている","送っている");stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyAspectAuxiliaryId();
  Add("かもしれません","かもしれません");
  EXPECT_FALSE(Run("おくっているかもしれません"));
  segments_.Clear();
  stem=Add("おくっている","送っている");stem->lid=pos_.GetRekeyPastStemId();stem->rid=pos_.GetRekeyAspectAuxiliaryId();
  Add("かもしれまません","かもしれまません");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("おくっているかもしれまません"));
}

TEST_F(RekeyCorrectionTest, NativeConditionalKeepsPredicateAndBaMarker) {
  config_.set_rekey_correction_level(4);
  auto* head=Add("わかれば","分かれば");
  head->lid=pos_.GetRekeyConditionalStemId();head->rid=pos_.GetRekeyConditionalMarkerId();
  head->content_key="わかれ";head->content_value="分かれ";
  Add("おしえていただけまますか","おしえていただけまますか");
  ASSERT_TRUE(Run("わかればおしえていただけまますか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"分かれば");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"おしえていただけますか");
  segments_.Clear();
  head=Add("たかけれ","高けれ");
  head->lid=head->rid=pos_.GetRekeyConditionalStemId();
  auto* marker=Add("ば","ば");marker->lid=marker->rid=pos_.GetRekeyConditionalMarkerId();
  Add("ごれんらくいただけまますか","ごれんらくいただけまますか");
  ASSERT_TRUE(Run("たかければごれんらくいただけまますか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"高けれ");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"ば");
  EXPECT_EQ(segments_.conversion_segment(2).candidate(1).value,"ごれんらくいただけますか");
  segments_.Clear();
  head=Add("わかれば","分かれば");head->lid=pos_.GetGeneralNounId();head->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  EXPECT_FALSE(Run("わかればおしえていただけまますか"));
  segments_.Clear();
  head=Add("わかれば","分かれば");head->lid=pos_.GetRekeyConditionalStemId();head->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけますか","おしえていただけますか");
  EXPECT_FALSE(Run("わかればおしえていただけますか"));
  segments_.Clear();
  head=Add("わかれば","分かれば");head->lid=pos_.GetRekeyConditionalStemId();head->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("わかればおしえていただけまますか"));
}

TEST_F(RekeyCorrectionTest, NativeLongConditionalNearEdgeOmissionExplicitOnly) {
  config_.set_rekey_correction_level(4);
  const auto add_conditional = [&](const char* typed) {
    auto* head=Add("わかれば","分かれば");
    head->lid=pos_.GetRekeyConditionalStemId();
    head->rid=pos_.GetRekeyConditionalMarkerId();
    head->content_key="わかれ";head->content_value="分かれ";
    Add(typed,typed);
  };
  for(const char* typed: {"おえていただけますか","おしえていただけまか"}){
    segments_.Clear();
    add_conditional(typed);
    ASSERT_TRUE(Run(std::string("わかれば")+typed));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"分かれば");
    const auto& target=segments_.conversion_segment(1);
    EXPECT_EQ(target.candidate(0).value,typed);
    ASSERT_GE(target.candidates_size(),2);
    const auto& repaired=target.candidate(1);
    EXPECT_EQ(repaired.value,"おしえていただけますか");
    EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(repaired.attributes&converter::Attribute::NO_LEARNING);
    EXPECT_FALSE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  for(const char* typed: {"おしえていただけますか","おしえていただけます","しえていただけますか"}){
    segments_.Clear();add_conditional(typed);
    EXPECT_FALSE(Run(std::string("わかれば")+typed));
  }
  segments_.Clear();add_conditional("おえていただけますか");
  segments_.mutable_conversion_segment(1)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("わかればおえていただけますか"));
  segments_.Clear();add_conditional("おしえていただけまか");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("わかればおしえていただけまか"));
}

TEST_F(RekeyCorrectionTest, NativeAuxiliaryMissingDakutenPreservesLexicalHead) {
  config_.set_rekey_correction_level(4);
  auto* head=Add("よんで","読んで");head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたけますか","いたたけますか");
  ASSERT_TRUE(Run("よんでいたたけますか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読んで");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"いただけますか");
  EXPECT_TRUE(segments_.conversion_segment(1).candidate(1).ranking_constraints & converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  head=Add("わかれば","分かれば");head->lid=pos_.GetRekeyConditionalStemId();head->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていたたけますか","おしえていたたけますか");
  ASSERT_TRUE(Run("わかればおしえていたたけますか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"分かれば");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"おしえていただけますか");
  segments_.Clear();
  head=Add("よんで","読んで");head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いただけますか","いただけますか");
  EXPECT_FALSE(Run("よんでいただけますか"));
  segments_.Clear();
  head=Add("よんで","読んで");head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたけますか","いたたけますか");
  context_.set_is_private_input(true);EXPECT_FALSE(Run("よんでいたたけますか"));
}
TEST_F(RekeyCorrectionTest, DuplicateNativeCaseParticlePreservesLexicalText) {
  config_.set_rekey_correction_level(4);
  const auto build=[&](bool merged_left,bool merged_right){
    segments_.Clear();
    auto* noun=Add(merged_left?"しりょうを":"しりょう",merged_left?"資料を":"資料");
    noun->lid=noun->rid=pos_.GetRekeyCopulaNominalId();
    if(merged_left){
      noun->rid=pos_.GetAdverbSegmentSuffixId();noun->content_key="しりょう";noun->content_value="資料";
    }else{
      auto* first=Add("を","を");first->lid=first->rid=pos_.GetAdverbSegmentSuffixId();
    }
    if(merged_right){
      auto* verb=Add("をかくにん","を確認");verb->lid=pos_.GetAdverbSegmentSuffixId();
      verb->rid=pos_.GetUnknownId();verb->content_key="かくにん";verb->content_value="確認";
    }else{
      auto* duplicate=Add("を","を");duplicate->lid=duplicate->rid=pos_.GetAdverbSegmentSuffixId();
      auto* verb=Add("かくにん","確認");verb->lid=verb->rid=pos_.GetUnknownId();
    }
    Add("してください","してください");
  };
  for(bool left:{false,true})for(bool right:{false,true}){
    build(left,right);
    const auto span=segments_.conversion_segments_size();
    ASSERT_TRUE(Run("しりょうををかくにんしてください"));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,left?"資料を":"資料");
    const auto& fixed=segments_.conversion_segment(0).candidate(1);
    EXPECT_EQ(fixed.value,"資料を確認してください");
    EXPECT_EQ(fixed.key,"しりょうををかくにんしてください");
    EXPECT_EQ(fixed.effective_converted_segment_count(),span);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  build(true,true);segments_.mutable_conversion_segment(1)->mutable_candidate(0)->lid=pos_.GetGeneralNounId();
  EXPECT_FALSE(Run("しりょうををかくにんしてください"));
  build(true,true);context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうををかくにんしてください"));
}


TEST_F(RekeyCorrectionTest, RepeatedNativeCasePhraseExplicitOnly) {
  config_.set_rekey_correction_level(4);
  const auto build=[&](bool left,bool right,bool joined,absl::string_view part) {
    segments_.Clear();
    Add("きょう","今日");
    auto noun=[&](bool merged){
      auto* n=Add(merged?"しりょうを":"しりょう",merged?"資料を":"資料");
      n->lid=n->rid=pos_.GetRekeyCopulaNominalId();
      if(merged){
        n->rid=pos_.GetAdverbSegmentSuffixId();
        n->content_key="しりょう";n->content_value="資料";
      }else{
        auto* p=Add("を","を");p->lid=p->rid=pos_.GetAdverbSegmentSuffixId();
      }
    };
    noun(left);noun(right);
    auto* verb=Add(joined?std::string("かくにん")+std::string(part):"かくにん",
                   joined?std::string("確認")+std::string(part):"確認");
    verb->lid=pos_.GetUnknownId();verb->rid=joined?pos_.GetFunctionalId():pos_.GetUnknownId();
    verb->content_key="かくにん";verb->content_value="確認";
    if(!joined)Add(part,part);
  };
  for(bool left:{false,true})for(bool right:{false,true})for(bool joined:{false,true}){
    build(left,right,joined,"しました");
    auto span=segments_.conversion_segments_size();
    ASSERT_TRUE(Run("きょうしりょうをしりょうをかくにんしました"));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"今日");
    const auto& s=segments_.conversion_segment(1);
    EXPECT_EQ(s.candidate(0).value,left?"資料を":"資料");
    const auto& fixed=s.candidate(1);
    EXPECT_EQ(fixed.value,"資料を確認しました");
    EXPECT_EQ(fixed.key,"しりょうをしりょうをかくにんしました");
    EXPECT_EQ(fixed.effective_converted_segment_count(),span-1);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(fixed.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(fixed.attributes&converter::Attribute::NO_LEARNING);
  }
  build(true,true,false,"し");EXPECT_FALSE(Run("きょうしりょうをしりょうをかくにんし"));
  build(true,true,true,"しました");
  context_.set_is_private_input(true);EXPECT_FALSE(Run("きょうしりょうをしりょうをかくにんしました"));context_.Clear();
  build(true,true,true,"しました");
  segments_.mutable_conversion_segment(2)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("きょうしりょうをしりょうをかくにんしました"));
  config_.set_rekey_correction_level(2);build(true,true,true,"しました");
  EXPECT_FALSE(Run("きょうしりょうをしりょうをかくにんしました"));
}

TEST_F(RekeyCorrectionTest, RepeatedSystemActionOnlyExplicitCandidate) {
  config_.set_rekey_correction_level(4);
  const auto build=[&](bool merged) {
    segments_.Clear();
    Add("しりょうを","資料を");
    auto* first=Add("かくにん","確認");
    first->lid=first->rid=pos_.GetRekeyCopulaNominalId();
    auto* second=Add(merged?"かくにんしました":"かくにん",merged?"確認しました":"確認");
    second->lid=pos_.GetRekeyCopulaNominalId();
    second->rid=merged?pos_.GetFunctionalId():pos_.GetRekeyCopulaNominalId();
    second->content_key="かくにん";second->content_value="確認";
    if(!merged)Add("しました","しました");
  };
  for(bool merged:{false,true}){
    build(merged);const auto span=segments_.conversion_segments_size();
    ASSERT_TRUE(Run("しりょうをかくにんかくにんしました"));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
    const auto& part=segments_.conversion_segment(1);
    EXPECT_EQ(part.candidate(0).value,"確認");
    const auto& fixed=part.candidate(1);
    EXPECT_EQ(fixed.key,"かくにんかくにんしました");
    EXPECT_EQ(fixed.value,"確認しました");
    EXPECT_EQ(fixed.effective_converted_segment_count(),span-1);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(fixed.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  }
  build(false);
  segments_.mutable_conversion_segment(1)->mutable_candidate(0)->value="架空";
  EXPECT_FALSE(Run("しりょうをかくにんかくにんしました"));
  build(true);context_.set_is_private_input(true);
  EXPECT_FALSE(Run("しりょうをかくにんかくにんしました"));
  context_.Clear();config_.set_rekey_correction_level(1);build(true);
  EXPECT_FALSE(Run("しりょうをかくにんかくにんしました"));
}
TEST_F(RekeyCorrectionTest, RepeatedCompletedAuxiliaryPreservesVerbAndNegation) {
  config_.set_rekey_correction_level(4);
  auto build=[&](bool te,absl::string_view ending,bool punctuated){
    segments_.Clear();
    auto* head=Add(te?"よんで":"おくり",te?"読んで":"送り");
    head->lid=pos_.GetWeakCompoundVerbSuffixId();
    head->rid=te?pos_.GetVerbSuffixId():pos_.GetWeakCompoundVerbSuffixId();
    if(te){head->content_key="よん";head->content_value="読ん";}
    Add(ending,ending);Add(ending,ending);
    if(punctuated){Add("。","。");Add("かくにん","確認");}
  };
  for(bool te:{false,true})for(bool punctuated:{false,true}){
    const std::string ending=te?"いただけませんか":"ませんでした";
    const std::string reading=std::string(te?"よんで":"おくり")+ending+ending+
        (punctuated?"。かくにん":"");
    build(te,ending,punctuated);
    ASSERT_TRUE(Run(reading));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,te?"読んで":"送り");
    const auto& fix=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(fix.value,ending+(punctuated?"。確認":""));
    EXPECT_EQ(fix.effective_converted_segment_count(),punctuated?4:2);
    EXPECT_TRUE(fix.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(fix.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_TRUE(fix.attributes&converter::Attribute::NO_LEARNING);
    build(te,ending,punctuated);context_.set_is_private_input(true);EXPECT_FALSE(Run(reading));context_.Clear();
    build(te,ending,punctuated);config_.set_rekey_correction_level(3);EXPECT_FALSE(Run(reading));
    config_.set_rekey_correction_level(4);
  }
  build(false,"ます",false);EXPECT_FALSE(Run("おくりますます"));
  build(true,"ください",false);
  segments_.mutable_conversion_segment(2)->mutable_candidate(0)->value="下さい";
  EXPECT_FALSE(Run("よんでくださいください"));
  build(true,"ください",true);
  segments_.mutable_conversion_segment(2)->mutable_candidate(0)->value="下さい";
  EXPECT_FALSE(Run("よんでくださいください。かくにん"));
}

TEST_F(RekeyCorrectionTest, InternalClausePreservesFollowingNativeTextExplicitly) {
  config_.set_rekey_correction_level(4);
  const auto build=[&](absl::string_view mark){
    segments_.Clear();
    auto* head=Add("よんで","読んで");
    head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
    head->content_key="よん";head->content_value="読ん";
    Add("いたたけますか","いたたけますか");Add(mark,mark);Add("かくにん","確認");
  };
  for(const auto* mark:{"、","。","！","？"}){
    build(mark);const std::string reading=std::string("よんでいたたけますか")+mark+"かくにん";
    ASSERT_TRUE(Run(reading));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読んで");
    const auto& fixed=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(fixed.value,std::string("いただけますか")+mark+"確認");
    EXPECT_EQ(fixed.key,std::string("いたたけますか")+mark+"かくにん");
    EXPECT_EQ(fixed.effective_converted_segment_count(),3);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(fixed.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_EQ(segments_.conversion_segment(3).candidate(0).value,"確認");
  }
  build("、");segments_.mutable_conversion_segment(2)->mutable_candidate(0)->value="。";
  EXPECT_FALSE(Run("よんでいたたけますか、かくにん"));
  segments_.Clear();
  auto* verb=Add("よむ","読む");verb->lid=verb->rid=pos_.GetRekeyTerminalVerbId();
  Add("と","と");Add("おもい","思い");Add("まます","まます");Add("。","。");Add("かくにん","確認");
  ASSERT_TRUE(Run("よむとおもいまます。かくにん"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"と思います。確認");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).effective_converted_segment_count(),5);
  segments_.Clear();
  auto* head=Add("よんで","読んで");
  head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたけますか","いたたけますか");Add("。","。");
  auto* stem=Add("おくり","送り");stem->lid=stem->rid=pos_.GetWeakCompoundVerbSuffixId();
  Add("まません","まません");Add("。","。");Add("かくにん","確認");
  ASSERT_TRUE(Run("よんでいたたけますか。おくりまません。かくにん"));
  const auto& multi=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(multi.value,"いただけますか。送りません。確認");
  EXPECT_EQ(multi.effective_converted_segment_count(),6);
  EXPECT_TRUE(multi.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(multi.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(multi.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run("よんでいたたけますか。おくりまません。かくにん"));
  build("、");segments_.mutable_conversion_segment(3)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("よんでいたたけますか、かくにん"));
  build("、");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("よんでいたたけますか、かくにん"));
}
TEST_F(RekeyCorrectionTest, WholePunctuatedCompositionKeepsNativePredicateFamilies) {
  config_.set_rekey_correction_level(4);
  struct Example {
    const char *head,*surface,*content_key,*content_value,*typed,*fixed;
    uint16_t lid,rid;
  };
  const Example examples[]={
    {"おくった","送った","おくっ","送っ","ことがありまました","ことがありました",
     pos_.GetRekeyPastStemId(),pos_.GetRekeyPastMarkerId()},
    {"おくっている","送っている","おくっ","送っ","かもしれまません","かもしれません",
     pos_.GetRekeyPastStemId(),pos_.GetRekeyAspectAuxiliaryId()},
    {"わかれば","分かれば","わかれ","分かれ","おしえていただけまますか","おしえていただけますか",
     pos_.GetRekeyConditionalStemId(),pos_.GetRekeyConditionalMarkerId()},
    {"およみ","お読み","およみ","お読み","いただけまませんか","いただけませんか",
     pos_.GetWeakCompoundVerbPrefixId(),pos_.GetWeakCompoundVerbSuffixId()},
  };
  for(const auto& item:examples){
    for(const char* mark:{"、","。","？","！"}){
      for(bool final:{false,true}){
        SCOPED_TRACE(item.head);
        segments_.Clear();
        std::string reading;
        if(final){Add("かくにん","確認");Add(mark,mark);reading=std::string("かくにん")+mark;}
        auto* head=Add(item.head,item.surface);
        head->content_key=item.content_key;head->content_value=item.content_value;
        head->lid=item.lid;head->rid=item.rid;
        Add(item.typed,item.typed);
        reading+=item.head;reading+=item.typed;
        if(!final){Add(mark,mark);Add("かくにん","確認");reading+=mark;reading+="かくにん";}
        else{Add("。","。");reading+="。";}
        ASSERT_TRUE(Run(reading));
        const size_t index=final?3:1;
        const auto& corrected=segments_.conversion_segment(index).candidate(1);
        const std::string suffix=final?"。":std::string(mark)+"確認";
        EXPECT_EQ(corrected.value,std::string(item.fixed)+suffix);
        EXPECT_EQ(corrected.effective_converted_segment_count(),final?2:3);
        EXPECT_EQ(segments_.conversion_segment(index-1).candidate(0).value,item.surface);
        EXPECT_TRUE(corrected.ranking_constraints&converter::RankingConstraint::NO_TOP);
        EXPECT_FALSE(corrected.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
        EXPECT_TRUE(corrected.attributes&converter::Attribute::NO_LEARNING);
        EXPECT_FALSE(Run(reading));
      }
    }
  }
  // Separate witnessed clauses compose only as an explicit candidate,
  // including a final clause without punctuation. Nominal look-alikes remain protected.
  segments_.Clear();
  auto* past=Add("おくった","送った");
  past->lid=pos_.GetRekeyPastStemId();past->rid=pos_.GetRekeyPastMarkerId();
  Add("ことがありまました","ことがありまました");Add("。","。");
  auto* cond=Add("わかれば","分かれば");
  cond->lid=pos_.GetRekeyConditionalStemId();cond->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  ASSERT_TRUE(Run("おくったことがありまました。わかればおしえていただけまますか"));
  const auto& multi=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(multi.value,"ことがありました。分かればおしえていただけますか");
  EXPECT_EQ(multi.effective_converted_segment_count(),4);
  EXPECT_TRUE(multi.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(multi.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  segments_.Clear();
  Add("かくにん","確認");Add("。","。");
  cond=Add("わかれば","分かれば");
  cond->lid=pos_.GetGeneralNounId();cond->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  EXPECT_FALSE(Run("かくにん。わかればおしえていただけまますか"));
  // A split -ば must not inherit a conjugated stem across a delimiter.
  segments_.Clear();
  cond=Add("わかれ","分かれ");cond->lid=cond->rid=pos_.GetRekeyConditionalStemId();
  Add("。","。");
  auto* marker=Add("ば","ば");marker->lid=marker->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  EXPECT_FALSE(Run("わかれ。ばおしえていただけまますか"));
  // A valid split marker in the same clause remains usable.
  segments_.Clear();
  Add("かくにん","確認");Add("。","。");
  cond=Add("わかれ","分かれ");cond->lid=cond->rid=pos_.GetRekeyConditionalStemId();
  marker=Add("ば","ば");marker->lid=marker->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか");
  ASSERT_TRUE(Run("かくにん。わかればおしえていただけまますか"));
  EXPECT_EQ(segments_.conversion_segment(4).candidate(1).value,"おしえていただけますか");
  segments_.Clear();
  Add("かくにん","確認");Add("。","。");
  cond=Add("わかれば","分かれば");
  cond->lid=pos_.GetRekeyConditionalStemId();cond->rid=pos_.GetRekeyConditionalMarkerId();
  Add("おしえていただけまますか","おしえていただけまますか")->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("かくにん。わかればおしえていただけまますか"));
  segments_.mutable_conversion_segment(3)->mutable_candidate(0)->attributes=0;
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("かくにん。わかればおしえていただけまますか"));
}

TEST_F(RekeyCorrectionTest, LongBusinessCompositionExplicitOnlyAndAllSurfacesPreserved) {
  config_.set_rekey_correction_level(4);
  std::string reading,expected;
  const auto build=[&](int clauses,bool marks=true) {
    segments_.Clear();reading.clear();expected.clear();
    for(int i=0;i<clauses;++i){
      const auto* noun=i%2?"せっていを":"しりょうを";
      const auto* surface=i%2?"設定を":"資料を";
      Add(noun,surface);reading+=noun;if(i)expected+=surface;
      auto* head=Add("よんで","読んで");
      head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
      head->content_key="よん";head->content_value="読ん";
      reading+="よんで";if(i)expected+="読んで";
      const auto* typed=i%2?"いただけますか":"いたたけますか";
      Add(typed,typed);reading+=typed;expected+="いただけますか";
      if(marks){const auto* mark=i%2?"、":"。";Add(mark,mark);reading+=mark;expected+=mark;}
    }
  };
  build(6);
  ASSERT_EQ(segments_.conversion_segments_size(),24);
  ASSERT_GT(reading.size(),rekey::kShortClauseReadingBytes);
  ASSERT_LE(reading.size(),rekey::kLongClauseReadingBytes);
  ASSERT_TRUE(Run(reading));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"資料を");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(0).value,"読んで");
  const auto& repaired=segments_.conversion_segment(2).candidate(1);
  EXPECT_EQ(repaired.value,expected);
  EXPECT_EQ(repaired.key,reading.substr(std::string("しりょうをよんで").size()));
  EXPECT_EQ(repaired.effective_converted_segment_count(),22);
  EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run(reading));
  build(6);Add("かくにん","確認");reading+="かくにん";
  EXPECT_FALSE(Run(reading));  // 25 units
  build(6);config_.set_rekey_correction_level(3);EXPECT_FALSE(Run(reading));
  config_.set_rekey_correction_level(4);build(6);options_.request_type=RequestType::PREDICTION;
  EXPECT_FALSE(Run(reading));options_.request_type=RequestType::CONVERSION;
  build(6);context_.set_is_private_input(true);EXPECT_FALSE(Run(reading));context_.Clear();
  build(6);segments_.mutable_conversion_segment(21)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(reading));
  build(6);segments_.mutable_conversion_segment(3)->mutable_candidate(0)->value="、";
  EXPECT_FALSE(Run(reading)); // punctuation mismatch is not a witnessed delimiter
  build(4,false);EXPECT_FALSE(Run(reading)); // no internal punctuation
  build(6);EXPECT_FALSE(Run(reading+"あ")); // incomplete query witness
}

TEST_F(RekeyCorrectionTest, NativeProcedureLexicalHeadsKeepBothObjectsAndExactConnective) {
  struct U{std::string k,v,ck,cv;};
  const auto noun=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool multi:{false,true})for(bool split:{false,true})for(int mode=0;mode<8;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==3?3:4);
    request_.set_rekey_app_style(0);context_.set_is_private_input(mode==4);
    options_.request_type=mode==5?RequestType::SUGGESTION:RequestType::CONVERSION;
    const std::string first=mode==1?"かにくん":"かくくにん";
    const std::string second=mode==2?"ていししゅつ":"ていしゅつ";
    const std::string second_value=mode==2?second:"提出";
    const std::string tail=mode==6?"しませんでし":"しませんでした";
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,noun,noun,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("たんとう","担当",1200,noun,noun,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
    if(mode!=7)dictionary_.extra_tokens.emplace_back("に","に",100,particle,particle,dictionary::Token::NONE);
    std::vector<U> a,b;
    if(split){
      a={{"しりょう","資料","しりょう","資料"},{"を","を","を","を"},
         {first,first,first,first},{"してから","してから","",""}};
      b={{"たんとう","担当","たんとう","担当"},{"に","に","に","に"},
         {second,second_value,second,second_value},{tail,tail,"",""}};
    }else{
      a={{"しりょうを","資料を","しりょう","資料"},{first+"してから",first+"してから",first,first}};
      b={{"たんとうに","担当に","たんとう","担当"},{second+tail,second_value+tail,second,second_value}};
    }
    auto add=[&](const std::vector<U>& units){
      std::string k,v;for(const auto& u:units){k+=u.k;v+=u.v;}
      auto* top=Add(k,v);top->lid=noun;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto encoded=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
        EXPECT_TRUE(encoded);if(encoded)top->inner_segment_boundary.push_back(*encoded);
      }
    };
    if(multi){add(a);add(b);}else{a.insert(a.end(),b.begin(),b.end());add(a);}
    const std::string typed="しりょうを"+first+"してからたんとうに"+second+tail;
    const std::string fixed="資料を確認してから担当に提出"+tail;
    const std::string original="資料を"+first+"してから"+(multi?"":"担当に"+second_value+tail);
    Run(typed);
    const auto& seg=segments_.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,original);
    const converter::Candidate* observed=nullptr;
    for(const auto& candidate:seg.candidates())if(candidate->value==fixed)observed=candidate;
    const bool valid=mode<=2;
    EXPECT_EQ(observed!=nullptr,valid)<<multi<<"/"<<split<<"/"<<mode;
    if(!valid||!observed)continue;
    EXPECT_EQ(observed->key,typed);
    EXPECT_EQ(observed->effective_converted_segment_count(),multi?2:1);
    EXPECT_TRUE(observed->ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_EQ(bool(observed->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!multi&&mode==0);
    EXPECT_TRUE(observed->attributes&converter::Attribute::NO_LEARNING);
  }
}



TEST_F(RekeyCorrectionTest, DoubleRawWorkLexicalHeadsAreIndependentAndExplicit) {
 struct U{std::string k,v,ck,cv;};
 const auto noun=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
 for(bool multi:{false,true})for(bool split:{false,true})for(bool joined:{false,true})for(int mode=0;mode<9;++mode){
  segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
  config_.set_rekey_correction_level(mode==2?3:4);context_.set_is_private_input(mode==3);
  request_.set_rekey_app_style(0);options_.request_type=mode==4?RequestType::SUGGESTION:RequestType::CONVERSION;
  const std::string n=mode==1?"しょりう":"しりりょう";
  const std::string a=mode==1?"かにくん":"かくくにん";
  const std::string tail=mode==5?"してくださ":mode==6?"してくたさい":"しませんでした";
  dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,noun,noun,dictionary::Token::NONE);
  if(mode!=7)dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
  if(mode==8)dictionary_.extra_tokens.emplace_back(n,n,1000,noun,noun,dictionary::Token::USER_DICTIONARY);
  std::vector<U> left,right;
  if(split)left={{n,n,n,n},{"を","を","を","を"}};
  else left={{n+"を",n+"を",n,n}};
  if(joined)right={{a+tail,a+tail,a,a}};
  else right={{a,a,a,a},{tail,tail,"",""}};
  auto add=[&](const std::vector<U>& parts){
    std::string k,v;for(const auto& u:parts){k+=u.k;v+=u.v;}
    auto* top=Add(k,v);top->lid=noun;top->rid=pos_.GetFunctionalId();
    for(const auto& u:parts){const auto encoded=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
      EXPECT_TRUE(encoded);if(encoded)top->inner_segment_boundary.push_back(*encoded);}
  };
  if(multi){add(left);add(right);}else{left.insert(left.end(),right.begin(),right.end());add(left);}
  const std::string typed=n+"を"+a+tail,fixed="資料を確認"+tail;
  Run(typed);
  const auto& seg=segments_.conversion_segment(0);
  EXPECT_EQ(seg.candidate(0).value,multi?n+"を":typed);
  const converter::Candidate* whole=nullptr;
  for(const auto& c:seg.candidates())if(c->value==fixed&&c->key==typed)whole=c;
  EXPECT_EQ(whole!=nullptr,mode<=1)<<multi<<"/"<<split<<"/"<<joined<<"/"<<mode;
  if(!whole)continue;
  EXPECT_EQ(whole->effective_converted_segment_count(),multi?2:1);
  EXPECT_TRUE(whole->ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(whole->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(whole->attributes&converter::Attribute::NO_LEARNING);
 }
}
TEST_F(RekeyCorrectionTest, NativeProcedureLexicalAndFinalAuxiliaryStayExplicit) {
 struct U{std::string k,v,ck,cv;};
 const auto noun=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
 for(bool multi:{false,true})for(bool split:{false,true})for(int mode=0;mode<8;++mode){
  segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
  config_.set_rekey_correction_level(mode==3?3:4);
  context_.set_is_private_input(mode==4);
  request_.set_rekey_app_style(0);
  options_.request_type=mode==5?RequestType::SUGGESTION:RequestType::CONVERSION;
  const std::string bad=mode==1?"かにくん":"かくくにん";
  const std::string tail=mode==2?"しまました":mode==6?"してくださ":"してくたさい";
  const std::string fixed_tail=mode==2?"しました":"してください";
  dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,noun,noun,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("たんとう","担当",1200,noun,noun,dictionary::Token::NONE);
  dictionary_.extra_tokens.emplace_back("を","を",100,particle,particle,dictionary::Token::NONE);
  if(mode!=7)dictionary_.extra_tokens.emplace_back("に","に",100,particle,particle,dictionary::Token::NONE);
  std::vector<U> a,b;
  if(split){
   a={{"しりょう","資料","しりょう","資料"},{"を","を","を","を"},{bad,bad,bad,bad},{"してから","してから","",""}};
   b={{"たんとう","担当","たんとう","担当"},{"に","に","に","に"},{"ていしゅつ","提出","ていしゅつ","提出"},{tail,tail,"",""}};
  }else{
   a={{"しりょうを","資料を","しりょう","資料"},{bad+"してから",bad+"してから",bad,bad}};
   b={{"たんとうに","担当に","たんとう","担当"},{"ていしゅつ"+tail,"提出"+tail,"ていしゅつ","提出"}};
  }
  auto add=[&](const std::vector<U>& units){
   std::string k,v;for(const auto& u:units){k+=u.k;v+=u.v;}
   auto* top=Add(k,v);top->lid=noun;top->rid=pos_.GetFunctionalId();
   for(const auto& u:units){
    const auto encoded=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
    EXPECT_TRUE(encoded);if(encoded)top->inner_segment_boundary.push_back(*encoded);
   }
  };
  if(multi){add(a);add(b);}else{a.insert(a.end(),b.begin(),b.end());add(a);}
  const std::string typed="しりょうを"+bad+"してからたんとうにていしゅつ"+tail;
  const std::string expected="資料を確認してから担当に提出"+fixed_tail;
  const std::string original="資料を"+bad+"してから"+(multi?"":"担当に提出"+tail);
  Run(typed);
  const auto& seg=segments_.conversion_segment(0);
  EXPECT_EQ(seg.candidate(0).value,original);
  const converter::Candidate* whole=nullptr;
  for(const auto& c:seg.candidates())if(c->value==expected&&c->key==typed)whole=c;
  const bool valid=mode<=2;
  EXPECT_EQ(whole!=nullptr,valid)<<multi<<"/"<<split<<"/"<<mode;
  if(!whole)continue;
  EXPECT_EQ(whole->effective_converted_segment_count(),multi?2:1);
  EXPECT_TRUE(whole->ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(whole->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(whole->attributes&converter::Attribute::NO_LEARNING);
 }
}

TEST_F(RekeyCorrectionTest, CollapsedRawWorkActionRetainsExactNativeCaseAndFiniteTail) {
  struct U{std::string k,v,ck,cv;};
  const auto noun=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool split:{false,true})for(bool joined:{false,true})for(bool multi:{false,true})
   for(int mode=0;mode<13;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==1?3:4);
    request_.set_rekey_app_style(mode==12?4:0);context_.set_is_private_input(mode==2);
    options_.request_type=mode==3?RequestType::SUGGESTION:RequestType::CONVERSION;
    const std::string bad=mode==4?"かくにん":mode==11?"かにくん":"かくくにん";
    const std::string mk="を",nk="しりょう",nv=mode==5?"不詳":"資料";
    const std::string shown=mode==7?"確認":bad;
    const std::string tail=mode==8?"しませんでし":"しませんでした";
    if(mode!=6)dictionary_.extra_tokens.emplace_back(mk,mk,100,particle,particle,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back(nk,"資料",1200,noun,noun,dictionary::Token::NONE);
    if(mode==9)dictionary_.extra_tokens.emplace_back(bad,bad,1000,noun,noun,dictionary::Token::USER_DICTIONARY);
    const std::string pk="きょうの",pv="今日の";
    std::vector<U> before{{pk,pv,pk,pv}};
    if(split){before.push_back({nk,nv,nk,nv});before.push_back({mk,mk,mk,mk});}
    else before.push_back({nk+mk,nv+mk,nk,nv});
    std::vector<U> after;
    if(joined)after.push_back({bad+tail,shown+tail,bad,shown});
    else {after.push_back({bad,shown,bad,shown});after.push_back({tail,tail,"",""});}
    auto add_units=[&](const std::vector<U>& units){
      std::string k,v;for(const auto& u:units){k+=u.k;v+=u.v;}
      auto* top=Add(k,v);top->lid=noun;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto len=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
        EXPECT_TRUE(len);if(len)top->inner_segment_boundary.push_back(*len);
      }
      if(mode==10&&!top->inner_segment_boundary.empty())top->inner_segment_boundary[0]=0;
    };
    if(multi){
      add_units(before);
      // Keep the actual raw action and its finite tail as a genuinely
      // decoded second outer candidate, not a synthetic split.
      if(joined){
        // The original key has a complete raw action and finite tail in one
        // actual inner unit; one recorded decoded boundary is still real.
        const auto& a=after.front();auto* top=Add(a.k,a.v);
        top->lid=top->rid=pos_.GetFunctionalId();
        auto len=converter::EncodeLengths(a.k.size(),a.v.size(),a.ck.size(),a.cv.size());
        ASSERT_TRUE(len);top->inner_segment_boundary.push_back(*len);
      }else add_units(after);
    }else{
      before.insert(before.end(),after.begin(),after.end());add_units(before);
    }
    const std::string k=pk+nk+mk+bad+tail;
    const bool valid=mode==0||mode==11;
    const bool changed=Run(k);
    const auto& first=segments_.conversion_segment(0);
    EXPECT_EQ(first.candidate(0).value,pv+nv+mk+(multi?"":shown+tail));
    const std::string expected=pv+"資料を確認"+tail;
    const converter::Candidate* whole=nullptr;
    for(const auto& c:first.candidates())
      if(c->value==expected&&c->key==k&&c->effective_converted_segment_count()==(multi?2:1)&&
          c->ranking_constraints&converter::RankingConstraint::NO_TOP)whole=c;
    EXPECT_EQ(whole!=nullptr,valid)<<split<<"/"<<joined<<"/"<<multi<<"/"<<mode;
    if(valid){
      EXPECT_TRUE(changed);if(!whole)continue;
      EXPECT_EQ(first.candidates_size(),2);
      EXPECT_EQ(bool(whole->ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!multi&&mode==0);
      EXPECT_TRUE(whole->attributes&converter::Attribute::NO_LEARNING);EXPECT_FALSE(Run(k));
    }else if(!multi||mode==2||mode==3||mode==9||mode==12){
      // Privacy, prediction, user dictionary and disabled style must
      // never produce a complete corrected action. A separately decoded
      // ordinary case can still have other legacy explicit suggestions.
      EXPECT_FALSE(whole);
      if(mode==2||mode==12)EXPECT_FALSE(changed);
    }else{
      // The existing legacy final-segment path is independent of the new
      // decoded-window witness. Any old candidate must leave the native
      // prefix intact, consume only the actual final segment and be marked
      // NO_TOP; lack of whole witness must never fabricate a full span.
      EXPECT_EQ(first.candidates_size(),1);
      const auto& last=segments_.conversion_segment(1);
      EXPECT_EQ(last.candidate(0).value,shown+tail);
      for(size_t j=1;j<last.candidates_size();++j){
        const auto& c=last.candidate(j);
        EXPECT_EQ(c.effective_converted_segment_count(),1);
        EXPECT_EQ(c.key,bad+tail);
        EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      }
    }
   }
}

TEST_F(RekeyCorrectionTest, ActualCollapsedWorkObjectKeepsNativePredicateAndPrefix) {
  struct U {std::string k,v,ck,cv;};
  const auto noun=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool split:{false,true})for(bool joined:{false,true})for(bool multi:{false,true})
   for(int mode=0;mode<14;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();config_.clear_rekey_typo_rules();
    config_.set_rekey_correction_level(mode==1?3:4);
    context_.set_is_private_input(mode==2);
    request_.set_rekey_app_style(mode==12?4:0);
    options_.request_type=mode==3?RequestType::SUGGESTION:RequestType::CONVERSION;
    const std::string bad=mode==4?"しりょう":mode==13?"しょりう":"しりりょう";
    const std::string shown=mode==7?"既知":bad,mark="を";
    const std::string ending=mode==8?"してくださ":"してください",head="かくにん",surface=mode==9?"確任":"確認";
    if(mode!=5)dictionary_.extra_tokens.emplace_back(mark,mark,100,particle,particle,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,noun,noun,dictionary::Token::NONE);
    if(mode==6)dictionary_.extra_tokens.emplace_back("しりょう","史料",1220,noun,noun,dictionary::Token::NONE);
    if(mode==10)dictionary_.extra_tokens.emplace_back(bad,bad,1100,noun,noun,dictionary::Token::USER_DICTIONARY);
    std::vector<U> objects;
    if(split){objects.push_back({bad,shown,bad,shown});objects.push_back({mark,mark,mark,mark});}
    else objects.push_back({bad+mark,shown+mark,bad,shown});
    std::vector<U> actions;
    if(joined)actions.push_back({head+ending,surface+ending,head,surface});
    else{actions.push_back({head,surface,head,surface});actions.push_back({ending,ending,"",""});}
    const std::string pk="きょうの",pv="今日の";
    auto add_units=[&](const std::vector<U>& units){
      std::string k,v;for(const auto& u:units){k+=u.k;v+=u.v;}
      auto* top=Add(k,v);
      top->lid=noun;top->rid=pos_.GetFunctionalId();
      for(const auto& u:units){
        const auto len=converter::EncodeLengths(u.k.size(),u.v.size(),u.ck.size(),u.cv.size());
        EXPECT_TRUE(len);if(len)top->inner_segment_boundary.push_back(*len);
      }
      if(mode==11&&!top->inner_segment_boundary.empty())top->inner_segment_boundary[0]=0;
    };
    // Multi-outer: raw object/particle lives in an independently collapsed
    // unit with a native prefix, never an invented synthetic inner boundary.
    if(multi){
      std::vector<U> first{{pk,pv,pk,pv}};first.insert(first.end(),objects.begin(),objects.end());
      add_units(first);
      for(const auto& u:actions){
        auto* top=Add(u.k,u.v);top->content_key=u.ck;top->content_value=u.cv;
        top->lid=top->rid=pos_.GetFunctionalId();
      }
    }else{
      std::vector<U> all{{pk,pv,pk,pv}};
      all.insert(all.end(),objects.begin(),objects.end());
      all.insert(all.end(),actions.begin(),actions.end());add_units(all);
    }
    const std::string key=pk+bad+mark+head+ending;
    const bool valid=mode==0||mode==13;
    EXPECT_EQ(Run(key),valid)<<split<<"/"<<joined<<"/"<<multi<<"/"<<mode;
    const auto& first=segments_.conversion_segment(0);
    EXPECT_EQ(first.candidate(0).value,pv+shown+mark+(multi?"":surface+ending));
    if(valid){
      ASSERT_EQ(first.candidates_size(),2);
      const auto& c=first.candidate(1);
      EXPECT_EQ(c.key,key);EXPECT_EQ(c.value,pv+"資料を"+surface+ending);
      EXPECT_EQ(c.effective_converted_segment_count(),multi?(joined?2:3):1);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(bool(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!multi&&mode==0);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(first.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, WorkObjectMistypePreservesNativePredicate) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool merged:{false,true})for(bool prefix:{false,true})
   for(bool swapped:{false,true})for(int mode=0;mode<10;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.set_rekey_correction_level(mode==1?3:4);
    context_.set_is_private_input(mode==2);
    options_.request_type=RequestType::CONVERSION;
    const std::string typed=swapped?"しょりう":"しりりょう";
    const std::string marker="を";
    const std::string key=(prefix?"きょうの":"")+typed+marker+
       (mode==7?"かくにんしてくださ":"かくにんしてください");
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
    if(mode==3)dictionary_.extra_tokens.emplace_back(typed,typed,1100,nominal,nominal,dictionary::Token::NONE);
    if(mode==4)dictionary_.extra_tokens.emplace_back("しりょう","史料",1220,nominal,nominal,dictionary::Token::NONE);
    if(mode==5)dictionary_.extra_tokens.emplace_back("しりょう","資料",900,nominal,nominal,dictionary::Token::USER_DICTIONARY);
    if(prefix)Add("きょうの","今日の");
    const size_t start=prefix?1:0;
    const std::string visible=mode==6?"尻料":typed;
    auto* n=Add(merged?typed+marker:typed,merged?visible+marker:visible);
    n->content_key=typed;n->content_value=visible;n->lid=nominal;
    n->rid=merged?(mode==8?nominal:particle):nominal;
    if(!merged){auto* p=Add(marker,marker);p->content_key.clear();p->content_value.clear();p->lid=p->rid=mode==8?nominal:particle;}
    auto* action=Add("かくにん",mode==9?"確任":"確認");
    action->lid=action->rid=pos_.GetUnknownId();
    Add(mode==7?"してくださ":"してください",mode==7?"してくださ":"してください");
    EXPECT_EQ(Run(key),mode==0)<<merged<<"/"<<prefix<<"/"<<swapped<<"/"<<mode;
    const auto& segment=segments_.conversion_segment(start);
    if(mode==0){
      ASSERT_EQ(segment.candidates_size(),2);
      const auto& repair=segment.candidate(1);
      EXPECT_EQ(repair.value,"資料を確認してください");
      EXPECT_EQ(repair.key,typed+marker+"かくにんしてください");
      EXPECT_EQ(repair.effective_converted_segment_count(),merged?3:4);
      EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(bool(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),!swapped);
      EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(segment.candidates_size(),1);
    EXPECT_EQ(segment.candidate(0).value,merged?visible+marker:visible);
    if(prefix)EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"今日の");
  }
}

TEST_F(RekeyCorrectionTest, WorkObjectOmittedKanaAndBareVowelPreserveNativePredicate) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool merged:{false,true})for(bool prefix:{false,true})
   for(bool omitted:{false,true})for(int mode=0;mode<10;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.set_rekey_correction_level(mode==1?3:4);
    context_.set_is_private_input(mode==2);
    options_.request_type=RequestType::CONVERSION;
    const std::string typed=omitted?"じうほう":"しいょう";
    const std::string target=omitted?"じょうほう":"しりょう";
    const std::string corrected=omitted?"情報":"資料";
    const std::string marker="を",ending=mode==7?"してくださ":"してください";
    const std::string key=(prefix?"きょうの":"")+typed+marker+"かくにん"+ending;
    dictionary_.extra_tokens.emplace_back(target,corrected,1200,nominal,nominal,dictionary::Token::NONE);
    if(mode==3)dictionary_.extra_tokens.emplace_back(typed,typed,1100,nominal,nominal,dictionary::Token::NONE);
    if(mode==4)dictionary_.extra_tokens.emplace_back(target,omitted?"上方":"史料",1220,nominal,nominal,dictionary::Token::NONE);
    if(mode==5)dictionary_.extra_tokens.emplace_back(target,corrected,900,nominal,nominal,dictionary::Token::USER_DICTIONARY);
    if(prefix)Add("きょうの","今日の");
    const size_t start=prefix?1:0;
    const std::string visible=mode==6?"既知":typed;
    auto* n=Add(merged?typed+marker:typed,merged?visible+marker:visible);
    n->content_key=typed;n->content_value=visible;n->lid=nominal;
    n->rid=merged?(mode==8?nominal:particle):nominal;
    if(!merged){auto* p=Add(marker,marker);p->content_key.clear();p->content_value.clear();p->lid=p->rid=mode==8?nominal:particle;}
    auto* action=Add("かくにん",mode==9?"確任":"確認");
    action->lid=action->rid=pos_.GetUnknownId();
    Add(ending,ending);
    EXPECT_EQ(Run(key),mode==0)<<merged<<"/"<<prefix<<"/"<<omitted<<"/"<<mode;
    const auto& segment=segments_.conversion_segment(start);
    if(mode==0){
      ASSERT_EQ(segment.candidates_size(),2);
      const auto& repair=segment.candidate(1);
      EXPECT_EQ(repair.value,corrected+"を確認してください");
      EXPECT_EQ(repair.key,typed+marker+"かくにんしてください");
      EXPECT_EQ(repair.effective_converted_segment_count(),merged?3:4);
      EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_EQ(bool(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW),omitted);
      EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(segment.candidates_size(),1);
    EXPECT_EQ(segment.candidate(0).value,merged?visible+marker:visible);
    if(prefix)EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"今日の");
  }
}

TEST_F(RekeyCorrectionTest, NativeCaseActionKeepsDestinationAndQualifiesPreview) {
  config_.set_rekey_correction_level(4);
  auto* noun=Add("かいぎで","会議で");
  noun->lid=pos_.GetGeneralNounId();noun->rid=pos_.GetAdverbSegmentSuffixId();
  noun->content_key="かいぎ";noun->content_value="会議";
  Add("かくにんして","確認して");
  Add("くたさい","くたさい");
  const std::string key="かいぎでかくにんしてくたさい";
  noun->rid=pos_.GetGeneralNounId();EXPECT_FALSE(Run(key));
  noun->rid=pos_.GetAdverbSegmentSuffixId();
  context_.set_is_private_input(true);EXPECT_FALSE(Run(key));context_.Clear();
  config_.set_rekey_correction_level(3);EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);ASSERT_TRUE(Run(key));
  EXPECT_EQ(segments_.conversion_segment(0).candidates_size(),1);
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"会議で");
  const auto& repaired=segments_.conversion_segment(1);
  ASSERT_EQ(repaired.candidates_size(),2);
  EXPECT_EQ(repaired.candidate(1).value,"確認してください");
  EXPECT_EQ(repaired.candidate(1).key,"かくにんしてくたさい");
  EXPECT_EQ(repaired.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(repaired.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(repaired.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.candidate(1).attributes&converter::Attribute::NO_LEARNING);
}
TEST_F(RekeyCorrectionTest, LongUnpunctuatedCaseActionExplicitOnly) {
  config_.set_rekey_correction_level(4);
  std::string key;
  auto put=[&](absl::string_view reading,absl::string_view value){
    key.append(reading.data(),reading.size());return Add(reading,value);
  };
  put("きのうの","昨日の");put("さぎょうで","作業で");put("ろぐを","ログを");
  put("しゅとくして","取得して");put("ないようを","内容を");put("せいりして","整理して");
  put("きょうの","今日の");auto* noun=put("かいぎで","会議で");
  noun->lid=pos_.GetGeneralNounId();noun->rid=pos_.GetAdverbSegmentSuffixId();
  noun->content_key="かいぎ";noun->content_value="会議";
  put("かくにんして","確認して");put("くたさい","くたさい");
  ASSERT_GT(segments_.conversion_segments_size(),rekey::kShortClauseUnits);
  noun->rid=pos_.GetGeneralNounId();EXPECT_FALSE(Run(key));
  noun->rid=pos_.GetAdverbSegmentSuffixId();
  config_.set_rekey_correction_level(3);EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);context_.set_is_private_input(true);EXPECT_FALSE(Run(key));context_.Clear();
  segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes=0;
  ASSERT_TRUE(Run(key));
  for(size_t i=0;i<8;++i)EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
  const auto& target=segments_.conversion_segment(8);
  ASSERT_EQ(target.candidates_size(),2);
  EXPECT_EQ(target.candidate(1).key,"かくにんしてくたさい");
  EXPECT_EQ(target.candidate(1).value,"確認してください");
  EXPECT_EQ(target.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(target.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(target.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(target.candidate(1).attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run(key));
}
TEST_F(RekeyCorrectionTest, LongUnpunctuatedObjectTailExplicitOnly) {
  config_.set_rekey_correction_level(4);
  std::string key;
  auto put=[&](absl::string_view reading,absl::string_view value){
    key.append(reading.data(),reading.size());return Add(reading,value);
  };
  put("きのうの","昨日の");put("さぎょうで","作業で");put("ろぐを","ログを");
  put("しゅとくして","取得して");put("ないようを","内容を");put("せいりして","整理して");
  put("きょうの","今日の");auto* object=put("しりょうを","資料を");
  put("かくにんして","確認して");put("くたさい","くたさい");
  ASSERT_GT(segments_.conversion_segments_size(),rekey::kShortClauseUnits);
  object->value="資料";EXPECT_FALSE(Run(key));object->value="資料を";
  config_.set_rekey_correction_level(3);EXPECT_FALSE(Run(key));
  config_.set_rekey_correction_level(4);context_.set_is_private_input(true);EXPECT_FALSE(Run(key));context_.Clear();
  segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run(key));segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes=0;
  ASSERT_TRUE(Run(key));
  for(size_t i=0;i<8;++i)EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
  const auto& target=segments_.conversion_segment(8);
  ASSERT_EQ(target.candidates_size(),2);
  EXPECT_EQ(target.candidate(1).key,"かくにんしてくたさい");
  EXPECT_EQ(target.candidate(1).value,"確認してください");
  EXPECT_EQ(target.candidate(1).effective_converted_segment_count(),2);
  EXPECT_TRUE(target.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(target.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(target.candidate(1).attributes&converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(Run(key));
}
TEST_F(RekeyCorrectionTest, LongWorkObjectUsesLatestVerifiedCaseExplicitOnly) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(const std::string marker:{"を","に","へ","で","と"})
   for(bool merged:{false,true})for(int mode=0;mode<12;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.set_rekey_correction_level(mode==1?3:4);
    context_.set_is_private_input(mode==2);
    options_.request_type=RequestType::CONVERSION;
    const std::string typed="じうほう",corrected="情報";
    std::string key;
    auto put=[&](absl::string_view reading,absl::string_view value){
      key.append(reading.data(),reading.size());return Add(reading,value);
    };
    put("きのうの","昨日の");put("さぎょうで","作業で");
    put("かくにんした","確認した");put("けっかに","結果に");
    put("もとづき","基づき");put("きょうの","今日の");put("かいぎで","会議で");
    dictionary_.extra_tokens.emplace_back("じょうほう",corrected,1200,nominal,nominal,dictionary::Token::NONE);
    if(mode==3)dictionary_.extra_tokens.emplace_back(typed,typed,1100,nominal,nominal,dictionary::Token::NONE);
    if(mode==4)dictionary_.extra_tokens.emplace_back("じょうほう","上方",1220,nominal,nominal,dictionary::Token::NONE);
    if(mode==5)dictionary_.extra_tokens.emplace_back("じょうほう",corrected,900,nominal,nominal,dictionary::Token::USER_DICTIONARY);
    const size_t start=segments_.conversion_segments_size();
    const std::string visible=mode==6?"既知":typed;
    auto* n=put(merged?typed+marker:typed,merged?visible+marker:visible);
    n->content_key=typed;n->content_value=visible;n->lid=nominal;
    n->rid=merged?(mode==8?nominal:particle):nominal;
    if(!merged){auto* p=put(marker,marker);p->content_key.clear();p->content_value.clear();p->lid=p->rid=mode==8?nominal:particle;}
    if(mode==10){auto* later=put("しりょうを","資料を");later->content_key="しりょう";later->content_value="資料";later->lid=nominal;later->rid=particle;}
    auto* action=put("かくにん",mode==9?"確任":"確認");action->lid=action->rid=pos_.GetUnknownId();
    const std::string ending=mode==7?"してくださ":"してください";
    put(ending,ending);
    if(mode==11)segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
    ASSERT_GT(segments_.conversion_segments_size(),rekey::kShortClauseUnits);
    const auto saved=segments_.conversion_segment(0).candidate(0).value;
    EXPECT_EQ(Run(key),mode==0)<<marker<<"/"<<merged<<"/"<<mode;
    for(size_t i=0;i<start;++i)EXPECT_EQ(segments_.conversion_segment(i).candidates_size(),1);
    const auto& segment=segments_.conversion_segment(start);
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,saved);
    EXPECT_EQ(segment.candidate(0).value,merged?visible+marker:visible);
    if(mode==0){
      ASSERT_EQ(segment.candidates_size(),2);
      const auto& repair=segment.candidate(1);
      EXPECT_EQ(repair.key,typed+marker+"かくにんしてください");
      EXPECT_EQ(repair.value,corrected+marker+"確認してください");
      EXPECT_EQ(repair.effective_converted_segment_count(),merged?3:4);
      EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(segment.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, WorkObjectPunctuationKeepsIndependentNativeClauses) {
  const auto nominal=pos_.GetGeneralNounId(),particle=pos_.GetAdverbSegmentSuffixId();
  for(bool merged:{false,true})for(bool two:{false,true})for(int mode=0;mode<6;++mode){
    segments_.Clear();dictionary_.extra_tokens.clear();
    config_.set_rekey_correction_level(mode==1?3:4);
    context_.set_is_private_input(mode==2);
    options_.request_type=RequestType::CONVERSION;
    dictionary_.extra_tokens.emplace_back("じょうほう","情報",1200,nominal,nominal,dictionary::Token::NONE);
    dictionary_.extra_tokens.emplace_back("しりょう","資料",1200,nominal,nominal,dictionary::Token::NONE);
    std::string key;
    auto put=[&](absl::string_view reading,absl::string_view value){
      key.append(reading.data(),reading.size());return Add(reading,value);
    };
    auto clause=[&](std::string typed){
      auto* n=put(merged?typed+"を":typed,merged?typed+"を":typed);
      n->content_key=typed;n->content_value=typed;n->lid=nominal;n->rid=merged?particle:nominal;
      if(!merged){auto* m=put("を","を");m->content_key.clear();m->content_value.clear();m->lid=m->rid=particle;}
      auto* act=put("かくにん","確認");act->lid=act->rid=pos_.GetUnknownId();
      put("してください","してください");
    };
    put("きょうの","今日の");
    const size_t start=segments_.conversion_segments_size();
    clause("じうほう");
    auto* mark=put("。","。");
    if(mode==3)mark->value="、";
    if(two){put("こんかいの","今回の");clause("しいょう");put(mode==4?"、":"。",mode==4?"、":"。");}
    if(mode==5)segments_.mutable_conversion_segment(0)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
    const bool expected=mode==0||mode==4;
    EXPECT_EQ(Run(key),expected)<<merged<<"/"<<two<<"/"<<mode;
    const auto& target=segments_.conversion_segment(start);
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"今日の");
    if(expected){
      ASSERT_EQ(target.candidates_size(),2);
      const auto& repair=target.candidate(1);
      const std::string value=std::string("情報を確認してください。")+
        (two?(mode==4?"今回のしいょうを確認してください、":"今回の資料を確認してください。"):"");
      EXPECT_EQ(repair.value,value);
      EXPECT_EQ(repair.key,key.substr(std::string("きょうの").size()));
      EXPECT_EQ(repair.effective_converted_segment_count(),segments_.conversion_segments_size()-start);
      EXPECT_TRUE(repair.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_FALSE(repair.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
      EXPECT_TRUE(repair.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(Run(key));
    }else EXPECT_EQ(target.candidates_size(),1);
  }
}

TEST_F(RekeyCorrectionTest, LongExplicitPersonalRulesKeepIndependentUnitsAndMarks) {
  config_.set_rekey_correction_level(4);
  auto* rule=config_.add_rekey_typo_rules();rule->set_typed("かくんに");rule->set_corrected("かくにん");
  rule->set_surface("確認");rule->set_allow_segments(true);
  std::string reading,expected;
  for(int i=0;i<6;++i){
    Add("しりょうを","資料を");Add("かくん","かくん");Add("に","に");Add("。","。");
    reading+="しりょうをかくんに。";if(i)expected+="資料を";expected+="確認。";
  }
  ASSERT_EQ(segments_.conversion_segments_size(),24);
  ASSERT_TRUE(Run(reading));
  const auto& repaired=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repaired.value,expected);
  EXPECT_EQ(repaired.effective_converted_segment_count(),23);
  EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.attributes&converter::Attribute::NO_LEARNING);
}

TEST_F(RekeyCorrectionTest, NativeGrammarKeepsExactTerminalPunctuation) {
  config_.set_rekey_correction_level(4);
  const auto build=[&](absl::string_view mark) {
    segments_.Clear();
    auto* head=Add("よんで","読んで");
    head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
    head->content_key="よん";head->content_value="読ん";
    Add("いたたけますか","いたたけますか");
    Add(mark,mark);
  };
  for(const auto* mark:{"。","！","？"}){
    build(mark);
    const std::string reading=std::string("よんでいたたけますか")+mark;
    ASSERT_TRUE(Run(reading));
    EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読んで");
    const auto& fixed=segments_.conversion_segment(1).candidate(1);
    EXPECT_EQ(fixed.key,std::string("いたたけますか")+mark);
    EXPECT_EQ(fixed.value,std::string("いただけますか")+mark);
    EXPECT_EQ(fixed.effective_converted_segment_count(),2);
    EXPECT_TRUE(fixed.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_EQ(segments_.conversion_segment(2).candidate(0).value,mark);
  }
  build("？");Add("！","！");
  ASSERT_TRUE(Run("よんでいたたけますか？！"));
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).value,"いただけますか？！");
  EXPECT_EQ(segments_.conversion_segment(1).candidate(1).effective_converted_segment_count(),3);
  build("、");EXPECT_FALSE(Run("よんでいたたけますか、"));
  build("。");segments_.mutable_conversion_segment(2)->mutable_candidate(0)->value="！";
  EXPECT_FALSE(Run("よんでいたたけますか。"));
  build("。");segments_.mutable_conversion_segment(2)->mutable_candidate(0)->attributes|=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(Run("よんでいたたけますか。"));
  build("。");context_.set_is_private_input(true);
  EXPECT_FALSE(Run("よんでいたたけますか。"));
}
TEST_F(RekeyCorrectionTest, TwoIndependentAuxiliaryTyposRequireExplicitChoice) {
  config_.set_rekey_correction_level(4);
  auto* head=Add("よんで","読んで");
  head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたけまますか","いたたけまますか");
  ASSERT_TRUE(Run("よんでいたたけまますか"));
  EXPECT_EQ(segments_.conversion_segment(0).candidate(0).value,"読んで");
  const auto& repaired=segments_.conversion_segment(1).candidate(1);
  EXPECT_EQ(repaired.value,"いただけますか");
  EXPECT_FALSE(repaired.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
  EXPECT_TRUE(repaired.ranking_constraints&converter::RankingConstraint::NO_TOP);
  segments_.Clear();
  head=Add("よんで","読んで");head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたたけますか","いたたたけますか");
  EXPECT_FALSE(Run("よんでいたたたけますか"));
  segments_.Clear();
  head=Add("よんで","読んで");head->lid=pos_.GetWeakCompoundVerbSuffixId();head->rid=pos_.GetVerbSuffixId();
  head->content_key="よん";head->content_value="読ん";
  Add("いたたけまますか","いたたけまますか");
  context_.set_is_private_input(true);
  EXPECT_FALSE(Run("よんでいたたけまますか"));
}
TEST(RekeyStemTest, AmbiguousNamesAndUsersBlockCorrections) {
  rekey::StemRanker rank;
  EXPECT_TRUE(rank.Consider("確認", 2000, true, false, false));
  EXPECT_TRUE(rank.Consider("確任", 2200, true, false, false));
  EXPECT_TRUE(rank.Finish().surface.empty());
  rekey::StemRanker names;
  EXPECT_TRUE(names.Consider("確認", 2000, true, false, false));
  EXPECT_TRUE(names.Consider("確任", 2400, false, false, true));
  EXPECT_TRUE(names.Finish().surface.empty());
  rekey::StemRanker users;
  EXPECT_TRUE(users.Consider("確認", 2000, true, false, false));
  EXPECT_FALSE(users.Consider("確任", 5000, false, true, false));
  EXPECT_TRUE(users.Finish().surface.empty());
}

}  // namespace
}  // namespace mozc
