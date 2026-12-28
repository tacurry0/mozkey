#include "rewriter/rekey_template_rewriter.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "absl/strings/string_view.h"
#include "base/config_file_stream.h"
#include "base/process_mutex.h"
#include "base/util.h"
#include "composer/composer.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/inner_segment.h"
#include "converter/segments.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/dictionary_token.h"
#include "request/options.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "rewriter/rekey_lexicon.h"
#include "rewriter/rekey_tools.h"

namespace mozc {
namespace {

bool IsAllowed(const ConversionRequest& request) {
  return request.request_type() == ConversionRequest::CONVERSION &&
         !request.options().used_in_predictor_realtime_conversion &&
         !request.incognito_mode() && !request.context().is_private_input() &&
         request.context().input_field_type() == commands::Context::NORMAL &&
         request.composer().GetInputFieldType() == commands::Context::NORMAL;
}

bool AllowsInlinePrediction(const ConversionRequest& request) {
  const auto level = request.config().rekey_correction_level();
  return (request.request_type() == ConversionRequest::PREDICTION ||
          request.request_type() == ConversionRequest::SUGGESTION) &&
         request.config().has_rekey_correction_level() &&
         level >= 2 && level <= 4 && request.config().use_dictionary_suggest() &&
         !request.config().presentation_mode() &&
         !request.incognito_mode() && !request.context().is_private_input() &&
         request.context().input_field_type() == commands::Context::NORMAL &&
         request.composer().GetInputFieldType() == commands::Context::NORMAL &&
         request.request().rekey_app_style() < 4 &&
         !request.options().used_in_predictor_realtime_conversion &&
         (rekey_tools::InlineReading(request.key())||
          (request.request().rekey_app_style()!=2&&
           rekey_tools::PunctuatedInlineStart(request.key(),level==4?rekey_tools::kLongInlineKeyBytes:192).has_value()));
}

bool HasPhrase(const ConversionRequest& request, absl::string_view key) {
  for (const auto& entry : request.config().rekey_phrases()) {
    // Multi-line text is available via explicit copy in the picker. Never
    // bypass the candidate filter to inject newlines into an application.
    if (entry.reading() == key && !entry.phrase().empty() &&
        entry.phrase().find_first_of("\n\r\t") == std::string::npos &&
        entry.phrase().find(rekey_tools::kManualTemplateMarker) == std::string::npos) return true;
  }
  for (const auto& entry : rekey_tools::kTemplates) {
    if (key == entry.key) return true;
  }
  return false;
}

struct ToolResult {
  std::string value;
  std::string description;
};

ToolResult QuickTool(const ConversionRequest& request, absl::string_view key) {
  if (key.size() > 96 || key.empty()) return {};
  if (key == "らいしゅう" || key == "来週" ||
      key.ends_with('=') || key.ends_with("＝")) {
    const std::string expr = rekey_tools::Normalize(key);
    if (request.config().use_date_conversion()) {
      std::string result = rekey_tools::Calendar(expr, rekey_tools::Today());
      if (!result.empty()) return {std::move(result), "Rekey 日付"};
    }
    if (request.config().use_calculator() && expr.ends_with('=')) {
      return {rekey_tools::Compute(std::string_view(expr).substr(0, expr.size() - 1)),
              "Rekey 計算・単位"};
    }
  }
  return {};
}

bool HasValue(const Segment& segment, absl::string_view value) {
  for (size_t i = 0; i < segment.candidates_size(); ++i) {
    if (segment.candidate(i).value == value) return true;
  }
  return false;
}

// Resolve ambiguous godan i-onbin from the actual local dictionary. Both
// exact terminal forms are checked; if either lookup is truncated or both
// match, keep the old conservative behavior. No fuzzy/key expansion, user
// entries, proper names, suffix tokens or spelling corrections are evidence.
enum class TerminalWitness { kAbsent, kExact, kUncertain };
TerminalWitness ExactTerminalWitness(
    const dictionary::DictionaryInterface& dictionary,
    dictionary::PosMatcher pos, std::string_view reading,
    std::string_view surface, ConversionOptions options) {
  options.kana_modifier_insensitive_conversion = false;
  options.enable_hyphenless_zipcode_alias = false;
  size_t seen = 0;
  bool matched = false;
  bool uncertain = false;
  dictionary::InlineCallback callback;
  callback.OnToken([&](absl::string_view key, absl::string_view actual,
                       const dictionary::Token& token) {
    using CB = dictionary::DictionaryInterface::Callback;
    if (++seen > 96) {
      uncertain = true;
      return CB::TRAVERSE_DONE;
    }
    if(key!=reading||actual!=reading||token.key!=reading||token.value!=surface)
      return CB::TRAVERSE_CONTINUE;
    if(token.attributes&dictionary::Token::USER_DICTIONARY){
      uncertain=true;
      return CB::TRAVERSE_DONE;
    }
    if(token.attributes==dictionary::Token::NONE&&
       pos.IsRekeyTerminalVerb(token.lid)&&pos.IsRekeyTerminalVerb(token.rid)&&
       !pos.IsUniqueNoun(token.lid)&&!pos.IsUniqueNoun(token.rid)){
      matched=true;
    }
    return CB::TRAVERSE_CONTINUE;
  });
  dictionary.LookupExact(reading,options,&callback);
  return uncertain ? TerminalWitness::kUncertain :
      matched ? TerminalWitness::kExact : TerminalWitness::kAbsent;
}

rekey_tools::IStemVoicing ResolveIStemVoicing(
    const dictionary::DictionaryInterface* dictionary,
    dictionary::PosMatcher pos,const converter::Candidate& base,
    std::string_view typed,ConversionOptions options) {
  using Evidence = rekey_tools::IStemVoicing;
  if(!dictionary||!pos.IsRekeyTeGenericTaStem(base.lid)||
     !base.content_key.ends_with("い")||!base.content_value.ends_with("い")||
     base.content_key.size()<6||base.content_value.size()<6||
     !typed.starts_with(base.content_key)||
     !base.value.starts_with(base.content_value))return Evidence::kUnknown;
  auto tail=typed.substr(base.content_key.size());
  if(std::string_view(base.value).substr(base.content_value.size())!=tail)
    return Evidence::kUnknown;
  if(!(tail.starts_with("て")||tail.starts_with("で")||
       tail.starts_with("た")||tail.starts_with("だ")))return Evidence::kUnknown;
  std::string reading=base.content_key.substr(0,base.content_key.size()-3);
  std::string surface=base.content_value.substr(0,base.content_value.size()-3);
  const auto plain=ExactTerminalWitness(*dictionary,pos,reading+"く",surface+"く",
       options);
  const auto voiced=ExactTerminalWitness(*dictionary,pos,reading+"ぐ",surface+"ぐ",
       options);
  if(plain==TerminalWitness::kExact&&voiced==TerminalWitness::kAbsent)
    return Evidence::kUnvoiced;
  if(voiced==TerminalWitness::kExact&&plain==TerminalWitness::kAbsent)
    return Evidence::kVoiced;
  return Evidence::kUnknown;
}

// Real-time prediction collapses several native clauses into one
// Candidate. Its lid is only the first unit's POS, not the final lexical
// predicate. Decode the exact native inner boundaries, and confirm the
// last lexical word against the local dictionary instead of trusting lid.
rekey_tools::PredicateProfile LexicalProfile(dictionary::PosMatcher pos,
    uint16_t lid,std::string_view reading){
  const bool polite=pos.IsRekeyDesireVerbStem(lid);
  const bool te=pos.IsRekeyTeVerbStem(lid)||(polite&&reading.ends_with("し"));
  return {polite,pos.IsRekeyNegativeVerbStem(lid),
    pos.IsRekeyCopulaNominal(lid),pos.IsRekeyTerminalAdjective(lid),
    te,pos.IsRekeyTeGenericTaStem(lid),pos.IsRekeyTerminalVerb(lid),
    te||(pos.IsRekeyPastStem(lid)&&reading.ends_with("かっ")),
    pos.IsRekeyConditionalStem(lid),
    pos.IsContentNoun(lid)&&!pos.IsUniqueNoun(lid),pos.IsRekeyContinuativeAdjective(lid)};
}

struct InnerPredicateWitness {
  rekey_tools::PredicateProfile profile;
  uint16_t lid;
};
std::optional<InnerPredicateWitness> FindInnerPredicate(
    const dictionary::DictionaryInterface& dictionary,
    dictionary::PosMatcher pos,std::string_view reading,
    std::string_view value,ConversionOptions options){
  options.kana_modifier_insensitive_conversion=false;
  options.enable_hyphenless_zipcode_alias=false;
  std::optional<InnerPredicateWitness> witness;
  bool ambiguous=false;
  size_t seen=0;
  dictionary::InlineCallback callback;
  callback.OnToken([&](absl::string_view key,absl::string_view actual,
                       const dictionary::Token& token){
    using CB=dictionary::DictionaryInterface::Callback;
    if(++seen>96){ambiguous=true;return CB::TRAVERSE_DONE;}
    if(key!=reading||actual!=reading||token.key!=reading||token.value!=value)
      return CB::TRAVERSE_CONTINUE;
    if(token.attributes!=dictionary::Token::NONE||
       token.lid!=token.rid||pos.IsUniqueNoun(token.lid)||pos.IsUniqueNoun(token.rid)){
      ambiguous=true;return CB::TRAVERSE_DONE;
    }
    const auto profile=LexicalProfile(pos,token.lid,reading);
    if(witness&&witness->profile!=profile){
      ambiguous=true;return CB::TRAVERSE_DONE;
    }
    if(!witness)witness=InnerPredicateWitness{profile,token.lid};
    return CB::TRAVERSE_CONTINUE;
  });
  dictionary.LookupExact(reading,options,&callback);
  if(ambiguous||!witness||!witness->profile.Any())return std::nullopt;
  return witness;
}

// The ordinary native predictor often exposes part of a connector as a
// second inner unit, e.g. 設定 | に関し. Read all exact lengths first,
// then require a system dictionary noun witness immediately before a
// known converted partial. No fuzzy match or borrowing a leading POS.
void OfferInnerConvertedNounConnector(const ConversionRequest& request,
    const converter::Candidate& base,dictionary::PosMatcher pos,
    const dictionary::DictionaryInterface& dictionary,
    rekey_tools::InlinePhraseCollector* picks,
    size_t suffix_key_at,size_t suffix_value_at){
  struct Unit {size_t ka,va,ck,cv;};
  std::vector<Unit> units;
  size_t ka=0,va=0;
  bool suffix_boundary=false;
  for(auto encoded:base.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
       len.content_value_len>len.value_len||ka+len.key_len>base.key.size()||
       va+len.value_len>base.value.size()||
       (len.content_key_len==0)!=(len.content_value_len==0))return;
    const auto key=std::string_view(base.key).substr(ka,len.key_len);
    const auto value=std::string_view(base.value).substr(va,len.value_len);
    if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
       (len.content_key_len&&!Util::IsValidUtf8(key.substr(0,len.content_key_len)))||
       (len.content_value_len&&!Util::IsValidUtf8(value.substr(0,len.content_value_len))))return;
    if(ka==suffix_key_at&&va==suffix_value_at)suffix_boundary=true;
    units.push_back({ka,va,len.content_key_len,len.content_value_len});
    ka+=len.key_len;va+=len.value_len;
  }
  if(!suffix_boundary||ka!=base.key.size()||va!=base.value.size())return;
  for(auto i=units.rbegin();i!=units.rend();++i){
    if(i->ka<suffix_key_at||i->va<suffix_value_at||i->ck<6||!i->cv)continue;
    const size_t ke=i->ka+i->ck,ve=i->va+i->cv;
    const auto tail_key=std::string_view(base.key).substr(ke);
    const auto tail_value=std::string_view(base.value).substr(ve);
    if(!rekey_tools::FindConvertedNounConnector(tail_key,tail_value))continue;
    // One exact lexical unit and exact explicitly typed suffix. The prefix
    // inside this uncommitted candidate is retained byte-for-byte.
    const auto lexical_key=std::string_view(base.key).substr(i->ka,i->ck);
    const auto lexical_value=std::string_view(base.value).substr(i->va,i->cv);
    if(Util::GetScriptType(lexical_key)!=Util::HIRAGANA)continue;
    const auto witness=FindInnerPredicate(dictionary,pos,lexical_key,lexical_value,request.options());
    if(!witness||!witness->profile.noun_connector)continue;
    const auto n=picks->values().size();
    rekey_tools::OfferConvertedNounConnector(
        std::string_view(base.key).substr(suffix_key_at),
        std::string_view(base.value).substr(suffix_value_at),
        std::string_view(base.key).substr(suffix_key_at,ke-suffix_key_at),
        std::string_view(base.value).substr(suffix_value_at,ve-suffix_value_at),
        true,picks);
    if(picks->values().size()!=n)return;
  }
}

