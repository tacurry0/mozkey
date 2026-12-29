// Licensed under the same terms as Mozc.
#include "rewriter/rekey_correction_rewriter.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "absl/strings/string_view.h"
#include "base/util.h"
#include "composer/composer.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/inner_segment.h"
#include "converter/segments.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/dictionary_token.h"
#include "dictionary/pos_matcher.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "request/options.h"
#include "request/rekey_policy.h"
#include "rewriter/rekey_kana.h"
#include "rewriter/rekey_lexicon.h"
#include "rewriter/rekey_tools.h"

namespace mozc {
namespace {

using converter::Attribute;
using dictionary::DictionaryInterface;

class MozcStems final : public rekey::StemDictionary {
 public:
  MozcStems(const DictionaryInterface& dictionary, dictionary::PosMatcher pos,
            ConversionOptions options)
      : dictionary_(dictionary), pos_(pos), options_(options) {
    options_.kana_modifier_insensitive_conversion = false;
    options_.enable_hyphenless_zipcode_alias = false;
  }

  rekey::Stem Lookup(std::string_view reading) const override {
    rekey::StemRanker ranker;
    dictionary::InlineCallback callback;
    callback.OnToken([&](absl::string_view key, absl::string_view actual,
                         const dictionary::Token& token) {
      if (key != reading || actual != reading || token.key != reading) {
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      }
      // The generated "Unknown" rule is 名詞,サ変接続 in
      // data/rules/pos_matcher_rule.def. Never assume a fixed numeric POS ID.
      const bool verbal_noun = pos_.IsUnknown(token.lid) &&
                               pos_.IsUnknown(token.rid) &&
                               token.attributes == dictionary::Token::NONE;
      const bool user = token.attributes & dictionary::Token::USER_DICTIONARY;
      const bool proper = pos_.IsUniqueNoun(token.lid) ||
                          pos_.IsUniqueNoun(token.rid);
      return ranker.Consider(token.value, token.cost, verbal_noun, user, proper)
                 ? DictionaryInterface::Callback::TRAVERSE_CONTINUE
                 : DictionaryInterface::Callback::TRAVERSE_DONE;
    });
    dictionary_.LookupExact(reading, options_, &callback);
    return ranker.Finish();
  }

  bool ConfirmsPrefixedAction(std::string_view reading,
                              std::string_view native_value) const {
    // Some compound actions (e.g. 再+接続) have a noun-prefix left POS
    // and a verbal-noun right POS. This is a stricter native-surface check,
    // not a candidate selection or a relaxation of generic stem repair.
    if (native_value.size() < 6 || native_value.size() > 18 ||
        Util::GetScriptType(native_value) != Util::KANJI) {
      return false;
    }
    size_t seen = 0;
    bool blocked = false;
    bool matched = false;
    dictionary::InlineCallback callback;
    callback.OnToken([&](absl::string_view key, absl::string_view actual,
                         const dictionary::Token& token) {
      if (key != reading || actual != reading || token.key != reading) {
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      }
      if (++seen > 48 ||
          (token.attributes & dictionary::Token::USER_DICTIONARY) ||
          pos_.IsUniqueNoun(token.lid) || pos_.IsUniqueNoun(token.rid)) {
        blocked = true;
        return DictionaryInterface::Callback::TRAVERSE_DONE;
      }
      matched |= token.value == native_value && token.cost <= 4200 &&
                 token.attributes == dictionary::Token::NONE &&
                 pos_.IsNounPrefix(token.lid) && pos_.IsUnknown(token.rid);
      return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
    });
    dictionary_.LookupExact(reading, options_, &callback);
    return matched && !blocked;
  }

