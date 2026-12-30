// Copyright 2026 Rekey contributors. See LICENSE.
#include "rewriter/rekey_lexicon_rewriter.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "base/util.h"
#include "composer/composer.h"
#include "transliteration/transliteration.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "request/rekey_policy.h"
#include "rewriter/rekey_lexicon.h"

namespace mozc {
namespace {
using converter::Attribute;
using converter::RankingConstraint;

constexpr uint32_t kTermAttributes =
    Attribute::NO_LEARNING | Attribute::NO_VARIANTS_EXPANSION |
    Attribute::NO_MODIFICATION | Attribute::DISABLE_RESCORING;

bool CanUseCounts(const ConversionRequest& request) {
  return request.config().learn_rekey_lexicon() &&
         request.config().history_learning_level() != config::Config::NO_HISTORY &&
         request.options().enable_user_history_for_conversion;
}


// Whole physical Roman-token rescue for IT spellings. This does not alter the
// reading, composer, default conversion, or user-defined English exceptions.
struct RawTechnicalCandidate {
  std::string_view spelling;
  bool typo = false;
};
RawTechnicalCandidate RawTechnicalSpelling(const ConversionRequest& request) {
  const auto& config = request.config();
  const auto& composer = request.composer();
  if (!config.enable_english_input_exceptions() ||
      config.preedit_method() != config::Config::ROMAN ||
      config.presentation_mode() ||
      request.request().special_romanji_table() != commands::Request::DEFAULT_TABLE ||
      composer.suppress_language_aware_raw_input() ||
      composer.GetInputMode() != transliteration::HIRAGANA ||
      composer.GetLength() == 0 || composer.GetCursor() != composer.GetLength() ||
      composer.GetQueryForConversion() != request.key() ||
      config.english_input_exceptions_size() > 4096) return {};
  const std::string raw = composer.GetRawString();
  if (raw.size() < 4 || raw.size() > 32 ||
      raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") !=
          std::string::npos) return {};
  const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c; };
  const auto same = [&](std::string_view word) {
    return word.size() == raw.size() &&
           std::equal(raw.begin(), raw.end(), word.begin(),
                      [&](char a, char b) { return lower(a) == lower(b); });
  };
  // A user entry, including disabled or ambiguous ones, supersedes the
  // built-in spelling list. Do not override its explicit choice.
  for (const auto& entry : config.english_input_exceptions()) {
    if (same(entry.input())) return {};
  }
  if (const auto exact = rekey::FindRawTechnicalSpelling(raw); !exact.empty())
    return {exact, false};
  if (!rekey::Policy(config).aggressive_candidates()) return {};
  if(const auto compound=rekey::FindRawTechnicalCompound(raw);!compound.empty()){
    const auto equal=[&](std::string_view a,std::string_view b){
      return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
          [&](char x,char y){return lower(x)==lower(y);});
    };
    for(const auto& entry:config.english_input_exceptions())
      if(same(entry.preferred())||equal(compound,entry.input())||
         equal(compound,entry.preferred()))return {};
    for(const auto& rule:config.rekey_typo_rules())
      if(rule.typed()==request.key())return {};
    return {compound,false};
  }
  const auto fixed = rekey::FindRawTechnicalTypo(raw);
  if (config.rekey_custom_english_typo_candidates()) {
    std::vector<rekey::PersonalRawTechnicalRule> personal;
    personal.reserve(config.english_input_exceptions_size());
    for(const auto& entry:config.english_input_exceptions()) {
      const bool valid=entry.behavior()==config::Config::EnglishInputException::AUTO_ASCII||
                       entry.behavior()==config::Config::EnglishInputException::CANDIDATE_ONLY;
      personal.push_back({entry.input(),entry.preferred(),entry.enabled()&&valid,
                          !entry.system_preset_id().empty()});
    }
    const auto match=rekey::FindPersonalRawTechnicalTypo(raw,personal);
    if(match.blocked)return {};
    if(!match.spelling.empty()) {
      // A different witnessed catalog spelling is still an ambiguity;
      // honor the user's casing only when the target itself agrees.
      if(!fixed.empty()&&(fixed.size()!=match.spelling.size()||
         !std::equal(fixed.begin(),fixed.end(),match.spelling.begin(),
                     [&](char a,char b){return lower(a)==lower(b);})))return {};
      return {match.spelling,true};
    }
  }
  if (fixed.empty()) return {};
  // A user-owned target also has precedence. Do not invent a preferred
  // spelling even if the registered exception is currently disabled.
  for (const auto& entry : config.english_input_exceptions()) {
    const auto word = std::string_view(entry.input());
    if (word.size() == fixed.size() &&
        std::equal(word.begin(), word.end(), fixed.begin(),
                   [&](char a, char b) { return lower(a) == lower(b); })) return {};
  }
  return {fixed, true};
}