void OfferSplitRawPredicate(const ConversionRequest& request,
    const converter::Candidate& base,dictionary::PosMatcher pos,
    const dictionary::DictionaryInterface& dictionary,
    rekey_tools::InlinePhraseCollector* picks,size_t suffix_key_at,size_t suffix_value_at){
  size_t ka=0,va=0;
  std::vector<rekey_tools::RawTailUnit> units;
  for(const auto encoded:base.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
       len.content_value_len>len.value_len||ka+len.key_len>base.key.size()||
       va+len.value_len>base.value.size())return;
    const auto key=std::string_view(base.key).substr(ka,len.key_len);
    const auto value=std::string_view(base.value).substr(va,len.value_len);
    const auto ck=key.substr(0,len.content_key_len),cv=value.substr(0,len.content_value_len);
    if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
       (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv)))return;
    units.push_back({key,value,ck,cv});ka+=len.key_len;va+=len.value_len;
  }
  const auto b=rekey_tools::FindSplitRawTail(base.key,base.value,units,suffix_key_at,suffix_value_at);
  if(!b)return;
  const auto lexical_key=std::string_view(base.key).substr(b->key_at,b->content_key_size);
  const auto lexical_value=std::string_view(base.value).substr(b->value_at,b->content_value_size);
  const auto tail=std::string_view(base.key).substr(b->key_at+b->content_key_size);
  const auto witness=FindInnerPredicate(dictionary,pos,lexical_key,lexical_value,request.options());
  if(!witness)return;
  converter::Candidate final;
  final.key=std::string(std::string_view(base.key).substr(b->key_at));
  final.value=std::string(std::string_view(base.value).substr(b->value_at));
  final.content_key=std::string(lexical_key);final.content_value=std::string(lexical_value);
  final.lid=witness->lid;
  const auto evidence=ResolveIStemVoicing(&dictionary,pos,final,final.key,request.options());
  rekey_tools::OfferWitnessedInnerPredicate(
      std::string_view(base.key).substr(suffix_key_at),
      std::string_view(base.value).substr(suffix_value_at),
      std::string_view(base.key).substr(suffix_key_at,b->key_at-suffix_key_at),
      std::string_view(base.value).substr(suffix_value_at,b->value_at-suffix_value_at),
      lexical_key,lexical_value,tail,witness->profile,evidence,picks,true);
}