 private:
  const DictionaryInterface& dictionary_;
  dictionary::PosMatcher pos_;
  ConversionOptions options_;
};

// Exact common nominal dictionary, not a phonetic lookup or correction.
// All exact entries are observed so known readings and protected names
// cannot be "corrected". The same conservative cost/ambiguity ranker is
// used for ordinary kanji nouns as for action nouns.
class MozcWorkNominals final : public rekey::StemDictionary {
 public:
  MozcWorkNominals(const DictionaryInterface& dictionary,
                   dictionary::PosMatcher pos,ConversionOptions options)
      :dictionary_(dictionary),pos_(pos),options_(options){
    options_.kana_modifier_insensitive_conversion=false;
    options_.enable_hyphenless_zipcode_alias=false;
  }
  rekey::Stem Lookup(std::string_view reading) const override {
    rekey::StemRanker ranker;
    dictionary::InlineCallback callback;
    callback.OnToken([&](absl::string_view key,absl::string_view actual,
                         const dictionary::Token& token){
      if(key!=reading||actual!=reading||token.key!=reading)
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      const bool nominal=pos_.IsRekeyCopulaNominal(token.lid)&&
          pos_.IsRekeyCopulaNominal(token.rid)&&token.lid==token.rid&&
          token.attributes==dictionary::Token::NONE;
      const bool user=token.attributes&dictionary::Token::USER_DICTIONARY;
      const bool proper=pos_.IsUniqueNoun(token.lid)||pos_.IsUniqueNoun(token.rid);
      return ranker.Consider(token.value,token.cost,nominal,user,proper)?
          DictionaryInterface::Callback::TRAVERSE_CONTINUE:
          DictionaryInterface::Callback::TRAVERSE_DONE;
    });
    dictionary_.LookupExact(reading,options_,&callback);
    return ranker.Finish();
  }
 private:
  const DictionaryInterface& dictionary_;
  dictionary::PosMatcher pos_;
  ConversionOptions options_;
};

// Exact independent inner lexical/particle witnesses. Inner segment lengths
// do not include POS, so spelling by itself is never sufficient.
class MozcCollapsedCaseWitness final : public rekey::CollapsedCaseWitness {
 public:
  MozcCollapsedCaseWitness(const DictionaryInterface& dictionary,dictionary::PosMatcher pos,
                           ConversionOptions options):dictionary_(dictionary),pos_(pos),options_(options){
    options_.kana_modifier_insensitive_conversion=false;
    options_.enable_hyphenless_zipcode_alias=false;
  }
  bool Confirms(std::string_view reading,std::string_view surface,rekey::CollapsedCaseRole role) const override {
    size_t seen=0;bool matched=false,blocked=false;
    auto suitable=[&](uint16_t id){
      switch(role){
        case rekey::CollapsedCaseRole::kNominal:return pos_.IsRekeyCopulaNominal(id);
        case rekey::CollapsedCaseRole::kParticle:return pos_.IsAdverbSegmentSuffix(id)||pos_.IsAcceptableParticleAtBeginOfSegment(id);
        case rekey::CollapsedCaseRole::kConnective:return pos_.IsFunctional(id);
        case rekey::CollapsedCaseRole::kPredicate:return pos_.IsUnknown(id)||pos_.IsRekeyDesireVerbStem(id)||pos_.IsRekeyTeVerbStem(id)||pos_.IsRekeyTerminalVerb(id);
      }
      return false;
    };
    dictionary::InlineCallback callback;
    callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
      if(++seen>48){blocked=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
      if(key!=reading||actual!=reading||token.key!=reading)return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      if((token.attributes&dictionary::Token::USER_DICTIONARY)||
         (token.value==surface&&(pos_.IsUniqueNoun(token.lid)||pos_.IsUniqueNoun(token.rid)))){
        blocked=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
      }
      if(token.value!=surface)return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      if(token.attributes==dictionary::Token::NONE&&token.lid==token.rid&&suitable(token.lid))matched=true;
      else if(role!=rekey::CollapsedCaseRole::kParticle&&role!=rekey::CollapsedCaseRole::kConnective){blocked=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
      return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
    });
    dictionary_.LookupExact(reading,options_,&callback);
    return matched&&!blocked;
  }
 private:
  const DictionaryInterface& dictionary_;
  dictionary::PosMatcher pos_;
  ConversionOptions options_;
};

// A completed, independently converted sentence mark is not part of the
// lexical repair. Only exact unchanged Japanese terminal marks are admitted;
// never inspect or alter surrounding text or punctuation inside a clause.
bool TerminalMark(const Segment& segment,
                  const dictionary::PosMatcher& pos,bool allow_comma=false) {
  if(segment.segment_type()!=Segment::FREE||segment.candidates_size()==0)return false;
  const auto& top=segment.candidate(0);
  constexpr uint32_t protected_attrs=Attribute::USER_DICTIONARY|
      Attribute::NO_MODIFICATION|Attribute::COMMAND_CANDIDATE|
      Attribute::DISABLE_RESCORING|Attribute::PARTIALLY_KEY_CONSUMED|
      Attribute::NO_LEARNING|Attribute::NUMBER|Attribute::ENGLISH;
  if((top.attributes&protected_attrs)||!top.proper_noun_spans.empty()||
      pos.IsUniqueNoun(top.lid)||pos.IsUniqueNoun(top.rid)||
      top.effective_converted_segment_count()!=1||top.key!=segment.key()||
      top.value!=segment.key())return false;
  if(segment.key()!="。"&&segment.key()!="！"&&segment.key()!="？"&&
      !(allow_comma&&segment.key()=="、"))return false;
  for(size_t i=1;i<segment.candidates_size();++i)
    if(segment.candidate(i).attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION))return false;
  return true;
}

bool SafeTop(const converter::Candidate& candidate,
             const dictionary::PosMatcher& pos) {
  constexpr uint32_t mask = Attribute::USER_DICTIONARY |
                            Attribute::NO_MODIFICATION |
                            Attribute::COMMAND_CANDIDATE |
                            Attribute::DISABLE_RESCORING |
                            Attribute::PARTIALLY_KEY_CONSUMED |
                            Attribute::NO_LEARNING | Attribute::NUMBER;
  if ((candidate.attributes & mask) || !candidate.proper_noun_spans.empty() ||
      pos.IsUniqueNoun(candidate.lid) || pos.IsUniqueNoun(candidate.rid) ||
      candidate.effective_converted_segment_count() != 1 ||
      candidate.value.empty() || candidate.value.size() > 192 ||
      !Util::IsValidUtf8(candidate.value)) {
    return false;
  }
  for (ConstChar32Iterator it(candidate.value); !it.Done(); it.Next()) {
    const auto type = Util::GetScriptType(it.Get());
    if (type != Util::HIRAGANA && type != Util::KATAKANA &&
        type != Util::KANJI) {
      return false;
    }
  }
  return true;
}

// This one outer segment is a real-time conversion result with validated
// inner boundaries. Look up only the independent lexical unit immediately
// before the raw auxiliary tail; the outer candidate's lid may belong to a
// subject/object instead. Existing native flags must not be guessed.
std::optional<rekey::Suggestion> RepairCollapsedTop(
    const converter::Candidate& top,std::string_view reading,
    const DictionaryInterface& dictionary,dictionary::PosMatcher pos,
    ConversionOptions options,std::pair<size_t,size_t> mixed_prefix={},bool allow_raw_grammar=true){
  if(top.key!=reading||top.inner_segment_boundary.size()<2||
     top.inner_segment_boundary.size()>rekey::kShortClauseUnits)return std::nullopt;
  size_t ka=0,va=0;
  std::vector<rekey::CollapsedGrammarUnit> units;
  for(auto encoded:top.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
       len.content_value_len>len.value_len||ka+len.key_len>top.key.size()||
       va+len.value_len>top.value.size())return std::nullopt;
    const auto key=std::string_view(top.key).substr(ka,len.key_len);
    const auto value=std::string_view(top.value).substr(va,len.value_len);
    const auto ck=key.substr(0,len.content_key_len),cv=value.substr(0,len.content_value_len);
    if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
       (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv))||
       ck.empty()!=cv.empty()||(ck.empty()&&key!=value))return std::nullopt;
    units.push_back({key,value,ck,cv,0,!mixed_prefix.first&&!mixed_prefix.second});ka+=len.key_len;va+=len.value_len;
  }
  if(ka!=top.key.size()||va!=top.value.size())return std::nullopt;
  // This function is entered only for maximum explicit conversion. The
  // mixed prefix was independently validated by the dedicated caller.
  // Repeated actions may have both copies merged into the outer segment:
  // look up only the actual equal inner lexical pair, never every word.
  if((!mixed_prefix.first&&!mixed_prefix.second&&Util::GetScriptType(reading)==Util::HIRAGANA)||
     (mixed_prefix.first&&mixed_prefix.second)){
    size_t k=0,v=0,start=0;
    while(start<units.size()&&(k<mixed_prefix.first||v<mixed_prefix.second)){
      k+=units[start].reading.size();v+=units[start].surface.size();++start;
    }
    if(k==mixed_prefix.first&&v==mixed_prefix.second&&start<units.size()){
      const MozcStems stems(dictionary,pos,options);
      const MozcCollapsedCaseWitness cases(dictionary,pos,options);
      const auto suffix_units=std::span<const rekey::CollapsedGrammarUnit>(units).subspan(start);
      const auto native_suffix=std::string_view(top.value).substr(v);
      auto duplicate=rekey::RepairCollapsedRepeatedAction(reading.substr(k),native_suffix,suffix_units,stems);
      auto phrase=rekey::RepairCollapsedRepeatedCasePhrase(reading.substr(k),native_suffix,suffix_units,cases);
      auto particle=rekey::RepairCollapsedDuplicateParticle(reading.substr(k),native_suffix,suffix_units,cases,
          !mixed_prefix.first&&!mixed_prefix.second&&Util::GetScriptType(reading)==Util::HIRAGANA);
      if(duplicate&&phrase&&duplicate->value!=phrase->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(phrase);
      if(duplicate&&particle&&duplicate->value!=particle->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(particle);
      auto connective=rekey::RepairCollapsedDuplicateConnective(reading.substr(k),native_suffix,suffix_units,cases);
      if(duplicate&&connective&&duplicate->value!=connective->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(connective);
      const bool ordinary_preview=!mixed_prefix.first&&!mixed_prefix.second&&
          Util::GetScriptType(reading)==Util::HIRAGANA;
      auto procedural=rekey::RepairNativeProceduralTail(reading.substr(k),native_suffix,suffix_units,stems,&cases,ordinary_preview);
      auto actions=ordinary_preview?rekey::RepairNativeProcedureWorkActions(reading.substr(k),native_suffix,suffix_units,stems,cases,true):std::nullopt;
      if(procedural&&actions&&actions->compatible_partial_repair==procedural->value)procedural.reset();
      auto internal_procedure=rekey::RepairNativeProcedureConnectors(
          reading.substr(k),native_suffix,suffix_units,stems,cases,ordinary_preview);
      if(procedural&&internal_procedure&&internal_procedure->compatible_partial_repair==procedural->value)procedural.reset();
      if(duplicate&&procedural&&duplicate->value!=procedural->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(procedural);
      else if(procedural&&(!procedural->reversible_live_preview||
          duplicate->live_preview_required_prefix!=procedural->live_preview_required_prefix)){
        duplicate->reversible_live_preview=false;
        duplicate->live_preview_required_prefix.clear();
      }
      if(duplicate&&internal_procedure&&duplicate->value!=internal_procedure->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(internal_procedure);
      else if(internal_procedure&&(!internal_procedure->reversible_live_preview||
          duplicate->live_preview_required_prefix!=internal_procedure->live_preview_required_prefix)){
        duplicate->reversible_live_preview=false;
        duplicate->live_preview_required_prefix.clear();
      }
      const MozcWorkNominals nouns(dictionary,pos,options);
      auto object=ordinary_preview?rekey::RepairCollapsedWorkObject(reading.substr(k),native_suffix,suffix_units,nouns,stems,cases,true):std::nullopt;
      if(duplicate&&object&&duplicate->value!=object->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(object);
      else if(object&&(!object->reversible_live_preview||
          duplicate->live_preview_required_prefix!=object->live_preview_required_prefix)){
        duplicate->reversible_live_preview=false;
        duplicate->live_preview_required_prefix.clear();
      }
      auto action=ordinary_preview?rekey::RepairCollapsedWorkAction(reading.substr(k),native_suffix,suffix_units,stems,cases,true):std::nullopt;
      if(action&&actions&&actions->compatible_partial_repair==action->value)action.reset();
      if(duplicate&&action&&duplicate->value!=action->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(action);
      else if(action&&(!action->reversible_live_preview||
          duplicate->live_preview_required_prefix!=action->live_preview_required_prefix)){
        duplicate->reversible_live_preview=false;
        duplicate->live_preview_required_prefix.clear();
      }
      if(duplicate&&actions&&duplicate->value!=actions->value)return std::nullopt;
      if(!duplicate)duplicate=std::move(actions);
      else if(actions&&(!actions->reversible_live_preview||
          duplicate->live_preview_required_prefix!=actions->live_preview_required_prefix)){
        duplicate->reversible_live_preview=false;duplicate->live_preview_required_prefix.clear();
      }
      auto compound=ordinary_preview?rekey::RepairCollapsedObjectAndAction(reading.substr(k),native_suffix,suffix_units,nouns,stems,cases):std::nullopt;
      if(duplicate&&compound&&duplicate->value!=compound->value)return std::nullopt;
      if(compound)duplicate=std::move(compound); // always explicit, even if same surface
      if(duplicate&&v+duplicate->value.size()<=rekey::kShortClauseSurfaceBytes){
        duplicate->value=std::string(top.value.substr(0,v))+duplicate->value;
        return duplicate;
      }
    }
  }
  // The independently witnessed mixed prefix also admits complete repeated
  // lexical phrases with the finite ending attached to the last inner unit.
  // Do not broaden the older raw auxiliary-tail lane when that witness fails.
  if(!allow_raw_grammar)return std::nullopt;
  size_t end=units.size();
  while(end>0&&units[end-1].reading==units[end-1].surface&&
      Util::GetScriptType(units[end-1].reading)==Util::HIRAGANA)--end;
  if(end==0||end==units.size())return std::nullopt;
  auto& stem=units[end-1];
  if(stem.content_reading.size()<6||stem.content_surface.empty()||
     stem.content_reading==stem.content_surface||
     Util::GetScriptType(stem.content_reading)!=Util::HIRAGANA)return std::nullopt;
  options.kana_modifier_insensitive_conversion=false;
  options.enable_hyphenless_zipcode_alias=false;
  // Both ordinary Japanese and independently verified mixed prefixes
  // can use collapsed grammar. The inner unit has lengths, not POS IDs:
  // require an independent conjugated verb token AND the exact connective.
  const bool native_grammar_context=(mixed_prefix.first&&mixed_prefix.second)||
      (!mixed_prefix.first&&!mixed_prefix.second&&Util::GetScriptType(reading)==Util::HIRAGANA);
  std::string_view connective;
  auto known_connector=[](std::string_view v){
    return v=="て"||v=="で"||v=="た"||v=="だ"||v=="ば";
  };
  if(native_grammar_context){
    const auto rk=stem.reading.substr(stem.content_reading.size());
    const auto rv=stem.surface.substr(stem.content_surface.size());
    if(rk==rv&&known_connector(rk))connective=rk;
    else if(rk.empty()&&rv.empty()&&end+1<units.size()){
      const auto& next=units[end];
      if(next.reading==next.surface&&known_connector(next.reading)&&
         (next.content_reading.empty()||
          (next.content_reading==next.reading&&next.content_surface==next.surface)))
        connective=next.reading;
    }
  }
  bool connective_dictionary=false;
  if(!connective.empty()){
    size_t connector_seen=0;bool exhausted=false;
    dictionary::InlineCallback connector_callback;
    connector_callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
      if(++connector_seen>96){exhausted=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
      if(key==connective&&actual==connective&&token.key==connective&&token.value==connective&&
         (token.attributes&dictionary::Token::USER_DICTIONARY)){
        exhausted=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
      }
      if(key==connective&&actual==connective&&token.key==connective&&token.value==connective&&
         token.attributes==dictionary::Token::NONE&&
         (connective=="て"?(pos.IsTeSuffix(token.lid)&&pos.IsTeSuffix(token.rid)):
          connective=="で"?(pos.IsVerbSuffix(token.lid)&&pos.IsVerbSuffix(token.rid)):
          connective=="ば"?(pos.IsRekeyConditionalMarker(token.lid)&&pos.IsRekeyConditionalMarker(token.rid)):
            (pos.IsRekeyPastMarker(token.lid)&&pos.IsRekeyPastMarker(token.rid))))
        connective_dictionary=true;
      return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
    });
    dictionary.LookupExact(connective,options,&connector_callback);
    connective_dictionary=connective_dictionary&&!exhausted;
  }
  // After the exact te/de connector, require a separately witnessed
  // grammatical auxiliary. A fused raw reading is not a boundary.
  bool aspect_dictionary=false;
  if(connective_dictionary&&(connective=="て"||connective=="で")){
    const bool attached=stem.reading.substr(stem.content_reading.size())==connective;
    const size_t index=end+(attached?0:1);
    if(index+1<units.size()){
      const auto& aux=units[index];
      const rekey::NativeTeUnit witness{aux.reading,aux.surface,aux.reading,aux.surface};
      if(aux.reading==aux.surface&&
         (aux.content_reading.empty()||(aux.content_reading==aux.reading&&aux.content_surface==aux.surface))&&
         rekey::NativeAspectBoundary(witness,true,true,false,true,false)){
        bool matched=false,uncertain=false;size_t aux_seen=0;
        dictionary::InlineCallback aux_callback;
        aux_callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
          if(++aux_seen>96){uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
          if(key!=aux.reading||actual!=aux.reading||token.key!=aux.reading||token.value!=aux.surface)
            return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
          if(token.attributes&dictionary::Token::USER_DICTIONARY){
            uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
          }
          if(token.attributes==dictionary::Token::NONE&&
             pos.IsRekeyAspectAuxiliary(token.lid)&&pos.IsRekeyAspectAuxiliary(token.rid))
            matched=true;
          return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
        });
        dictionary.LookupExact(aux.reading,options,&aux_callback);
        aspect_dictionary=matched&&!uncertain;
      }
    }
  }
  // The generic godan -い form alone cannot distinguish -く and -ぐ.
  // Resolve both terminal forms by their exact reading AND converted surface
  // before the independent stem lookup, without a recursive callback.
  auto i_stem_evidence=rekey_tools::IStemVoicing::kUnknown;
  if(connective_dictionary&&connective!="ば"&&
     stem.content_reading.ends_with("い")&&stem.content_surface.ends_with("い")&&
     stem.content_reading.size()>=6&&stem.content_surface.size()>=6){
    enum class Terminal { kAbsent,kExact,kUncertain };
    const std::string reading_root(stem.content_reading.substr(0,stem.content_reading.size()-3));
    const std::string surface_root(stem.content_surface.substr(0,stem.content_surface.size()-3));
    auto terminal=[&](std::string_view ending){
      const std::string reading=reading_root+std::string(ending);
      const std::string surface=surface_root+std::string(ending);
      size_t count=0;bool matched=false,uncertain=false;
      dictionary::InlineCallback probe;
      probe.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
        if(++count>96){uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
        if(key!=reading||actual!=reading||token.key!=reading||token.value!=surface)
          return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
        if(token.attributes&dictionary::Token::USER_DICTIONARY){
          uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
        }
        if(token.attributes==dictionary::Token::NONE&&
           pos.IsRekeyTerminalVerb(token.lid)&&pos.IsRekeyTerminalVerb(token.rid)&&
           !pos.IsUniqueNoun(token.lid)&&!pos.IsUniqueNoun(token.rid))matched=true;
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      });
      dictionary.LookupExact(reading,options,&probe);
      return uncertain?Terminal::kUncertain:matched?Terminal::kExact:Terminal::kAbsent;
    };
    const auto plain=terminal("く"),voiced=terminal("ぐ");
    if(plain==Terminal::kExact&&voiced==Terminal::kAbsent)
      i_stem_evidence=rekey_tools::IStemVoicing::kUnvoiced;
    else if(voiced==Terminal::kExact&&plain==Terminal::kAbsent)
      i_stem_evidence=rekey_tools::IStemVoicing::kVoiced;
  }
  // A split honorific お must be an independently witnessed native
  // prefix, not merely the same kana at the end of an earlier word.
  bool honorific_prefix=false;
  if(native_grammar_context&&end>=2){
    const auto& prefix=units[end-2];
    if(prefix.reading=="お"&&prefix.surface=="お"&&
       (prefix.content_reading.empty()||
        (prefix.content_reading==prefix.reading&&prefix.content_surface==prefix.surface))){
      size_t prefix_seen=0;bool uncertain=false,matched=false;
      dictionary::InlineCallback prefix_callback;
      prefix_callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
        if(++prefix_seen>96){uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
        if(key!="お"||actual!="お"||token.key!="お"||token.value!="お")
          return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
        if(token.attributes&dictionary::Token::USER_DICTIONARY){
          uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
        }
        if(token.attributes==dictionary::Token::NONE&&
           pos.IsWeakCompoundVerbPrefix(token.lid)&&pos.IsWeakCompoundVerbPrefix(token.rid))
          matched=true;
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      });
      dictionary.LookupExact("お",options,&prefix_callback);
      honorific_prefix=matched&&!uncertain;
    }
  }
  // A common collapsed unit is お読み / お待ち rather than separate
  // お + stem. Require both the exact fused native prefix/renyo token and
  // the exact independent stem with that same verb POS. Ordinary noun
  // homographs of the independent stem are not evidence; the fused token
  // disambiguates them. Reject protected or conflicting fused entries.
  bool merged_honorific=false;
  if(native_grammar_context&&
     stem.content_reading.starts_with("お")&&stem.content_surface.starts_with("お")){
    const rekey::NativeTeUnit witness{stem.reading,stem.surface,stem.content_reading,
        stem.content_surface,true,true};
    if(rekey::NativeHonorificVerbBoundary(witness,true,false)){
      size_t merged_seen=0;bool uncertain=false;
      std::optional<uint16_t> right;
      dictionary::InlineCallback merged_callback;
      merged_callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
        if(++merged_seen>96){uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
        if(key!=stem.content_reading||actual!=stem.content_reading||
           token.key!=stem.content_reading||token.value!=stem.content_surface)
          return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
        if(token.attributes!=dictionary::Token::NONE||
           !pos.IsWeakCompoundVerbPrefix(token.lid)||
           !pos.IsRekeyDesireVerbStem(token.rid)||
           (right&&*right!=token.rid)){
          uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
        }
        right=token.rid;
        return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
      });
      dictionary.LookupExact(stem.content_reading,options,&merged_callback);
      if(right&&!uncertain){
        const auto raw=stem.content_reading.substr(std::string_view("お").size());
        const auto surface=stem.content_surface.substr(std::string_view("お").size());
        size_t count=0;bool matched=false;
        dictionary::InlineCallback base_callback;
        base_callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
          if(++count>96){uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
          if(key!=raw||actual!=raw||token.key!=raw||token.value!=surface)
            return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
          if(token.attributes!=dictionary::Token::NONE){
            uncertain=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
          }
          if(token.lid==*right&&token.rid==*right)matched=true;
          return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
        });
        dictionary.LookupExact(raw,options,&base_callback);
        merged_honorific=matched&&!uncertain;
      }
    }
  }
  size_t seen=0;bool ambiguous=false;std::optional<uint32_t> flags;
  dictionary::InlineCallback callback;
  callback.OnToken([&](absl::string_view key,absl::string_view actual,const dictionary::Token& token){
    if(++seen>96){ambiguous=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
    if(key!=stem.content_reading||actual!=stem.content_reading||token.key!=stem.content_reading||token.value!=stem.content_surface)
      return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
    if(token.attributes!=dictionary::Token::NONE||token.lid!=token.rid||
       pos.IsUniqueNoun(token.lid)||pos.IsUniqueNoun(token.rid)){
      ambiguous=true;return DictionaryInterface::Callback::TRAVERSE_DONE;
    }
    uint32_t f=0;
    if(connective_dictionary&&(connective=="て"||connective=="で")&&pos.IsRekeyTeVerbStem(token.lid)){
      // Preserve the typed connector. Generic -い stems require the
      // independent unambiguous terminal evidence checked above.
      const auto voiced=rekey_tools::StemConnectorVoicing(stem.content_reading,
          pos.IsRekeyTeGenericTaStem(token.lid),i_stem_evidence);
      if(voiced&&*voiced==(connective=="で")){
        f|=rekey::kClauseTe;
        if(aspect_dictionary)f|=rekey::kClauseAspect;
      }
    }
    // Only explicit mixed clauses with both dictionary witnesses. Retain
    // the typed past or conditional marker; never synthesize a conjugation.
    if(connective_dictionary&&(connective=="た"||connective=="だ")&&
       pos.IsRekeyPastStem(token.lid)&&pos.IsRekeyTeVerbStem(token.lid)){
      const auto voiced=rekey_tools::StemConnectorVoicing(stem.content_reading,
          pos.IsRekeyTeGenericTaStem(token.lid),i_stem_evidence);
      if(voiced&&*voiced==(connective=="だ"))f|=rekey::kClausePast;
    }
    // A native -かった predicate requires the independent past stem and
    // exact た marker. No typed voicing change is inferred.
    if(connective_dictionary&&connective=="た"&&pos.IsRekeyPastStem(token.lid)&&
       stem.content_reading.ends_with("かっ")&&stem.content_surface.ends_with("かっ"))
      f|=rekey::kClausePast;
    // An unchanged ordinary native noun can anchor a formal report ending.
    // Require the entire ordinary nominal lexical unit in either context.
    if(native_grammar_context){
      const rekey::NativeTeUnit nominal{stem.reading,stem.surface,stem.content_reading,stem.content_surface};
      if(rekey::NativeCopulaBoundary(nominal,pos.IsRekeyCopulaNominal(token.lid),
          pos.IsRekeyCopulaNominal(token.rid)))f|=rekey::kClauseCopula;
      if(rekey::NativeCopulaBoundary(nominal,pos.IsContentNoun(token.lid),
          pos.IsContentNoun(token.rid)))f|=rekey::kClauseNounReport;
    }
    if(connective_dictionary&&connective=="ば"&&pos.IsRekeyConditionalStem(token.lid))
      f|=rekey::kClauseConditional;
    if(pos.IsRekeyDesireVerbStem(token.lid))f|=rekey::kClausePolite|rekey::kClauseDesire;
    if(honorific_prefix&&pos.IsRekeyDesireVerbStem(token.lid)&&
       pos.IsRekeyDesireVerbStem(token.rid)){
      const rekey::NativeTeUnit witness{stem.reading,stem.surface,stem.content_reading,stem.content_surface,true,true};
      if(rekey::NativeHonorificVerbBoundary(witness,false,true))f|=rekey::kClauseHonorific;
    }
    if(pos.IsRekeyNegativeVerbStem(token.lid))f|=rekey::kClauseNegative;
    if(pos.IsRekeyTerminalVerb(token.lid))f|=rekey::kClauseTerminal;
    if(pos.IsRekeyTerminalAdjective(token.lid))f|=rekey::kClauseAdjective;
    if(pos.IsRekeyContinuativeAdjective(token.lid))f|=rekey::kClauseAdjectiveKu;
    if(flags&&*flags!=f){ambiguous=true;return DictionaryInterface::Callback::TRAVERSE_DONE;}
    flags=f;return DictionaryInterface::Callback::TRAVERSE_CONTINUE;
  });
  if(merged_honorific)flags=rekey::kClauseMergedHonorific;
  else dictionary.LookupExact(stem.content_reading,options,&callback);
  if(ambiguous||!flags||!*flags)return std::nullopt;
  stem.flags=*flags;
  if(!mixed_prefix.first&&!mixed_prefix.second)
    return rekey::RepairCollapsedNativeGrammar(reading,top.value,units,
        Util::GetScriptType(reading)==Util::HIRAGANA,true);
  // The mixed prefix was independently validated beforehand. Give the
  // original grammar repair only the ordinary Japanese suffix; a known
  // technical reading may contain ー, which is not an ordinary verb kana.
  size_t k=0,v=0,start=0;
  while(start<end-1&&(k<mixed_prefix.first||v<mixed_prefix.second)){
    k+=units[start].reading.size();v+=units[start].surface.size();++start;
  }
  if(k!=mixed_prefix.first||v!=mixed_prefix.second||start>=end)return std::nullopt;
  auto repaired=rekey::RepairCollapsedNativeGrammar(reading.substr(k),std::string_view(top.value).substr(v),
      std::span<const rekey::CollapsedGrammarUnit>(units).subspan(start),false,true);
  if(!repaired||v+repaired->value.size()>rekey::kShortClauseSurfaceBytes)return std::nullopt;
  repaired->value=std::string(top.value.substr(0,v))+repaired->value;
  repaired->reversible_live_preview=false;
  return repaired;
}

// Separate strongest explicit conversion lane. Never weaken SafeTop or
// allow a mixed form to participate in the ordinary whole-reading rules.
// Independent outer segments may themselves contain collapsed native
// boundaries. Flatten only the verified actual lengths, not guessed kana
// boundaries, so the same dictionary-proven grammar applies across them.
std::optional<rekey::Suggestion> RepairNativeMultiBoundary(
    const Segments& segments,size_t last,std::string_view reading,
    const DictionaryInterface& dictionary,dictionary::PosMatcher pos,
    ConversionOptions options,bool prediction=false,bool connectors_only=false){
  if((last==0&&!prediction&&!connectors_only)||last>=rekey::kShortClauseUnits||Util::GetScriptType(reading)!=Util::HIRAGANA)
    return std::nullopt;
  std::vector<rekey::CollapsedGrammarUnit> units;
  std::string native,keys;
  auto append=[&](std::string_view key,std::string_view value,std::string_view ck,std::string_view cv,bool exact_inner=false){
    if(units.size()>=rekey::kShortClauseUnits||key.empty()||value.empty()||
       !Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||ck.empty()!=cv.empty()||
       (!ck.empty()&&(!Util::IsValidUtf8(ck)||!Util::IsValidUtf8(cv)))||
       !key.starts_with(ck)||!value.starts_with(cv)||(ck.empty()&&key!=value))return false;
    units.push_back({key,value,ck,cv,0,exact_inner});
    return true;
  };
  for(size_t i=0;i<=last;++i){
    const auto& part=segments.conversion_segment(i);
    if(part.segment_type()!=Segment::FREE||part.candidates_size()==0||
       !SafeTop(part.candidate(0),pos))return std::nullopt;
    for(const auto& candidate:part.candidates())
      if(candidate->attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION|Attribute::COMMAND_CANDIDATE))
        return std::nullopt;
    const auto& top=part.candidate(0);
    if(top.key!=part.key())return std::nullopt;
    keys+=top.key;native+=top.value;
    if(keys.size()>rekey::kShortClauseReadingBytes||native.size()>rekey::kShortClauseSurfaceBytes)return std::nullopt;
    if(top.inner_segment_boundary.empty()){
      if(!append(top.key,top.value,top.content_key,top.content_value))return std::nullopt;
      continue;
    }
    size_t ka=0,va=0;
    for(auto encoded:top.inner_segment_boundary){
      const auto len=converter::DecodeLengths(encoded);
      if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
         len.content_value_len>len.value_len||ka+len.key_len>top.key.size()||
         va+len.value_len>top.value.size())return std::nullopt;
      const auto key=std::string_view(top.key).substr(ka,len.key_len);
      const auto value=std::string_view(top.value).substr(va,len.value_len);
      if(!append(key,value,key.substr(0,len.content_key_len),value.substr(0,len.content_value_len),true))return std::nullopt;
      ka+=len.key_len;va+=len.value_len;
    }
    if(ka!=top.key.size()||va!=top.value.size())return std::nullopt;
  }
  if(keys!=reading)return std::nullopt;
  const MozcStems stems(dictionary,pos,options);
  const MozcCollapsedCaseWitness witness(dictionary,pos,options);
  if(prediction){
    auto completion=rekey::PredictNativeCaseCompletion(reading,native,units,stems,witness);
    if(!completion&&units.size()>=2)completion=rekey::PredictNativeActionCompletion(reading,native,stems,true);
    return completion;
  }
  if(connectors_only){
    auto connectors=rekey::RepairNativeProcedureConnectors(reading,native,units,stems,witness,true);
    auto actions=rekey::RepairNativeProcedureWorkActions(reading,native,units,stems,witness,last==0);
    auto final_action=rekey::RepairCollapsedWorkAction(reading,native,units,stems,witness,last==0);
    // A generic after-object suggestion can already correct only the last
    // segment. Prefer the independently decoded native case/action window
    // when it agrees, not an unexplained fallback to the narrower lane.
    // An independently verified complete multi-action repair supersedes its
    // own compatible final-only alternative. Other disagreements hold.
    if(final_action&&actions&&actions->compatible_partial_repair==final_action->value)final_action.reset();
    std::optional<rekey::Suggestion> selected;
    bool conflict=false;
    auto offer=[&](std::optional<rekey::Suggestion> value){
      if(!value)return;
      if(selected&&selected->value!=value->value){conflict=true;return;}
      if(!selected)selected=std::move(value);
      else if(!value->reversible_live_preview||
              selected->live_preview_required_prefix!=value->live_preview_required_prefix){
        selected->reversible_live_preview=false;
        selected->live_preview_required_prefix.clear();
      }
    };
    const MozcWorkNominals nouns(dictionary,pos,options);
    auto compound=rekey::RepairCollapsedObjectAndAction(reading,native,units,nouns,stems,witness);
    offer(std::move(compound));
    offer(std::move(connectors));offer(std::move(actions));offer(std::move(final_action));
    return conflict?std::nullopt:std::move(selected);
  }
  const MozcWorkNominals nouns(dictionary,pos,options);
  return rekey::RepairNativeBoundaryWindow(reading,native,units,stems,witness,&nouns);
}

