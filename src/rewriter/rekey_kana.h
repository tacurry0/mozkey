// Licensed under the same terms as Mozc.
#ifndef MOZC_REWRITER_REKEY_KANA_H_
#define MOZC_REWRITER_REKEY_KANA_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "request/rekey_policy.h"

namespace mozc::rekey {

enum class Kind { kReading, kStyle, kCompletion };
struct Suggestion {
  Kind kind;
  std::string value;
  // Only replace the action segment(s) following the native object boundary.
  bool after_object = false;
  bool reversible_live_preview = false;
  // If a dynamic ending was repaired, the native surface must corroborate
  // its unchanged lexical head before a preview is safe.
  std::string live_preview_required_prefix = {};
  // For a fully witnessed compound internal+final grammar repair, the
  // exact native final-only result. Use only to prefer the compatible
  // complete repair over its redundant narrower final candidate.
  std::string compatible_partial_repair = {};
};

struct Input {
  std::string_view reading;
  CorrectionPolicy policy;
  bool prediction = false;
  uint32_t app_style = 0;
  // Computed from immediately preceding allowed Mozc history, never raw
  // document contents. No user data is retained beyond this Rewrite call.
  bool polite_context = false;
  // First native candidate immediately following a verified を boundary.
  // Empty when no such boundary exists. Never include committed text.
  std::string_view after_object_top = {};
};

// Keep scoring and bounds identical in the native rewriter and offline tests.
// "known" includes ambiguous and non-verbal words: don't modify their spelling.
struct Stem {
  bool known = false;
  std::string surface;
  int cost = 0;
};

class StemDictionary {
 public:
  virtual ~StemDictionary() = default;
  virtual Stem Lookup(std::string_view reading) const = 0;
};

class StemRanker {
 public:
  // Return false to stop iterating as soon as the spelling is protected or
  // traversal budget exhausted. The ranker accepts system verbal nouns only.
  bool Consider(std::string_view value, int cost, bool verbal_noun,
                bool user_entry, bool proper_noun);
  Stem Finish() const;