void OfferConvertedFormalUnit(const ConversionRequest& request,
    const converter::Candidate& base,dictionary::PosMatcher pos,
    const dictionary::DictionaryInterface& dictionary,
    rekey_tools::InlinePhraseCollector* picks,size_t suffix_key_at,size_t suffix_value_at){
  struct Unit{size_t ka,va,ck,cv;};
  std::vector<Unit> units;
  size_t ka=0,va=0;bool suffix_boundary=false;
  if(base.inner_segment_boundary.empty()){
    if(suffix_key_at||suffix_value_at)return;
    if(base.content_key.empty()||base.content_value.empty()||
       !base.key.starts_with(base.content_key)||!base.value.starts_with(base.content_value)||
       !Util::IsValidUtf8(base.content_key)||!Util::IsValidUtf8(base.content_value))return;
    units.push_back({0,0,base.content_key.size(),base.content_value.size()});
    ka=base.key.size();va=base.value.size();suffix_boundary=true;
  }else{
    for(const auto encoded:base.inner_segment_boundary){
      const auto len=converter::DecodeLengths(encoded);
      if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
         len.content_value_len>len.value_len||ka+len.key_len>base.key.size()||
         va+len.value_len>base.value.size()||
         (len.content_key_len==0)!=(len.content_value_len==0))return;
      const auto key=std::string_view(base.key).substr(ka,len.key_len);
      const auto value=std::string_view(base.value).substr(va,len.value_len);
      if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
         (len.content_key_len&&!Util::IsValidUtf8(key.substr(0,len.content_key_len)))||
         (len.content_value_len&&!Util::IsValidUtf8(value.substr(0,len.content_value_len)))||
         (!len.content_key_len&&key!=value))return;
      if(ka==suffix_key_at&&va==suffix_value_at)suffix_boundary=true;
      units.push_back({ka,va,len.content_key_len,len.content_value_len});
      ka+=len.key_len;va+=len.value_len;
    }
  }
  if(!suffix_boundary||ka!=base.key.size()||va!=base.value.size())return;
  // Probe at most four recent independently converted lexical units.
  // A candidate is accepted only if its already-converted tail exactly
  // matches a complete canonical grammar prefix, including every byte
  // of any intervening native unit. No guessed segmentation or rewrites.
  size_t tried=0;
  for(auto i=units.rbegin();i!=units.rend()&&tried<4;++i){
    if(i->ka<suffix_key_at||i->va<suffix_value_at||i->ck<6||!i->cv)continue;
    const auto lk=std::string_view(base.key).substr(i->ka,i->ck);
    const auto lv=std::string_view(base.value).substr(i->va,i->cv);
    const auto tail=std::string_view(base.key).substr(i->ka+i->ck);
    const auto value_tail=std::string_view(base.value).substr(i->va+i->cv);
    if(lk==lv||tail==value_tail||value_tail.empty()||
       !rekey_tools::InlineKanaReading(tail,6)||Util::GetScriptType(lk)!=Util::HIRAGANA)continue;
    ++tried;
    const auto witness=FindInnerPredicate(dictionary,pos,lk,lv,request.options());
    if(!witness)continue;
    converter::Candidate raw;
    raw.key=std::string(lk)+std::string(tail);raw.value=std::string(lv)+std::string(tail);
    raw.content_key=std::string(lk);raw.content_value=std::string(lv);raw.lid=witness->lid;
    const auto evidence=ResolveIStemVoicing(&dictionary,pos,raw,raw.key,request.options());
    const auto before=picks->values().size();
    rekey_tools::OfferPreservedConvertedPredicate(
        std::string_view(base.key).substr(suffix_key_at),
        std::string_view(base.value).substr(suffix_value_at),
        std::string_view(base.key).substr(suffix_key_at,i->ka-suffix_key_at),
        std::string_view(base.value).substr(suffix_value_at,i->va-suffix_value_at),
        lk,lv,witness->profile,evidence,picks);
    if(picks->values().size()!=before)return;
  }
}

void OfferNativeInnerPredicate(const ConversionRequest& request,
    const converter::Candidate& base,dictionary::PosMatcher pos,
    const dictionary::DictionaryInterface* dictionary,
    rekey_tools::InlinePhraseCollector* picks,
    size_t suffix_key_at=0,size_t suffix_value_at=0,bool long_punctuated=false){
  if(!dictionary||!picks||base.inner_segment_boundary.size()<2||
     base.inner_segment_boundary.size()>(long_punctuated?rekey_tools::kLongInlineUnits:8)||base.key!=request.key())return;
  const size_t before_converted=picks->values().size();
  OfferInnerConvertedNounConnector(request,base,pos,*dictionary,picks,suffix_key_at,suffix_value_at);
  if(picks->values().size()!=before_converted)return;
  OfferSplitRawPredicate(request,base,pos,*dictionary,picks,suffix_key_at,suffix_value_at);
  if(picks->values().size()!=before_converted)return;
  OfferConvertedFormalUnit(request,base,pos,*dictionary,picks,suffix_key_at,suffix_value_at);
  if(picks->values().size()!=before_converted)return;
  size_t key_at=0,value_at=0,key_prefix=0,value_prefix=0;
  size_t content_key_size=0,content_value_size=0;
  bool suffix_boundary=false;
  // Validate lengths explicitly; InnerSegments' iterator deliberately
  // clamps inconsistent encoded data. Do not accept partial boundaries.
  for(const auto encoded:base.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(len.key_len==0||len.value_len==0||
       len.content_key_len>len.key_len||
       len.content_value_len>len.value_len||key_at+len.key_len>base.key.size()||
       value_at+len.value_len>base.value.size())return;
    const std::string_view key(base.key.data()+key_at,len.key_len);
    const std::string_view value(base.value.data()+value_at,len.value_len);
    const bool empty_content=len.content_key_len==0||len.content_value_len==0;
    if(empty_content&&!(suffix_key_at!=0&&key_at<suffix_key_at&&
       len.content_key_len==0&&len.content_value_len==0&&key==value&&
       rekey_tools::InlineClauseMark(key)))return;
    if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
       (!empty_content&&!Util::IsValidUtf8(key.substr(0,len.content_key_len)))||
       (!empty_content&&!Util::IsValidUtf8(value.substr(0,len.content_value_len))))return;
    if(key_at==suffix_key_at&&value_at==suffix_value_at)suffix_boundary=true;
    key_prefix=key_at;value_prefix=value_at;
    content_key_size=len.content_key_len;content_value_size=len.content_value_len;
    key_at+=len.key_len;value_at+=len.value_len;
  }
  if(key_at!=base.key.size()||value_at!=base.value.size()||
     content_key_size<6||key_prefix==0||value_prefix==0||!suffix_boundary||
     key_prefix<suffix_key_at||value_prefix<suffix_value_at)return;
  const auto last_key=std::string_view(base.key).substr(key_prefix);
  const auto last_value=std::string_view(base.value).substr(value_prefix);
  const auto lexical_key=last_key.substr(0,content_key_size);
  const auto lexical_value=last_value.substr(0,content_value_size);
  const auto tail=last_key.substr(content_key_size);
  if(tail.empty()||last_value.substr(content_value_size)!=tail||
     Util::GetScriptType(lexical_key)!=Util::HIRAGANA)return;
  const auto witness=FindInnerPredicate(*dictionary,pos,lexical_key,lexical_value,request.options());
  if(!witness)return;
  converter::Candidate final;
  final.key=std::string(last_key);final.value=std::string(last_value);
  final.content_key=std::string(lexical_key);final.content_value=std::string(lexical_value);
  final.lid=witness->lid;
  const auto evidence=ResolveIStemVoicing(dictionary,pos,final,last_key,request.options());
  rekey_tools::OfferWitnessedInnerPredicate(
      std::string_view(base.key).substr(suffix_key_at),
      std::string_view(base.value).substr(suffix_value_at),
      std::string_view(base.key).substr(suffix_key_at,key_prefix-suffix_key_at),
      std::string_view(base.value).substr(suffix_value_at,value_prefix-suffix_value_at),
      lexical_key,lexical_value,tail,witness->profile,evidence,picks,suffix_key_at!=0);
}