std::string RawStructuredTechnicalSpelling(const ConversionRequest& request) {
  const auto& config=request.config();const auto& composer=request.composer();
  if(!config.enable_english_input_exceptions()||!rekey::Policy(config).aggressive_candidates()||
     config.preedit_method()!=config::Config::ROMAN||config.presentation_mode()||
     request.request().special_romanji_table()!=commands::Request::DEFAULT_TABLE||
     composer.suppress_language_aware_raw_input()||composer.GetInputMode()!=transliteration::HIRAGANA||
     composer.GetLength()==0||composer.GetCursor()!=composer.GetLength()||
     composer.GetQueryForConversion()!=request.key()||config.english_input_exceptions_size()>4096)return {};
  const std::string raw=composer.GetRawString();
  auto candidate=rekey::FindRawStructuredTechnicalToken(raw);
  if(candidate.empty())return {};
  const auto equal=[](std::string_view a,std::string_view b){
    auto lower=[](char ch){return ch>='A'&&ch<='Z'?ch+('a'-'A'):ch;};
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
      [&](char x,char y){return lower(x)==lower(y);});
  };
  for(const auto& entry:config.english_input_exceptions())
    if(equal(raw,entry.input())||equal(candidate,entry.input())||
       equal(raw,entry.preferred())||equal(candidate,entry.preferred()))return {};
  for(const auto& rule:config.rekey_typo_rules())
    if(rule.typed()==request.key())return {};
  return candidate;
}

