#include "rewriter/rekey_template_rewriter.h"

#include <chrono>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "rewriter/rekey_tools.h"
#include "rewriter/rekey_network_match.h"

#include "composer/composer.h"
#include "composer/table.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/inner_segment.h"
#include "converter/segments.h"
#include "data_manager/testing/mock_data_manager.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/dictionary_token.h"
#include "dictionary/pos_matcher.h"
#include "request/options.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "testing/gunit.h"

namespace mozc {
class RekeyTemplateRewriterTestPeer {
 public:
  static rekey_tools::Ledger Snapshot(RekeyTemplateRewriter* rewriter) {
    std::lock_guard lock(rewriter->stats_mutex_);
    return rewriter->pending_.ledger;
  }
};
namespace {

void AddSegment(Segments* segments, const std::string& key) {
  Segment* segment = segments->push_back_segment();
  segment->set_key(key);
  auto* candidate = segment->add_candidate();
  candidate->key = key;
  candidate->content_key = key;
  candidate->value = key;
  candidate->content_value = key;
}

TEST(RekeyTemplateRewriterTest, ExplicitShortcutPreservesNormalCandidate) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "ていけい");
  ASSERT_TRUE(rewriter.Rewrite(request, &segments));
  const auto& segment = segments.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 4);
  EXPECT_EQ(segment.candidate(0).value, "ていけい");
  EXPECT_EQ(segment.candidate(1).value, "お世話になっております。");
  EXPECT_EQ(segment.candidate(1).description, "Rekey 定型文");
  EXPECT_TRUE(segment.candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(segment.candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
}

TEST(RekeyTemplateRewriterTest, CustomPhraseHonorsPrivacyAndOrdering) {
  config::Config config;
  auto* phrase = config.add_rekey_phrases();
  phrase->set_reading("れんらく");
  phrase->set_phrase("折り返しご連絡します。");
  RekeyTemplateRewriter rewriter;
  Segments segments;
  AddSegment(&segments, "れんらく");
  config.set_incognito_mode(true);
  EXPECT_FALSE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(config).Build(), &segments));
  config.set_incognito_mode(false);
  ASSERT_TRUE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(config).Build(), &segments));
  EXPECT_EQ(segments.conversion_segment(0).candidate(1).value, phrase->phrase());
  EXPECT_EQ(segments.conversion_segment(0).candidate(0).value, "れんらく");
  EXPECT_TRUE(segments.conversion_segment(0).candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
}

TEST(RekeyTemplateRewriterTest, ExplicitDynamicPhraseHonorsSelectionAndPrivacy) {
  RekeyTemplateRewriter rewriter;
  config::Config config;
  auto* phrase = config.add_rekey_phrases();
  phrase->set_reading("さぎょうにっし");
  phrase->set_phrase("作業日：{{rekey:今日}}");
  const auto request = ConversionRequestBuilder().SetConfig(config).Build();
  Segments s;
  AddSegment(&s, "さぎょうにっし");
  ASSERT_TRUE(rewriter.Rewrite(request, &s));
  const auto& segment = s.conversion_segment(0);
  EXPECT_EQ(segment.candidate(0).value, "さぎょうにっし");
  const auto& result = segment.candidate(1);
  EXPECT_TRUE(result.value.starts_with("作業日："));
  EXPECT_TRUE(result.value.find("{{") == std::string::npos);
  EXPECT_EQ(result.description, "Rekey 動的定型文");
  EXPECT_TRUE(result.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(result.attributes & converter::Attribute::NO_LEARNING);
  config.set_incognito_mode(true);
  Segments private_s;
  AddSegment(&private_s, "さぎょうにっし");
  EXPECT_FALSE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(config).Build(), &private_s));
}

TEST(RekeyTemplateRewriterTest, FillInPhraseNeverBecomesAnImeCandidate) {
  RekeyTemplateRewriter rewriter;
  config::Config config;
  config.set_rekey_correction_level(4);
  config.set_use_dictionary_suggest(true);
  auto* phrase=config.add_rekey_phrases();
  phrase->set_reading("ひなかたふぉーむ");
  phrase->set_phrase("対象：{{rekey-input:対象}} / {{rekey:今日}}");
  Segments full;
  AddSegment(&full,"ひなかたふぉーむ");
  const auto request=ConversionRequestBuilder().SetConfig(config)
      .SetKey("ひなかたふぉーむ").Build();
  EXPECT_FALSE(rewriter.Rewrite(request,&full));
  EXPECT_EQ(full.conversion_segment(0).candidates_size(),1);
  Segments prefix;
  AddSegment(&prefix,"ひなかた");
  const auto suggestion=ConversionRequestBuilder().SetConfig(config)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey("ひなかた").Build();
  rewriter.Rewrite(suggestion,&prefix);
  const auto& segment=prefix.conversion_segment(0);
  for (size_t i=0;i<segment.candidates_size();++i)
    EXPECT_EQ(segment.candidate(i).value.find("{{rekey-input:"),std::string::npos);
}

TEST(RekeyTemplateRewriterTest, PersonalPhrasesPredictWithoutReplacingTop) {
  RekeyTemplateRewriter rewriter;
  config::Config config;
  config.set_rekey_correction_level(4);
  config.set_use_dictionary_suggest(true);
  for (const auto& value : {"接続確認が完了しました。", "接続確認をお願いします。",
                            "接続確認の手順をご確認ください。"}) {
    auto* phrase = config.add_rekey_phrases();
    phrase->set_reading("せつぞくかくにん");
    phrase->set_phrase(value);
  }
  config.mutable_rekey_phrases(1)->set_favorite(true);
  const auto request = ConversionRequestBuilder().SetConfig(config)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey("せつぞく").Build();
  Segments segments;
  AddSegment(&segments, "せつぞく");
  ASSERT_TRUE(rewriter.Rewrite(request, &segments));
  const auto& segment = segments.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 4);
  EXPECT_EQ(segment.candidate(0).value, "せつぞく");
  EXPECT_EQ(segment.candidate(1).value, "接続確認をお願いします。");
  for (size_t i = 1; i < segment.candidates_size(); ++i) {
    const auto& c = segment.candidate(i);
    EXPECT_EQ(c.key, "せつぞく");
    EXPECT_EQ(c.description, "Rekey 予測");
    EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  }
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
}

TEST(RekeyTemplateRewriterTest, PersonalPhraseTypoPredictionIsBoundedAndOptional) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_use_spelling_correction(true);cfg.set_enable_rekey_lexicon(false);
  for(const auto* value:{"定期連絡を行いました。","定期連絡の確認をお願いします。","複数行\nコピー専用"}){
    auto* row=cfg.add_rekey_phrases();row->set_reading("ていきれんらくかくにんしました");
    row->set_phrase(value);
  }
  cfg.mutable_rekey_phrases(1)->set_favorite(true);
  commands::Context context;commands::Request style;
  auto run=[&](std::string key,std::string top,bool expect,std::string prefix=""){
    Segments s;AddSegment(&s,key);
    auto* part=s.mutable_conversion_segment(0);
    part->mutable_candidate(0)->value=top;
    const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(req,&s);
    EXPECT_EQ(part->candidate(0).value,top);
    std::vector<std::string> picks;
    for(size_t i=1;i<part->candidates_size();++i){
      const auto& c=part->candidate(i);
      if(c.value!=prefix+"定期連絡の確認をお願いします。"&&c.value!=prefix+"定期連絡を行いました。")continue;
      EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);picks.push_back(c.value);
    }
    if(expect){
      ASSERT_EQ(picks.size(),2);
      EXPECT_EQ(picks[0],prefix+"定期連絡の確認をお願いします。");
      EXPECT_EQ(picks[1],prefix+"定期連絡を行いました。");
      EXPECT_FALSE(rewriter.Rewrite(req,&s));
    }else EXPECT_TRUE(picks.empty());
  };
  const std::string key="ていきれれんらく";
  run(key,key,true);
  run("けんしょう。"+key,"検証。"+key,true,"検証。");
  run(key,"定期連絡",false);
  cfg.set_rekey_correction_level(3);run(key,key,false);
  cfg.set_rekey_correction_level(4);context.set_is_private_input(true);run(key,key,false);
  context.Clear();style.set_rekey_app_style(2);run(key,key,false);style.set_rekey_app_style(0);
  auto* exact=cfg.add_rekey_phrases();exact->set_reading(key+"です");exact->set_phrase("明示した登録を優先。");
  run(key,key,false);
}

TEST(RekeyTemplateRewriterTest, PersonalPhraseLongOmissionIsAnExplicitFallback) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_use_spelling_correction(true);cfg.set_enable_rekey_lexicon(false);
  auto* phrase=cfg.add_rekey_phrases();phrase->set_reading("ていきれんらくかくにんしました");phrase->set_phrase("定期連絡を確認しました。");
  commands::Context context;commands::Request style;
  const std::string typed="ていきれらくかくにん";  // internal omission of ん
  auto run=[&](std::string key,std::string native,bool expect,std::string prefix=""){
    Segments segments;AddSegment(&segments,key);
    auto* part=segments.mutable_conversion_segment(0);part->mutable_candidate(0)->value=native;
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(request,&segments);EXPECT_EQ(part->candidate(0).value,native);
    bool found=false;
    for(size_t i=1;i<part->candidates_size();++i){
      const auto& c=part->candidate(i);if(c.value!=prefix+"定期連絡を確認しました。")continue;
      found=true;EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_EQ(found,expect);
  };
  run(typed,typed,true);
  run("けんしょう。"+typed,"検証。"+typed,true,"検証。");
  run(typed,"定期連絡",false);
  cfg.set_rekey_correction_level(3);run(typed,typed,false);cfg.set_rekey_correction_level(4);
  context.set_is_private_input(true);run(typed,typed,false);context.Clear();
  auto* conflict=cfg.add_rekey_phrases();conflict->set_reading("ていきれすらくかくにんしました");conflict->set_phrase("別の明示登録。");
  run(typed,typed,false);
}

TEST(RekeyTemplateRewriterTest, PersonalPhraseModifierFallbackRemainsExplicit) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_use_spelling_correction(true);cfg.set_enable_rekey_lexicon(false);
  auto* phrase=cfg.add_rekey_phrases();
  phrase->set_reading("ていきれんらくかくにんしました");
  phrase->set_phrase("定期連絡を確認しました。");
  commands::Context context;commands::Request style;
  const std::string typed="ていきれんらくがくにん";
  auto run=[&](std::string key,std::string native,bool expect,std::string prefix=""){
    Segments segments;AddSegment(&segments,key);
    auto* part=segments.mutable_conversion_segment(0);part->mutable_candidate(0)->value=native;
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(request,&segments);EXPECT_EQ(part->candidate(0).value,native);
    bool found=false;
    for(size_t i=1;i<part->candidates_size();++i){
      const auto& c=part->candidate(i);if(c.value!=prefix+"定期連絡を確認しました。")continue;
      found=true;EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    }
    EXPECT_EQ(found,expect);
  };
  run(typed,typed,true);
  run("けんしょう。"+typed,"検証。"+typed,true,"検証。");
  run(typed,"定期連絡",false);
  run("ていきれんらくなくにん","ていきれんらくなくにん",false);
  cfg.set_rekey_correction_level(3);run(typed,typed,false);cfg.set_rekey_correction_level(4);
  context.set_is_private_input(true);run(typed,typed,false);context.Clear();
  auto* exact=cfg.add_rekey_phrases();exact->set_reading(typed+"です");exact->set_phrase("明示登録を優先。");
  run(typed,typed,false);
}

TEST(RekeyTemplateRewriterTest, PersonalCompletePhraseRepairIsExplicitAndUnique) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_use_spelling_correction(true);cfg.set_enable_rekey_lexicon(false);
  auto* phrase=cfg.add_rekey_phrases();
  phrase->set_reading("ていきれんらくかくにんしました");phrase->set_phrase("定期連絡を確認しました。");
  commands::Context context;commands::Request style;
  const std::string typed="ていきれんらくがくにんしました";
  auto run=[&](std::string key,std::string native,bool expect,std::string prefix=""){
    Segments segments;AddSegment(&segments,key);
    auto* part=segments.mutable_conversion_segment(0);part->mutable_candidate(0)->value=native;
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(request,&segments);EXPECT_EQ(part->candidate(0).value,native);
    size_t found=0;
    for(size_t i=1;i<part->candidates_size();++i){
      const auto& c=part->candidate(i);if(c.value!=prefix+"定期連絡を確認しました。")continue;
      ++found;EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
      EXPECT_FALSE(c.ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    }
    EXPECT_EQ(found,expect?1:0);
    if(expect)EXPECT_FALSE(rewriter.Rewrite(request,&segments));
  };
  run(typed,typed,true);
  run("けんしょう。"+typed,"検証。"+typed,true,"検証。");
  run(typed,"定期連絡を確認しました",false);
  cfg.set_rekey_correction_level(3);run(typed,typed,false);cfg.set_rekey_correction_level(4);
  cfg.set_use_spelling_correction(false);run(typed,typed,false);cfg.set_use_spelling_correction(true);
  context.set_is_private_input(true);run(typed,typed,false);context.Clear();
  auto* conflicting=cfg.add_rekey_phrases();conflicting->set_reading("ていきれんらくかくにんしましたです");conflicting->set_phrase("別の定型文。");
  run(typed,typed,false);cfg.mutable_rekey_phrases()->RemoveLast();
  auto* override=cfg.add_rekey_typo_rules();override->set_typed("がくにん");override->set_corrected("かくにん");
  run(typed,typed,false);
}

TEST(RekeyTemplateRewriterTest, PersonalPhraseTypoAfterWitnessedNativeConnector) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_use_spelling_correction(true);cfg.set_enable_rekey_lexicon(false);
  auto* phrase=cfg.add_rekey_phrases();
  phrase->set_reading("ていきれんらくかくにんしました");phrase->set_phrase("定期連絡を確認しました。");
  commands::Context context;commands::Request style;
  auto run=[&](std::string connector,std::string typed,bool marked,bool expect,
               bool converted=false,uint32_t attributes=0){
    const std::string head_key="かくにんした"+connector,head="確認した"+connector;
    const std::string key=head_key+typed,value=head+(converted?"別の意味":typed);
    Segments s;AddSegment(&s,key);auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=value;top->attributes|=attributes;
    if(marked){
      const auto a=converter::EncodeLengths(head_key.size(),head.size(),
          head_key.size()-connector.size(),head.size()-connector.size());
      const auto b=converter::EncodeLengths(typed.size(),value.size()-head.size(),typed.size(),value.size()-head.size());
      ASSERT_TRUE(a&&b);top->inner_segment_boundary={*a,*b};
    }
    const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(req,&s);
    EXPECT_EQ(s.conversion_segment(0).candidate(0).value,value);
    size_t found=0;
    for(size_t i=1;i<s.conversion_segment(0).candidates_size();++i){
      const auto& c=s.conversion_segment(0).candidate(i);
      if(c.value!=head+"定期連絡を確認しました。")continue;
      ++found;EXPECT_EQ(c.key,key);EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_EQ(found,expect?1:0);
  };
  const std::string incomplete="ていきれんらくがくにん",complete=incomplete+"しました";
  for(const auto* connector:{"ので","けれども","したら"}){
    run(connector,incomplete,true,true);
    run(connector,complete,true,true);
  }
  run("ので",incomplete,false,false);run("ので",complete,false,false);
  run("を",complete,true,false);run("ので",complete,true,false,true);
  run("ので",complete,true,false,false,converter::Attribute::NO_MODIFICATION);
  cfg.set_rekey_correction_level(3);run("ので",complete,true,false);cfg.set_rekey_correction_level(4);
  cfg.set_use_spelling_correction(false);run("ので",complete,true,false);cfg.set_use_spelling_correction(true);
  context.set_is_private_input(true);run("ので",complete,true,false);context.Clear();
  style.set_rekey_app_style(2);run("ので",complete,true,false);style.set_rekey_app_style(0);
  auto* conflicting=cfg.add_rekey_phrases();conflicting->set_reading(complete);conflicting->set_phrase("別の明示登録。");
  run("ので",complete,true,false);
}

TEST(RekeyTemplateRewriterTest, SharedBudgetKeepsExistingPredictionOrder) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  cfg.set_enable_rekey_lexicon(true);
  for (const auto* value : {"接続確認をお願いします。", "接続確認が完了しました。",
                            "接続確認の手順をご確認ください。"}) {
    auto* phrase = cfg.add_rekey_phrases();
    phrase->set_reading("せつぞくかくにん");
    phrase->set_phrase(value);
  }
  const auto request = ConversionRequestBuilder().SetConfig(cfg)
      .SetRequestType(ConversionRequest::SUGGESTION).SetKey("せつぞく").Build();
  Segments s;
  AddSegment(&s, "せつぞく");
  auto* segment = s.mutable_conversion_segment(0);
  auto* existing = segment->add_candidate();
  existing->key = existing->content_key = "せつぞく";
  existing->value = existing->content_value = "接続確認をお願いします。";
  existing->description = "Rekey 予測";
  existing->attributes |= converter::Attribute::NO_LEARNING;
  existing->ranking_constraints |= converter::RankingConstraint::NO_TOP;
  ASSERT_TRUE(rewriter.Rewrite(request, &s));
  ASSERT_EQ(segment->candidates_size(), 4);
  EXPECT_EQ(segment->candidate(0).value, "せつぞく");
  EXPECT_EQ(segment->candidate(1).value, "接続確認をお願いします。");
  EXPECT_EQ(segment->candidate(2).value, "接続確認が完了しました。");
  EXPECT_EQ(segment->candidate(3).value, "接続確認の手順をご確認ください。");
  EXPECT_FALSE(rewriter.Rewrite(request, &s));
  EXPECT_EQ(segment->candidates_size(), 4);
}

TEST(RekeyTemplateRewriterTest, PredictsITCatalogBeforeConversion) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  commands::Request style;
  commands::Context context;
  for (const auto& [key, expected] : {
      std::pair{"あくてぃぶ", "Active Directory"},
      std::pair{"すなっぷ", "スナップショット"},
      std::pair{"ふぉーてぃ", "FortiGate"}}) {
    Segments segments;
    AddSegment(&segments, key);
    const auto run = [&] {
      const auto request = ConversionRequestBuilder().SetConfig(cfg)
          .SetRequest(style).SetContext(context)
          .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
      return rewriter.Rewrite(request, &segments);
    };
    cfg.set_enable_rekey_lexicon(false);
    EXPECT_FALSE(run());
    cfg.set_enable_rekey_lexicon(true);
    context.set_is_private_input(true);
    EXPECT_FALSE(run());
    context.set_is_private_input(false);
    style.set_rekey_app_style(4);
    EXPECT_FALSE(run());
    style.set_rekey_app_style(0);
    ASSERT_TRUE(run());
    const auto& result = segments.conversion_segment(0);
    EXPECT_EQ(result.candidate(0).value, key);
    bool found = false;
    for (size_t i = 1; i < result.candidates_size(); ++i) {
      const auto& c = result.candidate(i);
      found |= c.value == expected;
      EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
      EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
    }
    EXPECT_TRUE(found);
    EXPECT_LE(result.candidates_size(), 4);
  }
}

TEST(RekeyTemplateRewriterTest, MistypedTechnicalPrefixIsExplicitOnly) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;cfg.set_enable_rekey_lexicon(true);
  cfg.set_use_dictionary_suggest(true);cfg.set_use_spelling_correction(true);
  cfg.set_rekey_correction_level(4);
  commands::Context context;commands::Request style;
  for (int form=0;form<3;++form) {
    const std::string prefix_key=form==0?"":form==1?"せっていを":"かくにんしました、";
    const std::string prefix=form==0?"":form==1?"設定を":"確認しました、";
    const std::string typed="ふぉーててぃげ",phonetic="フォーテティゲ";
    const std::string key=prefix_key+typed,value=prefix+phonetic;
    auto setup=[&](Segments* s,bool boundary,bool normal=true){
      AddSegment(s,key);
      auto* top=s->mutable_conversion_segment(0)->mutable_candidate(0);
      top->value=top->content_value=normal?value:prefix+"別の意味";
      if(form==1){
        auto a=converter::EncodeLengths(prefix_key.size(),prefix.size(),
          boundary?prefix_key.size()-3:prefix_key.size(),boundary?prefix.size()-3:prefix.size());
        auto b=converter::EncodeLengths(typed.size(),phonetic.size(),typed.size(),phonetic.size());
        ASSERT_TRUE(a&&b);top->inner_segment_boundary={*a,*b};
      }
    };
    auto run=[&](Segments* s){
      return rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg)
        .SetContext(context).SetRequest(style).SetKey(key)
        .SetRequestType(ConversionRequest::SUGGESTION).Build(),s);
    };
    Segments s;setup(&s,true);
    cfg.set_rekey_correction_level(3);EXPECT_FALSE(run(&s));
    cfg.set_rekey_correction_level(4);
    cfg.set_use_spelling_correction(false);EXPECT_FALSE(run(&s));
    cfg.set_use_spelling_correction(true);
    context.set_is_private_input(true);EXPECT_FALSE(run(&s));
    context.set_is_private_input(false);
    context.set_input_field_type(commands::Context::PASSWORD);EXPECT_FALSE(run(&s));
    context.set_input_field_type(commands::Context::NORMAL);
    style.set_rekey_app_style(4);EXPECT_FALSE(run(&s));style.set_rekey_app_style(0);
    cfg.set_enable_rekey_lexicon(false);EXPECT_FALSE(run(&s));cfg.set_enable_rekey_lexicon(true);
    if(form==1){Segments broken;setup(&broken,false);EXPECT_FALSE(run(&broken));}
    Segments other;setup(&other,true,false);EXPECT_FALSE(run(&other));
    auto* protected_c=s.mutable_conversion_segment(0)->add_candidate();
    protected_c->key=key;protected_c->value="辞書登録";
    protected_c->attributes|=converter::Attribute::USER_DICTIONARY;
    EXPECT_FALSE(run(&s));protected_c->attributes=0;
    ASSERT_TRUE(run(&s));
    const auto& seg=s.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,value);
    EXPECT_EQ(seg.candidate(1).value,prefix+"FortiGate");
    EXPECT_EQ(seg.candidate(1).key,key);
    EXPECT_TRUE(seg.candidate(1).attributes&converter::Attribute::NO_LEARNING);
    EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_FALSE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW);
    EXPECT_FALSE(run(&s));
  }
}

TEST(RekeyTemplateRewriterTest, NativeClauseContinuationKeepsInputAndTop) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  const std::string key = "せっていをへんこうしていま";
  Segments segments;
  AddSegment(&segments, key);
  auto* native = segments.mutable_conversion_segment(0)->mutable_candidate(0);
  native->value = native->content_value = "設定を変更していま";
  const auto run = [&](const commands::Context& context) {
    const auto request = ConversionRequestBuilder().SetConfig(cfg)
        .SetContext(context).SetRequestType(ConversionRequest::SUGGESTION)
        .SetKey(key).Build();
    return rewriter.Rewrite(request, &segments);
  };
  commands::Context context;
  context.set_is_private_input(true);
  EXPECT_FALSE(run(context));
  context.set_is_private_input(false);
  ASSERT_TRUE(run(context));
  const auto& result = segments.conversion_segment(0);
  ASSERT_EQ(result.candidates_size(), 3);
  EXPECT_EQ(result.candidate(0).value, "設定を変更していま");
  EXPECT_EQ(result.candidate(1).value, "設定を変更しています。");
  EXPECT_EQ(result.candidate(2).value, "設定を変更していました。");
  for (size_t i = 1; i < result.candidates_size(); ++i) {
    EXPECT_EQ(result.candidate(i).key, key);
    EXPECT_TRUE(result.candidate(i).ranking_constraints &
                converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(result.candidate(i).attributes & converter::Attribute::NO_LEARNING);
  }
  EXPECT_FALSE(run(context));
}

TEST(RekeyTemplateRewriterTest, NativePredicateContentContinuation) {
  mozc::testing::MockDataManager manager;
  dictionary::PosMatcher pos(manager.GetPosMatcherData());
  RekeyTemplateRewriter rewriter(pos);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  auto check=[&](const char* key,const char* value,const char* content_key,const char* content_value,
                 uint16_t lid,const std::vector<std::string>& expected){
    Segments s;AddSegment(&s,key);
    auto* native=s.mutable_conversion_segment(0)->mutable_candidate(0);
    native->value=value;native->content_key=content_key;native->content_value=content_value;
    native->lid=lid;native->rid=pos.GetFunctionalId();
    const auto req=ConversionRequestBuilder().SetConfig(cfg).SetKey(key)
        .SetRequestType(ConversionRequest::SUGGESTION).Build();
    EXPECT_EQ(rewriter.Rewrite(req,&s),!expected.empty());
    const auto& part=s.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,value);
    ASSERT_EQ(part.candidates_size(),expected.size()+1);
    for(size_t i=0;i<expected.size();++i){
      EXPECT_EQ(part.candidate(i+1).value,expected[i]);
      EXPECT_TRUE(part.candidate(i+1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    }
    EXPECT_FALSE(rewriter.Rewrite(req,&s));
  };
  check("おくりま","送りま","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送ります。","送りました。","送りません。"});
  check("おくりたい","送りたい","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送りたいです。","送りたいと思います。","送りたいのですが、"});
  check("おくりたいと","送りたいと","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送りたいと思います。","送りたいと考えています。"});
  check("おくりたくな","送りたくな","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送りたくないです。","送りたくなかったです。"});
  check("おくりた","送りた","おくり","送り",pos.GetRekeyDesireVerbStemId(),{});
  check("おくりたい","送りたい","おくり","送り",pos.GetGeneralNounId(),{});
  check("しらべるつも","調べるつも","しらべる","調べる",pos.GetRekeyTerminalVerbId(),
      {"調べるつもりです。","調べるつもりでした。"});
  check("しらべることになりま","調べることになりま","しらべる","調べる",pos.GetRekeyTerminalVerbId(),
      {"調べることになりました。","調べることになります。"});
  check("むずかしいつも","難しいつも","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),{});
  check("むずかしくなかっ","難しくなかっ","むずかしく","難しく",pos.GetRekeyContinuativeAdjectiveId(),
      {"難しくなかったです。","難しくなかったでしょうか。"});
  check("おそくなりま","遅くなりま","おそく","遅く",pos.GetRekeyContinuativeAdjectiveId(),
      {"遅くなります。","遅くなりました。","遅くなりません。"});
  check("おおくありませ","多くありませ","おおく","多く",pos.GetRekeyContinuativeAdjectiveId(),
      {"多くありません。","多くありませんでした。","多くありませんか。"});
  check("むずかしくなかっ","難しくなかっ","むずかしく","難しく",pos.GetGeneralNounId(),{});
  check("むずかしくなかった","難しくなかった","むずかしく","難しく",pos.GetRekeyContinuativeAdjectiveId(),{});
  check("おくりますの","送りますの","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送りますので、"});
  check("おくりませんでしたけ","送りませんでしたけ","おくり","送り",pos.GetRekeyDesireVerbStemId(),
      {"送りませんでしたけれど、","送りませんでしたけれども、","送りませんでしたけど、"});
  check("おくりますか","送りますか","おくり","送り",pos.GetRekeyDesireVerbStemId(),{});
  check("おくりますので","送りますので","おくり","送り",pos.GetRekeyDesireVerbStemId(),{});
  check("おくりますの","送りますの","おくり","送り",pos.GetGeneralNounId(),{});
  check("たいしょうではありませんの","対象ではありませんの","たいしょう","対象",pos.GetRekeyCopulaNominalId(),
      {"対象ではありませんので、"});
  check("むずかしいですの","難しいですの","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),
      {"難しいですので、"});
  check("おくらな","送らな","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らないです。","送らなかったです。","送らないでください。"});
  check("おくらないの","送らないの","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らないので、","送らないのですが、"});
  check("おくらなかったた","送らなかったた","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らなかったため、"});
  check("おくらなくても","送らなくても","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らなくてもよいです。","送らなくてもかまいません。"});
  check("おくらなければなりま","送らなければなりま","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らなければなりません。"});
  check("おくらないようにし","送らないようにし","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),
      {"送らないようにします。","送らないようにしてください。","送らないようにしています。"});
  check("おくらないの","送らないの","おくら","送ら",pos.GetGeneralNounId(),{});
  check("おくらない","送らない","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),{});
  check("おくらないか","送らないか","おくら","送ら",pos.GetRekeyNegativeVerbStemId(),{});
  check("おくりま","送りま","おくり","送り",pos.GetGeneralNounId(),{});
  check("おくりま","送りま","おくりま","送りま",pos.GetRekeyDesireVerbStemId(),{});
  check("たいしょうで","対象で","たいしょう","対象",pos.GetRekeyCopulaNominalId(),
      {"対象です。","対象でしょうか。","対象でした。"});
  check("たいしょうであ","対象であ","たいしょう","対象",pos.GetRekeyCopulaNominalId(),
      {"対象である。","対象であり、","対象であった。"});
  check("ひつようであることか","必要であることか","ひつよう","必要",pos.GetRekeyCopulaNominalId(),
      {"必要であることから、"});
  check("ひつようではなかっ","必要ではなかっ","ひつよう","必要",pos.GetRekeyCopulaNominalId(),
      {"必要ではなかった。","必要ではなかったため、"});
  check("たいしょうであれば","対象であれば","たいしょう","対象",pos.GetRekeyCopulaNominalId(),{});
  check("むずかしいであ","難しいであ","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),{});
  // This is the generic na-adjective POS in data/test/dictionary/id.def;
  // the old misspelled rule omitted it. Do not use the general-noun ID.
  constexpr uint16_t kMockNaAdjective=2018;
  ASSERT_TRUE(pos.IsRekeyCopulaNominal(kMockNaAdjective));
  EXPECT_FALSE(pos.IsRekeyCopulaNominal(2017));  // Quoted string.
  check("かのうで","可能で","かのう","可能",kMockNaAdjective,
      {"可能です。","可能でしょうか。","可能でした。"});
  check("ひつようで","必要で","ひつよう","必要",kMockNaAdjective,
      {"必要です。","必要でしょうか。","必要でした。"});
  check("むずかしいで","難しいで","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),
      {"難しいです。","難しいでしょうか。"});
  check("ふようではありませ","不要ではありませ","ふよう","不要",pos.GetRekeyCopulaNominalId(),
      {"不要ではありません。","不要ではありませんでした。"});
  check("むずかしいではありませ","難しいではありませ","むずかしい","難しい",
      pos.GetRekeyTerminalAdjectiveId(),{});
  check("かのうで","可能で","かのう","可能",pos.GetUniqueNounId(),{});
  check("かのうで","可能で","かのうで","可能で",pos.GetRekeyCopulaNominalId(),{});
  constexpr uint16_t kMockGodanTaStem=1023; // data/test/dictionary/id.def
  ASSERT_TRUE(pos.IsRekeyTeVerbStem(kMockGodanTaStem));
  ASSERT_TRUE(pos.IsRekeyTeGenericTaStem(kMockGodanTaStem));
  check("おくって","送って","おくっ","送っ",kMockGodanTaStem,
      {"送ってください。","送っていただけますか。","送っておきます。"});
  check("よんでくださ","読んでくださ","よん","読ん",kMockGodanTaStem,
      {"読んでください。"});
  check("よんてくださ","読んてくださ","よん","読ん",kMockGodanTaStem,{});
  check("おくっておきましたの","送っておきましたの","おくっ","送っ",kMockGodanTaStem,
      {"送っておきましたので、"});
  check("よんでみませ","読んでみませ","よん","読ん",kMockGodanTaStem,
      {"読んでみません。","読んでみませんでした。","読んでみませんか。"});
  check("おくっていただきましたけれ","送っていただきましたけれ","おくっ","送っ",kMockGodanTaStem,
      {"送っていただきましたけれど、","送っていただきましたけれども、"});
  check("よんでしまわな","読んでしまわな","よん","読ん",kMockGodanTaStem,
      {"読んでしまわないです。","読んでしまわなかったです。"});
  check("おくってもよ","送ってもよ","おくっ","送っ",kMockGodanTaStem,
      {"送ってもよいです。","送ってもよいでしょうか。"});
  check("おくっておきましたの","送っておきましたの","おくっ","送っ",pos.GetGeneralNounId(),{});
  check("よんてみませ","読んてみませ","よん","読ん",kMockGodanTaStem,{});
  check("おくっておきましたので","送っておきましたので","おくっ","送っ",kMockGodanTaStem,{});
  check("おくっておきましたか","送っておきましたか","おくっ","送っ",kMockGodanTaStem,{});

  check("おくって","送って","おくっ","送っ",pos.GetRekeyCopulaNominalId(),{});
  check("おくったの","送ったの","おくっ","送っ",kMockGodanTaStem,
      {"送ったので、","送ったのですが、","送ったのかどうか"});
  check("よんだほ","読んだほ","よん","読ん",kMockGodanTaStem,
      {"読んだほうがよいです。","読んだほうがよいでしょうか。"});
  check("よんたほ","読んたほ","よん","読ん",kMockGodanTaStem,{});
  check("かいだの","書いだの","かい","書い",kMockGodanTaStem,{});
  check("およいたの","泳いたの","およい","泳い",kMockGodanTaStem,{});
  check("かいてくださ","書いてくださ","かい","書い",kMockGodanTaStem,{});
  check("およいでくださ","泳いでくださ","およい","泳い",kMockGodanTaStem,{});
  check("しらべるの","調べるの","しらべる","調べる",pos.GetRekeyTerminalVerbId(),
      {"調べるので、","調べるのですが、","調べるのかどうか"});
  check("むずかしいの","難しいの","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),
      {"難しいので、","難しいのですが、","難しいのかどうか"});
  check("おくればよ","送ればよ","おくれ","送れ",pos.GetRekeyConditionalStemId(),
      {"送ればよいです。","送ればよいでしょうか。"});
  check("おくればよ","送ればよ","おくれ","送れ",pos.GetRekeyCopulaNominalId(),{});
  check("おくったの","送ったの","おくっ","送っ",pos.GetRekeyCopulaNominalId(),{});
  check("むずかしいことがで","難しいことがで","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),{});
  check("しょうがいによ","障害によ","しょうがい","障害",pos.GetGeneralNounId(),
      {"障害により、","障害によって、"});
  check("しりょうをふま","資料をふま","しりょう","資料",pos.GetGeneralNounId(),{"資料を踏まえ、"});
  check("へんこうにともな","変更にともな","へんこう","変更",pos.GetGeneralNounId(),{"変更に伴い、"});
  check("しりょうについ","資料につい","しりょう","資料",pos.GetGeneralNounId(),{"資料について、"});
  check("しりょうについて","資料について","しりょう","資料",pos.GetGeneralNounId(),{});
  check("しりょうに","資料に","しりょう","資料",pos.GetGeneralNounId(),{});
  check("しりょうをふま","資料をふま","しりょう","資料",pos.GetUniqueNounId(),{});
  check("むずかしいについて","難しいについて","むずかしい","難しい",pos.GetRekeyTerminalAdjectiveId(),{});

}
// Deterministic dictionary interface fixture: real native POS matcher,
// explicit source tokens, no fuzzy lookup or dependence on machine settings.
class IStemDictionary final : public dictionary::DictionaryInterface {
 public:
  mutable int lookups=0;
  mutable bool exact_options=true;
  std::vector<dictionary::Token> tokens;
  void LookupExact(absl::string_view key, const ConversionOptions& options,
                   Callback* callback) const override {
    ++lookups;
    exact_options &= !options.kana_modifier_insensitive_conversion &&
                     !options.enable_hyphenless_zipcode_alias;
    for(const auto& token:tokens){
      if(token.key!=key)continue;
      if(callback->OnToken(key,key,token)==Callback::TRAVERSE_DONE)return;
    }
  }
};
TEST(RekeyTemplateRewriterTest, DictionaryProvenIStemVoicing) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  constexpr uint16_t stem=1023;
  ASSERT_TRUE(pos.IsRekeyTeGenericTaStem(stem));
  IStemDictionary dict;
  const auto terminal=pos.GetRekeyTerminalVerbId();
  dict.tokens.emplace_back("かく","書く",500,terminal,terminal,dictionary::Token::NONE);
  dict.tokens.emplace_back("およぐ","泳ぐ",500,terminal,terminal,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  auto check=[&](const char* key,const char* native,const char* content_key,
                 const char* content_value,const std::vector<std::string>& expected,
                 bool private_input=false) {
    Segments segments;
    AddSegment(&segments,key);
    auto* c=segments.mutable_conversion_segment(0)->mutable_candidate(0);
    c->value=native;c->content_key=content_key;c->content_value=content_value;
    c->lid=stem;c->rid=pos.GetFunctionalId();
    commands::Context context;context.set_is_private_input(private_input);
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(context)
        .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(request,&segments);
    auto& seg=segments.conversion_segment(0);
    ASSERT_EQ(seg.candidates_size(),1+expected.size())<<key;
    EXPECT_EQ(seg.candidate(0).value,native);
    for(size_t i=0;i<expected.size();++i){
      EXPECT_EQ(seg.candidate(i+1).value,expected[i]);
      EXPECT_EQ(seg.candidate(i+1).key,key);
      EXPECT_TRUE(seg.candidate(i+1).attributes & converter::Attribute::NO_LEARNING);
      EXPECT_TRUE(seg.candidate(i+1).ranking_constraints & converter::RankingConstraint::NO_TOP);
    }
  };
  check("かいてくださ","書いてくださ","かい","書い",{"書いてください。"});
  check("およいでくださ","泳いでくださ","およい","泳い",{"泳いでください。"});
  check("かいたの","書いたの","かい","書い",{"書いたので、","書いたのですが、","書いたのかどうか"});
  check("およいだの","泳いだの","およい","泳い",{"泳いだので、","泳いだのですが、","泳いだのかどうか"});
  check("かいでくださ","書いでくださ","かい","書い",{});
  check("およいたの","泳いたの","およい","泳い",{});
  check("かいてくださ","描いてくださ","かい","描い",{});  // wrong surface
  const int prior=dict.lookups;
  check("かいてくださ","書いてくださ","かい","書い",{},true);
  EXPECT_EQ(dict.lookups,prior);  // private input does not touch dictionary
  EXPECT_TRUE(dict.exact_options);
  // Both terminals match the same lexical root: abstain.
  dict.tokens.emplace_back("かぐ","書ぐ",500,terminal,terminal,dictionary::Token::NONE);
  check("かいてくださ","書いてくださ","かい","書い",{});
  dict.tokens.pop_back();
  // A conflicting user entry is not unambiguous system evidence.
  dict.tokens.emplace_back("かぐ","書ぐ",500,terminal,terminal,dictionary::Token::USER_DICTIONARY);
  check("かいたの","書いたの","かい","書い",{});
  dict.tokens.pop_back();
  for(int i=0;i<97;++i)
    dict.tokens.emplace_back("かぐ","家具",500,terminal,terminal,dictionary::Token::NONE);
  check("かいてくださ","書いてくださ","かい","書い",{});
}

TEST(RekeyTemplateRewriterTest, InnerClauseUsesFinalDictionaryPredicate) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto polite=pos.GetRekeyDesireVerbStemId();
  const auto negative=pos.GetRekeyNegativeVerbStemId();
  const auto copula=pos.GetRekeyCopulaNominalId();
  const auto terminal=pos.GetRekeyTerminalVerbId();
  const auto generic=static_cast<uint16_t>(1023);
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  dict.tokens.emplace_back("おくら","送ら",500,negative,negative,dictionary::Token::NONE);
  dict.tokens.emplace_back("たいしょう","対象",500,copula,copula,dictionary::Token::NONE);
  const auto noun=pos.GetGeneralNounId();
  ASSERT_TRUE(pos.IsContentNoun(noun));
  dict.tokens.emplace_back("しりょう","資料",500,noun,noun,dictionary::Token::NONE);
  dict.tokens.emplace_back("しらべる","調べる",500,terminal,terminal,dictionary::Token::NONE);
  dict.tokens.emplace_back("およい","泳い",500,generic,generic,dictionary::Token::NONE);
  dict.tokens.emplace_back("およぐ","泳ぐ",500,terminal,terminal,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  auto check=[&](std::string prefix_key,std::string prefix_value,std::string stem_key,
                 std::string stem_value,std::string tail,std::vector<std::string> expected,
                 bool malformed=false,bool private_input=false){
    const auto key=prefix_key+stem_key+tail;
    const auto value=prefix_value+stem_value+tail;
    Segments s;AddSegment(&s,key);
    auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=value;top->content_key=prefix_key+stem_key;
    top->content_value=prefix_value+stem_value;
    // Left-most POS is the leading noun, deliberately not the final verb.
    top->lid=copula;top->rid=pos.GetFunctionalId();
    const auto a=converter::EncodeLengths(prefix_key.size(),prefix_value.size(),
        prefix_key.size(),prefix_value.size());
    const auto b=converter::EncodeLengths(stem_key.size()+tail.size()-(malformed?3:0),
        stem_value.size()+tail.size(),stem_key.size(),stem_value.size());
    ASSERT_TRUE(a&&b);top->inner_segment_boundary={*a,*b};
    commands::Context ctx;ctx.set_is_private_input(private_input);
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(ctx)
        .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(request,&s);
    const auto& seg=s.conversion_segment(0);
    ASSERT_EQ(seg.candidates_size(),1+expected.size())<<key;
    EXPECT_EQ(seg.candidate(0).value,value);
    EXPECT_EQ(seg.candidate(0).inner_segment_boundary.size(),2);
    for(size_t i=0;i<expected.size();++i){
      const auto& c=seg.candidate(i+1);
      EXPECT_EQ(c.value,prefix_value+stem_value+tail+expected[i]);
      EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
  };
  check("ふぁいるを","ファイルを","おくり","送り","ま",{"す。","した。","せん。"});
  check("ふぁいるを","ファイルを","おくり","送り","たいと",{"思います。","考えています。"});
  check("ふぁいるを","ファイルを","おくり","送り","たくないの",{"で、"});
  check("ふぁいるを","ファイルを","おくり","送り","た",{});
  check("げんいんを","原因を","しらべる","調べる","つも",{"りです。","りでした。"});
  check("げんいんを","原因を","しらべる","調べる","ことにしま",{"す。","した。"});
  check("げんいんを","原因を","しらべる","調べる","ことにしま",{},false,true);
  check("ふぁいるを","ファイルを","おくら","送ら","な",{"いです。","かったです。","いでください。"});
  check("こんかいは","今回は","たいしょう","対象","で",{"す。","しょうか。","した。"});
  check("こんかいの","今回の","しりょう","資料","によ",{"り、","って、"});
  check("こんかいの","今回の","しりょう","資料","につい",{"て、"});
  check("こんかいの","今回の","しりょう","別資料","によ",{});
  check("こんかいの","今回の","しりょう","資料","によ",{},true);
  check("こんかいの","今回の","しりょう","資料","によ",{},false,true);

  check("げんいんを","原因を","しらべる","調べる","の",{"で、","ですが、","かどうか"});
  check("うみで","海で","およい","泳い","だの",{"で、","ですが、","かどうか"});
  // Never reinterpret native first POS or a mismatched lexical value.
  check("ふぁいるを","ファイルを","おくり","贈り","ま",{});
  check("ふぁいるを","ファイルを","おくり","送り","ま",{},true);
  const auto before=dict.lookups;
  check("ふぁいるを","ファイルを","おくり","送り","ま",{},false,true);
  EXPECT_EQ(dict.lookups,before);
  dict.tokens.emplace_back("おくり","送り",500,copula,copula,dictionary::Token::NONE);
  check("ふぁいるを","ファイルを","おくり","送り","ま",{});
  dict.tokens.pop_back();
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::USER_DICTIONARY);
  check("ふぁいるを","ファイルを","おくり","送り","ま",{});
}


TEST(RekeyTemplateRewriterTest, SplitRawFunctionalTailUsesNearestDictionaryStem) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto polite=pos.GetRekeyDesireVerbStemId();
  const auto neg=pos.GetRekeyNegativeVerbStemId();
  const auto terminal=pos.GetRekeyTerminalVerbId();
  const auto adjective=pos.GetRekeyContinuativeAdjectiveId();
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  dict.tokens.emplace_back("おくら","送ら",500,neg,neg,dictionary::Token::NONE);
  dict.tokens.emplace_back("しらべる","調べる",500,terminal,terminal,dictionary::Token::NONE);
  dict.tokens.emplace_back("むずかしく","難しく",500,adjective,adjective,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  commands::Context ctx;commands::Request style;
  const auto check=[&](std::string stem,std::string converted,std::string tail1,std::string tail2,
                       std::vector<std::string> expected,bool malformed=false,uint32_t attrs=0,
                       bool prefix=true,bool punctuated=false,bool occupied=false){
    const std::string pk=punctuated?"かくにんしました、":"",pv=punctuated?"確認しました、":"";
    const std::string sk=prefix?"しりょうを":"",sv=prefix?"資料を":"";
    const std::string key=pk+sk+stem+tail1+tail2,value=pv+sv+converted+tail1+tail2;
    Segments s;AddSegment(&s,key);
    auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=value;top->content_key=key;top->content_value=value;
    top->lid=pos.GetGeneralNounId();top->rid=pos.GetFunctionalId();top->attributes=attrs;
    const auto add=[&](size_t ks,size_t vs,size_t ck,size_t cv){
      const auto lens=converter::EncodeLengths(ks,vs,ck,cv);
      EXPECT_TRUE(lens);
      if(lens)top->inner_segment_boundary.push_back(*lens);
    };
    if(punctuated)add(pk.size(),pv.size(),pk.size(),pv.size());
    if(prefix)add(sk.size(),sv.size(),sk.size(),sv.size());
    add(stem.size(),converted.size(),stem.size(),converted.size());
    add(tail1.size(),tail1.size(),occupied?tail1.size():0,occupied?tail1.size():0);
    if(!tail2.empty())add(tail2.size()-(malformed?1:0),tail2.size(),0,0);
    auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(ctx).SetRequest(style)
       .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(req,&s);
    const auto& seg=s.conversion_segment(0);
    ASSERT_EQ(seg.candidates_size(),expected.size()+1)<<key;
    EXPECT_EQ(seg.candidate(0).value,value);
    for(size_t i=0;i<expected.size();++i){
      const auto& c=seg.candidate(i+1);
      EXPECT_EQ(c.value,value+expected[i]);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
  };
  check("おくり","送り","たい","と",{"思います。","考えています。"});
  check("おくり","送り","たい","と",{"思います。","考えています。"},false,0,false);
  check("おくり","送り","たい","と",{"思います。","考えています。"},false,0,true,true);
  check("おくり","送り","たい","と",{"思います。","考えています。"},false,0,true,false,true);
  check("おくら","送ら","なければ","なりま",{"せん。"});
  check("しらべる","調べる","ことに","しま",{"す。","した。"});
  check("むずかしく","難しく","なり","ま",{"す。","した。","せん。"});
  check("おくり","贈り","たい","と",{});
  check("おくり","送り","たい","と",{},true);
  check("おくり","送り","たい","と",{},false,converter::Attribute::USER_DICTIONARY);
  ctx.set_is_private_input(true);check("おくり","送り","たい","と",{});ctx.set_is_private_input(false);
  style.set_rekey_app_style(2);check("おくり","送り","たい","と",{});style.set_rekey_app_style(0);
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::USER_DICTIONARY);
  check("おくり","送り","たい","と",{});dict.tokens.pop_back();
  dict.tokens.emplace_back("おくり","送り",500,neg,neg,dictionary::Token::NONE);
  check("おくり","送り","たい","と",{});
}

TEST(RekeyTemplateRewriterTest, ConvertedFormalTailPreservesEntireNativeCandidate) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto terminal=pos.GetRekeyTerminalVerbId(), negative=pos.GetRekeyNegativeVerbStemId();
  const auto adjective=pos.GetRekeyContinuativeAdjectiveId();
  dict.tokens.emplace_back("しらべる","調べる",500,terminal,terminal,dictionary::Token::NONE);
  dict.tokens.emplace_back("おくら","送ら",500,negative,negative,dictionary::Token::NONE);
  dict.tokens.emplace_back("むずかしく","難しく",500,adjective,adjective,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  commands::Context ctx;commands::Request style;
  const auto check=[&](std::string stem,std::string value,uint16_t lid,std::string tail,
                       std::string written,std::vector<std::string> expected,bool split,
                       bool marked=false,bool malformed=false,uint32_t attrs=0){
    std::string pk=marked?"かくにんしました、":"",pv=marked?"確認しました、":"";
    const std::string key=pk+stem+tail,native=pv+value+written;
    Segments s;AddSegment(&s,key);
    auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=native;top->content_key=stem;top->content_value=value;
    top->lid=lid;top->rid=pos.GetFunctionalId();top->attributes=attrs;
    auto add=[&](size_t ks,size_t vs,size_t ck,size_t cv){
      auto encoded=converter::EncodeLengths(ks,vs,ck,cv);EXPECT_TRUE(encoded);
      if(encoded)top->inner_segment_boundary.push_back(*encoded);
    };
    if(marked)add(pk.size(),pv.size(),pk.size(),pv.size());
    if(split){add(stem.size(),value.size(),stem.size(),value.size());
      add(tail.size()-(malformed?1:0),written.size(),tail.size()-(malformed?1:0),written.size());}
    auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(ctx).SetRequest(style)
       .SetRequestType(ConversionRequest::SUGGESTION).SetKey(key).Build();
    rewriter.Rewrite(req,&s);
    const auto& seg=s.conversion_segment(0);ASSERT_EQ(seg.candidates_size(),expected.size()+1)<<key;
    EXPECT_EQ(seg.candidate(0).value,native);
    for(size_t i=0;i<expected.size();++i){
      const auto& c=seg.candidate(i+1);
      EXPECT_EQ(c.value,native+expected[i]);EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
  };
  for(bool split:{false,true}){
    check("しらべる","調べる",terminal,"ばあいに","場合に",{"は、"},split);
    check("しらべる","調べる",terminal,"ことをぜんていとし","ことを前提とし",{"て、"},split);
    check("おくら","送ら",negative,"ないばあ","ない場",{"合、"},split);
    check("むずかしく","難しく",adjective,"ないばあ","ない場",{"合、"},split);
    check("しらべる","調べる",terminal,"ばあいに","場愛に",{},split);
    check("しらべる","調べる",terminal,"ばあいに","場合に",{},split,false,false,converter::Attribute::USER_DICTIONARY);
  }
  check("しらべる","調べる",terminal,"ばあいに","場合に",{"は、"},true,true);
  check("しらべる","調べる",terminal,"ばあいに","場合に",{},true,false,true);
  ctx.set_is_private_input(true);check("しらべる","調べる",terminal,"ばあいに","場合に",{},true);ctx.set_is_private_input(false);
  style.set_rekey_app_style(2);check("しらべる","調べる",terminal,"ばあいに","場合に",{},true);style.set_rekey_app_style(0);
  dict.tokens.emplace_back("しらべる","調べる",500,terminal,terminal,dictionary::Token::USER_DICTIONARY);
  check("しらべる","調べる",terminal,"ばあいに","場合に",{},true);
}

TEST(RekeyTemplateRewriterTest, PredictsITInsideExactNativeSentence) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);cfg.set_enable_rekey_lexicon(true);
  for(bool punctuated:{false,true}) {
    const std::string prefix_key=punctuated?"かくにんしました、":"せっていを";
    const std::string prefix_value=punctuated?"確認しました、":"設定を";
    const std::string final_key="ふぉーてぃげ",final_value="フォーティゲ";
    const std::string key=prefix_key+final_key,value=prefix_value+final_value;
    auto setup=[&](Segments* segments,bool valid) {
      AddSegment(segments,key);auto* top=segments->mutable_conversion_segment(0)->mutable_candidate(0);
      top->value=top->content_value=value;
      if(!punctuated){
        const auto a=converter::EncodeLengths(prefix_key.size(),prefix_value.size(),
            valid?prefix_key.size()-3:prefix_key.size(),
            valid?prefix_value.size()-3:prefix_value.size());
        const auto b=converter::EncodeLengths(final_key.size(),final_value.size(),final_key.size(),final_value.size());
        ASSERT_TRUE(a&&b);top->inner_segment_boundary={*a,*b};
      }
    };
    Segments segments;setup(&segments,true);
    commands::Context context;commands::Request style;
    auto run=[&](Segments* s){
      return rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg)
        .SetContext(context).SetRequest(style).SetKey(key)
        .SetRequestType(ConversionRequest::SUGGESTION).Build(),s);
    };
    context.set_is_private_input(true);EXPECT_FALSE(run(&segments));
    context.set_is_private_input(false);
    cfg.set_enable_rekey_lexicon(false);EXPECT_FALSE(run(&segments));
    cfg.set_enable_rekey_lexicon(true);
    if(!punctuated){Segments not_boundary;setup(&not_boundary,false);EXPECT_FALSE(run(&not_boundary));}
    ASSERT_TRUE(run(&segments));
    const auto& seg=segments.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,value);
    bool found=false;
    for(size_t i=1;i<seg.candidates_size();++i){
      const auto& c=seg.candidate(i);
      found|=c.value==prefix_value+"FortiGate";
      EXPECT_EQ(c.key,key);
      EXPECT_TRUE(c.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(c.attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_TRUE(found);
    EXPECT_LE(seg.candidates_size(),4);
    EXPECT_FALSE(run(&segments));
  }
}
TEST(RekeyTemplateRewriterTest, PunctuatedLastClauseKeepsExactNativePrefix) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto polite=pos.GetRekeyDesireVerbStemId();
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  for(const char* mark:{"、","。","！","？",",","，",".","．","?","!"}){
    for(bool object:{false,true}){
      const std::string prefix_key=std::string("かくにんしました")+mark;
      const std::string prefix=std::string("確認しました")+mark;
      const std::string middle_key=object?"ふぁいるを":"";
      const std::string middle=object?"ファイルを":"";
      const std::string key=prefix_key+middle_key+"おくりま";
      const std::string value=prefix+middle+"送りま";
      Segments segments;AddSegment(&segments,key);
      auto* top=segments.mutable_conversion_segment(0)->mutable_candidate(0);
      top->value=value;top->content_value=value;
      top->lid=pos.GetRekeyCopulaNominalId();top->rid=pos.GetFunctionalId();
      const auto a=converter::EncodeLengths(prefix_key.size(),prefix.size(),prefix_key.size(),prefix.size());
      const auto b=converter::EncodeLengths(12,9,9,6); // おくりま / 送りま
      ASSERT_TRUE(a&&b);
      top->inner_segment_boundary={*a};
      if(object){
        const auto middle_len=converter::EncodeLengths(middle_key.size(),middle.size(),middle_key.size(),middle.size());
        ASSERT_TRUE(middle_len);top->inner_segment_boundary.push_back(*middle_len);
      }
      top->inner_segment_boundary.push_back(*b);
      commands::Context context;
      commands::Request style;
      const auto run=[&]{
        return rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg)
            .SetContext(context).SetRequest(style).SetKey(key)
            .SetRequestType(ConversionRequest::SUGGESTION).Build(),&segments);
      };
      context.set_is_private_input(true);EXPECT_FALSE(run());
      context.set_is_private_input(false);style.set_rekey_app_style(2);EXPECT_FALSE(run());
      style.set_rekey_app_style(0);ASSERT_TRUE(run());
      const auto& seg=segments.conversion_segment(0);
      ASSERT_EQ(seg.candidates_size(),4);
      EXPECT_EQ(seg.candidate(0).value,value);
      const std::string expected[]={value+"す。",value+"した。",value+"せん。"};
      for(size_t i=0;i<3;++i){
        EXPECT_EQ(seg.candidate(i+1).value,expected[i]);
        EXPECT_EQ(seg.candidate(i+1).key,key);
        EXPECT_TRUE(seg.candidate(i+1).ranking_constraints&converter::RankingConstraint::NO_TOP);
        EXPECT_TRUE(seg.candidate(i+1).attributes&converter::Attribute::NO_LEARNING);
      }
      EXPECT_FALSE(run());
    }
  }
  const std::string key="かくにん。せっていをへんこうしていま";
  const std::string value="確認。設定を変更していま";
  auto check=[&](std::string native,bool protected_top,bool expect){
    Segments s;AddSegment(&s,key);
    auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=native;
    if(protected_top)top->attributes|=converter::Attribute::USER_DICTIONARY;
    auto req=ConversionRequestBuilder().SetConfig(cfg).SetKey(key)
        .SetRequestType(ConversionRequest::SUGGESTION).Build();
    EXPECT_EQ(rewriter.Rewrite(req,&s),expect);
    auto& seg=s.conversion_segment(0);
    ASSERT_EQ(seg.candidates_size(),expect?3:1);
    if(expect){
      EXPECT_EQ(seg.candidate(1).value,value+"す。");
      EXPECT_EQ(seg.candidate(2).value,value+"した。");
    }
  };
  check(value,false,true);
  check("確認、設定を変更していま",false,false);
  check("確認。設定。変更していま",false,false);
  check(value,true,false);
  // A malformed or absent final lexical boundary must not borrow the
  // leading clause POS for a grammatical completion.
  Segments s;const std::string k="かくにん。おくりま";AddSegment(&s,k);
  auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
  top->value="確認。送りま";top->lid=polite;top->rid=pos.GetFunctionalId();
  auto req=ConversionRequestBuilder().SetConfig(cfg).SetKey(k)
      .SetRequestType(ConversionRequest::SUGGESTION).Build();
  EXPECT_FALSE(rewriter.Rewrite(req,&s));
  const auto a=converter::EncodeLengths(15,9,15,9);
  const auto bad=converter::EncodeLengths(9,9,9,6);
  ASSERT_TRUE(a&&bad);top->inner_segment_boundary={*a,*bad};
  EXPECT_FALSE(rewriter.Rewrite(req,&s));
}

TEST(RekeyTemplateRewriterTest, ConvertedDatePrefixRequiresExactWitness) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  const std::string prefix_key="じゅうにがついつかにかくにんしました";
  const std::string suffix="せっていをへんこうしていま",surface="設定を変更していま";
  for(const std::string mark:{"、",",","，","。","."}){
    for(const std::string prefix:{"12月5日に確認しました","１２月５日に確認しました"}){
      const auto key=prefix_key+mark+suffix,value=prefix+mark+surface;
      const auto p=converter::EncodeLengths(prefix_key.size()+mark.size(),prefix.size()+mark.size(),prefix_key.size(),prefix.size());
      const auto t=converter::EncodeLengths(suffix.size(),surface.size(),suffix.size(),surface.size());ASSERT_TRUE(p&&t);
      for(int mode=0;mode<6;++mode){
        Segments segs;AddSegment(&segs,key);auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
        top->value=top->content_value=value;top->inner_segment_boundary={*p,*t};
        commands::Context context;commands::Request style;
        if(mode==1)top->inner_segment_boundary.clear();
        if(mode==2)top->inner_segment_boundary.pop_back();
        if(mode==3)context.set_is_private_input(true);
        if(mode==4)style.set_rekey_app_style(2);
        if(mode==5)top->value=prefix+mark+"設定を変更していま1";
        const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
          .SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
        EXPECT_EQ(rewriter.Rewrite(req,&segs),mode==0);
        const auto& seg=segs.conversion_segment(0);
        ASSERT_EQ(seg.candidates_size(),mode==0?3:1);
        if(mode==0){
          EXPECT_EQ(seg.candidate(0).value,value);
          EXPECT_EQ(seg.candidate(1).value,value+"す。");
          EXPECT_EQ(seg.candidate(2).value,value+"した。");
          EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
          EXPECT_FALSE(rewriter.Rewrite(req,&segs));
        }
      }
    }
  }
}

TEST(RekeyTemplateRewriterTest, KnownTechnicalNativePrefixKeepsExactCatalogTerm) {
  RekeyTemplateRewriter rewriter;
  const std::string suffix="せっていをへんこうしていま",surface="設定を変更していま";
  const std::string connector="を",endkey="かくにんしました",endvalue="確認しました";
  for(const auto& [reading,term]:std::array<std::pair<std::string,std::string>,4>{{
      {"ふぉーてぃげーと","FortiGate"},{"あいぴーぶいしっくす","IPv6"},
      {"はいぱーばっくあっぷ","Hyper Backup"},{"あいぴーあどれす","IPアドレス"}}}){
    for(const std::string mark:{"、",",","。"})for(int mode=0;mode<9;++mode){
      config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);
      cfg.set_use_dictionary_suggest(true);cfg.set_enable_rekey_lexicon(mode!=2);
      const std::string actual=mode==3?"Wrong":term;
      const auto key=reading+connector+endkey+mark+suffix;
      const auto value=actual+connector+endvalue+mark+surface;
      const auto p=converter::EncodeLengths(reading.size()+connector.size(),actual.size()+connector.size(),
          mode==4?reading.size()+connector.size():reading.size(),mode==4?actual.size()+connector.size():actual.size());
      const auto q=converter::EncodeLengths(endkey.size()+mark.size(),endvalue.size()+mark.size(),endkey.size(),endvalue.size());
      const auto t=converter::EncodeLengths(suffix.size(),surface.size(),suffix.size(),surface.size());
      ASSERT_TRUE(p&&q&&t);
      Segments segs;AddSegment(&segs,key);auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
      top->value=top->content_value=value;top->inner_segment_boundary={*p,*q,*t};
      if(mode==5)top->inner_segment_boundary.clear();
      if(mode==6)top->attributes=converter::Attribute::USER_DICTIONARY;
      commands::Context context;commands::Request style;
      if(mode==7)context.set_is_private_input(true);
      if(mode==8)style.set_rekey_app_style(2);
      const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
          .SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
      EXPECT_EQ(rewriter.Rewrite(req,&segs),mode==0);
      ASSERT_EQ(segs.conversion_segment(0).candidates_size(),mode==0?3:1);
      if(mode==0){
        EXPECT_EQ(segs.conversion_segment(0).candidate(0).value,value);
        EXPECT_EQ(segs.conversion_segment(0).candidate(1).value,value+"す。");
        EXPECT_TRUE(segs.conversion_segment(0).candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      }
    }
  }
}

TEST(RekeyTemplateRewriterTest, KnownTechnicalUnpunctuatedNativeContinuation) {
  RekeyTemplateRewriter rewriter;
  const std::string term_read="ふぉーてぃげーと",term="FortiGate",particle="の";
  const std::string rest_read="せっていをへんこうしていま",rest="設定を変更していま";
  const auto key=term_read+particle+rest_read;
  for(int mode=0;mode<7;++mode){
    config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);cfg.set_use_dictionary_suggest(true);
    cfg.set_enable_rekey_lexicon(mode!=2);
    const auto selected=mode==3?std::string("Unknown"):term;
    const auto value=selected+particle+rest;
    const auto a=converter::EncodeLengths(term_read.size()+particle.size(),selected.size()+particle.size(),term_read.size(),selected.size());
    const auto b=converter::EncodeLengths(rest_read.size(),rest.size(),rest_read.size(),rest.size());ASSERT_TRUE(a&&b);
    Segments segs;AddSegment(&segs,key);
    auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=value;top->inner_segment_boundary={*a,*b};
    if(mode==4)top->inner_segment_boundary.clear();
    commands::Context context;if(mode==5)context.set_is_private_input(true);
    if(mode==6)top->attributes=converter::Attribute::USER_DICTIONARY;
    const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetKey(key)
        .SetRequestType(ConversionRequest::SUGGESTION).Build();
    EXPECT_EQ(rewriter.Rewrite(req,&segs),mode==0);
    ASSERT_EQ(segs.conversion_segment(0).candidates_size(),mode==0?3:1);
    if(mode==0){
      EXPECT_EQ(segs.conversion_segment(0).candidate(0).value,value);
      EXPECT_EQ(segs.conversion_segment(0).candidate(1).value,value+"す。");
      EXPECT_TRUE(segs.conversion_segment(0).candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    }
  }
}

TEST(RekeyTemplateRewriterTest, ConvertedDateWithoutPunctuationRequiresFinalUnit) {
  RekeyTemplateRewriter rewriter;
  const std::string prefix_key="じゅうにがついつかまでに";
  const std::string suffix="せっていをへんこうしていま",surface="設定を変更していま";
  for(const std::string prefix:{"12月5日までに","１２月５日までに"})for(int mode=0;mode<7;++mode){
    config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);
    cfg.set_use_dictionary_suggest(true);cfg.set_enable_rekey_lexicon(false);
    const auto key=prefix_key+suffix;
    const auto val=prefix+(mode==2?"1"+surface:surface);
    const auto p=converter::EncodeLengths(prefix_key.size(),prefix.size(),prefix_key.size(),prefix.size());
    const auto t=converter::EncodeLengths(suffix.size(),val.size()-prefix.size(),suffix.size(),val.size()-prefix.size());ASSERT_TRUE(p&&t);
    Segments segs;AddSegment(&segs,key);auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=val;top->inner_segment_boundary={*p,*t};
    if(mode==3)top->inner_segment_boundary.clear();
    if(mode==4)top->attributes=converter::Attribute::NUMBER;
    commands::Context context;commands::Request style;
    if(mode==5)context.set_is_private_input(true);
    if(mode==6)style.set_rekey_app_style(2);
    const auto req=ConversionRequestBuilder().SetConfig(cfg).SetContext(context).SetRequest(style)
        .SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
    EXPECT_EQ(rewriter.Rewrite(req,&segs),mode==0);
    ASSERT_EQ(segs.conversion_segment(0).candidates_size(),mode==0?3:1);
    if(mode==0){
      EXPECT_EQ(segs.conversion_segment(0).candidate(0).value,val);
      EXPECT_EQ(segs.conversion_segment(0).candidate(1).value,val+"す。");
      EXPECT_TRUE(segs.conversion_segment(0).candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
    }
  }
}

TEST(RekeyTemplateRewriterTest, RegisteredPhraseAfterExactMixedNativePrefix) {
  RekeyTemplateRewriter rewriter;
  const auto partial=std::string("ごかくにん");
  for(int prefix=0;prefix<2;++prefix)for(int mode=0;mode<10;++mode){
    config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);
    cfg.set_use_dictionary_suggest(true);cfg.set_enable_rekey_lexicon(prefix!=0&&mode!=2);
    auto* plain=cfg.add_rekey_phrases();plain->set_reading("ごかくにんをおねがいいたします");plain->set_phrase("ご確認をお願いいたします。");
    auto* favorite=cfg.add_rekey_phrases();favorite->set_reading("ごかくにんください");favorite->set_phrase("ご確認ください。");favorite->set_favorite(true);
    auto* dynamic=cfg.add_rekey_phrases();dynamic->set_reading("ごかくにんのほど");dynamic->set_phrase("{{DATE}}");dynamic->set_favorite(true);
    const std::string pk=prefix?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix?(mode==3?"Unknown":"FortiGate"):"12月5日";
    const std::string particle=prefix?"の":"までに";
    const auto head=pk+particle,shown=pv+particle;
    const std::string tail=mode==4?"別の単語":mode==9?partial:"ご確認";
    const std::string key=head+partial,value=shown+tail;
    const auto a=converter::EncodeLengths(head.size(),shown.size(),mode==5?head.size():pk.size(),mode==5?shown.size():pv.size());
    const auto b=converter::EncodeLengths(partial.size(),tail.size(),partial.size(),tail.size());ASSERT_TRUE(a&&b);
    Segments segs;AddSegment(&segs,key);auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=value;top->inner_segment_boundary={*a,*b};
    if(mode==6)top->inner_segment_boundary.pop_back();
    commands::Context context;commands::Request style;
    if(mode==7)context.set_is_private_input(true);
    if(mode==8)style.set_rekey_app_style(2);
    (void)rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(context)
       .SetRequest(style).SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build(),&segs);
    const auto& seg=segs.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,value);
    const bool valid=mode==0||mode==9||(!prefix&&(mode==2||mode==3));
    if(valid){
      ASSERT_EQ(seg.candidates_size(),3)<<key;
      EXPECT_EQ(seg.candidate(1).value,shown+"ご確認ください。");
      EXPECT_EQ(seg.candidate(2).value,shown+"ご確認をお願いいたします。");
      EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(seg.candidate(1).attributes&converter::Attribute::NO_LEARNING);
    }else EXPECT_EQ(seg.candidates_size(),1)<<key;
  }
}

TEST(RekeyTemplateRewriterTest, RegisteredPhraseTypoAfterExactMixedNativePrefix) {
  RekeyTemplateRewriter rewriter;
  for(const std::string typed:{"ていきれれんらく","ていきれらんくかくにん",
      "ていきれらくかくにん","ていきれんらくがくにん","ていきれんらくがくにんしました"})
   for(int prefix=0;prefix<2;++prefix)for(int mode=0;mode<11;++mode){
    config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);
    cfg.set_use_dictionary_suggest(true);cfg.set_use_spelling_correction(mode!=2);
    cfg.set_enable_rekey_lexicon(prefix!=0&&mode!=3);
    auto* phrase=cfg.add_rekey_phrases();phrase->set_reading("ていきれんらくかくにんしました");
    phrase->set_phrase("定期連絡を確認しました。");
    if(mode==10){auto* exact=cfg.add_rekey_phrases();exact->set_reading(typed+"です");exact->set_phrase("{{DATE}}");}
    const std::string pk=prefix?"ふぉーてぃげーと":"じゅうにがついつか";
    const std::string pv=prefix?(mode==4?"Unknown":"FortiGate"):"12月5日";
    const std::string particle=prefix?"の":"までに";
    const auto head=pk+particle,shown=pv+particle;
    const auto tail=mode==5?std::string("別の単語"):typed;
    const std::string key=head+typed,value=shown+tail;
    const auto a=converter::EncodeLengths(head.size(),shown.size(),mode==6?head.size():pk.size(),mode==6?shown.size():pv.size());
    const auto b=converter::EncodeLengths(typed.size(),tail.size(),typed.size(),tail.size());ASSERT_TRUE(a&&b);
    Segments segs;AddSegment(&segs,key);auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=value;top->inner_segment_boundary={*a,*b};
    if(mode==7)top->inner_segment_boundary.pop_back();
    commands::Context context;commands::Request style;
    if(mode==8)context.set_is_private_input(true);
    if(mode==9)style.set_rekey_app_style(2);
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetContext(context)
       .SetRequest(style).SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
    (void)rewriter.Rewrite(request,&segs);
    const auto& seg=segs.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,value);
    const bool valid=mode==0||(!prefix&&(mode==3||mode==4));
    size_t found=0;
    for(size_t j=1;j<seg.candidates_size();++j){
      const auto& candidate=seg.candidate(j);
      if(candidate.value!=shown+"定期連絡を確認しました。")continue;
      ++found;EXPECT_EQ(candidate.key,key);
      EXPECT_TRUE(candidate.ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(candidate.attributes&converter::Attribute::NO_LEARNING);
    }
    EXPECT_EQ(found,valid?1:0)<<key<<" / "<<mode;
    if(valid)EXPECT_FALSE(rewriter.Rewrite(request,&segs));
  }
}

TEST(RekeyTemplateRewriterTest, MixedNativePrefixProductiveDictionarySuffix) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto polite=pos.GetRekeyDesireVerbStemId(),negative=pos.GetRekeyNegativeVerbStemId();
  const auto terminal=pos.GetRekeyTerminalVerbId();
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  dict.tokens.emplace_back("おくら","送ら",500,negative,negative,dictionary::Token::NONE);
  dict.tokens.emplace_back("しらべる","調べる",500,terminal,terminal,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  struct Example{std::string stem,word,tail,result;};
  for(const Example& ex:{Example{"おくり","送り","たいと","思います。"},
                       Example{"おくら","送ら","な","いです。"},
                       Example{"しらべる","調べる","つも","りです。"}})
   for(int prefix=0;prefix<3;++prefix)for(int mode=0;mode<8;++mode){
    config::Config cfg;cfg.set_rekey_correction_level(mode==1?3:4);
    cfg.set_use_dictionary_suggest(true);cfg.set_enable_rekey_lexicon(prefix!=0&&mode!=2);
    std::string key,value;std::vector<uint32_t> bounds;
    auto append=[&](std::string k,std::string v,std::string ck,std::string cv){
      const auto n=converter::EncodeLengths(k.size(),v.size(),ck.size(),cv.size());
      EXPECT_TRUE(n);if(n)bounds.push_back(*n);key+=k;value+=v;
    };
    if(prefix!=0)append("ふぉーてぃげーとの",mode==3?"Unknownの":"FortiGateの","ふぉーてぃげーと",mode==3?"Unknown":"FortiGate");
    if(prefix!=1)append("じゅうにがついつかまでに","12月5日までに","じゅうにがついつかまでに","12月5日までに");
    append("せっていを","設定を","せってい","設定");
    const auto surface=mode==4?std::string("別語"):ex.word;
    append(ex.stem+ex.tail,surface+ex.tail,ex.stem,surface);
    Segments segs;AddSegment(&segs,key);
    auto* top=segs.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=value;top->lid=pos.GetGeneralNounId();
    top->rid=pos.GetFunctionalId();top->inner_segment_boundary=bounds;
    if(mode==5)top->inner_segment_boundary.pop_back();
    commands::Context context;if(mode==6)context.set_is_private_input(true);
    if(mode==7)top->attributes=converter::Attribute::USER_DICTIONARY;
    (void)rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(context)
       .SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build(),&segs);
    const auto& seg=segs.conversion_segment(0);
    EXPECT_EQ(seg.candidate(0).value,value);
    const bool valid=mode==0||(prefix==0&&(mode==2||mode==3));
    if(valid){
      ASSERT_GE(seg.candidates_size(),2)<<key;
      EXPECT_EQ(seg.candidate(1).value,value+ex.result);
      EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(seg.candidate(1).attributes&converter::Attribute::NO_LEARNING);
      for(size_t i=1;i<seg.candidates_size();++i)EXPECT_TRUE(seg.candidate(i).value.starts_with(value));
    }else EXPECT_EQ(seg.candidates_size(),1)<<key;
   }
}

TEST(RekeyTemplateRewriterTest, PhysicalComposerPunctuationKeepsExactNativePrefix) {
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  cfg.set_preedit_method(config::Config::ROMAN);cfg.set_punctuation_method(config::Config::TOUTEN_KUTEN);
  cfg.set_auto_switch_composition_mode(false);cfg.set_shift_key_mode_switch(config::Config::OFF);
  commands::Request style;commands::Context context;
  const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style,cfg));
  composer::Composer composer(table,style,cfg);
  for(char ch:std::string_view("kakuninshimashita,")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  const std::string prefix=composer.GetQueryForConversion();
  const std::string prefix_key="かくにんしました";
  ASSERT_TRUE(prefix.starts_with(prefix_key));
  const std::string mark=prefix.substr(prefix_key.size());
  ASSERT_TRUE(rekey_tools::InlineClauseMark(mark))<<mark;
  for(char ch:std::string_view("setteiwohenkoushiteima")){
    commands::KeyEvent k;k.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(k));
  }
  const std::string key=composer.GetQueryForConversion();
  ASSERT_EQ(key,prefix+"せっていをへんこうしていま");
  const std::string native="確認しました"+mark+"設定を変更していま";
  Segments segs;AddSegment(&segs,key);
  segs.mutable_conversion_segment(0)->mutable_candidate(0)->value=native;
  RekeyTemplateRewriter rewriter;
  auto run=[&]{return rewriter.Rewrite(ConversionRequestBuilder().SetComposer(composer)
      .SetConfig(cfg).SetRequest(style).SetContext(context)
      .SetRequestType(ConversionRequest::SUGGESTION).Build(),&segs);};
  context.set_is_private_input(true);EXPECT_FALSE(run());context.set_is_private_input(false);
  ASSERT_TRUE(run());
  const auto& seg=segs.conversion_segment(0);
  ASSERT_EQ(seg.candidates_size(),3);EXPECT_EQ(seg.candidate(0).value,native);
  EXPECT_EQ(seg.candidate(1).value,native+"す。");EXPECT_EQ(seg.candidate(2).value,native+"した。");
  EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(run());
}

TEST(RekeyTemplateRewriterTest, ConvertedConnectorUsesIndependentNativeNoun) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  const auto noun=pos.GetGeneralNounId();
  ASSERT_TRUE(pos.IsContentNoun(noun));
  IStemDictionary dict;
  dict.tokens.emplace_back("せってい","設定",500,noun,noun,dictionary::Token::NONE);
  dict.tokens.emplace_back("しょうがい","障害",500,noun,noun,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  commands::Context context;commands::Request style;
  const auto check=[&](std::string key,std::string value,std::string head_key,std::string head_value,
      std::string reading_tail,std::string converted_tail,std::string expected,
      bool split,bool malformed=false,uint32_t attrs=0){
    Segments s;AddSegment(&s,key);
    auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=value;top->content_key=head_key;top->content_value=head_value;
    top->lid=noun;top->rid=pos.GetFunctionalId();top->attributes=attrs;
    if(split){
      const auto a=converter::EncodeLengths(head_key.size(),head_value.size(),head_key.size(),head_value.size());
      const auto b=converter::EncodeLengths(reading_tail.size()-(malformed?3:0),
          converted_tail.size(),0,0);
      ASSERT_TRUE(a&&b);top->inner_segment_boundary={*a,*b};
    }
    const auto request=ConversionRequestBuilder().SetConfig(cfg).SetRequest(style)
        .SetContext(context).SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
    rewriter.Rewrite(request,&s);
    const auto& seg=s.conversion_segment(0);
    ASSERT_EQ(seg.candidates_size(),expected.empty()?1:2)<<key;
    EXPECT_EQ(seg.candidate(0).value,value);
    if(!expected.empty()){
      EXPECT_EQ(seg.candidate(1).value,expected);
      EXPECT_EQ(seg.candidate(1).key,key);
      EXPECT_TRUE(seg.candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
      EXPECT_TRUE(seg.candidate(1).attributes&converter::Attribute::NO_LEARNING);
    }
  };
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","設定に関して、",false);
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","設定に関して、",true);
  check("しょうがいにきいんし","障害に起因し","しょうがい","障害","にきいんし","に起因し","障害に起因して、",true);
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","",true,true);
  check("せっていにかんし","設定に監視","せってい","設定","にかんし","に監視","",true);
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","",true,false,converter::Attribute::USER_DICTIONARY);
  context.set_is_private_input(true);
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","",true);
  context.set_is_private_input(false);style.set_rekey_app_style(2);
  check("せっていにかんし","設定に関し","せってい","設定","にかんし","に関し","",true);
  style.set_rekey_app_style(0);
  check("みかくにんにかんし","未確認に関し","みかくにん","未確認","にかんし","に関し","",true);
  cfg.set_rekey_correction_level(4);
  // Long marked composition still retains the native preceding clauses.
  std::string prefix_key,prefix_value;
  std::vector<uint32_t> boundaries;
  for(int i=0;i<6;++i){
    const std::string k="しりょうをかくにんしました",v="資料を確認しました";
    prefix_key+=k+"。";prefix_value+=v+"。";
    const auto a=converter::EncodeLengths(k.size(),v.size(),k.size(),v.size());
    const auto mark=converter::EncodeLengths(3,3,3,3);
    ASSERT_TRUE(a&&mark);boundaries.push_back(*a);boundaries.push_back(*mark);
  }
  const std::string key=prefix_key+"せっていにかんし",value=prefix_value+"設定に関し";
  ASSERT_GT(key.size(),192);
  Segments s;AddSegment(&s,key);auto* top=s.mutable_conversion_segment(0)->mutable_candidate(0);
  top->value=value;top->content_value=value;top->lid=noun;top->rid=pos.GetFunctionalId();
  const auto n=converter::EncodeLengths(12,6,12,6),t=converter::EncodeLengths(12,9,12,9);
  ASSERT_TRUE(n&&t);boundaries.push_back(*n);boundaries.push_back(*t);top->inner_segment_boundary=boundaries;
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetKey(key)
      .SetRequestType(ConversionRequest::SUGGESTION).Build(),&s));
  ASSERT_GE(s.conversion_segment(0).candidates_size(),2);
  EXPECT_EQ(s.conversion_segment(0).candidate(1).value,value+"て、");
}

TEST(RekeyTemplateRewriterTest, LongPunctuatedPredictionKeepsEveryNativeClause) {
  testing::MockDataManager data;
  const dictionary::PosMatcher pos(data.GetPosMatcherData());
  IStemDictionary dict;
  const auto polite=pos.GetRekeyDesireVerbStemId();
  dict.tokens.emplace_back("おくり","送り",500,polite,polite,dictionary::Token::NONE);
  RekeyTemplateRewriter rewriter(pos,dict);
  config::Config cfg;cfg.set_rekey_correction_level(4);cfg.set_use_dictionary_suggest(true);
  commands::Context context;commands::Request style;
  std::string pk,pv;std::vector<uint32_t> prefix;
  for(int i=0;i<7;++i){
    const std::string k=i%2?"せっていをかくにんしました":"しりょうをかくにんしました";
    const std::string v=i%2?"設定を確認しました":"資料を確認しました";
    const std::string mark=i%3==0?"。":i%3==1?",":"，";
    pk+=k+mark;pv+=v+mark;
    const auto a=converter::EncodeLengths(k.size(),v.size(),k.size(),v.size());
    const auto b=converter::EncodeLengths(mark.size(),mark.size(),mark.size(),mark.size());
    ASSERT_TRUE(a&&b);prefix.push_back(*a);prefix.push_back(*b);
  }
  const std::string tail="せっていをへんこうしていま",surface="設定を変更していま";
  const std::string key=pk+tail,top_value=pv+surface;
  ASSERT_GT(key.size(),192);ASSERT_LE(key.size(),rekey_tools::kLongInlineKeyBytes);
  auto setup=[&](Segments* s,std::string k,std::string v,uint32_t attr=0,bool witness=true){
    AddSegment(s,k);
    auto* top=s->mutable_conversion_segment(0)->mutable_candidate(0);
    top->value=top->content_value=v;top->attributes=attr;
    top->lid=pos.GetRekeyCopulaNominalId();top->rid=pos.GetFunctionalId();
    if(witness)top->inner_segment_boundary=prefix;
    return top;
  };
  auto run=[&](Segments* s,const std::string& k){
    return rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(context)
      .SetRequest(style).SetKey(k).SetRequestType(ConversionRequest::SUGGESTION).Build(),s);
  };
  auto complete=[&](Segments* s){
    auto* top=setup(s,key,top_value);
    const auto t=converter::EncodeLengths(tail.size(),surface.size(),tail.size(),surface.size());
    ASSERT_TRUE(t);top->inner_segment_boundary.push_back(*t);
  };
  Segments s;complete(&s);
  cfg.set_rekey_correction_level(3);EXPECT_FALSE(run(&s,key));cfg.set_rekey_correction_level(4);
  context.set_is_private_input(true);EXPECT_FALSE(run(&s,key));context.set_is_private_input(false);
  style.set_rekey_app_style(2);EXPECT_FALSE(run(&s,key));style.set_rekey_app_style(0);
  ASSERT_TRUE(run(&s,key));
  const auto& seg=s.conversion_segment(0);
  ASSERT_EQ(seg.candidates_size(),3);EXPECT_EQ(seg.candidate(0).value,top_value);
  EXPECT_EQ(seg.candidate(1).value,top_value+"す。");EXPECT_EQ(seg.candidate(2).value,top_value+"した。");
  for(size_t i=1;i<seg.candidates_size();++i){
    EXPECT_EQ(seg.candidate(i).key,key);
    EXPECT_TRUE(seg.candidate(i).ranking_constraints&converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(seg.candidate(i).attributes&converter::Attribute::NO_LEARNING);
  }
  EXPECT_FALSE(run(&s,key));
  Segments missing;setup(&missing,key,top_value,0,false);EXPECT_FALSE(run(&missing,key));
  Segments broken;complete(&broken);
  broken.mutable_conversion_segment(0)->mutable_candidate(0)->inner_segment_boundary.pop_back();
  EXPECT_FALSE(run(&broken,key));
  Segments wrong_mark;complete(&wrong_mark);
  wrong_mark.mutable_conversion_segment(0)->mutable_candidate(0)->value.replace(pv.find("。"),3,"、");
  EXPECT_FALSE(run(&wrong_mark,key));
  Segments blocked;complete(&blocked);
  blocked.mutable_conversion_segment(0)->mutable_candidate(0)->attributes=converter::Attribute::USER_DICTIONARY;
  EXPECT_FALSE(run(&blocked,key));
  // A real dictionary-witnessed final lexical unit remains productive even
  // when preceding native units exceed the old eight-unit guard.
  const std::string last_key=pk+"ふぁいるをおくりま",last_value=pv+"ファイルを送りま";
  Segments inner;auto* top=setup(&inner,last_key,last_value);
  const auto a=converter::EncodeLengths(15,15,12,12),b=converter::EncodeLengths(12,9,9,6);
  ASSERT_TRUE(a&&b);top->inner_segment_boundary.push_back(*a);top->inner_segment_boundary.push_back(*b);
  ASSERT_TRUE(run(&inner,last_key));
  const auto& in=inner.conversion_segment(0);ASSERT_EQ(in.candidates_size(),4);
  EXPECT_EQ(in.candidate(0).value,last_value);
  EXPECT_EQ(in.candidate(1).value,last_value+"す。");
  EXPECT_EQ(in.candidate(2).value,last_value+"した。");
  EXPECT_EQ(in.candidate(3).value,last_value+"せん。");
}

TEST(RekeyTemplateRewriterTest, ProductiveNegativeAndPoliteContinuations) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  struct Example { const char* key; const char* native; const char* first; const char* second; };
  for (const auto& item : {
      Example{"さーばーにせつぞくできませ","サーバーに接続できませ",
              "サーバーに接続できません。","サーバーに接続できませんでした。"},
      Example{"せっていをへんこうしていただけま","設定を変更していただけま",
              "設定を変更していただけますか。","設定を変更していただけませんか。"},
      Example{"こうしんがかんりょうしま","更新が完了しま",
              "更新が完了しました。","更新が完了します。"},
      Example{"さぎょうをしていませんで","作業をしていませんで",
              "作業をしていませんでした。",nullptr}}) {
    Segments segments;
    AddSegment(&segments,item.key);
    auto* native=segments.mutable_conversion_segment(0)->mutable_candidate(0);
    native->value=native->content_value=item.native;
    commands::Context context;
    commands::Request style;
    const auto run=[&]{
      return rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg)
          .SetContext(context).SetRequest(style)
          .SetRequestType(ConversionRequest::SUGGESTION).SetKey(item.key).Build(),&segments);
    };
    context.set_is_private_input(true);
    EXPECT_FALSE(run());
    context.set_is_private_input(false);
    style.set_rekey_app_style(2);
    EXPECT_FALSE(run());
    style.set_rekey_app_style(4);
    EXPECT_FALSE(run());
    style.set_rekey_app_style(0);
    ASSERT_TRUE(run());
    const auto& result=segments.conversion_segment(0);
    ASSERT_EQ(result.candidates_size(),item.second?3:2);
    EXPECT_EQ(result.candidate(0).value,item.native);
    EXPECT_EQ(result.candidate(1).value,item.first);
    if(item.second)EXPECT_EQ(result.candidate(2).value,item.second);
    for(size_t i=1;i<result.candidates_size();++i) {
      EXPECT_EQ(result.candidate(i).key,item.key);
      EXPECT_TRUE(result.candidate(i).attributes & converter::Attribute::NO_LEARNING);
      EXPECT_TRUE(result.candidate(i).ranking_constraints & converter::RankingConstraint::NO_TOP);
    }
    EXPECT_FALSE(run());
  }
}

TEST(RekeyTemplateRewriterTest, NaturalPhrasePredictionRespectsInputScope) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(3);
  cfg.set_use_dictionary_suggest(true);
  commands::Context context;
  Segments segments;
  AddSegment(&segments, "おつかれ");
  const auto run = [&] {
    const auto request = ConversionRequestBuilder().SetConfig(cfg)
        .SetContext(context).SetRequestType(ConversionRequest::SUGGESTION)
        .SetKey("おつかれ").Build();
    return rewriter.Rewrite(request, &segments);
  };
  context.set_is_private_input(true);
  EXPECT_FALSE(run());
  context.set_is_private_input(false);
  context.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(run());
  context.set_input_field_type(commands::Context::NORMAL);
  cfg.set_use_dictionary_suggest(false);
  EXPECT_FALSE(run());
  cfg.set_use_dictionary_suggest(true);
  cfg.set_rekey_correction_level(1);
  EXPECT_FALSE(run());
  cfg.set_rekey_correction_level(3);
  ASSERT_TRUE(run());
  EXPECT_EQ(segments.conversion_segment(0).candidate(1).value, "お疲れ様です。");
}

TEST(RekeyTemplateRewriterTest, SameReadingSingleLineCandidateMultilineCopyOnly) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_correction_level(4);
  cfg.set_use_dictionary_suggest(true);
  constexpr char reading[]="しりょうじゅりょう";
  constexpr char single[]="資料を受領しました。確認後にご連絡します。";
  constexpr char multi[]="資料を受領しました。\n確認後にご連絡します。";
  for(const auto* text:{single,multi}){
    auto* row=cfg.add_rekey_phrases();row->set_reading(reading);
    row->set_phrase(text);row->set_favorite(true);
  }
  for(bool predict:{false,true}){
    const std::string key=predict?"しりょうじゅ":reading;
    Segments s;AddSegment(&s,key);
    auto req=ConversionRequestBuilder().SetConfig(cfg).SetKey(key)
       .SetRequestType(predict?ConversionRequest::SUGGESTION:ConversionRequest::CONVERSION).Build();
    ASSERT_TRUE(rewriter.Rewrite(req,&s));
    const auto& part=s.conversion_segment(0);
    EXPECT_EQ(part.candidate(0).value,key);
    bool found=false;
    for(const auto& candidate:part.candidates()){
      EXPECT_NE(candidate->value,multi);
      if(candidate->value==single){found=true;EXPECT_TRUE(candidate->ranking_constraints&converter::RankingConstraint::NO_TOP);}
    }
    EXPECT_TRUE(found);
  }
}

TEST(RekeyTemplateRewriterTest, OrdinaryInputUnchanged) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "おせわ");
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
  EXPECT_EQ(segments.conversion_segment(0).candidates_size(), 1);
}

TEST(RekeyTemplateRewriterTest, PrivateInputDoesNotExpand) {
  RekeyTemplateRewriter rewriter;
  commands::Context context;
  context.set_is_private_input(true);
  const auto request = ConversionRequestBuilder().SetContext(context).Build();
  Segments segments;
  AddSegment(&segments, "ていけい");
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
  AddSegment(&segments, "かくにん");
  EXPECT_FALSE(rewriter.CheckResizeSegmentsRequest(request, segments).has_value());
}

TEST(RekeyTemplateRewriterTest, ExplicitShortcutCanMergeSegments) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "ていけい");
  AddSegment(&segments, "かくにん");
  const auto result = rewriter.CheckResizeSegmentsRequest(request, segments);
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->segment_sizes[0], 8);
}

TEST(RekeyTemplateRewriterTest, PasswordContextAndMultilineCannotInsertControls) {
  RekeyTemplateRewriter rewriter;
  commands::Context context;
  context.set_input_field_type(commands::Context::PASSWORD);
  Segments s;
  AddSegment(&s, "ていけいにってい");
  EXPECT_FALSE(rewriter.Rewrite(
      ConversionRequestBuilder().SetContext(context).Build(), &s));
  config::Config cfg;
  auto* phrase = cfg.add_rekey_phrases();
  phrase->set_reading("れんらく");
  phrase->set_phrase("おはようございます。\n確認しました。");
  Segments separate;
  AddSegment(&separate, "れんらく");
  EXPECT_FALSE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(cfg).Build(), &separate));
}

TEST(RekeyTemplateRewriterTest, TechToolsRequireExplicitNonPrivateConversion) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_use_calculator(true);
  for (const auto* key : {"hex:255", "hex:18446744073709551616=", "shl:1,64=", "perm:4755=", "mode:rwsr-xr-x=", "ts:2026-12-24T12:00:00Z", "ts:2026-12-24T12:00:00=", "unix:9223372036854775807=", "rate:1GB,0:00:00=", "compression:0GB,1GB=", "files:3600,1:00"}) {
    Segments s;
    AddSegment(&s,key);
    EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  }
  Segments timestamp_disabled;
  AddSegment(&timestamp_disabled,"unixms:-1=");
  cfg.set_use_calculator(false);
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &timestamp_disabled));
  cfg.set_use_calculator(true);
  commands::Context timestamp_private;
  timestamp_private.set_is_private_input(true);
  Segments timestamp_priv;
  AddSegment(&timestamp_priv,"unixms:-1=");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(timestamp_private).Build(), &timestamp_priv));
  Segments disabled;
  AddSegment(&disabled,"hex:255=");
  cfg.set_use_calculator(false);
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &disabled));
  cfg.set_use_calculator(true);
  commands::Context context;
  context.set_is_private_input(true);
  Segments priv;
  AddSegment(&priv,"hex:255=");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(context).Build(), &priv));
}

TEST(RekeyTemplateRewriterTest, QuickToolsHonorPreferences) {
  config::Config cfg;
  cfg.set_use_calculator(false);
  RekeyTemplateRewriter rewriter;
  Segments s;
  AddSegment(&s, "１２００＊８％＝");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  cfg.set_use_calculator(true);
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  EXPECT_EQ(s.conversion_segment(0).candidate(1).value, "96");
  EXPECT_EQ(s.conversion_segment(0).candidate(0).value, "１２００＊８％＝");
}

TEST(RekeyTemplateRewriterTest, ExplicitArithmeticAndStorageConversions) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_use_calculator(true);
  auto request = ConversionRequestBuilder().SetConfig(cfg).Build();
  for (const auto& [key, expected] : {
      std::pair{"（１２＋３）＊４＝", "60"},
      std::pair{"３ＴＢ＝", "3000GB"},
      std::pair{"１．５ＴｉＢ＝", "1536GiB"},
      std::pair{"１９２．１６８．１．１７／２６＝", "192.168.1.0/26"},
      std::pair{"ｍａｓｋ：１９２．１６８．１．１７／２６＝", "255.255.255.192"},
      std::pair{"９：５７～１０：５９＝", "1時間2分"},
      std::pair{"work:9:00~18:00-1:00=", "8時間0分"},
      std::pair{"sum:1:30+2:45-0:15=", "4時間0分"},
      std::pair{"in:192.168.1.20,192.168.1.17/26=", "範囲内：192.168.1.0/26"},
      std::pair{"３０ＴＢ／１Ｇｂｐｓ＝", "理論値：約2日18時間40分0秒"},
      std::pair{"ｒａｔｅ：１ＧＢ，０：００：０８＝", "平均：約125MB/s / 119.209MiB/s / 1000Mbps"},
      std::pair{"files:3600,1:00=", "平均：約1件/秒 / 60件/分 / 3600件/時間"},
      std::pair{"sizechange:1GB,1GB=", "容量差：0B (0B) / 増減率：0%"},
      std::pair{"ts:1969-12-31T23:59:59.999999999Z=", "UTC 1969-12-31 23:59:59.999999999Z / JST 1970-01-01 08:59:59.999999999+09:00 / UNIX(ms) -1"},
      std::pair{"unixms:-1=", "UTC 1969-12-31 23:59:59.999Z / JST 1970-01-01 08:59:59.999+09:00 / UNIX(ms) -1"},
      std::pair{"ｈｅｘ：２５５＝", "0xFF"},
      std::pair{"bin:0xA5=", "0b10100101"},
      std::pair{"dec:0o755=", "493"},
      std::pair{"and:0xff,0xf0=", "0xF0"},
      std::pair{"shl:1,63=", "0x8000000000000000"},
      std::pair{"perm:755=", "rwxr-xr-x"},
      std::pair{"mode:rw-r-----=", "640"}}) {
    Segments s;
    AddSegment(&s, key);
    ASSERT_TRUE(rewriter.Rewrite(request, &s));
    EXPECT_EQ(s.conversion_segment(0).candidate(0).value, key);
    EXPECT_EQ(s.conversion_segment(0).candidate(1).value, expected);
    EXPECT_TRUE(s.conversion_segment(0).candidate(1).attributes &
                converter::Attribute::NO_LEARNING);
  }
  Segments invalid;
  AddSegment(&invalid, "９／０＝");
  EXPECT_FALSE(rewriter.Rewrite(request, &invalid));
}

TEST(RekeyTemplateRewriterTest, DateIntervalRespectsDatePreference) {
  RekeyTemplateRewriter rewriter;
  config::Config cfg;
  cfg.set_use_date_conversion(true);
  Segments s;
  AddSegment(&s, "２０２６／１２／１７～２０２６／１２／２３＝");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  EXPECT_EQ(s.conversion_segment(0).candidate(1).value, "6日");
  EXPECT_TRUE(s.conversion_segment(0).candidate(1).attributes &
              converter::Attribute::NO_LEARNING);
  Segments weekdays;
  AddSegment(&weekdays, "weekdays:2026/12/17~2026/12/23=");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &weekdays));
  EXPECT_EQ(weekdays.conversion_segment(0).candidate(1).value, "4平日（祝日考慮なし）");
  Segments business;
  AddSegment(&business,"ｂｉｚ：２０２６／１２／２５＋５＝");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(),&business));
  EXPECT_EQ(business.conversion_segment(0).candidate(1).value,"2027年1月1日（金）（土日除外・祝日未考慮）");
  EXPECT_TRUE(business.conversion_segment(0).candidate(1).attributes&converter::Attribute::NO_LEARNING);
  cfg.set_use_date_conversion(false);
  Segments off;
  AddSegment(&off, "２０２６／１２／１７～２０２６／１２／２３＝");
  Segments business_off;
  AddSegment(&business_off,"biz:2026/12/25+5=");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(),&business_off));
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &off));
}

TEST(RekeyTemplateRewriterTest, ContextSymbolsAreOptInAndSuppressedForWork) {
  config::Config cfg;
  cfg.set_use_emoji_conversion(true);
  RekeyTemplateRewriter rewriter;
  Segments s;
  AddSegment(&s, "ありがとう");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  cfg.set_rekey_context_symbols(true);
  commands::Request request;
  for (int style : {1, 3, 4, 5}) {
    request.set_rekey_app_style(style);
    EXPECT_FALSE(rewriter.Rewrite(
        ConversionRequestBuilder().SetRequest(request).SetConfig(cfg).Build(), &s));
  }
  ASSERT_TRUE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(cfg).Build(), &s));
  EXPECT_EQ(s.conversion_segment(0).candidate(0).value, "ありがとう");
  EXPECT_EQ(s.conversion_segment(0).candidate(1).value, "ありがとう🙏");
}

TEST(RekeyTemplateRewriterTest, BusinessDaysWithExplicitExceptions) {
  using rekey_tools::BusinessDayOffset;
  const auto v=BusinessDayOffset("2026/12/25",2,"2026/12/28","2026/12/26");
  EXPECT_EQ(v.iso,"2026/12/29");EXPECT_EQ(v.weekend,1);EXPECT_EQ(v.holiday,1);EXPECT_EQ(v.overrides,1);
  EXPECT_EQ(BusinessDayOffset("2026/12/25",2,"2026/12/28","2026/12/28").error,"conflict");
  EXPECT_EQ(BusinessDayOffset("2026/12/28",-1).iso,"2026/12/25");
  EXPECT_FALSE(BusinessDayOffset("2026/12/26",0).working);
}

TEST(RekeyTemplateRewriterTest, BatchDeadlinesPreserveRowsAndExplicitCalendar) {
  using namespace rekey_tools;
  BusinessDeadlineOptions o;o.offset_col=3;o.actual_col=4;o.holidays="2026/12/28";o.workdays="2026/12/26";
  const std::string input="ID\t起算日\t営業日数\t既存期日\n001\t2026/12/25\t2\t2026-12-29\n002\t2026/12/25\t2\t2026-12-28\n003\t2026/12/25\t\t2026/12/29";
  const auto r=BusinessDeadlineTable(input,o);ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.computed,2);EXPECT_EQ(r.uncomputed,1);EXPECT_EQ(r.matched,1);EXPECT_EQ(r.earlier,1);EXPECT_EQ(r.review_rows,2);
  EXPECT_NE(r.all.find("2026/12/29\t一致"),std::string::npos);
  EXPECT_EQ(r.review.find("001"),std::string::npos);
  o.workdays=o.holidays;EXPECT_EQ(BusinessDeadlineTable(input,o).error,"conflict");
  o.workdays="2026/12/26";o.offset_col=0;o.fixed_offset=2;
  EXPECT_EQ(BusinessDeadlineTable(input,o).computed,3);
}
TEST(RekeyTemplateRewriterTest, ExplicitMonthScheduleAndDateArithmetic) {
  using namespace std::chrono;
  using namespace rekey_tools;
  const year_month_day today=year(2026)/12/25;
  EXPECT_EQ(Calendar("今月末=",today),"2026年12月31日（木）");
  EXPECT_EQ(Calendar("来月第2火曜日=",today),"2027年1月12日（火）");
  EXPECT_EQ(Calendar("2027/01最終金曜日=",today),"2027年1月29日（金）");
  EXPECT_EQ(Calendar("2027/01/31+1ヶ月=",today),"2027年2月28日（日）（月末調整）");
  EXPECT_EQ(Calendar("2024/02/29+1年=",today),"2025年2月28日（金）（月末調整）");
  EXPECT_EQ(Calendar("2027/01/12+2週間=",today),"2027年1月26日（火）");
  EXPECT_EQ(Calendar("今日+1ヶ月=",today),"2027年1月25日（月）");
  EXPECT_EQ(Calendar("来月第５月曜日＝",today),"");
  for(const auto* bad:{"来月末","2027/02第5月曜日=","2027/00末=","9999/12/31+1ヶ月=",
                       "0001/01/01-1週間=","2027/02/29+1年=","来月第2火曜日abc=",
                       "2027/01/31+1201ヶ月="}){
    EXPECT_TRUE(Calendar(bad,today).empty())<<bad;
  }
  RekeyTemplateRewriter rewriter;config::Config cfg;
  cfg.set_use_calculator(false);cfg.set_use_date_conversion(true);
  const auto request=ConversionRequestBuilder().SetConfig(cfg).Build();
  Segments s;AddSegment(&s,"２０２７／０１第２火曜日＝");
  ASSERT_TRUE(rewriter.Rewrite(request,&s));
  EXPECT_EQ(s.conversion_segment(0).candidate(0).value,"２０２７／０１第２火曜日＝");
  EXPECT_EQ(s.conversion_segment(0).candidate(1).value,"2027年1月12日（火）");
  EXPECT_TRUE(s.conversion_segment(0).candidate(1).ranking_constraints&converter::RankingConstraint::NO_TOP);
  cfg.set_use_date_conversion(false);
  Segments disabled;AddSegment(&disabled,"2027/01第2火曜日=");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).Build(),&disabled));
  cfg.set_use_date_conversion(true);
  commands::Context priv;priv.set_is_private_input(true);
  Segments private_s;AddSegment(&private_s,"2027/01第2火曜日=");
  EXPECT_FALSE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetContext(priv).Build(),&private_s));
}

TEST(RekeyTemplateRewriterTest, CalendarAndUnitsRejectIncompleteOrUnsafeInput) {
  using namespace std::chrono;
  using namespace rekey_tools;
  const year_month_day leap = year{2024} / 2 / 28;
  EXPECT_EQ(Calendar("きょう+1=", leap), "2024年2月29日（木）");
  EXPECT_EQ(Calendar("らいしゅう", leap), "2024年3月6日（水）");
  EXPECT_EQ(Calendar("2024/01/01-1=", leap), "2023年12月31日（日）");
  EXPECT_EQ(Calendar("2023/02/29=", leap), "");
  EXPECT_EQ(Calendar("今日+5000=", leap), "");
  EXPECT_EQ(Compute("1200+10%"), "1320");
  EXPECT_EQ(Compute("1200-10%"), "1080");
  EXPECT_EQ(Compute("3.5km"), "3500m");
  EXPECT_EQ(Compute("1GiB"), "1024MiB");
  EXPECT_EQ(Compute("5 MiB"), "");
  EXPECT_EQ(Compute("1e9kg"), "");
  EXPECT_EQ(Compute("server/1km"), "");
  EXPECT_EQ(Compute("12..5in"), "");
  EXPECT_EQ(Compute("ts:2026-12-24T23:30:15.123Z"),
            "UTC 2026-12-24 23:30:15.123Z / JST 2026-12-25 08:30:15.123+09:00 / UNIX(ms) 1798155015123");
  EXPECT_EQ(Compute("unixms:-1"),
            "UTC 1969-12-31 23:59:59.999Z / JST 1970-01-01 08:59:59.999+09:00 / UNIX(ms) -1");
  EXPECT_EQ(Compute("ts:2024-02-29T00:00:00+09:00"),
            "UTC 2024-02-28 15:00:00Z / JST 2024-02-29 00:00:00+09:00 / UNIX(ms) 1709132400000");
  EXPECT_EQ(Compute("ts:2026-12-25T00:00:00.123456100+09:00"),
            "UTC 2026-12-24 15:00:00.123456100Z / JST 2026-12-25 00:00:00.123456100+09:00 / UNIX(ms) 1798124400123");
  EXPECT_EQ(Compute("ts:1969-12-31T23:59:59.999999999Z"),
            "UTC 1969-12-31 23:59:59.999999999Z / JST 1970-01-01 08:59:59.999999999+09:00 / UNIX(ms) -1");
  EXPECT_TRUE(Compute("ts:2026-12-24T12:00:00.1234567890Z").empty());
  EXPECT_TRUE(Compute("ts:2026-02-29T10:00:00Z").empty());
  EXPECT_TRUE(Compute("ts:2026-12-24T10:00:00").empty());
  EXPECT_TRUE(Compute("ts:2026-12-24T10:00:00-00:00").empty());
  EXPECT_TRUE(Compute("unix:9223372036854775807").empty());

}

TEST(RekeyTemplateRewriterTest, StatsRejectPrivateAndPausedConversions) {
  RekeyTemplateRewriter rewriter;
  Segments s;
  AddSegment(&s, "合成テスト");
  s.mutable_conversion_segment(0)->mutable_candidate(0)->description =
      "Rekey 読み補正";
  config::Config cfg;
  commands::Context ctx;
  commands::Request request;
  auto finish = [&] {
    rewriter.Finish(ConversionRequestBuilder().SetRequest(request)
                        .SetContext(ctx).SetConfig(cfg).Build(), s);
  };
  finish();  // disabled by default
  cfg.set_rekey_local_typing_stats(true);
  ctx.set_is_private_input(true);
  finish();
  ctx.set_is_private_input(false);
  ctx.set_input_field_type(commands::Context::PASSWORD);
  finish();
  ctx.set_input_field_type(commands::Context::NORMAL);
  cfg.set_incognito_mode(true);
  finish();
  cfg.set_incognito_mode(false);
  request.set_is_incognito_mode(true);
  finish();
  request.set_is_incognito_mode(false);
  cfg.set_history_learning_level(config::Config::NO_HISTORY);
  finish();
  cfg.set_history_learning_level(config::Config::READ_ONLY);
  finish();
  EXPECT_TRUE(RekeyTemplateRewriterTestPeer::Snapshot(&rewriter).days.empty());
  cfg.set_history_learning_level(config::Config::DEFAULT_HISTORY);
  finish();
  const auto snapshot = RekeyTemplateRewriterTestPeer::Snapshot(&rewriter);
  ASSERT_EQ(snapshot.days.size(), 1);
  const auto& c = snapshot.days.begin()->second;
  EXPECT_EQ(c.conversions, 1);
  EXPECT_EQ(c.chars, 5);
  EXPECT_EQ(c.offered, 1);
  EXPECT_EQ(c.accepted, 1);
  EXPECT_EQ(snapshot.Encode().find("合成テスト"), std::string::npos);
  // Do not call Sync or touch any host profile.
}

TEST(RekeyTemplateRewriterTest, LedgerOnlyPersistsBoundedCounters) {
  rekey_tools::Ledger saved;
  rekey_tools::Pending pending;
  pending.Add(20260501, 1000, 7, true, false, false);
  pending.Add(20260501, 2500, 5, false, true, true);
  pending.Add(20260501, 90000, 8, false, true, false);
  pending.BreakInterval();
  pending.Add(20260501, 91000, 4, false, false, false);
  ASSERT_TRUE(pending.Apply(&saved));
  EXPECT_EQ(saved.Encode(), "1 0\n20260501 24 4 1 2 1 5 1500\n");
  std::istringstream in(saved.Encode());
  rekey_tools::Ledger loaded;
  ASSERT_TRUE(rekey_tools::Ledger::Decode(in, &loaded));
  EXPECT_EQ(loaded.Encode(), saved.Encode());
  loaded.days.clear();
  loaded.cleared_ms = 92000;
  EXPECT_FALSE(pending.Apply(&loaded));
  EXPECT_TRUE(loaded.days.empty());
  std::istringstream corrupt("1 0\n20260501 10 2 0 0 1 0 0\n");
  EXPECT_FALSE(rekey_tools::Ledger::Decode(corrupt, &loaded));
}

TEST(RekeyTableToolsTest, LocalTableConversionAndEmptyCells) {
  using rekey_tools::TableMode;
  using rekey_tools::TransformTable;
  const auto r = TransformTable("名前,ID,備考\r\n甲,0007,\"改行\r\n複数行\"\r\n乙,,\"a,b\"\r\n", TableMode::kCsvToTsv);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.rows, 3);
  EXPECT_EQ(r.cols, 3);
  EXPECT_EQ(r.text, "名前\tID\t備考\n甲\t0007\t\"改行\r\n複数行\"\n乙\t\ta,b");
  EXPECT_EQ(TransformTable(r.text, TableMode::kTsvToCsv).text,
            "名前,ID,備考\n甲,0007,\"改行\r\n複数行\"\n乙,,\"a,b\"");
  EXPECT_EQ(TransformTable("a,,\n", TableMode::kCsvToTsv).text, "a\t\t");
  EXPECT_EQ(TransformTable("a\n\n", TableMode::kCsvToTsv).text, "a\n\"\"");
  EXPECT_EQ(TransformTable("\"a\"\"b\",x", TableMode::kCsvToTsv).text,
            "\"a\"\"b\"\tx");
}
TEST(RekeyTableToolsTest, UniqueTransposeAndRejectInvalidData) {
  using rekey_tools::TableMode;
  using rekey_tools::TransformTable;
  EXPECT_EQ(TransformTable("a,b\na,b\nA,b", TableMode::kUniqueCsv).text, "a,b\nA,b");
  EXPECT_EQ(TransformTable("a\tb\na\tb\nc\tb", TableMode::kUniqueTsv).removed, 1);
  EXPECT_EQ(TransformTable("a,b\nc,d", TableMode::kTransposeCsv).text, "a,c\nb,d");
  const auto md=TransformTable("項目\t状態\n001\tA|B\n002\t<test>",TableMode::kMarkdownTsv);
  EXPECT_TRUE(md.error.empty());
  EXPECT_EQ(md.text,"| 項目 | 状態 |\n| --- | --- |\n| 001 | A&#124;B |\n| 002 | &#60;test&#62; |");
  EXPECT_EQ(TransformTable("項目\t状態\n001\t",TableMode::kRecordsTsv).text,"【1】\n・項目：001\n・状態：");
  EXPECT_EQ(TransformTable("A\tA\n1\t2",TableMode::kMarkdownTsv).error,"headers");

  EXPECT_EQ(TransformTable("a\tb\nc\td", TableMode::kTransposeTsv).text, "a\tc\nb\td");
  EXPECT_EQ(TransformTable("a,b\nc", TableMode::kTransposeCsv).error, "rectangle");
  EXPECT_EQ(TransformTable("a,\"b", TableMode::kCsvToTsv).error, "quote");
  EXPECT_EQ(TransformTable("\"a\"x,b", TableMode::kCsvToTsv).error, "quote");
  EXPECT_TRUE(TransformTable("a,=SUM(1)", TableMode::kCsvToTsv).formula_like);
  EXPECT_FALSE(TransformTable("a,0", TableMode::kCsvToTsv).formula_like);
  EXPECT_EQ(TransformTable(std::string(262145, 'a'), TableMode::kCsvToTsv).error, "size");
}

TEST(RekeyWorkEstimateTest, RecoveredExactRemainingAndPeriodicCycle) {
  using namespace rekey_tools;
  EXPECT_EQ(Compute("cycle:31TB,1.6TB,7d,1:00"),
      "必要回数：20回 / 最終開始：133日0時間0分0秒後 / 完了：約133日0時間22分30秒後 / 実作業：約19時間22分30秒");
  EXPECT_EQ(Compute("eta:31TB,1.6TB,2:00"),
      "進捗：約5.16129% / 残り時間：約1日12時間45分0秒 / 合計：約1日14時間45分0秒");
  EXPECT_TRUE(Compute("cycle:1TB,1GB,1d,25:00").empty());
  EXPECT_TRUE(Compute("eta:100B,10f,1:00").empty());
  EXPECT_EQ(ParseWorkQuantity("0.5B")->value,1);
  EXPECT_EQ(ParseWorkQuantity("1.5GiB")->value,1610612736ULL);
  EXPECT_EQ(WorkCeilProduct(1000000000000000000ULL,3600,1000000000000000000ULL),3600);
  EXPECT_FALSE(WorkCeilProduct(18446744073709551615ULL,18446744073709551615ULL,1));
}
TEST(RekeyTableToolsTest, QueryMultipleConditionsExactDecimalAndOr) {
  using namespace rekey_tools;
  TableQueryOptions o;o.conditions={{QueryConditionMode::kEqual,2,"未適用"},
      {QueryConditionMode::kDecimalGe,3,"9007199254740993.01"}};
  const std::string table="ID\t状態\t数値\n0001\t未適用\t9007199254740993.01\n0002\t未適用\t9007199254740993.001\n0003\t済\t9007199254740994\n0004\t済\t";
  EXPECT_EQ(QueryTable(table,o).rows,1);o.any_condition=true;
  EXPECT_EQ(QueryTable(table,o).rows,3);
  auto invalid=QueryTable(table+"\n0005\t済\t1e3",o);
  EXPECT_EQ(invalid.error,"condition_number");EXPECT_EQ(invalid.error_row,6);
  EXPECT_EQ(invalid.error_condition,2);EXPECT_TRUE(invalid.text.empty());
  o.conditions[1].term="";EXPECT_EQ(QueryTable(table,o).error,"condition_term");
}
TEST(RekeyTableToolsTest, QueryAuditPreservesOriginalRowsAndSortedOutputRecord) {
  using namespace rekey_tools;
  TableQueryOptions o;o.csv=true;o.columns="3,1";o.conditions={{QueryConditionMode::kEqual,3,"未適用"},{QueryConditionMode::kDecimalGe,2,"5"}};
  o.sort=QuerySort::kDecimalDesc;o.sort_col=2;o.any_condition=true;
  const auto r=QueryTable("ID,N,状態,備考\n0007,10,未適用,\"x\ny\"\n0002,2,未適用,=3\n0001,20,済,\n0003,,済, z ",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,3);EXPECT_TRUE(r.audit_formula_like);
  const auto audit=ParseTable(r.audit,'\t');
  ASSERT_TRUE(audit.error.empty());ASSERT_EQ(audit.rows.size(),5);
  EXPECT_EQ(audit.rows[1],(TableRow{"2","抽出","3","一致","一致","0007","10","未適用","x\ny"}));
  EXPECT_EQ(audit.rows[3],(TableRow{"4","抽出","2","不一致","一致","0001","20","済",""}));
  EXPECT_EQ(audit.rows[4],(TableRow{"5","対象外","","不一致","空欄（数値対象外）","0003","","済"," z "}));
  const auto invalid=QueryTable("ID,N,状態,備考\n001,1e3,済,x",o);
  EXPECT_EQ(invalid.error,"condition_number");EXPECT_TRUE(invalid.audit.empty());EXPECT_TRUE(invalid.text.empty());
}
TEST(RekeyTableToolsTest, RecoveredQueryFilterProjectionExactSort) {
  using namespace rekey_tools;
  TableQueryOptions o;o.csv=true;o.columns="3,1";o.filter=QueryFilter::kEqual;o.filter_col=3;o.term="未適用";o.sort=QuerySort::kDecimalAsc;o.sort_col=2;
  auto r=QueryTable("ID,N,状態\n0007,2.01,未適用\n0008,2.010,未適用\n0002,-2.00,未適用\n0001,,未適用\n0004,1,済",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,4);EXPECT_EQ(r.input_rows,5);
  EXPECT_EQ(r.text,"状態\tID\n未適用\t0002\n未適用\t0007\n未適用\t0008\n未適用\t0001");
  o.filter=QueryFilter::kNone;o.columns="1,2";o.sort=QuerySort::kDecimalDesc;
  EXPECT_EQ(QueryTable("ID,N\nA,9999999999999999999999999.1\nB,9999999999999999999999999.2",o).text,"ID\tN\nB\t9999999999999999999999999.2\nA\t9999999999999999999999999.1");
  EXPECT_EQ(QueryTable("ID,N\nA,1e3",o).error,"number");
  EXPECT_EQ(QueryTable("ID,N\nA",o).error,"rectangle");
  o.columns="1,1";EXPECT_EQ(QueryTable("ID,N\nA,1",o).error,"columns");
}

TEST(RekeyDateReviewTest, PerRowReferenceAndPolicyNoFallback) {
  using namespace rekey_tools;
  DateReviewOptions o;o.reference_col=3;o.threshold_col=4;
  auto r=ReviewTableDates("ID\t最終接続\t基準日\t日数\n001\t2026/12/01\t2026/12/25\t24\n002\t2026/12/01\t2026/12/25\t25\n003\t2026/12/01\t\t0\n004\t2026/12/01\t2026/02/29\t",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.stale,1);EXPECT_EQ(r.ok,1);EXPECT_EQ(r.action_rows,1);
  EXPECT_EQ(r.missing_reference,1);EXPECT_EQ(r.invalid_reference,1);EXPECT_EQ(r.missing_threshold,1);EXPECT_EQ(r.invalid_threshold,1);
  EXPECT_NE(r.unknown.find("基準日空欄 / 基準日数不正"),std::string::npos);
  EXPECT_NE(r.all.find("24\t基準日数以上\t24\t001"),std::string::npos);
}

TEST(RekeyDateReviewTest, CalendarBoundaryStatusAndExactRowAudit) {
  using namespace rekey_tools;
  DateReviewOptions o;o.reference="2026/12/25";
  auto r=ReviewTableDates("ID\t日付\t備考\n001\t2026/09/16\t0001\n002\t2026/09/17\tA\n003\t2026/12/26\tB\n004\t\tC\n005\t2026/02/29\tD",o);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.action_rows,1);EXPECT_EQ(r.ok,1);EXPECT_EQ(r.future,1);
  EXPECT_EQ(r.invalid,1);EXPECT_EQ(r.missing,1);
  EXPECT_NE(r.action.find("100\t基準日数以上\t001\t2026/09/16\t0001"),std::string::npos);
  EXPECT_NE(r.unknown.find("未来日・要確認\t003"),std::string::npos);
  EXPECT_EQ(ParseTable(r.all,'\t').rows.size(),6);
  o.deadline=true;o.threshold=7;
  r=ReviewTableDates("ID\t期日\nA\t2026/12/24\nB\t2026/12/25\nC\t2027/01/01\nD\t2027/01/02",o);
  EXPECT_EQ(r.overdue,1);EXPECT_EQ(r.today,1);EXPECT_EQ(r.soon,1);EXPECT_EQ(r.ok,1);
  EXPECT_EQ(r.action_rows,3);EXPECT_TRUE(r.unknown.empty());
  o.timestamp=true;o.deadline=false;o.threshold=1;
  r=ReviewTableDates("ID\t日時\nA\t2026-12-24T15:00:00Z\nB\t2026-12-24T14:59:59Z",o);
  EXPECT_EQ(r.ok,1);EXPECT_EQ(r.stale,1);
  EXPECT_EQ(ReviewDateDay("1969-12-31T14:59:59Z",true),LatestCalendarDate("1969/12/31"));
  EXPECT_EQ(ReviewDateDay("1969-12-31T15:00:00Z",true),LatestCalendarDate("1970/01/01"));
  EXPECT_EQ(ReviewTableDates("ID\t日時\nA",o).error,"rectangle");
  EXPECT_EQ(FindToolNavigation(3,"日付点検 stale"),(std::vector<int>{31}));
  // Archived export is judged as of the chosen reference, not today's date.
  o.reference="2026/12/01";o.threshold=100;
  const auto archived=ReviewTableDates("ID\t最終接続\n001\t2026-09-15T15:30:00Z",o);
  EXPECT_EQ(archived.ok,1);EXPECT_NE(archived.all.find("2026/12/01\t76"),std::string::npos);
  o.reference="2026/12/25";
  const auto current=ReviewTableDates("ID\t最終接続\n001\t2026-09-15T15:30:00Z",o);
  EXPECT_EQ(current.stale,1);EXPECT_NE(current.action.find("2026/12/25\t100"),std::string::npos);
}

TEST(RekeyLatestRowsTest, ObservedTransitionsCountEventsAndDistinctKeys) {
  using namespace rekey_tools;
  LatestRowsOptions o;o.history_cols="3";
  auto r=SelectLatestRows("ID\t時\t状態\n001\t2026/12/4\t済\n001\t2026/12/1\t未\n001\t2026/12/2\t済\n001\t2026/12/3\t未\n1\t2026/12/1\t未\n1\t2026/12/2\t済\n002\t2026/12/1\t済",o);
  EXPECT_TRUE(r.history_error.empty());EXPECT_EQ(r.history_changes,4);EXPECT_EQ(r.history_changed_groups,2);EXPECT_EQ(r.history_single_groups,1);
  EXPECT_NE(r.history_transitions.find("3\t状態\t未\t済\t3\t2"),std::string::npos);
  EXPECT_NE(r.history_keys.find("観測1件・比較なし\t002"),std::string::npos);
}

TEST(RekeyLatestRowsTest, OptionalObservedChangeHistoryKeepsAmbiguousGroupsSeparate) {
  using namespace rekey_tools;
  LatestRowsOptions o;o.history_cols="3";
  const auto r=SelectLatestRows("ID\t時\t状態\n001\t2026/12/3\t済\n001\t2026/12/1\t未\n001\t2026/12/2\t済\n002\t2026/12/3\t済\n002\t2026/12/1\t未\n002\t2026-12-01\t別",o);
  EXPECT_TRUE(r.error.empty());EXPECT_TRUE(r.history_error.empty());
  EXPECT_EQ(r.selected,2);EXPECT_EQ(r.history_changes,1);EXPECT_EQ(r.history_pairs,2);
  EXPECT_EQ(r.history_held_groups,1);EXPECT_EQ(r.history_held_rows,3);
  EXPECT_NE(r.history.find("変更\t001\t3\t4\t2026/12/1\t2026/12/2\t3\t状態\t未\t済"),std::string::npos);
  EXPECT_NE(r.history.find("保留・同順位\t002"),std::string::npos);
  o.history_cols="2";
  const auto bad=SelectLatestRows("ID\t時\t状態\n001\t2026/12/3\t済",o);
  EXPECT_EQ(bad.history_error,"columns");EXPECT_EQ(bad.selected,1);
}

TEST(RekeyLatestRowsTest, WithholdsUncertainGroupsAndPreservesOriginalCells) {
  using namespace rekey_tools;
  LatestRowsOptions o;
  const auto r=SelectLatestRows("ID\t日付\t備考\n001\t2026/12/1\t古い\n001\t2026-12-25\t0012\n1\t2026/2/1\t独立\n002\t2026/12/25\tA\n002\t2026-12-25\tB\n003\t2026/12/25\tC\n003\t\tD\n\t2026/12/25\tE",o);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"ID\t日付\t備考\n001\t2026-12-25\t0012\n1\t2026/2/1\t独立");
  EXPECT_EQ(r.selected,2);EXPECT_EQ(r.older,1);EXPECT_EQ(r.missing_key,1);
  EXPECT_EQ(r.invalid_groups,1);EXPECT_EQ(r.tied_groups,1);EXPECT_EQ(r.held,4);
  EXPECT_NE(r.audit.find("比較値不明・不正"),std::string::npos);
  EXPECT_NE(r.audit.find("キー空欄"),std::string::npos);
  EXPECT_FALSE(LatestCalendarDate("2026/2/29").has_value());
  EXPECT_TRUE(LatestCalendarDate("2024/2/29").has_value());
  o.mode=1;
  EXPECT_EQ(SelectLatestRows("ID\t時刻\nA\t2026-12-25T09:00:00+09:00\nA\t2026-12-25T00:00:00Z",o).tied_groups,1);
  o.mode=2;o.csv=true;
  EXPECT_EQ(SelectLatestRows("ID,N,値\nA,9999999999999999999.01,古い\nA,9999999999999999999.02,新しい",o).text,"ID\tN\t値\nA\t9999999999999999999.02\t新しい");
  EXPECT_EQ(SelectLatestRows("ID,N\nA,01\nA,1.0",o).tied_groups,1);
  EXPECT_EQ(SelectLatestRows("ID,N\nA,1\nA,1e9",o).invalid_groups,1);
}
TEST(RekeyTableToolsTest, GroupExactTotalsAndBlanks) {
  using namespace rekey_tools;
  TableGroupOptions o;o.csv=true;o.keys="1,2";o.measure_col=3;
  auto r=GroupTable("部署,状態,量\n001,未適用,99999999999999999999.1\n002,済,\n001,未適用,-99999999999999999999\n001,済,2.01",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.input_rows,4);EXPECT_EQ(r.groups,3);
  EXPECT_EQ(r.text,"部署\t状態\t件数\t数値件数\t空欄件数\t合計\t最小\t最大\n001\t未適用\t2\t2\t0\t0.1\t-99999999999999999999\t99999999999999999999.1\n002\t済\t1\t0\t1\t\t\t\n001\t済\t1\t1\t0\t2.01\t2.01\t2.01");
  EXPECT_EQ(GroupTable("A,B,C\nx,y,1e3",o).error,"number");
  EXPECT_EQ(GroupTable("A,B,C\nx,y,0.0000001",o).error,"number");
  o.measure_col=0;EXPECT_EQ(GroupTable("A,B\n01,x\n1,x\n01,x",o).text,"A\tB\t件数\n01\tx\t2\n1\tx\t1");
  o.keys="1,1";EXPECT_EQ(GroupTable("A,B\nx,y",o).error,"keys");
}

TEST(RekeyTableToolsTest, GroupSharesExactAndNoMisleadingNegativeOrBlank) {
  using namespace rekey_tools;
  TableGroupOptions o;o.measure_col=2;
  const auto r=GroupTable("ID\tN\n001\t0.1\n001\t0.2\n002\t",o);
  ASSERT_TRUE(r.error.empty());EXPECT_TRUE(r.numeric_share_note.empty());
  const auto t=ParseTable(r.shares,'\t');
  ASSERT_TRUE(t.error.empty());ASSERT_EQ(t.rows.size(),3);
  EXPECT_EQ(t.rows[1],(TableRow{"001","2","66.67","2","0","0.3","100.00"}));
  EXPECT_EQ(t.rows[2],(TableRow{"002","1","33.33","0","1","",""}));
  EXPECT_EQ(GroupSharePercent("1","32"),"3.13");
  EXPECT_EQ(GroupSharePercent("99999999999999999999999999999999","999999999999999999999999999999990"),"10.00");
  const auto neg=GroupTable("ID\tN\n001\t-1\n002\t2",o);
  ASSERT_TRUE(neg.error.empty());EXPECT_FALSE(neg.numeric_share_note.empty());
  EXPECT_TRUE(ParseTable(neg.shares,'\t').rows[1].back().empty());
}
TEST(RekeyTableToolsTest, GroupDetailRetainsOriginalRowsAndCellStrings) {
  using namespace rekey_tools;
  TableGroupOptions o;o.keys="1,2";
  auto r=GroupTable("部門\t状態\t端末\t備考\n001\t未適用\t0007\t\"複数\n行\"\n01\t未適用\t0020\t保留\n001\t未適用\t0012\t=未確認\n001\t済\t0001\t",o);
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.members.size(),3);
  auto a=ExtractTableGroup(r,0);EXPECT_EQ(a.rows,2);EXPECT_TRUE(a.formula_like);
  EXPECT_EQ(a.text,"部門\t状態\t端末\t備考\n001\t未適用\t0007\t\"複数\n行\"\n001\t未適用\t0012\t=未確認");
  EXPECT_EQ(ExtractTableGroup(r,1).rows,1);EXPECT_EQ(ExtractTableGroup(r,3).error,"group");
  o.header=false;o.keys="1";auto q=GroupTable("\"\"\n001\n\"\"",o);
  ASSERT_TRUE(q.error.empty());EXPECT_EQ(ExtractTableGroup(q,0).text,"\"\"\n\"\"");
}
TEST(RekeyToolsTest, LedgerReconciliationDetectsBothDirectionsWithoutCoercingIds) {
  using namespace rekey_tools;
  const auto a="端末ID\t備考\n0007\ta\n007\tb\n0011\tc\n0007\td\n1234567890123456\te\n\tblank";
  const auto b="端末ID\t備考\n0007\ta\n0009\tb\n0011\tc\n0011\td\n1234567890123457\te\n\tblank";
  TableLookupOptions o;
  const auto r=ReconcileTable(a,b,o);
  EXPECT_EQ(r.a_rows,6);EXPECT_EQ(r.b_rows,6);EXPECT_EQ(r.a_only,2);EXPECT_EQ(r.b_only,2);
  EXPECT_EQ(r.shared,0);EXPECT_EQ(r.ambiguous,2);EXPECT_EQ(r.blank_a,1);EXPECT_EQ(r.blank_b,1);
  EXPECT_NE(r.text.find("重複キー・要確認\t0007\t2\t1\t2,5\t2"),std::string::npos);
  EXPECT_NE(r.text.find("Aのみ\t1234567890123456"),std::string::npos);
  EXPECT_NE(r.text.find("Bのみ\t1234567890123457"),std::string::npos);
  EXPECT_EQ(ReconcileTable("ID","ID\nx",o).b_only,1);
  const auto l=LookupTable(a,b,o);EXPECT_EQ(l.rows,6);EXPECT_EQ(l.matched,2);EXPECT_EQ(l.not_found,2);
  EXPECT_EQ(l.ambiguous,1);EXPECT_EQ(l.blank,1);
}
TEST(RekeyToolsTest, NormalizedKeyAuditDoesNotChooseOrEnrich) {
  using namespace rekey_tools;
  TableLookupOptions o;o.keys_a="1,2";o.keys_b="1,2";
  auto r=AuditNormalizedKeys("PC\tID\n ＰＣ００１　\t001\nPC2\t002\nＰＣ２\t002\n　\t003",
    "PC\tID\npc001\t001\npc2\t002\nother\t004",o,7);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.a_rows,4);EXPECT_EQ(r.b_rows,3);EXPECT_EQ(r.candidates,1);EXPECT_EQ(r.ambiguous,1);EXPECT_EQ(r.b_only,1);EXPECT_EQ(r.blank_a,1);
  EXPECT_NE(r.text.find("表記ゆれ候補\tA\t2\t1\t1\t2\t ＰＣ００１　\t001"),std::string::npos);
  EXPECT_NE(r.text.find("重複・表記衝突 要確認\tA\t3\t2\t1\t\tPC2"),std::string::npos);
  EXPECT_EQ(AuditNormalizedKeys("x\ny","x\ny",o,0).error,"normalize");
}

TEST(RekeyToolsTest, AuditNormalizedKeysShowsProvenanceForDuplicateHeaders) {
  using namespace rekey_tools;
  TableLookupOptions o;o.keys_a="1,2";o.keys_b="1,3";
  const auto a="拠点\t端末名\t端末名\n01\tＰＣ－０００７\tdecoy\n02\tＰＣ－０００７\tshared\n01\tＰＣ－０００８\tdecoy\n01\tpc-0009\tdecoy";
  const auto b="拠点\t端末名\t端末名\n01\tdecoy\tpc-0007\n01\tdecoy\tＰＣ－０００８\n01\tdecoy\tpc-0008\n01\tdecoy\tpc-9";
  const auto r=AuditNormalizedKeys(a,b,o,7);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.candidates,1);EXPECT_EQ(r.ambiguous,1);EXPECT_EQ(r.a_only,2);EXPECT_EQ(r.b_only,1);
  EXPECT_NE(r.text.find("元キー2(A2/B3)"),std::string::npos);
  EXPECT_NE(r.text.find("キー2(A2/B3)\tキー2:全半角・大小文字"),std::string::npos);
  EXPECT_NE(r.text.find("重複・表記衝突 要確認\tA\t4\t1\t2\t\t01\tＰＣ－０００８"),std::string::npos);
  EXPECT_EQ(r.text.find("decoy"),std::string::npos);EXPECT_EQ(r.text.find("shared"),std::string::npos);
  EXPECT_EQ(ReconcileTable(a,b,o).shared,1);
}

TEST(RekeyToolsTest, ColumnNormalizePreservesAndFlagsCollisions) {
  using namespace rekey_tools;
  ColumnTransformOptions o;o.mode=ColumnTransformMode::kNormalize;o.columns="1";o.normalize_mask=7;
  auto r=TransformColumns("端末\tID\n ＰＣ００１　\t0001\npc001\t0002\n　\t0003\n東京アＡ\t0004",o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.rows,4);EXPECT_EQ(r.cols,4);
  EXPECT_EQ(r.collision_groups,1);EXPECT_EQ(r.collision_cells,2);EXPECT_EQ(r.blanked,1);
  EXPECT_NE(r.text.find(" ＰＣ００１　\t0001\tpc001\t表記統合・要確認"),std::string::npos);
  EXPECT_NE(r.text.find("東京アＡ\t0004\t東京アa"),std::string::npos);
  o.normalize_mask=0;EXPECT_EQ(TransformColumns("A\nX",o).error,"normalize");
}

TEST(RekeyToolsTest, ColumnFillDownPreservesOriginalAndExplicitBoundaries) {
  using namespace rekey_tools;
  ColumnTransformOptions o;o.mode=ColumnTransformMode::kFillDown;o.columns="2";o.fill_groups="1";
  const auto r=TransformColumns("区分\t部署\tID\nA\t001\t1\nA\t\t2\nB\t\t3\nB\t002\t4\nB\t\t5\n\t\t6\nB\t\t7",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.filled,2);EXPECT_EQ(r.fill_held,3);
  EXPECT_NE(r.text.find("A\t\t2\t001\t2\t上の値・候補"),std::string::npos);
  EXPECT_NE(r.text.find("B\t\t7\t\t\t補完元なし"),std::string::npos);
  o.fill_groups="2";EXPECT_EQ(TransformColumns("A\tB\nX\tY",o).error,"fill_groups");
}

TEST(RekeyToolsTest, ScheduleCheckpointsSeparateObservedAndMatched) {
  using namespace rekey_tools;
  ScheduleAuditOptions o;o.cutoff="unix:240";o.cutoff_zone=0;o.early_minutes=0;o.late_minutes=0;
  const auto r=AuditSchedule("ID\t時刻\n001\tunix:0\n001\tunix:60\n001\tunix:300",
    "ID\t時刻\n001\tunix:60\n001\tunix:200\n001\tunix:400",o);
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.checkpoint_rows,1);
  const auto t=ParseTable(r.checkpoints,'\t');ASSERT_EQ(t.rows.size(),2);
  EXPECT_EQ(t.rows[1][2],"unix:200");EXPECT_EQ(t.rows[1][4],"unix:60");
  EXPECT_EQ(t.rows[1][8],"unix:0");EXPECT_EQ(t.rows[1][10],"unix:300");
}
TEST(RekeyToolsTest, ScheduleGapUsesChronologicalPlanEvidence) {
  using namespace rekey_tools;
  ScheduleAuditOptions o;o.cutoff="unix:30000";o.cutoff_zone=0;
  o.early_minutes=0;o.late_minutes=0;
  const auto r=AuditSchedule("ID\t時刻\n001\tunix:120\n001\tunix:0\n001\tunix:60\n001\tunix:180\n001\tunix:240",
    "ID\t時刻\n001\tunix:120",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.gap_rows,2);EXPECT_EQ(r.gap_plans,4);
  const auto t=ParseTable(r.gaps,'\t');ASSERT_EQ(t.rows.size(),3);
  EXPECT_EQ(t.rows[1][1],"unix:0");EXPECT_EQ(t.rows[1][2],"unix:60");EXPECT_EQ(t.rows[1][6],"3,4");EXPECT_EQ(t.rows[2][6],"5,6");
}
TEST(RekeyToolsTest, ScheduleJobSummaryReconcilesEveryStatus) {
  using namespace rekey_tools;
  ScheduleAuditOptions o;o.cutoff="unix:3600";o.cutoff_zone=0;
  const auto r=AuditSchedule("ID\t時刻\n001\tunix:0\n001\tunix:3500\n002\tunix:3000\n003\tunix:7200\n004\tbad\n\tunix:0",
    "ID\t時刻\n001\tunix:3500\n001\tunix:4000\n009\tunix:100",o);
  ASSERT_TRUE(r.error.empty());const auto t=ParseTable(r.summary,'\t');
  ASSERT_EQ(r.summary_rows,6);ASSERT_EQ(t.rows.size(),7);
  EXPECT_EQ(t.rows[1][0],"キー空欄");EXPECT_EQ(t.rows[2][1],"001");
  EXPECT_EQ(t.rows[2][2],"2");EXPECT_EQ(t.rows[2][3],"2");EXPECT_EQ(t.rows[2][4],"1");EXPECT_EQ(t.rows[2][8],"1");
}
TEST(RekeyToolsTest, ScheduleAuditCutoffDoesNotCallFutureOrGraceMissing) {
  using namespace rekey_tools;
  ScheduleAuditOptions o;o.cutoff="unix:3600";o.cutoff_zone=0;
  const auto r=AuditSchedule("ID\t時刻\nA\tunix:0\nB\tunix:3000\nC\tunix:7200\nD\tunix:3500",
    "ID\t時刻\nA\tunix:4000\nD\tunix:3500",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.plan_unmatched,1);EXPECT_EQ(r.plan_in_grace,1);EXPECT_EQ(r.plan_not_due,1);EXPECT_EQ(r.actual_after_cutoff,1);EXPECT_EQ(r.matched,1);EXPECT_EQ(r.review_rows,1);
  o.cutoff="unknown";EXPECT_EQ(AuditSchedule("ID\t時刻\nA\tunix:0","ID\t時刻\nA\tunix:0",o).error,"cutoff");
}
TEST(RekeyToolsTest, ScheduleReviewQueueDeduplicatesPairedDifferences) {
  using namespace rekey_tools;
  const auto r=AuditSchedule("ID\t時刻\n001\tunix:0\n002\tunix:60\n003\tunix:120",
    "ID\t時刻\n001\tunix:0\n002\tunix:120\n004\tunix:180",ScheduleAuditOptions{});
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.review_rows,3);
  auto t=ParseTable(r.review,'\t');ASSERT_EQ(t.rows.size(),4);
  EXPECT_EQ(t.rows[1][0],"照合済み");EXPECT_EQ(t.rows[1][2],"3");EXPECT_EQ(t.rows[1][4],"3");
  EXPECT_EQ(t.rows[2][1],"該当実績なし");EXPECT_EQ(t.rows[3][1],"該当予定なし");
}
TEST(RekeyToolsTest, ScheduleWeekdayAndExplicitExceptionsUseJst) {
  using namespace rekey_tools;
  const std::string head="ジョブID\t開始時刻\t終了上限時刻\t間隔（分）\t曜日（JST）\t除外日（JST）";
  const auto plan=GenerateScheduleGridBatch(head+"\nA\t2026-12-24 15:00:00Z\t2027-01-03 15:00:00Z\t1440\t月,火,水,木,金\t2026-12-30,2027-01-01",0);
  ASSERT_TRUE(plan.error.empty());EXPECT_EQ(plan.rows,5);
  EXPECT_EQ(plan.text.find("2026-12-30"),std::string::npos);
  EXPECT_EQ(plan.text.find("2027-01-01"),std::string::npos);
  EXPECT_NE(plan.text.find("2027-01-04 00:00:00+09:00"),std::string::npos);
  EXPECT_EQ(GenerateScheduleGridBatch(head+"\nA\tunix:0\tunix:86400\t1440\t月,月\t",0).error,"weekdays");
  EXPECT_EQ(GenerateScheduleGridBatch(head+"\nA\tunix:0\tunix:86400\t1440\t毎日\t2026-02-30",0).error,"excluded_dates");
}
TEST(RekeyToolsTest, MultiScheduleKeepsJobIdentityAndRejectsDuplicateWindows) {
  using namespace rekey_tools;
  const std::string head="ジョブID\t開始時刻\t終了上限時刻\t間隔（分）";
  const auto a=GenerateScheduleGridBatch(head+"\n001\tunix:0\tunix:3600\t60\n002\tunix:0\tunix:3600\t60",0);
  ASSERT_TRUE(a.error.empty());EXPECT_EQ(a.rows,4);EXPECT_EQ(a.rules,2);
  auto t=ParseTable(a.text,'\t');EXPECT_EQ(t.rows[1][0],"001");EXPECT_EQ(t.rows[3].back(),"3");
  auto o=ScheduleAuditOptions{};auto b=AuditGeneratedSchedule(a,"ジョブID\t時刻\n001\tunix:0\n002\tunix:0",o);
  ASSERT_TRUE(b.error.empty());EXPECT_EQ(b.matched,2);EXPECT_EQ(b.plan_unmatched,2);
  o.keys_b="";EXPECT_EQ(AuditGeneratedSchedule(a,"ジョブID\t時刻\n001\tunix:0",o).error,"requires_job_key");
  auto duplicate=GenerateScheduleGridBatch(head+"\n001\tunix:0\tunix:3600\t60\n001\tunix:3600\tunix:7200\t60",0);
  EXPECT_EQ(duplicate.error,"duplicate");EXPECT_EQ(duplicate.error_rule,3);
}
TEST(RekeyToolsTest, DirectGeneratedScheduleRespectsActualSchemaAndKeepsPlan) {
  using namespace rekey_tools;
  auto g=GenerateScheduleGrid("2026-12-24 00:00:00","2026-12-24 03:00:00",60,1,"001");
  ASSERT_TRUE(g.error.empty());const auto snapshot=g.text;
  ScheduleAuditOptions o;o.csv_b=true;o.time_b=1;o.keys_b="2";
  auto r=AuditGeneratedSchedule(g,"時刻,ID\n2026-12-24 00:03:00,001\n2026-12-24 01:02:00,001",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched,2);EXPECT_EQ(r.plan_unmatched,2);EXPECT_EQ(g.text,snapshot);
  o.header=false;o.csv_b=false;o.time_b=1;o.keys_b="";
  r=AuditGeneratedSchedule(g,"2026-12-24 00:00:00",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched,1);EXPECT_EQ(r.plan_unmatched,3);
}
TEST(RekeyToolsTest, ScheduleGridExplicitBoundariesAndActualMatching) {
  using namespace rekey_tools;
  auto g=GenerateScheduleGrid("2026-12-24 00:00:00","2026-12-24 03:30:00",60,1,"001");
  ASSERT_TRUE(g.error.empty());EXPECT_EQ(g.rows,4);EXPECT_FALSE(g.end_on_grid);
  EXPECT_TRUE(g.text.ends_with("001\t2026-12-24 03:00:00+09:00"));
  ScheduleAuditOptions o;auto r=AuditSchedule(g.text,"ジョブID\t時刻\n001\t2026-12-24 00:03:00+09:00",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched,1);EXPECT_EQ(r.plan_unmatched,3);
  EXPECT_FALSE(GenerateScheduleGrid("unix:0","unix:999999",1,1,"001").error.empty());
}
TEST(RekeyToolsTest, MultiSourceIssueQueueKeepsReferencesAndScope) {
  using namespace rekey_tools;
  std::array<ManyStackInput,3> a={{{"ID\t値\n001\t1\n002\t2\n002\t3\n\t5\n003\t4\n004\t5",false},{"ID,値\n001,1.01\n003,9\n004,bad",true},{"ID\t値\n001\t1\n003\t4\n004\t5",false}}};
  const auto r=CoverManyTables(a,{"ID"},{"値"},{"値"},"0.02");
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.issues,4);
  auto t=ParseTable(r.issue_text,'\t');ASSERT_TRUE(t.error.empty());ASSERT_EQ(t.rows.size(),5);
  EXPECT_EQ(t.rows[1][0],"002");EXPECT_EQ(t.rows[1][t.rows[1].size()-3],"表B・表C");EXPECT_EQ(t.rows[1][t.rows[1].size()-2],"表A");
  EXPECT_EQ(t.rows[2].back(),"表A");EXPECT_EQ(t.rows[3][t.rows[3].size()-4],"差分");EXPECT_EQ(t.rows[4][t.rows[4].size()-4],"保留：数値不正");
}
TEST(RekeyToolsTest, MultiSourceCoverageSummaryAndPatternsNeverCountBlankKeys) {
  using namespace rekey_tools;
  std::array<ManyStackInput,3> a={{{"ID\t状態\n001\tA\n001\tB\n002\tX\n\tY",false},{"ID,状態\n001,A\n003,X",true},{"ID\t状態\n002\tX\n003\tX",false}}};
  auto r=CoverManyTables(a,{"ID"});ASSERT_TRUE(r.error.empty());
  auto s=ParseTable(r.summary_text,'\t'),p=ParseTable(r.pattern_text,'\t');
  ASSERT_TRUE(s.error.empty()&&p.error.empty());
  EXPECT_EQ(s.rows[1],TableRow({"表A","4","2","1","1","1","2","1"}));
  EXPECT_EQ(p.rows[1],TableRow({"表A・表B","表C","1","1"}));
  EXPECT_EQ(p.rows[2],TableRow({"表A・表C","表B","1","0"}));
  EXPECT_EQ(p.rows[3],TableRow({"表B・表C","表A","1","0"}));
}
TEST(RekeyToolsTest, MultiSourceDecimalRangeDoesNotCoerceUnknown) {
  using namespace rekey_tools;
  std::array<ManyStackInput,3> a={{{"ID\t容量\n001\t10.00\n002\t-0.50\n003\t9GB",false},{"ID,容量\n001,10.1\n002,0.50\n003,9",true},{"ID\t容量\n001\t10.05\n002\t-0.25\n003\t9",false}}};
  auto r=CoverManyTables(a,{"ID"},{"容量"},{"容量"},"0.1");ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.value_within,1);EXPECT_EQ(r.value_changed,1);EXPECT_EQ(r.value_held,1);
  auto p=ParseTable(r.text,'\t');EXPECT_EQ(p.rows[1][8],"許容範囲内");EXPECT_EQ(p.rows[1].back(),"0.1");
  EXPECT_EQ(p.rows[2].back(),"1");EXPECT_EQ(p.rows[3][8],"保留：数値不正");EXPECT_EQ(p.rows[3].back(),"");
  EXPECT_EQ(CoverManyTables(a,{"ID"},{"容量"},{"ID"},"0").error,"numeric_fields");
}
TEST(RekeyToolsTest, MultiSourceValueAuditHoldsDuplicatesAndUnknown) {
  using namespace rekey_tools;
  std::array<ManyStackInput,3> input={{{"ID\tOS\n001\tA\n002\tB\n003\t\n004\tC\n004\tD",false},{"OS,ID\nA,001\nC,002\nX,003\nC,004",true},{"ID\tOS\n001\tA\n002\tB\n003\tX\n004\tC",false}}};
  auto r=CoverManyTables(input,{"ID"},{"OS"});ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.value_equal,1);EXPECT_EQ(r.value_changed,1);EXPECT_EQ(r.value_held,2);
  auto p=ParseTable(r.text,'\t');
  EXPECT_EQ(p.rows[2][8],"差分");EXPECT_EQ(p.rows[2][9],"OS");
  EXPECT_EQ(p.rows[4][8],"保留：重複");EXPECT_EQ(p.rows[4][10],"");
  EXPECT_EQ(CoverManyTables(input,{"ID"},{"missing"}).error,"missing_value");
}
TEST(RekeyToolsTest, MultiSourceKeyCoveragePreservesBlankAndDuplicateRows) {
  using namespace rekey_tools;
  std::array<ManyStackInput,3> input={{{"PC\tKB\n001\tX\n001\tX\n\tX",false},{"KB,PC\nX,001\nY,001",true},{"PC\tKB\n001\tX",false}}};
  auto r=CoverManyTables(input,{"PC","KB"});ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.keys,2);EXPECT_EQ(r.all,1);EXPECT_EQ(r.partial,1);EXPECT_EQ(r.duplicates,1);EXPECT_EQ(r.blank,1);
  auto p=ParseTable(r.text,'\t');EXPECT_EQ(p.rows[1],TableRow({"001","X","全表・重複","2","2,3","1","2","1","2"}));
  EXPECT_EQ(p.rows[2],TableRow({"","X","キー空欄","1","4","","","",""}));
  EXPECT_EQ(CoverManyTables(input,{"missing"}).error,"missing_key");
}
TEST(RekeyToolsTest, ManyStackRetainsExactSourceRowAndMissingColumns) {
  using namespace rekey_tools;
  const std::array<ManyStackInput,3> inputs={{{"ID\t部署\n001\tA",false},{"部署,ID\nB,002",true},{"ID\t状態\n003\t",false}}};
  auto strict=StackManyTables(inputs,false);
  EXPECT_EQ(strict.error,"schema");EXPECT_TRUE(strict.text.empty());
  const auto r=StackManyTables(inputs,true);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.rows,3);EXPECT_EQ(r.missing_cells,3);
  EXPECT_TRUE(r.text.ends_with("C\t2\t003\t\t"));
  EXPECT_EQ(r.sources[2].absent_columns,TableRow{"部署"});
}

TEST(RekeyToolsTest, ColumnTransformKeepsOriginalFieldsAndExactDelimiters) {
  using namespace rekey_tools;
  ColumnTransformOptions o;
  auto r=TransformColumns("部署\tID\nA\t0001\nB\t",o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"部署\tID\t加工\nA\t0001\tA-0001\nB\t\tB-");
  o.mode=ColumnTransformMode::kSplit;o.columns="2";o.parts=3;
  r=TransformColumns("部署\tID\nA\t01--03\nB\t00",o);
  EXPECT_EQ(r.padded,2);EXPECT_TRUE(r.text.ends_with("B\t00\t00\t\t"));
  o.parts=2;EXPECT_EQ(TransformColumns("部署\tID\nA\t01--03",o).error,"split_overflow");
  o.mode=ColumnTransformMode::kReplace;o.replacement=".";o.columns="1,2";
  r=TransformColumns("部署\tID\nA-B\t00-01",o);
  EXPECT_EQ(r.changed,2);EXPECT_TRUE(r.text.ends_with("A-B\t00-01\tA.B\t00.01"));
  EXPECT_EQ(FindToolNavigation(3,"列加工 transform"),(std::vector<int>{22}));
}

TEST(RekeyToolsTest, DisplayJoinDoesNotImplyCompositeKeyIdentity) {
  using namespace rekey_tools;
  ColumnTransformOptions o;
  const auto joined=TransformColumns("部署\t端末ID\nA-B\t001\nA\tB-001",o);
  ASSERT_TRUE(joined.error.empty());
  EXPECT_EQ(joined.text,"部署\t端末ID\t加工\nA-B\t001\tA-B-001\nA\tB-001\tA-B-001");
  TableLookupOptions lookup;lookup.keys_a="1,2";lookup.keys_b="1,2";
  const auto r=ReconcileTable("部署\t端末ID\nA-B\t001\nA\tB-001",
      "部署\t端末ID\nA-B\t001",lookup);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.shared,1);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.ambiguous,0);
  o.separator="aa";
  EXPECT_EQ(TransformColumns("左\t右\na\tb\n\tab",o).text,
            "左\t右\t加工\na\tb\taaab\n\tab\taaab");
}

TEST(RekeyToolsTest, TableStackByExactHeaderAndExplicitUnion) {
  using namespace rekey_tools;
  TableStackOptions o;
  auto r=StackTables("ID\t部署\n001\tA","部署\tID\nB\t002",o);
  EXPECT_EQ(r.text,"入力元\t元レコード\tID\t部署\nA\t2\t001\tA\nB\t2\t002\tB");
  EXPECT_EQ(r.rows_a,1);EXPECT_EQ(r.rows_b,1);EXPECT_EQ(r.missing_cells,0);
  EXPECT_EQ(StackTables("ID\t部署\n001\tA","ID\t状態\n002\tOK",o).error,"schema");
  o.allow_union=true;r=StackTables("ID\t部署\n001\tA","ID\t状態\n002\tOK",o);
  EXPECT_EQ(r.text,"入力元\t元レコード\tID\t部署\t状態\nA\t2\t001\tA\t\nB\t2\t002\t\tOK");
  EXPECT_EQ(r.missing_cells,2);EXPECT_EQ(r.only_a,TableRow{"部署"});EXPECT_EQ(r.only_b,TableRow{"状態"});
  EXPECT_EQ(StackTables("ID\tID\n001\t2","ID\n002",o).error,"header");
}
TEST(RekeyToolsTest, UnpivotRetainsExactValuesAndOriginalCoordinates) {
  using namespace rekey_tools;
  TableUnpivotOptions o;
  auto r=UnpivotTable("ID\t月\t月\n001\t有\t\n002\t0\t未",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,4);
  EXPECT_EQ(r.text,"キー列1:ID\t元レコード\t元列番号\t元列名\t値\n001\t2\t2\t月\t有\n001\t2\t3\t月\t\n002\t3\t2\t月\t0\n002\t3\t3\t月\t未");
  o.skip_empty=true;r=UnpivotTable("ID\t月\t月\n001\t有\t\n002\t0\t未",o);
  EXPECT_EQ(r.rows,3);EXPECT_EQ(r.skipped,1);
  o.value_columns="1,2";EXPECT_EQ(UnpivotTable("ID\t月\n001\t0",o).error,"overlap");
  EXPECT_EQ(FindToolNavigation(3,"逆ピボット unpivot"),(std::vector<int>{23}));
}

TEST(RekeyToolsTest, ExplicitToolPinsKeepStableOrderAndBounds) {
  using namespace rekey_tools;
  std::vector<int> p={44,3,44,-1,999,5};
  EXPECT_EQ(NormalizeToolPins(p),(std::vector<int>{44,3,5}));
  EXPECT_TRUE(ToggleToolPin(44,&p));EXPECT_EQ(p,(std::vector<int>{3,5}));
  EXPECT_TRUE(ToggleToolPin(44,&p));EXPECT_EQ(p,(std::vector<int>{3,5,44}));
  EXPECT_EQ(FindPinnedToolNavigation(p,"port range"),(std::vector<int>{44}));
  EXPECT_EQ(FindPinnedToolNavigation(p,""),p);
  std::vector<int> full;
  for(size_t i=0;i<kMaxToolPins;++i)EXPECT_TRUE(ToggleToolPin(static_cast<int>(i),&full));
  EXPECT_FALSE(ToggleToolPin(44,&full));EXPECT_TRUE(ToggleToolPin(4,&full));EXPECT_TRUE(ToggleToolPin(44,&full));
  EXPECT_EQ(full.size(),kMaxToolPins);
}

TEST(RekeyToolsTest, StandardizeTablePreservesSourceAndAuditsMissing) {
  using namespace rekey_tools;
  const std::string schema="出力列名\t種別\t元列名または固定値\n"
      "ID\t列\t番号\n名前\t列\t端末\nIP\t任意列\tIP\n備考\t空欄\t\n地域\t固定\t東京";
  const auto r=StandardizeTable("端末,番号,余分\nPC,0001,unused",schema,true);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,1);EXPECT_EQ(r.cols,5);
  EXPECT_EQ(r.missing_columns,1);EXPECT_EQ(r.missing_cells,1);EXPECT_EQ(r.unused,1);
  EXPECT_EQ(ParseTable(r.text,'\t').rows[1],(TableRow{"0001","PC","","","東京"}));
  EXPECT_NE(r.audit.find("元列なし・空欄"),std::string::npos);
  EXPECT_NE(r.audit.find("未使用元列"),std::string::npos);
  const auto e=StandardizeTable("番号\t端末\tIP\n0001\t=TEXT\t",schema,false);
  EXPECT_TRUE(e.error.empty());EXPECT_EQ(e.missing_cells,0);EXPECT_TRUE(e.formula_like);
  EXPECT_NE(e.audit.find("IP\t任意列\tIP\t元列あり\t3\t1\t0"),std::string::npos);
  const auto bad=StandardizeTable("番号\t番号\n001\t002",schema,false);
  EXPECT_EQ(bad.error,"source_header");EXPECT_TRUE(bad.text.empty());EXPECT_TRUE(bad.audit.empty());
  const auto missing=StandardizeTable("番号\n001",schema,false);
  EXPECT_EQ(missing.error,"missing_required");EXPECT_TRUE(missing.text.empty());
}

TEST(RekeyToolsTest, SchemaAliasesAndTemplateAreExplicit) {
  using namespace rekey_tools;
  const std::string m="出力列名\t種別\t元列名または固定値\nID\t候補列\t資産番号|AssetID\nPC\t候補列\t端末名|ComputerName\nIP\t任意候補列\tIP|Address";
  const auto r=StandardizeTable("ComputerName,AssetID,Address\nPC-01,000012,",m,true);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(ParseTable(r.text,'\t').rows[1],(TableRow{"000012","PC-01",""}));
  EXPECT_EQ(r.missing_columns,0);
  EXPECT_NE(r.audit.find("採用元列: Address\t3\t1\t0"),std::string::npos);
  const auto absent=StandardizeTable("端末名\t資産番号\nPC-01\t000012",m,false);
  EXPECT_EQ(absent.text,r.text);EXPECT_EQ(absent.missing_columns,1);
  EXPECT_NE(absent.audit.find("元列なし・空欄"),std::string::npos);
  const auto ambiguous=StandardizeTable("端末名,ComputerName,AssetID\nPC,PC,01",m,true);
  EXPECT_EQ(ambiguous.error,"ambiguous_alias");EXPECT_TRUE(ambiguous.text.empty());EXPECT_TRUE(ambiguous.audit.empty());
  const auto recipe=SchemaTemplateFromTable("\"A\"\"B\",AssetID\nprivate,0001",true);
  ASSERT_TRUE(recipe.error.empty());EXPECT_EQ(recipe.text.find("private"),std::string::npos);
  const auto roundtrip=StandardizeTable("\"A\"\"B\",AssetID\nprivate,0001",recipe.text,true);
  ASSERT_TRUE(roundtrip.error.empty());EXPECT_EQ(ParseTable(roundtrip.text,'\t').rows[0],(TableRow{"A\"B","AssetID"}));
  EXPECT_EQ(SchemaTemplateFromTable("ID,ID\n1,2",true).error,"source_header");
}

TEST(RekeyToolsTest, PositionSchemaRequiresReviewedHeaderAndKeepsDuplicateIdentity) {
  using namespace rekey_tools;
  const std::string input="PC\t判定\t判定\t\n0007\t旧値\t適用\t001";
  const std::string m="出力列名\t種別\t元列名または固定値\nID\t列番号\t1|PC\n状態\t列番号\t3|判定\nメモ\t列番号\t4|";
  const auto r=StandardizeTable(input,m,false);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.text,"ID\t状態\tメモ\n0007\t適用\t001");EXPECT_EQ(r.unused,1);
  EXPECT_NE(r.audit.find("判定\t未使用元列\t2"),std::string::npos);
  EXPECT_NE(r.audit.find("確認済み列番号: 判定\t3"),std::string::npos);
  EXPECT_EQ(StandardizeTable("PC\t判定\t別名\t\n0007\t旧値\t適用\t001",m,false).error,"position_header");
  EXPECT_EQ(StandardizeTable(input,"出力列名\t種別\t元列名または固定値\nID\t列\tPC\n状態\t列番号\t3|判定",false).error,"source_header");
  const auto recipe=SchemaTemplateFromTable(input,false,true);
  ASSERT_TRUE(recipe.error.empty());EXPECT_EQ(recipe.text.find("0007"),std::string::npos);
  EXPECT_EQ(ParseTable(StandardizeTable(input,recipe.text,false).text,'\t').rows[1],(TableRow{"0007","旧値","適用","001"}));
  EXPECT_EQ(SchemaTemplateFromTable(input,false).error,"source_header");
  const auto blanks=StandardizeTable("PC\t判定\n0007\t\n0008\t適用\n0009\t",
      "出力列名\t種別\t元列名または固定値\n状態\t列番号\t2|判定",false);
  const auto rows=ParseTable(blanks.text,'\t').rows;
  ASSERT_EQ(rows.size(),4);EXPECT_EQ(rows[1],(TableRow{""}));EXPECT_EQ(rows[3],(TableRow{""}));
}

TEST(RekeyToolsTest, BatchPhraseDraftsUseExactColumnsAndNeverReexpandValues) {
  using namespace rekey_tools;
  using namespace std::chrono;
  const TemplateClock clock{year{2026}/12/26,9,5};
  const auto pattern="{{rekey:日付}} {{rekey-input:ID}}\n{{rekey-input:備考}}";
  const auto r=MergeBatchPhrases("備考\tID\n\"確認\n完了\"\t0001\n\t002\n{{rekey-input:ID}}\t003",false,pattern,clock);
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.rows.size(),3);
  EXPECT_EQ(r.generated,2);EXPECT_EQ(r.missing,1);
  EXPECT_EQ(r.rows[0].text,"2026/12/26 0001\n確認\n完了");
  EXPECT_EQ(r.rows[1].issue,"備考：空欄");EXPECT_TRUE(r.rows[1].text.empty());
  EXPECT_EQ(r.rows[2].text,"2026/12/26 003\n{{rekey-input:ID}}");
  EXPECT_EQ(ParseTable(r.tsv,'\t').rows[1][3],r.rows[0].text);
  EXPECT_EQ(MergeBatchPhrases("ID\tID\t備考\na\tb\tc",false,pattern,clock).error,"headers");
  EXPECT_EQ(MergeBatchPhrases("ID\n001",false,pattern,clock).missing_field,"備考");
  EXPECT_EQ(MergeBatchPhrases("ID\t備考\n001",false,pattern,clock).error,"rectangle");
  EXPECT_TRUE(MergeBatchPhrases("ID\n=1+1",false,"{{rekey-input:ID}}",clock).formula_like);
  EXPECT_EQ(FindToolNavigation(3,"差し込み文"),(std::vector<int>{48}));
}

TEST(RekeyToolsTest, ColumnProfileKeepsBlankAndOriginalRows) {
  using namespace rekey_tools;
  const auto r=ProfileColumns("ID\t状態\tIP\t状態\n001\t済\t192.0.2.1\t=1+1\n002\t済\t192.0.2.2\t\n003\t　\t192.0.2.3\tx",false,true);
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.columns.size(),4);
  EXPECT_EQ(r.rows,3);EXPECT_EQ(r.key_candidates,2);
  EXPECT_TRUE(r.columns[0].key_candidate);EXPECT_EQ(r.columns[0].leading_zeros,3);
  EXPECT_EQ(r.columns[1].whitespace,1);EXPECT_EQ(r.columns[1].duplicate_rows,2);
  EXPECT_EQ(r.columns[1].heading_status,"同名見出し");EXPECT_EQ(r.columns[2].ipv4,3);
  EXPECT_EQ(r.columns[3].empty,1);EXPECT_TRUE(r.formula_like);
  EXPECT_TRUE(r.details.find("済\t2\t2,3")!=std::string::npos);
  EXPECT_EQ(ProfileColumns("ID\t状態\n001",false,true).error,"rectangle");
  EXPECT_FALSE(ProfileColumns("one",false,false).columns[0].key_candidate);
  EXPECT_EQ(ProfileColumns("A,A\n001,\"a\nb\"\n002,\"a\nb\"",true,true).columns[1].duplicate_rows,2);
}

TEST(RekeyToolsTest, CompositeKeysRequireExactNonblankMinimalTuples) {
  using namespace rekey_tools;
  const auto r=InspectCompositeKeys("ID\t区分\t部署\n001\ta\tx\n001\tb\tx\n01\ta\tx\n01\tb\tx",false,true,"3,1,2");
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.observations.size(),4);
  EXPECT_EQ(r.minimal_candidates,1);EXPECT_TRUE(r.observations[0].minimal);
  EXPECT_EQ(r.observations[0].columns,(std::vector<size_t>{1,2}));
  EXPECT_EQ(r.observations[1].duplicate_rows,4);
  EXPECT_TRUE(r.observations[3].unique);EXPECT_FALSE(r.observations[3].minimal);
  const auto missing=InspectCompositeKeys("1,\n2,　\n3,x",true,false,"1,2");
  ASSERT_TRUE(missing.error.empty());EXPECT_EQ(missing.observations[0].blank_rows,2);
  EXPECT_FALSE(missing.observations[0].unique);
  EXPECT_EQ(InspectCompositeKeys("a\tb\nx\ty",false,true,"1,1").error,"columns");
}
TEST(RekeyToolsTest, CompositeKeyAuditReturnsExactWholeRowsAndGroups) {
  using namespace rekey_tools;
  const auto r=AuditCompositeKey("ID,区分,備考\n001,a,first\n01,a,unique\n001,a,\"two\nlines\"\n001,,=1+1",true,true,"1,2");
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.blank_rows,1);EXPECT_EQ(r.duplicate_rows,2);
  EXPECT_EQ(r.duplicate_groups,1);EXPECT_TRUE(r.formula_like);
  const auto parsed=ParseTable(r.issues,'\t');ASSERT_TRUE(parsed.error.empty());ASSERT_EQ(parsed.rows.size(),4);
  EXPECT_EQ(parsed.rows[1],(TableRow{"2","キー重複","2","2","","001","a","first"}));
  EXPECT_EQ(parsed.rows[2][7],"two\nlines");EXPECT_EQ(parsed.rows[3][4],"2");
  EXPECT_EQ(ParseTable(r.all,'\t').rows.size(),5);
  EXPECT_EQ(AuditCompositeKey("a,b\nx,y",true,true,"1,1").error,"columns");
}

TEST(RekeyToolsTest, NavigationSearchUsesStableIds) {
  using namespace rekey_tools;
  std::vector<int> expected_ids;
  for(int id=0;id<63;++id)expected_ids.push_back(id);
  EXPECT_EQ(FindToolNavigation(3,"多段見出し flatten"),(std::vector<int>{62}));
  EXPECT_EQ(FindToolNavigation(-1,""),expected_ids);
  EXPECT_EQ(FindToolNavigation(2,"復元時刻の照合 restore point"),(std::vector<int>{49}));
  EXPECT_EQ(FindToolNavigation(0,"文書の用語統一 terminology"),(std::vector<int>{50}));
  EXPECT_EQ(FindToolNavigation(3,"表の列プロファイル column profile"),(std::vector<int>{51}));
  EXPECT_EQ(FindToolNavigation(2,"windows event xml"),(std::vector<int>{46}));
  EXPECT_EQ(FindToolNavigation(3,"schema mapping"),(std::vector<int>{47}));
  EXPECT_EQ(FindToolNavigation(3,"最新行抽出 latest"),(std::vector<int>{30}));
  EXPECT_EQ(FindToolNavigation(3,"path compare"),(std::vector<int>{29}));
  EXPECT_EQ(FindToolNavigation(3,"json records"),(std::vector<int>{28}));
  EXPECT_EQ(FindToolNavigation(3,"UNC path"),(std::vector<int>{27}));
  EXPECT_EQ(FindToolNavigation(3,"容量 capacity"),(std::vector<int>{27,60}));
  EXPECT_EQ(FindToolNavigation(2,"営業日 deadline"),(std::vector<int>{26}));
  EXPECT_EQ(FindToolNavigation(4,"アドレス伏字 redact"),(std::vector<int>{25}));
  EXPECT_EQ(FindToolNavigation(4,"CIDR SPLIT"),(std::vector<int>{17}));
  EXPECT_EQ(FindToolNavigation(3,"CSV　ピボット"),(std::vector<int>{18,23}));
  EXPECT_EQ(FindToolNavigation(4,"CSV"),(std::vector<int>{}));
  EXPECT_EQ(FindToolNavigation(-1,"台帳 照合"),(std::vector<int>{16,53}));
  EXPECT_EQ(FindToolNavigation(4,"dns 正引き 逆引き"),(std::vector<int>{53}));
  EXPECT_EQ(FindToolNavigation(4,"ipv4プール記録点検 dhcp"),(std::vector<int>{54}));
  EXPECT_EQ(FindToolNavigation(3,"検証対象抽出 inspection"),(std::vector<int>{55}));
  EXPECT_EQ(FindToolNavigation(3,"検証結果照合 outcomes"),(std::vector<int>{56}));
  EXPECT_EQ(FindToolNavigation(0,"文章の折り返し整形 reflow"),(std::vector<int>{57}));
  EXPECT_EQ(FindToolNavigation(3,"項目別ログ抽出 record fields"),(std::vector<int>{58}));
  EXPECT_EQ(FindToolNavigation(3,"ソフトウェア版点検 version inventory"),(std::vector<int>{59}));
  EXPECT_EQ(FindToolNavigation(3,"容量単位一括換算 capacity normalization"),(std::vector<int>{60}));
  EXPECT_EQ(FindToolNavigation(3,"台帳 照合"),(std::vector<int>{16}));
  EXPECT_TRUE(FindToolNavigation(99,"").empty());
}

TEST(RekeyToolsTest, CapacityNormalizationPreservesExactBytesAndOriginalData) {
  using namespace rekey_tools;
  const std::string source="ID,Capacity,Group,Note\n001,1.5TiB,A,ok\n002,\"1,234.5 GB\",A,ok\n003,1.1KiB,B,fraction\n004,0B,B,zero\n005,,B,missing\n006,123,A,no unit\n007,20Gb,B,bits\n008,1.2.3TB,A,invalid\n009,99999999999999999999B,,large\n010,1B,分類未記録,\"line\nline\"";
  CapacityNormalizeOptions o;o.csv=true;o.group=3;o.target_unit="GB";
  auto r=NormalizeCapacityTable(source,o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,10);EXPECT_EQ(r.converted,6);EXPECT_EQ(r.missing,1);
  EXPECT_EQ(r.unit_missing,1);EXPECT_EQ(r.invalid,2);EXPECT_EQ(r.fractional,1);EXPECT_EQ(r.groups,4);
  const auto rows=ParseTable(r.all,'\t');ASSERT_TRUE(rows.error.empty());ASSERT_EQ(rows.rows.size(),11);
  EXPECT_EQ(rows.rows[1],(TableRow{"2","換算","TiB","1649267441664","1649.267442","小数6桁丸め","","001","1.5TiB","A","ok"}));
  EXPECT_EQ(rows.rows[2][3],"1234500000000");EXPECT_EQ(rows.rows[2][4],"1234.5");
  EXPECT_EQ(rows.rows[3][3],"1126.4");EXPECT_EQ(rows.rows[3][6],"端数あり・計算値");
  EXPECT_EQ(rows.rows[4][3],"0");EXPECT_EQ(rows.rows[5][3],"");EXPECT_EQ(rows.rows[6][1],"単位未指定");
  EXPECT_EQ(rows.rows[9][3],"99999999999999999999");EXPECT_EQ(rows.rows[10].back(),"line\nline");
  const auto summary=ParseTable(r.summary,'\t');ASSERT_TRUE(summary.error.empty());ASSERT_EQ(summary.rows.size(),6);
  EXPECT_EQ(summary.rows[1][6],"100000002883767442790.4");
  EXPECT_EQ(summary.rows[2][0],"分類未記録");EXPECT_EQ(summary.rows[2][1],"");
  EXPECT_NE(r.summary.find("分類\t分類未記録"),std::string::npos);
  EXPECT_EQ(ParseTable(r.issues,'\t').rows.size(),6);
  o.default_unit="MiB";r=NormalizeCapacityTable(source,o);
  EXPECT_EQ(r.converted,7);EXPECT_EQ(r.defaulted,1);EXPECT_EQ(r.unit_missing,0);
  EXPECT_EQ(ParseTable(r.all,'\t').rows[6][3],"128974848");
  EXPECT_FALSE(ParseCapacityMagnitude("1,23").has_value());
  EXPECT_FALSE(ParseCapacityMagnitude("-1").has_value());
  EXPECT_FALSE(ParseCapacityMagnitude("1.0000001").has_value());
  EXPECT_FALSE(ParseCapacityValue("1gb","").bytes.has_value());
  EXPECT_EQ(GroupFormat(*ParseCapacityValue("1.1KiB","").bytes),"1126.4");
  EXPECT_EQ(GroupFormat(*ParseCapacityValue("0.000001TiB","").bytes),"1099511.627776");
  EXPECT_EQ(GroupFormat(CapacityDivide(*ParseCapacityValue("500B","").bytes,1000000000).first),"0.000001");
}

TEST(RekeyToolsTest, VersionInventoryKeepsOriginalRowsAndNumericComponents) {
  using namespace rekey_tools;
  const std::string raw="ID,Product,Version,Note\n001,A,7.6.10,leading zero\n002,A,7.6.8,old\n003,B,22.0.1,new\n004,B,22.0.0,exact\n005,A,,missing\n006,A,7.6.9beta,unsupported\n007,A,7.6.9.0,different length\n008,C,1.0,unlisted\n009,,1.0,blank product\n010,D,1.9,within ceiling\n011,D,2.1,above\n012,A,7.6.10,\"multi\nline\"";
  const std::string rules="A\t>=\t7.6.9\nB\t=\t22.0.0\nD\t<=\t2.0\nE\t=\t1.0";
  VersionInventoryOptions o;o.csv=true;
  auto r=AuditVersionInventory(raw,rules,o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,12);EXPECT_EQ(r.passed,4);EXPECT_EQ(r.older,1);
  EXPECT_EQ(r.newer,2);EXPECT_EQ(r.missing,1);EXPECT_EQ(r.invalid,1);EXPECT_EQ(r.precision,1);
  EXPECT_EQ(r.unlisted,1);EXPECT_EQ(r.blank_name,1);EXPECT_EQ(r.unobserved,1);
  const auto table=ParseTable(r.all,'\t');ASSERT_TRUE(table.error.empty());
  EXPECT_EQ(table.rows[1],(TableRow{"2","基準内","1",">=","7.6.9","001","A","7.6.10","leading zero"}));
  EXPECT_EQ(table.rows.back().back(),"multi\nline");
  EXPECT_EQ(ParseTable(r.issues,'\t').rows.size(),9);
  EXPECT_NE(r.summary.find("E\t4\t=\t1.0\t0\t0\t0\t0\t0\t0\t0\t実績記録なし"),std::string::npos);
  o.zero_pad=true;r=AuditVersionInventory(raw,rules,o);EXPECT_EQ(r.passed,5);EXPECT_EQ(r.precision,0);
  EXPECT_FALSE(AuditVersionInventory(raw,rules+"\nA\t>=\t8.0.0",o).error.empty());
  EXPECT_FALSE(AuditVersionInventory(raw,"A\t>=\t26H2",o).error.empty());
  EXPECT_FALSE(AuditVersionInventory("x,y,z\n1,A",rules,o).error.empty());
  EXPECT_FALSE(ParseInventoryVersion("1..2").has_value());EXPECT_FALSE(ParseInventoryVersion("1.2.3.4.5").has_value());
  EXPECT_EQ(CompareInventoryVersions(*ParseInventoryVersion("00000000000000000001.9"),*ParseInventoryVersion("1.10")),-1);
  EXPECT_EQ(CompareInventoryVersions(*ParseInventoryVersion("99999999999999999999.0"),*ParseInventoryVersion("10000000000000000000.0")),1);
}

TEST(RekeyToolsTest, RecordFieldsRetainMissingEmptyDuplicateAndRawLines) {
  using namespace rekey_tools;
  const std::string fields="ComputerName\nStatus\nTime";
  const std::string source=" ComputerName : 001\r\nStatus : 正常\r\nTime : 09:57:00\r\nOther : outside\r\nunknown line\r\n\r\nComputerName : 002\nStatus : \nStatus : failed\n\nComputerName : 003\nTime : ";
  RecordFieldsOptions o;o.strip_separator_space=true;
  auto r=ExtractRecordFields(source,fields,o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.records,3);EXPECT_EQ(r.fields,3);EXPECT_EQ(r.values,5);
  EXPECT_EQ(r.empty,1);EXPECT_EQ(r.missing,2);EXPECT_EQ(r.duplicate_fields,1);EXPECT_EQ(r.duplicate_lines,2);
  EXPECT_EQ(r.unknown,1);EXPECT_EQ(r.unparsed,1);EXPECT_EQ(r.separators,2);
  auto table=ParseTable(r.table,'\t');
  ASSERT_TRUE(table.error.empty());ASSERT_EQ(table.rows.size(),4);
  EXPECT_EQ(table.rows[1],(TableRow{"1","1","5","001","正常","09:57:00"}));
  EXPECT_EQ(table.rows[2],(TableRow{"2","7","9","002","",""}));
  EXPECT_EQ(table.rows[3],(TableRow{"3","11","12","003","",""}));
  EXPECT_NE(r.field_audit.find("Status\t重複・不採用\t2\t8,9"),std::string::npos);
  EXPECT_NE(r.field_audit.find("Time\t記録あり・空欄\t1\t12"),std::string::npos);
  EXPECT_NE(r.line_audit.find("unknown line"),std::string::npos);
  EXPECT_NE(r.line_audit.find("Status : failed"),std::string::npos);
  EXPECT_NE(r.line_audit.find("未指定項目"),std::string::npos);
  o.marker_mode=true;o.marker="----";o.delimiter=1;o.strip_separator_space=false;
  r=ExtractRecordFields("ID：001\n\nValue：a：b\n----\nID：002\nValue：=literal","ID\nValue",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.records,2);EXPECT_EQ(r.unparsed,1);EXPECT_TRUE(r.formula_like);
  table=ParseTable(r.table,'\t');EXPECT_EQ(table.rows[1][4],"a：b");EXPECT_EQ(table.rows[2][4],"=literal");
  EXPECT_FALSE(ExtractRecordFields("ID：001","ID\nID",o).error.empty());
  o.marker="";EXPECT_FALSE(ExtractRecordFields("ID：001","ID",o).error.empty());
  o={};EXPECT_FALSE(ExtractRecordFields("\n\n","ID",o).error.empty());
  EXPECT_FALSE(ExtractRecordFields(std::string("\xff",1),"ID",o).error.empty());
}
TEST(RekeyToolsTest, DocumentReflowNeverChangesNonBoundaryCharacters) {
  using namespace rekey_tools;
  DocumentReflowOptions o;o.min_line=8;
  const std::string raw="概要\r\nバックアップの実施結果について\r\n確認しました。\r\n\r\n■ 復元結果\r\n端末一覧の更新を実施したため\r\n後続の確認を行います。\r\n1. 項目\r\nhttps://example.invalid\r\n次の行";
  auto a=ReflowDocument(raw,o);
  EXPECT_TRUE(a.error.empty());EXPECT_EQ(a.joined,2);EXPECT_EQ(a.spaces_inserted,0);
  EXPECT_EQ(a.text,"概要\nバックアップの実施結果について確認しました。\n\n■ 復元結果\n端末一覧の更新を実施したため後続の確認を行います。\n1. 項目\nhttps://example.invalid\n次の行");
  EXPECT_NE(a.audit.find("2\t結合\t和文"),std::string::npos);
  o.mode=1;
  auto e=ReflowDocument("The backup result has\nbeen checked.\n\nDo not change a hyphen-\nated token\nhttps://example.invalid",o);
  EXPECT_EQ(e.joined,1);EXPECT_EQ(e.spaces_inserted,1);
  EXPECT_EQ(e.text,"The backup result has been checked.\n\nDo not change a hyphen-\nated token\nhttps://example.invalid");
  o.mode=2;o.boundaries="1,3-4";
  auto m=ReflowDocument("ABC001\r\n日本語\n既存空白 \n  確認\n済み\n",o);
  EXPECT_EQ(m.joined,3);EXPECT_EQ(m.text,"ABC001日本語\n既存空白   確認済み\n");
  o.mode=3;o.boundaries="1-2";auto q=ReflowDocument("A\nB \n C",o);
  EXPECT_EQ(q.text,"A B  C");EXPECT_EQ(q.spaces_inserted,1);
  o.boundaries="2";EXPECT_EQ(ReflowDocument("A\n\nB",o).error,"空行は結合不可");
  for(const auto* invalid:{"0","3","2-1","1,","1--2","x","1-9"," ","1,,2"}){
    o.boundaries=invalid;EXPECT_EQ(ReflowDocument("A\nB\nC",o).error,"指定行");
  }
  EXPECT_EQ(ReflowDocument(std::string("A\n")+char(0xff),o).error,"utf8");
}

TEST(RekeyToolsTest, InspectionAuditNeverAssumesUnrecordedOrDuplicateSuccess) {
  using namespace rekey_tools;
  InspectionAuditOptions o;o.group=2;
  auto r=AuditInspectionResults("ID\t班\n001\tA\n002\tA\n003\tA\n004\tB\n005\tB\n006\tB\n007\tB\n007\tA\n\tA",
      "ID\t結果\t備考\n001\t成功\tOK\n002\t失敗\tx\n003\t未実施\t延期\n004\tOK\t要確認\n006\t成功\ta\n006\t失敗\tb\n007\t成功\t重複予定\n1\t成功\t別ID\n\t成功\t空欄",o);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.planned,9);EXPECT_EQ(r.evidence_rows,9);
  EXPECT_EQ(r.counts,(std::array<size_t,7>{1,1,1,1,1,1,3}));
  EXPECT_EQ(r.unexpected,1);EXPECT_EQ(r.blank_evidence,1);EXPECT_EQ(r.ambiguous_evidence,3);
  EXPECT_NE(r.detail.find("6\t記録なし\t\t\t005\tB"),std::string::npos);
  EXPECT_NE(r.coverage.find("A\t分類あり\t5\t1\t1\t1\t0\t0\t0\t2"),std::string::npos);
  EXPECT_NE(r.evidence.find("予定外\t1\t成功"),std::string::npos);
  o.csv_evidence=true;
  auto c=AuditInspectionResults("ID\t班\n0001\tA\n1\tA","ID,結果,備考\n0001,成功,\"x\ny\"\n1,,=TEST",o);
  EXPECT_EQ(c.counts,(std::array<size_t,7>{1,0,0,1,0,0,0}));
  EXPECT_TRUE(c.formula_like);EXPECT_NE(c.evidence.find("\"x\ny\""),std::string::npos);
  EXPECT_EQ(AuditInspectionResults("ID\t班\n1\tA","ID,結果",o).counts[4],1);
  EXPECT_EQ(AuditInspectionResults("ID\t班\n1","ID,結果",o).error,"plan:rectangle");
}

TEST(RekeyToolsTest, InspectionSampleExcludesDuplicatesAndPreservesOrderWitness){
  using namespace rekey_tools;
  InspectionSampleOptions o;o.group=2;o.per_group=2;o.seed=71;
  auto a=SampleInspectionRows("ID\tGroup\tValue\n001\tA\ta\n002\tA\tb\n003\tB\tc\n003\tA\td\n\tB\tblank\n004\tB\tfile\n005\t\tunknown",o);
  ASSERT_TRUE(a.error.empty());
  EXPECT_EQ(a.rows,7);EXPECT_EQ(a.eligible,3);EXPECT_EQ(a.picked,3);
  EXPECT_EQ(a.shortfall,1);EXPECT_EQ(a.duplicates,2);EXPECT_EQ(a.blank_key,1);EXPECT_EQ(a.blank_group,1);
  EXPECT_NE(a.coverage.find("A\t3\t1\t2\t2\t2\t0"),std::string::npos);
  EXPECT_NE(a.coverage.find("B\t3\t2\t1\t2\t1\t1"),std::string::npos);
  auto b=SampleInspectionRows("ID\tGroup\tValue\n004\tB\tfile\n003\tA\td\n002\tA\tb\n005\t\tunknown\n\tB\tblank\n001\tA\ta\n003\tB\tc",o);
  ASSERT_TRUE(b.error.empty());EXPECT_EQ(a.coverage,b.coverage);
  auto ids=[](const InspectionSampleResult& r){
    std::set<std::string> result;auto t=ParseTable(r.selected,'\t');
    for(size_t i=1;i<t.rows.size();++i)result.insert(t.rows[i][2]);return result;
  };
  EXPECT_EQ(ids(a),ids(b));EXPECT_EQ(ids(a),(std::set<std::string>{"001","002","004"}));
  o.csv=true;o.group=0;o.per_group=3;
  const auto c=SampleInspectionRows("ID,Group,Note\n0001,A,\"multi\nline\"\n001,A,=TEST\n1,A,x",o);
  ASSERT_TRUE(c.error.empty());EXPECT_EQ(c.picked,3);EXPECT_TRUE(c.formula_like);
  auto ct=ParseTable(c.selected,'\t');ASSERT_TRUE(ct.error.empty());
  for(size_t i=1;i<ct.rows.size();++i)if(ct.rows[i][2]=="0001")EXPECT_EQ(ct.rows[i][4],"multi\nline");
  o.key=2;o.group=2;EXPECT_EQ(SampleInspectionRows("ID,Group\n1,A",o).error,"columns");
}
TEST(RekeyToolsTest, SelectedRestoreRelativeNamesOnly){
  using namespace rekey_tools;
  const auto a=R"(\\demo-src\sample\RestoreSet\部門\001.xlsx
\\demo-src\sample\RestoreSet\部門\002.xlsx
\\demo-src\sample\RestoreSetOld\部門\001.xlsx)";
  const auto b=R"(\\demo-dst\review\TestCopy\部門\001.xlsx
\\demo-dst\review\TestCopy\部門\003.xlsx)";
  const auto ba=R"(\\demo-src\sample\RestoreSet)";
  const auto bb=R"(\\demo-dst\review\TestCopy)";
  auto r=CompareRelativePaths(a,ba,b,bb,false,false);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched,1);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.b_only,1);
  EXPECT_EQ(r.excluded[0],1);EXPECT_EQ(r.duplicate_keys,0);
  const auto t=ParseTable(r.text,'\t');ASSERT_TRUE(t.error.empty());ASSERT_EQ(t.rows.size(),5);
  EXPECT_EQ(t.rows[1][0],"名称一致");EXPECT_EQ(t.rows[1][1],R"(部門\001.xlsx)");
  EXPECT_EQ(t.rows[1][1],t.rows[1][2]);EXPECT_NE(t.rows[1][7],t.rows[1][8]);
  EXPECT_EQ(t.rows[4][0],"A除外");EXPECT_EQ(t.rows[4][9],"基準外");
  r=CompareRelativePaths(std::string(a)+"\n"+R"(\\demo-src\sample\RestoreSet\部門\001.xlsx)",ba,b,bb,false,false);
  EXPECT_EQ(r.matched,0);EXPECT_EQ(r.duplicate_keys,1);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.b_only,1);
  EXPECT_EQ(CompareRelativePaths(a,ba,"",bb,false,false).error,"inputB");
  EXPECT_EQ(CompareRelativePaths(a,ba,"",bb,false,true).a_only,2);
}

TEST(RekeyToolsTest, RelativeSampleSizeAndReportedHashComparison){
  using namespace rekey_tools;
  const std::string hash(64,'a'),other(64,'b'),upper(64,'A');
  const std::string a="C:\\A\\zero\t0\t"+hash+"\nC:\\A\\large\t18446744073709551615\t"+hash+
      "\nC:\\A\\unknown\t\t\nC:\\A\\invalid\t18446744073709551616\txyz"+
      "\nC:\\A\\dup\t5\t"+hash+"\nC:\\A\\dup\t5\t"+hash+
      "\nC:\\A\\only\t1\t"+other+"\nC:\\A\\extra\t1\t"+hash+"\textra";
  const std::string b="D:\\B\\zero\t00\t"+upper+"\nD:\\B\\large\t18446744073709551614\t"+hash+
      "\nD:\\B\\unknown\t1\t"+other+"\nD:\\B\\invalid\t2\t"+hash+
      "\nD:\\B\\dup\t5\t"+hash;
  const auto r=CompareRelativePaths(a,R"(C:\A)",b,R"(D:\B)",false,false,true);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.matched,4);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.duplicate_keys,1);EXPECT_EQ(r.excluded[0],1);
  EXPECT_EQ(r.size_status,(std::array<size_t,4>{1,1,1,1}));
  EXPECT_EQ(r.hash_status,(std::array<size_t,4>{2,0,1,1}));
  const auto table=ParseTable(r.text,'\t');ASSERT_TRUE(table.error.empty());
  ASSERT_EQ(table.rows[0].size(),16);EXPECT_EQ(table.rows[1][10],"0");
  EXPECT_EQ(table.rows[1][11],"00");EXPECT_EQ(table.rows[1][12],"一致");
  EXPECT_EQ(table.rows[1][15],"一致");
  EXPECT_EQ(table.rows[2][10],"18446744073709551615");
  EXPECT_EQ(table.rows[2][12],"不一致");EXPECT_EQ(table.rows[2][15],"一致");
  EXPECT_TRUE(table.rows[2][9].find("矛盾")!=std::string::npos);
  EXPECT_EQ(table.rows[3][12],"未確認");EXPECT_EQ(table.rows[3][15],"未確認");
  EXPECT_EQ(table.rows[4][12],"不正");EXPECT_EQ(table.rows[4][15],"不正");
  EXPECT_EQ(table.rows[5][12],"対象外");EXPECT_EQ(table.rows[5][15],"対象外");
  EXPECT_FALSE(CompareRelativePaths(a,R"(C:\A)",b,R"(D:\B)",false,false).error.empty());
  EXPECT_EQ(FindToolNavigation(3,"sha256 compare"),(std::vector<int>{29}));
}

TEST(RekeyToolsTest, JsonTableKeepsExactNumberLexemesAndNullTypes){
  using namespace rekey_tools;
  const auto r=JsonRecordsToTsv(R"([{"id":900719925474099312345,"n":1.20e+50,"name":"001","obj":{"a":true}},{"id":"0002","n":null,"name":""},{"name":"\uD83D\uDE00","n":"null"}])",true);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,3);EXPECT_EQ(r.columns,4);
  EXPECT_EQ(r.nulls,1);EXPECT_EQ(r.missing,3);
  const auto table=ParseTable(r.text,'\t');
  ASSERT_TRUE(table.error.empty());ASSERT_EQ(table.rows.size(),4);
  EXPECT_EQ(table.rows[1][1],"900719925474099312345");
  EXPECT_EQ(table.rows[1][2],"number");EXPECT_EQ(table.rows[1][3],"1.20e+50");
  EXPECT_EQ(table.rows[1][5],"001");EXPECT_EQ(table.rows[1][7],R"({"a":true})");
  EXPECT_EQ(table.rows[2][4],"null");EXPECT_EQ(table.rows[2][6],"string");
  EXPECT_EQ(table.rows[2][8],"missing");EXPECT_EQ(table.rows[3][1],"");
  EXPECT_EQ(table.rows[3][5],"😀");EXPECT_EQ(table.rows[3][4],"string");
  for(const auto* bad:{R"({"x":1,"\u0078":2})",R"({"x":01})",R"({"x":"\uD800"})",R"({"x":"\u0000"})",R"([{"x":1},])"})
    EXPECT_FALSE(JsonRecordsToTsv(bad,true).error.empty());
}

TEST(RekeyToolsTest, PathCapacityCountsExactKnownBytesAndExcludesDuplicates){
  using namespace rekey_tools;
  const std::string input=
      "C:\\Data\\A\\one.zip\t18446744073709551615\n"
      "C:\\Data\\A\\two.zip\t18446744073709551615\n"
      "C:\\Data\\root\t0\n"
      "C:\\Data\\A\\missing\n"
      "C:\\Data\\A\\invalid\t-1\n"
      "C:\\Data\\Dup\\same\t5\n"
      "c:\\data\\dup\\SAME\t6\n"
      "C:\\Database\\out\t10\n"
      "C:\\Data\\folder\\\t10\n"
      "C:\\Data\t3\n"
      "C:\\Data\\A\\extra\t1\t2";
  const auto r=InventoryPathCapacity(input,R"(C:\Data)",1,true,true);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.unique,5);EXPECT_EQ(r.known,3);EXPECT_EQ(r.missing,1);
  EXPECT_EQ(r.invalid_size,1);EXPECT_EQ(r.duplicate_rows,2);EXPECT_EQ(r.excluded,4);
  EXPECT_EQ(r.groups,3);EXPECT_EQ(r.total_bytes,"36893488147419103230");
  EXPECT_TRUE(r.formula_like);
  const auto summary=ParseTable(r.summary,'\t');
  const auto detail=ParseTable(r.detail,'\t');
  ASSERT_TRUE(summary.error.empty());ASSERT_TRUE(detail.error.empty());
  ASSERT_EQ(summary.rows.size(),5);ASSERT_EQ(detail.rows.size(),12);
  EXPECT_EQ(summary.rows[1],(TableRow{".","","1","1","0","0","0"}));
  EXPECT_EQ(summary.rows[3],(TableRow{"a","zip","2","2","0","0","36893488147419103230"}));
  EXPECT_EQ(detail.rows[3][1],"容量確認");EXPECT_EQ(detail.rows[4][1],"容量未入力");
  EXPECT_EQ(detail.rows[5][1],"容量不正");
  EXPECT_EQ(detail.rows[6][1],"相対パス重複（全行除外）");
  EXPECT_EQ(detail.rows[7][1],"相対パス重複（全行除外）");
  EXPECT_EQ(detail.rows[9][1],"末尾区切り付き（集計対象外）");
  EXPECT_EQ(detail.rows[11][6],"C:\\Data\\A\\extra\t1\t2");
  const auto top=InventoryPathCapacity(input,R"(C:\Data)",0,false,true);
  ASSERT_TRUE(top.error.empty());EXPECT_EQ(top.groups,1);
  EXPECT_EQ(top.total_bytes,r.total_bytes);
  EXPECT_EQ(InventoryPathCapacity(input,"",1,true,true).error,"base");
  EXPECT_EQ(InventoryPathCapacity(input,R"(C:\Data)",9,true,true).error,"depth");
  EXPECT_EQ(InventoryPathCapacity("C:\\Data\\A\t1\t\x01",R"(C:\Data)",1,true,true).error,"text");
}

TEST(RekeyToolsTest, WindowsPathInventoryRetainsSourceAndReportsLexicalMatch){
  using namespace rekey_tools;
  const auto result=InventoryWindowsPaths(R"(C:\Data\0001.csv
"c:/data/0001.csv"
C:\Data\folder.ext\
C:\Database\x
C:\Data\..\secret.txt
\\host\share\file.txt
C:relative
C:\Data\a:b
C:\Data\a\\b
C:\Data\NUL.txt
\\?\C:\Data\0001.csv
=SUM(A1))",R"(C:\Data)",true);
  EXPECT_TRUE(result.error.empty());
  EXPECT_EQ(result.valid,6);EXPECT_EQ(result.invalid,6);
  EXPECT_EQ(result.duplicate,1);EXPECT_EQ(result.below_base,3);
  EXPECT_EQ(result.outside_base,3);EXPECT_TRUE(result.formula_like);
  const auto t=ParseTable(result.text,'\t');
  ASSERT_TRUE(t.error.empty());ASSERT_EQ(t.rows.size(),13);
  EXPECT_EQ(t.rows[1][5],"0001.csv");EXPECT_EQ(t.rows[1][6],"csv");
  EXPECT_EQ(t.rows[2][9],"1");EXPECT_EQ(t.rows[2][10],R"("c:/data/0001.csv")");
  EXPECT_EQ(t.rows[3][8],R"(folder.ext\)");EXPECT_EQ(t.rows[3][6],"");
  EXPECT_EQ(t.rows[4][7],"基準外");EXPECT_EQ(t.rows[5][8],"");
  EXPECT_EQ(t.rows[6][3],R"(\\host\share\)");
  EXPECT_EQ(t.rows[11][2],"拡張ドライブ");
  EXPECT_EQ(InventoryWindowsPaths(R"(C:\A)",R"(C:relative)",false).error,"base");
  EXPECT_EQ(InventoryWindowsPaths("C:\\A\tB","",false).error,"text");
  EXPECT_FALSE(ParseWindowsPath(R"(\\.\C:)").error.empty());
  EXPECT_FALSE(ParseWindowsPath(R"(\\?\C:/Data)").error.empty());
  EXPECT_EQ(ParseWindowsPath(R"(\\?\UNC\server\share\file.txt)").kind,"拡張UNC");
}

TEST(RekeyToolsTest, MergeLogTimelineRespectsExplicitZonesAndUntimedLines) {
  using namespace rekey_tools;
  const auto r=MergeLogTimeline("2026-12-25 09:00:01 INFO 起動\n時刻なし",
      "2026-12-25T00:00:00Z WARN 開始",1,0);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.timed[0],1);EXPECT_EQ(r.timed[1],1);
  EXPECT_EQ(r.unknown[0],1);EXPECT_LT(r.text.find("B\t1"),r.text.find("A\t1"));
  EXPECT_NE(r.text.find("1000\t情報"),std::string::npos);
  EXPECT_TRUE(r.text.ends_with("時刻なし"));
  EXPECT_EQ(MergeLogTimeline("2026-12-25 09:00:01 INFO 起動","",0,0).timed[0],0);
  EXPECT_EQ(FindToolNavigation(2,"timeline merge"),(std::vector<int>{21}));
}
TEST(RekeyToolsTest, LogClassifyRetainsExplicitSeverityAndOriginalLineNumbers) {
  using namespace rekey_tools;
  const auto r=ClassifyLog("2026-12-24 22:00:00 [ERROR] 接続失敗\nINFO: errorとは別\n2026-12-24T22:01:00+09:00 ERROR 接続失敗\n  at trace\n警告: =1+1\nERROR_CODE ignored");
  EXPECT_EQ(r.counts[1],2);EXPECT_EQ(r.counts[2],1);EXPECT_EQ(r.counts[3],1);
  EXPECT_EQ(r.counts[6],2);EXPECT_EQ(r.unique,5);
  EXPECT_NE(r.groups.find("エラー\t2\t1\t3\t2026-12-24 22:00:00\t2026-12-24T22:01:00+09:00\t接続失敗"),std::string::npos);
  EXPECT_NE(r.details.find("警告\t\t'=1+1"),std::string::npos);
  const auto filtered=ClassifyLog("ERROR fail\nINFO fine\nERROR fail",1);
  EXPECT_EQ(filtered.counts[3],1);EXPECT_EQ(filtered.unique,1);
  EXPECT_EQ(filtered.details.find("fine"),std::string::npos);
  EXPECT_EQ(ParseLogRow("[ERROR]x",1).level,kLogUnknown);
  EXPECT_EQ(ParseLogRow("2026-02-30 22:00:00 ERROR bad",1).level,kLogUnknown);
  EXPECT_EQ(ClassifyLog(std::string("ERROR x\0",8)).error,"control");
  EXPECT_EQ(FindToolNavigation(2,"log severity"),(std::vector<int>{20}));
}
TEST(RekeyToolsTest, IntervalBatchTracksElapsedAndUnionSeparately) {
  using namespace rekey_tools;
  auto r=IntervalBatch("unixms:1000\tunixms:3000\tA\nunixms:2000\tunixms:4000\tB\nunixms:9000\tunixms:1000",0);
  EXPECT_EQ(r.valid,2);EXPECT_EQ(r.invalid,1);
  EXPECT_EQ(r.total_ms,"4000");EXPECT_EQ(r.union_ms,"3000");
  EXPECT_NE(r.text.find("2000\t0:00:02\tA"),std::string::npos);
  r=IntervalBatch("2026/12/24 23:59:59.5\t2026-12-25 00:00:00+09:00",1);
  EXPECT_EQ(r.total_ms,"500");EXPECT_EQ(r.union_ms,"500");
  EXPECT_EQ(IntervalBatch("2026-12-24 00:00:00\t2026-12-25 00:00:00",0).invalid,1);
  EXPECT_EQ(IntervalBatch("unixms:1\tunixms:0",0).invalid,1);
}
TEST(RekeyToolsTest, LedgerConditionalRequiredPreservesOriginalRows) {
  using namespace rekey_tools;
  LedgerAuditOptions o;o.conditional_required_tsv="2\t完了\t3,4\n2\t完了\t3\n4\t対象\t3";
  auto r=AuditLedger("ID\t状態\t日付\t担当\n001\t完了\t\t対象\n002\t保留\t\t\n003\t完了\t2026-12-25\t",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.conditional_rows,2);EXPECT_EQ(r.conditional_cells,4);
  EXPECT_EQ(r.conditional_missing,2);EXPECT_EQ(r.conditional_issue_rows,2);EXPECT_EQ(r.issue_rows,2);EXPECT_EQ(r.ok_rows,1);
  EXPECT_NE(r.issues.find("条件付き必須空欄:第3列"),std::string::npos);EXPECT_NE(r.issues.find("001\t完了\t\t対象"),std::string::npos);
  o.conditional_required_tsv="2\t完了\t2";EXPECT_EQ(AuditLedger("A\tB\n001\t完了",o).error,"conditional");
}

TEST(RekeyToolsTest, LedgerCrossColumnRelationsAreExplicitAndAuditable) {
  using namespace rekey_tools;
  LedgerAuditOptions o;
  o.row_relations_tsv="2\t日付以前\t3\t6\t完了\n4\t文字一致\t5";
  const auto r=AuditLedger("ID\t開始\t終了\t予定ID\t実ID\t状態\n001\t2026-12-25\t2026/12/26\t0008\t8\t完了\n002\t2026-12-26\t2026-12-25\t1\t1\t完了\n003\t2026-12-26\t\t001\t001\t保留\n004\t2026-12-25\t2026-12-25\t1\t1\t完了",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.relations_checked,7);EXPECT_EQ(r.relations_passed,5);
  EXPECT_EQ(r.relations_failed,2);EXPECT_EQ(r.relations_unknown,0);EXPECT_EQ(r.relations_skipped,1);EXPECT_EQ(r.issue_rows,2);
  EXPECT_NE(r.issues.find("列間条件不一致:第4列 文字一致 第5列"),std::string::npos);
  EXPECT_NE(r.issues.find("0008\t8"),std::string::npos);
  o.row_relations_tsv="1\t数値以下\t2";
  auto n=AuditLedger("予定\t実績\n-5.1\t-5.10\n9007199254740993\t9007199254740992\n\t\n0.0000001\t1",o);
  EXPECT_EQ(n.relations_passed,1);EXPECT_EQ(n.relations_failed,1);EXPECT_EQ(n.relations_unknown,2);
  o.row_relations_tsv="1\t日付以前\t2\t3\t完了";
  n=AuditLedger("開始\t終了\t状態\n2026-12-25\t2026-12-26\t\n2026-2-30\t2026-3-01\t完了",o);
  EXPECT_EQ(n.relations_unknown,2);EXPECT_EQ(n.issue_rows,2);
  o.row_relations_tsv="1\t日付以前\t1";EXPECT_EQ(AuditLedger("A\tB\n1\t2",o).error,"relations");
}

TEST(RekeyToolsTest, LedgerAuditPreservesRowsAndFlagsEveryDuplicate) {
  using namespace rekey_tools;
  LedgerAuditOptions o;o.required_columns="1,3";
  o.unique_columns="1,2";o.format_rules="3:ipv4,4:date,5:digits";
  const std::string input="ID\t部署\tIP\t日付\t管理番号\n"
      "001\tA\t192.0.2.1\t2024/2/29\t0008\n"
      "001\tA\t192.0.2.256\t2026/2/29\t0008\n"
      "1\tA\t192.0.2.1\t2026/12/25\t0001\n"
      "\tA\t　\t\t=1+1";
  const auto r=AuditLedger(input,o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.input_rows,4);EXPECT_EQ(r.issue_rows,3);
  EXPECT_EQ(r.ok_rows,1);EXPECT_EQ(r.missing_cells,2);EXPECT_EQ(r.missing_key_rows,1);
  EXPECT_EQ(r.duplicate_keys,1);EXPECT_EQ(r.duplicate_rows,2);
  EXPECT_EQ(r.invalid_cells,3);EXPECT_EQ(r.blank_type_cells,2);EXPECT_TRUE(r.formula_like);
  EXPECT_NE(r.issues.find("キー重複(2行)"),std::string::npos);
  EXPECT_NE(r.issues.find("形式不正:第3列(ipv4)"),std::string::npos);
  EXPECT_NE(r.passed.find("1\tA\t192.0.2.1"),std::string::npos);
  EXPECT_EQ(AuditLedger("A\tB\nx",o).error,"rectangle");
  o.format_rules="3:ipv4,3:date";
  EXPECT_EQ(AuditLedger(input,o).error,"rules");
  o.format_rules.clear();o.required_columns.clear();o.unique_columns.clear();
  EXPECT_EQ(AuditLedger(input,o).error,"no_checks");
  EXPECT_TRUE(LedgerFormatValid("aabbccddeeff","mac"));
  EXPECT_FALSE(LedgerFormatValid("fe80::1%adapter","ipv6"));
  EXPECT_FALSE(LedgerFormatValid("2026-12-25T10:00:00","datetime"));
  EXPECT_TRUE(LedgerFormatValid("2026-12-25T10:00:00+09:00","datetime"));
  EXPECT_EQ(FindToolNavigation(3,"台帳検査 validation"),(std::vector<int>{32}));
}
TEST(RekeyToolsTest, LedgerAuditMatchesExplicitAddressAliasesAndAllowedValues) {
  using namespace rekey_tools;
  LedgerAuditOptions o;o.unique_columns="1,2";o.format_rules="2:mac";
  o.canonical_address_keys=true;o.allowed_values_tsv="3\t情シス\n3\t総務";
  const std::string input="ID\tMAC\t部署\n"
      "001\taa:bb:cc:dd:ee:ff\t情シス\n001\tAABB.CCDD.EEFF\t営業\n"
      "1\tAABBCCDDEEFF\t総務\n001\tbad\t\n001\tbad\t総務";
  const auto r=AuditLedger(input,o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.duplicate_keys,1);EXPECT_EQ(r.duplicate_rows,2);
  EXPECT_EQ(r.invalid_key_rows,2);EXPECT_EQ(r.invalid_cells,2);
  EXPECT_EQ(r.disallowed_cells,1);EXPECT_EQ(r.blank_allowed_cells,1);
  EXPECT_EQ(r.ok_rows,1);EXPECT_NE(r.passed.find("1\tAABBCCDDEEFF"),std::string::npos);
  EXPECT_NE(r.issues.find("001\tAABB.CCDD.EEFF\t営業"),std::string::npos);
  o.unique_columns="2";o.format_rules="2:ipv6";
  const auto v=AuditLedger("ID\tIP\t部署\n001\t::ffff:192.0.2.1\t情シス\n002\t0:0:0:0:0:ffff:c000:201\t総務",o);
  EXPECT_EQ(v.duplicate_rows,2);
  o.canonical_address_keys=false;
  EXPECT_EQ(AuditLedger("ID\tIP\t部署\n001\t::ffff:192.0.2.1\t情シス\n002\t0:0:0:0:0:ffff:c000:201\t総務",o).duplicate_rows,0);
  o.allowed_values_tsv="4\ta";EXPECT_EQ(AuditLedger(input,o).error,"allowed");
}
TEST(RekeyToolsTest, FormalReportClausesKeepNativeLexicalSurface) {
  using namespace rekey_tools;
  InlinePhraseCollector a("かくにんするばあ");
  OfferClauseContinuations("かくにんするばあ","確認するばあ","かくにんする","確認する",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"確認する場合、"}));
  InlinePhraseCollector b("おくったけっかをふ");
  OfferClauseContinuations("おくったけっかをふ","送ったけっかをふ","おくっ","送っ",false,false,true,true,false,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"送った結果を踏まえ、"}));
  InlinePhraseCollector c("かくにんしないかのうせ");
  OfferPredicateContinuations("かくにんしないかのうせ","確認しないかのうせ","かくにんし","確認し",false,true,&c);
  EXPECT_EQ(c.values(),(std::vector<std::string>{"確認しない可能性があります。","確認しない可能性がありますか。"}));
  InlinePhraseCollector d("たかいよて");
  OfferClauseContinuations("たかいよて","高いよて","たかい","高い",false,true,false,false,false,&d);
  EXPECT_TRUE(d.values().empty());
  InlinePhraseCollector e("おくったけっ");
  OfferClauseContinuations("おくったけっ","送ったけっ","おくっ","別",false,false,true,true,false,&e);
  EXPECT_TRUE(e.values().empty());
}
TEST(RekeyToolsTest, PortRangesCompareOnlySameExplicitProtocol) {
  using namespace rekey_tools;
  auto r=AuditPortRanges("用途\tProto\tPort\n001\tTCP\t80-90\n002\ttcp\t85-95\n003\tUDP\t85\n004\tTCP\t85\n005\tANY\t80\n006\tTCP\t0",PortRangeOptions{});
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.valid,4);EXPECT_EQ(r.invalid,2);EXPECT_EQ(r.pair_count,3);
  EXPECT_EQ(r.overlapping_rows,3);EXPECT_EQ(r.tcp_ports,16);EXPECT_EQ(r.udp_ports,1);
  EXPECT_NE(r.pairs.find("2\t3\tTCP\t80-90\t85-95\t85-90\t一部重複"),std::string::npos);
  EXPECT_NE(r.audit.find("005\tANY\t80"),std::string::npos);
  EXPECT_FALSE(ParsePortRange("0"));EXPECT_FALSE(ParsePortRange("80,443"));EXPECT_FALSE(ParsePortRange("1024-1"));
  EXPECT_EQ(FindToolNavigation(4,"port range"),(std::vector<int>{44}));
}

TEST(RekeyToolsTest, NominalAttributionAndConnectivePrediction) {
  using namespace rekey_tools;
  InlinePhraseCollector a("せっていにかんす");
  OfferNounReportConnectors("せっていにかんす","設定にかんす","せってい","設定",true,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"設定に関する"}));
  InlinePhraseCollector b("しょうがいにきいんし");
  OfferNounReportConnectors("しょうがいにきいんし","障害にきいんし","しょうがい","障害",true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"障害に起因して、"}));
  InlinePhraseCollector c("しょうがいにきいんし");
  OfferNounReportConnectors("しょうがいにきいんし","障害にきいんし","しょうがい","障害",false,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, MultiHeaderPreservesDataAndRequiresExplicitAmbiguityResolution) {
  using namespace rekey_tools;
  MultiHeaderOptions o;o.header_rows=3;o.fill_horizontal=true;
  auto r=FlattenMultiHeader("A\t\tB\t\nA1\t\t\tB2\nX\tY\tZ\tQ\n001\t002\t003\t004",o);
  ASSERT_TRUE(r.ready);EXPECT_EQ(r.filled,3);
  auto table=ParseTable(r.text,'\t');ASSERT_EQ(table.rows.size(),2);
  EXPECT_EQ(table.rows[0],(TableRow{"A / A1 / X","A / A1 / Y","B / Z","B / B2 / Q"}));
  EXPECT_EQ(table.rows[1],(TableRow{"001","002","003","004"}));
  o={};
  const std::string amb="A\tA\t\tA [列1]\n\t\t\t\n001\t\t-3\t  ";
  r=FlattenMultiHeader(amb,o);EXPECT_FALSE(r.ready);EXPECT_TRUE(r.text.empty());
  EXPECT_EQ(r.blank,1);EXPECT_EQ(r.duplicate,2);EXPECT_FALSE(r.audit.empty());
  o.qualify_ambiguous=true;r=FlattenMultiHeader(amb,o);ASSERT_TRUE(r.ready);EXPECT_EQ(r.qualified,3);
  EXPECT_TRUE(r.formula_like);table=ParseTable(r.text,'\t');ASSERT_EQ(table.rows.size(),2);
  EXPECT_EQ(table.rows[0],(TableRow{"A [列1](2)","A [列2]","[列3]","A [列1]"}));
  EXPECT_EQ(table.rows[1],(TableRow{"001","","-3","  "}));
  o={};o.csv=true;
  r=FlattenMultiHeader("端末,容量\nID,GB\n001,\"1.5\n2.5\"",o);
  ASSERT_TRUE(r.ready);table=ParseTable(r.text,'\t');ASSERT_EQ(table.rows.size(),2);
  EXPECT_EQ(table.rows[1],(TableRow{"001","1.5\n2.5"}));
  EXPECT_FALSE(FlattenMultiHeader("A,B\nX,Y\n001",o).ready);
}
TEST(RekeyToolsTest, UnicodeAuditKeepsOriginalAndProtectedScalars) {
  using namespace rekey_tools;
  const std::string s="ＡＢ\u00a0C\u200b  \r\n👩\u200d💻\u202e";
  auto r=AuditUnicodeText(s);
  EXPECT_EQ(r.text,s);EXPECT_EQ(r.findings,8);EXPECT_EQ(r.protected_count,2);
  EXPECT_NE(r.audit.find("U+200B"),std::string::npos);
  EXPECT_NE(r.audit.find("U+202E"),std::string::npos);
  UnicodeAuditOptions o{true,true,true,true};
  r=AuditUnicodeText(s,o);
  EXPECT_EQ(r.text,"AB C\r\n👩\u200d💻\u202e");EXPECT_EQ(r.changed,6);
  EXPECT_EQ(r.lines,2);
  EXPECT_EQ(AuditUnicodeText(std::string("\xff",1)).error,"UTF-8形式");
  EXPECT_EQ(AuditUnicodeText("００１\t0",o).text,"001\t0");
}

TEST(RekeyToolsTest, OperationalPrerequisiteAndExceptionPrediction) {
  using namespace rekey_tools;
  InlinePhraseCollector a("うごくばあいにかぎ");
  OfferClauseContinuations("うごくばあいにかぎ","動くばあいにかぎ","うごく","動く",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"動く場合に限り、"}));
  InlinePhraseCollector b("うごかないばあいをのぞ");
  OfferPredicateContinuations("うごかないばあいをのぞ","動かないばあいをのぞ","うごか","動か",false,true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"動かない場合を除き、","動かない場合を除いて、"}));
  InlinePhraseCollector c("うごくことをぜんていとし");
  OfferClauseContinuations("うごくことをぜんていとし","動くことをぜんていとし","うごく","動く",false,false,false,false,false,&c);
  EXPECT_TRUE(c.values().empty());
  InlinePhraseCollector d("うごくばあいにかぎり");
  OfferClauseContinuations("うごくばあいにかぎり","動くばあいにかぎり","うごく","動く",true,false,false,false,false,&d);
  EXPECT_TRUE(d.values().empty());
}

TEST(RekeyToolsTest, QualifiedConclusionKeepsOriginalPolarity) {
  using namespace rekey_tools;
  InlinePhraseCollector a("うごくとはかぎりませ");
  OfferClauseContinuations("うごくとはかぎりませ","動くとはかぎりませ","うごく","動く",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"動くとは限りません。"}));
  InlinePhraseCollector b("うごかないとだんていできませ");
  OfferPredicateContinuations("うごかないとだんていできませ","動かないとだんていできませ","うごか","動か",false,true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"動かないと断定できません。"}));
  InlinePhraseCollector c("よんでいるとすいそくされま");
  OfferTeContinuations("よんでいるとすいそくされま","読んでいるとすいそくされま","よん","読ん",true,true,&c);
  EXPECT_EQ(c.values(),(std::vector<std::string>{"読んでいると推測されます。","読んでいると推測されました。"}));
  InlinePhraseCollector d("うごくとは");
  OfferClauseContinuations("うごくとは","動くとは","うごく","動く",true,false,false,false,false,&d);
  EXPECT_TRUE(d.values().empty());
}

TEST(RekeyToolsTest, WitnessedTemporalSequenceAndState) {
  using namespace rekey_tools;
  InlinePhraseCollector a("さいきどうするちょくぜ");
  OfferClauseContinuations("さいきどうするちょくぜ","再起動するちょくぜ","さいきどうする","再起動する",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"再起動する直前"}));
  InlinePhraseCollector b("よんだよくえいぎょ");
  OfferClauseContinuations("よんだよくえいぎょ","読んだよくえいぎょ","よん","読ん",false,false,true,true,false,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"読んだ翌営業日"}));
  InlinePhraseCollector c("よんでいるちょくぜ");
  OfferTeContinuations("よんでいるちょくぜ","読んでいるちょくぜ","よん","読ん",true,true,&c);
  EXPECT_TRUE(c.values().empty());
  InlinePhraseCollector d("よんでいないままのじょうた");
  OfferTeContinuations("よんでいないままのじょうた","読んでいないままのじょうた","よん","読ん",true,true,&d);
  EXPECT_EQ(d.values(),(std::vector<std::string>{"読んでいないままの状態"}));
}

TEST(RekeyToolsTest, IndirectQuestionActionKeepsUncertainty) {
  using namespace rekey_tools;
  InlinePhraseCollector a("つながるかどうかをかくにんし");
  OfferClauseContinuations("つながるかどうかをかくにんし","繋がるかどうかをかくにんし","つながる","繋がる",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"繋がるかどうかを確認します。","繋がるかどうかを確認しました。","繋がるかどうかを確認してください。"}));
  InlinePhraseCollector b("よんでいないかどうかをちょうさしま");
  OfferTeContinuations("よんでいないかどうかをちょうさしま","読んでいないかどうかをちょうさしま","よん","読ん",true,true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"読んでいないかどうかを調査します。","読んでいないかどうかを調査しました。"}));
  InlinePhraseCollector c("つながるかどうか");
  OfferClauseContinuations("つながるかどうか","繋がるかどうか","つながる","繋がる",true,false,false,false,false,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, WitnessedAspectFormalAndTemporalContinuations) {
  using namespace rekey_tools;
  InlinePhraseCollector a("とどいていることをかくにんし");
  OfferTeContinuations("とどいていることをかくにんし","届いていることをかくにんし","とどい","届い",true,true,&a,IStemVoicing::kUnvoiced);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"届いていることを確認します。","届いていることを確認しました。","届いていることを確認してください。"}));
  InlinePhraseCollector b("よんでいないあい");
  OfferTeContinuations("よんでいないあい","読んでいないあい","よん","読ん",true,true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"読んでいない間"}));
  InlinePhraseCollector c("よんていないあい");
  OfferTeContinuations("よんていないあい","読んていないあい","よん","読ん",true,true,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, NegativeAdjectiveAndTransitionFormalContinuations) {
  using namespace rekey_tools;
  InlinePhraseCollector a("たかくないかのうせ");
  OfferAdjectiveKuContinuations("たかくないかのうせ","高くないかのうせ","たかく","高く",true,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"高くない可能性があります。","高くない可能性がありますか。"}));
  InlinePhraseCollector b("たかくなったことをかくにんし");
  OfferAdjectiveKuContinuations("たかくなったことをかくにんし","高くなったことをかくにんし","たかく","高く",true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"高くなったことを確認します。","高くなったことを確認しました。","高くなったことを確認してください。"}));
  InlinePhraseCollector c("たかくな");
  OfferAdjectiveKuContinuations("たかくな","高くな","たかく","高く",true,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, WitnessedReportActionCompletion) {
  using namespace rekey_tools;
  InlinePhraseCollector a("とどくことをかくにんし");
  OfferClauseContinuations("とどくことをかくにんし","届くことをかくにんし","とどく","届く",true,false,false,false,false,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"届くことを確認します。","届くことを確認しました。","届くことを確認してください。"}));
  InlinePhraseCollector b("とどかないことをきょうゆうしま");
  OfferPredicateContinuations("とどかないことをきょうゆうしま","届かないことをきょうゆうしま","とどか","届か",false,true,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"届かないことを共有します。","届かないことを共有しました。"}));
  InlinePhraseCollector c("とどくことをかくにんし");
  OfferClauseContinuations("とどくことをかくにんし","届くことをかくにんし","とどく","届く",false,false,false,false,false,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, ExactNumericToleranceRetainsOriginalRows) {
  using namespace rekey_tools;
  NumericAuditOptions o;o.tolerance="0.000001";
  auto r=AuditNumericDifference("ID\tA\tB\n001\t999999999999999999.999999\t1000000000000000000\n002\t1\t0.999998\n003\t\t0\n004\t1e3\t1000\n005\t-0.0\t0",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,5);EXPECT_EQ(r.equal,1);EXPECT_EQ(r.within,1);
  EXPECT_EQ(r.below,1);EXPECT_EQ(r.above,0);EXPECT_EQ(r.invalid,1);EXPECT_EQ(r.missing,1);
  EXPECT_NE(r.full.find("許容範囲内\t0.000001\t0.000001\t数値\t数値\t001"),std::string::npos);
  EXPECT_NE(r.exceptions.find("減少超過\t-0.000002\t0.000002"),std::string::npos);
  EXPECT_EQ(r.exceptions.find("001"),std::string::npos);
  EXPECT_EQ(r.exceptions.find("005"),std::string::npos);
  o.tolerance="-1";EXPECT_EQ(AuditNumericDifference("ID\tA\tB",o).error,"tolerance");
  EXPECT_EQ(FindToolNavigation(3,"numeric tolerance"),(std::vector<int>{43}));
  EXPECT_EQ(FindToolNavigation(3,"measurement tolerance"),(std::vector<int>{43}));
}

TEST(RekeyToolsTest, PastedTextDiffPreservesOrderAndTerminalNewline) {
  using namespace rekey_tools;
  auto r=ComparePastedText("A\nB\nB\nC","A\nB\nD\nC\n");
  EXPECT_EQ(r.equal,2);EXPECT_EQ(r.removed,2);EXPECT_EQ(r.added,2);
  EXPECT_NE(r.changes.find("削除\t3\tB\tあり"),std::string::npos);
  EXPECT_NE(r.changes.find("削除\t4\tC\tなし"),std::string::npos);
  EXPECT_NE(r.changes.find("追加\t\t\t\t4\tC\tあり"),std::string::npos);
  TextDiffOptions o;o.ignore_edge_space=true;
  r=ComparePastedText("  A\r\nB\n","A\nB\n",o);
  EXPECT_EQ(r.equal,1);EXPECT_EQ(r.space_only,1);EXPECT_EQ(r.added,0);EXPECT_EQ(r.removed,0);
  EXPECT_NE(r.changes.find("前後空白差\t1\t  A\tあり\t1\tA"),std::string::npos);
  EXPECT_EQ(ComparePastedText("","\n").added,1);
  r=ComparePastedText("確認🙂済み\n","確認🙂未確認\n");
  EXPECT_EQ(r.span_pairs,1);EXPECT_EQ(r.span_unpaired,0);
  EXPECT_NE(r.changed_spans.find("1対1の変化範囲\t1\t4\t2\t済み\tあり\t1\t4\t3\t未確認"),std::string::npos);
  r=ComparePastedText("A","A\n");
  EXPECT_NE(r.changed_spans.find("行末改行差\t1\t2\t0"),std::string::npos);
  r=ComparePastedText("A\nB\n","X\nY\n");
  EXPECT_EQ(r.span_pairs,0);EXPECT_EQ(r.span_unpaired,4);

  EXPECT_EQ(FindToolNavigation(0,"diff text line"),(std::vector<int>{42}));
}

TEST(RekeyToolsTest, SelectTextDiffUsesWholeBlocksAndKeepsOriginalSpelling) {
  using namespace rekey_tools;
  const std::string a="開始\r\n旧1\r\n共通\r\n旧2\r\n終了";
  const std::string b="開始\n新1\n共通\n新2\n終了\n";
  const auto diff=ComparePastedText(a,b);
  ASSERT_TRUE(diff.error.empty());ASSERT_EQ(diff.blocks.size(),2);
  EXPECT_NE(diff.block_list.find("変更番号"),std::string::npos);
  EXPECT_EQ(diff.blocks[0].a_begin,1);EXPECT_EQ(diff.blocks[0].a_end,2);
  EXPECT_EQ(diff.blocks[0].b_begin,1);EXPECT_EQ(diff.blocks[0].b_end,2);
  auto first=SelectTextDiff(a,b,"1");
  EXPECT_TRUE(first.error.empty());EXPECT_EQ(first.selected,1);EXPECT_EQ(first.kept,1);
  EXPECT_EQ(first.text,"開始\n新1\n共通\n旧2\n終了");
  EXPECT_EQ(SelectTextDiff(a,b,"2").text,"開始\n旧1\n共通\n新2\n終了\n");
  EXPECT_EQ(SelectTextDiff(a,b,"1-2").text,b);
  EXPECT_EQ(SelectTextDiff(a,b,"全て").text,b);
  EXPECT_EQ(SelectTextDiff(a,b,"なし").text,"開始\n旧1\n共通\n旧2\n終了");
  for(std::string_view invalid:{"0","3","x","2-1","1,","1--2","1,,2","全て,1"}){
    auto r=SelectTextDiff(a,b,invalid);EXPECT_FALSE(r.error.empty());EXPECT_TRUE(r.text.empty());
  }
  TextDiffOptions o;o.ignore_edge_space=true;
  auto edge=ComparePastedText("  A\nB\n","A\nC\n",o);
  ASSERT_EQ(edge.blocks.size(),2);EXPECT_TRUE(edge.blocks[0].edge_only);
  EXPECT_EQ(SelectTextDiff("  A\nB\n","A\nC\n","2",o).text,"  A\nC\n");
  EXPECT_EQ(SelectTextDiff("  A\nB\n","A\nC\n","1",o).text,"A\nB\n");
  EXPECT_EQ(SelectTextDiff("A\nB\n","A\n","all").text,"A\n");
  EXPECT_EQ(SelectTextDiff("","新規🙂","all").text,"新規🙂");
  EXPECT_EQ(SelectTextDiff("原文","", "all").text,"");
  EXPECT_EQ(SelectTextDiff("重複\n重複\nA","重複\nA","none").text,"重複\n重複\nA");
  EXPECT_FALSE(SelectTextDiff(std::string("\xff",1),"A","all").error.empty());
}
TEST(RekeyToolsTest, RecentNavigationAndFullWidthSearch) {
  using namespace rekey_tools;
  EXPECT_EQ(NavigationFold("ＣＩＤＲ　ＳＰＬＩＴ １２３"),"cidr split 123");
  EXPECT_EQ(FindToolNavigation(4,"ＣＩＤＲ　ＳＰＬＩＴ"),(std::vector<int>{17}));
  EXPECT_EQ(FindToolNavigation(-1,"ＤＮＳ 正逆引き"),FindToolNavigation(-1,"dns 正逆引き"));
  std::vector<int> recent={17,0,17,-1,500};
  EXPECT_EQ(NormalizeRecentTools(recent),(std::vector<int>{17,0}));
  EXPECT_FALSE(RememberRecentTool(-1,&recent));EXPECT_TRUE(RememberRecentTool(0,&recent));
  EXPECT_EQ(recent,(std::vector<int>{0,17}));
  for(int i=1;i<=10;++i)EXPECT_TRUE(RememberRecentTool(i,&recent));
  EXPECT_EQ(recent,(std::vector<int>{10,9,8,7,6,5,4,3}));
  EXPECT_EQ(FindRecentToolNavigation(recent,"ＣＩＤＲ"),(std::vector<int>{10}));
  EXPECT_EQ(recent.size(),8);
}

TEST(RekeyToolsTest, TextDiffUnicodeAlignmentKeepsOriginalSelectableBlocks) {
  using namespace rekey_tools;
  const std::string a="ＩＤ００１　確認\u00a0済み\u200b\n旧\n👩\u200d💻\n";
  const std::string b="ID001 確認 済み\n新\n👩\u200d💻\n";
  TextDiffOptions o;
  auto r=ComparePastedText(a,b,o);
  EXPECT_EQ(r.unicode_only,0);EXPECT_EQ(r.removed,2);EXPECT_EQ(r.added,2);
  o.ignore_ascii_width=o.ignore_space_width=o.ignore_zero_width=true;
  r=ComparePastedText(a,b,o);
  EXPECT_EQ(r.unicode_only,1);EXPECT_EQ(r.equal,1);EXPECT_EQ(r.removed,1);EXPECT_EQ(r.added,1);
  ASSERT_EQ(r.blocks.size(),2);EXPECT_TRUE(r.blocks[0].unicode_only);
  EXPECT_NE(r.changes.find("ＩＤ００１　確認\u00a0済み\u200b"),std::string::npos);
  EXPECT_NE(r.changed_spans.find("文字表記差"),std::string::npos);
  EXPECT_EQ(SelectTextDiff(a,b,"2",o).text,"ＩＤ００１　確認\u00a0済み\u200b\n新\n👩\u200d💻\n");
  EXPECT_EQ(SelectTextDiff(a,b,"none",o).text,a);EXPECT_EQ(SelectTextDiff(a,b,"all",o).text,b);
  for(std::string_view guarded:{"A\u200d\n","A\ufe0f\n","A\u202e\n"}){
    r=ComparePastedText(guarded,"A\n",o);
    EXPECT_EQ(r.unicode_only,0);EXPECT_EQ(r.removed,1);EXPECT_EQ(r.added,1);
  }
  r=ComparePastedText("Ａ","A\n",o);EXPECT_EQ(r.removed,1);EXPECT_EQ(r.added,1);
}

TEST(RekeyToolsTest, SelectedColumnMaskingPreservesOtherCellsAndRejectsAmbiguity) {
  using namespace rekey_tools;
  ColumnMaskOptions o;o.columns="1,2";o.mode=ColumnMaskMode::kPseudonym;
  auto r=MaskTableColumns("PC\tUser\tID\na\ta\t001\na\tb\t002\n\t\t003",o);
  EXPECT_EQ(r.text,"PC\tUser\tID\n<REKEY_COLUMN_1_1>\t<REKEY_COLUMN_2_1>\t001\n<REKEY_COLUMN_1_1>\t<REKEY_COLUMN_2_2>\t002\n\t\t003");
  EXPECT_EQ(r.changed,4);EXPECT_EQ(r.blank,2);EXPECT_EQ(r.unique,3);
  o.mode=ColumnMaskMode::kRemove;
  EXPECT_EQ(MaskTableColumns("A\tB\tC\nx\ty\t001\nx\ty\t",o).text,"C\n001\n\"\"");
  o.columns="1,2,3";EXPECT_EQ(MaskTableColumns("A\tB\tC\nx\ty\tz",o).error,"all_columns");
  o.mode=ColumnMaskMode::kMask;o.columns="1";
  EXPECT_EQ(MaskTableColumns("A\tB\nx\t<REKEY_COLUMN_1_1>",o).error,"reserved");
  EXPECT_EQ(FindToolNavigation(3,"column pseudonym"),(std::vector<int>{41}));
}

TEST(RekeyToolsTest, CadenceEventKindFilterRetainsExcludedAndSkippedRows) {
  using namespace rekey_tools;
  CadenceOptions o;o.start="2026-12-25 00:00:00";o.end="2026-12-25 02:00:00";o.event_column=2;o.event_value="開始";
  const auto r=AuditCadence("時刻\t種類\t結果\n2026-12-25 00:00:00\t開始\t記録\n2026-12-25 00:00:00\t完了\t正常\n2026-12-25 01:00:00\tスキップ\t中止\nbad\t完了\t不明",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.single,1);EXPECT_EQ(r.missing,2);EXPECT_EQ(r.multiple,0);EXPECT_EQ(r.observed,4);EXPECT_EQ(r.included,1);EXPECT_EQ(r.excluded,3);EXPECT_EQ(r.invalid,0);
  EXPECT_NE(r.audit.find("指定種類以外・対象外"),std::string::npos);EXPECT_NE(r.audit.find("スキップ\t中止"),std::string::npos);EXPECT_NE(r.schedule_rows.find("対象種類値"),std::string::npos);
  o.event_value="スキップ";const auto skipped=AuditCadence("時刻\t種類\n2026-12-25 01:00:00\tスキップ",o);
  EXPECT_EQ(skipped.single,1);EXPECT_NE(skipped.audit.find("単一記録"),std::string::npos);EXPECT_EQ(skipped.audit.find("正常完了"),std::string::npos);
}

TEST(RekeyToolsTest, CadenceUsesExplicitIntervalsAndNoSuccessInference) {
  using namespace rekey_tools;
  CadenceOptions o;o.start="2026-12-25 00:00:00";o.end="2026-12-25 04:00:00";
  auto r=AuditCadence("時刻\t注記\n2026-12-25 00:01:00\t001\n2026-12-25 03:00:00\t002\n2026-12-25 03:01:00\t003\nbad\t004\n2026-12-25 07:00:00\t005",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.expected,5);EXPECT_EQ(r.single,1);EXPECT_EQ(r.multiple,1);EXPECT_EQ(r.missing,3);EXPECT_EQ(r.longest_missing,2);EXPECT_EQ(r.invalid,1);EXPECT_EQ(r.outside,1);
  EXPECT_NE(r.schedule_rows.find("複数記録・要確認"),std::string::npos);EXPECT_NE(r.audit.find("004"),std::string::npos);
  o.tolerance=30;EXPECT_EQ(AuditCadence("時刻",o).error,"interval");
  EXPECT_EQ(FindToolNavigation(2,"snapshot cadence"),(std::vector<int>{40}));
}

TEST(RekeyToolsTest, UpdateRecordMatrixDoesNotInferInstallation) {
  using namespace rekey_tools;
  UpdateMatrixOptions o;
  auto r=CheckUpdateMatrix("001\n002","KB1\nkb2","PC\tKB\t状態\n001\tkb1\tInstalled\n001\tKB1\tFailed\n001\tKB2\t\n003\tKB1\tInstalled\n002\tKB?\tx",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.pairs,4);EXPECT_EQ(r.conflict,1);EXPECT_EQ(r.blank,1);EXPECT_EQ(r.missing,2);EXPECT_EQ(r.outside,1);EXPECT_EQ(r.invalid,1);
  EXPECT_EQ(r.matrix,"端末\tKB1\tKB2\n001\t複数異なる状態 (2)\t状態空欄\n002\t記録なし\t記録なし");
  EXPECT_EQ(CheckUpdateMatrix("001\n001","KB1","PC\tKB\t状態",o).error,"duplicate_device");
  EXPECT_EQ(CheckUpdateMatrix("001","KB1\nkb1","PC\tKB\t状態",o).error,"duplicate_kb");
  o.complete_values="Installed";o.action_values="Failed";
  auto classified=CheckUpdateMatrix("001\n002\n003","KB1\nKB2",
      "PC\tKB\t状態\n001\tKB1\tInstalled\n001\tKB2\tInstalled\n002\tKB1\tFailed\n002\tKB2\tInstalled\n002\tKB2\tInstalled\n003\tKB1\tinstalled",o);
  ASSERT_TRUE(classified.error.empty());
  EXPECT_NE(classified.device_summary.find("001\t2\t0\t2\t0\t0\t0\t0\t0\t全KBが指定完了状態（観測）"),std::string::npos);
  EXPECT_NE(classified.device_summary.find("002\t2\t0\t0\t1\t0\t0\t1\t0\t指定要対応状態あり・未確認あり"),std::string::npos);
  EXPECT_NE(classified.device_summary.find("003\t2\t1\t0\t0\t1\t0\t0\t0\t未確認あり"),std::string::npos);
  EXPECT_EQ(classified.review_pairs,4);
  EXPECT_NE(classified.review.find("002\tKB1\t指定要対応状態\t1\tFailed\t4"),std::string::npos);
  EXPECT_NE(classified.review.find("002\tKB2\t複数同一状態\t2\tInstalled\t5,6"),std::string::npos);
  EXPECT_NE(classified.review.find("003\tKB2\t記録なし\t0\t\t"),std::string::npos) << "source-less row is not an uninstalled result";
  o.action_values="Installed";EXPECT_EQ(CheckUpdateMatrix("001","KB1","PC\tKB\t状態",o).error,"status_overlap");
  EXPECT_EQ(FindToolNavigation(3,"WSUS KB"),(std::vector<int>{39}));
}

TEST(RekeyToolsTest, RowExplodePreservesOriginalAndCountsRepeatedValues) {
  using namespace rekey_tools;
  RowExplodeOptions o;const auto r=ExplodeRows("ID\t値\n001\tA,B,A\n002\t,C,",o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.input_rows,2);EXPECT_EQ(r.output_rows,6);EXPECT_EQ(r.blank_items,2);EXPECT_EQ(r.unique_values,4);
  EXPECT_NE(r.table.find("2\t3\tA\t値あり\t001\tA,B,A"),std::string::npos);
  EXPECT_NE(r.summary.find("A\t2\t1"),std::string::npos);
  o.newlines=true;const auto lines=ExplodeRows("ID\t値\n01\t\"A\r\nB\rC\n\"",o);
  EXPECT_TRUE(lines.error.empty());EXPECT_EQ(lines.output_rows,4);EXPECT_EQ(lines.blank_items,1);
  o.newlines=false;o.delimiter="";EXPECT_EQ(ExplodeRows("ID\t値\n01\tA",o).error,"separator");
  EXPECT_EQ(FindToolNavigation(3,"複数値の行展開 explode"),(std::vector<int>{38}));
}

TEST(RekeyToolsTest, IPInventoryAuditsCanonicalRepeatedObservations) {
  using namespace rekey_tools;
  auto r=network_match::ClassifyInventory("192.0.2.0/24\tA\n2001:db8::/32\tV6",
      "ID\tIP\n001\t192.0.2.80\n1\t192.0.2.80\n002\t2001:0DB8::1\n002\t2001:db8::1",2,false,true,1);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.distinct_ips,2);EXPECT_EQ(r.duplicate_ip_groups,2);EXPECT_EQ(r.duplicate_ip_rows,4);EXPECT_EQ(r.multiple_key_groups,1);
  EXPECT_NE(r.summary.find("192.0.2.0/24\tA\t2\t0\t1\t1\t0"),std::string::npos);
  EXPECT_NE(r.duplicate_ips.find("複数キーの記録"),std::string::npos);
  EXPECT_NE(r.duplicate_ips.find("同一キーの複数記録"),std::string::npos);
}

TEST(RekeyToolsTest, IPInventoryGroupsExactDeviceKeysAndDistinctAddresses) {
  using namespace rekey_tools;
  const auto r=network_match::ClassifyInventory("192.0.2.0/24\tA\n2001:db8::/32\tV6",
      "ID\tIP\n001\t192.0.2.1\n001\t192.0.2.1\n001\t2001:0DB8::1\n001\t2001:db8::1\n001\tbad\n001\t\n1\t192.0.2.1\n002\tbad\n\t192.0.2.2",2,false,true,1);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.known_device_keys,3);EXPECT_EQ(r.multi_address_keys,1);EXPECT_EQ(r.no_valid_address_keys,1);EXPECT_EQ(r.keyless_rows,1);
  EXPECT_NE(r.device_ips.find("001\t6\t2\t1\t1\t1\t1\t"),std::string::npos);
  EXPECT_NE(r.device_ips.find("1\t1\t1\t1\t0\t0\t0\t"),std::string::npos);
  EXPECT_NE(r.device_ips.find("002\t1\t0\t0\t0\t0\t1\t"),std::string::npos);
  EXPECT_TRUE(network_match::ClassifyInventory("192.0.2.0/24","ID\tIP\n001\t192.0.2.1",2).device_ips.empty());
}

TEST(RekeyToolsTest, IPInventoryKeepsRowsAndTiedPrefixes) {
  using namespace rekey_tools;
  const auto r=network_match::ClassifyInventory("192.0.2.0/24\tA\n192.0.2.0/26\tB\n192.0.2.0/26\tC\n2001:db8::/32\tD",
      "ID\tIP\n001\t192.0.2.7\n002\t192.0.2.70\n003\t2001:db8::1\n004\t\n005\tbad\n006\t203.0.113.1",2);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.rows,6);EXPECT_EQ(r.unique,2);EXPECT_EQ(r.ambiguous,1);EXPECT_EQ(r.blank,1);EXPECT_EQ(r.invalid,1);EXPECT_EQ(r.outside,1);
  EXPECT_NE(r.table.find("最長同率・要確認"),std::string::npos);
  EXPECT_NE(r.table.find("001\t192.0.2.7"),std::string::npos);
  EXPECT_NE(r.summary.find("192.0.2.0/26\tB\t0\t1"),std::string::npos);
  EXPECT_EQ(network_match::ClassifyInventory("192.0.2.1/24","IP\n192.0.2.1",1).error,"host_bits");
  EXPECT_EQ(FindToolNavigation(4,"ip台帳分類 inventory"),(std::vector<int>{37}));
}

TEST(RekeyToolsTest, LatestRowsCutoffClassifiesOnlyUnambiguousSelectedRows) {
  using namespace rekey_tools;
  LatestRowsOptions o;o.cutoff="2026/12/20";
  auto r=SelectLatestRows("ID\t日付\n001\t2026/12/01\n001\t2026/12/25\n002\t2026/12/19\n003\t2026/12/20\n004\tbad\n004\t2026/12/21\n005\t2026/12/20\n005\t2026/12/20\n\t2026/12/01",o);
  ASSERT_TRUE(r.error.empty()&&r.cutoff_error.empty());
  EXPECT_EQ(r.cutoff_before,1);EXPECT_EQ(r.cutoff_equal,1);EXPECT_EQ(r.cutoff_after,1);
  EXPECT_EQ(r.cutoff_held_rows,4);EXPECT_EQ(r.cutoff_missing_key_rows,1);
  EXPECT_EQ(r.cutoff_audit.find("001\t2026/12/01"),std::string::npos);
  EXPECT_NE(r.cutoff_audit.find("基準値超過"),std::string::npos);
  o.cutoff="bad";r=SelectLatestRows("ID\t日付\n001\t2026/12/25",o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.selected,1);EXPECT_EQ(r.cutoff_error,"cutoff");EXPECT_TRUE(r.cutoff_audit.empty());
  o.mode=2;o.cutoff="000000000000000001.0";r=SelectLatestRows("ID\t値\n001\t1.0000\n1\t0.999999999999999999",o);
  EXPECT_EQ(r.cutoff_equal,1);EXPECT_EQ(r.cutoff_before,1);
}

TEST(RekeyToolsTest, LatestRowsReconstructPastObservedRowsWithoutFutureLeakage) {
  using namespace rekey_tools;
  LatestRowsOptions o;o.cutoff="2026/12/20";
  const auto r=SelectLatestRows("ID\t日付\t状態\n001\t2026/12/01\t未\n001\t2026/12/25\t済\n1\t2026/12/20\t済\n002\t2026/12/21\t未\n003\tbad\t不明\n003\t2026/12/19\t済\n004\t2026/12/20\tA\n004\t2026/12/20\tB",o);
  ASSERT_TRUE(r.error.empty()&&r.asof_error.empty()&&r.asof_audit_error.empty());
  EXPECT_EQ(r.asof_selected,2);EXPECT_EQ(r.asof_no_prior_groups,1);EXPECT_EQ(r.asof_invalid_groups,1);EXPECT_EQ(r.asof_tied_groups,1);
  EXPECT_EQ(r.asof_future_rows,2);EXPECT_EQ(r.asof_held_rows,4);
  EXPECT_NE(r.asof_text.find("001\t2026/12/01\t未"),std::string::npos);
  EXPECT_EQ(r.asof_text.find("2026/12/25"),std::string::npos);
  EXPECT_NE(r.text.find("001\t2026/12/25\t済"),std::string::npos);
  EXPECT_NE(r.asof_audit.find("基準値より後"),std::string::npos);
  EXPECT_NE(r.asof_audit.find("基準値以前の最大値が同順位"),std::string::npos);
}

TEST(RekeyToolsTest, LatestRowsCompareTwoObservationCutoffs) {
  using namespace rekey_tools;
  LatestRowsOptions o;o.asof_from="2026/12/10";o.cutoff="2026/12/20";
  const auto r=SelectLatestRows("ID\t日付\t状態\n001\t2026/12/01\t未\n001\t2026/12/20\t済\n001\t2026/12/25\t未来\n1\t2026/12/01\t済\n002\t2026/12/15\t済\n003\tbad\t不明\n003\t2026/12/19\t済",o);
  ASSERT_TRUE(r.error.empty()&&r.asof_compare_error.empty());
  EXPECT_EQ(r.asof_compare_changed,1);EXPECT_EQ(r.asof_compare_same_row,1);EXPECT_EQ(r.asof_compare_unobserved,1);EXPECT_EQ(r.asof_compare_held,1);EXPECT_EQ(r.asof_compare_change_cells,1);
  EXPECT_NE(r.asof_compare_changes.find("未\t済"),std::string::npos);
  EXPECT_EQ(r.asof_compare_changes.find("未来"),std::string::npos);
  o.asof_from="2026/12/21";EXPECT_EQ(SelectLatestRows("ID\t日付\n001\t2026/12/19",o).asof_compare_error,"order");
}

TEST(RekeyToolsTest, StorageTrendKeepsChronologyAndForecastConditional) {
  using namespace rekey_tools;
  const auto r=AnalyzeStorageTrend("ID\t時刻\t使用\t上限\n001\tunix:172800\t11TB\t20TB\n001\tunix:0\t10TB\t20TB\n002\tunix:0\t1TiB\t1TiB\n003\tunix:0\t0B\t1TB\n003\tunix:0\t1GB\t1TB",{});
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,5);EXPECT_EQ(r.groups,3);EXPECT_EQ(r.intervals,1);EXPECT_EQ(r.forecasts,1);EXPECT_EQ(r.reached,1);EXPECT_EQ(r.held,1);EXPECT_EQ(r.tied,1);
  const auto summary=ParseTable(r.summary,'\t');ASSERT_EQ(summary.rows.size(),4);
  EXPECT_EQ(summary.rows[1][0],"001");EXPECT_EQ(summary.rows[1][3],"2");EXPECT_EQ(summary.rows[1][8],"1000");EXPECT_EQ(summary.rows[1][9],"2");EXPECT_EQ(summary.rows[1][10],"500");EXPECT_EQ(summary.rows[1][12],"18");
  EXPECT_EQ(summary.rows[2][12],"0");EXPECT_TRUE(summary.rows[3][12].empty());
  const auto audit=ParseTable(r.audit,'\t');ASSERT_EQ(audit.rows.size(),6);EXPECT_EQ(audit.rows[1][2],"3");EXPECT_EQ(audit.rows[2][7],"001");
  EXPECT_EQ(FindToolNavigation(2,"保存先容量推移 storage runway"),(std::vector<int>{52}));
  StorageTrendOptions o;o.limit=0;EXPECT_EQ(AnalyzeStorageTrend("ID\t時刻\t使用\nA\tunix:0\t1TB",o).forecasts,0);
}
TEST(RekeyToolsTest, StorageTrendConditionalHorizonShowsDistinctRates) {
  using namespace rekey_tools;
  StorageTrendOptions o;o.horizon_days=30;
  auto r=AnalyzeStorageTrend("ID\ttime\tused\tlimit\n001\tunix:691200\t12.3TB\t14TB\n001\tunix:0\t800GB\t14TB\n001\tunix:518400\t12.2TB\t14TB",o);
  ASSERT_TRUE(r.error.empty());auto rows=ParseTable(r.scenario_report,'\t').rows;
  ASSERT_EQ(rows.size(),3);EXPECT_EQ(rows[1][7],"50");EXPECT_EQ(rows[1][9],"13800");EXPECT_EQ(rows[1][10],"200");
  EXPECT_EQ(rows[2][7],"1437.5");EXPECT_EQ(rows[2][9],"55425");EXPECT_EQ(rows[2][11],"41425");
}
TEST(RekeyToolsTest, StorageTrendBaselineIsFirstSuppliedObservationNotLatestInterval) {
  using namespace rekey_tools;
  const auto r=AnalyzeStorageTrend("ID\t時刻\t使用\t上限\n001\t2026-12-18T09:00:00+09:00\t12.3TB\t14TB\n001\t2026-12-10T09:00:00+09:00\t800GB\t14TB\n001\t2026-12-16T09:00:00+09:00\t12.2TB\t14TB\n002\tunix:0\t0B\t1TB\n002\tunix:86400\t1GB\t1TB\n003\tunix:0\t1TB\t2TB\n003\tunix:0\t2TB\t2TB",{});
  ASSERT_TRUE(r.error.empty());const auto summary=ParseTable(r.summary,'\t');const auto report=ParseTable(r.baseline_report,'\t');
  ASSERT_EQ(summary.rows.size(),4);ASSERT_EQ(report.rows.size(),4);
  EXPECT_EQ(summary.rows[1][8],"100");EXPECT_EQ(summary.rows[1][10],"50");EXPECT_EQ(summary.rows[1][11],"1437.5");EXPECT_EQ(summary.rows[1][12],"34");
  EXPECT_EQ(report.rows[1][3],"3");EXPECT_EQ(report.rows[1][4],"2026-12-10T09:00:00+09:00");EXPECT_EQ(report.rows[1][5],"800");EXPECT_EQ(report.rows[1][9],"11500");EXPECT_EQ(report.rows[1][10],"11.5");EXPECT_EQ(report.rows[1][12],"8");
  EXPECT_EQ(report.rows[2][9],"1");EXPECT_TRUE(report.rows[2][13].empty());EXPECT_TRUE(report.rows[3][9].empty());
  EXPECT_EQ(ParseTable(r.audit,'\t').rows.size(),8);
}
TEST(RekeyToolsTest, BackupDestinationGrowthSeparateFromCompression) {
  using namespace rekey_tools;
  BackupBatchOptions o;o.source=o.stored=o.transferred=o.files=o.elapsed=0;o.storage_before=2;o.storage_after=3;
  const auto r=MeasureBackupTable("ID\t前回\t今回\n001\t750GB\t12.25TB\n002\t2TiB\t1TiB\n003\t0B\t1TB\n004\t\t1TB",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.growth_rows,3);EXPECT_EQ(r.growth_ratio_rows,2);EXPECT_EQ(r.growth_zero_basis,1);EXPECT_EQ(r.missing_rows,1);
  EXPECT_NE(r.table.find("保存先増減(TB)"),std::string::npos);EXPECT_NE(r.table.find("11.5"),std::string::npos);
  o.storage_after=0;EXPECT_EQ(MeasureBackupTable("ID\t前回\n001\t1TB",o).error,"columns");
}

TEST(RekeyToolsTest, BackupBatchUsesExplicitSeparateMeasurements) {
  using namespace rekey_tools;
  BackupBatchOptions o;
  auto r=MeasureBackupTable("ID\t元\t保存\t転送\t件数\t時間\n001\t10TB\t4TB\t\t100000\t4:00:00\n002\t\t\t0.2TB\t2500\t1:00:00\n003\t0B\t1B\t0B\t0\t0:00:00",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.rows,3);EXPECT_EQ(r.capacity_rows,2);EXPECT_EQ(r.ratio_rows,1);EXPECT_EQ(r.transfer_rows,1);EXPECT_EQ(r.file_rows,2);EXPECT_EQ(r.missing_rows,2);EXPECT_EQ(r.zero_basis_rows,1);EXPECT_EQ(r.zero_duration_rows,1);
  EXPECT_NE(r.table.find("\t40\t60\t"),std::string::npos);EXPECT_NE(r.table.find("001"),std::string::npos);
  EXPECT_NE(r.table.find("経過0秒・速度なし"),std::string::npos);
  EXPECT_EQ(FindToolNavigation(2,"バックアップ計測一覧 throughput"),(std::vector<int>{36}));
}
TEST(RekeyToolsTest, ScheduleAuditUniqueCandidatesOnly) {
  using namespace rekey_tools;
  ScheduleAuditOptions o;
  auto r=AuditSchedule("ID\t時刻\n001\tunix:0\n002\tunix:0\n003\tunix:0\n004\tunix:0\n004\tunix:60",
                       "ID\t時刻\n001\tunix:20\n003\t不明\n004\tunix:30\n005\tunix:0",o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.matched,1);EXPECT_EQ(r.late,1);EXPECT_EQ(r.plan_unmatched,1);
  EXPECT_EQ(r.plan_held,3);EXPECT_EQ(r.actual_held,1);EXPECT_EQ(r.actual_invalid,1);EXPECT_EQ(r.actual_unmatched,1);
  EXPECT_NE(r.plan.find("20000"),std::string::npos);EXPECT_NE(r.plan.find("001"),std::string::npos);
  EXPECT_NE(r.actual.find("005"),std::string::npos);
  EXPECT_EQ(FindToolNavigation(2,"予定実績照合 schedule audit"),(std::vector<int>{35}));
  o.early_minutes=0;o.late_minutes=0;
  r=AuditSchedule("ID\t時刻\n001\t2026-12-25T10:00:00.000000001+09:00",
                  "ID\t時刻\n001\t2026-12-25T01:00:00.000000001Z",o);
  EXPECT_EQ(r.on_time,1);
  r=AuditSchedule("ID\t時刻\n001\tunix:0","ID\t時刻",o);
  EXPECT_EQ(r.plan_unmatched,1);EXPECT_EQ(r.actual_rows,0);
}
TEST(RekeyToolsTest, EventPairPreservesRowsAndWithholdsAmbiguity) {
  using namespace rekey_tools;
  EventPairOptions o;o.key_columns="1,4";o.start_value="開始";o.end_value="終了";
  const std::string input="ID\t時刻\tイベント\t拠点\n"
      "001\tunixms:3000\t終了\tA\n001\tunixms:1000\t開始\tA\n"
      "001\tunixms:5000\t開始\tA\n1\tunixms:0\t終了\tA\n"
      "002\tunixms:1\t開始\tB\n002\tunixms:2\t開始\tB\n002\tunixms:3\t終了\tB\n"
      "003\tinvalid\t開始\tC\n003\tunixms:5\t終了\tC\n"
      "004\tunixms:5\t開始\tC\n004\tunixms:5\t終了\tC\n"
      "005\tinvalid\tINFO\tA\n\tunixms:5\t開始\tA";
  const auto r=PairEvents(input,o);
  EXPECT_TRUE(r.error.empty());EXPECT_EQ(r.paired,1);EXPECT_EQ(r.total_ms,"2000");
  EXPECT_EQ(r.start_missing,1);EXPECT_EQ(r.end_missing,1);
  EXPECT_EQ(r.held_groups,3);EXPECT_EQ(r.held_rows,7);EXPECT_EQ(r.invalid_time,1);
  EXPECT_EQ(r.ignored,1);EXPECT_EQ(r.missing_key,1);
  EXPECT_NE(r.pairs.find("3\t2\tunixms:1000\tunixms:3000"),std::string::npos);
  EXPECT_NE(r.audit.find("2\t終了照合\t3"),std::string::npos);
  EXPECT_NE(r.audit.find("3\t開始照合\t2"),std::string::npos);
  EXPECT_NE(r.audit.find("同時刻の開始・終了あり"),std::string::npos);
  EXPECT_NE(r.audit.find("同一キーに時刻不正"),std::string::npos);
  EXPECT_EQ(FindToolNavigation(2,"開始終了照合 pairing"),(std::vector<int>{33}));
  o.key_columns="1";o.zone=0;
  EXPECT_EQ(PairEvents("ID\t時刻\tイベント\n001\t2026-12-25 10:00:00\t開始\n001\tunix:0\t終了",o).held_groups,1);
  o.zone=1;o.event_column=2;EXPECT_EQ(PairEvents(input,o).error,"columns");
}
TEST(RekeyToolsTest, IntervalEventsPairOnlyUniqueExplicitExecutionIds) {
  using namespace rekey_tools;
  const auto r=IntervalEventBatch("001\t終了\tunixms:3000\n001\t開始\tunixms:1000\n1\t開始\tunixms:2000\n1\t終了\tunixms:4000\n002\t開始\tunixms:3000\n003\t開始\tunixms:3000\n003\t開始\tunixms:4000\n003\t終了\tunixms:5000",0,"unixms:0","unixms:5000");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.valid,2);EXPECT_EQ(r.event_missing_pairs,1);EXPECT_EQ(r.event_duplicate_groups,1);
  EXPECT_EQ(r.total_ms,"4000");EXPECT_EQ(r.union_ms,"3000");EXPECT_EQ(r.uncovered_ms,"2000");
  EXPECT_NE(r.text.find("001\t採用\t2\t1"),std::string::npos);
  EXPECT_NE(r.event_audit.find("保留・開始または終了重複"),std::string::npos);
  const auto no=IntervalEventBatch("X\t開始\tunixms:1000",0,"unixms:0","unixms:5000");
  EXPECT_TRUE(no.error.empty());EXPECT_EQ(no.valid,0);EXPECT_TRUE(no.coverage.empty());
}

TEST(RekeyToolsTest, IntervalWindowShowsEvidenceNotOutages) {
  using namespace rekey_tools;
  auto r=IntervalBatch("unixms:0\tunixms:4\n"
                       "unixms:3\tunixms:6\n"
                       "unixms:6\tunixms:7\n"
                       "unixms:9\tunixms:12\n"
                       "unixms:8\tunixms:8\n"
                       "unixms:12\tunixms:13\n"
                       "bad\tunixms:8",0,"unixms:1","unixms:10");
  EXPECT_TRUE(r.window_enabled);
  EXPECT_EQ(r.valid,6);EXPECT_EQ(r.invalid,1);
  EXPECT_EQ(r.covered_ms,"7");EXPECT_EQ(r.uncovered_ms,"2");
  EXPECT_EQ(r.overlap_ms,"1");EXPECT_EQ(r.window_ms,"9");
  EXPECT_EQ(r.gaps,1);EXPECT_EQ(r.longest_gap_ms,"2");
  EXPECT_EQ(r.peak,2);EXPECT_EQ(r.in_window,4);EXPECT_EQ(r.clipped,2);
  EXPECT_EQ(r.outside,1);EXPECT_EQ(r.zero,1);
  EXPECT_NE(r.coverage.find("入力上記録なし"),std::string::npos);
  EXPECT_EQ(IntervalBatch("bad\tbad",0,"unixms:0","unixms:10").uncovered_ms,"10");
  EXPECT_EQ(IntervalBatch("unixms:0\tunixms:1",0,"unixms:1","unixms:1").error,"window");
  EXPECT_EQ(IntervalBatch("unixms:0\tunixms:1",0,"unixms:0","").error,"window");
  EXPECT_EQ(FindToolNavigation(2,"期間集計 coverage"),(std::vector<int>{19}));
}
TEST(RekeyToolsTest, QueryMultipleSortTiersPreserveExactValuesAndAudit) {
  using namespace rekey_tools;
  TableQueryOptions o;o.sort=QuerySort::kTextAsc;o.sort_col=2;
  o.additional_sort={{QuerySort::kDecimalDesc,3},{QuerySort::kTextAsc,4}};
  const std::string table="ID\t部署\t容量\t状態\n0001\tB\t-5\tX\n0002\tA\t2.00\tY\n0003\tA\t\tZ\n0004\tA\t2\tX\n0005\tA\t2.000\tX";
  auto r=QueryTable(table,o);ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"ID\t部署\t容量\t状態\n0004\tA\t2\tX\n0005\tA\t2.000\tX\n0002\tA\t2.00\tY\n0003\tA\t\tZ\n0001\tB\t-5\tX");
  EXPECT_NE(r.audit.find("5\t抽出\t2\t0004"),std::string::npos);
  EXPECT_EQ(QueryTable(table+"\n0006\tA\t1e3\tX",o).error_sort,2);
  o.additional_sort[1].col=2;r=QueryTable(table,o);EXPECT_EQ(r.error,"sort_duplicate");EXPECT_EQ(r.error_sort,3);
}

TEST(RekeyToolsTest, GroupNumericDistributionExactAndMissing) {
  using namespace rekey_tools;
  TableGroupOptions o;o.measure_col=2;
  auto r=GroupTable("ID\t数値\n001\t-0.000001\n001\t0\n002\t\n003\t1\n003\t2\n003\t100",o);
  ASSERT_TRUE(r.error.empty());
  const auto t=ParseTable(r.distribution,'\t').rows;
  ASSERT_EQ(t.size(),4);
  EXPECT_EQ(t[1],(TableRow{"001","2","0","-0.000001","-0.000001","0","0"}));
  EXPECT_EQ(t[2],(TableRow{"002","0","1","","","",""}));
  EXPECT_EQ(t[3],(TableRow{"003","3","0","34.333333","2","100","100"}));
  EXPECT_EQ(GroupFormat(GroupDivideRounded(*GroupDecimalParse("9999999999999999999999999999.999999"),2)),
            "5000000000000000000000000000");
  o.measure_col=0;EXPECT_TRUE(GroupTable("ID\tN\n001\t1",o).distribution.empty());
}

TEST(RekeyToolsTest, PivotTablePreservesGroupsAndMissingValues) {
  using namespace rekey_tools;
  TablePivotOptions o;o.csv=true;
  auto r=PivotTable("部署,状態,量\n001,未適用,0.1\n002,済,\n001,未適用,0.2",o);
  EXPECT_EQ(r.text,"行種別\t部署\t分類:未適用\t分類:済\t合計\nデータ\t001\t2\t0\t2\nデータ\t002\t0\t1\t1\n総計\t\t2\t1\t3");
  o.measure_col=3;r=PivotTable("部署,状態,量\n001,未適用,0.1\n002,済,\n001,未適用,0.2",o);
  EXPECT_EQ(r.text,"行種別\t部署\t分類:未適用\t分類:済\t合計\nデータ\t001\t0.3\t\t0.3\nデータ\t002\t\t\t\n総計\t\t0.3\t\t0.3");
  EXPECT_EQ(r.values,2);EXPECT_EQ(r.missing,1);
  EXPECT_EQ(PivotTable("A,B,C\nx,y,1e3",o).error,"number");
  EXPECT_EQ(PivotTable("A,B,C\nx,y",o).error,"rectangle");
  o.column_col=1;EXPECT_EQ(PivotTable("A,B,C\nx,y,1",o).error,"columns");
}


TEST(RekeyToolsTest, PivotDetailsPreserveOriginalRecordsAndMissing) {
  using namespace rekey_tools;
  TablePivotOptions o;o.csv=true;o.measure_col=3;
  auto r=PivotTable("部署,状態,量,端末\n001,未適用,0.1,=A1\n002,済,,0007\n001,済,-2,\"複数\n行\"\n001,未適用,0.2,0009",o);
  ASSERT_TRUE(r.error.empty());
  auto d=ExtractPivotDetail(r,1,1);
  EXPECT_EQ(d.text,"部署\t状態\t量\t端末\n001\t未適用\t0.1\t=A1\n001\t未適用\t0.2\t0009");
  EXPECT_EQ(d.rows,2);EXPECT_EQ(d.values,2);EXPECT_TRUE(d.formula_like);
  EXPECT_EQ(ExtractPivotDetail(r,1,0).rows,3);
  EXPECT_EQ(ExtractPivotDetail(r,0,2).missing,1);
  EXPECT_EQ(ExtractPivotDetail(r,2,1).rows,0);
  EXPECT_EQ(ExtractPivotDetail(r,0,0).rows,4);
  EXPECT_EQ(ExtractPivotDetail(r,3,1).error,"selection");
  EXPECT_TRUE(ExtractPivotDetail(PivotTable("部署,状態,量\n001,済,1e3",o),0,0).text.empty());
}

TEST(RekeyToolsTest, ManyToManyRelationDiffKeepsExactTuplesAndWitnesses) {
  using namespace mozc::rekey_tools;
  RelationDiffOptions o;o.csv_b=true;o.member_a="2,3";o.group_b="3";o.member_b="1,2";
  const auto r=CompareRelations("共有\tID\t権限\nDATA\t001\tR\nDATA\t001\tR\nDATA\t001\tW\nDATA\t002\tR\nDATA\t\tR\n\t003\tW",
    "ID,権限,共有\n001,R,DATA\n002,R,DATA\n003,W,DATA",o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.relations,4);EXPECT_EQ(r.shared,2);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.b_only,1);
  EXPECT_EQ(r.duplicate_relations,1);EXPECT_EQ(r.duplicate_a,1);EXPECT_EQ(r.blank_a,2);
  EXPECT_EQ(r.ungrouped_a,1);EXPECT_EQ(r.groups,1);
  EXPECT_NE(r.differences.find("共通\tA重複\tDATA\t001\tR\t2\t1\t2,3\t2"),std::string::npos);
  EXPECT_NE(r.differences.find("Aのみ\t\tDATA\t001\tW"),std::string::npos);
  EXPECT_NE(r.differences.find("Bのみ\t\tDATA\t003\tW"),std::string::npos);
  EXPECT_EQ(r.differences.find("共通\t\tDATA\t002\tR"),std::string::npos);
  const auto sum=ParseTable(r.summary,'\t');ASSERT_TRUE(sum.error.empty());ASSERT_EQ(sum.rows.size(),2);
  EXPECT_EQ(sum.rows[1],(TableRow{"DATA","3","3","2","1","1","1","0","1","0","空欄・重複を確認"}));
  EXPECT_EQ(FindToolNavigation(3,"membership relation"),(std::vector<int>{45}));
  EXPECT_EQ(CompareRelations("A\tB","A\tB",{}).error,"empty");
  EXPECT_EQ(CompareRelations("A\tB\n001\tR","A\tB",{}).a_only,1);
  o.member_a="1,2";EXPECT_EQ(CompareRelations("A\tB\tC","A,B,C",o).error,"columns");
  EXPECT_EQ(CompareRelations("A\tB\nx","A\tB",{}).error,"A:rectangle");
}
TEST(RekeyToolsTest, MembershipScopeChangesRequireAllExplicitColumns) {
  using namespace mozc::rekey_tools;
  const char* a="path\tprincipal\tright\ttype\tinheritance\tscope\nreview/demo\tGROUP-01\t読取\t許可\t継承\t子ファイルにも適用";
  const char* b="path\tprincipal\tright\ttype\tinheritance\tscope\nreview/demo\tGROUP-01\t読取\t許可\t明示\tこのフォルダのみ";
  RelationDiffOptions o;
  auto narrow=CompareRelations(a,b,o);
  ASSERT_TRUE(narrow.error.empty());EXPECT_EQ(narrow.shared,1);
  o.member_a=o.member_b="2,3,4,5,6";
  auto exact=CompareRelations(a,b,o);
  ASSERT_TRUE(exact.error.empty());EXPECT_EQ(exact.shared,0);EXPECT_EQ(exact.a_only,1);EXPECT_EQ(exact.b_only,1);
  EXPECT_NE(exact.differences.find("継承\t子ファイルにも適用\t1\t0\t2"),std::string::npos);
  EXPECT_NE(exact.differences.find("明示\tこのフォルダのみ\t0\t1\t\t2"),std::string::npos);
}
TEST(RekeyToolsTest, ManyToManyRelationDiffNeverNormalizesOrMergesUnknownCells) {
  using namespace mozc::rekey_tools;
  RelationDiffOptions o;o.csv_a=true;o.csv_b=true;
  const auto r=CompareRelations("Group,Member\n001,\"a,b\"\n01,\"line\nnext\"\n001,=X\n001,\n001,  \n001,John",
      "Group,Member\n001,\"a,b\"\n1,\"line\nnext\"\n001,=X\n001,john",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.shared,2);EXPECT_EQ(r.a_only,2);EXPECT_EQ(r.b_only,2);
  EXPECT_EQ(r.blank_a,2);EXPECT_TRUE(r.formula_like);
  EXPECT_NE(r.all.find("Aのみ\t\t01\t\"line\nnext\""),std::string::npos);
  EXPECT_NE(r.all.find("Bのみ\t\t1\t\"line\nnext\""),std::string::npos);
  EXPECT_EQ(ParseTable(r.all,'\t').rows.size(),9);
}

TEST(RekeyToolsTest, CompoundKeyDiffPreservesScopeAndOriginalKeys) {
  using namespace rekey_tools;
  KeyedTableOptions o;
  o.keys_a="1,2";o.keys_b="3,1";
  const auto a="site\tid\tstatus\n東\t001\t未適用\n西\t001\t適用\n西\t002\tx\n西\t002\ty\n\t003\t未確認";
  const auto b="id\tstatus\tsite\n001\t適用\t東\n001\t適用\t西\n002\tz\t西";
  const auto r=CompareKeyedTables(a,b,o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.changed_keys,1);EXPECT_EQ(r.unchanged,1);
  EXPECT_EQ(r.outputs[0],"Aキー1\tAキー2\tBキー1\tBキー2\t列名\tA（基準）\tB（比較先）\n東\t001\t東\t001\tstatus\t未適用\t適用");
  EXPECT_EQ(r.outputs[3],"キー1\tキー2\tA件数\tB件数\n西\t002\t2\t1");
  EXPECT_EQ(r.outputs[4],"側\t元の行番号\nA\t6");
  o.keys_a="1,1";EXPECT_EQ(CompareKeyedTables(a,b,o).error,"keys");
  EXPECT_EQ(FindToolNavigation(3,"台帳差分 複合キー"),(std::vector<int>{7}));
}

TEST(RekeyListCompareTest, ExactDiffAndExplicitNormalization) {
  using rekey_tools::CompareLists;
  const auto exact = CompareLists("PC001\r\nPC002\nPC001\n0007\n",
                                 "pc001\nPC003\n0007\nPC003");
  EXPECT_TRUE(exact.error.empty());
  EXPECT_EQ(exact.outputs[0], "PC001\nPC002");
  EXPECT_EQ(exact.outputs[1], "pc001\nPC003");
  EXPECT_EQ(exact.outputs[2], "0007");
  EXPECT_EQ(exact.outputs[3], "PC001");
  EXPECT_EQ(exact.outputs[4], "PC003");
  EXPECT_EQ(exact.repeated[0], 1);
  EXPECT_EQ(exact.repeated[1], 1);
  const auto ignore = CompareLists(" PC001 \npc001\n0007\n", "pc001\n7", {true, true});
  EXPECT_EQ(ignore.outputs[0], "0007");
  EXPECT_EQ(ignore.outputs[1], "7");
  EXPECT_EQ(ignore.outputs[2], " PC001 ");
  EXPECT_EQ(ignore.outputs[3], " PC001 ");
  EXPECT_EQ(CompareLists("東京\n台北", "東京").outputs[0], "台北");
  EXPECT_EQ(CompareLists("", "0001").outputs[1], "0001");
  EXPECT_EQ(CompareLists(" ", "", {false, true}).error, "empty");
  EXPECT_EQ(CompareLists("pc\tother", "").error, "A:control");
  EXPECT_EQ(CompareLists("", std::string(4097, 'x')).error, "B:limit");
  EXPECT_TRUE(CompareLists("=A1", "").formula_like);
  const auto inventory = CompareLists("台帳端末ID\nPC001\nPC002\n0007\nPC002",
                                    "MDM端末ID\npc001\nPC003\n7", {true,false,true,true});
  EXPECT_EQ(inventory.outputs[0], "PC002\n0007");
  EXPECT_EQ(inventory.outputs[1], "PC003\n7");
  EXPECT_EQ(inventory.outputs[2], "PC001");
  EXPECT_EQ(inventory.outputs[3], "PC002");
  EXPECT_TRUE(inventory.header_skipped[0] && inventory.header_skipped[1]);
  EXPECT_FALSE(inventory.empty_side[0] || inventory.empty_side[1]);
  const auto empty_b = CompareLists("台帳端末ID\nPC001", "MDM端末ID", {false,false,true,true});
  EXPECT_TRUE(empty_b.empty_side[1]);
  EXPECT_FALSE(empty_b.empty_side[0]);
  EXPECT_EQ(empty_b.outputs[0], "PC001");
  EXPECT_EQ(CompareLists("台帳端末ID", "MDM端末ID", {false,false,true,true}).error, "empty");
  EXPECT_EQ(CompareLists("台帳端末ID\nPC001", "PC001", {}).outputs[0], "台帳端末ID");
  EXPECT_EQ(CompareLists("台帳端末ID\nPC001", "PC001", {false,false,true,false}).outputs[2], "PC001");
}

TEST(RekeyKeyedTableDiffTest, KeyWitnessAndZeroOverlapAreNotErrors) {
  using rekey_tools::CompareKeyedTables;
  using rekey_tools::KeyedTableOptions;
  const auto a = "端末ID\tOSビルド\nPC001\t10001\n0007\t10002";
  const auto b = "OSビルド\t端末ID\n10003\tPC001\n10004\t0007";
  KeyedTableOptions options;
  options.key_b = 1;
  auto r = CompareKeyedTables(a, b, options);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.key_labels[0], "端末ID");
  EXPECT_EQ(r.key_labels[1], "端末ID");
  EXPECT_EQ(r.matched(), 2);
  EXPECT_EQ(r.changed_keys, 2);
  EXPECT_EQ(r.counts[0], 2);
  EXPECT_EQ(r.counts[1], 0);
  options.key_a = 1;
  options.key_b = 0;
  r = CompareKeyedTables(a, b, options);
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.key_labels[0], "OSビルド");
  EXPECT_EQ(r.key_labels[1], "OSビルド");
  EXPECT_EQ(r.matched(), 0);
  EXPECT_EQ(r.usable[0], 2);
  EXPECT_EQ(r.usable[1], 2);
  EXPECT_EQ(r.counts[1], 2);
  EXPECT_EQ(r.counts[2], 2);
  r = CompareKeyedTables("ID\t状態\n\tOK", "ID\t状態\nA\tOK");
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.rows[0], 1);
  EXPECT_EQ(r.usable[0], 0);
  EXPECT_EQ(r.matched(), 0);
  EXPECT_EQ(r.blank[0], 1);
}

TEST(RekeyKeyedTableDiffTest, ColumnAndRowChangeSummaryOnlyUniqueMatches) {
  using namespace rekey_tools;
  KeyedTableOptions o;o.key_b=2;
  auto r=CompareKeyedTables("ID\t状態\tIP\n001\t\tx\n002\tOK\t\n003\tOK\ty\n004\tA\tx\n004\tB\tz","IP\t状態\tID\nx\tOK\t001\nz\t\t002\ny\tOK\t003\nq\tC\t004",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched(),3);EXPECT_EQ(r.changed_keys,2);
  EXPECT_NE(r.outputs[5].find("状態\t2\t2\t3\t2\t1\t1\t1\t0\t変更あり"),std::string::npos);
  EXPECT_NE(r.outputs[5].find("IP\t3\t1\t3\t1\t2\t1\t0\t0\t変更あり"),std::string::npos);
  EXPECT_NE(r.outputs[6].find("002\t002\t3\t3\t2\t2\t1\t1\t0\t変更あり"),std::string::npos);
  EXPECT_NE(r.outputs[6].find("003\t003\t4\t4\t2\t0\t0\t0\t0\t変更なし"),std::string::npos);
  EXPECT_EQ(r.outputs[6].find("004"),std::string::npos);
  o={};r=CompareKeyedTables("ID\tV\n001\tX","ID\tV\n002\tY",o);
  ASSERT_TRUE(r.error.empty());EXPECT_NE(r.outputs[5].find("照合対象なし"),std::string::npos);EXPECT_TRUE(r.outputs[6].empty());
}

TEST(RekeyKeyedTableDiffTest, CompletePairedRowsPreserveOriginalKeysAndValues) {
  using namespace rekey_tools;
  KeyedTableOptions o;o.keys_a="1,2";o.keys_b="4,2";
  o.trim_ascii_spaces=true;o.ignore_ascii_case=true;
  auto r=CompareKeyedTables("拠点\tID\t状態\t備考\n東\t001\t未\t\"a\nb\"\n西\t002\t済\t x \n東\t003\t未\tD\n東\t003\t済\tE",
                            "備考\tID\t状態\t拠点\n x \t002\t済\t西\n\"a\nb\"\t001\t済\t東\nF\t003\t済\t東",o);
  ASSERT_TRUE(r.error.empty());ASSERT_EQ(r.matched(),2);ASSERT_EQ(r.changed_keys,1);
  const auto changed=ParseTable(r.outputs[9],'\t');
  const auto all=ParseTable(r.outputs[10],'\t');
  ASSERT_TRUE(changed.error.empty()&&all.error.empty());
  ASSERT_EQ(changed.rows.size(),2);ASSERT_EQ(all.rows.size(),3);
  EXPECT_EQ(changed.rows[1],(TableRow{"2","3","1","変更あり","東","東","001","001","未","済","a\nb","a\nb"}));
  EXPECT_EQ(all.rows[2],(TableRow{"3","2","0","変更なし","西","西","002","002","済","済"," x "," x "}));
  EXPECT_EQ(all.rows[0],(TableRow{"A元行","B元行","変更列数","結果","A:拠点","B:拠点","A:ID","B:ID","A:状態","B:状態","A:備考","B:備考"}));
  EXPECT_EQ(r.outputs[10].find("003"),std::string::npos);
}
TEST(RekeyKeyedTableDiffTest, FullUnresolvedRowsIncludeUniquePartnerOfDuplicates) {
  using namespace rekey_tools;
  KeyedTableOptions o;o.keys_a="1,2";o.keys_b="4,2";
  const auto r=CompareKeyedTables("site\tid\tstatus\tnote\nA\t001\tOK\tx\nB\t003\tX\tx\nB\t003\tY\ty\n\t004\tZ\t=42\nC\t005\tW\tB",
      "note\tid\tstatus\tsite\nx\t001\tOK\tA\nz\t003\tQ\tB\nD\t006\tW\tD",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched(),1);
  const auto out=ParseTable(r.outputs[11],'\t');
  ASSERT_TRUE(out.error.empty());ASSERT_EQ(out.rows.size(),7);
  EXPECT_EQ(out.rows[0],(TableRow{"側","元行","判定","A件数","B件数","site","id","status","note"}));
  EXPECT_EQ(out.rows[1],(TableRow{"A","3","重複キー","2","1","B","003","X","x"}));
  EXPECT_EQ(out.rows[3],(TableRow{"A","5","空白キー","","","","004","Z","=42"}));
  EXPECT_EQ(out.rows[4],(TableRow{"A","6","Aのみ","1","0","C","005","W","B"}));
  EXPECT_EQ(out.rows[5],(TableRow{"B","3","重複キー","2","1","B","003","Q","z"}));
  EXPECT_EQ(out.rows[6],(TableRow{"B","4","Bのみ","0","1","D","006","W","D"}));
  EXPECT_TRUE(r.formula_like);
}
TEST(RekeyKeyedTableDiffTest, NumericDeltaOnlyExplicitUniqueComparablePairs) {
  using namespace rekey_tools;
  KeyedTableOptions o;o.keys_a="1";o.keys_b="2";o.numeric_columns_a="2";o.numeric_tolerance="0.1";
  const auto a="ID\t容量\n001\t12345678901234567890.000001\n002\t\n003\t3\n004\t1\n004\t2";
  const auto b="容量\tID\n4\t003\n12345678901234567890.000002\t001\n0\t002\n5\t004";
  auto r=CompareKeyedTables(a,b,o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.matched(),3);EXPECT_EQ(r.counts[3],1);
  EXPECT_NE(r.outputs[7].find("0.000001\t0.000001\t数値\t数値\t許容範囲内"),std::string::npos);
  EXPECT_NE(r.outputs[7].find("空欄・要確認"),std::string::npos);
  EXPECT_EQ(r.outputs[7].find("004"),std::string::npos);
  EXPECT_NE(r.outputs[8].find("容量\t2\t1\t3\t2\t0\t1\t1\t0\t1\t0\t12345678901234567893.000001\t12345678901234567894.000002\t1.000001\t0.1"),std::string::npos);
  o.numeric_columns_a.clear();auto old=CompareKeyedTables(a,b,o);
  for(size_t i=0;i<7;++i)EXPECT_EQ(old.outputs[i],r.outputs[i]);
  EXPECT_TRUE(old.outputs[7].empty());
  o.numeric_columns_a="1";EXPECT_EQ(CompareKeyedTables(a,b,o).error,"numeric_columns");
  o.numeric_columns_a="2";o.numeric_tolerance="-1";
  EXPECT_EQ(CompareKeyedTables(a,b,o).error,"numeric_tolerance");
}

TEST(RekeyKeyedTableDiffTest, CategoricalTransitionDirectionOnlyUniqueKeys) {
  using namespace rekey_tools;
  KeyedTableOptions o;o.keys_a="1";o.keys_b="2";o.transition_columns_a="3";o.transition_group_a="2";
  const auto a="ID\t部署\t状態\n001\t東\t未適用\n002\t東\t未適用\n003\t東\t適用\n004\t西\t\n005\t西\t未適用\n005\t西\t適用";
  const auto b="状態\tID\t部署\n適用\t002\t東\n適用\t001\t東\n未適用\t003\t西\n0\t004\t西\n適用\t005\t西";
  auto r=CompareKeyedTables(a,b,o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.transition_keys,4);EXPECT_EQ(r.transition_changed,4);
  EXPECT_NE(r.outputs[12].find("東\t東\t未適用\t適用\t変更あり\t2"),std::string::npos);
  EXPECT_NE(r.outputs[12].find("東\t西\t適用\t未適用\t変更あり\t1"),std::string::npos);
  EXPECT_NE(r.outputs[12].find("西\t西\t\t0\t空欄から入力\t1"),std::string::npos);
  EXPECT_NE(r.outputs[13].find("001\t001\t2\t3\t状態"),std::string::npos);
  EXPECT_EQ(r.outputs[13].find("005"),std::string::npos);
  o.transition_columns_a.clear();o.transition_group_a.clear();
  const auto old=CompareKeyedTables(a,b,o);
  for(size_t i=0;i<12;++i)EXPECT_EQ(r.outputs[i],old.outputs[i]);
  o.transition_columns_a="3";o.transition_group_a="3";
  EXPECT_EQ(CompareKeyedTables(a,b,o).error,"transition_group");
}

TEST(RekeyTemplateRewriterTest, KeyedSchemaDriftIsExplicitAndDoesNotInventValues) {
  using rekey_tools::CompareKeyedTables;
  using rekey_tools::KeyedTableOptions;
  const std::string a="ID\t状態\t旧備考\n001\t未適用\t旧A\n002\t適用\t\n0007\t適用\t旧のみ";
  const std::string b="新備考\tID\t状態\t部署\n新A\t001\t適用\t情シス\n\t002\t適用\t運用\n新のみ\t7\t適用\t情シス";
  KeyedTableOptions o;o.key_b=1;
  EXPECT_EQ(CompareKeyedTables(a,b,o).error,"columns");
  o.allow_header_drift=true;
  const auto r=CompareKeyedTables(a,b,o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_TRUE(r.schema_partial);
  EXPECT_EQ(r.common_columns,1);
  EXPECT_EQ(r.only_a_columns,1);
  EXPECT_EQ(r.only_b_columns,2);
  EXPECT_EQ(r.changed_keys,1);
  EXPECT_EQ(r.unchanged,1);
  EXPECT_NE(r.outputs[14].find("Aのみ\t3\t旧備考"),std::string::npos);
  EXPECT_NE(r.outputs[14].find("Bのみ\t\t\t1\t新備考"),std::string::npos);
  EXPECT_NE(r.outputs[10].find("Aのみ:旧備考\tBのみ:新備考\tBのみ:部署"),std::string::npos);
  EXPECT_NE(r.outputs[10].find("共通列変更なし"),std::string::npos);
  EXPECT_NE(r.outputs[11].find("0007\t適用\t旧のみ"),std::string::npos);
  EXPECT_NE(r.outputs[11].find("7\t適用\t\t新のみ\t情シス"),std::string::npos);
  o.numeric_columns_a="3";EXPECT_EQ(CompareKeyedTables(a,b,o).error,"numeric_columns");
  o.numeric_columns_a.clear();o.headers=false;EXPECT_EQ(CompareKeyedTables(a,b,o).error,"header_drift_requires_headers");
  o.headers=true;o.key_b=0;
  EXPECT_EQ(CompareKeyedTables("ID\t旧\n1\tx","ID\t新\n1\ty",o).error,"no_common_columns");
}

TEST(RekeyKeyedTableDiffTest, ReorderedHeadersPreserveIdsAndRejectDuplicateJoins) {
  using rekey_tools::CompareKeyedTables;
  using rekey_tools::KeyedTableOptions;
  KeyedTableOptions options;
  options.key_b = 1;
  options.ignore_ascii_case = true;
  const auto r = CompareKeyedTables(
      "端末ID\t状態\tIP\nPC001\t未適用\t192.168.1.1\nPC002\t適用\t192.168.1.2\nPC002\t未適用\t192.168.1.3\n0007\t適用\t192.168.1.4",
      "IP\tPC名\t状態\n192.168.1.1\tpc001\t適用\n192.168.1.999\tPC002\t適用\n192.168.1.4\t7\t適用", options);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.changed_keys, 1);
  EXPECT_EQ(r.counts[0], 1);
  EXPECT_EQ(r.counts[1], 1);
  EXPECT_EQ(r.counts[2], 1);
  EXPECT_EQ(r.counts[3], 1);
  EXPECT_EQ(r.outputs[0], "Aキー\tBキー\t列名\tA（基準）\tB（比較先）\nPC001\tpc001\t状態\t未適用\t適用");
  EXPECT_EQ(r.outputs[3], "キー\tA件数\tB件数\nPC002\t2\t1");
  EXPECT_NE(r.outputs[1].find("0007"), std::string::npos);
  EXPECT_EQ(CompareKeyedTables("ID\t状態\n1\tA", "ID\tOS\n1\tB").error,
            "headers_mismatch");
  options = {};
  options.csv_a = true;
  const auto quoted = CompareKeyedTables("ID,備考\n001,\"a\nb\"",
      "ID\t備考\n001\t\"c\td\"", options);
  ASSERT_TRUE(quoted.error.empty());
  EXPECT_EQ(quoted.counts[0], 1);
  EXPECT_NE(quoted.outputs[0].find("\"a\nb\"\t\"c\td\""), std::string::npos);
  EXPECT_EQ(CompareKeyedTables("ID\tV\nA", "ID\tV\nA\t1").error, "A:rectangle");
  EXPECT_TRUE(CompareKeyedTables("ID\tV\nA\t=SUM(1)", "ID\tV\nA\t1").formula_like);
}


TEST(RekeyTemplateRewriterTest, ExactManyToOneTableLookup) {
  using namespace rekey_tools;
  TableLookupOptions o;
  o.csv_a=true; o.keys_a="1,3";o.keys_b="2,1";o.columns_b="3,4";
  auto r=LookupTable("ID,状態,場所\n001,未適用,X\n001,済,X\n002,済,X\n003,済,X\n004,済,",
    "場所\tPC\t部署\t備考\nX\t001\t情シス\t\"a\nb\"\nX\t002\t経理\t-1\nX\t002\t人事\t0",o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.rows,5); EXPECT_EQ(r.matched,2); EXPECT_EQ(r.ambiguous,1);
  EXPECT_EQ(r.not_found,1); EXPECT_EQ(r.blank,1);EXPECT_EQ(r.master_duplicate_rows,2);
  EXPECT_EQ(r.text,"ID\t状態\t場所\tB:部署\tB:備考\t照合結果\n001\t未適用\tX\t情シス\t\"a\nb\"\t一致\n001\t済\tX\t情シス\t\"a\nb\"\t一致\n002\t済\tX\t\t\tB重複\n003\t済\tX\t\t\t未一致\n004\t済\t\t\t\t空白キー");
  o={};EXPECT_EQ(LookupTable("ID\nA","ID\tN\nA\t=1",o).matched,1);
  EXPECT_TRUE(LookupTable("ID\nA","ID\tN\nA\t=1",o).formula_like);
  EXPECT_EQ(LookupTable("ID\nA","ID\tN\nA",o).error,"B:rectangle");
  o.keys_b="1,2";EXPECT_EQ(LookupTable("ID\nA","ID\tN\nA\tN",o).error,"keys");
}

TEST(RekeyTemplateRewriterTest, MaskLocalAddressLiterals) {
  using rekey_tools::MaskAddresses;
  const auto r=MaskAddresses("src:192.0.2.1:443 dst=192.0.2.1/24\n"
                             "2001:0DB8:0:0:0:0:0:1 [2001:db8::1]:80 "
                             "00-11-22-33-44-55 0011.2233.4455 other");
  EXPECT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"src:<REKEY_IPv4_1>:443 dst=<REKEY_IPv4_1>/24\n"
                   "<REKEY_IPv6_1> [<REKEY_IPv6_1>]:80 "
                   "<REKEY_MAC_1> <REKEY_MAC_1> other");
  EXPECT_EQ(r.occurrences,(std::array<size_t,3>{2,2,2}));
  EXPECT_EQ(r.unique,(std::array<size_t,3>{1,1,1}));
  EXPECT_EQ(MaskAddresses("bad 192.0.2.999").text,"bad 192.0.2.999");
  EXPECT_EQ(MaskAddresses("<REKEY_IPv4_1>").error,"reserved");
  EXPECT_EQ(MaskAddresses(std::string(262145,'a')).error,"size");
  const auto manual=MaskAddresses("HOST-123 192.0.2.1:443 HOST-123","HOST-123\n192.0.2.1:443");
  EXPECT_EQ(manual.text,"<REKEY_TEXT_1> <REKEY_TEXT_2> <REKEY_TEXT_1>");
  EXPECT_EQ(manual.literal_occurrences,3);
  const auto overlap=MaskAddresses("abcdef abcdef","abcd\ncdef");
  EXPECT_EQ(overlap.text,"<REKEY_MASK_1> <REKEY_MASK_1>");
  EXPECT_EQ(overlap.merged_occurrences,2);
  EXPECT_EQ(MaskAddresses("abc","a").error,"literals");
}

TEST(RekeyTemplateRewriterTest, ExtractLocalAddressLiterals) {
  using rekey_tools::ExtractAddresses;
  const auto r=ExtractAddresses(
      "src=192.0.2.1 dst=192.0.2.1:443\r\n192.0.2.1/24\n"
      "[2001:DB8::1]:443 2001:db8:0:0:0:0:0:1 fe80::1%12\n"
      "aabb.ccdd.eeff AA-BB-CC-DD-EE-FF aa:bb:cc:dd:ee:ff\n"
      "IP:198.51.100.2 invalid=256.0.0.1 2001::db8::1");
  ASSERT_TRUE(r.error.empty());
  ASSERT_EQ(r.values.size(),6);
  EXPECT_EQ(r.values[0].address,"192.0.2.1");
  EXPECT_EQ(r.values[0].count,2);
  EXPECT_EQ(r.values[0].lines,(std::vector<size_t>{1}));
  EXPECT_EQ(r.values[1].address,"192.0.2.1/24");
  EXPECT_EQ(r.values[1].first_line,2);
  EXPECT_EQ(r.values[2].address,"2001:db8::1");
  EXPECT_EQ(r.values[2].count,2);
  EXPECT_EQ(r.values[3].address,"fe80::1%12");
  EXPECT_EQ(r.values[4].address,"AA:BB:CC:DD:EE:FF");
  EXPECT_EQ(r.values[4].count,3);
  EXPECT_EQ(r.values[5].address,"198.51.100.2");
  EXPECT_EQ(r.occurrences,(std::array<size_t,3>{4,3,3}));
  EXPECT_TRUE(ExtractAddresses("001.2.3.4 1.2.3.4.5 1.2.3.4/33 "
                              "abc1.2.3.4 1.2.3.4:99999 2001::db8::1").values.empty());
  EXPECT_EQ(ExtractAddresses(std::string(262145,'a')).error,"size");
  const auto evidence=ExtractAddresses(
      "Default Gateway: 192.0.2.10\r\nVersion: 1.2.3.4\r\n\r\n"
      "2026-12-17 10:00Z target=files-a.example address=192.0.2.10 192.0.2.10\n"
      "2026-12-17 10:05Z target=files-b.example address=192.0.2.11");
  ASSERT_EQ(evidence.values.size(),3);
  EXPECT_EQ(evidence.values[0].count,3);
  EXPECT_EQ(evidence.values[0].lines,(std::vector<size_t>{1,4}));
  EXPECT_EQ(evidence.values[2].lines,(std::vector<size_t>{5}));
}

TEST(RekeyTemplateRewriterTest, RecoveryRecordsUseOnlyPriorTimes) {
  using namespace rekey_tools;
  RecoveryPointOptions o;
  auto r=CompareRecoveryPoints("2026-12-24 16:35:00\n2026-12-24 01:00:00\nbad",
      "2026-12-25 02:00:00\n2026-12-24 02:00:00\nbad",
      "2026-12-24 17:00:00\n2026-12-24 16:00:00\n2026-12-24T07:00:00Z",o);
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.invalid_targets,1);
  EXPECT_EQ(r.invalid[0],1);
  EXPECT_EQ(r.duplicates[1],1);
  EXPECT_EQ(r.within[0],1);
  EXPECT_EQ(r.missing[0],1);
  EXPECT_EQ(r.ties[1],1);
  const auto rows=ParseTable(r.text,'\t');
  ASSERT_TRUE(rows.error.empty());
  ASSERT_EQ(rows.rows.size(),4);
  EXPECT_EQ(rows.rows[1][5],"14:35:00");
  EXPECT_EQ(rows.rows[1][6],"2");
  EXPECT_EQ(rows.rows[1][10],"0:35:00");
  EXPECT_TRUE(rows.rows[1][11].empty());
  EXPECT_EQ(rows.rows[1][12],"2");
  EXPECT_EQ(rows.rows[2][3],"以前の記録なし");
  EXPECT_EQ(rows.rows[3][3],"希望時刻不正");
  EXPECT_EQ(FindToolNavigation(2,"復元時刻の照合"),(std::vector<int>{49}));
  EXPECT_EQ(CompareRecoveryPoints("x\ty","","",o).error,"target_column");
  EXPECT_EQ(CompareRecoveryPoints("x","a\tb","",o).error,"source_a_column");
  o.zone=0;EXPECT_EQ(CompareRecoveryPoints("2026-12-24 16:35:00","","",o).invalid_targets,1);
}

TEST(RekeyTemplateRewriterTest, RecoveryRecordClocksRemainIndependent) {
  using namespace rekey_tools;
  RecoveryPointOptions options;options.clock_roles={1,3};
  auto r=CompareRecoveryPoints("2026-12-26T12:35:00+09:00",
      "2026-12-26T07:00:00+09:00\n2026-12-26T19:00:00+09:00",
      "2026-12-26T12:00:00+09:00\n2026-12-26T13:00:00+09:00",options);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.within[0],1);EXPECT_EQ(r.within[1],1);
  auto rows=ParseTable(r.text,'\t').rows;
  EXPECT_EQ(rows[1][5],"5:35:00");EXPECT_EQ(rows[1][10],"0:35:00");
  EXPECT_NE(r.text.find("A（バックアップの版）"),std::string::npos);
  EXPECT_NE(r.audit.find("B（バックアップ保存先のスナップショット）"),std::string::npos);
  EXPECT_NE(r.report.find("スナップショット内のバックアップ版と、実際に復元できるかは未確認"),std::string::npos);
  EXPECT_EQ(r.report.find("19:00:00"),std::string::npos);
  EXPECT_EQ(r.report.find("13:00:00"),std::string::npos);
  options.clock_roles={1,4};
  EXPECT_EQ(CompareRecoveryPoints("x","","",options).error,"limits");
}

TEST(RekeyTemplateRewriterTest, RecoveryCoverageIsObservedClockRangeNotRecoverability) {
  using namespace rekey_tools;
  RecoveryPointOptions o;o.clock_roles={1,3};o.max_age_minutes={1440,60};
  const auto r=CompareRecoveryPoints("","unix:0\nunix:172800","unix:0\nunix:3600\nunix:10800\nunix:0\nbad",o);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.targets,0);
  auto c=ParseTable(r.coverage,'\t').rows;auto g=ParseTable(r.gaps,'\t').rows;
  ASSERT_EQ(c.size(),3);ASSERT_EQ(g.size(),4);
  EXPECT_EQ(c[1][8],"48:00:00");EXPECT_EQ(c[1][13],"1");
  EXPECT_EQ(c[2][3],"1");EXPECT_EQ(c[2][4],"1");EXPECT_EQ(c[2][9],"2:00:00");
  EXPECT_TRUE(g[2][5].empty());EXPECT_EQ(g[2][7],"2");
  EXPECT_NE(c[2][1].find("復元可否とは別"),std::string::npos);
}
TEST(RekeyTemplateRewriterTest, TerminologyPreservesIdentifiersAndConflicts) {
  using namespace rekey_tools;
  const std::string head="元の用語\t統一後\t一致方法\n";
  const auto r=NormalizeTerminology("FortigateとFortigate-01\r\nハイパーバックアップ",
      head+"Fortigate\tFortiGate\t単語\nハイパーバックアップ\tHyper Backup\t文字列\nバックアップ\tBackup\t文字列");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"FortiGateとFortigate-01\r\nハイパーバックアップ");
  EXPECT_EQ(r.applied,1);
  EXPECT_EQ(r.held,2);
  EXPECT_EQ(r.conflict_groups,1);
  const auto audit=ParseTable(r.audit,'\t');
  ASSERT_EQ(audit.rows.size(),4);
  EXPECT_EQ(audit.rows[2][0],"2");
  EXPECT_EQ(audit.rows[2][5],"競合・原文保持");
  EXPECT_EQ(NormalizeTerminology("A B",head+"A\tB\t単語\nB\tC\t単語").text,"B C");
  EXPECT_EQ(NormalizeTerminology("日本語",head+"日本\tJapan\t単語").error,"token");
  EXPECT_EQ(NormalizeTerminology("AAAA",head+"AA\tB\t文字列").text,"AAAA");
  EXPECT_EQ(FindToolNavigation(0,"文書の用語統一"),(std::vector<int>{50}));
}

TEST(RekeyTemplateRewriterTest, CompareGroupSnapshotsExactNumericAndMissing) {
  using namespace rekey_tools;
  TableGroupOptions a;a.keys="1,2";a.measure_col=3;
  TableGroupOptions b;b.csv=true;b.keys="3,1";b.measure_col=2;
  const auto r=CompareTableGroups("部署\t状態\t量\n001\t済\t0.1\n001\t済\t0.2\n002\t未\t\n003\t済\t1",
      "状態,量,部署\n済,0.5,001\n未,0,002\n済,7,004",a,b);
  ASSERT_TRUE(r.error.empty());EXPECT_EQ(r.both,2);EXPECT_EQ(r.a_only,1);EXPECT_EQ(r.b_only,1);EXPECT_EQ(r.differences,4);
  auto rows=ParseTable(r.text,'\t').rows;ASSERT_EQ(rows.size(),5);
  EXPECT_EQ(rows[1],(TableRow{"001","済","両方","2","1","-1","2","1","0","0","0.3","0.5","0.2"}));
  EXPECT_EQ(rows[2].back(),"");EXPECT_EQ(rows[2][10],"");EXPECT_EQ(rows[2][11],"0");
  EXPECT_EQ(rows[3][2],"Aのみ");EXPECT_EQ(rows[4][2],"Bのみ");
  EXPECT_EQ(CompareTableGroups("部署\t状態\t量\n001\t済\t1","状態,量,部署\n済,1e3,001",a,b).error_side,2);
}
TEST(RekeyTemplateRewriterTest, TerminologyExplicitWidthAndCaseAudit) {
  using namespace rekey_tools;
  const std::string h="元の用語\t統一後\t一致方法\n";
  const std::string input="🙏 ＦＯＲＴＩＧＡＴＥ FortiGate fortigate－01";
  const auto r=NormalizeTerminology(input,h+"FortiGate\tFortiGate\t全半角・大小無視");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.text,"🙏 FortiGate FortiGate fortigate－01");
  EXPECT_EQ(r.applied,1);
  EXPECT_EQ(r.unchanged,1);
  EXPECT_EQ(r.held,0);
  const auto audit=ParseTable(r.audit,'\t');
  ASSERT_EQ(audit.rows.size(),3);
  EXPECT_EQ(audit.rows[1][1],"3");
  EXPECT_EQ(audit.rows[1][3],"ＦＯＲＴＩＧＡＴＥ");
  EXPECT_EQ(audit.rows[1][6],"FortiGate");
  EXPECT_EQ(audit.rows[2][5],"既に統一済み");
  const auto overlap=NormalizeTerminology("FortiGate",
      h+"FortiGate\tFortiGate\t全半角・大小無視\nFORTIGATE\tゲート\t大小無視");
  EXPECT_EQ(overlap.text,"FortiGate");
  EXPECT_EQ(overlap.held,2);
  EXPECT_EQ(overlap.unchanged,0);
  EXPECT_EQ(NormalizeTerminology("Ａbc ABC Abc",h+"Abc\tAbc\t全半角無視").text,"Abc ABC Abc");
  EXPECT_EQ(NormalizeTerminology("ＡＢＣ ABC Abc",h+"Abc\tAbc\t大小無視").text,"ＡＢＣ Abc Abc");
  EXPECT_EQ(NormalizeTerminology("FortiGate－01 ＦｏｒｔｉＧａｔｅ",h+"FortiGate\t変換\t単語").applied,0);
  EXPECT_EQ(NormalizeTerminology("日本",h+"日本\t日本\t全半角・大小無視").error,"token");
}


TEST(RekeyToolsTest, ExplicitProcedureCauseAndComparisonRelations) {
  using namespace mozc::rekey_tools;
  struct Relation {std::string key,value,prefix;std::vector<std::string> endings;};
  const std::vector<Relation> relations{
    {"さいきどうする","再起動する","にあたっ",{"に当たって、"}},
    {"こうしんする","更新する","ことによ",{"ことにより、","ことによって、"}},
    {"ていしする","停止する","ことによっ",{"ことによって、"}},
    {"へんこうする","変更する","ことにともな",{"ことに伴い、","ことに伴って、"}},
    {"さくじょする","削除する","ことがげんい",{"ことが原因"}},
    {"へんこうする","変更する","ことがげんいんとみられま",{"ことが原因と見られます。"}},
    {"つながる","繋がる","ことがえいきょうしてい",{"ことが影響しています。","ことが影響していました。"}},
    {"かくにんする","確認する","ことがのぞまし",{"ことが望ましいです。","ことが望ましいと思います。"}},
    {"かくにんする","確認する","まえまで",{"前までに、"}},
    {"さぎょうする","作業する","ことをもっ",{"ことをもって、"}},
    {"こうしんする","更新する","ごと",{"ごとに、"}},
    {"へんこうする","変更する","のとくらべ",{"のと比べて、"}}
  };
  for(const auto& e:relations){
    const std::string key=e.key+e.prefix,value=e.value+e.prefix;
    InlinePhraseCollector c(key);
    OfferClauseContinuations(key,value,e.key,e.value,true,false,false,false,false,&c);
    std::vector<std::string> expected;
    for(const auto& end:e.endings)expected.push_back(e.value+end);
    EXPECT_EQ(c.values(),expected)<<key;
    for(size_t i=0;i<c.values().size();++i){
      EXPECT_TRUE(c.readings()[i].starts_with(key));
      EXPECT_TRUE(c.values()[i].starts_with(e.value));
    }
    InlinePhraseCollector no(key);
    OfferClauseContinuations(key,value,e.key,e.value,false,false,false,false,false,&no);
    EXPECT_TRUE(no.values().empty())<<key;
    InlinePhraseCollector wrong(key);
    OfferClauseContinuations(key,"別"+value,e.key,e.value,true,false,false,false,false,&wrong);
    EXPECT_TRUE(wrong.values().empty())<<key;
  }
  InlinePhraseCollector negative("つながらないことがげんい");
  OfferPredicateContinuations("つながらないことがげんい","繋がらないことがげんい","つながら","繋がら",false,true,&negative);
  EXPECT_EQ(negative.values(),(std::vector<std::string>{"繋がらないことが原因"}));
  InlinePhraseCollector past("おくったのとくらべ");
  OfferClauseContinuations("おくったのとくらべ","送ったのとくらべ","おくっ","送っ",false,false,true,true,false,&past);
  EXPECT_EQ(past.values(),(std::vector<std::string>{"送ったのと比べて、"}));
  InlinePhraseCollector adjective("おそいことがげんい");
  OfferClauseContinuations("おそいことがげんい","遅いことがげんい","おそい","遅い",false,true,false,false,false,&adjective);
  EXPECT_EQ(adjective.values(),(std::vector<std::string>{"遅いことが原因"}));
  for(const auto* tail:{"にあた","こと","ことが","ことによって","ことがげんいん"}){
    const std::string k="さいきどうする"+std::string(tail),v="再起動する"+std::string(tail);
    InlinePhraseCollector c(k);
    OfferClauseContinuations(k,v,"さいきどうする","再起動する",true,false,false,false,false,&c);
    EXPECT_TRUE(c.values().empty())<<tail;
  }
}
TEST(RekeyToolsTest, ProceduralRelationsKeepEarlierConvertedClauses) {
  using namespace mozc::rekey_tools;
  PredicateProfile profile;profile.terminal=true;
  const std::string key="かくにんしてからさいきどうすることにともな";
  InlinePhraseCollector c(key);
  OfferWitnessedInnerPredicate(key,"確認してから再起動することにともな",
      "かくにんしてから","確認してから","さいきどうする","再起動する",
      "ことにともな",profile,IStemVoicing::kUnknown,&c);
  EXPECT_EQ(c.values(),(std::vector<std::string>{"確認してから再起動することに伴い、","確認してから再起動することに伴って、"}));
  const std::string k="かくにんしてからさいきどうすることがげんいんとみられま";
  InlinePhraseCollector converted(k);
  OfferPreservedConvertedPredicate(k,"確認してから再起動することが原因と見られま",
      "かくにんしてから","確認してから","さいきどうする","再起動する",
      profile,IStemVoicing::kUnknown,&converted);
  EXPECT_EQ(converted.values(),(std::vector<std::string>{"確認してから再起動することが原因と見られます。"}));
  InlinePhraseCollector different(k);
  OfferPreservedConvertedPredicate(k,"確認してから再起動することが要因と見られま",
      "かくにんしてから","確認してから","さいきどうする","再起動する",
      profile,IStemVoicing::kUnknown,&different);
  EXPECT_TRUE(different.values().empty());
}


TEST(RekeyToolsTest, ExplicitDecisionPolicyAndMeetingMinuteContinuations) {
  using namespace mozc::rekey_tools;
  struct C {std::string key,value,tail;std::vector<std::string> expected;};
  const std::vector<C> cases={
    {"こうしんする","更新する","こととし",{"こととします。","こととしました。","こととしております。"}},
    {"こうしんする","更新する","こととしま",{"こととします。","こととしました。"}},
    {"ていしする","停止する","こととしてお",{"こととしております。"}},
    {"けんとうする","検討する","ほうしんで",{"方針です。","方針でした。"}},
    {"かくにんする","確認する","ほうしんとしてい",{"方針としています。"}},
    {"へんこうする","変更する","ことをけって",{"ことを決定"}},
    {"へんこうする","変更する","ことをけっていしま",{"ことを決定します。","ことを決定しました。"}},
    {"さいきどうする","再起動する","ことにごういしま",{"ことに合意します。","ことに合意しました。"}},
    {"さくじょする","削除する","ことをしょうにんしま",{"ことを承認します。","ことを承認しました。"}},
    {"じっしする","実施する","ことをみおく",{"ことを見送る","ことを見送り、"}},
    {"じっしする","実施する","ことをみおくりま",{"ことを見送ります。","ことを見送りました。"}},
    {"ていしする","停止する","ことをほりゅうし",{"ことを保留します。","ことを保留しました。"}},
    {"つながる","繋がる","ことがはんめいし",{"ことが判明しました。","ことが判明しています。"}},
  };
  for(const auto& c:cases){
    const auto key=c.key+c.tail,value=c.value+c.tail;
    InlinePhraseCollector offer(key);
    OfferClauseContinuations(key,value,c.key,c.value,true,false,false,false,false,&offer);
    std::vector<std::string> expected;
    for(const auto& p:c.expected)expected.push_back(c.value+p);
    EXPECT_EQ(offer.values(),expected)<<key;
    for(size_t i=0;i<offer.values().size();++i){
      EXPECT_TRUE(offer.readings()[i].starts_with(key));
      EXPECT_TRUE(offer.values()[i].starts_with(c.value));
    }
    InlinePhraseCollector unknown(key);
    OfferClauseContinuations(key,value,c.key,c.value,false,false,false,false,false,&unknown);
    EXPECT_TRUE(unknown.values().empty())<<key;
    InlinePhraseCollector altered(key);
    OfferClauseContinuations(key,"誤"+value,c.key,c.value,true,false,false,false,false,&altered);
    EXPECT_TRUE(altered.values().empty())<<key;
  }
  for(const auto* tail:{"こと","ことを","ことに","ことと","ほう","ことをけってい","ことにごういしました"}){
    const std::string key="こうしんする"+std::string(tail),value="更新する"+std::string(tail);
    InlinePhraseCollector c(key);
    OfferClauseContinuations(key,value,"こうしんする","更新する",true,false,false,false,false,&c);
    EXPECT_TRUE(c.values().empty())<<tail;
  }
  InlinePhraseCollector negative("ていししないことにごういしま");
  OfferPredicateContinuations("ていししないことにごういしま","停止しないことにごういしま","ていしし","停止し",false,true,&negative);
  EXPECT_EQ(negative.values(),(std::vector<std::string>{"停止しないことに合意します。","停止しないことに合意しました。"}));
  InlinePhraseCollector past("おくったことがはんめいしま");
  OfferClauseContinuations("おくったことがはんめいしま","送ったことがはんめいしま","おくっ","送っ",false,false,true,true,false,&past);
  EXPECT_EQ(past.values(),(std::vector<std::string>{"送ったことが判明しました。"}));
  InlinePhraseCollector adjective("おそいことがはんめいしてい");
  OfferClauseContinuations("おそいことがはんめいしてい","遅いことがはんめいしてい","おそい","遅い",false,true,false,false,false,&adjective);
  EXPECT_EQ(adjective.values(),(std::vector<std::string>{"遅いことが判明しています。"}));
  InlinePhraseCollector nonsensical("おそいことをしょうにんしま");
  OfferClauseContinuations("おそいことをしょうにんしま","遅いことをしょうにんしま","おそい","遅い",false,true,false,false,false,&nonsensical);
  EXPECT_TRUE(nonsensical.values().empty());
}

TEST(RekeyToolsTest, MeetingDecisionContinuationsKeepPriorClauseAndConvertedTerm) {
  using namespace mozc::rekey_tools;
  PredicateProfile profile;profile.terminal=true;
  const std::string key="かくにんしてからこうしんすることとしま";
  InlinePhraseCollector a(key);
  OfferWitnessedInnerPredicate(key,"確認してから更新することとしま","かくにんしてから","確認してから",
      "こうしんする","更新する","こととしま",profile,IStemVoicing::kUnknown,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"確認してから更新することとします。","確認してから更新することとしました。"}));
  const std::string k="かくにんしてからこうしんすることをけっていしま";
  InlinePhraseCollector b(k);
  OfferPreservedConvertedPredicate(k,"確認してから更新することを決定しま","かくにんしてから","確認してから",
      "こうしんする","更新する",profile,IStemVoicing::kUnknown,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"確認してから更新することを決定します。","確認してから更新することを決定しました。"}));
  InlinePhraseCollector c(k);
  OfferPreservedConvertedPredicate(k,"確認してから更新することを否決しま","かくにんしてから","確認してから",
      "こうしんする","更新する",profile,IStemVoicing::kUnknown,&c);
  EXPECT_TRUE(c.values().empty());
}

TEST(RekeyToolsTest, ExplicitOperationalFeasibilityAndConstraints) {
  using namespace mozc::rekey_tools;
  struct C {std::string key,value,tail;std::vector<std::string> expected;};
  const std::vector<C> cases={
    {"ふくげんする","復元する","ことができま",{"ことができます。","ことができません。","ことができました。"}},
    {"ふくげんする","復元する","ことができませ",{"ことができません。"}},
    {"ふくげんする","復元する","ことができませんで",{"ことができませんでした。"}},
    {"さぎょうする","作業する","ことができるかど",{"ことができるかどうか"}},
    {"へんこうする","変更する","ことができるでしょ",{"ことができるでしょうか。"}},
    {"へんこうする","変更する","ことがかのうでしょ",{"ことが可能でしょうか。"}},
    {"せつぞくする","接続する","ことがかのうで",{"ことが可能です。","ことが可能でした。"}},
    {"せつぞくする","接続する","ことはかのうでしょ",{"ことは可能でしょうか。"}},
    {"ふくげんする","復元する","ことがこんなんで",{"ことが困難です。","ことが困難でした。"}},
    {"たいおうする","対応する","ことはこんなんで",{"ことは困難です。"}},
    {"さいきどうする","再起動する","ひつようはありませ",{"必要はありません。"}},
    {"さいきどうする","再起動する","ひつようがなくなりま",{"必要がなくなります。","必要がなくなりました。"}},
    {"こうしんする","更新する","ことをすいしょ",{"ことを推奨"}},
    {"こうしんする","更新する","ことをすいしょうしま",{"ことを推奨します。","ことを推奨しました。"}},
    {"さくじょする","削除する","ことをきんししま",{"ことを禁止します。","ことを禁止しました。"}},
    {"さくじょする","削除する","ことはきんしされてい",{"ことは禁止されています。"}},
    {"せつぞくする","接続する","ことはみとめられてい",{"ことは認められています。","ことは認められていません。"}},
    {"せつぞくする","接続する","ことはみとめられていませ",{"ことは認められていません。"}}
  };
  for(const auto& c:cases){
    const auto key=c.key+c.tail,value=c.value+c.tail;
    InlinePhraseCollector offer(key);
    OfferClauseContinuations(key,value,c.key,c.value,true,false,false,false,false,&offer);
    std::vector<std::string> expected;
    for(const auto& e:c.expected)expected.push_back(c.value+e);
    EXPECT_EQ(offer.values(),expected)<<key;
    for(size_t i=0;i<offer.values().size();++i){
      EXPECT_TRUE(offer.readings()[i].starts_with(key));
      EXPECT_TRUE(offer.values()[i].starts_with(c.value));
    }
    InlinePhraseCollector no(key);
    OfferClauseContinuations(key,value,c.key,c.value,false,false,false,false,false,&no);
    EXPECT_TRUE(no.values().empty())<<key;
    InlinePhraseCollector altered(key);
    OfferClauseContinuations(key,"別"+value,c.key,c.value,true,false,false,false,false,&altered);
    EXPECT_TRUE(altered.values().empty())<<key;
  }
  for(const auto* tail:{"こと","ことが","ことを","ことができ","ことができません","ことがかのうです",
        "ことをきんししました","ひつようはありません","ことはみとめられていません"}){
    const std::string key="ふくげんする"+std::string(tail),value="復元する"+std::string(tail);
    InlinePhraseCollector c(key);
    OfferClauseContinuations(key,value,"ふくげんする","復元する",true,false,false,false,false,&c);
    EXPECT_TRUE(c.values().empty())<<key;
  }
  InlinePhraseCollector not_adjective("おそいことができま");
  OfferClauseContinuations("おそいことができま","遅いことができま","おそい","遅い",false,true,false,false,false,&not_adjective);
  EXPECT_TRUE(not_adjective.values().empty());
  InlinePhraseCollector past("おくったことができま");
  OfferClauseContinuations("おくったことができま","送ったことができま","おくっ","送っ",false,false,true,true,false,&past);
  EXPECT_TRUE(past.values().empty());
  InlinePhraseCollector neg("ていししないことをすいしょうしま");
  OfferPredicateContinuations("ていししないことをすいしょうしま","停止しないことをすいしょうしま","ていしし","停止し",false,true,&neg);
  EXPECT_EQ(neg.values(),(std::vector<std::string>{"停止しないことを推奨します。","停止しないことを推奨しました。"}));
}
TEST(RekeyToolsTest, OperationalConstraintsKeepPriorClauseAndNativeConvertedTail) {
  using namespace mozc::rekey_tools;
  PredicateProfile p;p.terminal=true;
  const std::string key="かくにんしてからへんこうすることがかのうでしょ";
  InlinePhraseCollector a(key);
  OfferWitnessedInnerPredicate(key,"確認してから変更することがかのうでしょ",
    "かくにんしてから","確認してから","へんこうする","変更する","ことがかのうでしょ",p,IStemVoicing::kUnknown,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"確認してから変更することが可能でしょうか。"}));
  InlinePhraseCollector b(key);
  OfferPreservedConvertedPredicate(key,"確認してから変更することが可能でしょ","かくにんしてから",
    "確認してから","へんこうする","変更する",p,IStemVoicing::kUnknown,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"確認してから変更することが可能でしょうか。"}));
  InlinePhraseCollector altered(key);
  OfferPreservedConvertedPredicate(key,"確認してから変更することが不可能でしょ","かくにんしてから",
    "確認してから","へんこうする","変更する",p,IStemVoicing::kUnknown,&altered);
  EXPECT_TRUE(altered.values().empty());
}


TEST(RekeyToolsTest, ExplicitEvidenceStatusAndQualifiedReport) {
  using namespace mozc::rekey_tools;
  struct Case {std::string tail;std::vector<std::string> want;};
  for(const auto& c:std::vector<Case>{
    {"ことがかくにんできま",{"ことが確認できます。","ことが確認できません。","ことが確認できました。"}},
    {"ことがかくにんできませ",{"ことが確認できません。"}},
    {"ことがかくにんできませんで",{"ことが確認できませんでした。"}},
    {"ことがかくにんできていま",{"ことが確認できています。","ことが確認できていません。","ことが確認できていました。"}},
    {"ことがかくにんできていませ",{"ことが確認できていません。"}},
    {"ことはまだかくにんできていませ",{"ことはまだ確認できていません。"}},
    {"ことがかくにんされま",{"ことが確認されます。","ことが確認されました。"}},
    {"ことがかくにんされていま",{"ことが確認されています。","ことが確認されていません。"}},
    {"ことがわかりま",{"ことが分かります。","ことが分かりました。"}},
    {"かどうかはふめいで",{"かどうかは不明です。","かどうかは不明でした。"}},
    {"かどうかはげんじてんでふめいで",{"かどうかは現時点で不明です。"}},
    {"かどうかはかくにんできていま",{"かどうかは確認できています。","かどうかは確認できていません。"}},
    {"かどうかはかくにんできていませ",{"かどうかは確認できていません。"}},
    {"かどうかはけんしょうちゅうで",{"かどうかは検証中です。","かどうかは検証中でした。"}},
    {"ことをかくにんしたけっ",{"ことを確認した結果、"}},
    {"ことをけんしょうしたけっ",{"ことを検証した結果、"}},
    {"かどうかをかくにんしたう",{"かどうかを確認した上で、"}},
    {"ことをかくにんしたう",{"ことを確認した上で、"}}}){
    const std::string key="ふくげんする"+c.tail,native="復元する"+c.tail;
    InlinePhraseCollector offer(key);
    OfferClauseContinuations(key,native,"ふくげんする","復元する",true,false,false,false,false,&offer);
    std::vector<std::string> expected;for(const auto& w:c.want)expected.push_back("復元する"+w);
    EXPECT_EQ(offer.values(),expected)<<key;
    for(const auto& r:offer.readings())EXPECT_TRUE(r.starts_with(key));
    InlinePhraseCollector no(key);
    OfferClauseContinuations(key,native,"ふくげんする","復元する",false,false,false,false,false,&no);
    EXPECT_TRUE(no.values().empty())<<key;
    InlinePhraseCollector changed(key);
    OfferClauseContinuations(key,"別"+native,"ふくげんする","復元する",true,false,false,false,false,&changed);
    EXPECT_TRUE(changed.values().empty())<<key;
  }
  for(const auto* tail:{"ことが","ことがかくにん","ことがかくにんできています","ことはまだかくにんできていません",
       "かどうかは","かどうかはふめいです","かどうかはかくにんできていません","ことをかくにんしたけっか"}){
    const std::string key="ふくげんする"+std::string(tail),native="復元する"+std::string(tail);
    InlinePhraseCollector c(key);
    OfferClauseContinuations(key,native,"ふくげんする","復元する",true,false,false,false,false,&c);
    EXPECT_TRUE(c.values().empty())<<key;
  }
  InlinePhraseCollector neg("ていししないことがかくにんできま");
  OfferPredicateContinuations("ていししないことがかくにんできま","停止しないことがかくにんできま","ていしし","停止し",false,true,&neg);
  EXPECT_EQ(neg.values(),(std::vector<std::string>{"停止しないことが確認できます。","停止しないことが確認できません。","停止しないことが確認できました。"}));
}
TEST(RekeyToolsTest, EvidenceWordingPreservesConvertedPredicateAndPriorClause) {
  using namespace mozc::rekey_tools;
  PredicateProfile p;p.terminal=true;
  const std::string key="かくにんしてからふくげんすることはまだかくにんできていませ";
  InlinePhraseCollector a(key);
  OfferWitnessedInnerPredicate(key,"確認してから復元することはまだかくにんできていませ",
    "かくにんしてから","確認してから","ふくげんする","復元する","ことはまだかくにんできていませ",p,IStemVoicing::kUnknown,&a);
  EXPECT_EQ(a.values(),(std::vector<std::string>{"確認してから復元することはまだ確認できていません。"}));
  InlinePhraseCollector b(key);
  OfferPreservedConvertedPredicate(key,"確認してから復元することはまだ確認できていませ",
    "かくにんしてから","確認してから","ふくげんする","復元する",p,IStemVoicing::kUnknown,&b);
  EXPECT_EQ(b.values(),(std::vector<std::string>{"確認してから復元することはまだ確認できていません。"}));
  InlinePhraseCollector altered(key);
  OfferPreservedConvertedPredicate(key,"確認してから復元することはまだ確認できています",
    "かくにんしてから","確認してから","ふくげんする","復元する",p,IStemVoicing::kUnknown,&altered);
  EXPECT_TRUE(altered.values().empty());
}

}  // namespace
}  // namespace mozc