 private:
  int seen_ = 0;
  bool blocked_ = false;
  int best_ = 100000;
  int second_ = 100000;
  int name_ = 100000;
  std::string value_;
};

// Conservative subset of existing typo candidates. Never qualifies arbitrary
// substitutions, completions, edits to a stem, or generalized two-edit matches.
bool IsReversibleLiveReadingEdit(std::string_view typed,
                                 std::string_view target,
                                 bool known_expression = false);
// Explicit rules match complete readings or opted-in native unit boundaries,
// never arbitrary substrings. Invalid/duplicate keys fail closed. At most
// one ordinary kana edit per matched rule qualifies a reversible preview.
struct PersonalReadingRule {
  std::string_view typed;
  std::string_view corrected;
  std::string_view surface = {};
  bool allow_suffix = false;
  bool allow_segments = false;
};
bool ValidPersonalReadingRule(PersonalReadingRule rule);
std::optional<Suggestion> PersonalReading(
    std::string_view typed, std::span<const PersonalReadingRule> rules);
// Scope is opt-in per rule; only complete suffixes at actual native segment
// boundaries are eligible. Earlier native text is not consumed. The longest
// registered suffix wins, duplicate/invalid matching scopes fail closed.
struct PersonalSuffixMatch {
  size_t offset;
  Suggestion suggestion;
};
std::optional<PersonalSuffixMatch> PersonalReadingSuffix(
    std::string_view reading, std::span<const size_t> segment_offsets,
    std::span<const PersonalReadingRule> rules);
// Opt-in whole native conversion units: no mid-segment or partial matches.
// Compose an explicit candidate from the first repaired unit to the end,
// keeping every unchanged native surface. Existing whole and suffix-only
// rules retain their behavior; multiple nonoverlapping registered units can
// be repaired together, but automatic preview still requires every repair
// to qualify independently as a single edit.
struct NativeReadingSegment {
  std::string_view reading;
  std::string_view surface;
};
// Reapply fully unchanged native kanji/kana surfaces to a vetted repaired
// grammatical reading. A segment that intersects an edit is never replaced
// by guessed text. Native candidate safety/POS is verified by the caller.
std::optional<std::string> PreserveNativeGrammarSurfaces(
    std::string_view typed,std::string_view proposed,
    std::span<const NativeReadingSegment> segments);
std::optional<PersonalSuffixMatch> PersonalReadingSegments(
    std::string_view reading, std::span<const NativeReadingSegment> segments,
    std::span<const PersonalReadingRule> rules);
// A separately converted Japanese punctuation mark can delimit a complete
// internal clause. The caller proves every native segment and POS boundary.
// The explicit candidate retains the entire original suffix, including
// punctuation and untouched converted units; it is never a live preview.
enum ClauseBoundary : uint32_t {
  kClauseTe=1u, kClausePolite=2u, kClauseNegative=4u, kClauseCopula=8u,
  kClauseTerminal=16u, kClauseAdjective=32u, kClauseDesire=64u,
  kClausePast=128u, kClauseAspect=256u, kClauseConditional=512u,
  kClauseHonorific=1024u,
  kClauseNounReport=2048u, kClauseAdjectiveKu=4096u,
  kClauseMergedHonorific=8192u,
};
// Explicit-only duplicate of a completed grammatical auxiliary. Both
// complete copies must be present verbatim in the native tail, with a
// witnessed independent stem/te/copula boundary. Never remove the valid
// adverb ますます, alter tense/negation or collapse across punctuation.
std::optional<std::string> RepairRepeatedCompletedAuxiliary(
    std::string_view typed,std::string_view native_tail,uint32_t flags);
// Longer business compositions are handled only in explicit maximum-level
// conversion, with at least one independently witnessed internal punctuation
// mark. Each individual repair still has the original short-scope limits.
inline constexpr size_t kShortClauseUnits=8;
inline constexpr size_t kShortClauseReadingBytes=144;
inline constexpr size_t kShortClauseSurfaceBytes=192;
inline constexpr size_t kLongClauseUnits=24;
inline constexpr size_t kLongClauseReadingBytes=432;
inline constexpr size_t kLongClauseSurfaceBytes=576;
struct NativeClauseUnit {
  std::string_view reading,surface;
  uint32_t boundary_after=0;
  bool mark=false;
};
// Ranges are whole outer native conversion segments, not arbitrary byte
// splits. Japanese punctuation is independently witnessed by the caller.
struct MixedClauseRange {size_t begin,end,key_begin,key_end,value_begin,value_end;};
std::optional<std::vector<MixedClauseRange>> PunctuatedMixedRanges(
    std::string_view typed,std::string_view native,
    std::span<const NativeClauseUnit> outer);
struct NativeClauseRepair { size_t start; std::string value; };
std::optional<NativeClauseRepair> RepairInternalNativeClause(
    std::span<const NativeClauseUnit> units);
// Explicit user-enabled unit-scope corrections may apply to complete native
// units on either side of verified Japanese punctuation. No rule spans a
// mark, no committed text is inspected, and no cross-clause live preview.
std::optional<NativeClauseRepair> RepairPersonalNativeClauses(
    std::span<const NativeClauseUnit> units,
    std::span<const PersonalReadingRule> rules,bool* blocked=nullptr);
// An exact duplicated case particle with independent native noun and
// predicate witnesses. Both particles must be explicit native boundaries,
// whether standalone or attached to a lexical segment.
struct NativeParticleUnit {
  std::string_view reading,surface,content_key,content_value;
  bool noun_left=false,noun_right=false,particle_left=false,particle_right=false;
  bool predicate_left=false,predicate_right=false;
  bool confirmed_action=false;  // exact unique system verbal noun witness
};
// Exact duplicate noun+case phrase, with independent native predicate and
// complete polite ending. Secondary candidate only, no automatic rewrite.
std::optional<PersonalSuffixMatch> RepairNativeRepeatedCasePhrase(
    std::span<const NativeParticleUnit> units);
std::optional<PersonalSuffixMatch> RepairNativeRepeatedAction(
    std::span<const NativeParticleUnit> units);
std::optional<PersonalSuffixMatch> RepairNativeDuplicateParticle(
    std::span<const NativeParticleUnit> units);
// Verified native noun + case particle に/へ/で/と, followed by a
// dictionary-proven, reversible action-ending repair. The case phrase
// itself never enters the candidate span. No guessed case boundaries.
// Repair a common raw-kana object before an independently witnessed case
// marker and exactly converted complete work action. One internal repeat
// or transpose only; live preview is a reviewed exact noun repeat subset.
// Also accepts a single omitted internal kana or bare-vowel typo in a
// reviewed exact work noun with a complete independently proven predicate.
std::optional<PersonalSuffixMatch> RepairNativeWorkObject(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& nominals,
    const StemDictionary& actions);
std::optional<PersonalSuffixMatch> RepairNativeCaseAction(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary);
bool PoliteContext(std::string_view previous);
// Correct exactly one repeated internal hiragana in a complete polite
// potential auxiliary. Call only after verifying a grammatical native prefix.
std::optional<std::string_view> RepairRepeatedPotentialAuxiliary(
    std::string_view reading);
// Genuine native verb + te/de boundary, merged or separate.
struct NativeTeUnit {
  std::string_view key, value, content_key, content_value;
  bool verb_left=false, verb_right=false;
  bool te_left=false, te_right=false;
  bool connective_left=false, connective_right=false;
};
bool NativeTeFormBoundary(const NativeTeUnit& current,
                          const NativeTeUnit* before = nullptr);
// An explicit, already-converted topic/subject/additive particle. Unlike a
// spelling suffix, its native POS and nominal boundary must agree.
struct NativeTopicUnit {
  std::string_view key,value,content_key,content_value;
  bool nominal_left=false,nominal_right=false,particle_left=false,particle_right=false;
};
inline bool NativeTopicMarker(std::string_view text){
  return text=="は"||text=="が"||text=="も";
}
inline bool NativeTopicBoundary(const NativeTopicUnit& now,const NativeTopicUnit* before=nullptr){
  if(now.key.size()<3||now.value.empty())return false;
  const auto mark=now.key.substr(now.key.size()-3);
  if(!NativeTopicMarker(mark)||!now.value.ends_with(mark)||!now.particle_right)return false;
  if(now.key==mark){
    return now.value==mark&&now.particle_left&&before&&before->nominal_left&&before->nominal_right&&
      !before->key.empty()&&!before->value.empty()&&before->content_key==before->key&&before->content_value==before->value;
  }
  return now.nominal_left&&!now.content_key.empty()&&!now.content_value.empty()&&
    now.content_key==now.key.substr(0,now.key.size()-3)&&now.content_value==now.value.substr(0,now.value.size()-3);
}
// Exact native hiragana tail only. Reversible preedit is more conservative
// than the explicit candidate, and requires the strongest live policy.
std::optional<std::string> RepairTeFormAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Native independent-verb stem followed by a complete polite auxiliary.
bool NativePoliteVerbBoundary(const NativeTeUnit& unit);
std::optional<std::string> RepairNativePoliteAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Native negative/conditional ending; preserve the preceding verb witness.
bool NativeNegativeVerbBoundary(const NativeTeUnit& unit);
std::optional<std::string> RepairNativeNegativeAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Complete desire/intent endings after a witnessed independent verb renyo.
std::optional<std::string> RepairNativeDesireAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Exact native non-proper noun or adjectival nominal stem plus complete copula.
bool NativeCopulaBoundary(const NativeTeUnit& unit, bool nominal_left, bool nominal_right);
std::optional<std::string> RepairNativeCopulaAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// A separately witnessed ordinary content noun followed by a complete
// business connector. One internal duplicated kana or vetted missing
// dakuten/sokuon spelling; short forms explicit-only. No lexical guesses.
std::optional<std::string> RepairNativeNounReportConnector(
    std::string_view typed,std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Exact independent dictionary-form verb with a complete following clause.
bool NativeTerminalVerbBoundary(const NativeTeUnit& unit);
std::optional<std::string> RepairNativeTerminalClause(
    std::string_view typed,std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Independent i-adjective dictionary form, proven by both native POS ends.
bool NativeAdjectiveKuBoundary(const NativeTeUnit& unit,bool adjective_left,bool adjective_right);
std::optional<std::string> RepairNativeAdjectiveKu(
    std::string_view typed,std::string_view native_tail,bool* reversible_preview=nullptr);
bool NativeTerminalAdjectiveBoundary(const NativeTeUnit& unit, bool adjective_left,
                                     bool adjective_right);
// Preserve the lexical verb/adjective, modality, tense, and negation while
// repairing one witnessed kana edit in a complete judgement/uncertainty clause.
std::optional<std::string> RepairNativeJudgementClause(
    std::string_view typed, std::string_view native_tail, bool adjective,
    bool* reversible_preview=nullptr);
// A past form may be one native merged segment or two exact segments
// (independent lexical stem + terminal past auxiliary ta/da).
bool NativePastBoundary(const NativeTeUnit& current,const NativeTeUnit* before,
                        bool left_stem,bool left_marker,bool right_marker,
                        bool before_stem);
std::optional<std::string> RepairNativePastClause(
    std::string_view typed,std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Non-independent terminal auxiliary tied to either an unchanged te/de
// phrase or an independent lexical stem. No inference from spelling alone.
bool NativeAspectBoundary(const NativeTeUnit& current,bool left_aux,bool right_aux,
                          bool left_stem,bool previous_te,bool previous_stem);
std::optional<std::string> RepairNativeAspectClause(
    std::string_view typed,std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Unchanged conditional predicate and actual ba marker, merged or split.
bool NativeConditionalBoundary(const NativeTeUnit& current,const NativeTeUnit* before,
    bool left_stem,bool left_marker,bool right_marker,bool before_stem);
std::optional<std::string> RepairNativeConditionalClause(
    std::string_view typed,std::string_view native_tail,
    bool* reversible_preview=nullptr);
// Actual native お-prefix plus independent conjugated verb witness.
bool NativeHonorificVerbBoundary(const NativeTeUnit& current,
                                 bool merged_prefix, bool split_prefix);
std::optional<std::string> RepairNativeHonorificAuxiliary(
    std::string_view typed, std::string_view native_tail,
    bool* reversible_preview=nullptr);
// A conversion candidate can contain several exact native inner units even
// when the converter exposes one outer segment. Flags are supplied only
// after an independent exact system-dictionary lexical witness.
struct CollapsedGrammarUnit {
  std::string_view reading,surface,content_reading,content_surface;
  uint32_t flags=0;
  // True only for a unit decoded from an actual native inner boundary,
  // not a synthetic outer-segment aggregate.
  bool exact_inner=false;
};
// A complete repeated lexical action in real collapsed inner units.
// Both native surfaces must agree with the unique system verbal-noun
// witness, finite ending must already be present, always explicit-only.
std::optional<Suggestion> RepairCollapsedRepeatedAction(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary);
// The repaired whole native string must preserve the exact validated mixed
// prefix. Find the smallest suffix composed of complete outer segments
// which contains the edit. Keep unchanged earlier conversions separate.
struct NativeMixedSpan {size_t start,key_offset,value_offset;};
std::optional<NativeMixedSpan> MixedCorrectionSpan(
    std::string_view typed,std::string_view native,std::string_view corrected,
    std::span<const NativeReadingSegment> outer,size_t protected_value);
enum class CollapsedCaseRole {kNominal,kParticle,kPredicate,kConnective};
class CollapsedCaseWitness {
 public:
  virtual ~CollapsedCaseWitness()=default;
  virtual bool Confirms(std::string_view reading,std::string_view surface,
                        CollapsedCaseRole role) const=0;
};
// Exact unfinished productive action prediction following the latest
// independently witnessed native noun+case boundary. Preserve the earlier
// native text and unchanged action spelling, never preview or infer a typo.
std::optional<Suggestion> PredictNativeActionCompletion(
    std::string_view typed,std::string_view native,const StemDictionary& dictionary,
    bool require_chain=false);
std::optional<Suggestion> PredictNativeCaseCompletion(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness);
// Mixed prefix must already have an independent exact native/catalog
// witness. Offsets must coincide with the actual final mixed unit.
std::optional<Suggestion> PredictMixedWorkCompletion(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,size_t mixed_key,size_t mixed_value,
    bool technical_head_verified,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness);
// Only identical complete noun+particle repetitions with independent
// exact noun, particle, and predicate witnesses.
std::optional<Suggestion> RepairCollapsedRepeatedCasePhrase(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness);
// One exact duplicated case marker, including marked suffixes inside a
// single native conversion boundary. Complete predicate and independent
// noun, marker, predicate witnesses are required. Reversible preview is
// opt-in, and only a proven single reading deletion can qualify.
std::optional<Suggestion> RepairCollapsedDuplicateParticle(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness,
    bool allow_reversible_preview=false);
// A repeated inter-clause connective between independently witnessed
// completed predicates, optionally with one or two exact noun+case phrases
// before the second predicate. Preserve all other units; explicit only.
std::optional<Suggestion> RepairCollapsedDuplicateConnective(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness);
// Complete workflow sentence, with 2--4 independently witnessed native
// action nouns and exact procedural connectors. Repair only the raw
// final auxiliary, preserving all prior native text and meaning.
std::optional<Suggestion> RepairNativeProceduralTail(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness* witness=nullptr,bool allow_reversible_preview=false);
// Complete, independently witnessed procedure with up to two raw internal
// spelling errors, or one internal spelling error and one finite auxiliary
// repair. Keep every lexical action/object. A single verified reversible
// edit may preview only in the ordinary native caller; combined edits do not.
std::optional<Suggestion> RepairNativeProcedureConnectors(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,bool allow_reversible_preview=false);
// Recover a reviewed raw work-object typo inside actual collapsed native
// boundaries, with a separate independent case-marker and action witness.
// Only actual decoded inner units may establish the raw object/particle.
// Multi-outer callers must disable reversible preview.
std::optional<Suggestion> RepairCollapsedWorkObject(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& nominals,
    const StemDictionary& actions,const CollapsedCaseWitness& witness,
    bool allow_reversible_preview=false);
// A reviewed raw action reading behind an exact, decoded noun+case and
// complete unchanged finite ending. Ordinary collapsed repeat may preview;
// multi-outer and other single edits are explicit only.
// Two distinct raw lexical slips, one independently corroborated noun
// and one independently corroborated action. Complete exact finite tail
// and actual inner case boundary are required. Explicit only.
std::optional<Suggestion> RepairCollapsedObjectAndAction(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& nominals,
    const StemDictionary& actions,const CollapsedCaseWitness& witness);
std::optional<Suggestion> RepairCollapsedWorkAction(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,bool allow_reversible_preview=false);
// Independently witnessed action-noun head repairs in a complete procedure.
// Preserve real case phrases, connectors, and finite ending, with at most
// two lexical edits. A single confirmed internal repeat alone may preview.
std::optional<Suggestion> RepairNativeProcedureWorkActions(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,bool allow_reversible_preview=false);
// Compare the independently witnessed duplicate repairs over a full
// native multi-segment window. All output is explicit; conflicting repairs
// are declined rather than picking one.
std::optional<Suggestion> RepairNativeBoundaryWindow(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,
    const StemDictionary& dictionary,const CollapsedCaseWitness& witness,
    const StemDictionary* nominals=nullptr);
// The optional reversible-marker path is only for ordinary native kana
// input with the exact independent marker proof. Mixed prefixes retain
// explicit selection; the default deliberately preserves that behavior.
std::optional<Suggestion> RepairCollapsedNativeGrammar(
    std::string_view typed,std::string_view native,
    std::span<const CollapsedGrammarUnit> units,
    bool allow_reversible_marker=false,
    // Explicit maximum-level conversion only; never an automatic preview.
    bool allow_repeated_completed=false);
// Only the last complete, independently witnessed native object boundary
// may scope an existing repair in a composition containing several を.
// The returned candidate consumes only the last action, never earlier clauses.
// The caller must validate all native keys, privacy and the offset's segment.
std::optional<Suggestion> SuggestAfterMultipleObjects(
    const Input& input, size_t native_action_offset,
    const StemDictionary& dictionary);
// Explicit-only repair of the final native object/action in a longer
// unpunctuated composition. Caller proves all native keys/POS/privacy;
// preceding segments remain untouched and the original short-action cap
// remains in force. Never qualify for reversible live preview.
std::optional<NativeClauseRepair> RepairLongNativeObjectTail(
    std::span<const NativeReadingSegment> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary);
// Explicit-only final work noun in a longer native composition. Require
// the latest native case boundary, an unknown original noun and a fully
// corroborated predicate; only the short suffix is replaced.
std::optional<NativeClauseRepair> RepairLongNativeWorkObject(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& nominals, const StemDictionary& actions);
// Independent exact work-noun repairs separated by witnessed punctuation.
// Keep every unrelated converted unit and mark; no cross-clause preview.
std::optional<NativeClauseRepair> RepairPunctuatedNativeWorkObjects(
    std::span<const NativeClauseUnit> marks,std::span<const NativeParticleUnit> units,
    CorrectionPolicy policy,uint32_t app_style,const StemDictionary& nominals,
    const StemDictionary& actions);
// Explicit-only final case-phrase action in a longer native composition.
std::optional<NativeClauseRepair> RepairLongNativeCaseAction(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary);
std::optional<Suggestion> Suggest(const Input& input,
                                  const StemDictionary& dictionary);

}  // namespace mozc::rekey
#endif  // MOZC_REWRITER_REKEY_KANA_H_