bool AddEmbeddedIT(const ConversionRequest& request, Segments* segments,
                   std::string_view reading) {
  const size_t count = segments->conversion_segments_size();
  if (count == 0 || count > 16 || reading.size() > 384) return false;
  std::vector<rekey::EmbeddedITUnit> units;
  units.reserve(count);
  size_t offset = 0;
  for (const auto& segment : segments->conversion_segments()) {
    if (segment.key().empty() || segment.candidates_size() == 0 ||
        segment.segment_type() != Segment::FREE ||
        offset > reading.size() ||
        !reading.substr(offset).starts_with(std::string_view(segment.key().data(),segment.key().size()))) return false;
    offset += segment.key().size();
    const auto& native = segment.candidate(0);
    bool eligible = native.effective_converted_segment_count() == 1 &&
        native.key == segment.key() &&
        !(native.attributes & (Attribute::USER_DICTIONARY |
            Attribute::COMMAND_CANDIDATE | Attribute::PARTIALLY_KEY_CONSUMED |
            Attribute::NO_MODIFICATION));
    // An explicit personal dictionary or command choice anywhere inside
    // this span takes precedence; never hide it behind a technical guess.
    for (const auto& c : segment.candidates())
      if (c->attributes & (Attribute::USER_DICTIONARY |
                           Attribute::COMMAND_CANDIDATE)) eligible = false;
    bool typo_eligible=eligible&&native.proper_noun_spans.empty()&&
        !(native.attributes&(Attribute::NUMBER | Attribute::NO_LEARNING |
                             Attribute::DISABLE_RESCORING));
    for(const auto& c:segment.candidates())
      if(c->attributes&Attribute::NO_MODIFICATION)typo_eligible=false;
    units.push_back({std::string_view(segment.key().data(),segment.key().size()),native.value,native.content_key,
                     native.content_value,eligible,typo_eligible});
  }
  if (offset != reading.size()) return false;
  // Copy all proposals before inserting any candidate (avoid dangling
  // string_view references to candidate storage).
  bool allow_typo=request.config().use_spelling_correction()&&
      !request.config().presentation_mode()&&
      rekey::Policy(request.config()).aggressive_candidates();
  // Do not compete with an explicit personal reading rule. The existing
  // exact lookup keeps its behavior even when a personal rule exists.
  for(const auto& rule:request.config().rekey_typo_rules())
    if(!rule.typed().empty()&&reading.find(rule.typed())!=std::string_view::npos)allow_typo=false;
  auto matches = rekey::FindEmbeddedIT(units,allow_typo);
  bool raw_embedded=false;
  size_t structured_begin=static_cast<size_t>(-1);
  // Existing ordinary IT suggestions retain priority. Exact structured
  // list items may coexist only when their witnessed spans are disjoint.
  // Exact composer offsets and raw reconstruction must prove every unit.
  const auto& composer=request.composer();
  const auto& config=request.config();
  if(matches.size()<3&&(matches.empty()||allow_typo)&&config.enable_english_input_exceptions()&&
     config.preedit_method()==config::Config::ROMAN&&!config.presentation_mode()&&
     request.request().special_romanji_table()==commands::Request::DEFAULT_TABLE&&
     !composer.suppress_language_aware_raw_input()&&composer.GetInputMode()==transliteration::HIRAGANA&&
     composer.GetLength()>0&&composer.GetCursor()==composer.GetLength()&&
     composer.GetQueryForConversion()==request.key()&&Util::CharsLen(absl::string_view(reading.data(),reading.size()))==composer.GetLength()&&
     config.english_input_exceptions_size()<=4096){
    std::vector<std::string> raw,counted;
    std::vector<bool> content_verified;
    raw.reserve(count);counted.reserve(count);content_verified.reserve(count);
    size_t at=0;std::string combined;
    for(const auto& u:units){
      const size_t n=Util::CharsLen(absl::string_view(u.key.data(),u.key.size()));
      raw.push_back(composer.GetRawSubString(at,n));combined+=raw.back();
      counted.emplace_back();content_verified.push_back(false);
      if(!u.content_key.empty()&&u.key.starts_with(u.content_key)&&u.content_key.size()<u.key.size()){
        const size_t m=Util::CharsLen(absl::string_view(u.content_key.data(),u.content_key.size()));
        if(m>0&&m<n){
          counted.back()=composer.GetRawSubString(at,m);
          const auto tail=composer.GetRawSubString(at+m,n-m);
          content_verified.back()=!counted.back().empty()&&!tail.empty()&&
                                  counted.back()+tail==raw.back();
        }
      }
      at+=n;
    }
    if(combined==composer.GetRawString()&&at==composer.GetLength()){
      std::vector<rekey::EmbeddedRawITUnit> physical;physical.reserve(count);
      for(size_t i=0;i<count;++i){
        auto safe=units[i];
        // The physical path must not compete with proper names, protected
        // native results or any no-modification alternative.
        safe.eligible=safe.eligible&&safe.typo_eligible;
        physical.push_back({safe,raw[i],counted[i],content_verified[i]});
      }
      std::vector<std::string_view> reserved;reserved.reserve(2*config.english_input_exceptions_size());
      for(const auto& entry:config.english_input_exceptions()){
        reserved.push_back(entry.input());reserved.push_back(entry.preferred());
      }
      if(matches.empty()){
        std::vector<rekey::PersonalRawTechnicalRule> personal;
        personal.reserve(config.english_input_exceptions_size());
        for(const auto& entry:config.english_input_exceptions()){
          const bool candidate_only=entry.behavior()==config::Config::EnglishInputException::CANDIDATE_ONLY;
          const bool valid=entry.behavior()==config::Config::EnglishInputException::AUTO_ASCII||candidate_only;
          personal.push_back({entry.input(),entry.preferred(),entry.enabled()&&valid,
                              !entry.system_preset_id().empty(),candidate_only});
        }
        matches=rekey::FindEmbeddedRawIT(physical,reserved,allow_typo,allow_typo,personal,
            allow_typo&&config.rekey_custom_english_typo_candidates(),true);
        raw_embedded=!matches.empty();
      }
      if(matches.size()<3&&allow_typo){
        // Numbers are not eligible for approximate spelling; an exact
        // physical token may retain them, provided native ownership is clear.
        for(size_t i=0;i<count;++i){
          const auto& segment=segments->conversion_segment(i);
          const auto& top=segment.candidate(0);
          auto safe=units[i];
          safe.eligible=safe.eligible&&top.proper_noun_spans.empty()&&
             !(top.attributes&(Attribute::NO_LEARNING|Attribute::DISABLE_RESCORING));
          for(const auto& c:segment.candidates())
            if(c->attributes&Attribute::NO_MODIFICATION)safe.eligible=false;
          physical[i].native=safe;
        }
        structured_begin=matches.size();
        const auto exact=rekey::FindEmbeddedStructuredTechnical(physical,reserved);
        rekey::AppendDisjointStructuredTechnical(matches,exact);
      }
    }
  }
  bool changed = false;
  for (size_t index=0;index<matches.size();++index) {
    const auto& match=matches[index];
    auto* segment = segments->mutable_conversion_segment(match.first);
    bool exists = false;
    size_t position = request.request().rekey_app_style() == 4 ||
                              request.request().rekey_app_style() == 5 ? 1 : 2;
    for (size_t i = 0; i < segment->candidates_size(); ++i) {
      const auto& c = segment->candidate(i);
      if (c.value == match.value &&
          c.effective_converted_segment_count() == match.count) exists = true;
      if (c.attributes & Attribute::NO_MODIFICATION) position = std::max(position,i+1);
    }
    if (exists) continue;
    const auto lid = segment->candidate(0).lid;
    const auto rid = segments->conversion_segment(match.first + match.count - 1).candidate(0).rid;
    const auto cost = segment->candidate(0).cost;
    auto* added = segment->insert_candidate(static_cast<int>(
        std::min(position,segment->candidates_size())));
    if (!added) continue;
    added->key = match.key;
    added->content_key = match.content_key;
    added->value = match.value;
    added->content_value = match.content_value;
    added->converted_segment_count = static_cast<uint32_t>(match.count);
    added->lid = lid;
    added->rid = rid;
    added->cost = cost;
    added->description = index>=structured_begin?"Rekey 技術表記（文中）":raw_embedded?(match.fused_object?"Rekey 英字復元（助詞）":(match.personal_english?(match.typo?"Rekey 英字補正（個人・文中）":"Rekey 英字表記（個人・文中）"):(match.typo?"Rekey 英字補正（文中）":"Rekey 英字復元（文中）"))):
        (match.typo ? "Rekey IT（読み補正）" : "Rekey IT（文中）");
    added->attributes |= kTermAttributes;
    added->ranking_constraints |= RankingConstraint::NO_TOP;
    changed = true;
  }
  return changed;
}

