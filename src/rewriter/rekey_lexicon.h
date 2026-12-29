// Copyright 2026 Rekey contributors. See LICENSE.
#ifndef MOZC_REWRITER_REKEY_LEXICON_H_
#define MOZC_REWRITER_REKEY_LEXICON_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "protocol/rekey_app_profile.h"

namespace mozc::rekey {

enum Domain { kIT, kBusiness, kChat, kNames, kWeb, kSports, kGeneral };

struct Term {
  uint16_t id;  // immutable across releases; never recycle a retired ID
  Domain domain;
  std::string_view key;
  std::string_view text;
  bool learnable() const { return domain != kNames; }
};

std::span<const Term> Lexicon();
// Exact raw Roman technical token, never a prefix or fuzzy match.
std::string_view FindRawTechnicalSpelling(std::string_view raw);
// Exact physical compact English spelling of a uniquely cataloged IT label.
// Canonical internal ASCII spaces only; no spelling edits or partial match.
std::string_view FindRawTechnicalCompound(std::string_view raw);
// Validate an entire physical ASCII IT token; preserve all user-entered
// digits and value-bearing separators. Only known identifier prefixes
// (KB, CVE, IPv6, etc.) have a canonical capitalization. Decimal storage/
// transfer-rate quantities preserve every digit, decimal point and unit case.
// Explicit hexadecimal codes, GUIDs and numeric Windows SIDs preserve all
// typed characters; no lookup, interpretation, or guessed missing fields.
// Complete Gregorian log timestamps with T and explicit Z/offset preserve all
// typed digits, fraction, separators and zone, with no local-zone assumption.
std::string FindRawStructuredTechnicalToken(std::string_view raw);

// Strongest-mode, explicit secondary candidate only: one interior adjacent
// transposition, repeated letter, missing letter, or one adjacent QWERTY
// key in a 7+ letter token; unique catalog spelling.
std::string_view FindRawTechnicalTypo(std::string_view raw);
// Explicit global opt-in for user-owned (not managed preset) alphabetic
// spellings. Never infer aliases or replace user-selected exact entries.
// A conflict, disabled matching row or duplicate fails closed.
struct PersonalRawTechnicalRule {
  std::string_view input;
  std::string_view preferred;
  bool enabled = false;
  bool managed = false;
  bool candidate_only = false; // for exact embedded recovery, never AUTO
};
struct PersonalRawTechnicalMatch {
  std::string_view spelling;
  bool blocked = false;
};
PersonalRawTechnicalMatch FindPersonalRawTechnicalTypo(
    std::string_view raw, std::span<const PersonalRawTechnicalRule> rules);

std::span<const Term> FindTerms(std::string_view reading);
// Range of strict, longer catalog readings with the typed prefix.
std::span<const Term> FindTermPrefixes(std::string_view reading);
// Secondary exact IT candidates inside a multi-segment Japanese conversion.
// Offsets refer only to existing conversion segments. Native suffixes are
// retained only when key/value/content boundaries explicitly prove them.
struct EmbeddedITUnit {
  std::string_view key, value, content_key, content_value;
  bool eligible = false;
  bool typo_eligible = false; // actual native phonetic, not a protected surface
};
struct EmbeddedITMatch {
  size_t first = 0, count = 0;
  std::string key, value, content_key, content_value;
  bool typo = false;
  bool fused_object = false; // consumes the entire observed fused reading, not a guessed boundary
  bool personal_english = false; // explicit opt-in user-owned registered spelling
};
// Unique fixed IT reading with a single interior missing/repeated/swapped
// kana, or an exact voicing/small-kana modifier pair; never a valid prefix,
// matching ordinary catalog term or another meaning.
const Term* FindTechnicalReadingTypo(std::string_view key);
std::vector<EmbeddedITMatch> FindEmbeddedIT(
    std::span<const EmbeddedITUnit> units,bool allow_typo=false);
// Physical Roman token within an explicitly witnessed Japanese clause.
// Raw slices come from the actual composer at exact character boundaries,
// not reconstructed from converted kana. Attached particle split is optional.
struct EmbeddedRawITUnit {
  EmbeddedITUnit native;
  std::string_view raw, raw_content;
  bool content_split_verified=false;
};
std::vector<EmbeddedITMatch> FindEmbeddedRawIT(
    std::span<const EmbeddedRawITUnit> units,
    std::span<const std::string_view> reserved_spellings,
    bool allow_typo=false,bool allow_fused_object=false,
    std::span<const PersonalRawTechnicalRule> personal={},
    bool allow_personal_typo=true,bool allow_personal_exact=false);
// Exact physical structured token in a witnessed Japanese clause. Number
// segments are allowed for this path only; the user-entered digits and
// punctuation are never corrected or inferred. Explicit secondary candidate.
// Exact Japanese comma or physically explicit full stop can delimit a list.
std::vector<EmbeddedITMatch> FindEmbeddedStructuredTechnical(
    std::span<const EmbeddedRawITUnit> units,
    std::span<const std::string_view> reserved_spellings);
void AppendDisjointStructuredTechnical(
    std::vector<EmbeddedITMatch>& established,
    std::span<const EmbeddedITMatch> candidates);
// Prefix completion in an exact, uncommitted native context. All candidates
// are strictly longer than the typed suffix; only fixed IT catalog entries.
std::vector<const Term*> FindITPrefixCandidates(std::string_view suffix);
// Explicit maximum-mode prediction from a witnessed, unfinished phonetic
// IT reading with one interior repeated kana or adjacent transposition.
// No exact/complete/competing prefix is overwritten; up to three catalog
// continuations only when they share one uniquely corrected prefix.
std::vector<const Term*> FindTechnicalPrefixTypo(
    std::string_view typed,std::string_view native,bool latin_only=false);

struct EmbeddedITPrediction {std::string reading,value;};
std::vector<EmbeddedITPrediction> FindEmbeddedITPredictions(
    std::span<const EmbeddedITUnit> units);
std::vector<EmbeddedITPrediction> FindEmbeddedITTypoPredictions(
    std::span<const EmbeddedITUnit> units);
// A witnessed uncommitted clause connector and its unfinished reading.
// Offsets split only exact native units, not arbitrary substrings.
struct EmbeddedClauseBoundary {
  std::string reading_prefix, value_prefix, typed_suffix;
};
std::optional<EmbeddedClauseBoundary> FindEmbeddedClauseBoundary(
    std::span<const EmbeddedITUnit> units);



const Term* FindTerm(uint16_t id);
std::string_view TermLabel(Domain domain);
// Returns a desired insertion index; existing protected results take priority.
size_t InsertionRank(const Term& term, uint32_t style, int count);

// Explicit opt-in counters only. Never store the entered string, surrounding
// text, executable names, timestamps, or the system/user dictionary contents.
using Selection = std::pair<uint64_t, uint16_t>;  // profile scope + catalog ID
using Counts = std::map<Selection, uint8_t>;
inline constexpr size_t kMaxSelections = 256;
std::string EncodeCounts(const Counts& counts);
std::optional<Counts> DecodeCounts(std::string_view bytes);

// Input-thread logic is separate from the server's disk synchronization.
class SelectionHistory {
 public:
  int Count(Selection key) const;
  bool Learn(Selection key, uint64_t undo_id);
  bool FinishUndo(uint64_t undo_id, bool undo);
  const Counts& counts() const { return counts_; }
  void Reset(Counts counts);

 private:
  Counts counts_;
  std::deque<std::pair<uint64_t, Selection>> undo_;
};

}  // namespace mozc::rekey
#endif  // MOZC_REWRITER_REKEY_LEXICON_H_