// Keep all registered readings, even picker-only/invalid bodies, so
// explicit user choices block competing guesses in every matching route.
std::vector<std::string> RegisteredPhraseTypoCandidates(
    const ConversionRequest& request,std::string_view typed,
    std::string_view native,std::string_view prefix={}) {
  if(typed.size()<18||typed.size()>96||
     request.config().rekey_phrases_size()==0||request.config().rekey_phrases_size()>500||
     !rekey::FindTerms(typed).empty()||!rekey::FindTermPrefixes(typed).empty())return {};
  std::vector<rekey_tools::PersonalPhrasePrefix> rows;
  rows.reserve(request.config().rekey_phrases_size());
  for(const auto& entry:request.config().rekey_phrases())
    rows.push_back({entry.reading(),Util::IsValidUtf8(entry.phrase())?std::string_view(entry.phrase()):std::string_view{},entry.favorite()});
  return rekey_tools::PersonalPhraseCorrectionsWithNativePrefix(typed,native,prefix,rows);
}

// The candidate's own inner segment metadata is the only source of the
// exact typed prefix. No lookbehind into committed application text.
void OfferNativeBoundaryPrefix(const ConversionRequest& request,
    const converter::Candidate& native,rekey_tools::InlinePhraseCollector* picks,
    std::vector<std::string>* typo_fallback,
    std::vector<std::string>* personal_typo_fallback) {
  if(!picks||native.inner_segment_boundary.size()<2||native.inner_segment_boundary.size()>8||
     native.key!=request.key())return;
  constexpr uint32_t unsafe=converter::Attribute::USER_DICTIONARY|
      converter::Attribute::NO_MODIFICATION|converter::Attribute::COMMAND_CANDIDATE|
      converter::Attribute::PARTIALLY_KEY_CONSUMED|converter::Attribute::NUMBER|
      converter::Attribute::NO_LEARNING|converter::Attribute::DISABLE_RESCORING;
  if((native.attributes&unsafe)||!native.proper_noun_spans.empty()||
     !Util::IsValidUtf8(native.value))return;
  for(ConstChar32Iterator it(native.value);!it.Done();it.Next()){
    const auto script=Util::GetScriptType(it.Get());
    if(script!=Util::HIRAGANA&&script!=Util::KATAKANA&&script!=Util::KANJI)return;
  }
  size_t ka=0,va=0;
  std::vector<rekey::EmbeddedITUnit> units;
  for(const auto encoded:native.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
       len.content_value_len>len.value_len||ka+len.key_len>native.key.size()||
       va+len.value_len>native.value.size())return;
    std::string_view key(native.key.data()+ka,len.key_len),value(native.value.data()+va,len.value_len);
    auto ck=key.substr(0,len.content_key_len),cv=value.substr(0,len.content_value_len);
    if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
       (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv)))return;
    if((ck.empty()||cv.empty())&&key!=value)return;
    units.push_back({key,value,ck,cv,true});
    ka+=len.key_len;va+=len.value_len;
  }
  if(ka!=native.key.size()||va!=native.value.size())return;
  if(const auto clause=rekey::FindEmbeddedClauseBoundary(units);clause){
    rekey_tools::InlinePhraseCollector suffix(clause->typed_suffix);
    // Personal phrases retain favorite-first priority inside a witnessed
    // uncommitted clause. Only strings explicitly registered by the user
    // and ordinary fixed work phrases can complete a partly typed suffix.
    // The already converted native prefix is never rewritten.
    const auto offer=[&](std::string_view reading,std::string_view value){
      if(!Util::IsValidUtf8(value)||clause->value_prefix.size()+value.size()>240||
         clause->reading_prefix.size()+reading.size()>192)return;
      // Reuse the same strict prefix, controls, duplicate and template
      // safeguards as the original whole-reading inline suggestions.
      const auto before=suffix.values().size();
      suffix.Offer(reading,value);
      if(suffix.values().size()>before)
        picks->Offer(clause->reading_prefix+std::string(reading),
                     clause->value_prefix+std::string(value));
    };
    for(bool favorite:{true,false})
      for(const auto& entry:request.config().rekey_phrases())
        if(entry.favorite()==favorite)offer(entry.reading(),entry.phrase());
    for(const auto& seed:rekey_tools::kInlinePhrases)
      if(std::string_view(seed.category)!="挨拶")offer(seed.key,seed.value);
    if(personal_typo_fallback&&picks->values().empty())
      *personal_typo_fallback=RegisteredPhraseTypoCandidates(
          request,clause->typed_suffix,native.value,clause->value_prefix);
  }
  if(request.config().enable_rekey_lexicon()&&picks->values().size()<3)
    for(const auto& prediction:rekey::FindEmbeddedITPredictions(units))
      picks->Offer(prediction.reading,prediction.value);
  if(typo_fallback&&picks->values().empty())
    for(const auto& prediction:rekey::FindEmbeddedITTypoPredictions(units))
      typo_fallback->push_back(prediction.value);
}

// Earlier native numeric units and exact known catalog terms only.
// Unrelated ASCII stays protected; top candidate and all authored reading
// bytes are retained.
bool KnownNativeMixedContinuation(const ConversionRequest& request,
    const converter::Candidate& base,std::optional<std::pair<size_t,size_t>>* suffix,
    std::vector<rekey_tools::InlineNativeUnit>* exact_units){
  const bool technical=rekey_tools::InlineNativeHasTechnicalAscii(base.value);
  const bool numeric=rekey_tools::InlineNativeHasDigits(base.value);
  if(request.config().rekey_correction_level()!=4||(!technical&&!numeric)||
     (technical&&!request.config().enable_rekey_lexicon())||
     base.key!=request.key()||base.inner_segment_boundary.size()<2||base.inner_segment_boundary.size()>8)return false;
  for(ConstChar32Iterator it(base.value);!it.Done();it.Next()){
    const auto cp=it.Get();
    if((cp>=0x41&&cp<=0x5a)||(cp>=0x61&&cp<=0x7a)||(cp>=0x30&&cp<=0x39)||
       (cp>=0xff10&&cp<=0xff19)||cp==0x20)continue;
    const auto script=Util::GetScriptType(cp);
    if(script!=Util::HIRAGANA&&script!=Util::KATAKANA&&script!=Util::KANJI)return false;
  }
  size_t ka=0,va=0;
  std::vector<rekey_tools::InlineNativeUnit> units;
  for(auto encoded:base.inner_segment_boundary){
    const auto len=converter::DecodeLengths(encoded);
    if(!len.key_len||!len.value_len||!len.content_key_len||!len.content_value_len||
       len.content_key_len>len.key_len||len.content_value_len>len.value_len||
       ka+len.key_len>base.key.size()||va+len.value_len>base.value.size())return false;
    const auto k=std::string_view(base.key).substr(ka,len.key_len),v=std::string_view(base.value).substr(va,len.value_len);
    const auto ck=k.substr(0,len.content_key_len),cv=v.substr(0,len.content_value_len);
    if(!Util::IsValidUtf8(k)||!Util::IsValidUtf8(v)||!Util::IsValidUtf8(ck)||!Util::IsValidUtf8(cv))return false;
    units.push_back({k,v,ck,cv});ka+=len.key_len;va+=len.value_len;
  }
  const auto exact=[](std::string_view reading,std::string_view value){
    if(!rekey_tools::InlineNativeHasTechnicalAscii(value))return false;
    for(const auto& term:rekey::FindTerms(reading))
      if((term.domain==rekey::kIT||term.domain==rekey::kWeb)&&term.text==value)return true;
    return false;
  };
  const bool valid=(!technical||rekey_tools::UnpunctuatedTechnicalWitness(request.key(),base.value,units,exact))&&
      (!numeric||rekey_tools::UnpunctuatedNumericWitness(request.key(),base.value,units));
  if(valid&&suffix)*suffix=rekey_tools::UnpunctuatedMixedSuffix(request.key(),base.value,units,exact,
      request.config().enable_rekey_lexicon());
  if(valid&&exact_units)*exact_units=std::move(units);
  return valid;
}

