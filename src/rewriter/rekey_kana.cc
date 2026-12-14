// Licensed under the same terms as Mozc.
#include "rewriter/rekey_kana.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mozc::rekey {
namespace {

using View = std::string_view;
constexpr size_t kKana = 3;  // UTF-8, U+3041..U+3096 only.
constexpr size_t kMaxKana = 48;
constexpr int kNoMatch = 1000;
constexpr int kLowConfidence = 5500;

bool IsKana(View key) {
  if (key.empty() || key.size() % kKana != 0 ||
      key.size() > kMaxKana * kKana) {
    return false;
  }
  for (size_t i = 0; i < key.size(); i += kKana) {
    const auto a = static_cast<unsigned char>(key[i]);
    const auto b = static_cast<unsigned char>(key[i + 1]);
    const auto c = static_cast<unsigned char>(key[i + 2]);
    if (a != 0xe3 || !((b == 0x81 && c >= 0x81 && c <= 0xbf) ||
                       (b == 0x82 && c >= 0x80 && c <= 0x96))) {
      return false;
    }
  }
  return true;
}

// Limit dynamic expansions to short common kanji words. Never propose an
// imported Latin spelling, number, control, URL, or unvalidated script mix.
bool IsActionSurface(View value) {
  if (value.size() < 2 * kKana || value.size() > 6 * kKana ||
      value.size() % kKana != 0) {
    return false;
  }
  for (size_t i = 0; i < value.size(); i += kKana) {
    const auto a = static_cast<unsigned char>(value[i]);
    const auto b = static_cast<unsigned char>(value[i + 1]);
    const auto c = static_cast<unsigned char>(value[i + 2]);
    if (a < 0xe4 || a > 0xe9 || b < (a == 0xe4 ? 0xb8 : 0x80) ||
        b > 0xbf || c < 0x80 || c > 0xbf) {
      return false;
    }
  }
  return true;
}

struct Pair {
  View key;
  View surface;
};

// These are correct morphemes, not a list of typo->fixed sentence pairs.
// An action ending can be attached to any unambiguous verbal noun returned
// by the local Mozc dictionary. Never accept an arbitrary unmatched prefix.
constexpr Pair kEndings[] = {
    {"ありがとうございます", "ありがとうございます"},
    {"ありがとうございました", "ありがとうございました"},
    {"いただきありがとうございます", "いただきありがとうございます"},
    {"おねがいいたします", "お願いいたします"},
    {"おねがいします", "お願いします"},
    {"してください", "してください"},
    {"いたしました", "いたしました"},
    {"いたします", "いたします"},
    {"しております", "しております"},
    {"できました", "できました"},
    {"しました", "しました"},
    {"します", "します"},
};

constexpr Pair kExpressions[] = {
    {"おせわになっております", "お世話になっております"},
    {"おせわになってます", "お世話になってます"},
    {"おつかれさまです", "お疲れ様です"},
    {"おつかれさまでした", "お疲れ様でした"},
    {"おはようございます", "おはようございます"},
    {"もうしわけございません", "申し訳ございません"},
    {"よろしくおねがいします", "よろしくお願いします"},
    {"よろしくおねがいいたします", "よろしくお願いいたします"},
    {"かしこまりました", "かしこまりました"},
    {"おまたせしました", "お待たせしました"},
    {"ありがとうございます", "ありがとうございます"},
    {"ありがとうございました", "ありがとうございました"},
    {"おやすみなさい", "おやすみなさい"},
    {"いってきます", "行ってきます"},
    {"またあした", "また明日"},
    {"きをつけてください", "気をつけてください"},
};

// Typed and target are already known to be hiragana. A single local edit is
// admissible; no recursion, edit-distance matrix, regex or inference on the
// input thread. A partial word is a possible completion, NOT a misspelling.
int EditCost(View typed, View target, bool strong) {
  if (typed == target) return 0;
  if (typed.size() < 3 * kKana || target.starts_with(typed) ||
      typed.size() + kKana < target.size() ||
      target.size() + kKana < typed.size()) {
    return kNoMatch;
  }
  size_t n = 0;
  while (n < std::min(typed.size(), target.size()) &&
         typed.substr(n, kKana) == target.substr(n, kKana)) {
    n += kKana;
  }
  if (typed.size() < target.size()) {
    if (n == 0 || typed.substr(n) != target.substr(n + kKana)) return kNoMatch;
    // Avoid treating a different valid inflection as a missing word.
    return target.size() >= 5 * kKana ? 2 : kNoMatch;
  }
  if (typed.size() > target.size()) {
    if (typed.substr(n + kKana) != target.substr(n)) return kNoMatch;
    if (n >= kKana && typed.substr(n - kKana, kKana) == typed.substr(n, kKana)) {
      return 1;
    }
    return kNoMatch;
  }
  if (n + 2 * kKana <= target.size() &&
      typed.substr(n + 2 * kKana) == target.substr(n + 2 * kKana) &&
      typed.substr(n, kKana) == target.substr(n + kKana, kKana) &&
      typed.substr(n + kKana, kKana) == target.substr(n, kKana)) {
    return 2;
  }
  if (typed.substr(n + kKana) != target.substr(n + kKana)) return kNoMatch;
  const View a = typed.substr(n, kKana);
  const View b = target.substr(n, kKana);
  // Japanese modifier slips and the kana left by a dropped consonant.
  constexpr View groups[] = {
      "かが", "きぎ", "くぐ", "けげ", "こご", "さざ", "しじ", "すず", "せぜ",
      "そぞ", "ただ", "ちぢ", "つづ", "てで", "とど", "はばぱ", "ひびぴ",
      "ふぶぷ", "へべぺ", "ほぼぽ", "やゃ", "ゆゅ", "よょ", "つっ",
      "あぁ", "いぃ", "うぅ", "えぇ", "おぉ"};
  for (View group : groups) {
    if (group.find(a) != View::npos && group.find(b) != View::npos) return 2;
  }
  constexpr View vowels[] = {"あかさたなはまやらわがざだばぱ",
                             "いきしちにひみりぎじぢびぴ",
                             "うくすつぬふむゆるぐずづぶぷ",
                             "えけせてねへめれげぜでべぺ",
                             "おこそとのほもよろをごぞどぼぽ"};
  for (View group : vowels) {
    if (a == group.substr(0, kKana) && group.find(b) != View::npos) {
      return target.size() >= 4 * kKana ? 3 : kNoMatch;
    }
  }
  // An adjacent wrong vowel in a long ending is lower-confidence. Don't
  // touch a final kana: that can instead encode tense, negation or intent.
  constexpr View rows[] = {"かきくけこ", "さしすせそ", "たちつてと",
                           "なにぬねの", "はひふへほ", "まみむめも",
                           "らりるれろ", "がぎぐげご", "ざじずぜぞ"};
  if (strong && n != 0 && n + kKana < typed.size() &&
      typed.size() >= 6 * kKana) {
    for (View group : rows) {
      if (group.find(a) != View::npos && group.find(b) != View::npos) return 4;
    }
  }
  return kNoMatch;
}

struct Choice {
  int cost = kNoMatch;
  std::string surface;
  bool ambiguous = false;

