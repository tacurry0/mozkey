#include "rewriter/rekey_template_rewriter.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "absl/strings/string_view.h"
#include "base/util.h"
#include "composer/composer.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "request/conversion_request.h"

namespace mozc {
namespace {

struct TemplateEntry {
  absl::string_view key;
  absl::string_view value;
};

constexpr TemplateEntry kTemplates[] = {
    {"ていけい", "お世話になっております。"},
    {"ていけい", "ご確認のほどよろしくお願いいたします。"},
    {"ていけい", "ありがとうございます。"},
    {"ていけいおつかれ", "お疲れ様です。"},
    {"ていけいおせわ", "いつもお世話になっております。"},
    {"ていけいかくにん", "ご確認のほどよろしくお願いいたします。"},
    {"ていけいおれい", "ご対応いただきありがとうございます。"},
    {"ていけいかんりょう", "対応が完了いたしました。"},
    {"ていけいしょうち", "承知いたしました。"},
    {"ていけいへんしん", "ご返信ありがとうございます。"},
};

bool IsAllowed(const ConversionRequest& request) {
  return request.request_type() == ConversionRequest::CONVERSION &&
         !request.incognito_mode() &&
         !request.context().is_private_input() &&
         request.composer().GetInputFieldType() != commands::Context::PASSWORD;
}

bool Matches(const ConversionRequest& request, absl::string_view key) {
  for (const auto& entry : request.config().rekey_phrases()) {
    if (entry.reading() == key && !entry.phrase().empty()) return true;
  }
  for (const auto& entry : kTemplates) {
    if (entry.key == key) return true;
  }
  return false;
}

bool HasValue(const Segment& segment, absl::string_view value) {
  for (size_t i = 0; i < segment.candidates_size(); ++i) {
    if (segment.candidate(i).value == value) return true;
  }
  return false;
}

}  // namespace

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
  if (!Matches(request, key)) return std::nullopt;
  return ResizeSegmentsRequest{
      .segment_index = 0,
      .segment_sizes = {static_cast<uint8_t>(Util::CharsLen(key)),
                        0, 0, 0, 0, 0, 0, 0}};
}

bool RekeyTemplateRewriter::Rewrite(const ConversionRequest& request,
                                    Segments* segments) const {
  if (!IsAllowed(request) || segments == nullptr ||
      segments->conversion_segments_size() != 1) return false;
  Segment* segment = segments->mutable_conversion_segment(0);
  if (segment->candidates_size() == 0 || !Matches(request, segment->key())) return false;
  const auto& baseline = segment->candidate(0);
  const auto lid = baseline.lid;
  const auto rid = baseline.rid;
  const auto cost = baseline.cost;
  const std::string key(segment->key());
  size_t position = 1;
  bool changed = false;
  const auto insert = [&](absl::string_view value) {
    if (value.empty() || HasValue(*segment, value)) return;
    converter::Candidate* c = segment->insert_candidate(position);
    if (c == nullptr) return;
    c->lid = lid;
    c->rid = rid;
    c->cost = cost;
    c->key = key;
    c->content_key = key;
    c->value = std::string(value);
    c->content_value = c->value;
    c->description = "Rekey 定型文";
    c->attributes |= converter::Attribute::NO_LEARNING;
    c->attributes |= converter::Attribute::NO_VARIANTS_EXPANSION;
    ++position;
    changed = true;
  };
  for (const auto& entry : request.config().rekey_phrases()) {
    if (entry.reading() == key) insert(entry.phrase());
  }
  for (const auto& entry : kTemplates) {
    if (entry.key == key) insert(entry.value);
  }
  return changed;
}

}  // namespace mozc