// Only the current fully resolved reading is replaced, and only when
// the user picks a visible non-top candidate. Not a zero-query prediction.
bool AddInlinePredictions(const ConversionRequest& request, Segments* segments,
                          const std::optional<dictionary::PosMatcher>& pos,
                          const dictionary::DictionaryInterface* dictionary) {
  if (!AllowsInlinePrediction(request) || !segments || segments->resized() ||
      segments->conversion_segments_size() != 1) return false;
  const auto& composer = request.composer();
  if (composer.GetCursor() != composer.GetLength() ||
      (composer.GetLength() > 0 &&
       composer.GetQueryForConversion() != request.key())) return false;
  auto* segment = segments->mutable_conversion_segment(0);
  if (segment->segment_type() != Segment::FREE ||
      segment->key() != request.key() || segment->candidates_size() == 0)
    return false;
  const auto& native = segment->candidate(0);
  constexpr uint32_t blocked = converter::Attribute::USER_DICTIONARY |
      converter::Attribute::NO_MODIFICATION | converter::Attribute::COMMAND_CANDIDATE |
      converter::Attribute::PARTIALLY_KEY_CONSUMED | converter::Attribute::NUMBER;
  if ((native.attributes & blocked) || !native.proper_noun_spans.empty()) return false;

  // The three-slot budget spans every source and every rewrite of the
  // same segment. Existing predictions keep their order and consume slots;
  // a second pass must not append a lower-priority dictionary completion.
  constexpr size_t kPredictionLimit = 3;
  size_t prior_predictions = 0;
  size_t position = 1;
  for (size_t i = 1; i < segment->candidates_size(); ++i) {
    const auto& c = segment->candidate(i);
    if (c.key == request.key() && c.description == "Rekey 予測") {
      ++prior_predictions;
      position = i + 1;
    }
  }
  if (prior_predictions >= kPredictionLimit) return false;

  std::vector<std::string> predictions,embedded_typo,embedded_personal_typo;
  // New typo rescue is subordinate to all exact/native/personal predictions.
  // Only an ordinary fully typed phonetic witness is eligible. Never
  // compete with personal dictionaries, even when not the first candidate.
  constexpr uint32_t typo_unsafe=blocked|converter::Attribute::NO_LEARNING|
      converter::Attribute::DISABLE_RESCORING;
  bool allow_personal_typo=prior_predictions==0&&
      request.config().use_spelling_correction()&&request.config().rekey_correction_level()==4&&
      request.request().rekey_app_style()!=2&&native.key==request.key()&&
      !(native.attributes&typo_unsafe)&&
      (!pos||(!pos->IsUniqueNoun(native.lid)&&!pos->IsUniqueNoun(native.rid)));
  bool allow_it_typo=allow_personal_typo&&request.config().enable_rekey_lexicon();
  for(const auto& c:segment->candidates())
    if(c->attributes&(converter::Attribute::USER_DICTIONARY|
       converter::Attribute::NO_MODIFICATION|converter::Attribute::COMMAND_CANDIDATE))allow_it_typo=allow_personal_typo=false;
  for(const auto& rule:request.config().rekey_typo_rules())
    if(!rule.typed().empty()&&request.key().find(rule.typed())!=request.key().npos)allow_it_typo=allow_personal_typo=false;
  for(const auto& entry:request.config().rekey_phrases())
    if(!entry.reading().empty()&&(std::string_view(request.key().data(),request.key().size()).ends_with(entry.reading())||
       entry.reading().starts_with(request.key())))allow_it_typo=false;
  // User-only typo completion is subordinate to every existing prediction.
  // Keep full readings even if their body is picker-only/invalid so those
  // explicit registrations still block a competing typo guess.
  const auto personal_typo=[&](std::string_view typed,std::string_view surface){
    if(!allow_personal_typo)return std::vector<std::string>{};
    return RegisteredPhraseTypoCandidates(request,typed,surface);
  };
  const bool long_punctuated=request.key().size()>192;
  const size_t key_limit=long_punctuated?rekey_tools::kLongInlineKeyBytes:192;
  const size_t value_limit=long_punctuated?rekey_tools::kLongInlineValueBytes:216;
  const auto suffix_key_at=rekey_tools::PunctuatedInlineStart(request.key(),key_limit);
  if(suffix_key_at){
    // Never reconstruct earlier clauses from a different candidate. The
    // exact ordinary top must witness every delimiter and all native text.
    constexpr uint32_t unsafe=blocked|converter::Attribute::NO_LEARNING|
        converter::Attribute::DISABLE_RESCORING;
    if(native.key!=request.key()||(native.attributes&unsafe)||
       !Util::IsValidUtf8(native.value)||native.value.empty())return false;
    const auto suffix_value_at=rekey_tools::PunctuatedNativeStart(request.key(),native.value,key_limit,value_limit);
    if(!suffix_value_at)return false;
    const auto native_prefix=std::string_view(native.value).substr(0,*suffix_value_at);
    const auto native_suffix=std::string_view(native.value).substr(*suffix_value_at);
    const auto ordinary_surface=[](std::string_view text,bool digits,bool technical){
      for(ConstChar32Iterator it(text);!it.Done();it.Next()){
        const auto cp=it.Get();
        if(cp==0x3001||cp==0x3002||cp==0xff01||cp==0xff1f||
           cp==0x2c||cp==0xff0c||cp==0x2e||cp==0xff0e||cp==0x3f||cp==0x21)continue;
        if(digits&&((cp>=0x30&&cp<=0x39)||(cp>=0xff10&&cp<=0xff19)))continue;
        if(technical&&((cp>=0x41&&cp<=0x5a)||(cp>=0x61&&cp<=0x7a)||cp==0x20))continue;
        const auto script=Util::GetScriptType(cp);
        if(script!=Util::HIRAGANA&&script!=Util::KATAKANA&&script!=Util::KANJI)return false;
      }
      return true;
    };
    const bool technical_prefix=rekey_tools::InlineNativeHasTechnicalAscii(native_prefix);
    if(technical_prefix&&!request.config().enable_rekey_lexicon())return false;
    if(!ordinary_surface(native_prefix,true,technical_prefix)||!ordinary_surface(native_suffix,false,false))return false;
    const bool numeric_prefix=rekey_tools::InlineNativeHasDigits(native_prefix);
    if(long_punctuated||numeric_prefix||technical_prefix){
      if(request.config().rekey_correction_level()!=4||
         native.inner_segment_boundary.size()<2||
         native.inner_segment_boundary.size()>rekey_tools::kLongInlineUnits)return false;
      size_t ka=0,va=0;
      std::vector<rekey_tools::InlineNativeUnit> units;
      for(auto encoded:native.inner_segment_boundary){
        const auto len=converter::DecodeLengths(encoded);
        if(!len.key_len||!len.value_len||len.content_key_len>len.key_len||
           len.content_value_len>len.value_len||ka+len.key_len>native.key.size()||
           va+len.value_len>native.value.size())return false;
        const auto key=std::string_view(native.key).substr(ka,len.key_len);
        const auto value=std::string_view(native.value).substr(va,len.value_len);
        const auto ck=key.substr(0,len.content_key_len),cv=value.substr(0,len.content_value_len);
        if(!Util::IsValidUtf8(key)||!Util::IsValidUtf8(value)||
           (!ck.empty()&&!Util::IsValidUtf8(ck))||(!cv.empty()&&!Util::IsValidUtf8(cv))||
           ((ck.empty()||cv.empty())&&!(ck.empty()&&cv.empty()&&key==value&&rekey_tools::InlineClauseMark(key))))return false;
        units.push_back({key,value,ck,cv});ka+=len.key_len;va+=len.value_len;
      }
      if(long_punctuated&&!rekey_tools::LongPunctuatedWitness(request.key(),native.value,units))return false;
      if(numeric_prefix&&!rekey_tools::NumericPunctuatedPrefixWitness(request.key(),native.value,units))return false;
      if(technical_prefix){
        const auto exact_it=[](std::string_view reading,std::string_view value){
          if(!rekey_tools::InlineNativeHasTechnicalAscii(value))return false;
          for(const auto& term:rekey::FindTerms(reading))
            if((term.domain==rekey::kIT||term.domain==rekey::kWeb)&&term.text==value)return true;
          return false;
        };
        if(!rekey_tools::TechnicalPunctuatedPrefixWitness(request.key(),native.value,units,exact_it))return false;
      }
    }
    const auto suffix=std::string_view(request.key()).substr(*suffix_key_at);
    const auto value=std::string_view(native.value).substr(*suffix_value_at);
    const std::string prefix=native.value.substr(0,*suffix_value_at);
    rekey_tools::InlinePhraseCollector picks(suffix);
    for(bool favorite:{true,false})
      for(const auto& entry:request.config().rekey_phrases())
        if(entry.favorite()==favorite&&Util::IsValidUtf8(entry.phrase())&&
           !HasValue(*segment,prefix+entry.phrase()))picks.Offer(entry.reading(),entry.phrase());
    for(const auto& seed:rekey_tools::kInlinePhrases)
      if(!HasValue(*segment,prefix+std::string(seed.value)))picks.Offer(seed.key,seed.value);
    const size_t before=picks.values().size();
    rekey_tools::OfferSentenceContinuations(suffix,value,&picks);
    if(picks.values().size()==before&&pos&&dictionary&&
       !pos->IsUniqueNoun(native.lid)&&!pos->IsUniqueNoun(native.rid)&&
       pos->IsFunctional(native.rid))
      OfferNativeInnerPredicate(request,native,*pos,dictionary,&picks,*suffix_key_at,*suffix_value_at,long_punctuated);
    if(request.config().enable_rekey_lexicon()&&picks.values().size()<3)
      for(const auto* term:rekey::FindITPrefixCandidates(suffix))
        if(!HasValue(*segment,prefix+std::string(term->text)))
          picks.Offer(term->key,term->text);
    for(const auto& completion:picks.values())
      if(prefix.size()+completion.size()<=(long_punctuated?rekey_tools::kLongInlineValueBytes:240))predictions.push_back(prefix+completion);
    if(allow_it_typo&&predictions.empty())
      for(const auto* t:rekey::FindTechnicalPrefixTypo(suffix,value,true))
        if(prefix.size()+t->text.size()<=(long_punctuated?rekey_tools::kLongInlineValueBytes:240))
          predictions.push_back(prefix+std::string(t->text));
    if(predictions.empty())
      for(const auto& text:personal_typo(suffix,value))
        if(prefix.size()+text.size()<=(long_punctuated?rekey_tools::kLongInlineValueBytes:240))
          predictions.push_back(prefix+text);
  }else{
  rekey_tools::InlinePhraseCollector picks(request.key());
  for (bool favorite : {true, false}) {
    for (const auto& entry : request.config().rekey_phrases()) {
      if (entry.favorite() == favorite && Util::IsValidUtf8(entry.phrase()) &&
          !HasValue(*segment, entry.phrase())) {
        picks.Offer(entry.reading(), entry.phrase());
      }
    }
  }
  if (request.request().rekey_app_style() != 2) {
    for (const auto& seed : rekey_tools::kInlinePhrases) {
      if (!HasValue(*segment, seed.value)) picks.Offer(seed.key, seed.value);
    }
  }
  // Use an exact-reading native candidate as the clause prefix. Do not use
  // a predictive candidate that has already consumed untyped reading.
  // Keep this optional and never read surrounding application text.
  if (request.request().rekey_app_style() != 2) {
    constexpr uint32_t unsafe = blocked | converter::Attribute::NO_LEARNING |
        converter::Attribute::DISABLE_RESCORING;
    for (size_t i = 0; i < std::min<size_t>(segment->candidates_size(), 8); ++i) {
      const auto& base = segment->candidate(i);
      if (base.key != request.key() || (base.attributes & unsafe) ||
          !base.proper_noun_spans.empty() || base.value.empty() ||
          !Util::IsValidUtf8(base.value)) continue;
      bool ordinary = true;
      for (ConstChar32Iterator it(base.value); !it.Done(); it.Next()) {
        const auto script = Util::GetScriptType(it.Get());
        if (script != Util::HIRAGANA && script != Util::KATAKANA &&
            script != Util::KANJI) { ordinary = false; break; }
      }
      if(!ordinary){
        std::optional<std::pair<size_t,size_t>> suffix;
        std::vector<rekey_tools::InlineNativeUnit> exact_units;
        if(i==0&&KnownNativeMixedContinuation(request,base,&suffix,&exact_units)){
          const size_t count=picks.values().size();
          if(suffix&&request.config().rekey_phrases_size()>0&&request.config().rekey_phrases_size()<=500){
            std::vector<rekey_tools::PersonalPhrasePrefix> rows;
            rows.reserve(request.config().rekey_phrases_size());
            for(const auto& entry:request.config().rekey_phrases())
              if(Util::IsValidUtf8(entry.phrase()))rows.push_back({entry.reading(),entry.phrase(),entry.favorite()});
            rekey_tools::OfferRegisteredAfterMixedPrefix(request.key(),base.value,exact_units,*suffix,rows,&picks);
          }
          if(picks.values().size()==count)rekey_tools::OfferSentenceContinuations(request.key(),base.value,&picks);
          // Only the independent Japanese suffix after every mixed unit
          // can be evaluated with the exact system dictionary. The native
          // prefix is immutable; no arbitrary mixed POS/typo inference.
          if(picks.values().size()==count&&suffix&&pos&&dictionary&&
             !pos->IsUniqueNoun(base.rid)&&pos->IsFunctional(base.rid)){
            const auto [ka,va]=*suffix;
            const auto key=std::string_view(base.key),value=std::string_view(base.value);
            rekey_tools::InlinePhraseCollector tail(key.substr(ka));
            OfferNativeInnerPredicate(request,base,*pos,dictionary,&tail,ka,va);
            for(size_t j=0;j<tail.values().size();++j){
              const std::string candidate=std::string(value.substr(0,va))+tail.values()[j];
              // Do not even rewrite an already converted suffix. Only
              // longer candidates preserving the entire native top.
              if(candidate.starts_with(value)&&candidate.size()>value.size())
                picks.Offer(std::string(key.substr(0,ka))+tail.readings()[j],candidate);
            }
          }
          if(allow_personal_typo&&picks.values().empty()&&suffix&&
             request.config().rekey_phrases_size()>0&&request.config().rekey_phrases_size()<=500){
            std::vector<rekey_tools::PersonalPhrasePrefix> rows;
            rows.reserve(request.config().rekey_phrases_size());
            // Include picker-only and invalid bodies as conflict witnesses.
            for(const auto& entry:request.config().rekey_phrases())
              rows.push_back({entry.reading(),Util::IsValidUtf8(entry.phrase())?std::string_view(entry.phrase()):std::string_view{},entry.favorite()});
            const auto can_repair=[](std::string_view tail){
              return rekey::FindTerms(tail).empty()&&rekey::FindTermPrefixes(tail).empty();
            };
            embedded_personal_typo=rekey_tools::PersonalCorrectionAfterMixedPrefix(
                request.key(),base.value,exact_units,*suffix,rows,can_repair);
          }
          // Never reconstruct the witnessed native prefix from an alternative.
          break;
        }
        continue;
      }
      const size_t before = picks.values().size();
      rekey_tools::OfferSentenceContinuations(request.key(), base.value, &picks);
      if(picks.values().size()==before&&pos&&
         !pos->IsUniqueNoun(base.lid)&&!pos->IsUniqueNoun(base.rid)&&
         pos->IsFunctional(base.rid)) {
        // The entire native candidate begins at an independently conjugated
        // lexical predicate. Content boundaries, not a guessed spelling,
        // identify the exact already-converted stem.
        auto valid_reading=[](absl::string_view key){
          if(key.size()<6||!Util::IsValidUtf8(key))return false;
          return Util::GetScriptType(key)==Util::HIRAGANA;
        };
        if(base.inner_segment_boundary.size()>1){
          OfferNativeInnerPredicate(request,base,*pos,dictionary,&picks);
        }else if(valid_reading(base.content_key)){
          rekey_tools::OfferPredicateContinuations(
              request.key(),base.value,base.content_key,base.content_value,
              pos->IsRekeyDesireVerbStem(base.lid),pos->IsRekeyNegativeVerbStem(base.lid),&picks);
          if(picks.values().size()==before){
            rekey_tools::OfferAdjectiveKuContinuations(request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyContinuativeAdjective(base.lid),&picks);
          }
          if(picks.values().size()==before){
            rekey_tools::OfferNounReportConnectors(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsContentNoun(base.lid)&&!pos->IsUniqueNoun(base.lid),&picks);
          }
          if(picks.values().size()==before){
            rekey_tools::OfferCopulaContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyCopulaNominal(base.lid),
                pos->IsRekeyTerminalAdjective(base.lid),&picks);
          }
          auto evidence=rekey_tools::IStemVoicing::kUnknown;
          if(picks.values().size()==before){
            evidence=ResolveIStemVoicing(dictionary,*pos,base,request.key(),request.options());
            rekey_tools::OfferTeContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyTeVerbStem(base.lid)||
                    (pos->IsRekeyDesireVerbStem(base.lid)&&base.content_key.ends_with("し")),
                pos->IsRekeyTeGenericTaStem(base.lid),&picks,evidence);
          }
          if(picks.values().size()==before){
            const bool compatible_past=pos->IsRekeyTeVerbStem(base.lid)||
                (pos->IsRekeyDesireVerbStem(base.lid)&&base.content_key.ends_with("し"))||
                (pos->IsRekeyPastStem(base.lid)&&base.content_key.ends_with("かっ"));
            rekey_tools::OfferClauseContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyTerminalVerb(base.lid),pos->IsRekeyTerminalAdjective(base.lid),
                compatible_past,pos->IsRekeyTeGenericTaStem(base.lid),
                pos->IsRekeyConditionalStem(base.lid),&picks,evidence);
          }
          if(picks.values().size()==before&&dictionary)
            OfferConvertedFormalUnit(request,base,*pos,*dictionary,&picks,0,0);
        }
      }
      if (picks.values().size() > before || picks.values().size() == 3) break;
    }
  }
  if(request.request().rekey_app_style()!=2&&
     picks.values().size()<3&&(!pos||(!pos->IsUniqueNoun(native.lid)&&!pos->IsUniqueNoun(native.rid))))
    OfferNativeBoundaryPrefix(request,native,&picks,allow_it_typo?&embedded_typo:nullptr,
                              allow_personal_typo?&embedded_personal_typo:nullptr);
  // Re-use the real IT/business catalog for prefix suggestions, rather than
  // waiting until the full reading and Space. Never learn from this path.
  if (request.config().enable_rekey_lexicon() &&
      request.request().rekey_app_style() != 2 && picks.values().size() < 3) {
    auto terms = rekey::FindTermPrefixes(request.key());
    std::vector<const rekey::Term*> ordered;
    for (const auto& term : terms) {
      if ((term.domain == rekey::kIT || term.domain == rekey::kBusiness) &&
          !HasValue(*segment, term.text)) ordered.push_back(&term);
    }
    // Prefer the shortest complete term over its longer compound forms.
    std::stable_sort(ordered.begin(), ordered.end(), [](auto* a, auto* b) {
      return a->key.size() < b->key.size();
    });
    for (const auto* term : ordered) {
      if (picks.values().size() == 3) break;
      picks.Offer(term->key, term->text);
    }
  }
    predictions=picks.values();
    if(allow_it_typo&&predictions.empty()){
      if(!embedded_typo.empty())predictions=std::move(embedded_typo);
      else for(const auto* t:rekey::FindTechnicalPrefixTypo(request.key(),native.value))
        predictions.emplace_back(t->text);
    }
    if(predictions.empty())predictions=personal_typo(request.key(),native.value);
    if(predictions.empty())predictions=std::move(embedded_personal_typo);
  }
  const auto lid = native.lid;
  const auto rid = native.rid;
  const auto cost = native.cost;
  const size_t first_position = position;
  for (const auto& value : predictions) {
    if (prior_predictions + position - first_position >= kPredictionLimit) break;
    if (HasValue(*segment, value)) continue;
    bool safe = true;
    for (ConstChar32Iterator it(value); !it.Done(); it.Next()) {
      if (!Util::IsAcceptableCharacterAsCandidate(it.Get())) {
        safe = false;
        break;
      }
    }
    if (!safe) continue;
    auto* c = segment->insert_candidate(position);
    if (!c) break;
    c->lid = lid;
    c->rid = rid;
    c->cost = cost;
    c->key = c->content_key = std::string(request.key());
    c->value = c->content_value = value;
    c->category = converter::Candidate::OTHER;
    c->ranking_constraints |= converter::RankingConstraint::NO_TOP;
    c->attributes |= converter::Attribute::NO_LEARNING |
                     converter::Attribute::NO_VARIANTS_EXPANSION |
                     converter::Attribute::NO_EXTRA_DESCRIPTION;
    c->description = "Rekey 予測";
    ++position;
  }
  return position > first_position;
}

}  // namespace