struct Match {
  const rekey::Term* term = nullptr;
  size_t position = 0;
  int count = 0;
};
}  // namespace

int RekeyLexiconRewriter::capability(const ConversionRequest& request) const {
  if (!request.config().enable_rekey_lexicon() ||
      request.request_type() != ConversionRequest::CONVERSION ||
      request.incognito_mode() || request.context().is_private_input() ||
      request.context().input_field_type() != commands::Context::NORMAL ||
      request.composer().GetInputFieldType() != commands::Context::NORMAL ||
      request.options().used_in_predictor_realtime_conversion ||
      request.options().reversible_external_learning ||
      !request.options().enable_user_history_for_conversion ||
      request.options().skip_pending_revert_for_suggestion_learning)
    return NOT_AVAILABLE;
  return CONVERSION;
}

bool RekeyLexiconRewriter::Rewrite(const ConversionRequest& request,
                                   Segments* segments) const {
  if (capability(request) == NOT_AVAILABLE || !segments || segments->resized())
    return false;
  const size_t span = segments->conversion_segments_size();
  if (span == 0 || span > 16) return false;
  const std::string_view reading(request.key().data(), request.key().size());
  const auto terms = rekey::FindTerms(reading);
  const std::string structured=terms.empty()?RawStructuredTechnicalSpelling(request):std::string{};
  const auto technical = terms.empty()&&structured.empty() ? RawTechnicalSpelling(request)
                                      : RawTechnicalCandidate{};
  const std::string_view raw_technical = structured.empty()?technical.spelling:std::string_view(structured);
  if (terms.empty() && raw_technical.empty())
    return AddEmbeddedIT(request, segments, reading);

  // Match the entire typed key, not a prefix, surname or substring. Never
  // merge the original segments. Consume their span only upon selection.
  std::string native;
  size_t offset = 0;
  for (const auto& segment : segments->conversion_segments()) {
    if (segment.key().empty() || segment.candidates_size() == 0 ||
        segment.segment_type() != Segment::FREE ||
        !reading.substr(offset).starts_with(std::string_view(
            segment.key().data(), segment.key().size()))) return false;
    const auto& first = segment.candidate(0);
    if (first.effective_converted_segment_count() != 1 ||
        (first.attributes & (Attribute::USER_DICTIONARY |
                             Attribute::COMMAND_CANDIDATE |
                             Attribute::PARTIALLY_KEY_CONSUMED))) return false;
    offset += segment.key().size();
    native += first.value;
  }
  if (offset != reading.size()) return false;

  Segment* first = segments->mutable_conversion_segment(0);

  if (terms.empty()) {
    if (raw_technical == native) return false;
    // Preserve all user/protected choices and every original segment.
    for (const auto& part : segments->conversion_segments()) {
      for (size_t i = 0; i < part.candidates_size(); ++i) {
        if (part.candidate(i).attributes &
            (Attribute::USER_DICTIONARY | Attribute::NO_MODIFICATION |
             Attribute::COMMAND_CANDIDATE)) return false;
      }
    }
    for (const auto& candidate : first->candidates()) {
      if (candidate->value == raw_technical &&
          candidate->effective_converted_segment_count() == span) return false;
    }
    const auto lid = first->candidate(0).lid;
    const auto rid = first->candidate(0).rid;
    const auto cost = first->candidate(0).cost;
    auto* added = first->insert_candidate(1);
    if (!added) return false;
    added->key.assign(reading);
    added->content_key = added->key;
    added->value.assign(raw_technical);
    added->content_value = added->value;
    added->converted_segment_count = static_cast<uint32_t>(span);
    added->lid = lid;
    added->rid = rid;
    added->cost = cost;
    added->description = !structured.empty()?"Rekey 技術表記":(technical.typo ? "Rekey 英字補正" : "Rekey 英字復元");
    added->attributes |= kTermAttributes;
    added->ranking_constraints |= RankingConstraint::NO_TOP;
    return true;
  }

  std::array<Match, 4> matches;
  size_t size = 0;
  size_t first_free = 1;
  for (const auto& term : terms) {
    if (term.text == native || size == matches.size()) continue;
    bool skip = false;
    for (size_t i = 0; i < first->candidates_size(); ++i) {
      const auto& candidate = first->candidate(i);
      if (candidate.value == term.text &&
          candidate.effective_converted_segment_count() == span) skip = true;
      // Keep explicit user, template and external preferences in place.
      if (candidate.attributes & (Attribute::USER_DICTIONARY |
                                  Attribute::NO_MODIFICATION))
        first_free = i + 1;
    }
    if (skip) continue;
    const int count = term.learnable() && CanUseCounts(request)
        ? store_.Count({request.request().rekey_app_scope(), term.id}) : 0;
    matches[size++] = {&term, rekey::InsertionRank(
        term, request.request().rekey_app_style(), count), count};
  }
  // Small bounded insertion sort. Keep catalog order on ties.
  for (size_t i = 1; i < size; ++i) {
    for (size_t j = i; j > 0; --j) {
      const auto& a = matches[j - 1];
      const auto& b = matches[j];
      if (a.position < b.position ||
          (a.position == b.position && a.count >= b.count)) break;
      std::swap(matches[j - 1], matches[j]);
    }
  }
  bool changed = false;
  for (size_t i = 0; i < size; ++i) {
    const auto& match = matches[i];
    const size_t pos = std::min(first->candidates_size(),
                                std::max(first_free, match.position));
    auto* added = first->insert_candidate(static_cast<int>(pos));
    if (!added) continue;
    const auto& base = first->candidate(0);
    added->key.assign(reading);
    added->content_key = added->key;
    added->value.assign(match.term->text);
    added->content_value = added->value;
    added->converted_segment_count = static_cast<uint32_t>(span);
    added->lid = base.lid;
    added->rid = base.rid;
    added->cost = base.cost;
    added->wcost = base.wcost;
    added->structure_cost = base.structure_cost;
    added->description.assign(rekey::TermLabel(match.term->domain));
    added->attributes |= kTermAttributes;
    added->ranking_constraints |= RankingConstraint::NO_TOP;
    first_free = pos + 1;
    changed = true;
  }
  return changed;
}