// Predict a productive work phrase after an exact native IT/Web context.
// Preserve all authored term spellings and all earlier outer segments. The
// normal prediction path never consumes more than the final outer segment.
bool TryMixedNativePrediction(const ConversionRequest& request,Segments* segments,
    const DictionaryInterface& dictionary,dictionary::PosMatcher pos){
  if(request.request_type()==ConversionRequest::CONVERSION||
     !rekey::Policy(request.config()).aggressive_candidates()||
     !request.config().enable_rekey_lexicon()||request.request().rekey_app_style()==2||
     segments->conversion_segments_size()>rekey::kShortClauseUnits||
     !rekey_tools::InlineReading(request.key()))return false;
  bool has_technical=false;
  for(size_t i=0;i<segments->conversion_segments_size();++i){
    const auto& part=segments->conversion_segment(i);
    if(part.candidates_size()&&rekey_tools::InlineNativeHasTechnicalAscii(part.candidate(0).value)){
      has_technical=true;break;
    }
  }
  if(!has_technical)return false;
  constexpr uint32_t blocked=Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION|
      Attribute::COMMAND_CANDIDATE|Attribute::DISABLE_RESCORING|
      Attribute::PARTIALLY_KEY_CONSUMED|Attribute::NO_LEARNING|Attribute::NUMBER;
  std::string key,native;
  std::vector<rekey_tools::InlineNativeUnit> units;
  const size_t last=segments->conversion_segments_size()-1;
  size_t outer_prefix=0;
  for(size_t i=0;i<=last;++i){
    const auto& part=segments->conversion_segment(i);
    if(part.segment_type()!=Segment::FREE||part.candidates_size()==0)return false;
    const auto& top=part.candidate(0);
    if((top.attributes&blocked)||!top.proper_noun_spans.empty()||
       pos.IsUniqueNoun(top.lid)||pos.IsUniqueNoun(top.rid)||
       top.effective_converted_segment_count()!=1||top.key!=part.key()||
       !Util::IsValidUtf8(top.key)||!Util::IsValidUtf8(top.value))return false;
    for(const auto& candidate:part.candidates())
      if(candidate->attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION|Attribute::COMMAND_CANDIDATE))return false;
    for(ConstChar32Iterator it(top.value);!it.Done();it.Next()){
      const auto cp=it.Get();
      if((cp>=0x41&&cp<=0x5a)||(cp>=0x61&&cp<=0x7a)||(cp>=0x30&&cp<=0x39)||cp==0x20)continue;
      const auto script=Util::GetScriptType(cp);
      if(script!=Util::HIRAGANA&&script!=Util::KATAKANA&&script!=Util::KANJI)return false;
    }
    auto add=[&](std::string_view k,std::string_view v,std::string_view ck,std::string_view cv){
      if(units.size()>=rekey::kShortClauseUnits||k.empty()||v.empty()||
         !Util::IsValidUtf8(k)||!Util::IsValidUtf8(v)||ck.empty()!=cv.empty()||
         (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv))||!k.starts_with(ck)||!v.starts_with(cv))return false;
      if(ck.empty()){if(k!=v)return false;ck=k;cv=v;}
      units.push_back({k,v,ck,cv});return true;
    };
    if(top.inner_segment_boundary.empty()){
      if(!add(top.key,top.value,top.content_key,top.content_value))return false;
    }else{
      size_t ka=0,va=0;
      for(auto encoded:top.inner_segment_boundary){
        const auto len=converter::DecodeLengths(encoded);
        if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
           len.content_value_len>len.value_len||ka+len.key_len>top.key.size()||
           va+len.value_len>top.value.size())return false;
        const auto k=std::string_view(top.key).substr(ka,len.key_len),v=std::string_view(top.value).substr(va,len.value_len);
        if(!add(k,v,k.substr(0,len.content_key_len),v.substr(0,len.content_value_len)))return false;
        ka+=len.key_len;va+=len.value_len;
      }
      if(ka!=top.key.size()||va!=top.value.size())return false;
    }
    if(i==last)outer_prefix=native.size();
    key+=top.key;native+=top.value;
    if(key.size()>rekey::kShortClauseReadingBytes||native.size()>rekey::kShortClauseSurfaceBytes)return false;
  }
  if(key!=request.key()||!rekey_tools::InlineNativeHasTechnicalAscii(native))return false;
  for(const auto& rule:request.config().rekey_typo_rules())
    if(!rule.typed().empty()&&key.find(rule.typed())!=key.npos)return false;
  const auto lookup=[](std::string_view k,std::string_view v){
    if(!rekey_tools::InlineNativeHasTechnicalAscii(v))return false;
    for(const auto& term:rekey::FindTerms(k))
      if((term.domain==rekey::kIT||term.domain==rekey::kWeb)&&term.text==v)return true;
    return false;
  };
  const auto mixed=rekey_tools::UnpunctuatedMixedSuffix(key,native,units,lookup,true);
  if(!mixed)return false;
  size_t ka=0,va=0,start=0;
  std::vector<rekey::CollapsedGrammarUnit> proven;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];ka+=u.key.size();va+=u.value.size();
    if(ka==mixed->first&&va==mixed->second)start=i+1;
    proven.push_back({u.key,u.value,u.content_key,u.content_value,0});
  }
  if(!start||start>=units.size())return false;
  const MozcStems stems(dictionary,pos,request.options());
  const MozcCollapsedCaseWitness witness(dictionary,pos,request.options());
  const auto& term=units[start-1];
  auto completion=rekey::PredictMixedWorkCompletion(key,native,proven,mixed->first,mixed->second,
      lookup(term.content_key,term.content_value),stems,witness);
  if(!completion||completion->kind!=rekey::Kind::kCompletion)return false;
  const auto& full=completion->value;
  if(outer_prefix>=full.size()||!std::string_view(full).starts_with(std::string_view(native).substr(0,outer_prefix)))return false;
  auto* target=segments->mutable_conversion_segment(last);
  std::string value=full.substr(outer_prefix);
  for(const auto& c:target->candidates())if(c->value==value)return false;
  const auto lid=target->candidate(0).lid,rid=target->candidate(0).rid;
  const int cost=target->candidate(0).cost;
  auto* candidate=target->insert_candidate(1);if(!candidate)return false;
  candidate->lid=lid;candidate->rid=rid;candidate->cost=cost;
  candidate->key=candidate->content_key=std::string(target->key());
  candidate->value=candidate->content_value=std::move(value);
  candidate->category=converter::Candidate::OTHER;candidate->converted_segment_count=1;
  candidate->ranking_constraints|=converter::RankingConstraint::NO_TOP;
  candidate->attributes|=Attribute::NO_LEARNING|Attribute::NO_VARIANTS_EXPANSION|Attribute::NO_EXTRA_DESCRIPTION;
  candidate->description="Rekey 予測";
  return true;
}

