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
#include "converter/segments.h"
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
         rekey_tools::InlineReading(request.key());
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

// Only the current fully resolved reading is replaced, and only when
// the user picks a visible non-top candidate. Not a zero-query prediction.
bool AddInlinePredictions(const ConversionRequest& request, Segments* segments,
                          const std::optional<dictionary::PosMatcher>& pos) {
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
      if (!ordinary) continue;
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
        if(valid_reading(base.content_key)){
          rekey_tools::OfferPredicateContinuations(
              request.key(),base.value,base.content_key,base.content_value,
              pos->IsRekeyDesireVerbStem(base.lid),pos->IsRekeyNegativeVerbStem(base.lid),&picks);
          if(picks.values().size()==before){
            rekey_tools::OfferCopulaContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyCopulaNominal(base.lid),
                pos->IsRekeyTerminalAdjective(base.lid),&picks);
          }
          if(picks.values().size()==before){
            rekey_tools::OfferTeContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyTeVerbStem(base.lid)||
                    (pos->IsRekeyDesireVerbStem(base.lid)&&base.content_key.ends_with("し")),
                pos->IsRekeyTeGenericTaStem(base.lid),&picks);
          }
          if(picks.values().size()==before){
            const bool compatible_past=pos->IsRekeyTeVerbStem(base.lid)||
                (pos->IsRekeyDesireVerbStem(base.lid)&&base.content_key.ends_with("し"))||
                (pos->IsRekeyPastStem(base.lid)&&base.content_key.ends_with("かっ"));
            rekey_tools::OfferClauseContinuations(
                request.key(),base.value,base.content_key,base.content_value,
                pos->IsRekeyTerminalVerb(base.lid),pos->IsRekeyTerminalAdjective(base.lid),
                compatible_past,pos->IsRekeyTeGenericTaStem(base.lid),
                pos->IsRekeyConditionalStem(base.lid),&picks);
          }
        }
      }
      if (picks.values().size() > before || picks.values().size() == 3) break;
    }
  }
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
  const auto lid = native.lid;
  const auto rid = native.rid;
  const auto cost = native.cost;
  const size_t first_position = position;
  for (const auto& value : picks.values()) {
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
    return AddInlinePredictions(request, segments, pos_);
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
    if (label == "Rekey 日付" || label == "Rekey 計算・単位" ||
        label == "Rekey 動的定型文") {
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