  void Offer(int score, std::string candidate) {
    if (score < cost) {
      cost = score;
      surface = std::move(candidate);
      ambiguous = false;
    } else if (score == cost && surface != candidate) {
      ambiguous = true;
    }
  }
};

// A request-local cache only. Configuration, dictionaries and learned state
// can change between keystrokes; no key or value lives across requests.
class LookupBudget {
 public:
  explicit LookupBudget(const StemDictionary& dictionary)
      : dictionary_(dictionary) {}

  const Stem* Get(View key) {
    if (key.size() < 3 * kKana || key.size() > 9 * kKana) return nullptr;
    for (size_t i = 0; i < used_; ++i) {
      if (cache_[i].first == key) return &cache_[i].second;
    }
    if (used_ == cache_.size()) return nullptr;
    auto& entry = cache_[used_++];
    entry.first = key;
    entry.second = dictionary_.Lookup(key);
    return &entry.second;
  }

 private:
  const StemDictionary& dictionary_;
  std::array<std::pair<std::string, Stem>, 16> cache_;
  size_t used_ = 0;
};

struct Action {
  View key;
  View prefix;
};

Action SplitPrefix(View key) {
  if (key.starts_with("ご") && key.size() >= 4 * kKana) {
    return {key.substr(kKana), "ご"};
  }
  return {key, ""};
}

// For a complete, well-formed inflection, we can separately test mistakes
// *in* the action noun. Never edit a recognized reading (even an ambiguous
// or protected one). Require a clear cost gap over other spellings.
std::string RepairStem(View key, bool strong, LookupBudget& lookup) {
  if (key.size() < 4 * kKana || key.size() > 8 * kKana) return {};
  const Stem* original = lookup.Get(key);
  if (original == nullptr || original->known) return {};
  int best = 100000;
  int second = 100000;
  std::string value;
  auto probe = [&](std::string trial) {
    const auto* stem = lookup.Get(trial);
    if (stem == nullptr || stem->surface.empty() || stem->cost > 4200 ||
        stem->surface == value) {
      return;
    }
    if (stem->cost < best) {
      second = best;
      best = stem->cost;
      value = stem->surface;
    } else {
      second = std::min(second, stem->cost);
    }
  };
  for (size_t i = kKana; i < key.size(); i += kKana) {
    const View a = key.substr(i - kKana, kKana);
    const View b = key.substr(i, kKana);
    std::string trial(key);
    if (a == b) {
      trial.erase(i, kKana);
      probe(std::move(trial));
    } else {
      trial.replace(i, kKana, a);
      trial.replace(i - kKana, kKana, b);
      probe(std::move(trial));
    }
  }
  if (strong) {
    constexpr View full = "やゆよつかきくけこさしすせそたちてとはひふへほ";
    constexpr View alt  = "ゃゅょっがぎぐげござじずぜぞだぢでどばびぶべぼ";
    for (size_t i = 0; i < key.size(); i += kKana) {
      const auto c = key.substr(i, kKana);
      const auto j = full.find(c);
      const auto k = alt.find(c);
      if (j != View::npos || k != View::npos) {
        std::string trial(key);
        trial.replace(i, kKana, j != View::npos ? alt.substr(j, kKana)
                                                : full.substr(k, kKana));
        probe(std::move(trial));
      }
    }
  }
  return second - best >= 700 ? value : std::string();
}

std::optional<Suggestion> Complete(View key, bool polite, bool chat,
                                   LookupBudget& lookup) {
  const auto offer = [](View value) {
    return Suggestion{Kind::kCompletion, std::string(value)};
  };
  if (key.size() >= 4 * kKana) {
    for (auto [reading, value] : kExpressions) {
      if (reading.size() > key.size() && reading.starts_with(key)) {
        if (polite && View("よろしくおねがいいたします").starts_with(key)) {
          return offer("よろしくお願いいたします");
        }
        return offer(value);
      }
    }
  }
  if (key == "しょ" && polite) return offer("承知いたしました。");
  if (key == "また" && chat) return offer("またあとで！");
  // An incomplete request ending cannot be used for automatic conversion.
  for (View start : {"おね", "おねが", "おねがい", "おねがいし", "おねがいしま",
                     "いた", "いたし", "いたしま", "ありが", "ありがとう"}) {
    if (!key.ends_with(start)) continue;
    const auto action = SplitPrefix(key.substr(0, key.size() - start.size()));
    const auto* stem = lookup.Get(action.key);
    if (!stem || stem->surface.empty()) continue;
    std::string value(action.prefix);
    value += stem->surface;
    if (start.starts_with("あり")) {
      value += "ありがとうございます";
    } else if (start.starts_with("いた")) {
      value += "いたします";
    } else {
      value += polite && !start.starts_with("おねがいし")
                   ? "お願いいたします"
                   : "お願いします";
    }
    return offer(value);
  }
  return std::nullopt;
}

}  // namespace