struct MixedCorrectionPlan {
  size_t start,count;
  std::string key,value;
};
std::optional<MixedCorrectionPlan> FindMixedCollapsedCorrection(
    const ConversionRequest& request,const Segments& segments,
    std::string_view reading,size_t begin,size_t end,
    const DictionaryInterface& dictionary,dictionary::PosMatcher pos,bool* safe) {
  *safe=false;
  if(begin>=end||end>segments.conversion_segments_size()||
     end-begin>rekey::kShortClauseUnits||reading.size()>rekey::kShortClauseReadingBytes)
    return std::nullopt;
  constexpr uint32_t blocked=Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION|
      Attribute::COMMAND_CANDIDATE|Attribute::DISABLE_RESCORING|
      Attribute::PARTIALLY_KEY_CONSUMED|Attribute::NO_LEARNING|Attribute::NUMBER;
  // Flatten only real free native units and their recorded inner lengths.
  // The aggregate is a transient witness, not a modified converter segment.
  converter::Candidate aggregate;
  std::vector<rekey::NativeReadingSegment> outer;
  for(size_t i=begin;i<end;++i){
    const auto& part=segments.conversion_segment(i);
    if(part.segment_type()!=Segment::FREE||part.candidates_size()==0)return std::nullopt;
    const auto& current=part.candidate(0);
    if(current.key!=part.key()||current.key.empty()||current.value.empty()||
       (current.attributes&blocked)||!current.proper_noun_spans.empty()||
       pos.IsUniqueNoun(current.lid)||pos.IsUniqueNoun(current.rid)||
       current.effective_converted_segment_count()!=1||
       !Util::IsValidUtf8(current.key)||!Util::IsValidUtf8(current.value))return std::nullopt;
    for(const auto& c:part.candidates())
      if(c->attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION|Attribute::COMMAND_CANDIDATE))return std::nullopt;
    if(current.inner_segment_boundary.empty()){
      if(current.content_key.size()>current.key.size()||current.content_value.size()>current.value.size()||
         !std::string_view(current.key).starts_with(current.content_key)||
         !std::string_view(current.value).starts_with(current.content_value))return std::nullopt;
      auto encoded=converter::EncodeLengths(current.key.size(),current.value.size(),
          current.content_key.size(),current.content_value.size());
      if(!encoded)return std::nullopt;
      aggregate.inner_segment_boundary.push_back(*encoded);
    }else{
      size_t ka=0,va=0;
      for(auto encoded:current.inner_segment_boundary){
        const auto len=converter::DecodeLengths(encoded);
        if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
           len.content_value_len>len.value_len||len.key_len>current.key.size()-ka||
           len.value_len>current.value.size()-va)return std::nullopt;
        ka+=len.key_len;va+=len.value_len;
        aggregate.inner_segment_boundary.push_back(encoded);
      }
      if(ka!=current.key.size()||va!=current.value.size())return std::nullopt;
    }
    aggregate.key+=current.key;aggregate.value+=current.value;
    outer.push_back({current.key,current.value});
    if(aggregate.inner_segment_boundary.size()>rekey::kShortClauseUnits||
       aggregate.key.size()>rekey::kShortClauseReadingBytes||
       aggregate.value.size()>rekey::kShortClauseSurfaceBytes)return std::nullopt;
  }
  const auto& top=aggregate;
  const bool ascii=rekey_tools::InlineNativeHasTechnicalAscii(top.value);
  const bool digits=rekey_tools::InlineNativeHasDigits(top.value);
  if((ascii&&!request.config().enable_rekey_lexicon())||
     top.key!=reading)return std::nullopt;
  for(const auto& rule:request.config().rekey_typo_rules())
    if(!rule.typed().empty()&&request.key().find(rule.typed())!=request.key().npos)return std::nullopt;
  for(ConstChar32Iterator it(top.value);!it.Done();it.Next()){
    const auto cp=it.Get();
    if((cp>=0x41&&cp<=0x5a)||(cp>=0x61&&cp<=0x7a)||(cp>=0x30&&cp<=0x39)||
       (cp>=0xff10&&cp<=0xff19)||cp==0x20)continue;
    const auto script=Util::GetScriptType(cp);
    if(script!=Util::HIRAGANA&&script!=Util::KATAKANA&&script!=Util::KANJI)return std::nullopt;
  }
  size_t ka=0,va=0;
  std::vector<rekey_tools::InlineNativeUnit> units;
  for(auto encoded:top.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||len.content_value_len>len.value_len||
       ka+len.key_len>top.key.size()||va+len.value_len>top.value.size())return std::nullopt;
    const auto k=std::string_view(top.key).substr(ka,len.key_len),v=std::string_view(top.value).substr(va,len.value_len);
    auto ck=k.substr(0,len.content_key_len),cv=v.substr(0,len.content_value_len);
    if(!Util::IsValidUtf8(k)||!Util::IsValidUtf8(v)||ck.empty()!=cv.empty()||
       (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv)))return std::nullopt;
    if(ck.empty()){if(k!=v)return std::nullopt;ck=k;cv=v;}
    units.push_back({k,v,ck,cv});ka+=len.key_len;va+=len.value_len;
  }
  if(ka!=top.key.size()||va!=top.value.size())return std::nullopt;
  const auto lookup=[](std::string_view k,std::string_view v){
    if(!rekey_tools::InlineNativeHasTechnicalAscii(v))return false;
    for(const auto& term:rekey::FindTerms(k))
      if((term.domain==rekey::kIT||term.domain==rekey::kWeb)&&term.text==v)return true;
    return false;
  };
  for(const auto& unit:units){
    if(!rekey_tools::InlineKanaReading(unit.key,3)||unit.content_key.empty()||unit.content_value.empty()||
       !unit.key.starts_with(unit.content_key)||!unit.value.starts_with(unit.content_value))return std::nullopt;
    if(rekey_tools::InlineNativeHasTechnicalAscii(unit.value)&&
       !rekey_tools::KnownTechnicalNativeUnit(unit,lookup))return std::nullopt;
  }
  *safe=true;
  if((!ascii&&!digits)||units.size()<3)return std::nullopt;
  auto mixed=rekey_tools::MixedCollapsedGrammarWitness(reading,top.value,units,lookup,
      request.config().enable_rekey_lexicon());
  const bool allow_raw_grammar=mixed.has_value();
  if(!mixed)mixed=rekey_tools::UnpunctuatedMixedSuffix(reading,top.value,units,lookup,
      request.config().enable_rekey_lexicon());
  if(!mixed)return std::nullopt;
  auto repair=RepairCollapsedTop(top,reading,dictionary,pos,request.options(),*mixed,allow_raw_grammar);
  if(!repair||repair->kind!=rekey::Kind::kReading||repair->value==top.value)return std::nullopt;
  const auto span=rekey::MixedCorrectionSpan(reading,top.value,repair->value,outer,mixed->second);
  if(!span)return std::nullopt;
  return MixedCorrectionPlan{begin+span->start,outer.size()-span->start,
      std::string(reading.substr(span->key_offset)),repair->value.substr(span->value_offset)};
}