int RekeyTemplateRewriter::capability(const ConversionRequest& request) const {
  if (IsAllowed(request)) return CONVERSION;
  if (AllowsInlinePrediction(request)) return PREDICTION | SUGGESTION;
  return NOT_AVAILABLE;
}

std::optional<RewriterInterface::ResizeSegmentsRequest>
RekeyTemplateRewriter::CheckResizeSegmentsRequest(
    const ConversionRequest& request, const Segments& segments) const {
  if (!IsAllowed(request) || segments.conversion_segments_size() <= 1 ||
      request.request().decoder_experiment_params().enable_multi_segment_candidate()) {
    return std::nullopt;
  }
  std::string key;
  for (const Segment& segment : segments.conversion_segments()) {
    key += segment.key();
    if (key.size() > 96) return std::nullopt;
  }
  if (!HasPhrase(request, key) && QuickTool(request, key).value.empty()) {
    return std::nullopt;
  }
  return ResizeSegmentsRequest{
      .segment_index = 0,
      .segment_sizes = {static_cast<uint8_t>(Util::CharsLen(key)),
                        0, 0, 0, 0, 0, 0, 0}};
}

bool RekeyTemplateRewriter::Rewrite(const ConversionRequest& request,
                                    Segments* segments) const {
  if (request.request_type() != ConversionRequest::CONVERSION) {
    return AddInlinePredictions(request, segments, pos_, dictionary_);
  }
  if (!IsAllowed(request) || segments == nullptr ||
      segments->conversion_segments_size() != 1) return false;
  Segment* segment = segments->mutable_conversion_segment(0);
  if (segment->candidates_size() == 0 || segment->key().empty()) return false;
  const auto& baseline = segment->candidate(0);
  const auto lid = baseline.lid;
  const auto rid = baseline.rid;
  const auto cost = baseline.cost;
  const std::string key(segment->key());
  size_t position = 1;
  bool changed = false;
  const auto insert = [&](absl::string_view value, absl::string_view label) {
    if (value.empty() || value.find_first_of("\n\r\t") != value.npos ||
        position > 32 || HasValue(*segment, value)) return;
    converter::Candidate* c = segment->insert_candidate(position);
    if (c == nullptr) return;
    c->lid = lid;
    c->rid = rid;
    c->cost = cost;
    c->key = key;
    c->content_key = key;
    c->value = std::string(value);
    c->content_value = c->value;
    c->description = std::string(label);
    // Both static and dynamic templates must remain optional candidates
    // even when the user invokes conversion with the full registered reading.
    if (label == "Rekey 日付" || label == "Rekey 計算・単位" ||
        label == "Rekey 定型文" || label == "Rekey 動的定型文") {
      c->ranking_constraints |= converter::RankingConstraint::NO_TOP;
    }
    c->attributes |= converter::Attribute::NO_LEARNING;
    c->attributes |= converter::Attribute::NO_VARIANTS_EXPANSION;
    ++position;
    changed = true;
  };
  for (const auto& entry : request.config().rekey_phrases()) {
    if (entry.reading() != key) continue;
    // Fill-in forms are picker-only; never commit unresolved fields.
    if (entry.phrase().find(rekey_tools::kManualTemplateMarker) != std::string::npos) continue;
    // Dynamic fields are evaluated only at the full explicit reading. Never
    // expose current clock data through implicit or zero-query prediction.
    if (entry.phrase().find(rekey_tools::kTemplateMarker) == std::string::npos) {
      insert(entry.phrase(), "Rekey 定型文");
      continue;
    }
    if (auto expanded = rekey_tools::ExpandLocalTemplate(
            entry.phrase(), rekey_tools::LocalTemplateClock())) {
      insert(*expanded, "Rekey 動的定型文");
    }
  }
  for (const auto& entry : rekey_tools::kTemplates) {
    if (key == entry.key) insert(entry.value, "Rekey 定型文");
  }
  const auto quick = QuickTool(request, key);
  if (!quick.value.empty()) insert(quick.value, quick.description);

  // Only suggest the symbol *in addition to* the original expression. Do not
  // alter segment boundaries. Suppress even opted-in suggestions in business,
  // document, code and terminal profiles.
  const int style = request.request().rekey_app_style();
  if (request.config().rekey_context_symbols() && (style == 0 || style == 2)) {
    if (const auto* sym = rekey_tools::ContextSymbol(key)) {
      const bool kaomoji = std::string_view(sym->group) == "顔文字";
      if (kaomoji ? request.config().use_emoticon_conversion()
                  : request.config().use_emoji_conversion()) {
        std::string text = segment->candidate(0).value;
        text += sym->glyph;
        insert(text, kaomoji ? "Rekey 顔文字" : "Rekey 絵文字");
      }
    }
  }
  return changed;
}