bool StemRanker::Consider(View value, int cost, bool verbal_noun,
                          bool user_entry, bool proper_noun) {
  if (++seen_ > 48 || user_entry) {
    blocked_ = true;
    return false;
  }
  if (proper_noun) name_ = std::min(name_, cost);
  if (!verbal_noun || proper_noun || cost > kLowConfidence ||
      !IsActionSurface(value) || value == value_) {
    return true;
  }
  if (cost < best_) {
    second_ = best_;
    best_ = cost;
    value_ = value;
  } else {
    second_ = std::min(second_, cost);
  }
  return true;
}

Stem StemRanker::Finish() const {
  if (blocked_ || value_.empty() || second_ - best_ < 350 ||
      name_ - best_ < 700) {
    return {seen_ != 0, {}, 0};
  }
  return {true, value_, best_};
}

bool PoliteContext(View previous) {
  if (previous.size() > 128) return false;
  if (previous.ends_with("。")) previous.remove_suffix(kKana);
  return previous.ends_with("ます") || previous.ends_with("です") ||
         previous.ends_with("ました") || previous.ends_with("ください");
}

std::optional<Suggestion> Suggest(const Input& input,
                                  const StemDictionary& dictionary) {
  const View key = input.reading;
  if (!input.policy.contextual_candidates() || input.app_style >= 4 ||
      !IsKana(key) || key.size() < 2 * kKana) {
    return std::nullopt;
  }
  const bool strong = input.policy.level == 3;
  const bool chat = input.app_style == 2;
  const bool polite = input.app_style == 1 || (!chat && input.polite_context);
  LookupBudget lookup(dictionary);
  if (input.prediction) {
    if (auto result = Complete(key, polite, chat, lookup)) return result;
  }
  if (key.size() < 4 * kKana) return std::nullopt;
  Choice repair;
  for (const auto& [target, surface] : kExpressions) {
    const View prefix = key.starts_with("いつも") ? "いつも" : "";
    const int cost = EditCost(key.substr(prefix.size()), target, strong);
    if (cost == 0) return std::nullopt;
    if (cost < kNoMatch) {
      repair.Offer(cost, std::string(prefix).append(surface));
    }
  }
  if (!repair.surface.empty() && !repair.ambiguous) {
    return Suggestion{Kind::kReading, std::move(repair.surface)};
  }

  // A style alternative is not a claim that a well-formed request is wrong.
  // Keep intentional chat expressions, and never insert a particle after ご.
  if (strong && !chat) {
    constexpr Pair forms[] = {
        {"をおねがいします", "をお願いいたします"},
        {"おねがいします", "をお願いいたします"},
        {"をおねがいいたします", "をお願いいたします"},
        {"におねがいします", "をお願いします"},
        {"をしましたです", "をしました"},
        {"しましたです", "しました"},
        {"させていただきます", "いたします"},
    };
    for (auto [tail, replacement] : forms) {
      if (!key.ends_with(tail)) continue;
      const auto action = SplitPrefix(key.substr(0, key.size() - tail.size()));
      const auto* stem = lookup.Get(action.key);
      if (!stem || stem->surface.empty()) continue;
      if (!action.prefix.empty() && replacement.starts_with("を")) {
        if (tail.starts_with("に")) continue;
        replacement.remove_prefix(kKana);
      }
      if (tail == "をおねがいいたします") return std::nullopt;
      std::string value(action.prefix);
      value.append(stem->surface).append(replacement);
      return Suggestion{Kind::kStyle, std::move(value)};
    }
  }

  // Reject valid endings on a recognized action before attempting an edit.
  // A shorter suffix such as します can itself be part of おねが[い]します:
  // do not test the stem for misspellings until after longer tails.
  std::optional<Pair> exact;
  for (const auto& ending : kEndings) {
    if (!key.ends_with(ending.key)) continue;
    const View head = key.substr(0, key.size() - ending.key.size());
    if (head.empty() || head.ends_with("を")) return std::nullopt;
    const auto* stem = lookup.Get(SplitPrefix(head).key);
    if (stem && stem->known) return std::nullopt;
    exact = ending;
    break;
  }
  for (auto [tail, surface] : kEndings) {
    if (tail.size() < 4 * kKana) continue;
    for (int delta : {0, -1, 1}) {
      const size_t bytes = static_cast<size_t>(
          static_cast<int>(tail.size() / kKana) + delta) * kKana;
      if (key.size() < bytes + 3 * kKana) continue;
      const auto action = SplitPrefix(key.substr(0, key.size() - bytes));
      const auto typed = key.substr(key.size() - bytes);
      const int cost = EditCost(typed, tail, strong);
      if (cost == 0 || cost >= kNoMatch) continue;
      const auto* stem = lookup.Get(action.key);
      if (!stem || stem->surface.empty()) continue;
      repair.Offer(cost, std::string(action.prefix).append(stem->surface).append(surface));
    }
  }
  if (repair.ambiguous) return std::nullopt;
  if (!repair.surface.empty()) {
    return Suggestion{Kind::kReading, std::move(repair.surface)};
  }
  if (exact) {
    const auto action = SplitPrefix(key.substr(0, key.size() - exact->key.size()));
    const auto repaired = RepairStem(action.key, strong, lookup);
    if (!repaired.empty()) {
      return Suggestion{Kind::kReading,
                        std::string(action.prefix).append(repaired).append(
                            exact->surface)};
    }
  }
  return std::nullopt;
}

}  // namespace mozc::rekey