bool InsertMixedCorrection(Segments* segments,MixedCorrectionPlan plan){
  auto* segment=segments->mutable_conversion_segment(plan.start);
  for(const auto& c:segment->candidates())
    if(c->value==plan.value&&c->effective_converted_segment_count()==plan.count)return false;
  const auto lid=segment->candidate(0).lid,rid=segment->candidate(0).rid;
  const int cost=segment->candidate(0).cost;
  auto* candidate=segment->insert_candidate(1);if(!candidate)return false;
  candidate->lid=lid;candidate->rid=rid;candidate->cost=cost;
  candidate->key=candidate->content_key=std::move(plan.key);
  candidate->value=candidate->content_value=std::move(plan.value);
  candidate->category=converter::Candidate::OTHER;candidate->converted_segment_count=static_cast<uint32_t>(plan.count);
  candidate->ranking_constraints|=converter::RankingConstraint::NO_TOP;
  candidate->attributes|=Attribute::NO_LEARNING|Attribute::NO_VARIANTS_EXPANSION|Attribute::NO_EXTRA_DESCRIPTION;
  candidate->description="Rekey 読み補正";
  return true;
}
bool TryMixedCollapsedCorrection(const ConversionRequest& request,Segments* segments,
    const DictionaryInterface& dictionary,dictionary::PosMatcher pos) {
  if(request.request_type()!=ConversionRequest::CONVERSION||
     !rekey::Policy(request.config()).aggressive_candidates()||
     request.request().rekey_app_style()==2||segments->conversion_segments_size()==0||
     segments->conversion_segments_size()>rekey::kLongClauseUnits)return false;
  bool has_mixed=false;
  for(size_t i=0;i<segments->conversion_segments_size();++i){
    const auto& part=segments->conversion_segment(i);
    if(part.candidates_size()&&(rekey_tools::InlineNativeHasTechnicalAscii(part.candidate(0).value)||
       rekey_tools::InlineNativeHasDigits(part.candidate(0).value))){has_mixed=true;break;}
  }
  if(!has_mixed)return false;
  // Personal rules take precedence: never route a witnessed user rule
  // through the system mixed-clause lane.
  for(const auto& rule:request.config().rekey_typo_rules())
    if(!rule.typed().empty()&&request.key().find(rule.typed())!=request.key().npos)return false;
  std::vector<rekey::NativeClauseUnit> outer;
  std::string reading,native;
  bool mark=false;
  for(size_t i=0;i<segments->conversion_segments_size();++i){
    const auto& part=segments->conversion_segment(i);
    if(part.segment_type()!=Segment::FREE||part.candidates_size()==0||
       part.candidate(0).key!=part.key())return false;
    const auto& top=part.candidate(0);const bool witnessed_mark=TerminalMark(part,pos,true);
    mark|=witnessed_mark;
    outer.push_back({top.key,top.value,0,witnessed_mark});
    reading+=top.key;native+=top.value;
    if(reading.size()>rekey::kLongClauseReadingBytes||native.size()>rekey::kLongClauseSurfaceBytes)return false;
  }
  if(reading!=request.key())return false;
  if(!mark){
    bool safe=false;
    auto plan=FindMixedCollapsedCorrection(request,*segments,reading,0,outer.size(),dictionary,pos,&safe);
    return plan&&InsertMixedCorrection(segments,std::move(*plan));
  }
  const auto ranges=rekey::PunctuatedMixedRanges(reading,native,outer);
  if(!ranges)return false;
  std::vector<MixedCorrectionPlan> plans;
  // Validate all ranges before inserting any alternative. Each independently
  // proven correction remains in its own clause; punctuation and later
  // conversions stay separate. No automatic top promotion/live edit.
  for(const auto& range:*ranges){
    bool safe=false;
    auto plan=FindMixedCollapsedCorrection(request,*segments,
       std::string_view(reading).substr(range.key_begin,range.key_end-range.key_begin),
       range.begin,range.end,dictionary,pos,&safe);
    if(!safe)return false;
    if(plan)plans.push_back(std::move(*plan));
  }
  bool modified=false;
  for(auto& plan:plans)modified=InsertMixedCorrection(segments,std::move(plan))||modified;
  return modified;
}

}  // namespace

int RekeyCorrectionRewriter::capability(const ConversionRequest& request) const {
  const auto& config = request.config();
  const auto options = request.options();
  if (!rekey::Policy(config).contextual_candidates() ||
      !config.use_spelling_correction() || request.incognito_mode() ||
      request.context().is_private_input() || config.presentation_mode() ||
      request.context().input_field_type() != commands::Context::NORMAL ||
      request.composer().GetInputFieldType() != commands::Context::NORMAL ||
      options.used_in_predictor_realtime_conversion ||
      options.skip_slow_rewriters || request.request().rekey_app_style() >= 4 ||
      request.key().empty() ||
      request.key().size() > rekey::kLongClauseReadingBytes) {
    return NOT_AVAILABLE;
  }
  if(request.key().size()>rekey::kShortClauseReadingBytes){
    // Longer input is admitted only for deliberate conversion at maximum
    // strength. Actual punctuation or final native object spans are verified
    // in Rewrite. Long object repairs remain explicit-only.
    const auto key=request.key();
    if(request.request_type()!=ConversionRequest::CONVERSION||
       !rekey::Policy(config).aggressive_candidates()||
       (key.find("、")==key.npos&&key.find("。")==key.npos&&
        key.find("！")==key.npos&&key.find("？")==key.npos&&
        key.find("を")==key.npos&&key.find("に")==key.npos&&
        key.find("へ")==key.npos&&key.find("で")==key.npos&&key.find("と")==key.npos))
      return NOT_AVAILABLE;
  }
  switch (request.request_type()) {
    case ConversionRequest::CONVERSION:
      return CONVERSION;
    case ConversionRequest::PREDICTION:
    case ConversionRequest::SUGGESTION:
      return config.use_dictionary_suggest() ? PREDICTION | SUGGESTION
                                             : NOT_AVAILABLE;
    default:
      return NOT_AVAILABLE;
  }
}