void RekeyLexiconRewriter::Finish(const ConversionRequest& request,
                                  const Segments& segments) {
  if (capability(request) == NOT_AVAILABLE || !CanUseCounts(request) ||
      request.config().history_learning_level() != config::Config::DEFAULT_HISTORY ||
      segments.resized() || segments.conversion_segments_size() != 1 ||
      segments.revert_id() == 0) return;
  const auto& segment = segments.conversion_segment(0);
  if (segment.segment_type() != Segment::FIXED_VALUE ||
      segment.candidates_size() == 0) return;
  const auto& chosen = segment.candidate(0);
  // A non-default explicit selection, not a coincidentally matching user
  // dictionary item. NO_LEARNING keeps the reading and surface out of the
  // ordinary Mozc stores; opt-in counts use only a fixed catalog ID.
  if ((chosen.attributes & kTermAttributes) != kTermAttributes ||
      !(chosen.attributes & Attribute::RERANKED) ||
      (chosen.attributes & Attribute::USER_DICTIONARY) ||
      !(chosen.ranking_constraints & RankingConstraint::NO_TOP) ||
      chosen.key != segment.key() || chosen.key != request.key()) return;
  for (const auto& term : rekey::FindTerms(chosen.key)) {
    if (chosen.value == term.text &&
        chosen.description == rekey::TermLabel(term.domain) && term.learnable()) {
      store_.Learn({request.request().rekey_app_scope(), term.id},
                   segments.revert_id());
      return;
    }
  }
}

}  // namespace mozc
