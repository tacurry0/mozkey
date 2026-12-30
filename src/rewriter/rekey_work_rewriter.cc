// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#include "rewriter/rekey_work_rewriter.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "composer/composer.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "rewriter/rekey_work_suggestions.h"

namespace mozc {
namespace {
using converter::Attribute;
using converter::Candidate;

constexpr uint32_t kProtected = Attribute::USER_DICTIONARY |
    Attribute::COMMAND_CANDIDATE | Attribute::NO_MODIFICATION |
    Attribute::PARTIALLY_KEY_CONSUMED | Attribute::AUTO_PARTIAL_SUGGESTION;
constexpr uint32_t kLocal = Attribute::NO_LEARNING |
    Attribute::NO_VARIANTS_EXPANSION | Attribute::NO_EXTRA_DESCRIPTION;

rekey_work::Settings Preferences(const config::Config& config) {
  return {config.use_date_conversion() && config.rekey_suggest_dates(),
          config.use_calculator() && config.rekey_suggest_times(),
          config.use_calculator() && config.rekey_suggest_counts(),
          config.use_calculator() && config.rekey_suggest_technical(),
          config.rekey_fiscal_start_month(), config.rekey_work_holidays()};
}

std::string_view PreviousDate(const ConversionRequest& request,
                              const Segments& segments, std::string_view key) {
  if ((key != "よくしゅう" && key != "さらによくしゅう" && key != "翌週") ||
      !request.options().enable_user_history_for_conversion ||
      segments.history_segments_size() == 0) return {};
  const auto& previous = segments.history_segment(segments.history_segments_size() - 1);
  if (previous.candidates_size() == 0) return {};
  const auto& selected = previous.candidate(0);
  if (selected.attributes & kProtected) return {};
  // Only accept a previous full date with matching weekday. Never scan a
  // surrounding document or reuse a date from another converter.
  return selected.value;
}

// Some romaji tables produce a middle dot for the physical slash. Only
// restore it when the entire raw expression witnesses the same spelling.
std::string RestoreSlashes(const ConversionRequest& request, std::string_view key) {
  if (key.find("・") == key.npos) return {};
  const std::string physical = request.composer().GetRawString();
  if (physical.empty() || physical.size() > rekey_work::kMaxBytes) return {};
  std::string normalized(key);
  for (size_t i = normalized.find("・"); i != std::string::npos;
       i = normalized.find("・", i + 1)) {
    normalized.replace(i, std::string_view("・").size(), "/");
  }
  return normalized == physical ? physical : std::string();
}
}  // namespace

int RekeyWorkRewriter::capability(const ConversionRequest& request) const {
  const auto type = request.request_type();
  if (type != ConversionRequest::CONVERSION &&
      type != ConversionRequest::PREDICTION &&
      type != ConversionRequest::SUGGESTION) return NOT_AVAILABLE;
  const std::string_view key(request.key().data(), request.key().size());
  if (!rekey_work::MayMatch(key) || request.incognito_mode() ||
      request.context().is_private_input() || request.config().presentation_mode() ||
      request.context().input_field_type() != commands::Context::NORMAL ||
      request.composer().GetInputFieldType() != commands::Context::NORMAL ||
      request.request().rekey_app_style() >= 4 ||
      request.options().used_in_predictor_realtime_conversion ||
      request.options().skip_pending_revert_for_suggestion_learning ||
      request.options().reversible_external_learning) return NOT_AVAILABLE;
  if (type != ConversionRequest::CONVERSION &&
      (!request.config().use_dictionary_suggest() ||
       (type == ConversionRequest::SUGGESTION && request.config().suggestions_size() < 2)))
    return NOT_AVAILABLE;
  const auto prefs = Preferences(request.config());
  if (!prefs.dates && !prefs.times && !prefs.counts && !prefs.technical)
    return NOT_AVAILABLE;
  return type == ConversionRequest::CONVERSION ? CONVERSION : PREDICTION | SUGGESTION;
}

bool RekeyWorkRewriter::Rewrite(const ConversionRequest& request,
                                Segments* segments) const {
  if (!segments || capability(request) == NOT_AVAILABLE) return false;
  const auto& composer = request.composer();
  if (composer.GetCursor() != composer.GetLength() ||
      (composer.GetLength() && composer.GetQueryForConversion() != request.key()))
    return false;
  const std::string_view key(request.key().data(), request.key().size());
  const size_t span = segments->conversion_segments_size();
  const bool explicit_conversion = request.request_type() == ConversionRequest::CONVERSION;
  if (!span || span > 16 || (!explicit_conversion && span != 1)) return false;

  // Match the entire reading, keeping every native segment in place.
  // Explicit / dates may already have been joined by DateRewriter.
  if (segments->resized() &&
      !(span == 1 && (key.find('/') != key.npos || key.find("・") != key.npos)))
    return false;
  size_t offset = 0;
  for (const auto& part : segments->conversion_segments()) {
    const std::string_view reading(part.key().data(), part.key().size());
    if (part.segment_type() != Segment::FREE || reading.empty() ||
        !key.substr(offset).starts_with(reading)) return false;
    if (part.candidates_size() == 0) {
      if (explicit_conversion) return false;
    } else if (part.candidate(0).attributes & kProtected) {
      return false;
    }
    offset += reading.size();
  }
  if (offset != key.size()) return false;
  const auto prefs = Preferences(request.config());
  const auto clock = rekey_work::LocalClock();
  const auto restored = RestoreSlashes(request, key);
  const std::string_view expression = restored.empty() ? key : std::string_view(restored);
  auto result = rekey_work::Suggest(expression, clock, prefs,
                                    PreviousDate(request, *segments, key));
  bool warning_on_native = false;
  if (prefs.dates && (key.find(')') != key.npos || key.find("）") != key.npos)) {
    std::string native;
    for (const auto& part : segments->conversion_segments()) {
      if (!part.candidates_size() || part.candidate(0).key != part.key() ||
          part.candidate(0).effective_converted_segment_count() != 1 ||
          part.candidate(0).value.size() > rekey_work::kMaxBytes - native.size()) {
        native.clear();
        break;
      }
      native += part.candidate(0).value;
    }
    auto correction = rekey_work::CheckWeekday(expression, native);
    if (!correction.items.empty()) {
      result = std::move(correction);
      warning_on_native = true;
    }
  }
  if (result.items.empty()) return false;

  Segment* segment = segments->mutable_conversion_segment(0);
  bool changed = false;
  if (segment->candidates_size() == 0) {
    // Desktop prediction can legitimately return no native candidate for
    // numeric inputs. Preserve literal submission even in that case.
    auto* literal = segment->add_candidate();
    literal->key = literal->content_key = std::string(key);
    literal->value = composer.GetStringForPreedit();
    if (literal->value.empty()) literal->value = literal->key;
    literal->content_value = literal->value;
    literal->attributes |= kLocal;
    changed = true;
  }
  const auto lid = segment->candidate(0).lid;
  const auto rid = segments->conversion_segment(span - 1).candidate(0).rid;
  const auto cost = segment->candidate(0).cost;
  if (!result.warning.empty() && span == 1) {
    auto* top = segment->mutable_candidate(0);
    if (top->key == key && top->description != result.warning &&
        (warning_on_native || top->value == key || top->value == composer.GetStringForPreedit())) {
      top->description = result.warning;
      changed = true;
    }
  }

  size_t position = 1;
  for (auto& item : result.items) {
    size_t index = 0;
    for (; index < segment->candidates_size(); ++index) {
      const auto& candidate = segment->candidate(index);
      if (candidate.value == item.value &&
          candidate.effective_converted_segment_count() == span) break;
    }
    if (index < segment->candidates_size()) {
      // Reuse identical native date/number candidates; the year and
      // calculated detail belong only to the description column.
      auto* existing = segment->mutable_candidate(index);
      if ((existing->attributes & kProtected) || existing->key != key) continue;
      if (existing->description != item.description) {
        existing->description = std::move(item.description);
        changed = true;
      }
      if (index > position) {
        segment->move_candidate(static_cast<int>(index), static_cast<int>(position));
        changed = true;
      }
      if (index >= position) ++position;
      continue;
    }
    auto* added = segment->insert_candidate(static_cast<int>(position));
    if (!added) break;
    added->lid = lid;
    added->rid = rid;
    added->cost = cost;
    added->key = added->content_key = std::string(key);
    added->value = added->content_value = std::move(item.value);
    added->description = std::move(item.description);
    added->converted_segment_count = static_cast<uint32_t>(span);
    added->category = Candidate::OTHER;
    added->ranking_constraints |= converter::RankingConstraint::NO_TOP;
    added->attributes |= kLocal;
    ++position;
    changed = true;
  }
  return changed;
}
}  // namespace mozc
