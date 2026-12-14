// Licensed under the same terms as Mozc.
#include "rewriter/rekey_correction_rewriter.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "absl/strings/string_view.h"
#include "base/util.h"
#include "composer/composer.h"
#include "converter/attribute.h"
#include "converter/candidate.h"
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

 private:
  const DictionaryInterface& dictionary_;
  dictionary::PosMatcher pos_;
  ConversionOptions options_;
};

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
      request.key().empty() || request.key().size() > 144) {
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
      segments->conversion_segments_size() > 8) {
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
  const size_t last = segments->conversion_segments_size() - 1;
  std::string prefix;
  std::string reading;
  for (size_t i = 0; i <= last; ++i) {
    const Segment& segment = segments->conversion_segment(i);
    if (segment.segment_type() != Segment::FREE ||
        segment.candidates_size() == 0 || segment.key().empty() ||
        segment.key().size() > 144 || !SafeTop(segment.candidate(0), pos_)) {
      return false;
    }
    reading.append(segment.key());
    if (i != last) prefix += segment.candidate(0).value;
  }
  if (reading != request.key()) return false;
  const bool predict = request.request_type() != ConversionRequest::CONVERSION;
  const bool polite = predict && request.config().use_history_suggest() &&
      request.options().enable_user_history_for_conversion &&
      request.config().history_learning_level() != config::Config::NO_HISTORY &&
      request.converter_history_size() != 0 &&
      rekey::PoliteContext(request.converter_history_value(1));
  const MozcStems dictionary(dictionary_, pos_, request.options());
  auto suggestion = rekey::Suggest(
      {reading, rekey::Policy(request.config()), predict,
       request.request().rekey_app_style(), polite}, dictionary);
  // Projection only when every earlier native segment stays byte-identical.
  // In particular, never move a replacement into submitted/history segments.
  if (!suggestion || !suggestion->value.starts_with(prefix) ||
      suggestion->value.size() == prefix.size()) {
    return false;
  }
  suggestion->value.erase(0, prefix.size());
  Segment* segment = segments->mutable_conversion_segment(last);
  for (size_t i = 0; i < segment->candidates_size(); ++i) {
    if (segment->candidate(i).value == suggestion->value) return false;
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
  candidate->content_key = candidate->key;
  candidate->value = std::move(suggestion->value);
  candidate->content_value = candidate->value;
  candidate->category = converter::Candidate::OTHER;
  candidate->ranking_constraints |= converter::RankingConstraint::NO_TOP;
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