bool RekeyCorrectionRewriter::Rewrite(const ConversionRequest& request,
                                      Segments* segments) const {
  if (segments == nullptr || capability(request) == NOT_AVAILABLE ||
      segments->resized() || segments->conversion_segments_size() == 0 ||
      segments->conversion_segments_size() > rekey::kLongClauseUnits) {
    return false;
  }
  // A prediction query drops unresolved trailing romaji. Never let accepting
  // this alternative silently consume an unresolved or partial composition.
  const auto& composer = request.composer();
  if (composer.GetCursor() != composer.GetLength() ||
      (composer.GetLength() > 0 &&
       composer.GetQueryForConversion() != request.key())) {
    return false;
  }
  const bool predict = request.request_type() != ConversionRequest::CONVERSION;
  const auto policy = rekey::Policy(request.config());
  const bool aggressive = !predict && policy.aggressive_candidates();
  const bool extended = segments->conversion_segments_size()>rekey::kShortClauseUnits ||
      request.key().size()>rekey::kShortClauseReadingBytes;
  if(extended&&!aggressive)return false;
  if(!extended&&predict&&policy.aggressive_candidates()&&TryMixedNativePrediction(request,segments,dictionary_,pos_))return true;
  if(aggressive&&TryMixedCollapsedCorrection(request,segments,dictionary_,pos_))return true;
  const size_t full_last = segments->conversion_segments_size() - 1;
  // The earlier punctuation path only supports terminal marks. A separate
  // self-contained branch handles one complete clause anywhere in a
  // punctuated composition in maximum explicit conversion, preserving
  // all unrelated native text and declining multiple possible repairs.
  if(aggressive){
    bool internal_mark=false,has_mark=false;
    // Do not allocate or examine a personal rule catalog for each ordinary
    // composition. Only a witnessed punctuation unit can open this path.
    for(size_t i=0;i<=full_last;++i){
      const auto& part=segments->conversion_segment(i);
      if(part.key()=="、"||part.key()=="。"||part.key()=="！"||part.key()=="？")
        has_mark|=TerminalMark(part,pos_,true);
    }
    std::vector<rekey::PersonalReadingRule> clause_rules;
    if(has_mark&&request.config().rekey_typo_rules_size()<=300){
      for(const auto& rule:request.config().rekey_typo_rules()){
        clause_rules.push_back({rule.typed(),rule.corrected(),rule.surface(),rule.allow_suffix(),rule.allow_segments()});
      }
    }
    for(size_t i=1;i<full_last;++i){
      if(!TerminalMark(segments->conversion_segment(i),pos_,true))continue;
      for(size_t j=i+1;j<=full_last;++j)
        if(!TerminalMark(segments->conversion_segment(j),pos_,true))internal_mark=true;
    }
    if(extended&&!has_mark){
      // A long unpunctuated composition can still contain an independently
      // converted final object. Verify every native unit before attempting
      // only the short action at that boundary. Never preview this span.
      std::array<rekey::NativeReadingSegment,rekey::kLongClauseUnits> units{};
      std::array<rekey::NativeParticleUnit,rekey::kLongClauseUnits> cases{};
      auto particle=[&](uint16_t id){return pos_.IsAdverbSegmentSuffix(id)||pos_.IsAcceptableParticleAtBeginOfSegment(id);};
      auto predicate=[&](uint16_t id){return pos_.IsWeakCompoundVerbSuffix(id)||pos_.IsUnknown(id);};
      std::array<size_t,rekey::kLongClauseUnits> offsets{};
      std::string all;
      for(size_t i=0;i<=full_last;++i){
        const auto& part=segments->conversion_segment(i);
        if(part.segment_type()!=Segment::FREE||part.candidates_size()==0||
           part.key().empty()||part.candidate(0).key!=part.key()||
           !SafeTop(part.candidate(0),pos_))return false;
        for(size_t j=0;j<part.candidates_size();++j)
          if(part.candidate(j).attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION))return false;
        offsets[i]=all.size();all.append(part.key());
        const auto& top=part.candidate(0);
        units[i]={std::string_view(part.key().data(),part.key().size()),top.value};
        cases[i]={units[i].reading,top.value,top.content_key,top.content_value,
          pos_.IsRekeyCopulaNominal(top.lid),pos_.IsRekeyCopulaNominal(top.rid),
          particle(top.lid),particle(top.rid),predicate(top.lid),predicate(top.rid)};
      }
      if(all!=request.key())return false;
      const MozcStems stems(dictionary_,pos_,request.options());
      auto repaired=rekey::RepairLongNativeCaseAction(
          std::span<const rekey::NativeParticleUnit>(cases.data(),full_last+1),
          policy,request.request().rekey_app_style(),stems);
      if(!repaired)repaired=rekey::RepairLongNativeObjectTail(
          std::span<const rekey::NativeReadingSegment>(units.data(),full_last+1),
          policy,request.request().rekey_app_style(),stems);
      if(!repaired){
        const MozcWorkNominals nouns(dictionary_,pos_,request.options());
        repaired=rekey::RepairLongNativeWorkObject(
            std::span<const rekey::NativeParticleUnit>(cases.data(),full_last+1),
            policy,request.request().rekey_app_style(),nouns,stems);
      }
      if(!repaired)return false;
      Segment* target=segments->mutable_conversion_segment(repaired->start);
      const size_t span=full_last-repaired->start+1;
      for(size_t i=0;i<target->candidates_size();++i){
        const auto& current=target->candidate(i);
        if(current.value==repaired->value&&current.effective_converted_segment_count()==span)return false;
      }
      const auto lid=target->candidate(0).lid,rid=target->candidate(0).rid;
      const int cost=target->candidate(0).cost;
      auto* candidate=target->insert_candidate(1);if(!candidate)return false;
      candidate->lid=lid;candidate->rid=rid;candidate->cost=cost;
      candidate->key=all.substr(offsets[repaired->start]);candidate->content_key=candidate->key;
      candidate->converted_segment_count=static_cast<uint32_t>(span);
      candidate->value=std::move(repaired->value);candidate->content_value=candidate->value;
      candidate->category=converter::Candidate::OTHER;
      candidate->ranking_constraints|=converter::RankingConstraint::NO_TOP;
      candidate->attributes|=Attribute::NO_LEARNING|Attribute::NO_VARIANTS_EXPANSION|Attribute::NO_EXTRA_DESCRIPTION;
      candidate->description="Rekey 読み補正";
      return true;
    }
    if(extended&&!has_mark)return false;
    if(has_mark){
      std::array<rekey::NativeClauseUnit,rekey::kLongClauseUnits> units{};
      std::array<rekey::NativeParticleUnit,rekey::kLongClauseUnits> cases{};
      auto case_particle=[&](uint16_t id){return pos_.IsAdverbSegmentSuffix(id)||pos_.IsAcceptableParticleAtBeginOfSegment(id);};
      auto case_predicate=[&](uint16_t id){return pos_.IsWeakCompoundVerbSuffix(id)||pos_.IsUnknown(id);};
      std::array<rekey::NativeTeUnit,rekey::kLongClauseUnits> native{};
      std::array<size_t,rekey::kLongClauseUnits> offsets{};
      std::string all;
      for(size_t i=0;i<=full_last;++i){
        const auto& part=segments->conversion_segment(i);
        if(part.segment_type()!=Segment::FREE||part.candidates_size()==0||
           part.key().empty()||part.candidate(0).key!=part.key())return false;
        const auto& top=part.candidate(0);
        const bool mark=TerminalMark(part,pos_,true);
        if(!mark&&!SafeTop(top,pos_))return false;
        for(size_t j=0;j<part.candidates_size();++j)
          if(part.candidate(j).attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION))return false;
        offsets[i]=all.size();all.append(part.key());
        units[i]={std::string_view(part.key().data(),part.key().size()),top.value,0,mark};
        cases[i]={units[i].reading,top.value,top.content_key,top.content_value,
          pos_.IsRekeyCopulaNominal(top.lid),pos_.IsRekeyCopulaNominal(top.rid),
          case_particle(top.lid),case_particle(top.rid),case_predicate(top.lid),case_predicate(top.rid)};
        native[i]={units[i].reading,top.value,top.content_key,top.content_value,
          pos_.IsWeakCompoundVerbSuffix(top.lid),pos_.IsWeakCompoundVerbSuffix(top.rid),
          pos_.IsTeSuffix(top.lid),pos_.IsTeSuffix(top.rid),
          pos_.IsVerbSuffix(top.lid),pos_.IsVerbSuffix(top.rid)};
        if(mark)continue;
        const auto& now=native[i];
        const auto* prior=i>0&&!units[i-1].mark?&native[i-1]:nullptr;
        uint32_t flags=0;
        if(rekey::NativeTeFormBoundary(now,prior))flags|=rekey::kClauseTe;
        const bool polite=rekey::NativePoliteVerbBoundary(now);
        if(polite)flags|=rekey::kClausePolite;
        if(pos_.IsRekeyNegativeVerbStem(top.lid)&&pos_.IsRekeyNegativeVerbStem(top.rid)&&
           rekey::NativeNegativeVerbBoundary(now))flags|=rekey::kClauseNegative;
        if(polite&&pos_.IsRekeyDesireVerbStem(top.lid)&&pos_.IsRekeyDesireVerbStem(top.rid))flags|=rekey::kClauseDesire;
        if(rekey::NativeCopulaBoundary(now,pos_.IsRekeyCopulaNominal(top.lid),pos_.IsRekeyCopulaNominal(top.rid)))flags|=rekey::kClauseCopula;
        if(rekey::NativeCopulaBoundary(now,pos_.IsContentNoun(top.lid)&&!pos_.IsUniqueNoun(top.lid),
           pos_.IsContentNoun(top.rid)&&!pos_.IsUniqueNoun(top.rid)))flags|=rekey::kClauseNounReport;
        if(pos_.IsRekeyTerminalVerb(top.lid)&&pos_.IsRekeyTerminalVerb(top.rid)&&
           rekey::NativeTerminalVerbBoundary(now))flags|=rekey::kClauseTerminal;
        if(rekey::NativeTerminalAdjectiveBoundary(now,pos_.IsRekeyTerminalAdjective(top.lid),
           pos_.IsRekeyTerminalAdjective(top.rid)))flags|=rekey::kClauseAdjective;
        if(rekey::NativeAdjectiveKuBoundary(now,pos_.IsRekeyContinuativeAdjective(top.lid),
           pos_.IsRekeyContinuativeAdjective(top.rid)))flags|=rekey::kClauseAdjectiveKu;
        // Apply the same witnessed boundary families used by the ordinary
        // suffix path, but never take a preceding witness across punctuation.
        const auto* before_prior=i>1&&prior&&!units[i-2].mark?&native[i-2]:nullptr;
        bool before_stem=false,prior_conditional_stem=false,split_prefix=false;
        if(prior){
          const auto& prev=segments->conversion_segment(i-1).candidate(0);
          before_stem=pos_.IsRekeyPastStem(prev.lid)&&pos_.IsRekeyPastStem(prev.rid);
          prior_conditional_stem=pos_.IsRekeyConditionalStem(prev.lid)&&
                                 pos_.IsRekeyConditionalStem(prev.rid);
          split_prefix=prior->key=="お"&&prior->value=="お"&&
              pos_.IsWeakCompoundVerbPrefix(prev.lid)&&pos_.IsWeakCompoundVerbPrefix(prev.rid);
        }
        if(rekey::NativePastBoundary(now,prior,pos_.IsRekeyPastStem(top.lid),
           pos_.IsRekeyPastMarker(top.lid),pos_.IsRekeyPastMarker(top.rid),before_stem))
          flags|=rekey::kClausePast;
        const bool prior_te=prior&&rekey::NativeTeFormBoundary(*prior,before_prior);
        if(rekey::NativeAspectBoundary(now,pos_.IsRekeyAspectAuxiliary(top.lid),
           pos_.IsRekeyAspectAuxiliary(top.rid),
           pos_.IsRekeyPastStem(top.lid)&&pos_.IsWeakCompoundVerbSuffix(top.lid),
           prior_te,before_stem&&prior&&prior->verb_left&&prior->verb_right))
          flags|=rekey::kClauseAspect;
        if(rekey::NativeConditionalBoundary(now,prior,pos_.IsRekeyConditionalStem(top.lid),
           pos_.IsRekeyConditionalMarker(top.lid),pos_.IsRekeyConditionalMarker(top.rid),
           prior_conditional_stem))flags|=rekey::kClauseConditional;
        if(rekey::NativeHonorificVerbBoundary(now,pos_.IsWeakCompoundVerbPrefix(top.lid),
           split_prefix))flags|=rekey::kClauseHonorific;
        units[i].boundary_after=flags;
      }
      if(all!=request.key())return false;
      const auto clause_units=std::span<const rekey::NativeClauseUnit>(units.data(),full_last+1);
      bool blocked=false;
      auto repair=rekey::RepairPersonalNativeClauses(clause_units,clause_rules,&blocked);
      const bool personal_repair=repair.has_value();
      if(blocked)return false;
      if(!repair&&internal_mark)repair=rekey::RepairInternalNativeClause(clause_units);
      if(!repair){
        const MozcStems stems(dictionary_,pos_,request.options());
        const MozcWorkNominals nouns(dictionary_,pos_,request.options());
        repair=rekey::RepairPunctuatedNativeWorkObjects(clause_units,
            std::span<const rekey::NativeParticleUnit>(cases.data(),full_last+1),
            policy,request.request().rekey_app_style(),nouns,stems);
      }
      if(!repair&&internal_mark)return false;
      if(repair){
        Segment* target=segments->mutable_conversion_segment(repair->start);
        const size_t span=full_last-repair->start+1;
        for(size_t i=0;i<target->candidates_size();++i){
          const auto& old=target->candidate(i);
          if(old.value==repair->value&&old.effective_converted_segment_count()==span)return false;
        }
        const auto lid=target->candidate(0).lid,rid=target->candidate(0).rid;
        const int cost=target->candidate(0).cost;
        auto* candidate=target->insert_candidate(1);
        if(!candidate)return false;
        candidate->lid=lid;candidate->rid=rid;candidate->cost=cost;
        candidate->key=all.substr(offsets[repair->start]);candidate->content_key=candidate->key;
        candidate->converted_segment_count=static_cast<uint32_t>(span);
        candidate->value=std::move(repair->value);candidate->content_value=candidate->value;
        candidate->category=converter::Candidate::OTHER;
        candidate->ranking_constraints|=converter::RankingConstraint::NO_TOP;
        candidate->attributes|=Attribute::NO_LEARNING|Attribute::NO_VARIANTS_EXPANSION|Attribute::NO_EXTRA_DESCRIPTION;
        candidate->description=personal_repair?"Rekey 個人補正":"Rekey 読み補正";
        return true;
      }
      // No scoped personal match on terminal punctuation: keep the
      // existing native grammatical suffix path and its preview rules.
    }
  }
  // None of the short preview/suggestion paths may run on a longer span.
  if(extended)return false;
  size_t last=full_last;
  std::string terminal_marks;
  if(aggressive){
    while(last>0&&full_last-last<2&&TerminalMark(segments->conversion_segment(last),pos_)){
      const auto mark=segments->conversion_segment(last).key();
      terminal_marks.insert(0,mark.data(),mark.size());
      --last;
    }
  }
  // Do not treat a punctuation-only input as a lexical phrase.
  const bool punctuated=!terminal_marks.empty();
  std::string prefix;
  std::string reading;
  size_t action_start = 0;
  size_t action_offset = 0;
  size_t subject_start = 0;
  size_t subject_offset = 0;
  std::array<size_t, 8> native_offsets{};
  bool exact_native_keys = true;
  for (size_t i = 0; i <= last; ++i) {
    const Segment& segment = segments->conversion_segment(i);
    if (segment.segment_type() != Segment::FREE ||
        segment.candidates_size() == 0 || segment.key().empty() ||
        segment.key().size() > 144 || !SafeTop(segment.candidate(0), pos_)) {
      return false;
    }
    native_offsets[i] = reading.size();
    exact_native_keys = exact_native_keys && segment.candidate(0).key == segment.key();
    reading.append(segment.key());
    if (i != last) {
      const auto& top = segment.candidate(0);
      prefix += top.value;
      if (reading.ends_with("を") && top.key == segment.key() &&
          top.value.ends_with("を")) {
        action_start = i + 1;
        action_offset = reading.size();
      }
      constexpr std::string_view ga = "が";
      if (aggressive && segment.key().size() > ga.size() &&
          segment.key().ends_with(ga) && top.key == segment.key() &&
          top.value.ends_with(ga)) {
        subject_start = i + 1;
        subject_offset = reading.size();
      }
    }
  }
  if (reading+terminal_marks != request.key()) return false;
  const bool polite = predict && request.config().use_history_suggest() &&
      request.options().enable_user_history_for_conversion &&
      request.config().history_learning_level() != config::Config::NO_HISTORY &&
      request.converter_history_size() != 0 &&
      rekey::PoliteContext(request.converter_history_value(1));
  const MozcStems dictionary(dictionary_, pos_, request.options());
  std::string_view action_top;
  if (aggressive && action_start != 0) {
    const Segment& action = segments->conversion_segment(action_start);
    if (action.candidate(0).key == action.key()) {
      action_top = action.candidate(0).value;
    }
  }
  // A user rule is explicit and local. By default it is whole-reading only.
  // Opt-in suffix/unit rules are limited to native segment boundaries; never use
  // partial predictions, protected candidates or surrounding/committed text.
  std::optional<rekey::Suggestion> suggestion;
  bool personal = false;
  size_t personal_start = 0;
  size_t personal_offset = 0;
  if (!punctuated && !predict && request.config().rekey_typo_rules_size() > 0 &&
      request.config().rekey_typo_rules_size() <= 300) {
    std::vector<rekey::PersonalReadingRule> rules;
    rules.reserve(request.config().rekey_typo_rules_size());
    for (const auto& rule : request.config().rekey_typo_rules()) {
      rules.push_back({rule.typed(), rule.corrected(), rule.surface(), rule.allow_suffix(), rule.allow_segments()});
    }
    suggestion = rekey::PersonalReading(reading, rules);
    if (!suggestion && exact_native_keys) {
      const std::span<const size_t> offsets(native_offsets.data(), last + 1);
      std::array<rekey::NativeReadingSegment,8> units{};
      for (size_t i=0;i<=last;++i) {
        const Segment& unit=segments->conversion_segment(i);
        units[i]={std::string_view(unit.key().data(),unit.key().size()),unit.candidate(0).value};
      }
      auto matched=rekey::PersonalReadingSegments(reading,
          std::span<const rekey::NativeReadingSegment>(units.data(),last+1),rules);
      if(!matched)matched=rekey::PersonalReadingSuffix(reading,offsets,rules);
      if (matched) {
        personal_offset = matched->offset;
        personal_start = static_cast<size_t>(
            std::find(offsets.begin(), offsets.end(), personal_offset) -
            offsets.begin());
        suggestion = std::move(matched->suggestion);
      }
    }
    personal = suggestion.has_value();
  }
  if (!personal && !punctuated) {
    suggestion = rekey::Suggest(
        {reading, policy, predict,
         request.request().rekey_app_style(), polite, action_top}, dictionary);
  }
  if(predict&&policy.aggressive_candidates()&&!punctuated&&exact_native_keys){
    // A kana-only generic prediction may use the same connector in kana.
    // Prefer a fully corroborated native procedure only when that actual
    // native spelling has already been converted to 上/後/前.
    std::string native;
    for(size_t i=0;i<=last;++i)native+=segments->conversion_segment(i).candidate(0).value;
    const bool written=suggestion&&(
        (native.find("した上で")!=std::string::npos&&suggestion->value.find("したうえで")!=std::string::npos)||
        (native.find("した後で")!=std::string::npos&&suggestion->value.find("したあとで")!=std::string::npos)||
        (native.find("する前に")!=std::string::npos&&suggestion->value.find("するまえに")!=std::string::npos));
    if(!suggestion||written){
      auto exact=RepairNativeMultiBoundary(*segments,last,reading,dictionary_,pos_,request.options(),true);
      if(exact)suggestion=std::move(exact);
      else if(written&&suggestion&&suggestion->kind==rekey::Kind::kCompletion){
        // Do not replace an already converted connector with a different
        // surface when the native procedure could not be verified.
        suggestion.reset();
      }
    }
  }
  if (!suggestion && !personal && !punctuated && aggressive &&
      exact_native_keys && action_start != 0 && !action_top.empty()) {
    // The loop above remembers the final native を boundary. If earlier
    // clauses also contain を, keep all of those native segments verbatim
    // and repair only the final verified action with the same scoped rules.
    suggestion = rekey::SuggestAfterMultipleObjects(
        {reading, policy, predict, request.request().rekey_app_style(),
         polite, action_top}, action_offset, dictionary);
  }
  // If a narrower tail-only candidate already exists, an independently
  // proven whole procedure may additionally repair its internal connector.
  // Do not replace personal choices or a conflicting generic alternative.
  // Single native/compound preview metadata is carried only by that exact
  // whole-window witness, never by a speculative completion.
  bool native_te=false;
  size_t te_start=0,te_offset=0;
  if(suggestion&&!personal&&!punctuated&&aggressive&&exact_native_keys&&suggestion->kind==rekey::Kind::kReading){
    auto procedure=RepairNativeMultiBoundary(*segments,last,reading,dictionary_,pos_,request.options(),false,true);
    if(procedure&&(procedure->value.ends_with(suggestion->value)||(!procedure->compatible_partial_repair.empty()&&procedure->compatible_partial_repair==suggestion->value))){
      suggestion=std::move(procedure);native_te=true;
    }
  }
  if(!suggestion&&!punctuated&&aggressive&&last==0&&exact_native_keys){
    const auto& segment=segments->conversion_segment(0);
    suggestion=RepairCollapsedTop(segment.candidate(0),reading,dictionary_,pos_,request.options());
    if(suggestion&&suggestion->reversible_live_preview){
      for(size_t j=0;j<segment.candidates_size();++j){
        if(segment.candidate(j).attributes&(Attribute::USER_DICTIONARY|Attribute::NO_MODIFICATION)){
          suggestion->reversible_live_preview=false;break;
        }
      }
    }
  }
  bool after_subject = false;
  if (!suggestion && !punctuated && subject_start != 0) {
    // Do not use adjacent kana alone: e.g. 会議で聞きました is valid. A
    // separate, unchanged native noun+が and the exact dictionary token
    // must agree before a single auxiliary kana may be removed.
    const auto tail = rekey::RepairRepeatedPotentialAuxiliary(
        std::string_view(reading).substr(subject_offset));
    if (tail && Util::GetScriptType(reading) == Util::HIRAGANA) {
      constexpr size_t ga_size = std::string_view("が").size();
      const Segment& subject = segments->conversion_segment(subject_start - 1);
      const auto& top = subject.candidate(0);
      std::string_view noun_key(subject.key());
      std::string_view noun_value(top.value);
      noun_key.remove_suffix(ga_size);
      noun_value.remove_suffix(ga_size);
      if (noun_key.size() >= 3 * ga_size && noun_key.size() <= 9 * ga_size) {
        const auto noun = dictionary.Lookup(noun_key);
        const bool confirmed =
            (!noun.surface.empty() && noun.cost <= 4200 &&
             noun.surface == noun_value) ||
            (noun.known && noun.surface.empty() && pos_.IsNounPrefix(top.lid) &&
             dictionary.ConfirmsPrefixedAction(noun_key, noun_value));
        if (confirmed) {
          suggestion = rekey::Suggestion{
              rekey::Kind::kReading, std::string(*tail), /*after_object=*/false,
              rekey::IsReversibleLiveReadingEdit(
                  std::string_view(reading).substr(subject_offset), *tail)};
          after_subject = true;
        }
      }
    }
  }
  // Preserve the unchanged actual native verb and all preceding segments.
  if(!suggestion&&aggressive&&exact_native_keys&&Util::GetScriptType(reading)==Util::HIRAGANA){
    std::array<rekey::NativeParticleUnit,8> units{};
    auto particle=[&](uint16_t id){return pos_.IsAdverbSegmentSuffix(id)||pos_.IsAcceptableParticleAtBeginOfSegment(id);};
    auto predicate=[&](uint16_t id){return pos_.IsWeakCompoundVerbSuffix(id)||pos_.IsUnknown(id);};
    for(size_t i=0;i<=last;++i){
      const auto& part=segments->conversion_segment(i);const auto& top=part.candidate(0);
      units[i]={std::string_view(part.key().data(),part.key().size()),top.value,top.content_key,top.content_value,
          pos_.IsRekeyCopulaNominal(top.lid),pos_.IsRekeyCopulaNominal(top.rid),
          particle(top.lid),particle(top.rid),predicate(top.lid),predicate(top.rid)};
    }
    auto match=rekey::RepairNativeDuplicateParticle(
        std::span<const rekey::NativeParticleUnit>(units.data(),last+1));
    if(!match&&!predict)match=rekey::RepairNativeRepeatedCasePhrase(
        std::span<const rekey::NativeParticleUnit>(units.data(),last+1));
    if(!match&&!predict) {
      // Only query the real dictionary for an actual repeated native
      // nominal boundary, not every noun in the composition.
      for(size_t i=0;i<last;++i) {
        auto& first=units[i];const auto& next=units[i+1];
        if(!first.noun_left||!first.noun_right||!next.noun_left||
           first.reading!=first.content_key||first.surface!=first.content_value||
           (next.reading!=first.reading&&next.content_key!=first.reading)||
           (next.surface!=first.surface&&next.content_value!=first.surface))continue;
        const auto witness=dictionary.Lookup(first.reading);
        first.confirmed_action=!witness.surface.empty()&&witness.cost<=4200&&
            witness.surface==first.surface;
      }
      match=rekey::RepairNativeRepeatedAction(
          std::span<const rekey::NativeParticleUnit>(units.data(),last+1));
    }
    if(!match&&!punctuated){
      const MozcWorkNominals nouns(dictionary_,pos_,request.options());
      match=rekey::RepairNativeWorkObject(
          std::span<const rekey::NativeParticleUnit>(units.data(),last+1),
          policy,request.request().rekey_app_style(),nouns,dictionary);
    }
    if(!match&&!punctuated)match=rekey::RepairNativeCaseAction(
        std::span<const rekey::NativeParticleUnit>(units.data(),last+1),
        policy,request.request().rekey_app_style(),dictionary);
    if(match){
      auto it=std::find(native_offsets.begin(),native_offsets.begin()+last+1,match->offset);
      if(it==native_offsets.begin()+last+1)return false;
      native_te=true;te_start=static_cast<size_t>(it-native_offsets.begin());te_offset=match->offset;
      suggestion=std::move(match->suggestion);
    }
  }
  if(!suggestion&&aggressive&&exact_native_keys&&last>0){
    // The entire witnessed native window is copied except one independently
    // proven repeated span. Explicit selection consumes exactly these segments.
    suggestion=RepairNativeMultiBoundary(*segments,last,reading,dictionary_,pos_,request.options());
    if(suggestion){native_te=true;te_start=0;te_offset=0;}
  }
  if (!suggestion && aggressive && exact_native_keys &&
      Util::GetScriptType(reading)==Util::HIRAGANA) {
    const auto native_unit=[&](size_t index) {
      const Segment& part=segments->conversion_segment(index);
      const auto& top=part.candidate(0);
      return rekey::NativeTeUnit{
          std::string_view(part.key().data(),part.key().size()),
          top.value,top.content_key,top.content_value,
          pos_.IsWeakCompoundVerbSuffix(top.lid),
          pos_.IsWeakCompoundVerbSuffix(top.rid),
          pos_.IsTeSuffix(top.lid),pos_.IsTeSuffix(top.rid),
          pos_.IsVerbSuffix(top.lid),pos_.IsVerbSuffix(top.rid)};
    };
    for (size_t i=1;i<=last;++i) {
      const auto current=native_unit(i-1);
      const auto before=i>1?std::optional<rekey::NativeTeUnit>(native_unit(i-2)):std::nullopt;
      const bool te_boundary=rekey::NativeTeFormBoundary(current,before?&*before:nullptr);
      const bool polite_boundary=rekey::NativePoliteVerbBoundary(current);
      const auto& head=segments->conversion_segment(i-1).candidate(0);
      const bool negative_boundary=pos_.IsRekeyNegativeVerbStem(head.lid)&&
          pos_.IsRekeyNegativeVerbStem(head.rid)&&rekey::NativeNegativeVerbBoundary(current);
      const bool desire_boundary=pos_.IsRekeyDesireVerbStem(head.lid)&&
          pos_.IsRekeyDesireVerbStem(head.rid)&&polite_boundary;
      const bool copula_boundary=rekey::NativeCopulaBoundary(
          current,pos_.IsRekeyCopulaNominal(head.lid),
          pos_.IsRekeyCopulaNominal(head.rid));
      const bool noun_report_boundary=rekey::NativeCopulaBoundary(current,
          pos_.IsContentNoun(head.lid)&&!pos_.IsUniqueNoun(head.lid),
          pos_.IsContentNoun(head.rid)&&!pos_.IsUniqueNoun(head.rid));
      const bool terminal_boundary=pos_.IsRekeyTerminalVerb(head.lid)&&
          pos_.IsRekeyTerminalVerb(head.rid)&&rekey::NativeTerminalVerbBoundary(current);
      const bool adjective_boundary=rekey::NativeTerminalAdjectiveBoundary(
          current,pos_.IsRekeyTerminalAdjective(head.lid),
          pos_.IsRekeyTerminalAdjective(head.rid));
      const bool adjective_ku_boundary=rekey::NativeAdjectiveKuBoundary(current,
          pos_.IsRekeyContinuativeAdjective(head.lid),pos_.IsRekeyContinuativeAdjective(head.rid));
      bool before_stem=false;
      if(i>1&&before){
        const auto& prev=segments->conversion_segment(i-2).candidate(0);
        before_stem=pos_.IsRekeyPastStem(prev.lid)&&pos_.IsRekeyPastStem(prev.rid);
      }
      const bool past_boundary=rekey::NativePastBoundary(current,before?&*before:nullptr,
          pos_.IsRekeyPastStem(head.lid),pos_.IsRekeyPastMarker(head.lid),
          pos_.IsRekeyPastMarker(head.rid),before_stem);
      const auto previous_previous=i>2?std::optional<rekey::NativeTeUnit>(native_unit(i-3)):std::nullopt;
      const bool prior_te=before&&rekey::NativeTeFormBoundary(*before,previous_previous?&*previous_previous:nullptr);
      const bool aspect_boundary=rekey::NativeAspectBoundary(current,
          pos_.IsRekeyAspectAuxiliary(head.lid),pos_.IsRekeyAspectAuxiliary(head.rid),
          pos_.IsRekeyPastStem(head.lid)&&pos_.IsWeakCompoundVerbSuffix(head.lid),prior_te,
          before_stem&&before&&before->verb_left&&before->verb_right);
      bool prior_conditional_stem=false;
      if(i>1&&before){
        const auto& prev=segments->conversion_segment(i-2).candidate(0);
        prior_conditional_stem=pos_.IsRekeyConditionalStem(prev.lid)&&pos_.IsRekeyConditionalStem(prev.rid);
      }
      const bool conditional_boundary=rekey::NativeConditionalBoundary(current,before?&*before:nullptr,
          pos_.IsRekeyConditionalStem(head.lid),pos_.IsRekeyConditionalMarker(head.lid),
          pos_.IsRekeyConditionalMarker(head.rid),prior_conditional_stem);
      const bool merged_prefix=pos_.IsWeakCompoundVerbPrefix(head.lid);
      bool split_prefix=false;
      if(i>1&&before&&before->key=="お"&&before->value=="お"){
        const auto& marker=segments->conversion_segment(i-2).candidate(0);
        split_prefix=pos_.IsWeakCompoundVerbPrefix(marker.lid)&&
                     pos_.IsWeakCompoundVerbPrefix(marker.rid);
      }
      const bool honorific=rekey::NativeHonorificVerbBoundary(current,merged_prefix,split_prefix);
      if(!te_boundary&&!polite_boundary&&!honorific&&!negative_boundary&&!desire_boundary&&!copula_boundary&&!terminal_boundary&&!adjective_boundary&&!past_boundary&&!aspect_boundary&&!conditional_boundary&&!noun_report_boundary&&!adjective_ku_boundary)continue;
      std::string tail;
      for (size_t j=i;j<=last;++j)tail+=segments->conversion_segment(j).candidate(0).value;
      const size_t offset=native_offsets[i];
      bool reversible_preview=false;
      const auto typed=std::string_view(reading).substr(offset);
      const bool mixed_tail=tail!=typed;
      // Candidate planning still uses only known fixed grammatical tails.
      // Mixed surfaces are accepted later only when every transformed
      // lexical unit is wholly outside the edit and copied verbatim.
      const std::string_view grammar_witness=mixed_tail?typed:std::string_view(tail);
      std::optional<std::string> repaired;
      if(te_boundary)repaired=rekey::RepairTeFormAuxiliary(typed,grammar_witness,&reversible_preview);
      else if(honorific)repaired=rekey::RepairNativeHonorificAuxiliary(typed,grammar_witness,&reversible_preview);
      else {
        if(polite_boundary)repaired=rekey::RepairNativePoliteAuxiliary(typed,grammar_witness,&reversible_preview);
        if(!repaired&&negative_boundary)repaired=rekey::RepairNativeNegativeAuxiliary(typed,grammar_witness,&reversible_preview);
        if(!repaired&&desire_boundary)repaired=rekey::RepairNativeDesireAuxiliary(typed,grammar_witness,&reversible_preview);
        if(!repaired&&copula_boundary)repaired=rekey::RepairNativeCopulaAuxiliary(typed,grammar_witness,&reversible_preview);
        if(!repaired&&noun_report_boundary)
          repaired=rekey::RepairNativeNounReportConnector(typed,grammar_witness,&reversible_preview);
        if(!repaired&&adjective_ku_boundary)
          repaired=rekey::RepairNativeAdjectiveKu(typed,grammar_witness,&reversible_preview);
        if(!repaired&&terminal_boundary)repaired=rekey::RepairNativeTerminalClause(typed,grammar_witness,&reversible_preview);
        if(!repaired&&(terminal_boundary||adjective_boundary))
          repaired=rekey::RepairNativeJudgementClause(typed,grammar_witness,adjective_boundary,&reversible_preview);
        if(!repaired&&past_boundary)
          repaired=rekey::RepairNativePastClause(typed,grammar_witness,&reversible_preview);
        if(!repaired&&aspect_boundary)
          repaired=rekey::RepairNativeAspectClause(typed,grammar_witness,&reversible_preview);
        if(!repaired&&conditional_boundary)
          repaired=rekey::RepairNativeConditionalClause(typed,grammar_witness,&reversible_preview);
      }
      if(!predict&&!mixed_tail){
        uint32_t flags=0;
        if(te_boundary)flags|=rekey::kClauseTe;
        if(polite_boundary)flags|=rekey::kClausePolite;
        if(copula_boundary)flags|=rekey::kClauseCopula;
        if(honorific)flags|=rekey::kClauseHonorific;
        if(auto duplicate=rekey::RepairRepeatedCompletedAuxiliary(typed,tail,flags)){
          if(repaired&&*repaired!=*duplicate)return false;
          repaired=std::move(duplicate);
          reversible_preview=false;
        }
      }
      if (!repaired)continue;
      if(mixed_tail){
        std::array<rekey::NativeReadingSegment,8> units{};
        for(size_t j=i;j<=last;++j){
          const Segment& part=segments->conversion_segment(j);
          units[j-i]={std::string_view(part.key().data(),part.key().size()),part.candidate(0).value};
        }
        // Existing preview conditions remain mandatory. When a canonical
        // mixed form is returned, make it explicit-only; do not infer a
        // reversible live edit from kanji spelling.
        const bool preview_exact=reversible_preview&&
          rekey::IsReversibleLiveReadingEdit(typed,*repaired);
        auto preserved=rekey::PreserveNativeGrammarSurfaces(typed,*repaired,
            std::span<const rekey::NativeReadingSegment>(units.data(),last-i+1));
        if(!preserved)continue;
        repaired=std::move(preserved);
        reversible_preview=preview_exact;
      }
      if (native_te)return false;
      native_te=true;te_start=i;te_offset=offset;
      suggestion=rekey::Suggestion{rekey::Kind::kReading,std::move(*repaired),
                                   /*after_object=*/false,reversible_preview};
    }
  }
  if (!suggestion || (punctuated && !native_te)) return false;
  bool preview_qualified = aggressive &&
                           suggestion->kind == rekey::Kind::kReading &&
                           suggestion->reversible_live_preview;
  if (preview_qualified && !suggestion->live_preview_required_prefix.empty()) {
    // The witness describes the repaired action, not an earlier object
    // segment. Check the actual native scope, while leaving the prefix intact.
    const size_t witness_start = native_te ? te_start : suggestion->after_object ? action_start : 0;
    if (suggestion->after_object && witness_start == 0) {
      preview_qualified = false;
    } else {
      std::string native;
      for (size_t i = witness_start; i <= last; ++i)
        native += segments->conversion_segment(i).candidate(0).value;
      preview_qualified = native.starts_with(suggestion->live_preview_required_prefix);
    }
  }
  size_t target_segment = last;
  size_t span = 1;
  if (personal) {
    target_segment = personal_start;
    span = last - target_segment + 1;
    std::string native_suffix;
    for (size_t i = target_segment; i <= last; ++i) {
      native_suffix += segments->conversion_segment(i).candidate(0).value;
    }
    if (native_suffix == suggestion->value) return false;
  } else if (suggestion->after_object || after_subject || native_te) {
    // The prefix remains a native selection. Only the tail can be consumed
    // on explicit selection; it is never ranked above the native first.
    if (suggestion->after_object && action_top.empty()) return false;
    target_segment = native_te ? te_start : after_subject ? subject_start : action_start;
    span = last - target_segment + 1;
    std::string native_action;
    for (size_t i = target_segment; i <= last; ++i) {
      native_action += segments->conversion_segment(i).candidate(0).value;
    }
    if (native_action == suggestion->value) return false;
  } else if (suggestion->value.starts_with(prefix) &&
             suggestion->value.size() > prefix.size()) {
    suggestion->value.erase(0, prefix.size());
  } else {
    // Strong explicit conversion can offer a full reading repair when Mozc
    // split it through the typo. Consume the span only if explicitly selected.
    // Do not extend this to stylistic edits or live/partial predictions.
    if (last == 0 || predict || !policy.strong_candidates() ||
        suggestion->kind != rekey::Kind::kReading) {
      return false;
    }
    target_segment = 0;
    span = last + 1;
  }
  if(punctuated){
    // The alternative covers the same original terminal marks as literal
    // suffixes. The native first candidate and native lexical prefix stay.
    span+=full_last-last;
    suggestion->value+=terminal_marks;
  }
  if (personal || span > 1 || suggestion->after_object || after_subject || native_te) {
    for (size_t i = 0; i <= full_last; ++i) {
      const Segment& part = segments->conversion_segment(i);
      for (size_t j = 0; j < part.candidates_size(); ++j) {
        if (part.candidate(j).attributes &
            (Attribute::USER_DICTIONARY | Attribute::NO_MODIFICATION)) {
          return false;
        }
      }
    }
  }
  Segment* segment = segments->mutable_conversion_segment(target_segment);
  for (size_t i = 0; i < segment->candidates_size(); ++i) {
    const auto& existing = segment->candidate(i);
    if (existing.value == suggestion->value &&
        existing.effective_converted_segment_count() == span) {
      return false;
    }
  }
  const auto lid = segment->candidate(0).lid;
  const auto rid = segment->candidate(0).rid;
  const int cost = segment->candidate(0).cost;
  // Keep the original first. In standard mode leave the first alternate intact
  // as well, where possible. Never reorder or overwrite a native candidate.
  const int position = request.config().rekey_correction_level() == 2 &&
                               segment->candidates_size() > 1
                           ? 2
                           : 1;
  auto* candidate = segment->insert_candidate(position);
  if (candidate == nullptr) return false;
  candidate->lid = lid;
  candidate->rid = rid;
  candidate->cost = cost;
  candidate->key = std::string(segment->key());
  if (span > 1) {
    const size_t offset = personal ? personal_offset
                          : native_te ? te_offset
                          : after_subject ? subject_offset
                          : suggestion->after_object ? action_offset : 0;
    candidate->key = reading.substr(offset)+terminal_marks;
  }
  candidate->content_key = candidate->key;
  candidate->converted_segment_count = static_cast<uint32_t>(span);
  candidate->value = std::move(suggestion->value);
  candidate->content_value = candidate->value;
  candidate->category = converter::Candidate::OTHER;
  candidate->ranking_constraints |= converter::RankingConstraint::NO_TOP;
  if (preview_qualified) {
    candidate->ranking_constraints |=
        converter::RankingConstraint::REKEY_REVERSIBLE_LIVE_PREVIEW;
  }
  candidate->attributes |= Attribute::NO_LEARNING |
                           Attribute::NO_VARIANTS_EXPANSION |
                           Attribute::NO_EXTRA_DESCRIPTION;
  switch (suggestion->kind) {
    case rekey::Kind::kReading:
      candidate->description = "Rekey 読み補正";
      break;
    case rekey::Kind::kStyle:
      candidate->description = "Rekey 表現";
      break;
    case rekey::Kind::kCompletion:
      candidate->description = "Rekey 予測";
      break;
  }
  return true;
}

}  // namespace mozc