void RekeyTemplateRewriter::Finish(const ConversionRequest& request,
                                   const Segments& segments) {
  if (!request.config().rekey_local_typing_stats() || !IsAllowed(request) ||
      request.config().history_learning_level() != config::Config::DEFAULT_HISTORY) {
    std::lock_guard lock(stats_mutex_);
    pending_.BreakInterval();
    return;
  }
  uint64_t chars = 0;
  bool from_template = false, offered = false, accepted = false;
  for (const Segment& s : segments.conversion_segments()) {
    if (!s.candidates_size()) continue;
    const auto& c = s.candidate(0);
    chars += Util::CharsLen(c.value);
    from_template |= c.description == "Rekey 定型文" ||
                     c.description == "Rekey 動的定型文";
    for (size_t i = 0; i < s.candidates_size(); ++i) {
      const auto& label = s.candidate(i).description;
      if (label == "Rekey 読み補正" || label == "Rekey 表現") {
        offered = true;
        accepted |= i == 0;
        break;
      }
    }
  }
  if (chars == 0) return;
  const auto today = rekey_tools::Today();
  if (!today.ok()) return;
  std::lock_guard lock(stats_mutex_);
  pending_.Add(rekey_tools::DayKey(today), rekey_tools::NowMs(), chars,
               from_template, offered, accepted);
}

bool RekeyTemplateRewriter::Sync() {
  std::lock_guard sync(sync_mutex_);
  rekey_tools::Pending batch;
  {
    std::lock_guard lock(stats_mutex_);
    if (pending_.ledger.days.empty()) return true;
  }
  // Serialize read/merge/write with the settings panel's explicit clear.
  // Do not block Finish while touching the file or acquiring a process lock.
  ProcessMutex file_lock(rekey_tools::kStatsLock);
  if (!file_lock.Lock()) return false;
  rekey_tools::Ledger saved;
  auto input = ConfigFileStream::OpenReadBinary(rekey_tools::kStatsPath);
  if (input && !rekey_tools::Ledger::Decode(*input, &saved)) return false;
  input.reset();
  {
    std::lock_guard lock(stats_mutex_);
    batch = std::exchange(pending_, rekey_tools::Pending{});
  }
  if (!batch.Apply(&saved)) return true;
  if (ConfigFileStream::AtomicUpdate(rekey_tools::kStatsPath, saved.Encode())) {
    return true;
  }
  std::lock_guard lock(stats_mutex_);
  pending_.ledger.Merge(batch.ledger);
  pending_.first_ms = batch.first_ms;
  return false;
}

}  // namespace mozc
