// Licensed under the same terms as Mozc.
#include "rewriter/rekey_kana.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
// admissible (strong may also reorder three adjacent kana). No recursion,
// edit-distance matrix, regex or inference on the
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
    // Strong only: a stray non-repeated kana inside an otherwise complete
    // ending. Keep its start and final two kana intact (e.g. tense/negation).
    if (strong && target.size() >= 4 * kKana && n >= 2 * kKana &&
        n + 2 * kKana <= target.size()) {
      return 4;
    }
    return kNoMatch;
  }
  if (n + 2 * kKana <= target.size() &&
      typed.substr(n + 2 * kKana) == target.substr(n + 2 * kKana) &&
      typed.substr(n, kKana) == target.substr(n + kKana, kKana) &&
      typed.substr(n + kKana, kKana) == target.substr(n, kKana)) {
    return 2;
  }
  if (strong && n >= 2 * kKana && n + 3 * kKana <= target.size() &&
      typed.substr(n + 3 * kKana) == target.substr(n + 3 * kKana)) {
    const View a = typed.substr(n, 3 * kKana);
    const View b = target.substr(n, 3 * kKana);
    if ((a.substr(0, kKana) == b.substr(2 * kKana) &&
         a.substr(kKana) == b.substr(0, 2 * kKana)) ||
        (a.substr(0, 2 * kKana) == b.substr(kKana) &&
         a.substr(2 * kKana) == b.substr(0, kKana)) ||
        (a.substr(0, kKana) == b.substr(2 * kKana) &&
         a.substr(kKana, kKana) == b.substr(kKana, kKana) &&
         a.substr(2 * kKana) == b.substr(0, kKana))) {
      return 4;
    }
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

// Opt-in wider search, only after an explicit conversion request. Keep two
// start kana and the final kana intact, reject simple completions, and compare
// only the small differing interior. The fixed arrays bound CPU and memory.
int AggressiveEditCost(View typed, View target) {
  constexpr size_t kMaxInterior = 12;
  constexpr int kMaxEdits = 2;
  if (target.size() < 4 * kKana || typed.size() < 4 * kKana ||
      typed.size() + 2 * kKana < target.size() ||
      target.size() + 2 * kKana < typed.size() || target.starts_with(typed) ||
      !typed.starts_with(target.substr(0, 2 * kKana)) ||
      !typed.ends_with(target.substr(target.size() - kKana))) {
    return kNoMatch;
  }
  // Trim only mandatory anchors. The remaining context must still allow an
  // adjacent transposition touching an otherwise matching interior kana.
  typed.remove_prefix(2 * kKana);
  target.remove_prefix(2 * kKana);
  typed.remove_suffix(kKana);
  target.remove_suffix(kKana);
  const size_t a = typed.size() / kKana;
  const size_t b = target.size() / kKana;
  if (a > kMaxInterior || b > kMaxInterior) return kNoMatch;
  std::array<std::array<int, kMaxInterior + 1>, 3> rows{};
  for (size_t j = 0; j <= b; ++j) rows[0][j] = static_cast<int>(j);
  for (size_t i = 1; i <= a; ++i) {
    auto& row = rows[i % 3];
    const auto& prev = rows[(i - 1) % 3];
    row[0] = static_cast<int>(i);
    const View x = typed.substr((i - 1) * kKana, kKana);
    for (size_t j = 1; j <= b; ++j) {
      const View y = target.substr((j - 1) * kKana, kKana);
      row[j] = std::min({prev[j] + 1, row[j - 1] + 1,
                         prev[j - 1] + (x == y ? 0 : 2)});
      if (i > 1 && j > 1 && x == target.substr((j - 2) * kKana, kKana) &&
          y == typed.substr((i - 2) * kKana, kKana)) {
        row[j] = std::min(row[j], rows[(i - 2) % 3][j - 2] + 1);
      }
    }
  }
  const int edits = rows[a % 3][b];
  return edits > 0 && edits <= kMaxEdits ? 6 + edits : kNoMatch;
}

struct Choice {
  int cost = kNoMatch;
  int alternative_cost = kNoMatch;
  std::string surface;
  bool ambiguous = false;
  bool preview = false;
  bool preview_scope_conflict = false;
  std::string preview_prefix;

  void Offer(int score, std::string candidate, bool eligible = false,
             std::string prefix = {}) {
    if (candidate == surface) {
      if (score == cost && eligible && !preview_scope_conflict) {
        if (preview && preview_prefix != prefix) {
          preview = false;  // Two equal origins disagree about scope.
          preview_scope_conflict = true;
        } else {
          preview = true;
          preview_prefix = std::move(prefix);
        }
      }
      if (score > cost) return;
    } else if (score >= cost) {
      alternative_cost = std::min(alternative_cost, score);
      ambiguous |= score == cost;
      return;
    } else {
      alternative_cost = std::min(alternative_cost, cost);
    }
    if (score < cost) {
      cost = score;
      surface = std::move(candidate);
      ambiguous = false;
      preview = eligible;
      preview_scope_conflict = false;
      preview_prefix = std::move(prefix);
    }
  }

  bool ConfidentPreview() const {
    return preview && alternative_cost - cost >= 2;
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

struct ActionHead {
  Action action;
  View particle;
};

ActionHead SplitEndingHead(View head) {
  View particle;
  // Preserve an explicit object marker, and never invent or replace one.
  if (head.ends_with("を")) {
    head.remove_suffix(kKana);
    particle = "を";
  }
  return {SplitPrefix(head), particle};
}

// For a complete, well-formed inflection, we can separately test mistakes
// *in* the action noun. Never edit a recognized reading (even an ambiguous
// or protected one). Require a clear cost gap over other spellings.
std::string RepairStem(View key, bool strong, LookupBudget& lookup,
                       bool* competing_evidence=nullptr) {
  if(competing_evidence)*competing_evidence=false;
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
  if(competing_evidence)*competing_evidence=best<100000;
  return second - best >= 700 ? value : std::string();
}

// Missing interior kana or one dropped Roman consonant (bare vowel) in
// common business action nouns, with exact complete polite endings only. Never repair a known/protected spelling and never
// offer an automatic preview. The dictionary supplies the actual surface,
// with its normal verbal-noun/name/cost protections. A single reading is
// required before consulting it, rather than choosing an arbitrary high
// frequency word among multiple plausible deletions.
constexpr View kWorkStemReadings[] = {
    "かくにん","けんとう","かいとう","へんしん","れんらく","ほうこく",
    "たいおう","しゅうせい","へんこう","せってい","こうしん","ほぞん",
    "きょうゆう","はいしん","そうふ","ていしゅつ","ちょうせい","かくてい",
    "しょうにん","とうろく","さいきどう","せつぞく","せつだん","せっち",
    "ひょうじ","どうさ","けんしょう","ちょうさ","かいせき","しゅうけい",
    "しゅうしゅう","かんり","かんし","かんせい","せいり","とうごう",
    "こうせい","へんしゅう","しゅつりょく","にゅうりょく","しゅとく",
    "しんせい","しょうかい","しょうごう","かんさ",
    "てきよう","かいじょ","ふくげん","ふっきゅう","しょうきょ",
    "いこう","こうちく","せつめい","きょうりょく","しょうだく",
    "じっし","じっこう","じゅんび","かいし","しゅうりょう","えんちょう",
    "ついか","さくじょ","へんかん","じゅうふく","てんそう","うけつけ",
    "しょり","はいふ","こうかい","せっけい","ていせい",
    "しょうりゃく","しんこう","じゅうでん","てんけん","ちゅうし",
  };
struct MissingWorkStem { bool plausible=false; std::string surface; View reading; };
MissingWorkStem RepairMissingWorkStem(View key, LookupBudget& lookup) {
  if (key.size() < 3 * kKana || key.size() > 7 * kKana) return {};
  const auto* original = lookup.Get(key);
  if (!original || original->known) return {};
  View match;
  // Only single consonant+vowel table readings (ka -> a, ki -> i,
  // etc.). These are the actual ordinary Roman entries, not a generic
  // kana substitution or keyboard-neighbor guess. Leave the first/last
  // kana, negation, object and complete inflection untouched.
  constexpr View vowel_groups[] = {
      "あかさたなはまやらわがざだばぱ",
      "いきしちにひみりぎじぢびぴ",
      "うくすつぬふむゆるぐずづぶぷ",
      "えけせてねへめれげぜでべぺ",
      "おこそとのほもよろごぞどぼぽ"};
  for (View target : kWorkStemReadings) {
    if ((target.size()!=key.size()+kKana && target.size()!=key.size()) ||
        target.substr(0,kKana)!=key.substr(0,kKana) ||
        target.substr(target.size()-kKana)!=key.substr(key.size()-kKana))
      continue;
    bool matched=false;
    for (size_t i=kKana; i+kKana<target.size(); i+=kKana) {
      if (target.substr(0,i)!=key.substr(0,i))continue;
      if (target.size()==key.size()+kKana) {
        if (target.substr(i+kKana)==key.substr(i))matched=true;
      } else if (target.substr(i+kKana)==key.substr(i+kKana)) {
        const View bare=key.substr(i,kKana),full=target.substr(i,kKana);
        if(bare!=full) {
          for(View group:vowel_groups)
            if(bare==group.substr(0,kKana) && group.find(full)!=View::npos)
              matched=true;
        }
      }
      if(matched)break;
    }
    if (!matched) continue;
    if (!match.empty() && match!=target) return {true,{}};
    match=target;
  }
  if (match.empty())return {};
  const auto* stem=lookup.Get(match);
  return {true,stem && !stem->surface.empty() && stem->cost<=4200
             ? stem->surface : std::string(), match};
}

// A longer sentence can end in a normal object followed by an action whose
// inflection was mistyped. Never guess how to translate the object, change
// the action noun, or try general two-edit matching on arbitrary suffixes.
// The caller has already verified a native segment boundary at the particle.
// Additional polite auxiliaries for explicit strongest-mode correction.
// One internal missing/repeated/adjacent swapped kana only; preserve the
// first and last two kana. Keep negation/tense and the native lexical stem.
// This is a family of grammatical endings, not word-specific replacements.
// Casual endings are linguistically less constrained than business
// auxiliaries. A dropped kana can be intentional (e.g. みてれる).
// Accept only a single repeated interior kana, preserving the two
// leading/trailing anchors and every other kana.
constexpr View kChatRequestEndings[] = {
    "おいてくれないかな",
    "おいてくれるかな",
    "おいてくれるとたすかります",
    "おいてもらえないかな",
    "おいてもらえますか",
    "おいてもらえませんか",
    "おいてもらえるかな",
    "おいてもらってもいいですか",
    "からでもいいですか",
    "からでもだいじょうぶですか",
    "くれたらうれしいです",
    "くれないかな",
    "くれるかな",
    "くれるとありがたいです",
    "みてくれないかな",
    "みてくれるかな",
    "みてくれるとたすかります",
    "みてもらえないかな",
    "みてもらえますか",
    "みてもらえませんか",
    "みてもらえるかな",
    "もらえたらうれしいです",
    "もらえないかな",
    "もらえるかな",
    "もらえるとありがたいです",
    "もらってからでいいですか",
    "もらってからでだいじょうぶですか",
    "もらってもいいかな",
    "もらってもいいですか",
    "もらってもだいじょうぶですか",
};
bool IsChatRequestEnding(View target) {
  return std::binary_search(std::begin(kChatRequestEndings),
                            std::end(kChatRequestEndings),target);
}
bool RepeatedChatKana(View typed,View target) {
  if(target.size()<5*kKana||typed.size()!=target.size()+kKana)return false;
  for(size_t i=2*kKana;i+2*kKana<target.size();i+=kKana){
    if(typed.substr(0,i+kKana)==target.substr(0,i+kKana)&&
       typed.substr(i+kKana,kKana)==target.substr(i,kKana)&&
       typed.substr(i+2*kKana)==target.substr(i+kKana))return true;
  }
  return false;
}
// Productive business report stance, not sentence-specific replacements.
// Quoted state, reporter, polarity and tense are separate exact anchors.
// Only a repeated or adjacent-transposed interior kana in the reporter
// is eligible; do not repair an ambiguous changed proposition.
constexpr View kPerceptionRoots[]={"にんしきして","りかいして","はあくして",
    "そうていして","しょうちして","よそくして"};
constexpr View kPerceptionTails[]={"います","おります","いました","おりました",
    "いません","おりません"};
size_t PerceptionStart(View target){
  const size_t quote=target.find("と");
  if(quote==View::npos)return View::npos;
  const size_t at=quote+kKana;
  const View body=target.substr(at);
  for(View root:kPerceptionRoots)if(body.starts_with(root))
    for(View end:kPerceptionTails)if(body.substr(root.size())==end)return at;
  return View::npos;
}
bool IsPerceptionEnding(View target){return PerceptionStart(target)!=View::npos;}
bool PerceptionEdit(View typed,View target){
  const size_t at=PerceptionStart(target);
  if(at==View::npos||!typed.starts_with(target.substr(0,at+kKana))||
      !typed.ends_with(target.substr(target.size()-2*kKana)))return false;
  for(size_t pos=at+kKana;pos+2*kKana<target.size();pos+=kKana){
    if(typed.size()==target.size()+kKana&&
       typed.substr(0,pos+kKana)==target.substr(0,pos+kKana)&&
       typed.substr(pos+kKana,kKana)==target.substr(pos,kKana)&&
       typed.substr(pos+2*kKana)==target.substr(pos+kKana))return true;
    if(typed.size()==target.size()&&pos+3*kKana<=target.size()&&
       target.substr(pos,kKana)!=target.substr(pos+kKana,kKana)&&
       typed.substr(0,pos)==target.substr(0,pos)&&
       typed.substr(pos,kKana)==target.substr(pos+kKana,kKana)&&
       typed.substr(pos+kKana,kKana)==target.substr(pos,kKana)&&
       typed.substr(pos+2*kKana)==target.substr(pos+2*kKana))return true;
  }
  return false;
}
#define REKEY_PERCEPTION_INFLECT(X,P,S,R,V) \
  X(P,S,R,V,"います") X(P,S,R,V,"おります") \
  X(P,S,R,V,"いました") X(P,S,R,V,"おりました") \
  X(P,S,R,V,"いません") X(P,S,R,V,"おりません")
#define REKEY_PERCEPTION_SET(X,P,S) \
  REKEY_PERCEPTION_INFLECT(X,P,S,"にんしきして","認識して") \
  REKEY_PERCEPTION_INFLECT(X,P,S,"りかいして","理解して") \
  REKEY_PERCEPTION_INFLECT(X,P,S,"はあくして","把握して") \
  REKEY_PERCEPTION_INFLECT(X,P,S,"そうていして","想定して") \
  REKEY_PERCEPTION_INFLECT(X,P,S,"しょうちして","承知して") \
  REKEY_PERCEPTION_INFLECT(X,P,S,"よそくして","予測して")
#define REKEY_PERCEPTION_PAIR(P,S,R,V,E) {P "と" R E,S "と" V E},
#define REKEY_PERCEPTION_TE(P,S,R,V,E) {P "と" R E,P "と" R E},
#define REKEY_PERCEPTION_VIEW(P,S,R,V,E) P "と" R E,
constexpr Pair kPerceptionActionEndings[] = {
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"する","する")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"した","した")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"しない","しない")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"しなかった","しなかった")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"している","している")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"していた","していた")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"していない","していない")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_PAIR,"していなかった","していなかった")
};
constexpr Pair kLongAuxiliaryEndings[] = {

      {"していただけますか", "していただけますか"},
      {"していただけませんか", "していただけませんか"},
      {"していただきました", "していただきました"},
      {"してもらえますか", "してもらえますか"},
      {"してもらえませんか", "してもらえませんか"},
      {"しておいてください", "しておいてください"},
      {"しておきました", "しておきました"},
      {"していませんでした", "していませんでした"},
      {"していません", "していません"},
      {"しませんでした", "しませんでした"},
      {"できませんでした", "できませんでした"},
      // Productive request grammar: the verbal noun is still proved by the
      // system dictionary. These are not hard-coded complete sentences.
      {"していただけますでしょうか", "していただけますでしょうか"},
      {"していただけないでしょうか", "していただけないでしょうか"},
      {"していただければさいわいです", "していただければ幸いです"},
      {"していただけるとたすかります", "していただけると助かります"},
      {"していただきありがとうございます", "していただきありがとうございます"},
      {"してくださりありがとうございます", "してくださりありがとうございます"},
      {"しておいていただけますか", "しておいていただけますか"},
      {"しておいていただけますでしょうか", "しておいていただけますでしょうか"},
      {"しておいていただけないでしょうか", "しておいていただけないでしょうか"},
      {"してもらえるとたすかります", "してもらえると助かります"},
      {"してもらっていいですか", "してもらっていいですか"},
      {"してくださいますようおねがいいたします", "してくださいますようお願いいたします"},
      // Complete work-plan, permission, necessity and past-state grammar.
      // The existing one-edit, unchanged first/last-kana and dictionary
      // witness gates remain mandatory; never infer a changed polarity.
      {"していました","していました"},{"しておりました","しておりました"},
      {"しておきます","しておきます"},
      {"するよていです","する予定です"},
      {"しようとおもいます","しようと思います"},
      {"するひつようがあります","する必要があります"},
      {"するひつようはありません","する必要はありません"},
      {"することができます","することができます"},
      {"することができません","することができません"},
      {"することができました","することができました"},
      {"することができませんでした","することができませんでした"},
      {"してもよろしいでしょうか","してもよろしいでしょうか"},
      {"してもかまいませんか","してもかまいませんか"},
      {"していただいてもよろしいでしょうか","していただいてもよろしいでしょうか"},
      {"しなおしてください","し直してください"},
      // Complete commitments, obligations, prohibitions and apology/request grammar.
      {"してしまいました","してしまいました"},
      {"してしまいもうしわけありません","してしまい申し訳ありません"},
      {"しないようにします","しないようにします"},
      {"しなければなりません","しなければなりません"},
      {"しなくてもだいじょうぶです","しなくても大丈夫です"},
      {"するようにしてください","するようにしてください"},
      {"するつもりです","するつもりです"},
      {"したいとおもいます","したいと思います"},
      {"していただきたいです","していただきたいです"},
      {"していただけるとありがたいです","していただけるとありがたいです"},
      {"したほうがよいです","した方がよいです"},
      {"してはいけません","してはいけません"},
    // Productive humble commitments, decisions and ongoing work.
    {"させていただきます","させていただきます"},
    {"させていただきました","させていただきました"},
    {"させていただいております","させていただいております"},
    {"させていただければさいわいです","させていただければ幸いです"},
    {"させていただいてもよろしいでしょうか","させていただいてもよろしいでしょうか"},
    {"することになりました","することになりました"},
    {"することにしました","することにしました"},
    {"することはできません","することはできません"},
    {"してまいります","してまいります"},
    {"していくよていです","していく予定です"},
    {"していきたいとおもいます","していきたいと思います"},
    {"していただいております","していただいております"},
    // Complete advice, prohibition and follow-up actions, grounded by the
    // existing unchanged dictionary stem and one internal kana edit.
    {"しないほうがよいです","しない方がよいです"},
    {"しないほうがいいです","しない方がいいです"},
    {"したほうがいいです","した方がいいです"},
    {"したほうがよいでしょうか","した方がよいでしょうか"},
    {"しないほうがよいでしょうか","しない方がよいでしょうか"},
    {"してももんだいありません","しても問題ありません"},
    {"してももんだいないでしょうか","しても問題ないでしょうか"},
    {"しなくてももんだいありません","しなくても問題ありません"},
    {"しなくてももんだいないでしょうか","しなくても問題ないでしょうか"},
    {"しないといけません","しないといけません"},
    {"しなくてはいけません","しなくてはいけません"},
    {"しておくひつようがあります","しておく必要があります"},
    {"しておくひつようはありません","しておく必要はありません"},
    {"してかられんらくします","してから連絡します"},
    {"してからほうこくします","してから報告します"},
    {"したあとでかくにんします","した後で確認します"},
    {"してからはんだんします","してから判断します"},
    // Complete observed-state reports: preserve polarity and exact lexical stem.
    {"していることがわかりました","していることが分かりました"},
    {"していないことがわかりました","していないことが分かりました"},
    {"しているかもしれません","しているかもしれません"},
    {"していないかもしれません","していないかもしれません"},
    {"しているかどうかふめいです","しているかどうか不明です"},
    {"していないかどうかふめいです","していないかどうか不明です"},
    {"しているかのうせいがあります","している可能性があります"},
    {"していないかのうせいがあります","していない可能性があります"},
    {"しているようにみえます","しているように見えます"},
    {"していないようにみえます","していないように見えます"},
    {"しているとおもわれます","していると思われます"},
    {"していないとおもわれます","していないと思われます"},
    {"していることがはんめいしました","していることが判明しました"},
    {"していないことがはんめいしました","していないことが判明しました"},
    {"しているかかくにんちゅうです","しているか確認中です"},
    {"していないかかくにんちゅうです","していないか確認中です"},
    // State continuity, sequence and confirmed recovery language.
    {"したままになっています","したままになっています"},
    {"しないままになっています","しないままになっています"},
    {"しているじょうたいです","している状態です"},
    {"していないじょうたいです","していない状態です"},
    {"していたじょうたいです","していた状態です"},
    {"していなかったじょうたいです","していなかった状態です"},
    {"しているあいだはつかえません","している間は使えません"},
    {"しているあいだはつかえます","している間は使えます"},
    {"してからまもなくおわります","してから間もなく終わります"},
    {"してからしばらくたちました","してからしばらく経ちました"},
    {"してからしばらくまってください","してからしばらく待ってください"},
    {"したところせいじょうになりました","したところ正常になりました"},
    {"しなおしたところかいぜんしました","し直したところ改善しました"},
    {"しているとちゅうです","している途中です"},
    {"しているところです","しているところです"},
    // Scheduling, pending decisions and conditional follow-up. Preserve tense and negation.
    {"することになっています","することになっています"},
    {"するよていになっています","する予定になっています"},
    {"するよていでした","する予定でした"},
    {"するひつようがあるでしょうか","する必要があるでしょうか"},
    {"するひつようはないでしょうか","する必要はないでしょうか"},
    {"するかどうかけんとうしています","するかどうか検討しています"},
    {"するかどうかはきまっていません","するかどうかは決まっていません"},
    {"するようにおねがいいたします","するようにお願いいたします"},
    {"するようにしていただけますか","するようにしていただけますか"},
    {"するようにしています","するようにしています"},
    {"しないようにしてください","しないようにしてください"},
    {"しないことになっています","しないことになっています"},
    {"しなかったためかくにんします","しなかったため確認します"},
    {"するばあいはれんらくしてください","する場合は連絡してください"},
    {"しないばあいはれんらくしてください","しない場合は連絡してください"},
    {"したられんらくしてください","したら連絡してください"},
    {"したらかくにんしてください","したら確認してください"},
      // Preparation, trial and prerequisite reports retain the original
      // action, polarity and completed ending. Only bounded kana edits.
      {"しておかなければなりません","しておかなければなりません"},
      {"しておかなければいけません","しておかなければいけません"},
      {"しておかなくてはいけません","しておかなくてはいけません"},
      {"しておかなくてもだいじょうぶです","しておかなくても大丈夫です"},
      {"しておかないほうがよいです","しておかない方がよいです"},
      {"してみないとわかりません","してみないと分かりません"},
      {"してみなければわかりません","してみなければ分かりません"},
      {"してみたところもんだいありませんでした","してみたところ問題ありませんでした"},
      {"してみたところかいぜんしました","してみたところ改善しました"},
      {"してみたところかわりませんでした","してみたところ変わりませんでした"},
      {"してからでないとわかりません","してからでないと分かりません"},
      {"してからでないとできません","してからでないとできません"},
      {"してからでなければはんだんできません","してからでなければ判断できません"},
      {"しておいたほうがよいでしょうか","しておいた方がよいでしょうか"},
      {"しておいたほうがよいです","しておいた方がよいです"},
      {"してみたほうがよいでしょうか","してみた方がよいでしょうか"},
      {"してみてもよろしいでしょうか","してみてもよろしいでしょうか"},
      {"してみてもかまいませんか","してみてもかまいませんか"},
      // Short honorific constructions omit して but require explicit ご.
      {"いただけますか", "いただけますか"},
      {"いただけませんか", "いただけませんか"},
      {"いただけますでしょうか", "いただけますでしょうか"},
      {"いただけないでしょうか", "いただけないでしょうか"},
      {"いただければさいわいです", "いただければ幸いです"},
      {"いただけるとたすかります", "いただけると助かります"},
      {"いただきありがとうございます", "いただきありがとうございます"},
      {"くださりありがとうございます", "くださりありがとうございます"},
      {"くださいますようおねがいいたします", "くださいますようお願いいたします"},
      // Complete chat requests, permission and follow-up clauses.
      {"してもらえるかな","してもらえるかな"},
      {"してもらえないかな","してもらえないかな"},
      {"してくれるかな","してくれるかな"},
      {"してくれないかな","してくれないかな"},
      {"してもらってもいいかな","してもらってもいいかな"},
      {"してもらってもいいですか","してもらってもいいですか"},
      {"してもらってもだいじょうぶですか","してもらってもだいじょうぶですか"},
      {"しておいてもらえるかな","しておいてもらえるかな"},
      {"しておいてもらえないかな","しておいてもらえないかな"},
      {"しておいてくれるかな","しておいてくれるかな"},
      {"しておいてくれないかな","しておいてくれないかな"},
      {"しておいてもらえますか","しておいてもらえますか"},
      {"しておいてもらえませんか","しておいてもらえませんか"},
      {"しておいてもらってもいいですか","しておいてもらってもいいですか"},
      {"してみてもらえるかな","してみてもらえるかな"},
      {"してみてもらえないかな","してみてもらえないかな"},
      {"してみてくれるかな","してみてくれるかな"},
      {"してみてくれないかな","してみてくれないかな"},
      {"してみてもらえますか","してみてもらえますか"},
      {"してみてもらえませんか","してみてもらえませんか"},
      {"してもらえたらうれしいです","してもらえたらうれしいです"},
      {"してくれたらうれしいです","してくれたらうれしいです"},
      {"してもらえるとありがたいです","してもらえるとありがたいです"},
      {"してくれるとありがたいです","してくれるとありがたいです"},
      {"してもらってからでいいですか","してもらってからでいいですか"},
      {"してもらってからでだいじょうぶですか","してもらってからでだいじょうぶですか"},
      {"しておいてくれるとたすかります","しておいてくれるとたすかります"},
      {"してみてくれるとたすかります","してみてくれるとたすかります"},
      {"してからでもいいですか","してからでもいいですか"},
      {"してからでもだいじょうぶですか","してからでもだいじょうぶですか"},

};

// In an otherwise exact, complete grammatical ending, tolerate only these
// established malformed closing phrases. The caller must prove the unchanged
// lexical head and keep negation/question/tense exactly. Never fix arbitrary
// homophones, arbitrary terminal substitutions or incomplete prefixes.
constexpr Pair kFormalClosingTypos[] = {
    {"でしょか", "でしょうか"},
    {"くたさい", "ください"},
    {"くだささい", "ください"},
    {"くだい", "ください"},
    {"ありがとうござます", "ありがとうございます"},
    {"ありがとございます", "ありがとうございます"},
};
int FormalClosingEdit(View typed, View target) {
  for (const auto& [bad, good] : kFormalClosingTypos) {
    if (!typed.ends_with(bad) || !target.ends_with(good)) continue;
    const auto prefix = target.substr(0,target.size()-good.size());
    if (prefix.size() < 2*kKana ||
        typed.substr(0,typed.size()-bad.size()) != prefix) continue;
    return 2;
  }
  return kNoMatch;
}

bool MissingDakutenBeforeFormalClosing(View typed,View target);
bool OmissionBeforeFormalClosing(View typed,View target);

// Native Japanese honorific verbs use お + an exact inflected stem, rather
// than ご + a Sino-Japanese verbal noun. Keep the stem untouched. This
// independent grammatical family covers complete requests only, not a
// general lexical rewrite or a prediction. A live overlay additionally
// requires the actual native head and opening tail kana as its witness.
std::optional<Suggestion> RepairNativeHonorific(View key, View native_top) {
  constexpr Pair heads[] = {
      {"おしらせ","お知らせ"},{"おまち","お待ち"},
      {"おおくり","お送り"},{"おうけとり","お受け取り"},
      {"おもち","お持ち"},{"おわたし","お渡し"},
      {"おもうしこみ","お申し込み"},{"おしはらい","お支払い"},
      {"おつかい","お使い"},{"おためし","お試し"},
      {"おえらび","お選び"},{"おしらべ","お調べ"},
      {"おこし","お越し"},{"おもどり","お戻り"},
      {"おたずね","お尋ね"},{"おつたえ","お伝え"},
      {"おかえし","お返し"},{"おあずけ","お預け"},
      {"および","お呼び"},{"おたちより","お立ち寄り"},
      {"おとりかえ","お取り替え"},{"おひきとり","お引き取り"},
      {"おはらいこみ","お払い込み"},{"おとどけ","お届け"},
  };
  constexpr Pair endings[] = {
      {"ください","ください"},{"くださいませ","くださいませ"},
      {"いただけますか","いただけますか"},
      {"いただけませんか","いただけませんか"},
      {"いただけますでしょうか","いただけますでしょうか"},
      {"いただけないでしょうか","いただけないでしょうか"},
      {"いただければさいわいです","いただければ幸いです"},
      {"いただけるとたすかります","いただけると助かります"},
      {"いただきありがとうございます","いただきありがとうございます"},
      {"くださりありがとうございます","くださりありがとうございます"},
      {"くださいますようおねがいいたします","くださいますようお願いいたします"},
  };
  const bool after_object=!native_top.empty();
  View action=key;
  if(after_object) {
    const size_t marker=key.find("を");
    if(marker==View::npos||marker<2*kKana||
       key.find("を",marker+kKana)!=View::npos)return std::nullopt;
    action=key.substr(marker+kKana);
  } else if(key.find("を")!=View::npos)return std::nullopt;
  const Pair* head=nullptr;
  for(const auto& entry:heads)
    if(action.starts_with(entry.key)&&(!head||entry.key.size()>head->key.size()))head=&entry;
  if(!head)return std::nullopt;
  const View typed=action.substr(head->key.size());
  if(typed.size()<3*kKana)return std::nullopt;
  for(const auto& ending:endings)
    if(typed==ending.key||ending.key.starts_with(typed))return std::nullopt;
  if(after_object&&(!native_top.starts_with(head->surface)||
        !typed.starts_with(native_top.substr(head->surface.size()))))return std::nullopt;
  Choice repair;
  for(const auto& [tail,surface]:endings) {
    int cost=kNoMatch;
    if(tail=="ください"||tail=="くださいませ") {
      const View extra=tail.substr(View("ください").size());
      for(View bad:{"くたさい","くだい","くさだい","くだささい","くください","くだださい"}) {
        if(typed==std::string(bad).append(extra))cost=2;
      }
    }
    if(typed.starts_with(tail.substr(0,2*kKana))) {
      const int closing=FormalClosingEdit(typed,tail);
      if(closing<cost)cost=closing;
      const int one=EditCost(typed,tail,false);
      if(one<=2&&typed.ends_with(tail.substr(tail.size()-2*kKana))&&
          IsReversibleLiveReadingEdit(typed,tail))cost=std::min(cost,one);
    }
    // A separately licensed missing dakuten and known malformed closing
    // now also work with these exact native honorific heads. The unchanged
    // beginning of the tail remains part of the reversible preview witness.
    const bool compound_closing=MissingDakutenBeforeFormalClosing(typed,tail)||
        OmissionBeforeFormalClosing(typed,tail);
    if(compound_closing)cost=std::min(cost,4);
    if(cost>=kNoMatch)continue;
    const auto value=std::string(head->surface).append(surface);
    // Do not accept a different lexical segmentation or kanji compound.
    // If even the first tail kana did not survive normal native conversion,
    // offer the explicit candidate but never auto-preview it.
    const auto witness=std::string(head->surface).append(typed.substr(0,compound_closing?2*kKana:kKana));
    repair.Offer(cost,value,true,witness);
  }
  if(repair.ambiguous||repair.surface.empty())return std::nullopt;
  return Suggestion{Kind::kReading,std::move(repair.surface),after_object,
                    repair.ConfidentPreview(),std::move(repair.preview_prefix)};
}

// Maximum-strength long auxiliary recovery for two independent physical
// key repeats. Require exactly two internal duplicated kana, a complete
// long ending, unchanged first and last two kana, and distinct repeat
// sites. No arbitrary two-edit spelling, deletion, polarity or tense change.
bool DoubleRepeatedLongEnding(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<9*kKana||
     typed.size()!=target.size()+2*kKana||
     !typed.starts_with(target.substr(0,2*kKana))||
     !typed.ends_with(target.substr(target.size()-2*kKana)))return false;
  size_t i=0,j=0,last=0;int count=0;
  while(i<typed.size()&&j<target.size()){
    if(typed.substr(i,kKana)==target.substr(j,kKana)){
      i+=kKana;j+=kKana;continue;
    }
    if(count==2||i<2*kKana||j<2*kKana||j+2*kKana>target.size()||
       (count&&j<last+2*kKana)||typed.substr(i,kKana)!=typed.substr(i-kKana,kKana)||
       typed.substr(i,kKana)!=target.substr(j-kKana,kKana))return false;
    ++count;last=j;i+=kKana;
  }
  return count==2&&i==typed.size()&&j==target.size();
}

// A second, independent class of maximum-strength two-slip correction:
// one internal duplicate plus an explicit, already recognized formal
// closing typo. Remove exactly one duplicate only before the closing,
// and never generalize to arbitrary substitutions or incomplete endings.
bool RepeatedBeforeFormalClosing(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<9*kKana||
     !typed.starts_with(target.substr(0,2*kKana)))return false;
  constexpr Pair closings[]={
    {"でしょか","でしょうか"},{"くたさい","ください"},
    {"くだささい","ください"},{"くだい","ください"},
    {"ありがとうござます","ありがとうございます"},
    {"ありがとございます","ありがとうございます"},
  };
  for(const auto& [bad,good]:closings){
    if(!typed.ends_with(bad)||!target.ends_with(good))continue;
    const View a=typed.substr(0,typed.size()-bad.size());
    const View b=target.substr(0,target.size()-good.size());
    if(b.size()<5*kKana||a.size()!=b.size()+kKana)continue;
    size_t j=0;
    while(j<b.size()&&a.substr(j,kKana)==b.substr(j,kKana))j+=kKana;
    // Require two observed kana between the duplicate and the closing.
    if(j<2*kKana||b.size()<j+2*kKana||
       a.substr(j,kKana)!=a.substr(j-kKana,kKana)||
       a.substr(j+kKana)!=b.substr(j))continue;
    std::string corrected(a.substr(0,j));corrected+=a.substr(j+kKana);corrected+=bad;
    if(FormalClosingEdit(corrected,target)==2)return true;
  }
  return false;
}

bool FixedAuxiliaryDakutenEdit(View typed,View target);

// Two separate, specifically licensed slips in a complete long request:
// a missing dakuten within an existing fixed auxiliary, then a known
// malformed closing. This is not a generic second-edit distance rule.
// The full intended grammar, noun, native prefix and final two kana still
// have to be independently witnessed by the ordinary request path.
bool MissingDakutenBeforeFormalClosing(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<10*kKana||
     target.size()>22*kKana||!typed.starts_with(target.substr(0,2*kKana)))return false;
  size_t proofs=0;
  for(const auto& [bad,good]:kFormalClosingTypos){
    if(!typed.ends_with(bad)||!target.ends_with(good))continue;
    const View prefix=typed.substr(0,typed.size()-bad.size());
    const size_t closing=target.size()-good.size();
    if(prefix.size()!=closing||closing<5*kKana)continue;
    std::string restored(prefix);restored.append(good);
    if(!FixedAuxiliaryDakutenEdit(restored,target))continue;
    size_t missing=0;
    while(missing<closing&&View(restored).substr(missing,kKana)==target.substr(missing,kKana))
      missing+=kKana;
    // Require two unchanged kana strictly between errors. No edits to the
    // first two kana, and no polarity/tense or novel closure inference.
    if(missing<2*kKana||missing+3*kKana>closing)continue;
    std::string corrected(target.substr(0,closing));corrected.append(bad);
    if(FormalClosingEdit(corrected,target)!=2)continue;
    if(++proofs>1)return false;
  }
  return proofs==1;
}

// Two independent omissions, but not generic deletion distance: the first
// is a single missing kana in one of the fixed, witnessed request auxiliaries
// below; the second is an already licensed malformed formal closing. Two
// unchanged intermediate kana and both opening/final anchors are mandatory.
bool OmissionBeforeFormalClosing(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<10*kKana||
     target.size()>24*kKana||!typed.starts_with(target.substr(0,2*kKana))||
     !typed.ends_with(target.substr(target.size()-kKana)))return false;
  constexpr std::pair<View,size_t> licensed[]={
    {"いただけます",2},{"いただけます",3},
    {"いただけない",2},{"いただけない",3},
    {"いただいても",3},{"いただいても",4},
  };
  size_t proofs=0;
  for(const auto& [bad,good]:kFormalClosingTypos){
    if(good!="でしょうか"||bad!="でしょか"||
       !typed.ends_with(bad)||!target.ends_with(good))continue;
    // Closing substitution must itself be an omission (not a voiced error,
    // repeat or another inferred change).
    if(bad.size()+kKana!=good.size())continue;
    const View a=typed.substr(0,typed.size()-bad.size());
    const View b=target.substr(0,target.size()-good.size());
    if(b.size()!=a.size()+kKana||b.size()<5*kKana)continue;
    for(const auto& [fragment,index]:licensed){
      size_t from=0;
      for(;;){
        const size_t where=b.find(fragment,from);
        if(where==View::npos)break;
        from=where+kKana;
        const size_t at=where+index*kKana;
        if(at<2*kKana||at+3*kKana>b.size())continue;
        // Exact grammar except the one missing kana. Reject adjacent equal
        // kana that make a deletion proof ambiguous.
        if(b.substr(at,kKana)==b.substr(at-kKana,kKana)||
           b.substr(at,kKana)==b.substr(at+kKana,kKana))continue;
        if(a.substr(0,at)!=b.substr(0,at)||a.substr(at)!=b.substr(at+kKana))continue;
        const std::string corrected=std::string(b).append(bad);
        if(FormalClosingEdit(corrected,target)!=2)continue;
        if(++proofs>1)return false;
      }
    }
  }
  return proofs==1;
}

struct PerceptionActionResult{
  bool handled=false;
  std::optional<Suggestion> suggestion;
};
PerceptionActionResult RepairPerceptionAction(View key,View native_top,LookupBudget& lookup){
  if(key.find("と")==View::npos)return {};
  View action=key;bool after_object=false;
  const size_t marker=key.find("を");
  if(marker!=View::npos){
    if(marker<2*kKana||key.find("を",marker+kKana)!=View::npos||native_top.empty())return {};
    action=key.substr(marker+kKana);after_object=true;
  }
  Choice choice;
  for(const auto& [tail,surface]:kPerceptionActionEndings){
    if(action.size()>=tail.size()+3*kKana&&action.ends_with(tail)){
      const auto* stem=lookup.Get(action.substr(0,action.size()-tail.size()));
      if(stem&&stem->known)return {true,{}};
    }
    for(size_t length:{tail.size(),tail.size()+kKana}){
      if(action.size()<length+3*kKana)continue;
      const View typed=action.substr(action.size()-length);
      if(!PerceptionEdit(typed,tail))continue;
      const auto* stem=lookup.Get(action.substr(0,action.size()-length));
      if(!stem||stem->surface.empty()||stem->cost>4200)continue;
      if(after_object){
        if(!native_top.starts_with(stem->surface))continue;
        const auto inflection=native_top.substr(stem->surface.size());
        if(!inflection.empty()&&(!IsKana(inflection)||!typed.starts_with(inflection)))continue;
      }
      const auto prefix=std::string(stem->surface).append(tail.substr(0,2*kKana));
      choice.Offer(2,std::string(stem->surface).append(surface),true,prefix);
    }
  }
  if(choice.ambiguous)return {true,{}};
  if(choice.surface.empty())return {};
  return {true,Suggestion{Kind::kReading,std::move(choice.surface),after_object,
       choice.ConfidentPreview(),std::move(choice.preview_prefix)}};
}

std::optional<Suggestion> RepairLongAuxiliary(View key, View native_top,
                                               LookupBudget& lookup) {
  // Never rewrite already-complete legitimate endings, even if another
  // grammar family is one edit away.
  for (const auto& e : kLongAuxiliaryEndings)
    if (key.ends_with(e.key)) return std::nullopt;

  auto try_action = [&](View action, bool after_object) -> std::optional<Suggestion> {
    Choice repair;
    for (const auto& [tail, surface] : kLongAuxiliaryEndings) {
      for (int delta : {-2, -1, 0, 1, 2}) {
        const size_t size = (tail.size()/kKana + delta)*kKana;
        if (action.size() < size + 3*kKana) continue;
        const auto typed = action.substr(action.size()-size);
        if (!typed.starts_with(tail.substr(0,2*kKana))) continue;
        if(tail.starts_with("して") && IsChatRequestEnding(tail.substr(2*kKana)) &&
           !RepeatedChatKana(typed.substr(2*kKana),tail.substr(2*kKana)))continue;
        const int closing_cost = FormalClosingEdit(typed,tail);
        const int ordinary_cost = EditCost(typed,tail,false);
        const bool ordinary = typed.ends_with(tail.substr(tail.size()-2*kKana)) &&
                              ordinary_cost <= 2 &&
                              IsReversibleLiveReadingEdit(typed,tail);
        const bool repeat_pair=delta==2&&DoubleRepeatedLongEnding(typed,tail);
        const bool repeat_closing=delta>=0&&RepeatedBeforeFormalClosing(typed,tail);
        const bool voiced_closing=MissingDakutenBeforeFormalClosing(typed,tail);
        const bool omission_closing=delta==-2&&OmissionBeforeFormalClosing(typed,tail);
        if(delta==-2&&!omission_closing)continue;
        if (!ordinary && closing_cost == kNoMatch && !repeat_pair && !repeat_closing && !voiced_closing && !omission_closing) continue;
        const int cost = ordinary ? ordinary_cost : repeat_pair||repeat_closing||voiced_closing||omission_closing ? 4 : closing_cost;
        const auto head = SplitEndingHead(action.substr(0,action.size()-size));
        const bool honorific = tail.starts_with("いただ") || tail.starts_with("くださ");
        if (honorific && (head.action.prefix != "ご" ||
                         !head.particle.empty())) continue;
        if (after_object && (!head.particle.empty() ||
                             (!head.action.prefix.empty() && !honorific))) continue;
        const auto* stem = lookup.Get(head.action.key);
        if (!stem || stem->surface.empty() || stem->cost>4200) continue;
        std::string prefix = std::string(head.action.prefix)
                                 .append(stem->surface).append(head.particle);
        if (after_object) {
          if (!native_top.starts_with(prefix)) continue;
          const auto inflection = native_top.substr(prefix.size());
          if (!inflection.empty() && !IsKana(inflection)) continue;
          if (honorific && !typed.starts_with(inflection)) continue;
        }
        // Potential でき… stays explicit-only: it can be a valid locative.
        const bool preview = !tail.starts_with("でき");
        // Require the native spelling to contain the lexical head AND two
        // unchanged opening kana of the actual ending. A longer compound
        // such as 確認書 must never qualify simply because it starts 確認.
        std::string witness = preview ? std::string(prefix).append(tail.substr(0,2*kKana))
                                      : std::string();
        repair.Offer(cost,std::string(prefix).append(surface),
                     preview, std::move(witness));
      }
    }
    if (repair.ambiguous || repair.surface.empty()) return std::nullopt;
    return Suggestion{Kind::kReading,std::move(repair.surface),after_object,
                      repair.ConfidentPreview(),std::move(repair.preview_prefix)};
  };
  if (auto direct = try_action(key,false)) return direct;
  if (!native_top.empty()) {
    const size_t marker = key.find("を");
    if (marker != View::npos && marker >= 2*kKana &&
        key.find("を",marker+kKana) == View::npos)
      return try_action(key.substr(marker+kKana),true);
  }
  return std::nullopt;
}

// If both the action noun and a fixed request ending are mistyped,
// offer an explicit candidate only. The original lexical reading must be
// unknown, exactly one repeated kana must be removable, and the dictionary
// must yield a single unambiguous verbal noun. In an object scope require
// the *raw* native kana witness (not a different native kanji lexical choice).
std::optional<Suggestion> RepairRepeatedActionAndClosing(View key,View native_top,
                                                        LookupBudget& lookup) {
  const bool after_object=!native_top.empty();
  View action=key;
  const auto object=key.find("を");
  if(after_object){
    if(object==View::npos||object<2*kKana||key.find("を",object+kKana)!=View::npos||
       !IsKana(native_top))return std::nullopt;
    action=key.substr(object+kKana);
  }else if(object!=View::npos)return std::nullopt;
  Choice result;
  auto examine=[&](const Pair& ending){
    const auto tail=ending.key;
    if(!tail.starts_with("して")&&!tail.starts_with("した")&&!tail.starts_with("しな")&&
       !tail.starts_with("する"))return;
    for(int delta:{-1,0,1}){
      const size_t bytes=(tail.size()/kKana+delta)*kKana;
      if(action.size()<bytes+3*kKana||action.size()>bytes+10*kKana)continue;
      const View typed=action.substr(action.size()-bytes);
      if(FormalClosingEdit(typed,tail)!=2)continue;
      const View head=action.substr(0,action.size()-bytes);
      if(head.starts_with("ご")||head.ends_with("を"))continue;
      if(after_object&&(!native_top.starts_with(head)||!typed.starts_with(native_top.substr(head.size()))))continue;
      const auto* original=lookup.Get(head);
      if(!original||original->known)continue;
      std::string best, best_reading;
      bool conflict=false, reading_conflict=false;
      for(size_t j=kKana;j<head.size();j+=kKana){
        if(head.substr(j,kKana)!=head.substr(j-kKana,kKana))continue;
        std::string repaired(head);repaired.erase(j,kKana);
        const auto* stem=lookup.Get(repaired);
        if(!stem||stem->surface.empty()||stem->cost>4200)continue;
        if(!best.empty()&&best!=stem->surface){conflict=true;break;}
        if(!best_reading.empty()&&best_reading!=repaired)reading_conflict=true;
        best=stem->surface;best_reading=repaired;
      }
      // A single dropped internal kana or Roman consonant has an existing
      // conservative whole-work-noun witness. Do not search an open edit
      // space or re-use a protected or ambiguous dictionary reading.
      if(!conflict&&best.empty()){
        const auto missing=RepairMissingWorkStem(head,lookup);
        if(missing.plausible&&!missing.surface.empty()){
          best=missing.surface;best_reading=missing.reading;
        }
      }
      if(!conflict&&!best.empty()){
        // Only the complete direct work request can get this reversible
        // preview. Both errors independently satisfy the established
        // live-reading proof, and the noun must come from the bounded
        // reviewed work-reading table, never an arbitrary lexical guess.
        bool known=false;
        for(View reading:kWorkStemReadings)if(reading==best_reading){known=true;break;}
        const bool preview=!after_object&&!reading_conflict&&known&&
          IsReversibleLiveReadingEdit(head,best_reading,true)&&
          IsReversibleLiveReadingEdit(typed,tail,false);
        result.Offer(4,best+std::string(ending.surface),preview);
      }
    }
  };
  for(const auto& e:kLongAuxiliaryEndings)examine(e);
  for(const auto& e:kEndings)examine(e);
  if(result.ambiguous||result.surface.empty())return std::nullopt;
  return Suggestion{Kind::kReading,std::move(result.surface),after_object,!after_object&&result.ConfidentPreview()};
}

std::optional<Suggestion> RepairObjectTail(View key, View native_top,
                                           LookupBudget& lookup) {
  const size_t marker = key.find("を");
  if (marker == View::npos || marker < 2 * kKana ||
      key.find("を", marker + kKana) != View::npos) {
    return std::nullopt;
  }
  const View action = key.substr(marker + kKana);
  std::string result;
  bool preview = false;
  for (const auto& [tail, surface] : kEndings) {
    if (!(tail.starts_with("して") || tail.starts_with("いたし") ||
          tail.starts_with("しま") || tail.starts_with("でき"))) {
      continue;
    }
    if (action.ends_with(tail)) return std::nullopt;
    if (tail.size() < 4 * kKana) continue;
    for (int delta : {0, -1, 1}) {
      const size_t bytes = static_cast<size_t>(
          static_cast<int>(tail.size() / kKana) + delta) * kKana;
      if (action.size() < bytes + 3 * kKana) continue;
      const View typed = action.substr(action.size() - bytes);
      if (!typed.starts_with(tail.substr(0, 2 * kKana)) ||
          !typed.ends_with(tail.substr(tail.size() - kKana)) ||
          EditCost(typed, tail, /*strong=*/false) > 2) {
        continue;
      }
      const auto* stem = lookup.Get(action.substr(0, action.size() - bytes));
      if (!stem || stem->surface.empty() || stem->cost > 4200 ||
          !native_top.starts_with(stem->surface)) {
        continue;
      }
      // A longer native kanji compound merely starting with this noun is
      // not evidence that Mozc recognized the same action.
      const View inflection = native_top.substr(stem->surface.size());
      if (!inflection.empty() && !IsKana(inflection)) continue;
      std::string candidate(stem->surface);
      candidate.append(surface);
      if (!result.empty() && candidate != result) return std::nullopt;
      // A locative で+聞きました is real Japanese (including after を).
      // It can sound like a duplicated auxiliary, so keep this branch's
      // でき… repairs selectable but never automatically overlaid.
      preview |= !tail.starts_with("でき") &&
                 IsReversibleLiveReadingEdit(typed, tail);
      result = std::move(candidate);
    }
  }
  if (result.empty()) return std::nullopt;
  return Suggestion{Kind::kReading, std::move(result),
                    /*after_object=*/true, preview};
}

// Lexical repair after an object is explicit-only and only when the actual
// first native unit still spells the mistaken stem in kana. The user chooses
// the candidate; the object and all preceding native units stay unchanged.
// Refuse a meaningful native kanji candidate, partial stem, second を,
// incomplete ending or conflicting deletion/ordinary correction.
std::optional<Suggestion> RepairObjectLexical(View key, View native_top,
                                              LookupBudget& lookup) {
  const size_t marker=key.find("を");
  if (marker==View::npos || marker<2*kKana ||
      key.find("を",marker+kKana)!=View::npos || native_top.empty() ||
      !IsKana(native_top))return std::nullopt;
  const View action=key.substr(marker+kKana);
  std::optional<Pair> exact;
  auto consider=[&](const Pair& ending) {
    if (!(ending.key.starts_with("して") || ending.key.starts_with("いたし") ||
          ending.key.starts_with("しま") || ending.key.starts_with("しませ") ||
          ending.key.starts_with("でき")))return;
    if (!action.ends_with(ending.key) ||
        action.size()<ending.key.size()+3*kKana)return;
    if (!exact || ending.key.size()>exact->key.size())exact=ending;
  };
  for(const auto& ending:kEndings)consider(ending);
  for(const auto& ending:kLongAuxiliaryEndings)consider(ending);
  if(!exact)return std::nullopt;
  const View typed=action.substr(0,action.size()-exact->key.size());
  if(!native_top.starts_with(typed) ||
     !exact->key.starts_with(native_top.substr(typed.size())))
    return std::nullopt;
  const auto missing=RepairMissingWorkStem(typed,lookup);
  auto ordinary=RepairStem(typed,true,lookup);
  if (missing.plausible && !ordinary.empty() && ordinary!=missing.surface)
    return std::nullopt;
  if(ordinary.empty())ordinary=missing.surface;
  if(ordinary.empty())return std::nullopt;
  return Suggestion{Kind::kReading,std::move(ordinary)+std::string(exact->surface),
                    /*after_object=*/true,/*reversible_live_preview=*/false};
}

// Complete business phrases are opt-in prediction candidates, never
// corrections or automatic live overlays. A mistyped unfinished prefix
// may contain one repeated or adjacent-transposed internal kana; two
// unchanged opening and closing kana and two *untyped* final kana remain.
constexpr Pair kWorkPredictionPhrases[]={
    {"おそれいりますが","恐れ入りますが"},
    {"おてすうをおかけいたしますが","お手数をおかけいたしますが"},
    {"おいそがしいところもうしわけありません","お忙しいところ申し訳ありません"},
    {"おてすうですがごかくにんください","お手数ですがご確認ください"},
    {"ごかくにんのほどよろしくおねがいします","ご確認のほどよろしくお願いします"},
    {"ごれんらくありがとうございます","ご連絡ありがとうございます"},
    {"ごへんしんありがとうございます","ご返信ありがとうございます"},
    {"ごたいおういただきありがとうございます","ご対応いただきありがとうございます"},
    {"ごきょうりょくありがとうございます","ご協力ありがとうございます"},
    {"ごかくにんありがとうございます","ご確認ありがとうございます"},
    {"いじょうよろしくおねがいします","以上、よろしくお願いします"},
    {"とりいそぎごれんらくいたします","取り急ぎご連絡いたします"},
    {"またあらためてごれんらくいたします","また改めてご連絡いたします"},
    {"かくにんごあらためてごれんらくいたします","確認後、改めてご連絡いたします"},
    {"ごふめいなてんがございましたらおしらせください","ご不明な点がございましたらお知らせください"},
    {"おまたせしてもうしわけありません","お待たせして申し訳ありません"},
    {"おいそがしいところありがとうございます","お忙しいところありがとうございます"},
    {"ひきつづきよろしくおねがいいたします","引き続きよろしくお願いいたします"},
    {"ぶじにとどきましたでしょうか","無事に届きましたでしょうか"},
    {"おりかえしごれんらくいたします","折り返しご連絡いたします"},
    {"ごぞんじでしたらおしえてください","ご存じでしたら教えてください"},
    {"おてすうをおかけしてもうしわけありません","お手数をおかけして申し訳ありません"},
    {"しばらくおまちいただけますでしょうか","しばらくお待ちいただけますでしょうか"},
    {"ごけんとうのほどよろしくおねがいします","ご検討のほどよろしくお願いします"},
};
// Unlike EditCost this cannot turn the supplied reading into a completed
// word: the target must have at least two further kana. Do not guess
// substitutions, omissions, changed polarity, endings or short prefixes.
bool MistypedCompletionPrefix(View typed,View full){
  if(typed.size()<6*kKana||typed.size()>96||full.starts_with(typed))return false;
  for(int extra:{0,1}){
    const size_t n=typed.size()-extra*kKana;
    if(n<5*kKana||full.size()<n+2*kKana)continue;
    const auto prefix=full.substr(0,n);
    if(!typed.starts_with(prefix.substr(0,2*kKana))||
       !typed.ends_with(prefix.substr(n-2*kKana)))continue;
    for(size_t pos=2*kKana;pos+2*kKana<n;pos+=kKana){
      if(extra&&typed.substr(0,pos+kKana)==prefix.substr(0,pos+kKana)&&
         typed.substr(pos+kKana,kKana)==prefix.substr(pos,kKana)&&
         typed.substr(pos+2*kKana)==prefix.substr(pos+kKana))return true;
      if(!extra&&pos+4*kKana<=n&&prefix.substr(pos,kKana)!=prefix.substr(pos+kKana,kKana)&&
         typed.substr(0,pos)==prefix.substr(0,pos)&&typed.substr(pos,kKana)==prefix.substr(pos+kKana,kKana)&&
         typed.substr(pos+kKana,kKana)==prefix.substr(pos,kKana)&&typed.substr(pos+2*kKana)==prefix.substr(pos+2*kKana))return true;
    }
  }
  return false;
}
struct ProductiveWorkPrediction {
  bool witnessed=false,conflict=false;
  std::optional<std::string> value;
  std::string native_head,typed_tail;
  size_t chain_steps=0;
};
ProductiveWorkPrediction ExactSingleWorkPrediction(View key,LookupBudget& lookup){
  // Exact, sufficiently specific unfinished action grammar is a prediction,
  // not a reading repair. Search all endings for each possible stem split;
  // do not decide between possible tense, negation, politeness or next
  // actions. An already complete reading or a second matching full ending
  // vetoes a completion, even if one continuation would be shorter.
  ProductiveWorkPrediction result;
  auto exact_action=[&](View action,View honorific){
    for(size_t head=3*kKana;head<=9*kKana&&action.size()>=head+6*kKana;head+=kKana){
      const View typed=action.substr(head);
      std::optional<Pair> continuation;
      bool complete=false,conflict=false;
      auto consider=[&](const Pair& p){
        const bool short_honorific=p.key.starts_with("いただ")||p.key.starts_with("くださ");
        if(short_honorific!=!honorific.empty()||!p.key.starts_with(typed))return;
        if(p.key==typed){complete=true;return;}
        if(continuation&&(continuation->key!=p.key||continuation->surface!=p.surface))conflict=true;
        else continuation=p;
      };
      for(const auto& p:kEndings)consider(p);
      for(const auto& p:kLongAuxiliaryEndings)consider(p);
      if(!complete&&!continuation)continue;
      // Consult the system dictionary only after an exact grammar prefix.
      const auto* stem=lookup.Get(action.substr(0,head));
      if(!stem||!stem->known)continue;
      result.witnessed=true;
      if(complete||conflict||!continuation||stem->surface.empty()||stem->cost>4200||
         continuation->key.size()<typed.size()+2*kKana||
         continuation->key.size()>typed.size()+8*kKana){
        result.conflict=true;continue;
      }
      std::string native_head(honorific);native_head+=stem->surface;
      std::string value=native_head+std::string(continuation->surface);
      if(result.value&&(*result.value!=value||result.native_head!=native_head||result.typed_tail!=typed))
        result.conflict=true;
      else{
        result.value=std::move(value);result.native_head=std::move(native_head);
        result.typed_tail=std::string(typed);
      }
    }
  };
  exact_action(key,{});
  if(key.starts_with("ご")&&key.size()>=10*kKana)
    exact_action(key.substr(kKana),"ご");
  return result;
}
// These are spelling alternatives of the same already typed connector,
// not newly generated lexical content. A native surface is accepted only
// if it is the exact kana spelling or this reviewed kanji spelling.
constexpr Pair kProcedureConnectors[]={
  {"してから","してから"},{"したうえで","した上で"},{"しながら","しながら"},
  {"したあとで","した後で"},{"するまえに","する前に"},
  // Typed conditional, causal and purpose clauses are preserved exactly.
  // They authorize no new action or change of tense/polarity.
  {"したら","したら"},{"すれば","すれば"},{"しても","しても"},
  {"したので","したので"},{"するなら","するなら"},{"するために","する為に"},
  {"したとき","した時"},{"したときは","した時は"},
  {"したばあい","した場合"},{"したばあいは","した場合は"},
  {"するばあい","する場合"},{"するばあいは","する場合は"},
};
bool ProcedureConnector(View reading,View native){
  for(const auto& p:kProcedureConnectors)
    if(p.key==reading)return native==p.key||native==p.surface;
  return false;
}
// Up to four dictionary-proven action heads joined by already typed
// procedural connectives. Preserve every connector exactly; only the
// final unfinished grammar may be completed. Each step must have a
// unique exact split, within the existing 48-kana/16-lookup budget.
ProductiveWorkPrediction ExactProductiveWorkPrediction(View key,LookupBudget& lookup,View native={}){
  auto single=ExactSingleWorkPrediction(key,lookup);
  if(single.witnessed)return single;  // Existing complete/ambiguous veto.
  ProductiveWorkPrediction result;
  if(key.size()>144||!IsKana(key))return result;
  View remaining=key;
  std::string prefix;size_t native_offset=0;
  for(size_t step=0;step<3;++step){
    std::optional<Pair> split;
    for(View first:kWorkStemReadings){
      if(!remaining.starts_with(first)||remaining.size()<=first.size())continue;
      for(const auto& pair:kProcedureConnectors){
        const auto connector=pair.key;
        if(!remaining.substr(first.size()).starts_with(connector))continue;
        const auto tail=remaining.substr(first.size()+connector.size());
        // An exact reviewed next action must already be present; do not
        // consume the dictionary budget attempting arbitrary noun splits.
        if(!std::any_of(std::begin(kWorkStemReadings),std::end(kWorkStemReadings),
             [&](View word){return tail.starts_with(word)&&tail.size()>=word.size()+6*kKana;}))
          continue;
        if(split){result.witnessed=true;result.conflict=true;return result;}
        split=Pair{first,connector};
      }
    }
    if(!split)return result;
    result.witnessed=true;
    const auto* head=lookup.Get(split->key);
    if(!head||!head->known||head->surface.empty()||head->cost>4200){
      result.conflict=true;return result;
    }
    prefix+=head->surface;
    auto surface=split->surface;
    if(!native.empty()){
      if(native_offset>native.size()||!native.substr(native_offset).starts_with(head->surface)){
        result.conflict=true;return result;
      }
      native_offset+=head->surface.size();
      if(!native.substr(native_offset).starts_with(surface)){
        const auto it=std::find_if(std::begin(kProcedureConnectors),std::end(kProcedureConnectors),
            [&](const Pair& p){return p.key==split->surface;});
        if(it==std::end(kProcedureConnectors)||!native.substr(native_offset).starts_with(it->surface)){
          result.conflict=true;return result;
        }
        surface=it->surface;
      }
      native_offset+=surface.size();
    }
    prefix+=surface;
    remaining.remove_prefix(split->key.size()+split->surface.size());
    auto tail=ExactSingleWorkPrediction(remaining,lookup);
    if(!tail.witnessed)continue;
    if(tail.conflict||!tail.value){
      result.conflict=true;return result;
    }
    result.native_head=prefix+tail.native_head;
    result.chain_steps=step+2;
    result.typed_tail=std::move(tail.typed_tail);
    result.value=prefix+*tail.value;
    if(result.value->size()>192)result.conflict=true;
    return result;
  }
  // More connectors or a non-unique/non-complete terminal fragment are
  // not predictions. Never drop any already typed step.
  result.conflict=result.witnessed;
  return result;
}
std::optional<Suggestion> CompleteWorkPrefix(View key,LookupBudget& lookup){
  if(key.size()<4*kKana||key.size()>144)return std::nullopt;
  // Prefer a unique, exact prefix of a newly supported standard phrase.
  // Protect exact/partial native input from the older fixed family too.
  std::optional<std::string> exact;
  bool exact_ambiguous=false,valid_complete=false;
  auto exact_phrase=[&](const Pair& p,bool allow){
    if(key==p.key)valid_complete=true;
    if(!allow||key.size()+kKana>p.key.size()||!p.key.starts_with(key))return;
    if(exact&&*exact!=p.surface)exact_ambiguous=true;
    else exact=std::string(p.surface);
  };
  for(const auto& p:kExpressions)exact_phrase(p,false);
  for(const auto& p:kWorkPredictionPhrases)exact_phrase(p,true);
  if(valid_complete||exact_ambiguous)return std::nullopt;
  if(exact)return Suggestion{Kind::kCompletion,std::move(*exact)};
  bool protected_prefix=false,ambiguous=false;
  std::optional<std::string> answer;
  auto offer=[&](std::string value){
    if(answer&&*answer!=value)ambiguous=true;
    else answer=std::move(value);
  };
  auto fixed=[&](const Pair& p){
    if(p.key.starts_with(key))protected_prefix=true;
    else if(MistypedCompletionPrefix(key,p.key))offer(std::string(p.surface));
  };
  for(const auto& p:kExpressions)fixed(p);
  for(const auto& p:kWorkPredictionPhrases)fixed(p);
  if(protected_prefix||ambiguous)return std::nullopt;
  auto productive=ExactProductiveWorkPrediction(key,lookup);
  if(productive.witnessed){
    if(productive.conflict||!productive.value||(answer&&*answer!=*productive.value))return std::nullopt;
    return Suggestion{Kind::kCompletion,std::move(*productive.value)};
  }
  // A productive request/plan uses an unchanged dictionary-validated
  // work noun. Only the *unfinished* grammar tail can be corrected.
  // Keep all exact prefix alternatives protected and never choose between
  // two possible completions (e.g. ますか vs ませんか).
  for(size_t head_size=3*kKana;head_size<=9*kKana&&key.size()>=head_size+6*kKana;head_size+=kKana){
    const View typed=key.substr(head_size);
    const auto opening=typed.substr(0,2*kKana);
    if(opening!="して"&&opening!="する"&&opening!="した"&&opening!="しな"&&opening!="いた"&&opening!="させ")continue;
    bool exact_tail=false,tail_conflict=false;
    View tail_result;
    auto examine=[&](const Pair& p){
      if(!p.key.starts_with(opening))return;
      if(p.key.starts_with(typed)){exact_tail=true;return;}
      if(!MistypedCompletionPrefix(typed,p.key))return;
      if(!tail_result.empty()&&tail_result!=p.surface)tail_conflict=true;
      else tail_result=p.surface;
    };
    for(const auto& p:kEndings)examine(p);
    for(const auto& p:kLongAuxiliaryEndings)examine(p);
    // Consult the actual dictionary only after a complete grammar match;
    // arbitrary prefix probing cannot consume the input-thread budget.
    if(!exact_tail&&tail_result.empty())continue;
    const auto* stem=lookup.Get(key.substr(0,head_size));
    if(!stem||!stem->known)continue;
    if(exact_tail){protected_prefix=true;continue;}
    if(stem->surface.empty()||stem->cost>4200)continue;
    if(tail_conflict){ambiguous=true;continue;}
    offer(std::string(stem->surface)+std::string(tail_result));
  }
  if(protected_prefix||ambiguous||!answer)return std::nullopt;
  return Suggestion{Kind::kCompletion,std::move(*answer)};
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

namespace {
bool ValidPersonalSurface(View value) {
  if (value.empty()) return true;
  if (value.size() % kKana || value.size() > 48 * kKana) return false;
  for (size_t i = 0; i < value.size(); i += kKana) {
    const auto a = static_cast<unsigned char>(value[i]);
    const auto b = static_cast<unsigned char>(value[i + 1]);
    const auto c = static_cast<unsigned char>(value[i + 2]);
    if (a < 0xe0 || a > 0xef || (b & 0xc0) != 0x80 || (c & 0xc0) != 0x80)
      return false;
    const uint32_t cp = ((a & 15) << 12) | ((b & 63) << 6) | (c & 63);
    if (!((cp >= 0x3041 && cp <= 0x3096) ||
          (cp >= 0x30a1 && cp <= 0x30fa) ||
          (cp >= 0x3400 && cp <= 0x4dbf) ||
          (cp >= 0x4e00 && cp <= 0x9fff))) return false;
  }
  return true;
}
}  // namespace

bool ValidPersonalReadingRule(PersonalReadingRule rule) {
  return IsKana(rule.typed) && IsKana(rule.corrected) &&
         rule.typed.size() >= 3 * kKana &&
         rule.corrected.size() >= 3 * kKana &&
         rule.typed != rule.corrected &&
         !rule.corrected.starts_with(rule.typed) &&
         !(rule.allow_suffix && rule.allow_segments) &&
         ValidPersonalSurface(rule.surface);
}

std::optional<Suggestion> PersonalReading(
    std::string_view typed, std::span<const PersonalReadingRule> rules) {
  if (rules.empty() || rules.size() > 300 || !IsKana(typed)) {
    return std::nullopt;
  }
  const PersonalReadingRule* match = nullptr;
  for (const auto& rule : rules) {
    if (rule.typed != typed) continue;
    if (match || !ValidPersonalReadingRule(rule)) return std::nullopt;
    match = &rule;
  }
  if (!match) return std::nullopt;
  const auto target = match->corrected;
  // The user explicitly chose this exact correction; strong live preview is
  // limited to a single substitution, insertion, deletion or adjacent swap.
  size_t at = 0;
  while (at < std::min(typed.size(), target.size()) &&
         typed.substr(at, kKana) == target.substr(at, kKana)) at += kKana;
  bool one_edit = false;
  if (typed.size() == target.size()) {
    one_edit = typed.substr(at + kKana) == target.substr(at + kKana);
    if (!one_edit && at + 2 * kKana <= typed.size()) {
      one_edit = typed.substr(at, kKana) == target.substr(at + kKana, kKana) &&
                 typed.substr(at + kKana, kKana) == target.substr(at, kKana) &&
                 typed.substr(at + 2 * kKana) == target.substr(at + 2 * kKana);
    }
  } else if (typed.size() + kKana == target.size()) {
    one_edit = typed.substr(at) == target.substr(at + kKana);
  } else if (typed.size() == target.size() + kKana) {
    one_edit = typed.substr(at + kKana) == target.substr(at);
  }
  const auto surface = match->surface.empty() ? target : match->surface;
  return Suggestion{Kind::kReading, std::string(surface), false,
                    one_edit && target.size() >= 4 * kKana};
}

std::optional<PersonalSuffixMatch> PersonalReadingSuffix(
    View reading, std::span<const size_t> offsets,
    std::span<const PersonalReadingRule> rules) {
  if (!IsKana(reading) || offsets.size() < 2 || offsets.size() > 8 ||
      offsets.front() != 0 || rules.empty() || rules.size() > 300) {
    return std::nullopt;
  }
  size_t previous = 0;
  for (size_t offset : offsets.subspan(1)) {
    if (offset <= previous || offset >= reading.size() || offset % kKana) {
      return std::nullopt;
    }
    previous = offset;
  }
  for (size_t offset : offsets.subspan(1)) {
    const View suffix = reading.substr(offset);
    const auto match = std::find_if(rules.begin(), rules.end(),
        [&](const PersonalReadingRule& r) {
          return r.allow_suffix && r.typed == suffix;
        });
    if (match == rules.end()) continue;
    auto suggestion = PersonalReading(suffix, rules);
    if (!suggestion) return std::nullopt;
    return PersonalSuffixMatch{offset, std::move(*suggestion)};
  }
  return std::nullopt;
}

std::optional<PersonalSuffixMatch> PersonalReadingSegments(
    View reading, std::span<const NativeReadingSegment> segments,
    std::span<const PersonalReadingRule> rules) {
  if (!IsKana(reading) || segments.empty() || segments.size()>8 ||
      rules.empty() || rules.size()>300) return std::nullopt;
  // Avoid scanning ordinary typing where no explicit segment-scope rule
  // exists. Preserve original native values, not reconstructed readings.
  if (std::none_of(rules.begin(),rules.end(),
                   [](const auto& r){return r.allow_segments;})) {
    return std::nullopt;
  }
  std::array<size_t,9> offsets{};
  for (size_t i=0;i<segments.size();++i) {
    const auto& unit=segments[i];
    if (!IsKana(unit.reading) || unit.surface.empty() ||
        !ValidPersonalSurface(unit.surface) ||
        offsets[i]+unit.reading.size()>reading.size() ||
        reading.substr(offsets[i],unit.reading.size())!=unit.reading) {
      return std::nullopt;
    }
    offsets[i+1]=offsets[i]+unit.reading.size();
  }
  if (offsets[segments.size()]!=reading.size())return std::nullopt;

  size_t first=segments.size();
  bool safe_preview=true;
  bool segment_seen=false;
  std::string output;
  for(size_t i=0;i<segments.size();) {
    bool found=false;
    for(size_t end=segments.size();end>i;--end) {
      const View key=reading.substr(offsets[i],offsets[end]-offsets[i]);
      // One longest complete native unit span; no raw-document matching.
      const auto selected=std::find_if(rules.begin(),rules.end(),
          [&](const PersonalReadingRule& r){
            return r.typed==key &&
                   (r.allow_segments||(r.allow_suffix&&end==segments.size()));
          });
      if(selected==rules.end())continue;
      auto repaired=PersonalReading(key,rules);
      if(!repaired)return std::nullopt;
      if(first==segments.size())first=i;
      segment_seen=segment_seen||selected->allow_segments;
      safe_preview=safe_preview&&repaired->reversible_live_preview;
      output.append(repaired->value);
      i=end;found=true;break;
    }
    if(!found) {
      if(first!=segments.size())output.append(segments[i].surface);
      ++i;
    }
    // Same preview/candidate surface budget as the native path. An explicit
    // rule list cannot cause an unbounded multi-unit candidate.
    if(output.size()>192)return std::nullopt;
  }
  // No matching opt-in native-unit rule: leave all existing suffix-only
  // behavior to PersonalReadingSuffix; never change ordinary predictions.
  if(!segment_seen || first==segments.size())return std::nullopt;
  std::string original;
  for(size_t i=first;i<segments.size();++i)original.append(segments[i].surface);
  if(output==original)return std::nullopt;
  return PersonalSuffixMatch{offsets[first],Suggestion{Kind::kReading,
      std::move(output),false,safe_preview}};
}

bool IsReversibleLiveReadingEdit(View typed, View target,
                                 bool known_expression) {
  if (!IsKana(typed) || !IsKana(target) || target.size() < 4 * kKana ||
      typed == target || target.starts_with(typed)) {
    return false;
  }
  // These are exact misspellings of fixed, complete forms. The explicit
  // candidate already exists; this only qualifies its reversible preview.
  // Unlike generic edits, these may affect the penultimate kana, so do not
  // generalize to other endings or to shortened prefixes such as してくださ.
  if (target == "してください" &&
      (typed == "してくたさい" || typed == "してくだい" ||
       typed == "してくさだい")) {
    return true;
  }
  if (known_expression && target == "おせわになっております" &&
      typed == "おせわになっておりす") {
    return true;
  }
  size_t at = 0;
  while (at < std::min(typed.size(), target.size()) &&
         typed.substr(at, kKana) == target.substr(at, kKana)) {
    at += kKana;
  }
  // A repeated し in a complete polite ending can leave only the final
  // す unchanged. Accept just that duplication for preview, not arbitrary
  // penultimate edits, and require the caller's vetted dictionary stem.
  if (!known_expression && target.ends_with("します") &&
      typed.ends_with("しましす") &&
      typed.size() == target.size() + kKana &&
      at == target.size() - kKana &&
      typed.substr(at + kKana) == target.substr(at)) {
    return true;
  }
  // Preserve at least two unchanged final kana. The independent dictionary
  // proof for a dynamic ending must also keep its first two kana unchanged.
  if (at < (known_expression ? 1 : 2) * kKana) return false;
  if (typed.size() + kKana == target.size()) {
    return target.size() >= at + 3 * kKana &&
           typed.substr(at) == target.substr(at + kKana);
  }
  if (typed.size() == target.size() + kKana) {
    // The preserved copy at at-kKana can count as an unchanged kana
    // before the last one. Appended repetition (changing the final kana
    // or marking a partial composition) still does not qualify.
    return target.size() >= at + kKana &&
           typed.substr(at, kKana) == typed.substr(at - kKana, kKana) &&
           typed.substr(at + kKana) == target.substr(at);
  }
  if (typed.size() != target.size()) return false;
  if (target.size() >= at + 4 * kKana &&
      typed.substr(at, kKana) == target.substr(at + kKana, kKana) &&
      typed.substr(at + kKana, kKana) == target.substr(at, kKana) &&
      typed.substr(at + 2 * kKana) == target.substr(at + 2 * kKana)) {
    return true;
  }
  // Only a known full conventional expression may treat a bare vowel as a
  // dropped consonant. An arbitrary substitution or voiced variant is not
  // enough to silently change a lexical choice in a document.
  return known_expression && target.size() >= at + 4 * kKana &&
         EditCost(typed, target, /*strong=*/false) == 3;
}

bool PoliteContext(View previous) {
  if (previous.size() > 128) return false;
  if (previous.ends_with("。")) previous.remove_suffix(kKana);
  return previous.ends_with("ます") || previous.ends_with("です") ||
         previous.ends_with("ました") || previous.ends_with("ください");
}

std::optional<std::string_view> RepairRepeatedPotentialAuxiliary(View typed) {
  constexpr View endings[] = {"できます", "できました", "できません",
                              "できませんでした"};
  for (const View ending : endings) {
    if (typed.size() != ending.size() + kKana ||
        !typed.starts_with(ending.substr(0, kKana)) ||
        !typed.ends_with(ending.substr(ending.size() - kKana))) {
      continue;
    }
    // Only a repetition, never an arbitrary deletion/transposition, and do
    // not change the final kana (which can encode tense or negation).
    for (size_t i = kKana; i < ending.size(); i += kKana) {
      if (typed.substr(i - kKana, kKana) == typed.substr(i, kKana) &&
          typed.substr(0, i) == ending.substr(0, i) &&
          typed.substr(i + kKana) == ending.substr(i)) {
        return ending;
      }
    }
  }
  return std::nullopt;
}

std::optional<std::string> PreserveNativeGrammarSurfaces(
    View typed,View proposed,std::span<const NativeReadingSegment> segments) {
  if(!IsKana(typed)||segments.empty()||segments.size()>8||proposed.empty()||
      proposed.size()>192)return std::nullopt;
  struct Kept {size_t start;View key,surface;};
  std::vector<Kept> kept;
  size_t offset=0;
  for(const auto& unit:segments){
    if(!IsKana(unit.reading)||unit.surface.empty()||
       typed.substr(offset,unit.reading.size())!=unit.reading)return std::nullopt;
    if(unit.surface!=unit.reading){
      // A native hiragana surface differing from its reading is not an
      // unchanged lexical witness; it might be an intentional conversion.
      if(IsKana(unit.surface))return std::nullopt;
      kept.push_back({offset,unit.reading,unit.surface});
    }
    offset+=unit.reading.size();
  }
  if(offset!=typed.size()||kept.empty())return std::nullopt;
  // Existing te-form rules sometimes return a conventional mixed surface.
  // Recover its reading only from exact, unique native surface witnesses.
  // Never guess a reading for a kanji that was not present in native text.
  std::string corrected(proposed);
  if(!IsKana(corrected)){
    for(const auto& unit:kept){
      const size_t at=corrected.find(unit.surface);
      if(at==std::string::npos)continue;
      if(corrected.find(unit.surface,at+unit.surface.size())!=std::string::npos)
        return std::nullopt;
      corrected.replace(at,unit.surface.size(),unit.key);
    }
    if(!IsKana(corrected))return std::nullopt;
  }
  if(corrected==typed)return std::nullopt;
  size_t prefix=0,suffix=0;
  while(prefix<std::min(typed.size(),corrected.size())&&
        typed.substr(prefix,kKana)==View(corrected).substr(prefix,kKana))prefix+=kKana;
  while(suffix+kKana<=typed.size()-prefix&&suffix+kKana<=corrected.size()-prefix&&
        typed.substr(typed.size()-suffix-kKana,kKana)==
            View(corrected).substr(corrected.size()-suffix-kKana,kKana))suffix+=kKana;
  const size_t old_end=typed.size()-suffix;
  struct Replacement {size_t start;View key,surface;};
  std::vector<Replacement> replacements;
  for(const auto& unit:kept){
    const size_t end=unit.start+unit.key.size();
    size_t new_at=unit.start;
    if(end<=prefix){
      // Entire unit precedes the real edit.
    }else if(unit.start>=old_end){
      new_at=corrected.size()-(typed.size()-unit.start);
    }else return std::nullopt;
    if(View(corrected).substr(new_at,unit.key.size())!=unit.key)return std::nullopt;
    replacements.push_back({new_at,unit.key,unit.surface});
  }
  // Reverse order keeps previously verified offsets stable.
  for(auto it=replacements.rbegin();it!=replacements.rend();++it)
    corrected.replace(it->start,it->key.size(),it->surface);
  if(corrected.size()>192)return std::nullopt;
  return corrected;
}

bool NativeTeFormBoundary(const NativeTeUnit& current,
                          const NativeTeUnit* before) {
  constexpr View te="て", de="で";
  if (!IsKana(current.key) || current.value.empty())return false;
  if (current.key==te||current.key==de) {
    if (!before || current.value!=current.key ||
        !IsKana(before->key) || before->value.empty() ||
        !before->verb_right) return false;
    return current.key==te ?
        current.te_left&&current.te_right :
        current.connective_left&&current.connective_right;
  }
  if(current.key.size()<=te.size()||!current.verb_left)return false;
  if(current.key.ends_with(te)&&current.value.ends_with(te)&&current.te_right)
    return true;
  return current.key.ends_with(de)&&current.value.ends_with(de)&&
      current.connective_right&&!current.content_key.empty()&&
      !current.content_value.empty()&&
      current.key==std::string(current.content_key).append(de)&&
      current.value==std::string(current.content_value).append(de);
}

namespace {
// The actual native grammatical witness is checked by each caller. Only a
// single *missing* dakuten inside a known auxiliary fragment, with unchanged
// first and final two kana, can qualify. A bare lexical substitution or a
// different voiced ending (tense, negation, intent) is never inferred.
bool FixedAuxiliaryDakutenEdit(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||typed.size()!=target.size()||
     target.size()<5*kKana||typed==target||
     !typed.starts_with(target.substr(0,2*kKana))||
     !typed.ends_with(target.substr(target.size()-2*kKana)))return false;
  size_t at=0;
  while(at<target.size()&&typed.substr(at,kKana)==target.substr(at,kKana))at+=kKana;
  if(at<2*kKana||at+3*kKana>target.size()||typed.substr(at+kKana)!=target.substr(at+kKana))return false;
  const View from=typed.substr(at,kKana),to=target.substr(at,kKana);
  constexpr std::pair<View,View> missing[]={{"か","が"},{"き","ぎ"},{"く","ぐ"},{"け","げ"},{"こ","ご"},
    {"さ","ざ"},{"し","じ"},{"す","ず"},{"せ","ぜ"},{"そ","ぞ"},
    {"た","だ"},{"ち","ぢ"},{"つ","づ"},{"て","で"},{"と","ど"},
    {"は","ば"},{"ひ","び"},{"ふ","ぶ"},{"へ","べ"},{"ほ","ぼ"}};
  if(std::find(std::begin(missing),std::end(missing),std::pair{from,to})==std::end(missing))return false;
  // Only the voiced kana at a fixed offset of each grammatical expression.
  // E.g. いただけますか, くたさい in a longer request, ますてしょうか.
  constexpr std::pair<View,size_t> fragments[]={
    {"いただ",2},{"くださ",1},{"ござい",0},{"ござい",1},
    {"でしょう",0},{"のでは",1},{"のです",1},
    {"ですが",0},{"ですが",2},{"ですけれど",0},{"ですけれど",4},
    {"ですから",0},{"ですので",0},{"ですので",3},
    {"のですが",1},{"のですが",3},{"ばかり",0},{"ばかりなのですが",0},
  };
  for(const auto& [fragment,idx]:fragments){
    if(at<idx*kKana)continue;
    const size_t start=at-idx*kKana;
    if(target.substr(start,fragment.size())==fragment)return true;
  }
  return false;
}
// A physical adjacent swap near the start of a long, fixed grammatical
// clause used to miss the ordinary two-kana start anchor. Admit only
// explicitly vetted grammatical openings with an otherwise identical tail
// of at least seven kana, never arbitrary lexical edits or final tense edits.
// The caller has already proved the independent native predicate and
// exact current grammar witness; ambiguity and complete prefixes still win.
bool FixedAuxiliaryEarlySwap(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||typed.size()!=target.size()||
     target.size()<9*kKana||typed==target)return false;
  constexpr View openings[]={"かどうかを","ことを","ことが","ことに",
    "わけでは","とはかぎり","とはいいきれ","とはいえ",
    "とだんてい","とはんだん","とすいそく","とかんがえ",
    "いただけ","いただき","くださいますよう","ようにして"};
  bool licensed=false;
  for(View opening:openings)if(target.starts_with(opening)){licensed=true;break;}
  if(!licensed)return false;
  for(size_t at:{size_t{0},kKana}){
    if(target.size()<at+9*kKana||target.substr(at,kKana)==target.substr(at+kKana,kKana))continue;
    if(typed.substr(0,at)==target.substr(0,at)&&
       typed.substr(at,kKana)==target.substr(at+kKana,kKana)&&
       typed.substr(at+kKana,kKana)==target.substr(at,kKana)&&
       typed.substr(at+2*kKana)==target.substr(at+2*kKana))return true;
  }
  return false;
}

// An IME/input retry can duplicate an entire particle phrase, not only
// an adjacent kana. Correct one exact repeated fixed grammar opening (optionally
// after an unchanged negative marker) only when the rest is a long, identical
// complete ending. Never drop arbitrary repeated words or infer polarity.
bool FixedAuxiliaryRepeatedOpening(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||typed.size()<=target.size()||
     typed.size()-target.size()<2*kKana||typed.size()-target.size()>8*kKana)
    return false;
  constexpr View fragments[]={"かどうかを","ことを","ことが","ことに",
    "ように","わけでは","とは","とだんてい",
    "いただけ","いただき","くださいますよう","ことは"};
  for(View prefix:{View(""),View("ない"),View("なかった")}){
    if(!target.starts_with(prefix)||!typed.starts_with(prefix))continue;
    const size_t at=prefix.size();
    for(View fragment:fragments){
      if(typed.size()-target.size()!=fragment.size()||
         target.size()<at+fragment.size()+5*kKana||
         !target.substr(at).starts_with(fragment))continue;
      // Prefix, two identical copies and every other kana must match.
      if(typed.substr(at,fragment.size())==fragment&&
         typed.substr(at+fragment.size())==target.substr(at))return true;
    }
  }
  return false;
}

// A missing doubled consonant can remove a small っ, or leave a full
// つ. Only a vetted fixed grammatical fragment with unchanged initial
// two kana and final one qualifies. Preserve tense/negative suffix;
// incomplete prefixes and alternate native kanji are rejected by callers.
// Short forms are explicit-choice only, never a live rewrite.
bool FixedAuxiliarySokuonEdit(View typed,View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<4*kKana||
      (typed.size()!=target.size()&&typed.size()+kKana!=target.size())||
      typed==target||!typed.starts_with(target.substr(0,2*kKana))||
      !typed.ends_with(target.substr(target.size()-kKana)))return false;
  constexpr std::pair<View,size_t> parts[]={
    {"なかった",2},{"たかった",2},{"よかった",2},{"かったら",1},
    {"かったです",1},{"おもって",2},{"おもった",2},{"なって",1},{"なった",1},
    {"しまって",2},{"しまった",2},{"あった",1},{"いった",1},
    {"おっしゃ",1},{"いらっしゃ",2},{"まって",1},{"まった",1},
  };
  for(const auto& [part,index]:parts){
    size_t search=0;
    while(true){
      const size_t found=target.find(part,search);
      if(found==View::npos)break;
      const size_t pos=found+index*kKana;
      search=found+kKana;
      if(pos<2*kKana||pos+kKana>=target.size()||target.substr(pos,kKana)!="っ")continue;
      if(typed.size()+kKana==target.size()&&typed.substr(0,pos)==target.substr(0,pos)&&
         typed.substr(pos)==target.substr(pos+kKana))return true;
      if(typed.size()==target.size()&&typed.substr(pos,kKana)=="つ"&&
         typed.substr(0,pos)==target.substr(0,pos)&&typed.substr(pos+kKana)==target.substr(pos+kKana))return true;
    }
  }
  return false;
}

// A second, independently repeated internal kana may coexist with a
// missing dakuten in the same proven grammatical tail. Not general edit
// distance: both original end anchors, one exact repeated kana, and a single
// fixed-fragment missing dakuten must be witnessed. Never qualify live
// preview solely from two edits; the user must choose the alternative.
bool FixedAuxiliaryCompoundEdit(View typed, View target) {
  if(!IsKana(typed)||!IsKana(target)||target.size()<7*kKana||
      typed.size()!=target.size()+kKana||
      !typed.starts_with(target.substr(0,2*kKana))||
      !typed.ends_with(target.substr(target.size()-2*kKana)))return false;
  for(size_t at=2*kKana;at+4*kKana<=typed.size();at+=kKana){
    if(typed.substr(at,kKana)!=typed.substr(at+kKana,kKana))continue;
    const std::string collapsed=std::string(typed.substr(0,at+kKana)).append(
        typed.substr(at+2*kKana));
    if(!FixedAuxiliaryDakutenEdit(collapsed,target))continue;
    size_t missing=0;
    while(missing<target.size()&&View(collapsed).substr(missing,kKana)==target.substr(missing,kKana))
      missing+=kKana;
    // Do not infer two independent errors from the same or adjacent kana.
    if(missing+kKana<at||at+kKana<missing)return true;
  }
  return false;
}
}  // namespace

std::optional<std::string> RepairTeFormAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  if (reversible_preview) *reversible_preview=false;
  if (!IsKana(typed) || typed != native_tail || typed.size() < 3*kKana)
    return std::nullopt;
  constexpr Pair endings[] = {
      REKEY_PERCEPTION_SET(REKEY_PERCEPTION_TE,"いる","いる")
      REKEY_PERCEPTION_SET(REKEY_PERCEPTION_TE,"いた","いた")
      REKEY_PERCEPTION_SET(REKEY_PERCEPTION_TE,"いない","いない")
      REKEY_PERCEPTION_SET(REKEY_PERCEPTION_TE,"いなかった","いなかった")

      {"ください","ください"},{"くださいませ","くださいませ"},
      {"いただけますか","いただけますか"},
      {"いただけませんか","いただけませんか"},
      {"いただけますでしょうか","いただけますでしょうか"},
      {"いただけないでしょうか","いただけないでしょうか"},
      {"いただければさいわいです","いただければ幸いです"},
      {"いただけるとたすかります","いただけると助かります"},
      {"いただきました","いただきました"},
      {"いただきありがとうございます","いただきありがとうございます"},
      {"くださりありがとうございます","くださりありがとうございます"},
      {"くださいますようおねがいいたします","くださいますようお願いいたします"},
      {"もらえますか","もらえますか"},
      {"もらえませんか","もらえませんか"},
      {"もらえるとたすかります","もらえると助かります"},
      {"もらっていいですか","もらっていいですか"},
      {"おいてください","おいてください"},
      {"おいていただけますか","おいていただけますか"},
      {"おいていただけませんか","おいていただけませんか"},
      {"おきました","おきました"},
      {"いませんでした","いませんでした"},
      {"いました","いました"},
      {"います","います"},{"いません","いません"},
      {"おります","おります"},{"おりません","おりません"},
      {"おりました","おりました"},{"おりませんでした","おりませんでした"},
      {"まいります","まいります"},{"まいりました","まいりました"},
      {"しまいました","しまいました"},{"しまいます","しまいます"},
      {"みてください","みてください"},
      {"みていただけますか","みていただけますか"},
      {"みていただけませんか","みていただけませんか"},
      {"みていただけますでしょうか","みていただけますでしょうか"},
      {"みていただけないでしょうか","みていただけないでしょうか"},
      {"おいていただけますでしょうか","おいていただけますでしょうか"},
      {"おいていただけないでしょうか","おいていただけないでしょうか"},
      // Productive native te/de receipt, preparation, progress and permission.
      {"いただいております","いただいております"},
      {"いただいていました","いただいていました"},
      {"いただいていません","いただいていません"},
      {"いただいてもよろしいでしょうか","いただいてもよろしいでしょうか"},
      {"いただきたいです","いただきたいです"},
      {"いただけるとありがたいです","いただけるとありがたいです"},
      {"おくひつようがあります","おくひつようがあります"},
      {"おくひつようはありません","おくひつようはありません"},
      {"おくことができます","おくことができます"},
      {"おくことができません","おくことができません"},
      {"いくよていです","いくよていです"},
      {"いきたいとおもいます","いきたいとおもいます"},
      {"いるところです","いるところです"},
      {"いるさいちゅうです","いるさいちゅうです"},
      {"もよろしいでしょうか","もよろしいでしょうか"},
      {"もかまいませんか","もかまいませんか"},
      // Explicit preparation, trial and prerequisite statements after
      // the witnessed native te/de boundary. Preserve the raw kana tail.
      {"おかなければなりません","おかなければなりません"},
      {"おかなければいけません","おかなければいけません"},
      {"おかなくてはいけません","おかなくてはいけません"},
      {"おかなくてもだいじょうぶです","おかなくてもだいじょうぶです"},
      {"おかないほうがよいです","おかないほうがよいです"},
      {"みないとわかりません","みないとわかりません"},
      {"みなければわかりません","みなければわかりません"},
      {"みたところもんだいありませんでした","みたところもんだいありませんでした"},
      {"みたところかいぜんしました","みたところかいぜんしました"},
      {"みたところかわりませんでした","みたところかわりませんでした"},
      {"からでないとわかりません","からでないとわかりません"},
      {"からでないとできません","からでないとできません"},
      {"からでなければはんだんできません","からでなければはんだんできません"},
      {"おいたほうがよいでしょうか","おいたほうがよいでしょうか"},
      {"おいたほうがよいです","おいたほうがよいです"},
      {"みたほうがよいでしょうか","みたほうがよいでしょうか"},
      {"みてもよろしいでしょうか","みてもよろしいでしょうか"},
      {"みてもかまいませんか","みてもかまいませんか"},
    // Complete witnessed aspect/report and temporal fragments only.
      {"いるばあい","いるばあい"},
      {"いるばあいは","いるばあいは"},
      {"いるばあいには","いるばあいには"},
      {"いるかのうせいがあります","いるかのうせいがあります"},
      {"いるかのうせいがありますか","いるかのうせいがありますか"},
      {"いるかのうせいがありません","いるかのうせいがありません"},
      {"いるおそれがあります","いるおそれがあります"},
      {"いるおそれがありますか","いるおそれがありますか"},
      {"いるさいに","いるさいに"},
      {"いるさいには","いるさいには"},
      {"いるじてんで","いるじてんで"},
      {"いることをかくにんします","いることをかくにんします"},
      {"いることをかくにんしました","いることをかくにんしました"},
      {"いることをかくにんしてください","いることをかくにんしてください"},
      {"いることをほうこくします","いることをほうこくします"},
      {"いることをほうこくしました","いることをほうこくしました"},
      {"いることをきょうゆうします","いることをきょうゆうします"},
      {"いることをきょうゆうしました","いることをきょうゆうしました"},
      {"いることをせつめいします","いることをせつめいします"},
      {"いることをせつめいしました","いることをせつめいしました"},
      {"いたばあい","いたばあい"},
      {"いたばあいは","いたばあいは"},
      {"いたばあいには","いたばあいには"},
      {"いたかのうせいがあります","いたかのうせいがあります"},
      {"いたかのうせいがありますか","いたかのうせいがありますか"},
      {"いたかのうせいがありません","いたかのうせいがありません"},
      {"いたおそれがあります","いたおそれがあります"},
      {"いたおそれがありますか","いたおそれがありますか"},
      {"いたさいに","いたさいに"},
      {"いたさいには","いたさいには"},
      {"いたじてんで","いたじてんで"},
      {"いたことをかくにんします","いたことをかくにんします"},
      {"いたことをかくにんしました","いたことをかくにんしました"},
      {"いたことをかくにんしてください","いたことをかくにんしてください"},
      {"いたことをほうこくします","いたことをほうこくします"},
      {"いたことをほうこくしました","いたことをほうこくしました"},
      {"いたことをきょうゆうします","いたことをきょうゆうします"},
      {"いたことをきょうゆうしました","いたことをきょうゆうしました"},
      {"いたことをせつめいします","いたことをせつめいします"},
      {"いたことをせつめいしました","いたことをせつめいしました"},
      {"いないばあい","いないばあい"},
      {"いないばあいは","いないばあいは"},
      {"いないばあいには","いないばあいには"},
      {"いないかのうせいがあります","いないかのうせいがあります"},
      {"いないかのうせいがありますか","いないかのうせいがありますか"},
      {"いないかのうせいがありません","いないかのうせいがありません"},
      {"いないおそれがあります","いないおそれがあります"},
      {"いないおそれがありますか","いないおそれがありますか"},
      {"いないさいに","いないさいに"},
      {"いないさいには","いないさいには"},
      {"いないじてんで","いないじてんで"},
      {"いないことをかくにんします","いないことをかくにんします"},
      {"いないことをかくにんしました","いないことをかくにんしました"},
      {"いないことをかくにんしてください","いないことをかくにんしてください"},
      {"いないことをほうこくします","いないことをほうこくします"},
      {"いないことをほうこくしました","いないことをほうこくしました"},
      {"いないことをきょうゆうします","いないことをきょうゆうします"},
      {"いないことをきょうゆうしました","いないことをきょうゆうしました"},
      {"いないことをせつめいします","いないことをせつめいします"},
      {"いないことをせつめいしました","いないことをせつめいしました"},
      {"いなかったばあい","いなかったばあい"},
      {"いなかったばあいは","いなかったばあいは"},
      {"いなかったばあいには","いなかったばあいには"},
      {"いなかったかのうせいがあります","いなかったかのうせいがあります"},
      {"いなかったかのうせいがありますか","いなかったかのうせいがありますか"},
      {"いなかったかのうせいがありません","いなかったかのうせいがありません"},
      {"いなかったおそれがあります","いなかったおそれがあります"},
      {"いなかったおそれがありますか","いなかったおそれがありますか"},
      {"いなかったさいに","いなかったさいに"},
      {"いなかったさいには","いなかったさいには"},
      {"いなかったじてんで","いなかったじてんで"},
      {"いなかったことをかくにんします","いなかったことをかくにんします"},
      {"いなかったことをかくにんしました","いなかったことをかくにんしました"},
      {"いなかったことをかくにんしてください","いなかったことをかくにんしてください"},
      {"いなかったことをほうこくします","いなかったことをほうこくします"},
      {"いなかったことをほうこくしました","いなかったことをほうこくしました"},
      {"いなかったことをきょうゆうします","いなかったことをきょうゆうします"},
      {"いなかったことをきょうゆうしました","いなかったことをきょうゆうしました"},
      {"いなかったことをせつめいします","いなかったことをせつめいします"},
      {"いなかったことをせつめいしました","いなかったことをせつめいしました"},
      {"あるばあい","あるばあい"},
      {"あるばあいは","あるばあいは"},
      {"あるばあいには","あるばあいには"},
      {"あるかのうせいがあります","あるかのうせいがあります"},
      {"あるかのうせいがありますか","あるかのうせいがありますか"},
      {"あるかのうせいがありません","あるかのうせいがありません"},
      {"あるおそれがあります","あるおそれがあります"},
      {"あるおそれがありますか","あるおそれがありますか"},
      {"あるさいに","あるさいに"},
      {"あるさいには","あるさいには"},
      {"あるじてんで","あるじてんで"},
      {"あることをかくにんします","あることをかくにんします"},
      {"あることをかくにんしました","あることをかくにんしました"},
      {"あることをかくにんしてください","あることをかくにんしてください"},
      {"あることをほうこくします","あることをほうこくします"},
      {"あることをほうこくしました","あることをほうこくしました"},
      {"あることをきょうゆうします","あることをきょうゆうします"},
      {"あることをきょうゆうしました","あることをきょうゆうしました"},
      {"あることをせつめいします","あることをせつめいします"},
      {"あることをせつめいしました","あることをせつめいしました"},
      {"あったばあい","あったばあい"},
      {"あったばあいは","あったばあいは"},
      {"あったばあいには","あったばあいには"},
      {"あったかのうせいがあります","あったかのうせいがあります"},
      {"あったかのうせいがありますか","あったかのうせいがありますか"},
      {"あったかのうせいがありません","あったかのうせいがありません"},
      {"あったおそれがあります","あったおそれがあります"},
      {"あったおそれがありますか","あったおそれがありますか"},
      {"あったさいに","あったさいに"},
      {"あったさいには","あったさいには"},
      {"あったじてんで","あったじてんで"},
      {"あったことをかくにんします","あったことをかくにんします"},
      {"あったことをかくにんしました","あったことをかくにんしました"},
      {"あったことをかくにんしてください","あったことをかくにんしてください"},
      {"あったことをほうこくします","あったことをほうこくします"},
      {"あったことをほうこくしました","あったことをほうこくしました"},
      {"あったことをきょうゆうします","あったことをきょうゆうします"},
      {"あったことをきょうゆうしました","あったことをきょうゆうしました"},
      {"あったことをせつめいします","あったことをせつめいします"},
      {"あったことをせつめいしました","あったことをせつめいしました"},
      {"いるかどうかをかくにんします","いるかどうかをかくにんします"},
      {"いるかどうかをかくにんしました","いるかどうかをかくにんしました"},
      {"いるかどうかをかくにんしてください","いるかどうかをかくにんしてください"},
      {"いるかどうかをかくにんしません","いるかどうかをかくにんしません"},
      {"いるかどうかをかくにんしませんでした","いるかどうかをかくにんしませんでした"},
      {"いるかどうかをかくにんしないでください","いるかどうかをかくにんしないでください"},
      {"いるかどうかをかくにんしたいです","いるかどうかをかくにんしたいです"},
      {"いるかどうかをかくにんしますか","いるかどうかをかくにんしますか"},
      {"いるかどうかをかくにんしましたか","いるかどうかをかくにんしましたか"},
      {"いるかどうかをちょうさします","いるかどうかをちょうさします"},
      {"いるかどうかをちょうさしました","いるかどうかをちょうさしました"},
      {"いるかどうかをちょうさしてください","いるかどうかをちょうさしてください"},
      {"いるかどうかをちょうさしません","いるかどうかをちょうさしません"},
      {"いるかどうかをちょうさしませんでした","いるかどうかをちょうさしませんでした"},
      {"いるかどうかをちょうさしないでください","いるかどうかをちょうさしないでください"},
      {"いるかどうかをちょうさしたいです","いるかどうかをちょうさしたいです"},
      {"いるかどうかをちょうさしますか","いるかどうかをちょうさしますか"},
      {"いるかどうかをちょうさしましたか","いるかどうかをちょうさしましたか"},
      {"いるかどうかをはんだんします","いるかどうかをはんだんします"},
      {"いるかどうかをはんだんしました","いるかどうかをはんだんしました"},
      {"いるかどうかをはんだんしてください","いるかどうかをはんだんしてください"},
      {"いるかどうかをはんだんしません","いるかどうかをはんだんしません"},
      {"いるかどうかをはんだんしませんでした","いるかどうかをはんだんしませんでした"},
      {"いるかどうかをはんだんしないでください","いるかどうかをはんだんしないでください"},
      {"いるかどうかをはんだんしたいです","いるかどうかをはんだんしたいです"},
      {"いるかどうかをはんだんしますか","いるかどうかをはんだんしますか"},
      {"いるかどうかをはんだんしましたか","いるかどうかをはんだんしましたか"},
      {"いるかどうかをけんしょうします","いるかどうかをけんしょうします"},
      {"いるかどうかをけんしょうしました","いるかどうかをけんしょうしました"},
      {"いるかどうかをけんしょうしてください","いるかどうかをけんしょうしてください"},
      {"いるかどうかをけんしょうしません","いるかどうかをけんしょうしません"},
      {"いるかどうかをけんしょうしませんでした","いるかどうかをけんしょうしませんでした"},
      {"いるかどうかをけんしょうしないでください","いるかどうかをけんしょうしないでください"},
      {"いるかどうかをけんしょうしたいです","いるかどうかをけんしょうしたいです"},
      {"いるかどうかをけんしょうしますか","いるかどうかをけんしょうしますか"},
      {"いるかどうかをけんしょうしましたか","いるかどうかをけんしょうしましたか"},
      {"いたかどうかをかくにんします","いたかどうかをかくにんします"},
      {"いたかどうかをかくにんしました","いたかどうかをかくにんしました"},
      {"いたかどうかをかくにんしてください","いたかどうかをかくにんしてください"},
      {"いたかどうかをかくにんしません","いたかどうかをかくにんしません"},
      {"いたかどうかをかくにんしませんでした","いたかどうかをかくにんしませんでした"},
      {"いたかどうかをかくにんしないでください","いたかどうかをかくにんしないでください"},
      {"いたかどうかをかくにんしたいです","いたかどうかをかくにんしたいです"},
      {"いたかどうかをかくにんしますか","いたかどうかをかくにんしますか"},
      {"いたかどうかをかくにんしましたか","いたかどうかをかくにんしましたか"},
      {"いたかどうかをちょうさします","いたかどうかをちょうさします"},
      {"いたかどうかをちょうさしました","いたかどうかをちょうさしました"},
      {"いたかどうかをちょうさしてください","いたかどうかをちょうさしてください"},
      {"いたかどうかをちょうさしません","いたかどうかをちょうさしません"},
      {"いたかどうかをちょうさしませんでした","いたかどうかをちょうさしませんでした"},
      {"いたかどうかをちょうさしないでください","いたかどうかをちょうさしないでください"},
      {"いたかどうかをちょうさしたいです","いたかどうかをちょうさしたいです"},
      {"いたかどうかをちょうさしますか","いたかどうかをちょうさしますか"},
      {"いたかどうかをちょうさしましたか","いたかどうかをちょうさしましたか"},
      {"いたかどうかをはんだんします","いたかどうかをはんだんします"},
      {"いたかどうかをはんだんしました","いたかどうかをはんだんしました"},
      {"いたかどうかをはんだんしてください","いたかどうかをはんだんしてください"},
      {"いたかどうかをはんだんしません","いたかどうかをはんだんしません"},
      {"いたかどうかをはんだんしませんでした","いたかどうかをはんだんしませんでした"},
      {"いたかどうかをはんだんしないでください","いたかどうかをはんだんしないでください"},
      {"いたかどうかをはんだんしたいです","いたかどうかをはんだんしたいです"},
      {"いたかどうかをはんだんしますか","いたかどうかをはんだんしますか"},
      {"いたかどうかをはんだんしましたか","いたかどうかをはんだんしましたか"},
      {"いたかどうかをけんしょうします","いたかどうかをけんしょうします"},
      {"いたかどうかをけんしょうしました","いたかどうかをけんしょうしました"},
      {"いたかどうかをけんしょうしてください","いたかどうかをけんしょうしてください"},
      {"いたかどうかをけんしょうしません","いたかどうかをけんしょうしません"},
      {"いたかどうかをけんしょうしませんでした","いたかどうかをけんしょうしませんでした"},
      {"いたかどうかをけんしょうしないでください","いたかどうかをけんしょうしないでください"},
      {"いたかどうかをけんしょうしたいです","いたかどうかをけんしょうしたいです"},
      {"いたかどうかをけんしょうしますか","いたかどうかをけんしょうしますか"},
      {"いたかどうかをけんしょうしましたか","いたかどうかをけんしょうしましたか"},
      {"いないかどうかをかくにんします","いないかどうかをかくにんします"},
      {"いないかどうかをかくにんしました","いないかどうかをかくにんしました"},
      {"いないかどうかをかくにんしてください","いないかどうかをかくにんしてください"},
      {"いないかどうかをかくにんしません","いないかどうかをかくにんしません"},
      {"いないかどうかをかくにんしませんでした","いないかどうかをかくにんしませんでした"},
      {"いないかどうかをかくにんしないでください","いないかどうかをかくにんしないでください"},
      {"いないかどうかをかくにんしたいです","いないかどうかをかくにんしたいです"},
      {"いないかどうかをかくにんしますか","いないかどうかをかくにんしますか"},
      {"いないかどうかをかくにんしましたか","いないかどうかをかくにんしましたか"},
      {"いないかどうかをちょうさします","いないかどうかをちょうさします"},
      {"いないかどうかをちょうさしました","いないかどうかをちょうさしました"},
      {"いないかどうかをちょうさしてください","いないかどうかをちょうさしてください"},
      {"いないかどうかをちょうさしません","いないかどうかをちょうさしません"},
      {"いないかどうかをちょうさしませんでした","いないかどうかをちょうさしませんでした"},
      {"いないかどうかをちょうさしないでください","いないかどうかをちょうさしないでください"},
      {"いないかどうかをちょうさしたいです","いないかどうかをちょうさしたいです"},
      {"いないかどうかをちょうさしますか","いないかどうかをちょうさしますか"},
      {"いないかどうかをちょうさしましたか","いないかどうかをちょうさしましたか"},
      {"いないかどうかをはんだんします","いないかどうかをはんだんします"},
      {"いないかどうかをはんだんしました","いないかどうかをはんだんしました"},
      {"いないかどうかをはんだんしてください","いないかどうかをはんだんしてください"},
      {"いないかどうかをはんだんしません","いないかどうかをはんだんしません"},
      {"いないかどうかをはんだんしませんでした","いないかどうかをはんだんしませんでした"},
      {"いないかどうかをはんだんしないでください","いないかどうかをはんだんしないでください"},
      {"いないかどうかをはんだんしたいです","いないかどうかをはんだんしたいです"},
      {"いないかどうかをはんだんしますか","いないかどうかをはんだんしますか"},
      {"いないかどうかをはんだんしましたか","いないかどうかをはんだんしましたか"},
      {"いないかどうかをけんしょうします","いないかどうかをけんしょうします"},
      {"いないかどうかをけんしょうしました","いないかどうかをけんしょうしました"},
      {"いないかどうかをけんしょうしてください","いないかどうかをけんしょうしてください"},
      {"いないかどうかをけんしょうしません","いないかどうかをけんしょうしません"},
      {"いないかどうかをけんしょうしませんでした","いないかどうかをけんしょうしませんでした"},
      {"いないかどうかをけんしょうしないでください","いないかどうかをけんしょうしないでください"},
      {"いないかどうかをけんしょうしたいです","いないかどうかをけんしょうしたいです"},
      {"いないかどうかをけんしょうしますか","いないかどうかをけんしょうしますか"},
      {"いないかどうかをけんしょうしましたか","いないかどうかをけんしょうしましたか"},
      {"いなかったかどうかをかくにんします","いなかったかどうかをかくにんします"},
      {"いなかったかどうかをかくにんしました","いなかったかどうかをかくにんしました"},
      {"いなかったかどうかをかくにんしてください","いなかったかどうかをかくにんしてください"},
      {"いなかったかどうかをかくにんしません","いなかったかどうかをかくにんしません"},
      {"いなかったかどうかをかくにんしませんでした","いなかったかどうかをかくにんしませんでした"},
      {"いなかったかどうかをかくにんしないでください","いなかったかどうかをかくにんしないでください"},
      {"いなかったかどうかをかくにんしたいです","いなかったかどうかをかくにんしたいです"},
      {"いなかったかどうかをかくにんしますか","いなかったかどうかをかくにんしますか"},
      {"いなかったかどうかをかくにんしましたか","いなかったかどうかをかくにんしましたか"},
      {"いなかったかどうかをちょうさします","いなかったかどうかをちょうさします"},
      {"いなかったかどうかをちょうさしました","いなかったかどうかをちょうさしました"},
      {"いなかったかどうかをちょうさしてください","いなかったかどうかをちょうさしてください"},
      {"いなかったかどうかをちょうさしません","いなかったかどうかをちょうさしません"},
      {"いなかったかどうかをちょうさしませんでした","いなかったかどうかをちょうさしませんでした"},
      {"いなかったかどうかをちょうさしないでください","いなかったかどうかをちょうさしないでください"},
      {"いなかったかどうかをちょうさしたいです","いなかったかどうかをちょうさしたいです"},
      {"いなかったかどうかをちょうさしますか","いなかったかどうかをちょうさしますか"},
      {"いなかったかどうかをちょうさしましたか","いなかったかどうかをちょうさしましたか"},
      {"いなかったかどうかをはんだんします","いなかったかどうかをはんだんします"},
      {"いなかったかどうかをはんだんしました","いなかったかどうかをはんだんしました"},
      {"いなかったかどうかをはんだんしてください","いなかったかどうかをはんだんしてください"},
      {"いなかったかどうかをはんだんしません","いなかったかどうかをはんだんしません"},
      {"いなかったかどうかをはんだんしませんでした","いなかったかどうかをはんだんしませんでした"},
      {"いなかったかどうかをはんだんしないでください","いなかったかどうかをはんだんしないでください"},
      {"いなかったかどうかをはんだんしたいです","いなかったかどうかをはんだんしたいです"},
      {"いなかったかどうかをはんだんしますか","いなかったかどうかをはんだんしますか"},
      {"いなかったかどうかをはんだんしましたか","いなかったかどうかをはんだんしましたか"},
      {"いなかったかどうかをけんしょうします","いなかったかどうかをけんしょうします"},
      {"いなかったかどうかをけんしょうしました","いなかったかどうかをけんしょうしました"},
      {"いなかったかどうかをけんしょうしてください","いなかったかどうかをけんしょうしてください"},
      {"いなかったかどうかをけんしょうしません","いなかったかどうかをけんしょうしません"},
      {"いなかったかどうかをけんしょうしませんでした","いなかったかどうかをけんしょうしませんでした"},
      {"いなかったかどうかをけんしょうしないでください","いなかったかどうかをけんしょうしないでください"},
      {"いなかったかどうかをけんしょうしたいです","いなかったかどうかをけんしょうしたいです"},
      {"いなかったかどうかをけんしょうしますか","いなかったかどうかをけんしょうしますか"},
      {"いなかったかどうかをけんしょうしましたか","いなかったかどうかをけんしょうしましたか"},
      {"あるかどうかをかくにんします","あるかどうかをかくにんします"},
      {"あるかどうかをかくにんしました","あるかどうかをかくにんしました"},
      {"あるかどうかをかくにんしてください","あるかどうかをかくにんしてください"},
      {"あるかどうかをかくにんしません","あるかどうかをかくにんしません"},
      {"あるかどうかをかくにんしませんでした","あるかどうかをかくにんしませんでした"},
      {"あるかどうかをかくにんしないでください","あるかどうかをかくにんしないでください"},
      {"あるかどうかをかくにんしたいです","あるかどうかをかくにんしたいです"},
      {"あるかどうかをかくにんしますか","あるかどうかをかくにんしますか"},
      {"あるかどうかをかくにんしましたか","あるかどうかをかくにんしましたか"},
      {"あるかどうかをちょうさします","あるかどうかをちょうさします"},
      {"あるかどうかをちょうさしました","あるかどうかをちょうさしました"},
      {"あるかどうかをちょうさしてください","あるかどうかをちょうさしてください"},
      {"あるかどうかをちょうさしません","あるかどうかをちょうさしません"},
      {"あるかどうかをちょうさしませんでした","あるかどうかをちょうさしませんでした"},
      {"あるかどうかをちょうさしないでください","あるかどうかをちょうさしないでください"},
      {"あるかどうかをちょうさしたいです","あるかどうかをちょうさしたいです"},
      {"あるかどうかをちょうさしますか","あるかどうかをちょうさしますか"},
      {"あるかどうかをちょうさしましたか","あるかどうかをちょうさしましたか"},
      {"あるかどうかをはんだんします","あるかどうかをはんだんします"},
      {"あるかどうかをはんだんしました","あるかどうかをはんだんしました"},
      {"あるかどうかをはんだんしてください","あるかどうかをはんだんしてください"},
      {"あるかどうかをはんだんしません","あるかどうかをはんだんしません"},
      {"あるかどうかをはんだんしませんでした","あるかどうかをはんだんしませんでした"},
      {"あるかどうかをはんだんしないでください","あるかどうかをはんだんしないでください"},
      {"あるかどうかをはんだんしたいです","あるかどうかをはんだんしたいです"},
      {"あるかどうかをはんだんしますか","あるかどうかをはんだんしますか"},
      {"あるかどうかをはんだんしましたか","あるかどうかをはんだんしましたか"},
      {"あるかどうかをけんしょうします","あるかどうかをけんしょうします"},
      {"あるかどうかをけんしょうしました","あるかどうかをけんしょうしました"},
      {"あるかどうかをけんしょうしてください","あるかどうかをけんしょうしてください"},
      {"あるかどうかをけんしょうしません","あるかどうかをけんしょうしません"},
      {"あるかどうかをけんしょうしませんでした","あるかどうかをけんしょうしませんでした"},
      {"あるかどうかをけんしょうしないでください","あるかどうかをけんしょうしないでください"},
      {"あるかどうかをけんしょうしたいです","あるかどうかをけんしょうしたいです"},
      {"あるかどうかをけんしょうしますか","あるかどうかをけんしょうしますか"},
      {"あるかどうかをけんしょうしましたか","あるかどうかをけんしょうしましたか"},
      {"あったかどうかをかくにんします","あったかどうかをかくにんします"},
      {"あったかどうかをかくにんしました","あったかどうかをかくにんしました"},
      {"あったかどうかをかくにんしてください","あったかどうかをかくにんしてください"},
      {"あったかどうかをかくにんしません","あったかどうかをかくにんしません"},
      {"あったかどうかをかくにんしませんでした","あったかどうかをかくにんしませんでした"},
      {"あったかどうかをかくにんしないでください","あったかどうかをかくにんしないでください"},
      {"あったかどうかをかくにんしたいです","あったかどうかをかくにんしたいです"},
      {"あったかどうかをかくにんしますか","あったかどうかをかくにんしますか"},
      {"あったかどうかをかくにんしましたか","あったかどうかをかくにんしましたか"},
      {"あったかどうかをちょうさします","あったかどうかをちょうさします"},
      {"あったかどうかをちょうさしました","あったかどうかをちょうさしました"},
      {"あったかどうかをちょうさしてください","あったかどうかをちょうさしてください"},
      {"あったかどうかをちょうさしません","あったかどうかをちょうさしません"},
      {"あったかどうかをちょうさしませんでした","あったかどうかをちょうさしませんでした"},
      {"あったかどうかをちょうさしないでください","あったかどうかをちょうさしないでください"},
      {"あったかどうかをちょうさしたいです","あったかどうかをちょうさしたいです"},
      {"あったかどうかをちょうさしますか","あったかどうかをちょうさしますか"},
      {"あったかどうかをちょうさしましたか","あったかどうかをちょうさしましたか"},
      {"あったかどうかをはんだんします","あったかどうかをはんだんします"},
      {"あったかどうかをはんだんしました","あったかどうかをはんだんしました"},
      {"あったかどうかをはんだんしてください","あったかどうかをはんだんしてください"},
      {"あったかどうかをはんだんしません","あったかどうかをはんだんしません"},
      {"あったかどうかをはんだんしませんでした","あったかどうかをはんだんしませんでした"},
      {"あったかどうかをはんだんしないでください","あったかどうかをはんだんしないでください"},
      {"あったかどうかをはんだんしたいです","あったかどうかをはんだんしたいです"},
      {"あったかどうかをはんだんしますか","あったかどうかをはんだんしますか"},
      {"あったかどうかをはんだんしましたか","あったかどうかをはんだんしましたか"},
      {"あったかどうかをけんしょうします","あったかどうかをけんしょうします"},
      {"あったかどうかをけんしょうしました","あったかどうかをけんしょうしました"},
      {"あったかどうかをけんしょうしてください","あったかどうかをけんしょうしてください"},
      {"あったかどうかをけんしょうしません","あったかどうかをけんしょうしません"},
      {"あったかどうかをけんしょうしませんでした","あったかどうかをけんしょうしませんでした"},
      {"あったかどうかをけんしょうしないでください","あったかどうかをけんしょうしないでください"},
      {"あったかどうかをけんしょうしたいです","あったかどうかをけんしょうしたいです"},
      {"あったかどうかをけんしょうしますか","あったかどうかをけんしょうしますか"},
      {"あったかどうかをけんしょうしましたか","あったかどうかをけんしょうしましたか"},
      {"いたじょうたいがつづいていました","いたじょうたいがつづいていました"},
      {"いたじょうたいがつづいています","いたじょうたいがつづいています"},
      {"いたままのじょうたい","いたままのじょうたい"},
      {"いたままのじょうたいで","いたままのじょうたいで"},
      {"いないじょうたいがつづいていました","いないじょうたいがつづいていました"},
      {"いないじょうたいがつづいています","いないじょうたいがつづいています"},
      {"いないままのじょうたい","いないままのじょうたい"},
      {"いないままのじょうたいで","いないままのじょうたいで"},
      {"いなかったじょうたいがつづいていました","いなかったじょうたいがつづいていました"},
      {"いなかったじょうたいがつづいています","いなかったじょうたいがつづいています"},
      {"いなかったままのじょうたい","いなかったままのじょうたい"},
      {"いなかったままのじょうたいで","いなかったままのじょうたいで"},
      {"あったじょうたいがつづいていました","あったじょうたいがつづいていました"},
      {"あったじょうたいがつづいています","あったじょうたいがつづいています"},
      {"あったままのじょうたい","あったままのじょうたい"},
      {"あったままのじょうたいで","あったままのじょうたいで"},
      {"いるとかんがえられました","いるとかんがえられました"},
      {"いるとかんがえられます","いるとかんがえられます"},
      {"いるとすいそくされました","いるとすいそくされました"},
      {"いるとすいそくされます","いるとすいそくされます"},
      {"いるとだんていすることはできません","いるとだんていすることはできません"},
      {"いるとだんていできません","いるとだんていできません"},
      {"いるとはいいきれません","いるとはいいきれません"},
      {"いるとはいえません","いるとはいえません"},
      {"いるばあいにかぎり","いるばあいにかぎり"},
      {"いるばあいにのみ","いるばあいにのみ"},
      {"いるばあいをのぞき","いるばあいをのぞき"},
      {"いるばあいをのぞいて","いるばあいをのぞいて"},
      {"いることをぜんていとして","いることをぜんていとして"},
      {"いることをじょうけんとして","いることをじょうけんとして"},
      {"いたばあいにかぎり","いたばあいにかぎり"},
      {"いたばあいにのみ","いたばあいにのみ"},
      {"いたばあいをのぞき","いたばあいをのぞき"},
      {"いたばあいをのぞいて","いたばあいをのぞいて"},
      {"いたことをぜんていとして","いたことをぜんていとして"},
      {"いたことをじょうけんとして","いたことをじょうけんとして"},
      {"いないばあいにかぎり","いないばあいにかぎり"},
      {"いないばあいにのみ","いないばあいにのみ"},
      {"いないばあいをのぞき","いないばあいをのぞき"},
      {"いないばあいをのぞいて","いないばあいをのぞいて"},
      {"いないことをぜんていとして","いないことをぜんていとして"},
      {"いないことをじょうけんとして","いないことをじょうけんとして"},
      {"いなかったばあいにかぎり","いなかったばあいにかぎり"},
      {"いなかったばあいにのみ","いなかったばあいにのみ"},
      {"いなかったばあいをのぞき","いなかったばあいをのぞき"},
      {"いなかったばあいをのぞいて","いなかったばあいをのぞいて"},
      {"いなかったことをぜんていとして","いなかったことをぜんていとして"},
      {"いなかったことをじょうけんとして","いなかったことをじょうけんとして"},
      {"あるばあいにかぎり","あるばあいにかぎり"},
      {"あるばあいにのみ","あるばあいにのみ"},
      {"あるばあいをのぞき","あるばあいをのぞき"},
      {"あるばあいをのぞいて","あるばあいをのぞいて"},
      {"あることをぜんていとして","あることをぜんていとして"},
      {"あることをじょうけんとして","あることをじょうけんとして"},
      {"あったばあいにかぎり","あったばあいにかぎり"},
      {"あったばあいにのみ","あったばあいにのみ"},
      {"あったばあいをのぞき","あったばあいをのぞき"},
      {"あったばあいをのぞいて","あったばあいをのぞいて"},
      {"あったことをぜんていとして","あったことをぜんていとして"},
      {"あったことをじょうけんとして","あったことをじょうけんとして"},
      {"いるとはかぎりません","いるとはかぎりません"},
      {"いるとはんだんすることはできません","いるとはんだんすることはできません"},
      {"いるとみられました","いるとみられました"},
      {"いるとみられます","いるとみられます"},
      {"いるわけではありません","いるわけではありません"},
      {"いたとかんがえられました","いたとかんがえられました"},
      {"いたとかんがえられます","いたとかんがえられます"},
      {"いたとすいそくされました","いたとすいそくされました"},
      {"いたとすいそくされます","いたとすいそくされます"},
      {"いたとだんていすることはできません","いたとだんていすることはできません"},
      {"いたとだんていできません","いたとだんていできません"},
      {"いたとはいいきれません","いたとはいいきれません"},
      {"いたとはいえません","いたとはいえません"},
      {"いたとはかぎりません","いたとはかぎりません"},
      {"いたとはんだんすることはできません","いたとはんだんすることはできません"},
      {"いたとみられました","いたとみられました"},
      {"いたとみられます","いたとみられます"},
      {"いたわけではありません","いたわけではありません"},
      {"いないとかんがえられました","いないとかんがえられました"},
      {"いないとかんがえられます","いないとかんがえられます"},
      {"いないとすいそくされました","いないとすいそくされました"},
      {"いないとすいそくされます","いないとすいそくされます"},
      {"いないとだんていすることはできません","いないとだんていすることはできません"},
      {"いないとだんていできません","いないとだんていできません"},
      {"いないとはいいきれません","いないとはいいきれません"},
      {"いないとはいえません","いないとはいえません"},
      {"いないとはかぎりません","いないとはかぎりません"},
      {"いないとはんだんすることはできません","いないとはんだんすることはできません"},
      {"いないとみられました","いないとみられました"},
      {"いないとみられます","いないとみられます"},
      {"いないわけではありません","いないわけではありません"},
      {"いなかったとかんがえられました","いなかったとかんがえられました"},
      {"いなかったとかんがえられます","いなかったとかんがえられます"},
      {"いなかったとすいそくされました","いなかったとすいそくされました"},
      {"いなかったとすいそくされます","いなかったとすいそくされます"},
      {"いなかったとだんていすることはできません","いなかったとだんていすることはできません"},
      {"いなかったとだんていできません","いなかったとだんていできません"},
      {"いなかったとはいいきれません","いなかったとはいいきれません"},
      {"いなかったとはいえません","いなかったとはいえません"},
      {"いなかったとはかぎりません","いなかったとはかぎりません"},
      {"いなかったとはんだんすることはできません","いなかったとはんだんすることはできません"},
      {"いなかったとみられました","いなかったとみられました"},
      {"いなかったとみられます","いなかったとみられます"},
      {"いなかったわけではありません","いなかったわけではありません"},
      {"あるとかんがえられました","あるとかんがえられました"},
      {"あるとかんがえられます","あるとかんがえられます"},
      {"あるとすいそくされました","あるとすいそくされました"},
      {"あるとすいそくされます","あるとすいそくされます"},
      {"あるとだんていすることはできません","あるとだんていすることはできません"},
      {"あるとだんていできません","あるとだんていできません"},
      {"あるとはいいきれません","あるとはいいきれません"},
      {"あるとはいえません","あるとはいえません"},
      {"あるとはかぎりません","あるとはかぎりません"},
      {"あるとはんだんすることはできません","あるとはんだんすることはできません"},
      {"あるとみられました","あるとみられました"},
      {"あるとみられます","あるとみられます"},
      {"あるわけではありません","あるわけではありません"},
      {"あったとかんがえられました","あったとかんがえられました"},
      {"あったとかんがえられます","あったとかんがえられます"},
      {"あったとすいそくされました","あったとすいそくされました"},
      {"あったとすいそくされます","あったとすいそくされます"},
      {"あったとだんていすることはできません","あったとだんていすることはできません"},
      {"あったとだんていできません","あったとだんていできません"},
      {"あったとはいいきれません","あったとはいいきれません"},
      {"あったとはいえません","あったとはいえません"},
      {"あったとはかぎりません","あったとはかぎりません"},
      {"あったとはんだんすることはできません","あったとはんだんすることはできません"},
      {"あったとみられました","あったとみられました"},
      {"あったとみられます","あったとみられます"},
      {"あったわけではありません","あったわけではありません"},
      {"いるあいだ","いるあいだ"},
      {"いるあいだに","いるあいだに"},
      {"いたあいだ","いたあいだ"},
      {"いたあいだに","いたあいだに"},
      {"いないあいだ","いないあいだ"},
      {"いないあいだに","いないあいだに"},
      {"いるとちゅうで","いるとちゅうで"},
      {"いたとちゅうで","いたとちゅうで"},
      {"いるうちに","いるうちに"},
      {"いないうちに","いないうちに"},
      {"いるかどうか","いるかどうか"},
      {"いないかどうか","いないかどうか"},
      {"からしばらく","からしばらく"},
      {"からもういちど","からもういちど"},
      {"はじめて","はじめて"},
      // The same complete endings after an independently proven te/de verb.
      {"もらえるかな","もらえるかな"},
      {"もらえないかな","もらえないかな"},
      {"くれるかな","くれるかな"},
      {"くれないかな","くれないかな"},
      {"もらってもいいかな","もらってもいいかな"},
      {"もらってもいいですか","もらってもいいですか"},
      {"もらってもだいじょうぶですか","もらってもだいじょうぶですか"},
      {"おいてもらえるかな","おいてもらえるかな"},
      {"おいてもらえないかな","おいてもらえないかな"},
      {"おいてくれるかな","おいてくれるかな"},
      {"おいてくれないかな","おいてくれないかな"},
      {"おいてもらえますか","おいてもらえますか"},
      {"おいてもらえませんか","おいてもらえませんか"},
      {"おいてもらってもいいですか","おいてもらってもいいですか"},
      {"みてもらえるかな","みてもらえるかな"},
      {"みてもらえないかな","みてもらえないかな"},
      {"みてくれるかな","みてくれるかな"},
      {"みてくれないかな","みてくれないかな"},
      {"みてもらえますか","みてもらえますか"},
      {"みてもらえませんか","みてもらえませんか"},
      {"もらえたらうれしいです","もらえたらうれしいです"},
      {"くれたらうれしいです","くれたらうれしいです"},
      {"もらえるとありがたいです","もらえるとありがたいです"},
      {"くれるとありがたいです","くれるとありがたいです"},
      {"もらってからでいいですか","もらってからでいいですか"},
      {"もらってからでだいじょうぶですか","もらってからでだいじょうぶですか"},
      {"おいてくれるとたすかります","おいてくれるとたすかります"},
      {"みてくれるとたすかります","みてくれるとたすかります"},
      {"からでもいいですか","からでもいいですか"},
      {"からでもだいじょうぶですか","からでもだいじょうぶですか"},

  };
  for (const auto& ending : endings)
    if (typed==ending.key||ending.key.starts_with(typed))return std::nullopt;
  Choice repair;
  for (const auto& [tail,surface] : endings) {
    if(IsPerceptionEnding(tail)){
      if(PerceptionEdit(typed,tail))repair.Offer(2,std::string(surface),true);
      continue;
    }
    if(IsChatRequestEnding(tail)){
      if(RepeatedChatKana(typed,tail))repair.Offer(2,std::string(surface),true);
      continue;
    }
    int cost=kNoMatch;
    bool known_request_preview=false;
    if (tail=="ください" || tail=="くださいませ" ||
        tail=="おいてください" || tail=="みてください" ||
        tail=="くださいますようおねがいいたします") {
      const auto at=tail.find("ください");
      const View before=tail.substr(0,at);
      const View after=tail.substr(at+View("ください").size());
      for (View bad : {"くたさい","くだい","くさだい","くだささい",
                       "くください","くだださい"}) {
        if (typed==std::string(before).append(bad).append(after)) {
          cost=2;
          known_request_preview=bad=="くたさい"||bad=="くだい"||bad=="くさだい";
        }
      }
    }
    if (tail=="います"||tail=="おります"||tail=="いました"||
        tail=="おりました"||tail=="いません"||tail=="おりません") {
      for (size_t at=kKana;at+kKana<tail.size();at+=kKana) {
        if (typed==std::string(tail.substr(0,at+kKana)).append(
                tail.substr(at,kKana)).append(tail.substr(at+kKana)))cost=2;
      }
    }
    if (typed.starts_with(tail.substr(0,2*kKana))) {
      cost=std::min(cost,FormalClosingEdit(typed,tail));
      const int one=EditCost(typed,tail,false);
      if (one<=2 && typed.ends_with(tail.substr(tail.size()-2*kKana)) &&
          IsReversibleLiveReadingEdit(typed,tail)) cost=std::min(cost,one);
    }
    const bool dakuten=FixedAuxiliaryDakutenEdit(typed,tail);
    const bool early_swap=FixedAuxiliaryEarlySwap(typed,tail);
    const bool repeated_opening=FixedAuxiliaryRepeatedOpening(typed,tail);
    if(dakuten||early_swap||repeated_opening)cost=std::min(cost,2);
    const bool compound=cost>2&&(FixedAuxiliaryCompoundEdit(typed,tail)||FixedAuxiliarySokuonEdit(typed,tail));
    if(compound)cost=std::min(cost,4);
    // Native te/de and o+renyo callers independently establish the verb
    // boundary and exact tail. Unlike arbitrary two-edit distance, a known
    // missing dakuten plus a separately proven closing may qualify for
    // reversible preview. Other compound and small-tsu repairs stay explicit.
    const bool compound_closing=MissingDakutenBeforeFormalClosing(typed,tail)||
        OmissionBeforeFormalClosing(typed,tail);
    if(compound_closing)cost=std::min(cost,4);
    if (cost<kNoMatch) {
      const bool eligible=surface==tail&&
          (known_request_preview||dakuten||early_swap||repeated_opening||compound_closing||(cost<=2&&IsReversibleLiveReadingEdit(typed,tail)));
      repair.Offer(cost,std::string(surface),eligible);
    }
  }
  // Complete request/continuation tails can lose their second or
  // penultimate kana. Only a unique same-reading surface qualifies, with
  // five unchanged kana on the opposite side. Never replace a lexical
  // meaning, relax chat/perception policies, or override prior repairs.
  if(!repair.ambiguous&&repair.surface.empty()){
    bool protected_alternative=false;
    for(const auto& [tail,surface]:endings){
      if(tail.size()<7*kKana||tail.size()!=typed.size()+kKana)continue;
      const size_t near_edge[]={kKana,tail.size()-2*kKana};
      for(const size_t at:near_edge){
        if(typed.substr(0,at)==tail.substr(0,at)&&
           typed.substr(at)==tail.substr(at+kKana)){
          if(surface!=tail||IsChatRequestEnding(tail)||IsPerceptionEnding(tail))
            protected_alternative=true;
          else repair.Offer(3,std::string(surface),false);
          break;
        }
      }
    }
    if(protected_alternative)return std::nullopt;
  }
  if (repair.ambiguous||repair.surface.empty())return std::nullopt;
  if (reversible_preview)*reversible_preview=repair.ConfidentPreview();
  return std::move(repair.surface);
}

// A complete native independent-verb stem, not a noun or a connective.
// The kana ending must be compatible with the renyo form. The existing
// native POS and unchanged content witness remain mandatory.
bool NativePoliteVerbBoundary(const NativeTeUnit& unit) {
  if(!IsKana(unit.key)||unit.value.empty()||!unit.verb_left||
     !unit.verb_right||unit.te_right||unit.connective_right||
     unit.key!=unit.content_key||unit.value!=unit.content_value)return false;
  const View last=unit.key.substr(unit.key.size()-kKana);
  constexpr View stems[]={"い","き","ぎ","し","じ","ち","に","ひ","び","ぴ","み","り",
                           "え","け","げ","せ","ぜ","て","で","ね","へ","べ","ぺ","め","れ"};
  return std::find(std::begin(stems),std::end(stems),last)!=std::end(stems);
}

namespace {
// Productive dependent clauses after a fully typed polite inflection.
// Do not change the verb/copy head, negation, tense or modality. Only the
// connective itself is eligible; complete and unfinished valid endings
// remain protected. The caller has already witnessed the native lexical POS.
constexpr View kPoliteConnectorHeads[]={"ます","ました","ません","ませんでした"};
constexpr View kNominalConnectorHeads[]={"です","でした","でございます",
    "でございました","ではありません","ではありませんでした",
    "じゃありません","じゃありませんでした","ではないです",
    "ではなかったです","じゃないです","じゃなかったです",
    "である","であった","ではない","ではなかった","でない","でなかった"};
constexpr View kAdjectiveConnectorHeads[]={"です"};
constexpr View kNegativeConnectorHeads[]={"ない","なかった"};
constexpr View kDesireConnectorHeads[]={"たい","たかった","たくない","たくなかった"};
constexpr View kDependentConnectors[]={"ので","から","けれど","けれども","けど","けども","が","し"};
constexpr View kProtectedPoliteTails[]={"か","ね","よ","よね","でしょう","でしょうか","でしょうね"};
struct DependentRepair {
  bool protected_tail=false;
  std::optional<std::string> value;
  bool preview=false;
};
DependentRepair RepairPoliteConnector(View typed,View native_tail,
                                  std::span<const View> heads,
                                  bool plain=false) {
  DependentRepair result;
  if(!IsKana(typed)||typed!=native_tail)return result;
  View head;
  for(View candidate:heads)
    if(typed.starts_with(candidate)&&candidate.size()>head.size())head=candidate;
  if(head.empty()&&!plain)return result;
  const View tail=typed.substr(head.size());
  if(tail.empty()){result.protected_tail=true;return result;}
  for(const auto list:{std::span<const View>(kDependentConnectors),
                      std::span<const View>(kProtectedPoliteTails)})
    for(View suffix:list)
      if(tail==suffix||suffix.starts_with(tail)){
        result.protected_tail=true;return result;
      }
  Choice choice;
  for(View suffix:kDependentConnectors){
    if(suffix.size()<2*kKana)continue;
    bool repeated=false,swap=false,missing=false,dakuten=false;
    // Never remove a trailing repeated marker. Leave the original final
    // connector spelling intact for a physical repeat or internal omission.
    if(tail.size()==suffix.size()+kKana)
      for(size_t i=0;i+kKana<suffix.size();i+=kKana)
        repeated|=tail==std::string(suffix.substr(0,i+kKana))+
            std::string(suffix.substr(i,kKana))+std::string(suffix.substr(i+kKana));
    if(tail.size()+kKana==suffix.size())
      for(size_t i=kKana;i+kKana<suffix.size();i+=kKana)
        missing|=tail==std::string(suffix.substr(0,i))+std::string(suffix.substr(i+kKana));
    if(tail.size()==suffix.size())
      for(size_t i=0;i+kKana<suffix.size();i+=kKana){
        if(suffix.substr(i,kKana)==suffix.substr(i+kKana,kKana))continue;
        swap|=tail==std::string(suffix.substr(0,i))+std::string(suffix.substr(i+kKana,kKana))+
            std::string(suffix.substr(i,kKana))+std::string(suffix.substr(i+2*kKana));
      }
    // The independently witnessed connective is one of these exact
    // grammatical dakuten errors (not arbitrary voicing or substitution).
    dakuten=(suffix=="ので"&&tail=="のて")||
            (suffix=="けれど"&&tail=="けれと")||
            (suffix=="けれども"&&tail=="けれとも")||
            (suffix=="けど"&&tail=="けと")||
            (suffix=="けども"&&tail=="けとも");
    if(repeated||swap||missing||dakuten)
      choice.Offer(2,std::string(head)+std::string(suffix),true);
  }
  if(choice.ambiguous){result.protected_tail=true;return result;}
  if(!choice.surface.empty()){result.value=std::move(choice.surface);result.preview=!plain&&choice.ConfidentPreview();}
  return result;
}
}  // namespace

std::optional<std::string> RepairNativePoliteAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  const auto dependent=RepairPoliteConnector(typed,native_tail,kPoliteConnectorHeads);
  if(dependent.protected_tail||dependent.value){
    if(reversible_preview)*reversible_preview=dependent.preview;
    return dependent.value;
  }
  if(reversible_preview)*reversible_preview=false;
  if(!IsKana(typed)||typed!=native_tail||typed.size()<3*kKana)return std::nullopt;
  constexpr View endings[]={"ます","ました","ません","ませんでした","ましょう",
                           "ましょうか","ますか","ましたか","ませんか",
                           "ますでしょうか","ませんでしょうか"};
  for(View ending:endings)
    if(typed==ending||ending.starts_with(typed))return std::nullopt;
  Choice repair;
  for(View ending:endings) {
    // Single physical repetition of an existing kana, never append a
    // different ending, drop negation, or remove a final repeated marker.
    bool repeated=false;
    if(typed.size()==ending.size()+kKana) {
      for(size_t i=0;i+kKana<ending.size();i+=kKana) {
        if(typed==std::string(ending.substr(0,i+kKana)).append(
            ending.substr(i,kKana)).append(ending.substr(i+kKana)))repeated=true;
      }
    }
    const bool inside=typed.starts_with(ending.substr(0,2*kKana))&&
        typed.ends_with(ending.substr(ending.size()-2*kKana))&&
        EditCost(typed,ending,false)<=2&&IsReversibleLiveReadingEdit(typed,ending);
    if(repeated||inside||FixedAuxiliaryDakutenEdit(typed,ending))repair.Offer(2,std::string(ending),true);
    else if(FixedAuxiliaryCompoundEdit(typed,ending)||FixedAuxiliarySokuonEdit(typed,ending))repair.Offer(4,std::string(ending),false);
  }
  if(repair.ambiguous||repair.surface.empty())return std::nullopt;
  if(reversible_preview)*reversible_preview=repair.ConfidentPreview();
  return std::move(repair.surface);
}

// Native independent verb in a potential negative stem (mizenkei or
// ichidan stem). Require the actual unchanged native verb/content witness;
// spelling alone is not a grammatical boundary.
bool NativeNegativeVerbBoundary(const NativeTeUnit& unit) {
  if(!IsKana(unit.key)||unit.value.empty()||!unit.verb_left||
     !unit.verb_right||unit.te_right||unit.connective_right||
     unit.key!=unit.content_key||unit.value!=unit.content_value)return false;
  const View last=unit.key.substr(unit.key.size()-kKana);
  constexpr View endings[]={
    "か","が","さ","ざ","た","だ","な","は","ば","ま","ら","わ","こ",
    "い","き","ぎ","し","じ","ち","に","ひ","び","ぴ","み","り",
    "え","け","げ","せ","ぜ","て","で","ね","へ","べ","ぺ","め","れ"
  };
  return std::find(std::begin(endings),std::end(endings),last)!=std::end(endings);
}

namespace {
// Complete formal report constructions. Reuse the established anchored
// kana-only repair policy and the caller's actual independent lexical POS;
// exact/partial endings stay protected, ambiguous edits are rejected, and
// preview remains reversible and opt-in. Never infer a factual outcome.
template <size_t... N>
constexpr auto JoinFormalEndings(const View (&...sets)[N]){
  std::array<View,(N+...)> joined{};
  size_t at=0;
  auto add=[&](const auto& items){for(View value:items)joined[at++]=value;};
  (add(sets),...);
  return joined;
}
constexpr View kFormalCommon[]={
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_VIEW,"","")
    "ばあいにかぎり",
    "ばあいにのみ",
    "ばあいをのぞき",
    "ばあいをのぞいて",
    "ことをぜんていとして",
    "ことをじょうけんとして",
    "とかんがえられました",
    "とかんがえられます",
    "とすいそくされました",
    "とすいそくされます",
    "とだんていすることはできません",
    "とだんていできません",
    "とはいいきれません",
    "とはいえません",
    "とはかぎりません",
    "とはんだんすることはできません",
    "とみられました",
    "とみられます",
    "わけではありません",

    "ばあい","ばあいは","ばあいには",
    "ばあいも","かのうせいがあります","かのうせいがありません",
    "かのうせいがありますか","かのうせいがあるでしょうか","おそれがあります",
    "おそれがありません","おそれがありますか","おそれがあるでしょうか",
    // Exact completed report/action or observed timing; preserve modality.
    "さいに",
    "さいは",
    "さいには",
    "じてんで",
    "じてんでは",
    "ことをかくにんします",
    "ことをかくにんしました",
    "ことをかくにんしてください",
    "ことをかくにんしないでください",
    "ことをかくにんしません",
    "ことをかくにんしませんでした",
    "ことをかくにんしたいです",
    "ことをかくにんしますか",
    "ことをかくにんしましたか",
    "ことをほうこくします",
    "ことをほうこくしました",
    "ことをほうこくしてください",
    "ことをほうこくしないでください",
    "ことをほうこくしません",
    "ことをほうこくしませんでした",
    "ことをほうこくしたいです",
    "ことをほうこくしますか",
    "ことをほうこくしましたか",
    "ことをきょうゆうします",
    "ことをきょうゆうしました",
    "ことをきょうゆうしてください",
    "ことをきょうゆうしないでください",
    "ことをきょうゆうしません",
    "ことをきょうゆうしませんでした",
    "ことをきょうゆうしたいです",
    "ことをきょうゆうしますか",
    "ことをきょうゆうしましたか",
    "ことをせつめいします",
    "ことをせつめいしました",
    "ことをせつめいしてください",
    "ことをせつめいしないでください",
    "ことをせつめいしません",
    "ことをせつめいしませんでした",
    "ことをせつめいしたいです",
    "ことをせつめいしますか",
    "ことをせつめいしましたか",
    "かどうかをかくにんします",
    "かどうかをかくにんしました",
    "かどうかをかくにんしてください",
    "かどうかをかくにんしません",
    "かどうかをかくにんしませんでした",
    "かどうかをかくにんしないでください",
    "かどうかをかくにんしたいです",
    "かどうかをかくにんしますか",
    "かどうかをかくにんしましたか",
    "かどうかをちょうさします",
    "かどうかをちょうさしました",
    "かどうかをちょうさしてください",
    "かどうかをちょうさしません",
    "かどうかをちょうさしませんでした",
    "かどうかをちょうさしないでください",
    "かどうかをちょうさしたいです",
    "かどうかをちょうさしますか",
    "かどうかをちょうさしましたか",
    "かどうかをはんだんします",
    "かどうかをはんだんしました",
    "かどうかをはんだんしてください",
    "かどうかをはんだんしません",
    "かどうかをはんだんしませんでした",
    "かどうかをはんだんしないでください",
    "かどうかをはんだんしたいです",
    "かどうかをはんだんしますか",
    "かどうかをはんだんしましたか",
    "かどうかをけんしょうします",
    "かどうかをけんしょうしました",
    "かどうかをけんしょうしてください",
    "かどうかをけんしょうしません",
    "かどうかをけんしょうしませんでした",
    "かどうかをけんしょうしないでください",
    "かどうかをけんしょうしたいです",
    "かどうかをけんしょうしますか",
    "かどうかをけんしょうしましたか",
};
constexpr View kFormalPlanning[]={
    "よていです","よていでした","よていはありません",
    "みこみです","みこみでした","みこみはありません",
};
constexpr View kFormalVerbOnly[]={
    "ひつようがあります","ひつようがありません","ひつようがありますか",
    "ひつようがあるでしょうか","ことがひつようです","ことがひつようでした",
    "まえに","まえには",
    "ぜんえいぎょうび",
    "たびに",
    "ちょくぜん",
    "ちょくぜんに",
    "ちょくぜんまで",
    "とどうじに",
    "までのあいだ",
    "までのあいだに",
};
constexpr View kFormalPastOnly[]={
    "けっか","けっかをふまえ","けっかをふまえて",
    "けっかとして",
    "うえで","うえでは",
    "ちょくごから",
    "ちょくごに",
    "とどうじに",
    "よくえいぎょうび",
    "じょうたいがつづいていました",
    "じょうたいがつづいています",
    "ままのじょうたい",
    "ままのじょうたいで",
};
constexpr View kFormalState[]={
    "じょうたいがつづいていました",
    "じょうたいがつづいています",
    "ままのじょうたい",
    "ままのじょうたいで",
};
constexpr View kFormalNegative[]={
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_VIEW,"ない","ない")
    REKEY_PERCEPTION_SET(REKEY_PERCEPTION_VIEW,"なかった","なかった")
#undef REKEY_PERCEPTION_VIEW
#undef REKEY_PERCEPTION_TE
#undef REKEY_PERCEPTION_PAIR
#undef REKEY_PERCEPTION_SET
#undef REKEY_PERCEPTION_INFLECT
    "ないばあいにかぎり",
    "ないばあいにのみ",
    "ないばあいをのぞき",
    "ないばあいをのぞいて",
    "ないことをぜんていとして",
    "ないことをじょうけんとして",
    "なかったばあいにかぎり",
    "なかったばあいにのみ",
    "なかったばあいをのぞき",
    "なかったばあいをのぞいて",
    "なかったことをぜんていとして",
    "なかったことをじょうけんとして",
    "ないとかんがえられました",
    "ないとかんがえられます",
    "ないとすいそくされました",
    "ないとすいそくされます",
    "ないとだんていすることはできません",
    "ないとだんていできません",
    "ないとはいいきれません",
    "ないとはいえません",
    "ないとはかぎりません",
    "ないとはんだんすることはできません",
    "ないとみられました",
    "ないとみられます",
    "ないわけではありません",
    "なかったとかんがえられました",
    "なかったとかんがえられます",
    "なかったとすいそくされました",
    "なかったとすいそくされます",
    "なかったとだんていすることはできません",
    "なかったとだんていできません",
    "なかったとはいいきれません",
    "なかったとはいえません",
    "なかったとはかぎりません",
    "なかったとはんだんすることはできません",
    "なかったとみられました",
    "なかったとみられます",
    "なかったわけではありません",

    "ないじょうたいがつづいていました", "なかったじょうたいがつづいていました",
    "ないじょうたいがつづいています", "なかったじょうたいがつづいています",
    "ないままのじょうたい", "なかったままのじょうたい",
    "ないままのじょうたいで", "なかったままのじょうたいで",

    "ないばあい","ないばあいは","ないばあいには",
    "ないばあいも","ないかのうせいがあります","ないかのうせいがありません",
    "ないかのうせいがありますか","ないかのうせいがあるでしょうか","ないおそれがあります",
    "ないおそれがありません","ないおそれがありますか","ないおそれがあるでしょうか",
    "なかったばあい","なかったばあいは","なかったばあいには",
    "なかったばあいも","なかったかのうせいがあります","なかったかのうせいがありません",
    "なかったかのうせいがありますか","なかったかのうせいがあるでしょうか","なかったおそれがあります",
    "なかったおそれがありません","なかったおそれがありますか","なかったおそれがあるでしょうか",
    "ないよていです","ないよていでした","ないよていはありません",
    "ないみこみです","ないみこみでした","ないみこみはありません",
    "ないさいに", "なかったさいに",
    "ないさいは", "なかったさいは",
    "ないさいには", "なかったさいには",
    "ないじてんで", "なかったじてんで",
    "ないじてんでは", "なかったじてんでは",
    "ないことをかくにんします", "なかったことをかくにんします",
    "ないことをかくにんしました", "なかったことをかくにんしました",
    "ないことをかくにんしてください", "なかったことをかくにんしてください",
    "ないことをかくにんしないでください", "なかったことをかくにんしないでください",
    "ないことをかくにんしません", "なかったことをかくにんしません",
    "ないことをかくにんしませんでした", "なかったことをかくにんしませんでした",
    "ないことをかくにんしたいです", "なかったことをかくにんしたいです",
    "ないことをかくにんしますか", "なかったことをかくにんしますか",
    "ないことをかくにんしましたか", "なかったことをかくにんしましたか",
    "ないことをほうこくします", "なかったことをほうこくします",
    "ないことをほうこくしました", "なかったことをほうこくしました",
    "ないことをほうこくしてください", "なかったことをほうこくしてください",
    "ないことをほうこくしないでください", "なかったことをほうこくしないでください",
    "ないことをほうこくしません", "なかったことをほうこくしません",
    "ないことをほうこくしませんでした", "なかったことをほうこくしませんでした",
    "ないことをほうこくしたいです", "なかったことをほうこくしたいです",
    "ないことをほうこくしますか", "なかったことをほうこくしますか",
    "ないことをほうこくしましたか", "なかったことをほうこくしましたか",
    "ないことをきょうゆうします", "なかったことをきょうゆうします",
    "ないことをきょうゆうしました", "なかったことをきょうゆうしました",
    "ないことをきょうゆうしてください", "なかったことをきょうゆうしてください",
    "ないことをきょうゆうしないでください", "なかったことをきょうゆうしないでください",
    "ないことをきょうゆうしません", "なかったことをきょうゆうしません",
    "ないことをきょうゆうしませんでした", "なかったことをきょうゆうしませんでした",
    "ないことをきょうゆうしたいです", "なかったことをきょうゆうしたいです",
    "ないことをきょうゆうしますか", "なかったことをきょうゆうしますか",
    "ないことをきょうゆうしましたか", "なかったことをきょうゆうしましたか",
    "ないことをせつめいします", "なかったことをせつめいします",
    "ないことをせつめいしました", "なかったことをせつめいしました",
    "ないことをせつめいしてください", "なかったことをせつめいしてください",
    "ないことをせつめいしないでください", "なかったことをせつめいしないでください",
    "ないことをせつめいしません", "なかったことをせつめいしません",
    "ないことをせつめいしませんでした", "なかったことをせつめいしませんでした",
    "ないことをせつめいしたいです", "なかったことをせつめいしたいです",
    "ないことをせつめいしますか", "なかったことをせつめいしますか",
    "ないことをせつめいしましたか", "なかったことをせつめいしましたか",
    "ないかどうかをかくにんします", "なかったかどうかをかくにんします",
    "ないかどうかをかくにんしました", "なかったかどうかをかくにんしました",
    "ないかどうかをかくにんしてください", "なかったかどうかをかくにんしてください",
    "ないかどうかをかくにんしません", "なかったかどうかをかくにんしません",
    "ないかどうかをかくにんしませんでした", "なかったかどうかをかくにんしませんでした",
    "ないかどうかをかくにんしないでください", "なかったかどうかをかくにんしないでください",
    "ないかどうかをかくにんしたいです", "なかったかどうかをかくにんしたいです",
    "ないかどうかをかくにんしますか", "なかったかどうかをかくにんしますか",
    "ないかどうかをかくにんしましたか", "なかったかどうかをかくにんしましたか",
    "ないかどうかをちょうさします", "なかったかどうかをちょうさします",
    "ないかどうかをちょうさしました", "なかったかどうかをちょうさしました",
    "ないかどうかをちょうさしてください", "なかったかどうかをちょうさしてください",
    "ないかどうかをちょうさしません", "なかったかどうかをちょうさしません",
    "ないかどうかをちょうさしませんでした", "なかったかどうかをちょうさしませんでした",
    "ないかどうかをちょうさしないでください", "なかったかどうかをちょうさしないでください",
    "ないかどうかをちょうさしたいです", "なかったかどうかをちょうさしたいです",
    "ないかどうかをちょうさしますか", "なかったかどうかをちょうさしますか",
    "ないかどうかをちょうさしましたか", "なかったかどうかをちょうさしましたか",
    "ないかどうかをはんだんします", "なかったかどうかをはんだんします",
    "ないかどうかをはんだんしました", "なかったかどうかをはんだんしました",
    "ないかどうかをはんだんしてください", "なかったかどうかをはんだんしてください",
    "ないかどうかをはんだんしません", "なかったかどうかをはんだんしません",
    "ないかどうかをはんだんしませんでした", "なかったかどうかをはんだんしませんでした",
    "ないかどうかをはんだんしないでください", "なかったかどうかをはんだんしないでください",
    "ないかどうかをはんだんしたいです", "なかったかどうかをはんだんしたいです",
    "ないかどうかをはんだんしますか", "なかったかどうかをはんだんしますか",
    "ないかどうかをはんだんしましたか", "なかったかどうかをはんだんしましたか",
    "ないかどうかをけんしょうします", "なかったかどうかをけんしょうします",
    "ないかどうかをけんしょうしました", "なかったかどうかをけんしょうしました",
    "ないかどうかをけんしょうしてください", "なかったかどうかをけんしょうしてください",
    "ないかどうかをけんしょうしません", "なかったかどうかをけんしょうしません",
    "ないかどうかをけんしょうしませんでした", "なかったかどうかをけんしょうしませんでした",
    "ないかどうかをけんしょうしないでください", "なかったかどうかをけんしょうしないでください",
    "ないかどうかをけんしょうしたいです", "なかったかどうかをけんしょうしたいです",
    "ないかどうかをけんしょうしますか", "なかったかどうかをけんしょうしますか",
    "ないかどうかをけんしょうしましたか", "なかったかどうかをけんしょうしましたか",
};

std::optional<std::string> RepairNativeAnchoredAuxiliary(
    View typed, View native_tail, std::span<const View> endings,
    bool* reversible_preview) {
  if(reversible_preview)*reversible_preview=false;
  if(!IsKana(typed)||typed!=native_tail||typed.size()<3*kKana)return std::nullopt;
  for(View ending:endings)
    if(typed==ending||ending.starts_with(typed))return std::nullopt;
  Choice repair;
  for(View ending:endings){
    if(IsPerceptionEnding(ending)){
      if(PerceptionEdit(typed,ending))repair.Offer(2,std::string(ending),true);
      continue;
    }
    bool repeat=false,internal=false;
    if(typed.size()==ending.size()+kKana){
      for(size_t i=0;i+kKana<ending.size();i+=kKana){
        if(typed==std::string(ending.substr(0,i+kKana)).append(
            ending.substr(i,kKana)).append(ending.substr(i+kKana))){
          repeat=true;
          internal|=i>0;
        }
      }
    }
    const bool inside=ending.size()>=5*kKana&&
      typed.starts_with(ending.substr(0,2*kKana))&&
      typed.ends_with(ending.substr(ending.size()-2*kKana))&&
      EditCost(typed,ending,false)<=2&&IsReversibleLiveReadingEdit(typed,ending);
    const bool dakuten=FixedAuxiliaryDakutenEdit(typed,ending);
    const bool early_swap=FixedAuxiliaryEarlySwap(typed,ending);
    const bool repeated_opening=FixedAuxiliaryRepeatedOpening(typed,ending);
    if(repeat||inside||dakuten||early_swap||repeated_opening){
      // Short or first-kana repetitions are explicit-only. Do not silently
      // rewrite a minimal or incomplete ending during live input.
      const bool preview=(internal&&ending.size()>=4*kKana)||inside||dakuten||early_swap||repeated_opening;
      repair.Offer(2,std::string(ending),preview);
    }else if(FixedAuxiliaryCompoundEdit(typed,ending)||FixedAuxiliarySokuonEdit(typed,ending)){
      repair.Offer(4,std::string(ending),false);
    }
  }
  // Preserve established repairs first. A completed long auxiliary may
  // also lose its second or penultimate kana. Require the opposite five
  // kana unchanged, leave first/last omissions alone, and never auto-preview.
  // Perception phrases retain their stricter dedicated policy.
  if(!repair.ambiguous&&repair.surface.empty()){
    for(View ending:endings){
      if(IsPerceptionEnding(ending)||ending.size()<7*kKana||
         ending.size()!=typed.size()+kKana)continue;
      const size_t near_edge[]={kKana,ending.size()-2*kKana};
      for(const size_t at:near_edge){
        if(typed.substr(0,at)==ending.substr(0,at)&&
           typed.substr(at)==ending.substr(at+kKana)){
          repair.Offer(3,std::string(ending),false);
          break;
        }
      }
    }
  }
  if(repair.ambiguous||repair.surface.empty())return std::nullopt;
  if(reversible_preview)*reversible_preview=repair.ConfidentPreview();
  return std::move(repair.surface);
}
}  // namespace

std::optional<std::string> RepairNativeNegativeAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  const auto dependent=RepairPoliteConnector(typed,native_tail,kNegativeConnectorHeads);
  if(dependent.protected_tail||dependent.value){
    if(reversible_preview)*reversible_preview=dependent.preview;
    return dependent.value;
  }
  constexpr View endings[]={
    "ない","ないで","なくて","なくても","なかった","なかったら",
    "なければ","ないと","ないように","ないでください","ないでくださいませ",
    "ないです","なかったです","ないでしょうか","なかったでしょうか",
    "なければなりません","なくてはいけません","なくてもいいです",
  };
  const auto combined=JoinFormalEndings(endings,kFormalNegative);
  return RepairNativeAnchoredAuxiliary(typed,native_tail,combined,reversible_preview);
}

std::optional<std::string> RepairNativeDesireAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  const auto dependent=RepairPoliteConnector(typed,native_tail,kDesireConnectorHeads);
  if(dependent.protected_tail||dependent.value){
    if(reversible_preview)*reversible_preview=dependent.preview;
    return dependent.value;
  }
  constexpr View endings[]={
    "たい","たかった","たくない","たくなかった","たくて","たければ",
    "たいです","たかったです","たくないです","たくなかったです",
    "たくありません","たくありませんでした","たいのですが",
    "たいとおもいます","たいとおもっています","たいとおもっております",
    "たくないとおもいます","たかったとおもいます","たくても",
    "たいですか","たかったですか","たくないですか",
  };
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

// Unlike general lexical correction, this requires a witnessed native
// content noun and a completed connective. A repeated internal kana or
// one specifically vetted missing dakuten/sokuon spelling can be repaired.
// Correct/unfinished alternates stay protected; never infer a lexical head.
std::optional<std::string> RepairNativeNounReportConnector(
    View typed,View native_tail,bool* reversible_preview){
  if(reversible_preview)*reversible_preview=false;
  if(typed!=native_tail||!IsKana(typed)||typed.size()<3*kKana||typed.size()>144)return std::nullopt;
  constexpr View forms[]={
    "により","によって","によりまして","において","における","について","につきまして",
    "につきましては","にかんして","にかんする","にたいして","にたいする",
    "にともない","にともなって","にもとづき","にもとづいて","にしたがい","にしたがって",
    "におうじて","にあわせて","のため","のために","のとおり",
    "をふまえ","をふまえて","をつうじて","をふくめ","をふくめて","をのぞき","をのぞいて",
    "をたいしょうとして","のいっかんとして","のかんてんから","のはんいないで",
    "のじょうきょうにおうじて","にさきだち","にくわえて","とくらべて","とのひかく",
    "にむけて",
    "にきいんして",
    "にきいんする",
    "をりゆうとして",
    "をもとにして",
    "のゆうむにかかわらず",
    "にかかわらず",
    "にかぎって",
    "にかぎらず",
    "だけではなく",
    "をちゅうしんとして",
    "をこうりょして",
    "とへいこうして",
    "のけっかをうけて",
    "にあたって",
    "にさいして",
    "をきてんとして",
    "をぜんていとして",
    "をじょうけんとして",
  };
  // Neighboring forms protect exact/unfinished readings but are not
  // themselves added as repair targets.
  constexpr View protected_neighbors[]={
    "にむけ","にむけた","にきいんした","にかかわる","にかかわり","にかかわらない",
    "にかぎり","にかぎる","にかぎらない","だけではない","をこうりょする",
    "とへいこうする","にあたり","にあたる","にさいする","をぜんていとする","をじょうけんとする",
  };
  for(View form:protected_neighbors)if(typed==form||form.starts_with(typed))return std::nullopt;
  for(View form:forms)if(typed==form||form.starts_with(typed))return std::nullopt;
  std::optional<std::string> answer;
  bool preview=false;
  auto offer=[&](View form,bool safe){
    if(answer&&*answer!=form)return false;
    if(answer)preview=preview&&safe;
    else{answer=std::string(form);preview=safe;}
    return true;
  };
  // Fixed readings only; no fuzzy dictionary edit or lexical substitution.
  // In particular, do not turn ordinary 「にしたかい」 into に従い or
  // 「のいかんとして」 into 一環として; both can have another reading.
  struct Fixed {View typed,target;bool safe;};
  constexpr Fixed fixed[]={
    {"によて","によって",false},{"によつて","によって",false},
    {"にともなて","にともなって",false},{"にともなつて","にともなって",false},
    {"にしたがて","にしたがって",false},{"にしたがつて","にしたがって",false},
    {"のいつかんとして","のいっかんとして",false},
    {"にもとつき","にもとづき",false},{"にもとついて","にもとづいて",true},
    {"にしたかって","にしたがって",true},
    {"におうして","におうじて",false},{"をつうして","をつうじて",false},
    {"をのそき","をのぞき",false},{"をのそいて","をのぞいて",true},
    {"にさきたち","にさきだち",false},{"とくらへて","とくらべて",false},
    {"のじょうきょうにおうして","のじょうきょうにおうじて",false},
  };
  for(const auto& item:fixed)if(typed==item.typed&&!offer(item.target,item.safe))return std::nullopt;
  for(View form:forms){
    if(typed.size()!=form.size()+kKana)continue;
    for(size_t at=kKana;at+kKana<form.size();at+=kKana){
      if(typed!=std::string(form.substr(0,at+kKana)).append(form.substr(at,kKana)).append(form.substr(at+kKana)))continue;
      if(!offer(form,form.size()>=4*kKana&&IsReversibleLiveReadingEdit(typed,form)))return std::nullopt;
    }
  }
  // Complete, longer report connectors also tolerate an exact internal
  // missing kana or adjacent transposition. Preserve at least two
  // unchanged kana on both sides; exact/unfinished variants were rejected
  // above. Vetted older fixes take precedence, and a new collision fails
  // closed. Missing kana are explicit-only; a uniquely witnessed internal
  // swap is eligible for the established reversible preview policy.
  if(!answer){
    for(View form:forms){
      if(form.size()<6*kKana||!IsReversibleLiveReadingEdit(typed,form))continue;
      if(typed.size()+kKana==form.size()){
        for(size_t at=2*kKana;at+3*kKana<=form.size();at+=kKana){
          if(typed==std::string(form.substr(0,at))+std::string(form.substr(at+kKana))&&
             !offer(form,false))return std::nullopt;
        }
      }else if(typed.size()==form.size()){
        for(size_t at=2*kKana;at+4*kKana<=form.size();at+=kKana){
          if(form.substr(at,kKana)==form.substr(at+kKana,kKana))continue;
          if(typed==std::string(form.substr(0,at))+std::string(form.substr(at+kKana,kKana))+
                    std::string(form.substr(at,kKana))+std::string(form.substr(at+2*kKana))&&
             !offer(form,true))return std::nullopt;
        }
      }
    }
  }
  if(answer&&reversible_preview)*reversible_preview=preview;
  return answer;
}

// Only unchanged native lexical noun/adjectival units are eligible; a
// nominal POS witness is required on both ends. Do not consume particles.
bool NativeCopulaBoundary(const NativeTeUnit& unit, bool nominal_left,
                         bool nominal_right) {
  return nominal_left && nominal_right && IsKana(unit.key) &&
      !unit.value.empty() && unit.key==unit.content_key &&
      unit.value==unit.content_value;
}

std::optional<std::string> RepairNativeCopulaAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  const auto dependent=RepairPoliteConnector(typed,native_tail,kNominalConnectorHeads);
  if(dependent.protected_tail||dependent.value){
    if(reversible_preview)*reversible_preview=dependent.preview;
    return dependent.value;
  }
  constexpr View endings[]={
    "です","でした","ですか","でしたか","ですね","ですよね",
    "でしょう","でしょうか","でしょうね","でございます",
    "でございました","でございますか","ではありません",
    "ではありませんでした","ではありませんか","ではないです",
    "ではなかったです","ではないでしょうか","ではなかったでしょうか",
    "じゃありません","じゃありませんでした","じゃないです",
    "じゃなかったです","じゃないでしょうか","じゃなかったでしょうか",
    // Plain/formal nominal clauses: do not convert tense, negation,
    // speculation or a valid partial. A complete lexical POS boundary is
    // independently checked by the native caller.
    "である","であり","であった","であって","であっても","であれば","であれ",
    "であろう","であろうか","でありながら","でありました","であります",
    "であるため","であったため","であることから","であったことから",
    "であること","であったこと","であることを","であったことを",
    "であることが","であったことが","であると","であったと",
    "であるという","であったという","であるということ","であったということ",
    "であるか","であるかどうか","であるとは","であるなら","であるならば",
    "であったか","であったかどうか","であったなら","であったならば",
    "であるとおもいます","であるとかんがえます",
    "ではない","ではなかった","ではなく","ではなくて","ではなくても",
    "ではなければ","ではないか","ではなかったか","ではないため","ではなかったため",
    "ではないこと","ではないことから","ではなかったことから",
    "ではないと","ではなかったと","ではないという","ではないかどうか",
    "でない","でなかった","でなく","でなくて","でなくても","でなければ",
    "でないため","でなかったため","でないこと","でないことから","でないか",
    "じゃない","じゃなかった","じゃなく","じゃなくて","じゃなくても",
  };
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

// The caller verifies both native POS ends are independent dictionary-form
// verbs. The lexical head must be complete and unchanged in the native top.
bool NativeTerminalVerbBoundary(const NativeTeUnit& unit) {
  if(!IsKana(unit.key)||unit.value.empty()||!unit.verb_left||
     !unit.verb_right||unit.te_right||unit.connective_right||
     unit.key!=unit.content_key||unit.value!=unit.content_value)return false;
  const View suffix=unit.key.substr(unit.key.size()-kKana);
  constexpr View terminal[]={"う","く","ぐ","す","つ","ぬ","ぶ","む","る"};
  return std::find(std::begin(terminal),std::end(terminal),suffix)!=std::end(terminal);
}

std::optional<std::string> RepairNativeTerminalClause(
    View typed,View native_tail,bool* reversible_preview) {
  constexpr View endings[]={
    "ようにします","ようにしました","ようにしてください",
    "ようにしていただけますか","ようにしていただけませんか",
    "ようにしています","ようにしていました","ようにしております",
    "ようにしておきます","ようにしておいてください",
    "ことにします","ことにしました","ことになります","ことになりました",
    "ことができます","ことができました","ことができません",
    "ことができませんでした","ことができるでしょうか","ことはできますか",
    "ことはありません","ことはありませんでした","ことがあります",
    "ことがありました","こともあります","こともありません",
    "までおまちください","までおまちいただけますか",
  };
  const auto combined=JoinFormalEndings(endings,kFormalCommon,kFormalPlanning,kFormalVerbOnly);
  return RepairNativeAnchoredAuxiliary(typed,native_tail,combined,reversible_preview);
}

// No adjective inference from spelling alone. The whole native lexical
// candidate must be unchanged and both endpoints must prove the dictionary form.
// -ku is a distinct native adjective inflection. Spelling alone cannot
// distinguish the continuative of a verb or the end of a noun.
bool NativeAdjectiveKuBoundary(const NativeTeUnit& unit,bool adjective_left,bool adjective_right){
  return adjective_left&&adjective_right&&IsKana(unit.key)&&unit.key.size()>=2*kKana&&
      unit.key.ends_with("く")&&unit.value.size()>kKana&&unit.value.ends_with("く")&&
      unit.key==unit.content_key&&unit.value==unit.content_value;
}

std::optional<std::string> RepairNativeAdjectiveKu(View typed,View native_tail,bool* reversible_preview){
  if(reversible_preview)*reversible_preview=false;
  if(typed!=native_tail||!IsKana(typed))return std::nullopt;
  constexpr View heads[]={"ない","なかった","ありません","ありませんでした",
    "なります","なりました","なりません","なりませんでした"};
  const auto dependent=RepairPoliteConnector(typed,native_tail,heads);
  if(dependent.protected_tail||dependent.value){
    if(reversible_preview)*reversible_preview=dependent.preview;return dependent.value;
  }
  // Include complete valid neighboring forms to protect questions,
  // negation, conjunction and partial compositions from forced repairs.
  constexpr View endings[]={
    "ない","ないです","ないですか","ないでしょうか","ないですね","ないか","ないよ",
    "ないので","ないのですが","ないけれど","ないから","ないため","ないばあい",
    "なかった","なかったです","なかったですか","なかったでしょうか","なかったので",
    "なかったのですが","なかったため","なかったばあい","なかったら","なかったか",
    "なくて","なくても","なくない","なくなかった","なくなって","なくなりました",
    "なくなります","なければ","ならない","ならなかった","ならないです",
    "ありません","ありませんか","ありませんでした","ありませんでしたか",
    "ありませんでしょうか","ありませんので","ありませんでしたので",
    "なる","なれば","なりそう","なりそうです","なります","なりました",
    "なりません","なりませんでした","なりますか","なりましたか","なりませんか",
    "なりますので","なりましたので","なりませんので","なって","なっています",
    "なっていました","なっていません","なっていませんでした","なってしまいました",
    "なるでしょうか","なっているでしょうか","なっていないでしょうか",
    "て","ても","ては","てよい","ていい","てよかった","てよかったです",
    "てこまります","てこまりました","てこまっています","てすみません",
    "てもうしわけありません","てもうしわけありませんでした",
    // Completed formal continuations of the observed adjective head.
    "ないばあい",
    "ないばあいは",
    "ないばあいには",
    "ないとかんがえられました",
    "ないとかんがえられます",
    "ないとすいそくされました",
    "ないとすいそくされます",
    "ないとだんていすることはできません",
    "ないとだんていできません",
    "ないとはいいきれません",
    "ないとはいえません",
    "ないとはかぎりません",
    "ないとはんだんすることはできません",
    "ないとみられました",
    "ないとみられます",
    "ないわけではありません",
    "なかったとかんがえられました",
    "なかったとかんがえられます",
    "なかったとすいそくされました",
    "なかったとすいそくされます",
    "なかったとだんていすることはできません",
    "なかったとだんていできません",
    "なかったとはいいきれません",
    "なかったとはいえません",
    "なかったとはかぎりません",
    "なかったとはんだんすることはできません",
    "なかったとみられました",
    "なかったとみられます",
    "なかったわけではありません",
    "なるとかんがえられました",
    "なるとかんがえられます",
    "なるとすいそくされました",
    "なるとすいそくされます",
    "なるとだんていすることはできません",
    "なるとだんていできません",
    "なるとはいいきれません",
    "なるとはいえません",
    "なるとはかぎりません",
    "なるとはんだんすることはできません",
    "なるとみられました",
    "なるとみられます",
    "なるわけではありません",
    "なったとかんがえられました",
    "なったとかんがえられます",
    "なったとすいそくされました",
    "なったとすいそくされます",
    "なったとだんていすることはできません",
    "なったとだんていできません",
    "なったとはいいきれません",
    "なったとはいえません",
    "なったとはかぎりません",
    "なったとはんだんすることはできません",
    "なったとみられました",
    "なったとみられます",
    "なったわけではありません",
    "ないかのうせいがあります",
    "ないかのうせいがありますか",
    "ないかのうせいがありません",
    "ないおそれがあります",
    "ないおそれがありますか",
    "ないさいに",
    "ないさいには",
    "ないじてんで",
    "ないことをかくにんします",
    "ないことをかくにんしました",
    "ないことをかくにんしてください",
    "ないことをほうこくします",
    "ないことをほうこくしました",
    "ないことをきょうゆうします",
    "ないことをきょうゆうしました",
    "ないことをせつめいします",
    "ないことをせつめいしました",
    "なかったばあい",
    "なかったばあいは",
    "なかったばあいには",
    "なかったかのうせいがあります",
    "なかったかのうせいがありますか",
    "なかったかのうせいがありません",
    "なかったおそれがあります",
    "なかったおそれがありますか",
    "なかったさいに",
    "なかったさいには",
    "なかったじてんで",
    "なかったことをかくにんします",
    "なかったことをかくにんしました",
    "なかったことをかくにんしてください",
    "なかったことをほうこくします",
    "なかったことをほうこくしました",
    "なかったことをきょうゆうします",
    "なかったことをきょうゆうしました",
    "なかったことをせつめいします",
    "なかったことをせつめいしました",
    "なるばあい",
    "なるばあいは",
    "なるばあいには",
    "なるかのうせいがあります",
    "なるかのうせいがありますか",
    "なるかのうせいがありません",
    "なるおそれがあります",
    "なるおそれがありますか",
    "なるさいに",
    "なるさいには",
    "なるじてんで",
    "なることをかくにんします",
    "なることをかくにんしました",
    "なることをかくにんしてください",
    "なることをほうこくします",
    "なることをほうこくしました",
    "なることをきょうゆうします",
    "なることをきょうゆうしました",
    "なることをせつめいします",
    "なることをせつめいしました",
    "なったばあい",
    "なったばあいは",
    "なったばあいには",
    "なったかのうせいがあります",
    "なったかのうせいがありますか",
    "なったかのうせいがありません",
    "なったおそれがあります",
    "なったおそれがありますか",
    "なったさいに",
    "なったさいには",
    "なったじてんで",
    "なったことをかくにんします",
    "なったことをかくにんしました",
    "なったことをかくにんしてください",
    "なったことをほうこくします",
    "なったことをほうこくしました",
    "なったことをきょうゆうします",
    "なったことをきょうゆうしました",
    "なったことをせつめいします",
    "なったことをせつめいしました",
    "ないかどうかをかくにんします",
    "ないかどうかをかくにんしました",
    "ないかどうかをかくにんしてください",
    "ないかどうかをかくにんしません",
    "ないかどうかをかくにんしませんでした",
    "ないかどうかをかくにんしないでください",
    "ないかどうかをかくにんしたいです",
    "ないかどうかをかくにんしますか",
    "ないかどうかをかくにんしましたか",
    "ないかどうかをちょうさします",
    "ないかどうかをちょうさしました",
    "ないかどうかをちょうさしてください",
    "ないかどうかをちょうさしません",
    "ないかどうかをちょうさしませんでした",
    "ないかどうかをちょうさしないでください",
    "ないかどうかをちょうさしたいです",
    "ないかどうかをちょうさしますか",
    "ないかどうかをちょうさしましたか",
    "ないかどうかをはんだんします",
    "ないかどうかをはんだんしました",
    "ないかどうかをはんだんしてください",
    "ないかどうかをはんだんしません",
    "ないかどうかをはんだんしませんでした",
    "ないかどうかをはんだんしないでください",
    "ないかどうかをはんだんしたいです",
    "ないかどうかをはんだんしますか",
    "ないかどうかをはんだんしましたか",
    "ないかどうかをけんしょうします",
    "ないかどうかをけんしょうしました",
    "ないかどうかをけんしょうしてください",
    "ないかどうかをけんしょうしません",
    "ないかどうかをけんしょうしませんでした",
    "ないかどうかをけんしょうしないでください",
    "ないかどうかをけんしょうしたいです",
    "ないかどうかをけんしょうしますか",
    "ないかどうかをけんしょうしましたか",
    "なかったかどうかをかくにんします",
    "なかったかどうかをかくにんしました",
    "なかったかどうかをかくにんしてください",
    "なかったかどうかをかくにんしません",
    "なかったかどうかをかくにんしませんでした",
    "なかったかどうかをかくにんしないでください",
    "なかったかどうかをかくにんしたいです",
    "なかったかどうかをかくにんしますか",
    "なかったかどうかをかくにんしましたか",
    "なかったかどうかをちょうさします",
    "なかったかどうかをちょうさしました",
    "なかったかどうかをちょうさしてください",
    "なかったかどうかをちょうさしません",
    "なかったかどうかをちょうさしませんでした",
    "なかったかどうかをちょうさしないでください",
    "なかったかどうかをちょうさしたいです",
    "なかったかどうかをちょうさしますか",
    "なかったかどうかをちょうさしましたか",
    "なかったかどうかをはんだんします",
    "なかったかどうかをはんだんしました",
    "なかったかどうかをはんだんしてください",
    "なかったかどうかをはんだんしません",
    "なかったかどうかをはんだんしませんでした",
    "なかったかどうかをはんだんしないでください",
    "なかったかどうかをはんだんしたいです",
    "なかったかどうかをはんだんしますか",
    "なかったかどうかをはんだんしましたか",
    "なかったかどうかをけんしょうします",
    "なかったかどうかをけんしょうしました",
    "なかったかどうかをけんしょうしてください",
    "なかったかどうかをけんしょうしません",
    "なかったかどうかをけんしょうしませんでした",
    "なかったかどうかをけんしょうしないでください",
    "なかったかどうかをけんしょうしたいです",
    "なかったかどうかをけんしょうしますか",
    "なかったかどうかをけんしょうしましたか",
    "なるかどうかをかくにんします",
    "なるかどうかをかくにんしました",
    "なるかどうかをかくにんしてください",
    "なるかどうかをかくにんしません",
    "なるかどうかをかくにんしませんでした",
    "なるかどうかをかくにんしないでください",
    "なるかどうかをかくにんしたいです",
    "なるかどうかをかくにんしますか",
    "なるかどうかをかくにんしましたか",
    "なるかどうかをちょうさします",
    "なるかどうかをちょうさしました",
    "なるかどうかをちょうさしてください",
    "なるかどうかをちょうさしません",
    "なるかどうかをちょうさしませんでした",
    "なるかどうかをちょうさしないでください",
    "なるかどうかをちょうさしたいです",
    "なるかどうかをちょうさしますか",
    "なるかどうかをちょうさしましたか",
    "なるかどうかをはんだんします",
    "なるかどうかをはんだんしました",
    "なるかどうかをはんだんしてください",
    "なるかどうかをはんだんしません",
    "なるかどうかをはんだんしませんでした",
    "なるかどうかをはんだんしないでください",
    "なるかどうかをはんだんしたいです",
    "なるかどうかをはんだんしますか",
    "なるかどうかをはんだんしましたか",
    "なるかどうかをけんしょうします",
    "なるかどうかをけんしょうしました",
    "なるかどうかをけんしょうしてください",
    "なるかどうかをけんしょうしません",
    "なるかどうかをけんしょうしませんでした",
    "なるかどうかをけんしょうしないでください",
    "なるかどうかをけんしょうしたいです",
    "なるかどうかをけんしょうしますか",
    "なるかどうかをけんしょうしましたか",
    "なったかどうかをかくにんします",
    "なったかどうかをかくにんしました",
    "なったかどうかをかくにんしてください",
    "なったかどうかをかくにんしません",
    "なったかどうかをかくにんしませんでした",
    "なったかどうかをかくにんしないでください",
    "なったかどうかをかくにんしたいです",
    "なったかどうかをかくにんしますか",
    "なったかどうかをかくにんしましたか",
    "なったかどうかをちょうさします",
    "なったかどうかをちょうさしました",
    "なったかどうかをちょうさしてください",
    "なったかどうかをちょうさしません",
    "なったかどうかをちょうさしませんでした",
    "なったかどうかをちょうさしないでください",
    "なったかどうかをちょうさしたいです",
    "なったかどうかをちょうさしますか",
    "なったかどうかをちょうさしましたか",
    "なったかどうかをはんだんします",
    "なったかどうかをはんだんしました",
    "なったかどうかをはんだんしてください",
    "なったかどうかをはんだんしません",
    "なったかどうかをはんだんしませんでした",
    "なったかどうかをはんだんしないでください",
    "なったかどうかをはんだんしたいです",
    "なったかどうかをはんだんしますか",
    "なったかどうかをはんだんしましたか",
    "なったかどうかをけんしょうします",
    "なったかどうかをけんしょうしました",
    "なったかどうかをけんしょうしてください",
    "なったかどうかをけんしょうしません",
    "なったかどうかをけんしょうしませんでした",
    "なったかどうかをけんしょうしないでください",
    "なったかどうかをけんしょうしたいです",
    "なったかどうかをけんしょうしますか",
    "なったかどうかをけんしょうしましたか",
    "ないばあいにかぎり",
    "ないばあいにのみ",
    "ないばあいをのぞき",
    "ないばあいをのぞいて",
    "ないことをぜんていとして",
    "ないことをじょうけんとして",
    "なかったばあいにかぎり",
    "なかったばあいにのみ",
    "なかったばあいをのぞき",
    "なかったばあいをのぞいて",
    "なかったことをぜんていとして",
    "なかったことをじょうけんとして",
    "なるばあいにかぎり",
    "なるばあいにのみ",
    "なるばあいをのぞき",
    "なるばあいをのぞいて",
    "なることをぜんていとして",
    "なることをじょうけんとして",
    "なったばあいにかぎり",
    "なったばあいにのみ",
    "なったばあいをのぞき",
    "なったばあいをのぞいて",
    "なったことをぜんていとして",
    "なったことをじょうけんとして",
    "ないじょうたいがつづいていました",
    "ないじょうたいがつづいています",
    "ないままのじょうたい",
    "ないままのじょうたいで",
    "なかったじょうたいがつづいていました",
    "なかったじょうたいがつづいています",
    "なかったままのじょうたい",
    "なかったままのじょうたいで",
    "なったじょうたいがつづいていました",
    "なったじょうたいがつづいています",
    "なったままのじょうたい",
    "なったままのじょうたいで",
    "なるため",
    "なったため",
    "なくてもよいです",
    "なくてもよいでしょうか",
    "なくてもかまいません",
    "なくなったので",
    "なくなったのですが",
    "ならないほうがよいです",
    "ならないほうがよいでしょうか",
  };
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

bool NativeTerminalAdjectiveBoundary(const NativeTeUnit& unit,
                                     bool adjective_left, bool adjective_right) {
  return adjective_left && adjective_right && IsKana(unit.key) &&
      !unit.value.empty() && unit.key.ends_with("い") &&
      unit.key==unit.content_key && unit.value==unit.content_value &&
      !unit.te_right && !unit.connective_right;
}

namespace {
constexpr View kJudgementEndings[]={
    "とおもいます","とおもいました","とおもっています","とおもっていました",
    "とおもっております","とおもわれます","とおもわれました",
    "とはおもいません","とはおもいませんでした","とおもいませんか",
    "かもしれません","かもしれませんでした","かもしれないです",
    "かもしれないでしょうか",
    "のではないでしょうか","のではなかったでしょうか","のではありませんか",
    "のではないかとおもいます","のではないかとおもいました",
    "のでしょうか","のですか","のですけれど","のですが",
    "のなら","のであれば","のならば",
    "ときいています","ときいていました","ときいております",
    "といわれています","といわれていました","といわれております",
  };
}  // namespace

std::optional<std::string> RepairNativeJudgementClause(
    View typed, View native_tail, bool adjective, bool* reversible_preview) {
  if(adjective){
    const auto dependent=RepairPoliteConnector(typed,native_tail,kAdjectiveConnectorHeads);
    if(dependent.protected_tail||dependent.value){
      if(reversible_preview)*reversible_preview=dependent.preview;
      return dependent.value;
    }
  }
  // A dictionary-form verb/adjective can take the bare connector.
  // This branch has no independently typed inflection, so all repairs
  // remain explicit candidates (never a live automatic overlay).
  const auto plain=RepairPoliteConnector(typed,native_tail,{},true);
  if(plain.protected_tail||plain.value){
    if(reversible_preview)*reversible_preview=false;
    return plain.value;
  }
  constexpr View adjective_endings[]={
    "です","ですか","ですね","ですよね","でしょう","でしょうか",
    "でしょうね","ですので","ですけれど","ですが","ですから",
    "のです","のですね","のでしょう","のだとおもいます",
  };
  if (!adjective) {
    const auto combined=JoinFormalEndings(kJudgementEndings,kFormalCommon);
    return RepairNativeAnchoredAuxiliary(typed,native_tail,combined,reversible_preview);
  }
  // A single combined offer set: complete/partial exact endings protect the
  // typed text and multiple possible meanings cause no automatic repair.
  const auto endings=JoinFormalEndings(kJudgementEndings,adjective_endings,kFormalCommon,kFormalState);
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

bool NativePastBoundary(const NativeTeUnit& current,const NativeTeUnit* before,
                        bool left_stem,bool left_marker,bool right_marker,
                        bool before_stem) {
  if(!right_marker||!IsKana(current.key)||current.value.empty())return false;
  const View suffix=current.key.substr(current.key.size()-kKana);
  if((suffix!="た"&&suffix!="だ")||!current.value.ends_with(suffix))return false;
  if(current.key==suffix){
    return left_marker&&before_stem&&before&&current.value==suffix&&
      IsKana(before->key)&&!before->value.empty()&&
      before->key==before->content_key&&before->value==before->content_value;
  }
  if(!left_stem||current.value.size()<=kKana)return false;
  // Either the native content includes the whole predicate or the unchanged
  // lexical portion is exactly followed by the witnessed past suffix.
  return (current.content_key==current.key&&current.content_value==current.value)||
      (!current.content_key.empty()&&!current.content_value.empty()&&
       current.key==std::string(current.content_key).append(suffix)&&
       current.value==std::string(current.content_value).append(suffix));
}

std::optional<std::string> RepairNativePastClause(
    View typed,View native_tail,bool* reversible_preview) {
  // The complete native past/aspect expression is already witnessed.
  // Only an exact malformed connector can be offered, explicitly.
  const auto plain=RepairPoliteConnector(typed,native_tail,{},true);
  if(plain.protected_tail||plain.value){
    if(reversible_preview)*reversible_preview=false;
    return plain.value;
  }
  constexpr View past_endings[]={
    "ことがあります","ことがありました","ことはありません",
    "ことはありませんでした","こともあります","こともありました",
    "ことがあるでしょうか","ことがありますか","ことはありますか",
    "ばかりです","ばかりなのですが","ばかりでした","ばかりでしょうか",
    "ほうがいいです","ほうがよいです","ほうがいいでしょうか",
    "ほうがよいでしょうか","ほうがよかったです","ほうがいいとおもいます",
    "あとで","あとに","あとなら","あとでも","うえで",
    "ときに","ときは","ときには","ときも",
  };
  const auto endings=JoinFormalEndings(kJudgementEndings,past_endings,kFormalCommon,kFormalPastOnly);
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

bool NativeAspectBoundary(const NativeTeUnit& current,bool left_aux,bool right_aux,
                          bool left_stem,bool previous_te,bool previous_stem) {
  if(!right_aux||!IsKana(current.key)||current.value.empty())return false;
  constexpr std::pair<View,View> suffixes[]={
    {"いる","いる"},{"おる","おる"},{"ある","ある"},{"おく","おく"},
    {"しまう","しまう"},{"みる","みる"},{"くる","くる"},{"くる","来る"},
    {"いく","いく"},{"いく","行く"},{"いただく","いただく"},{"いただく","頂く"},
    {"もらう","もらう"},{"くれる","くれる"},{"あげる","あげる"},{"てる","てる"},
  };
  for(const auto& [reading,surface]:suffixes){
    if(!current.key.ends_with(reading)||!current.value.ends_with(surface))continue;
    if(current.key==reading){
      if(left_aux&&(previous_te||(reading=="てる"&&previous_stem))&&
         current.value==surface&&current.key==current.content_key&&
         current.value==current.content_value)return true;
      continue;
    }
    if(!left_stem)continue;
    const View k=current.key.substr(0,current.key.size()-reading.size());
    const View v=current.value.substr(0,current.value.size()-surface.size());
    if(k.empty()||v.empty())continue;
    if(reading!="てる"&&
       !((k.ends_with("て")&&v.ends_with("て"))||(k.ends_with("で")&&v.ends_with("で"))))continue;
    const bool full=current.content_key==current.key&&current.content_value==current.value;
    const bool partial=current.content_key==k&&current.content_value==v;
    const bool stem=reading!="てる"&&k.size()>kKana&&v.size()>kKana&&
        current.content_key==k.substr(0,k.size()-kKana)&&
        current.content_value==v.substr(0,v.size()-kKana);
    if(full||partial||stem)return true;
  }
  return false;
}

std::optional<std::string> RepairNativeAspectClause(
    View typed,View native_tail,bool* reversible_preview) {
  // The complete native past/aspect expression is already witnessed.
  // Only an exact malformed connector can be offered, explicitly.
  const auto plain=RepairPoliteConnector(typed,native_tail,{},true);
  if(plain.protected_tail||plain.value){
    if(reversible_preview)*reversible_preview=false;
    return plain.value;
  }
  constexpr View aspect_endings[]={
    "ことがあります","ことがありました","ことはありません",
    "ことはありませんでした","こともあります","こともありました",
    "ことがありますか","ことはありますか",
    "ようです","ようですが","ようでした","ようにみえます",
    "ようにみえました","ようにおもいます","ようにおもわれます","ようなきがします",
    "さいちゅうです","ところです","ところなのですが","とちゅうです",
    "からです","ためです","ためでしょうか",
  };
  const auto endings=JoinFormalEndings(kJudgementEndings,aspect_endings,kFormalCommon);
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

// Both native endpoints and unchanged conjugated lexical content witness
// the conditional. Merely spelling "ば" cannot qualify a noun or a particle.
bool NativeConditionalBoundary(const NativeTeUnit& current,const NativeTeUnit* before,
    bool left_stem,bool left_marker,bool right_marker,bool before_stem) {
  if(!right_marker||!IsKana(current.key)||!current.key.ends_with("ば")||
     !current.value.ends_with("ば"))return false;
  auto valid_stem=[](View reading,View surface){
    if(!IsKana(reading)||surface.empty())return false;
    const View last=reading.substr(reading.size()-kKana);
    constexpr View endings[]={"え","け","げ","せ","ぜ","て","で","ね","へ","べ","ぺ","め","れ"};
    return surface.ends_with(last)&&std::find(std::begin(endings),std::end(endings),last)!=std::end(endings);
  };
  if(current.key=="ば"){
    return current.value=="ば"&&left_marker&&before_stem&&before&&
      before->key==before->content_key&&before->value==before->content_value&&
      valid_stem(before->key,before->value);
  }
  if(!left_stem)return false;
  const View k=current.key.substr(0,current.key.size()-kKana);
  const View v=current.value.substr(0,current.value.size()-kKana);
  if(!valid_stem(k,v))return false;
  return (current.key==current.content_key&&current.value==current.content_value)||
         (k==current.content_key&&v==current.content_value);
}

std::optional<std::string> RepairNativeConditionalClause(
    View typed,View native_tail,bool* reversible_preview) {
  constexpr View endings[]={
    "いいです","いいでしょうか","いいですか","いいのですが","いいとおもいます",
    "いいかもしれません","よいです","よいでしょうか","よいですか","よいのですが",
    "よいとおもいます","よいかもしれません","よろしいですか",
    "よろしいでしょうか","よろしいのですが","よろしいかとおもいます",
    "もんだいありません","もんだいないです","もんだいないでしょうか",
    "だいじょうぶです","だいじょうぶでしょうか","だいじょうぶですか",
    "おしえてください","おしえていただけますか","おしえていただけませんか",
    "おしえていただけるとたすかります","ごれんらくください",
    "ごれんらくいただけますか","ごれんらくいただけるとたすかります",
    "ごきょうゆうください","ごきょうゆういただけますか",
    "ごかくにんください","ごかくにんいただけますか",
    "ごかくにんいただけるとたすかります",
    "どのようになりますか","どうなりますか","どうなるのでしょうか",
    "どうしたらいいでしょうか","どうすればいいでしょうか",
    "うれしいです","たすかります","たすかるのですが",
    "ありがたいです","さいわいです","ありがたくおもいます",
    "よかったのですが","よかったかもしれません",
  };
  return RepairNativeAnchoredAuxiliary(typed,native_tail,endings,reversible_preview);
}

// An honorific opening must be witnessed by the native prefix POS and
// independent verb stem, not by the spelling お alone. For split units the
// caller also checks that the earlier native unit is exactly お.
bool NativeHonorificVerbBoundary(const NativeTeUnit& current,
                                 bool merged_prefix, bool split_prefix) {
  if (merged_prefix) {
    constexpr View pref="お";
    if (!current.key.starts_with(pref)||!current.value.starts_with(pref)||
        current.key.size()<=pref.size()||current.value.size()<=pref.size())return false;
    NativeTeUnit stem=current;
    stem.key.remove_prefix(pref.size());stem.value.remove_prefix(pref.size());
    if(stem.content_key==current.key&&stem.content_value==current.value) {
      stem.content_key=stem.key;stem.content_value=stem.value;
    }
    stem.verb_left=true;  // actual verified native prefix left POS.
    return NativePoliteVerbBoundary(stem);
  }
  return split_prefix&&NativePoliteVerbBoundary(current);
}

std::optional<std::string> RepairNativeHonorificAuxiliary(
    View typed, View native_tail, bool* reversible_preview) {
  if(reversible_preview)*reversible_preview=false;
  bool preview=false;
  auto repair=RepairTeFormAuxiliary(typed,native_tail,&preview);
  if(!repair)return std::nullopt;
  // A respectful request/receipt after お+renyo is a different grammar
  // from an arbitrary verb's te/de auxiliary; reject unrelated aspects.
  constexpr View allowed[]={
    "ください","くださいませ","いただけますか","いただけませんか",
    "いただけますでしょうか","いただけないでしょうか",
    "いただければ幸いです","いただけると助かります",
    "いただきました","いただきありがとうございます",
    "くださりありがとうございます","くださいますようお願いいたします",
  };
  if(std::find(std::begin(allowed),std::end(allowed),*repair)==std::end(allowed))
    return std::nullopt;
  if(reversible_preview)*reversible_preview=preview;
  return repair;
}

// Only repair a finished internal clause; never treat a trailing comma
// as proof that an unfinished request should be completed.
// Native duplicate case particles are not arbitrary repeated kana. Require
// exact surfaces/content and both POS-confirmed boundaries, with a noun to
// the left and a native verbal predicate to the right. Never infer particles
// from punctuation, names, numbers, or the spelling of an unknown token.
std::optional<PersonalSuffixMatch> RepairNativeDuplicateParticle(
    std::span<const NativeParticleUnit> units) {
  if(units.size()<2||units.size()>8)return std::nullopt;
  std::array<size_t,8> offsets{};size_t chars=0;
  for(size_t i=0;i<units.size();++i){
    const auto& unit=units[i];offsets[i]=chars;
    if(!IsKana(unit.reading)||unit.surface.empty())return std::nullopt;
    chars+=unit.reading.size();if(chars>144)return std::nullopt;
  }
  auto standalone=[](const NativeParticleUnit& u,View particle){
    return u.particle_left&&u.particle_right&&u.reading==particle&&u.surface==particle;
  };
  auto lexical=[](const NativeParticleUnit& u){
    return u.content_key==u.reading&&u.content_value==u.surface;
  };
  std::optional<PersonalSuffixMatch> answer;
  constexpr View particles[]={"を","に","が","で","へ"};
  for(size_t i=1;i<units.size();++i){
    const auto& right=units[i];const auto& left=units[i-1];
    for(View particle:particles){
      size_t noun=i-1;
      if(standalone(left,particle)){
        if(i<2)continue;
        noun=i-2;const auto& n=units[noun];
        if(!n.noun_left||!n.noun_right||!lexical(n))continue;
      }else{
        if(!left.noun_left||!left.particle_right||
           left.content_key.empty()||left.content_value.empty()||
           left.reading!=std::string(left.content_key).append(particle)||
           left.surface!=std::string(left.content_value).append(particle))continue;
      }
      bool detached=false;
      if(standalone(right,particle)){
        if(i+1>=units.size())continue;
        const auto& next=units[i+1];
        if(!next.predicate_left||!next.predicate_right||!lexical(next))continue;
        detached=true;
      }else{
        if(!right.particle_left||!right.predicate_right||
           right.content_key.empty()||right.content_value.empty()||
           right.reading!=std::string(particle).append(right.content_key)||
           right.surface!=std::string(particle).append(right.content_value))continue;
      }
      if(answer)return std::nullopt;  // two independent possible edits
      std::string typed,corrected,output;
      for(size_t j=noun;j<units.size();++j){
        typed+=units[j].reading;
        if(j==i){
          if(!detached){corrected+=right.content_key;output+=right.content_value;}
        }else{corrected+=units[j].reading;output+=units[j].surface;}
      }
      if(output.empty()||output.size()>192)return std::nullopt;
      answer=PersonalSuffixMatch{offsets[noun],Suggestion{Kind::kReading,
        std::move(output),false,IsReversibleLiveReadingEdit(typed,corrected)}};
    }
  }
  return answer;
}


// A full repeated noun+case particle is unambiguously an extra copy only
// under exact native boundaries, the same kanji noun and a finished
// witnessed predicate. Keep it as an explicit, non-learning alternative.
std::optional<PersonalSuffixMatch> RepairNativeRepeatedCasePhrase(
    std::span<const NativeParticleUnit> units) {
  if(units.size()<3||units.size()>8)return std::nullopt;
  std::array<size_t,8> offsets{};size_t bytes=0;
  for(size_t i=0;i<units.size();++i){
    offsets[i]=bytes;
    if(!IsKana(units[i].reading)||units[i].surface.empty())return std::nullopt;
    bytes+=units[i].reading.size();if(bytes>144)return std::nullopt;
  }
  struct Phrase {View key,value,particle;size_t start,end;};
  auto phrase=[&](size_t i)->std::optional<Phrase>{
    if(i>=units.size())return {};
    const auto& n=units[i];
    if(!n.noun_left)return {};
    constexpr View particles[]={"を","に","で","へ","が"};
    for(View p:particles){
      if(n.particle_right&&n.content_key.size()>=6&&n.content_key.size()<=27&&
          IsActionSurface(n.content_value)&&
          n.reading==std::string(n.content_key).append(p)&&
          n.surface==std::string(n.content_value).append(p))
        return Phrase{n.content_key,n.content_value,p,i,i+1};
      if(i+1>=units.size()||!n.noun_right||n.reading!=n.content_key||
         n.surface!=n.content_value||n.reading.size()<6||n.reading.size()>27||
         !IsActionSurface(n.surface))continue;
      const auto& a=units[i+1];
      if(a.particle_left&&a.particle_right&&a.reading==p&&a.surface==p)
        return Phrase{n.reading,n.surface,p,i,i+2};
    }
    return {};
  };
  auto identical=[](const Phrase& a,const Phrase& b){
    return a.key==b.key&&a.value==b.value&&a.particle==b.particle;
  };
  std::optional<PersonalSuffixMatch> answer;
  size_t duplicates=0;
  for(size_t i=0;i<units.size();++i){
    const auto a=phrase(i);if(!a)continue;
    const auto b=phrase(a->end);if(!b||!identical(*a,*b))continue;
    if(++duplicates>1)return std::nullopt;
    // Do not fold a third copy or a second independent repetition.
    if(const auto c=phrase(b->end);c&&identical(*a,*c))return std::nullopt;
    if(b->end>=units.size())continue;
    const auto& head=units[b->end];
    if(!head.predicate_left||head.reading==head.surface||
       head.content_key.empty()||head.content_value.empty()||
       !head.reading.starts_with(head.content_key)||
       !head.surface.starts_with(head.content_value)||
       head.content_key==head.content_value)continue;
    // Require a finite polite/request ending already present. No conversion
    // to another modality or addition of an ending the user did not type.
    constexpr View endings[]={"ます","ました","ません","ませんでした","ましょう",
      "ますか","ましたか","ませんか","ませんでしたか","ください",
      "いただけますか","いただけませんか","いただけましたか","いただけませんでした"};
    std::string tail_key,tail_value;
    for(size_t j=b->end;j<units.size();++j){tail_key+=units[j].reading;tail_value+=units[j].surface;}
    bool complete=false;
    for(View ending:endings)
      if(tail_key.size()>ending.size()&&tail_key.ends_with(ending)&&tail_value.ends_with(ending))
        complete=true;
    if(!complete)continue;
    std::string out;
    for(size_t j=i;j<units.size();++j)
      if(j<a->end||j>=b->end)out+=units[j].surface;
    if(out.empty()||out.size()>192)return std::nullopt;
    answer=PersonalSuffixMatch{offsets[i],Suggestion{Kind::kReading,std::move(out),false,false}};
  }
  return answer;
}

// A duplicated complete lexical action, not duplicated kana inside a noun.
// Only offer an explicit candidate when both native surfaces and the
// original dictionary's unique system verbal noun are confirmed, with a
// complete suru-family grammatical ending. Never create a live rewrite.
std::optional<PersonalSuffixMatch> RepairNativeRepeatedAction(
    std::span<const NativeParticleUnit> units) {
  if (units.size() < 2 || units.size() > 8) return std::nullopt;
  std::array<size_t,8> offsets{};
  size_t bytes=0;
  for (size_t i=0;i<units.size();++i) {
    offsets[i]=bytes;
    if (!IsKana(units[i].reading)||units[i].surface.empty()) return std::nullopt;
    bytes+=units[i].reading.size();
    if (bytes>144) return std::nullopt;
  }
  auto lexical=[](const NativeParticleUnit& u) {
    return u.reading==u.content_key&&u.surface==u.content_value;
  };
  auto ending=[](View v) {
    constexpr View allowed[]={
        "する","した","しない","しなかった","している","していた",
        "します","しました","しません","しませんでした",
        "してください","していただけますか","していただけませんか",
        "をする","をした","をしない","をします","をしました","をしません",
        "をしませんでした","をしてください"};
    return std::find(std::begin(allowed),std::end(allowed),v)!=std::end(allowed);
  };
  std::optional<PersonalSuffixMatch> answer;
  for (size_t i=0;i+1<units.size();++i) {
    const auto& a=units[i];const auto& b=units[i+1];
    if (!a.confirmed_action||!a.noun_left||!a.noun_right||!lexical(a)||
        a.reading.size()<6||a.reading.size()>27||!IsActionSurface(a.surface)) continue;
    if(i>0&&units[i-1].reading==a.reading&&units[i-1].surface==a.surface)continue;
    std::string tail_key,tail_value;
    if (b.noun_left&&b.noun_right&&lexical(b)&&b.reading==a.reading&&b.surface==a.surface) {
      for(size_t j=i+2;j<units.size();++j) {
        tail_key+=units[j].reading;tail_value+=units[j].surface;
      }
    } else if (b.noun_left&&b.content_key==a.reading&&
               b.content_value==a.surface&&b.reading.starts_with(a.reading)&&
               b.surface.starts_with(a.surface)) {
      tail_key=std::string(b.reading.substr(a.reading.size()));
      tail_value=std::string(b.surface.substr(a.surface.size()));
      for(size_t j=i+2;j<units.size();++j) {
        tail_key+=units[j].reading;tail_value+=units[j].surface;
      }
    } else continue;
    // Full finite ending, still in kana. No partial prefix, inferred
    // meaning, or removal of any unrelated following clause.
    if(tail_key!=tail_value||!ending(tail_key))continue;
    if(answer)return std::nullopt;
    std::string output(a.surface);output+=tail_value;
    if(output.size()>192)return std::nullopt;
    answer=PersonalSuffixMatch{offsets[i],Suggestion{
        Kind::kReading,std::move(output),false,false}};
  }
  return answer;
}

std::optional<std::string> RepairRepeatedCompletedAuxiliary(
    std::string_view typed,std::string_view native_tail,uint32_t flags) {
  if(typed!=native_tail||!IsKana(typed)||typed.size()>144)return std::nullopt;
  // The last two grammatical forms must be byte-identical. This is a
  // deletion of one full copy, not a conversion of one ending into another.
  constexpr View polite[]={"ました","ません","ませんでした","ましょう",
    "ますか","ましたか","ませんか","ませんでしたか"};
  constexpr View te[]={"ください","いただきました","いただけますか",
    "いただけませんか","いただけませんでした","いただいております",
    "いただいておりました","おります","おりました","おりません",
    "おりませんでした","います","いました","いません","いませんでした",
    "おきました","おきます","しまいました","しまいます"};
  constexpr View copula[]={"です","でした","ですか","でしたか",
    "でございます","でございました","ではありません",
    "ではありませんでした","じゃありません","じゃありませんでした"};
  auto exact_double=[&](View form){
    return typed.size()==2*form.size()&&typed.starts_with(form)&&typed.ends_with(form);
  };
  if(flags&kClauseTe)
    for(View form:te)if(exact_double(form))return std::string(form);
  if(flags&kClausePolite)
    for(View form:polite)if(exact_double(form))return std::string(form);
  if(flags&kClauseCopula)
    for(View form:copula)if(exact_double(form))return std::string(form);
  // Honorific お+verb requires the existing explicit native prefix witness,
  // and only the complete polite request ください is eligible here.
  if((flags&kClauseHonorific)&&exact_double("ください"))return "ください";
  return std::nullopt;
}

namespace {
struct ClauseBatchBounds {
  bool internal_mark=false,has_mark=false,extended=false;
  size_t output_limit=kShortClauseSurfaceBytes;
};
std::optional<ClauseBatchBounds> ValidateClauseBatch(
    std::span<const NativeClauseUnit> units) {
  if(units.size()>kLongClauseUnits)return std::nullopt;
  ClauseBatchBounds result;
  size_t reading=0,surface=0;
  bool lexical_before=false,mark_after_lexical=false;
  for(const auto& unit:units){
    if(unit.reading.empty()||unit.surface.empty()||
       unit.reading.size()>kShortClauseReadingBytes)return std::nullopt;
    reading+=unit.reading.size();
    if(reading>kLongClauseReadingBytes)return std::nullopt;
    // The native caller already checks each converted lexical surface.
    // Keep this additional budget local to the extended composition only.
    if(unit.surface.size()>kLongClauseSurfaceBytes||
       surface>kLongClauseSurfaceBytes-unit.surface.size())
      surface=kLongClauseSurfaceBytes+1;
    else surface+=unit.surface.size();
    if(unit.mark){
      if(unit.reading!=unit.surface||
         (unit.reading!="、"&&unit.reading!="。"&&unit.reading!="！"&&unit.reading!="？"))
        return std::nullopt;
      result.has_mark=true;
      mark_after_lexical|=lexical_before;
    }else{
      if(!IsKana(unit.reading))return std::nullopt;
      result.internal_mark|=mark_after_lexical;
      lexical_before=true;
    }
  }
  result.extended=units.size()>kShortClauseUnits||reading>kShortClauseReadingBytes;
  if(result.extended){
    if(!result.internal_mark||surface>kLongClauseSurfaceBytes)return std::nullopt;
    result.output_limit=kLongClauseSurfaceBytes;
  }
  return result;
}
}  // namespace

std::optional<std::vector<MixedClauseRange>> PunctuatedMixedRanges(
    View typed,View native,std::span<const NativeClauseUnit> outer){
  if(outer.empty()||outer.size()>kLongClauseUnits||typed.empty()||native.empty()||
     typed.size()>kLongClauseReadingBytes||native.size()>kLongClauseSurfaceBytes)
    return std::nullopt;
  std::vector<MixedClauseRange> ranges;
  size_t ka=0,va=0,begin=0,kb=0,vb=0,marks=0;
  bool has_mark=false;
  auto finish=[&](size_t end){
    if(end==begin||end-begin>kShortClauseUnits||ka-kb>kShortClauseReadingBytes||
       va-vb>kShortClauseSurfaceBytes||ranges.size()>=4)return false;
    ranges.push_back({begin,end,kb,ka,vb,va});return true;
  };
  for(size_t i=0;i<outer.size();++i){
    const auto& u=outer[i];
    if(u.reading.empty()||u.surface.empty()||u.reading.size()>typed.size()-ka||
       u.surface.size()>native.size()-va||typed.substr(ka,u.reading.size())!=u.reading||
       native.substr(va,u.surface.size())!=u.surface)return std::nullopt;
    if(u.mark){
      if(u.reading!=u.surface||(u.reading!="、"&&u.reading!="。"&&u.reading!="！"&&u.reading!="？"))
        return std::nullopt;
      if(!marks){if(!finish(i))return std::nullopt;}
      else if(marks>=2)return std::nullopt;
      ++marks;has_mark=true;
    }else{
      // Technical readings may contain an internal prolonged vowel mark.
      // All other bytes must be ordinary hiragana, never arbitrary ASCII.
      std::string ordinary;
      for(size_t at=0;at<u.reading.size();at+=kKana){
        const auto cp=u.reading.substr(at,kKana);
        if(at&&cp=="ー")continue;
        ordinary+=cp;
      }
      if(!IsKana(ordinary)||u.reading.size()>kShortClauseReadingBytes)return std::nullopt;
      if(marks){begin=i;kb=ka;vb=va;marks=0;}
    }
    ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size()||!has_mark)return std::nullopt;
  if(!marks&&!finish(outer.size()))return std::nullopt;
  return ranges.empty()?std::nullopt:std::optional<std::vector<MixedClauseRange>>(std::move(ranges));
}

std::optional<NativeClauseRepair> RepairPersonalNativeClauses(
    std::span<const NativeClauseUnit> units,
    std::span<const PersonalReadingRule> rules,bool* blocked) {
  if(blocked)*blocked=false;
  if(units.size()<2||rules.empty()||rules.size()>300||
     std::none_of(rules.begin(),rules.end(),[](const auto& r){return r.allow_segments;}))return std::nullopt;
  auto reject=[&]()->std::optional<NativeClauseRepair>{if(blocked)*blocked=true;return std::nullopt;};
  const auto bounds=ValidateClauseBatch(units);
  if(!bounds||!bounds->has_mark)return std::nullopt;
  size_t first=units.size();
  std::string output;
  for(size_t i=0;i<units.size();){
    // Marks are barriers, not characters to strip. After the first repair,
    // every untouched lexical surface and punctuation mark is copied exactly.
    size_t clause_end=i;
    while(clause_end<units.size()&&!units[clause_end].mark)++clause_end;
    bool found=false;
    // Preserve the original rule width even if a whole sentence is longer.
    for(size_t end=std::min(clause_end,i+kShortClauseUnits);end>i;--end){
      std::string key;
      for(size_t j=i;j<end;++j)key.append(units[j].reading);
      if(key.size()>kShortClauseReadingBytes)continue;
      const auto candidate=std::find_if(rules.begin(),rules.end(),[&](const auto& rule){
        return rule.allow_segments&&rule.typed==key;
      });
      if(candidate==rules.end())continue;
      // Check the full rule list, not a filtered one: a conflicting exact
      // key (even one with a different scope) must not silently win.
      const auto repaired=PersonalReading(key,rules);
      if(!repaired)return reject();
      std::string old;
      for(size_t j=i;j<end;++j)old.append(units[j].surface);
      if(repaired->value==old){
        if(first!=units.size())output.append(old);
        i=end;found=true;break;
      }
      if(first==units.size())first=i;
      output.append(repaired->value);
      i=end;found=true;break;
    }
    if(!found){if(first!=units.size())output.append(units[i].surface);++i;}
    if(output.size()>bounds->output_limit)return reject();
  }
  if(first==units.size())return std::nullopt;
  return NativeClauseRepair{first,std::move(output)};
}

std::optional<NativeClauseRepair> RepairInternalNativeClause(
    std::span<const NativeClauseUnit> units) {
  if(units.size()<4)return std::nullopt;
  const auto bounds=ValidateClauseBatch(units);
  if(!bounds||!bounds->internal_mark)return std::nullopt;
  // Independent fixes may be combined across verified punctuation only.
  // Within one clause there must still be exactly one unambiguous scope.
  struct ClauseEdit {size_t start,end;std::string value;};
  std::vector<ClauseEdit> edits;
  size_t clause_start=0;
  // Include the final complete clause, not just clauses before a marker.
  // A terminal comma is not a completed sentence: leave it untouched.
  for(size_t end=0;end<=units.size();++end){
    if(end<units.size()&&!units[end].mark)continue;
    bool following=false;
    for(size_t j=end+1;j<units.size();++j)following|=!units[j].mark;
    if(end<units.size()&&!following&&units[end].reading=="、")break;
    std::optional<ClauseEdit> edit;
    // Only suffixes of the original bounded repair size are eligible. A
    // long clause may have an untouched lexical prefix; never guess there.
    const size_t first=std::max(clause_start+1,
        end>kShortClauseUnits?end-kShortClauseUnits:0);
    for(size_t start=first;start<end;++start){
      const uint32_t flags=units[start-1].boundary_after;
      if(!flags)continue;
      std::string typed,native;
      std::array<NativeReadingSegment,kShortClauseUnits> parts{};
      for(size_t j=start;j<end;++j){
        typed+=units[j].reading;native+=units[j].surface;
        parts[j-start]={units[j].reading,units[j].surface};
      }
      if(typed.size()>kShortClauseReadingBytes||
         (bounds->extended&&native.size()>kShortClauseSurfaceBytes))continue;
      const bool mixed=native!=typed;
      const View witness=mixed?View(typed):View(native);
      std::optional<std::string> fix;bool ambiguous=false;
      auto offer=[&](std::optional<std::string> value){
        if(!value)return;
        if(fix&&*fix!=*value)ambiguous=true;
        else fix=std::move(value);
      };
      if(flags&kClauseTe)offer(RepairTeFormAuxiliary(typed,witness));
      else if(flags&kClauseHonorific)offer(RepairNativeHonorificAuxiliary(typed,witness));
      else{
        if(flags&kClausePolite)offer(RepairNativePoliteAuxiliary(typed,witness));
        if(flags&kClauseNegative)offer(RepairNativeNegativeAuxiliary(typed,witness));
        if(flags&kClauseDesire)offer(RepairNativeDesireAuxiliary(typed,witness));
        if(flags&kClauseCopula)offer(RepairNativeCopulaAuxiliary(typed,witness));
        if(flags&kClauseNounReport)offer(RepairNativeNounReportConnector(typed,witness));
        if(flags&kClauseAdjectiveKu)offer(RepairNativeAdjectiveKu(typed,witness));
        if(flags&kClauseTerminal)offer(RepairNativeTerminalClause(typed,witness));
        if(flags&(kClauseTerminal|kClauseAdjective))
          offer(RepairNativeJudgementClause(typed,witness,flags&kClauseAdjective));
        if(flags&kClausePast)offer(RepairNativePastClause(typed,witness));
        if(flags&kClauseAspect)offer(RepairNativeAspectClause(typed,witness));
        if(flags&kClauseConditional)offer(RepairNativeConditionalClause(typed,witness));
      }
      if(!mixed)offer(RepairRepeatedCompletedAuxiliary(typed,native,flags));
      if(ambiguous)return std::nullopt;
      if(!fix)continue;
      if(mixed)fix=PreserveNativeGrammarSurfaces(typed,*fix,
          std::span<const NativeReadingSegment>(parts.data(),end-start));
      if(!fix||*fix==native)continue;
      if(edit)return std::nullopt;  // multiple scopes within this clause
      edit=ClauseEdit{start,end,std::move(*fix)};
    }
    if(edit)edits.push_back(std::move(*edit));
    clause_start=end+1;
  }
  if(edits.empty())return std::nullopt;
  // Preserve all original punctuation and every untouched converted surface.
  // The existing rewriter publishes this bounded span as one explicit-only
  // NO_TOP candidate, never an automatic rewrite or live preview.
  std::string output;
  size_t cursor=edits.front().start;
  for(const auto& edit:edits){
    for(;cursor<edit.start;++cursor)output.append(units[cursor].surface);
    output.append(edit.value);cursor=edit.end;
    if(output.size()>bounds->output_limit)return std::nullopt;
  }
  for(;cursor<units.size();++cursor)output.append(units[cursor].surface);
  if(output.size()>bounds->output_limit)return std::nullopt;
  return NativeClauseRepair{edits.front().start,std::move(output)};
}

std::optional<Suggestion> Suggest(const Input& input,
                                  const StemDictionary& dictionary) {
  const View key = input.reading;
  if (!input.policy.contextual_candidates() || input.app_style >= 4 ||
      !IsKana(key) || key.size() < 2 * kKana) {
    return std::nullopt;
  }
  const bool strong = input.policy.strong_candidates();
  const bool aggressive = !input.prediction &&
                          input.policy.aggressive_candidates();
  const auto edit_cost = [&](View typed, View target) {
    const int cost = EditCost(typed, target, strong);
    return cost == kNoMatch && aggressive ? AggressiveEditCost(typed, target)
                                         : cost;
  };
  const bool chat = input.app_style == 2;
  const bool polite = input.app_style == 1 || (!chat && input.polite_context);
  LookupBudget lookup(dictionary);
  if (input.prediction) {
    if (auto result = Complete(key, polite, chat, lookup)) return result;
    if(input.policy.aggressive_candidates())
      if(auto result=CompleteWorkPrefix(key,lookup))return result;
  }
  if (key.size() < 4 * kKana) return std::nullopt;
  if(aggressive){const auto report=RepairPerceptionAction(key,input.after_object_top,lookup);if(report.handled)return report.suggestion;}
  if (aggressive) {
    // A valid, fully typed complete grammatical ending is not a typo.
    // Protect it before unrelated shorter-ending or whole-token matching.
    const auto complete_long=[&](View action){
      for(const auto& ending:kLongAuxiliaryEndings){
        if(!action.ends_with(ending.key)||action.size()<ending.key.size()+3*kKana)continue;
        const auto head=SplitEndingHead(action.substr(0,action.size()-ending.key.size()));
        if((ending.key.starts_with("いただ")||ending.key.starts_with("くださ"))&&head.action.prefix!="ご")continue;
        const auto* stem=lookup.Get(head.action.key);
        if(stem&&stem->known)return true;
      }
      return false;
    };
    if(complete_long(key))return std::nullopt;
    if(!input.after_object_top.empty()){
      const size_t marker=key.find("を");
      if(marker!=View::npos&&marker>=2*kKana&&key.find("を",marker+kKana)==View::npos&&complete_long(key.substr(marker+kKana)))
        return std::nullopt;
    }
  }
  if (aggressive) {
    // These requests do not have a verbal-noun head. Qualify only the
    // missing dakuten in their complete conventional reading, not くたさい
    // as an arbitrary suffix, and never change a prediction.
    constexpr Pair requests[] = {
        {"おまちくたさい", "お待ちください"},
        {"しょうしょうおまちくたさい", "少々お待ちください"},
        {"しばらくおまちくたさい", "しばらくお待ちください"},
    };
    for (const auto& [reading, surface] : requests) {
      if (key == reading) {
        return Suggestion{Kind::kReading, std::string(surface),
                          /*after_object=*/false,
                          /*reversible_live_preview=*/true};
      }
    }
  }
  Choice repair;
  if (aggressive) {
    // Explicit honorific requests without して. Preserve the complete
    // dictionary-proven lexical head, and accept only a closed set of
    // single internal deletion, repetition, transposition or dakuten slips.
    // For a preceding object, the first native action candidate must also
    // corroborate the exact head and any part of the mistyped ending.
    constexpr std::pair<View,int> request_typos[] = {
        {"くたさい", 3}, {"くだい", 2}, {"くさだい", 2},
        {"くだささい", 1}, {"くください", 1}, {"くだださい", 1},
    };
    auto honorific_request = [&](View action, bool after_object) {
      if (!action.starts_with("ご")) return;
      for (const auto& [typo,cost] : request_typos) {
        if (!action.ends_with(typo) ||
            action.size() < typo.size() + 4*kKana) continue;
        const View reading = action.substr(kKana, action.size()-kKana-typo.size());
        const auto* stem = lookup.Get(reading);
        if (!stem || stem->surface.empty() || stem->cost>4200) continue;
        std::string prefix = std::string("ご").append(stem->surface);
        if (after_object) {
          if (!input.after_object_top.starts_with(prefix) ||
              !typo.starts_with(input.after_object_top.substr(prefix.size())))
            continue;
        }
        std::string value = std::string(prefix).append("ください");
        repair.Offer(cost,std::move(value),true,std::move(prefix));
      }
    };
    if (input.after_object_top.empty()) {
      honorific_request(key,false);
    } else {
      const size_t marker = key.find("を");
      if (marker!=View::npos && marker>=2*kKana &&
          key.find("を",marker+kKana)==View::npos) {
        honorific_request(key.substr(marker+kKana),true);
        if (!repair.surface.empty() && !repair.ambiguous) {
          return Suggestion{Kind::kReading,std::move(repair.surface),true,
                            repair.ConfidentPreview(),std::move(repair.preview_prefix)};
        }
      }
    }
  }
  const auto consider_expression = [&](View target, View surface) {
    const View prefix = key.starts_with("いつも") ? "いつも" : "";
    const View typed = key.substr(prefix.size());
    int cost = edit_cost(typed, target);
    if (cost == 0) return true;
    // Exact, complete conventional readings may contain two independently
    // repeated internal kana. Use the same bounded proof as long auxiliary
    // requests; neither generic two edits nor arbitrary lexical guessing is
    // eligible for a reversible preview.
    const bool double_repeat=aggressive&&DoubleRepeatedLongEnding(typed,target);
    const auto separated_omission=[](View input,View full){
      if(full.size()<10*kKana||full.size()>18*kKana||
         input.size()+2*kKana!=full.size()||
         !input.starts_with(full.substr(0,2*kKana))||
         !input.ends_with(full.substr(full.size()-2*kKana))||
         full.starts_with(input))return false;
      size_t count=0;
      for(size_t a=2*kKana;a+4*kKana<full.size();a+=kKana){
        if(full.substr(a-kKana,kKana)==full.substr(a,kKana)||
           full.substr(a+kKana,kKana)==full.substr(a,kKana))continue;
        if(input.substr(0,a)!=full.substr(0,a))continue;
        for(size_t b=a+2*kKana;b+2*kKana<full.size();b+=kKana){
          if(full.substr(b-kKana,kKana)==full.substr(b,kKana)||
             full.substr(b+kKana,kKana)==full.substr(b,kKana))continue;
          if(input.substr(a,b-a-kKana)==full.substr(a+kKana,b-a-kKana)&&
             input.substr(b-kKana)==full.substr(b+kKana)){
            if(++count>1)return false;
          }
        }
      }
      return count==1;
    };
    const bool double_omission=aggressive&&separated_omission(typed,target);
    // Exactly one dropped and one separately repeated internal kana,
    // with both leading and trailing two-kana anchors unchanged.
    // Compare fixed views, not arbitrary candidate generation.
    const auto mixed_edit=[](View input,View full){
      if(input.size()!=full.size()||full.size()<10*kKana||
         full.size()>18*kKana||!input.starts_with(full.substr(0,2*kKana))||
         !input.ends_with(full.substr(full.size()-2*kKana))||input==full)return false;
      auto distinct=[&](size_t i){
        const auto c=full.substr(i,kKana);
        return c!=full.substr(i-kKana,kKana)&&c!=full.substr(i+kKana,kKana);
      };
      size_t count=0;
      for(size_t a=2*kKana;a+5*kKana<full.size();a+=kKana){
        if(!distinct(a)||input.substr(0,a)!=full.substr(0,a))continue;
        for(size_t b=a+3*kKana;b+2*kKana<full.size();b+=kKana){
          if(!distinct(b)||input.substr(b+kKana)!=full.substr(b+kKana))continue;
          const auto ca=full.substr(a,kKana),cb=full.substr(b,kKana);
          // drop a, repeat b
          const bool dr=input.substr(a,b-a-kKana)==full.substr(a+kKana,b-a-kKana)&&
            input.substr(b-kKana,kKana)==cb&&input.substr(b,kKana)==cb;
          // repeat a, drop b
          const bool rd=input.substr(a,kKana)==ca&&input.substr(a+kKana,kKana)==ca&&
            input.substr(a+2*kKana,b-a-kKana)==full.substr(a+kKana,b-a-kKana);
          count+=size_t(dr)+size_t(rd);
          if(count>1)return false;
        }
      }
      return count==1;
    };
    const bool mixed=aggressive&&mixed_edit(typed,target);
    if(cost==kNoMatch&&(double_repeat||double_omission||mixed))cost=4;
    if (cost < kNoMatch) {
      repair.Offer(cost, std::string(prefix).append(surface),
                   aggressive &&
                       (double_repeat||double_omission||mixed||IsReversibleLiveReadingEdit(
                           typed, target, /*known_expression=*/true)));
    }
    return false;
  };
  for (const auto& [target, surface] : kExpressions) {
    if (consider_expression(target, surface)) return std::nullopt;
  }
  // These are conventional whole readings for the new maximum-mode repair,
  // not predictions and not a reason to change weaker-mode candidates.
  if (aggressive &&
      (consider_expression("こんにちは", "こんにちは") ||
       consider_expression("こんばんは", "こんばんは"))) {
    return std::nullopt;
  }
  if (!repair.surface.empty() && !repair.ambiguous) {
    return Suggestion{Kind::kReading, std::move(repair.surface),
                      /*after_object=*/false, repair.ConfidentPreview(),
                      std::move(repair.preview_prefix)};
  }

  if (aggressive) {
    if (auto native = RepairNativeHonorific(key, input.after_object_top)) return native;
    if (auto aux = RepairLongAuxiliary(key, input.after_object_top, lookup)) return aux;
    if (auto both = RepairRepeatedActionAndClosing(key,input.after_object_top,lookup)) return both;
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
    if (head.empty()) return std::nullopt;
    const auto* stem = lookup.Get(SplitEndingHead(head).action.key);
    if (stem && stem->known) return std::nullopt;
    exact = ending;
    break;
  }
  for (auto [tail, surface] : kEndings) {
    // The short します ending otherwise does not admit general edits.
    // At strongest, allow only the same complete duplicated し as in
    // いたしましす, and use the usual stem and ambiguity checks below.
    const bool short_polite = aggressive && tail == "します";
    if (tail.size() < 4 * kKana && !short_polite) continue;
    for (int delta : {0, -1, 1, -2, 2}) {
      if (short_polite && delta != 1) continue;
      if (!aggressive && (delta < -1 || delta > 1)) continue;
      const size_t bytes = static_cast<size_t>(
          static_cast<int>(tail.size() / kKana) + delta) * kKana;
      if (key.size() < bytes + 3 * kKana) continue;
      const auto [action, particle] = SplitEndingHead(
          key.substr(0, key.size() - bytes));
      const auto typed = key.substr(key.size() - bytes);
      if (short_polite && typed != "しましす") continue;
      const int cost = short_polite ? 2 : edit_cost(typed, tail);
      if (cost == 0 || cost >= kNoMatch) continue;
      if (!particle.empty() && !tail.starts_with("おねがい") &&
          !tail.starts_with("して") && !tail.starts_with("しま") &&
          !tail.starts_with("いたし")) {
        continue;
      }
      const auto* stem = lookup.Get(action.key);
      if (!stem || stem->surface.empty()) continue;
      const bool eligible = aggressive && stem->cost <= 4200 &&
                            !tail.starts_with("でき") &&
                            (short_polite ||
                             IsReversibleLiveReadingEdit(typed, tail));
      std::string prefix =
          std::string(action.prefix).append(stem->surface).append(particle);
      std::string value = std::string(prefix).append(surface);
      repair.Offer(cost, std::move(value), eligible,
                   eligible ? std::move(prefix) : std::string());
    }
  }
  if (repair.ambiguous) return std::nullopt;
  if (!repair.surface.empty()) {
    return Suggestion{Kind::kReading, std::move(repair.surface),
                      /*after_object=*/false, repair.ConfidentPreview(),
                      std::move(repair.preview_prefix)};
  }
  if (exact) {
    const auto [action, particle] = SplitEndingHead(
        key.substr(0, key.size() - exact->key.size()));
    if (!particle.empty()) return std::nullopt;
    const auto missing = aggressive ? RepairMissingWorkStem(action.key,lookup) : MissingWorkStem{};
    auto repaired = RepairStem(action.key, strong, lookup);
    if (missing.plausible && !repaired.empty() && repaired!=missing.surface) return std::nullopt;
    if (repaired.empty()) repaired=missing.surface;
    if (!repaired.empty()) {
      return Suggestion{Kind::kReading,
                        std::string(action.prefix).append(repaired).append(
                            exact->surface)};
    }
  }
  if (aggressive && !input.after_object_top.empty()) {
    if (auto result = RepairObjectTail(key, input.after_object_top, lookup)) {
      return result;
    }
    if (auto result=RepairObjectLexical(key,input.after_object_top,lookup))
      return result;
    // Do not infer corrections across an object boundary.
    return std::nullopt;
  }
  // A whole-token typo in a common verbal noun can precede any complete
  // long auxiliary, or be converted on its own. This is an explicit
  // selectable candidate only: a dictionary match does not prove the
  // user's intended lexical choice for a reversible live overlay.
  if (aggressive) {
    for (const auto& ending : kLongAuxiliaryEndings) {
      if (!key.ends_with(ending.key)) continue;
      const auto [action, particle] =
          SplitEndingHead(key.substr(0, key.size() - ending.key.size()));
      const auto missing=RepairMissingWorkStem(action.key,lookup);
      auto corrected = RepairStem(action.key, strong, lookup);
      if (missing.plausible && !corrected.empty() && corrected!=missing.surface) return std::nullopt;
      if (corrected.empty()) corrected=missing.surface;
      if (corrected.empty()) return std::nullopt;
      return Suggestion{Kind::kReading,
                        std::string(action.prefix).append(corrected)
                            .append(particle).append(ending.surface)};
    }
    if (!exact) {
      bool competing=false;
      const auto corrected = RepairStem(key,strong,lookup,&competing);
      const auto missing=RepairMissingWorkStem(key,lookup);
      // A different transposition/dakuten candidate and a plausible
      // missing-kana reading are competing intents. Decline both rather
      // than allowing the cheaper edit to guess a different action.
      if(!corrected.empty()&&missing.plausible&&corrected!=missing.surface)return std::nullopt;
      if(!corrected.empty())return Suggestion{Kind::kReading,corrected};
      // The same vetted missing-stem family is useful in a standalone
      // conversion (e.g. a table heading), without guessing intent at
      // the preedit stage. A known reading or competing edit stays protected.
      if(!competing&&!missing.surface.empty())return Suggestion{Kind::kReading,missing.surface};
    }
  }
  return std::nullopt;
}

// A common work object can itself contain a repeated/transposed or omitted internal
// kana. Earlier native repair paths only repair what follows the particle.
// These are intended readings, not hard-coded typo pairs. The exact system
// noun dictionary must corroborate the correction and the native predicate.
constexpr Pair kWorkObjectReadings[] = {
  {"しりょう","資料"},{"せってい","設定"},{"じょうほう","情報"},
  {"ないよう","内容"},{"てじゅん","手順"},{"てじゅんしょ","手順書"},
  {"けっか","結果"},{"がめん","画面"},{"かんきょう","環境"},
  {"こうせい","構成"},{"げんいん","原因"},{"じょうたい","状態"},
  {"きろく","記録"},{"ほうこく","報告"},{"けいかく","計画"},
  {"ちゅうい","注意"},{"たいしょう","対象"},{"けんしょう","検証"},
  {"せつめい","説明"},{"れんらく","連絡"},{"ちょうさ","調査"},
  {"てんぷ","添付"},{"こうしん","更新"},{"せつぞく","接続"},
  {"しょうさい","詳細"},{"しようしょ","仕様書"},{"せきにん","責任"},
  {"しゅうけい","集計"},{"けんさく","検索"},{"ほぞん","保存"},
  {"きょうゆう","共有"},{"ていしゅつ","提出"},{"たいおう","対応"},
  {"しんせい","申請"},{"とうろく","登録"},{"かくてい","確定"},
  {"かくにん","確認"},{"しゅうせい","修正"},{"へんこう","変更"},
  {"さいきどう","再起動"},{"ふくげん","復元"},{"しょり","処理"},
  {"せっけい","設計"},{"こうちく","構築"},{"しょうにん","承認"},
  {"しゅとく","取得"},{"しゅつりょく","出力"},{"にゅうりょく","入力"},
};
std::optional<PersonalSuffixMatch> RepairNativeWorkObject(
    std::span<const NativeParticleUnit> units,CorrectionPolicy policy,
    uint32_t app_style,const StemDictionary& nominals,const StemDictionary& actions){
  if(!policy.aggressive_candidates()||app_style>=4||
     units.size()<2||units.size()>kShortClauseUnits)return std::nullopt;
  std::array<size_t,kShortClauseUnits> offsets{};
  size_t bytes=0,surface_bytes=0;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];offsets[i]=bytes;
    if(!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>kShortClauseReadingBytes-bytes||
       u.surface.size()>kShortClauseSurfaceBytes-surface_bytes)return std::nullopt;
    bytes+=u.reading.size();surface_bytes+=u.surface.size();
  }
  std::optional<PersonalSuffixMatch> answer;
  for(size_t i=0;i+1<units.size();++i){
    const auto& u=units[i];
    if(!u.noun_left||u.reading!=u.surface)continue;
    for(View marker:{"を","に","へ","で","と"}){
      View typed;size_t action_start=0;
      if(u.particle_right&&u.reading.ends_with(marker)&&
         u.content_key==u.content_value&&
         u.reading.size()==u.content_key.size()+marker.size()&&
         u.reading.starts_with(u.content_key)){
        typed=u.content_key;action_start=i+1;
      }else if(i+2<units.size()&&u.noun_right&&
               u.content_key==u.reading&&u.content_value==u.surface){
        const auto& p=units[i+1];
        if(p.reading!=marker||p.surface!=marker||
           !p.particle_left||!p.particle_right)continue;
        typed=u.reading;action_start=i+2;
      }else continue;
      if(typed.size()<3*kKana||typed.size()>9*kKana)continue;
      // Only one strictly internal edit. Omitted whole kana and a bare
      // vowel caused by a missing consonant are considered jointly with
      // duplicate/swap alternatives. Do not choose among competing nouns.
      // New omission candidates require reviewed exact noun surface below.
      View target;bool repeated=false,omitted=false,vowel=false,ambiguous=false;
      View missing_kana;
      auto offer=[&](View k){
        if(k.size()<3*kKana||k.size()>8*kKana||k==typed||
           !IsKana(k)||typed.substr(0,kKana)!=k.substr(0,kKana)||
           typed.substr(typed.size()-kKana)!=k.substr(k.size()-kKana))return;
        bool repeat=false,swap=false,missing=false,bare_vowel=false;
        View removed;
        if(typed.size()>=4*kKana&&typed.size()==k.size()+kKana){
          for(size_t j=kKana;j+kKana<typed.size();j+=kKana){
            if(typed.substr(j-kKana,kKana)!=typed.substr(j,kKana)||
               typed.substr(j,kKana)=="っ")continue;
            if(typed.substr(0,j)==k.substr(0,j)&&
               typed.substr(j+kKana)==k.substr(j))repeat=true;
          }
        }else if(typed.size()==k.size()&&typed.size()>=4*kKana){
          for(size_t j=kKana;j+2*kKana<typed.size();j+=kKana){
            if(typed.substr(j,kKana)==typed.substr(j+kKana,kKana))continue;
            if(typed.substr(0,j)==k.substr(0,j)&&
               typed.substr(j,kKana)==k.substr(j+kKana,kKana)&&
               typed.substr(j+kKana,kKana)==k.substr(j,kKana)&&
               typed.substr(j+2*kKana)==k.substr(j+2*kKana))swap=true;
          }
        }
        if(k.size()==typed.size()+kKana){
          for(size_t j=kKana;j+kKana<k.size();j+=kKana){
            if(k.substr(0,j)==typed.substr(0,j)&&k.substr(j+kKana)==typed.substr(j)){
              missing=true;removed=k.substr(j,kKana);
            }
          }
        }else if(k.size()==typed.size()&&k.size()>=4*kKana){
          constexpr View groups[]={"あかさたなはまやらわがざだばぱ",
            "いきしちにひみりぎじぢびぴ","うくすつぬふむゆるぐずづぶぷ",
            "えけせてねへめれげぜでべぺ","おこそとのほもよろごぞどぼぽ"};
          for(size_t j=kKana;j+kKana<k.size();j+=kKana){
            const View bare=typed.substr(j,kKana),full=k.substr(j,kKana);
            if(bare==full||typed.substr(0,j)!=k.substr(0,j)||
               typed.substr(j+kKana)!=k.substr(j+kKana))continue;
            for(View group:groups)
              if(bare==group.substr(0,kKana)&&group.find(full)!=View::npos)bare_vowel=true;
          }
        }
        if(!repeat&&!swap&&!missing&&!bare_vowel)return;
        if(!target.empty()&&target!=k){ambiguous=true;return;}
        target=k;repeated=repeat;omitted=missing;vowel=bare_vowel;missing_kana=removed;
      };
      for(const auto& object:kWorkObjectReadings)offer(object.key);
      for(View noun:kWorkStemReadings)offer(noun);
      if(target.empty()||ambiguous)continue;
      if(nominals.Lookup(typed).known)continue;
      const auto noun=nominals.Lookup(target);
      if(noun.surface.empty()||noun.cost>4200||!IsActionSurface(noun.surface))continue;
      bool reviewed=false;
      for(const auto& p:kWorkObjectReadings)
        if(p.key==target&&p.surface==noun.surface)reviewed=true;
      // A new lexical omission/vowel correction must match the explicitly
      // reviewed dictionary surface, not just any action-shaped homophone.
      if((omitted||vowel)&&!reviewed)continue;
      // The predicate is unchanged and actually converted. A known
      // low-cost action and complete business ending must account for
      // the whole tail; no inferred action, partial input or mixed text.
      std::string action,native;
      for(size_t j=action_start;j<units.size();++j){
        action+=units[j].reading;native+=units[j].surface;
      }
      std::optional<Pair> ending;
      auto ending_candidate=[&](const Pair& p){
        if(!(p.key.starts_with("して")||p.key.starts_with("いたし")||
             p.key.starts_with("しま")||p.key.starts_with("しませ")||
             p.key.starts_with("でき")||p.key.starts_with("する")))return;
        if(action.size()<p.key.size()+3*kKana||!action.ends_with(p.key))return;
        if(!ending||p.key.size()>ending->key.size())ending=p;
      };
      for(const auto& p:kEndings)ending_candidate(p);
      for(const auto& p:kLongAuxiliaryEndings)ending_candidate(p);
      if(!ending)continue;
      const View action_head=View(action).substr(0,action.size()-ending->key.size());
      const auto stem=actions.Lookup(action_head);
      if(stem.surface.empty()||stem.cost>4200||
         native!=stem.surface+std::string(ending->surface))continue;
      if(answer)return std::nullopt;
      // Reversible display is restricted to reviewed exact noun, one
      // repeat or a well-anchored omitted small kana/long vowel. General
      // omission, bare-vowel substitutions, transposes are explicit only.
      const bool small_omission=omitted&&(missing_kana=="っ"||missing_kana=="ゃ"||
          missing_kana=="ゅ"||missing_kana=="ょ"||missing_kana=="う");
      const bool preview=reviewed&&(repeated||small_omission)&&
          IsReversibleLiveReadingEdit(typed,target,true);
      std::string result=noun.surface+std::string(marker)+native;
      if(result.size()>kShortClauseSurfaceBytes)return std::nullopt;
      answer=PersonalSuffixMatch{offsets[i],Suggestion{Kind::kReading,
          std::move(result),false,preview}};
    }
  }
  return answer;
}

std::optional<PersonalSuffixMatch> RepairNativeCaseAction(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary) {
  if(!policy.aggressive_candidates()||app_style>=4||
     units.size()<2||units.size()>kShortClauseUnits)return std::nullopt;
  size_t total=0,surface_bytes=0,offset=0;
  std::optional<size_t> start;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||u.surface.empty()||!IsKana(u.reading)||
       u.reading.size()>kShortClauseReadingBytes-total||
       u.surface.size()>kShortClauseSurfaceBytes-surface_bytes)return std::nullopt;
    total+=u.reading.size();surface_bytes+=u.surface.size();
    if(i+1==units.size())continue;
    for(View marker:{"に","へ","で","と"}){
      if(!u.reading.ends_with(marker)||!u.surface.ends_with(marker))continue;
      // A merged particle must be exactly the extra suffix after the
      // native noun content. A split particle must follow a complete
      // verified noun. Neither verb te/de nor a word merely ending in に
      // qualifies. Do not use an earlier particle if a later one fails.
      if(!u.particle_right)continue;
      start.reset();
      const bool merged=u.noun_left&&!u.predicate_left&&
        u.content_key.size()>=2*kKana&&!u.content_value.empty()&&
        u.reading.size()==u.content_key.size()+marker.size()&&
        u.surface.size()==u.content_value.size()+marker.size()&&
        u.reading.starts_with(u.content_key)&&u.surface.starts_with(u.content_value);
      bool split=false;
      if(i>0&&u.reading==marker&&u.surface==marker&&u.particle_left){
        const auto& noun=units[i-1];
        split=noun.noun_left&&noun.noun_right&&!noun.predicate_left&&
          !noun.predicate_right&&noun.reading.size()>=2*kKana&&
          noun.reading==noun.content_key&&noun.surface==noun.content_value;
      }
      if(merged||split){start=i+1;offset=total;}
    }
  }
  if(!start)return std::nullopt;
  std::string action,native;
  for(size_t i=*start;i<units.size();++i){action+=units[i].reading;native+=units[i].surface;}
  // This route extends only vetted reading grammar, not lexical changes or
  // style alternatives. The unchanged prefix required by the existing
  // live-correction gates must independently appear in the native action.
  auto r=Suggest({action,policy,false,app_style,false,{}},dictionary);
  if(!r||r->kind!=Kind::kReading||r->after_object||
     !r->reversible_live_preview||r->live_preview_required_prefix.empty()||
     !native.starts_with(r->live_preview_required_prefix)||r->value==native)return std::nullopt;
  return PersonalSuffixMatch{offset,std::move(*r)};
}

std::optional<NativeClauseRepair> RepairLongNativeWorkObject(
    std::span<const NativeParticleUnit> units,CorrectionPolicy policy,
    uint32_t app_style,const StemDictionary& nominals,const StemDictionary& actions){
  if(!policy.aggressive_candidates()||app_style>=4||units.size()<3||
     units.size()>kLongClauseUnits)return std::nullopt;
  size_t bytes=0,surface=0;
  std::optional<size_t> begin;
  // Only the last actual case marker can establish a scope. A later
  // uncorroborated object を or native particle boundary clears it rather
  // than allowing an earlier typo to consume unrelated converted text.
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>kLongClauseReadingBytes-bytes||
       u.surface.size()>kLongClauseSurfaceBytes-surface)return std::nullopt;
    bytes+=u.reading.size();surface+=u.surface.size();
    if(u.reading.find("を")!=View::npos)begin.reset();
    for(View marker:{"を","に","へ","で","と"}){
      if(!u.reading.ends_with(marker)||!u.particle_right)continue;
      begin.reset();
      if(i+1>=units.size()||!u.surface.ends_with(marker))continue;
      if(u.reading==marker){
        if(i==0||u.surface!=marker||!u.particle_left)continue;
        const auto& n=units[i-1];
        if(n.noun_left&&n.noun_right&&!n.predicate_left&&!n.predicate_right&&
           n.reading==n.surface&&n.reading==n.content_key&&n.surface==n.content_value)
          begin=i-1;
      }else if(u.noun_left&&!u.predicate_left&&u.reading==u.surface&&
               u.content_key==u.content_value&&u.content_key.size()+marker.size()==u.reading.size()&&
               u.reading.starts_with(u.content_key))
        begin=i;
    }
  }
  if(units.size()<=kShortClauseUnits&&bytes<=kShortClauseReadingBytes)return std::nullopt;
  if(!begin||*begin==0||units.size()-*begin>kShortClauseUnits)return std::nullopt;
  const auto scoped=units.subspan(*begin);
  auto fixed=RepairNativeWorkObject(scoped,policy,app_style,nominals,actions);
  if(!fixed||fixed->offset!=0||fixed->suggestion.kind!=Kind::kReading)return std::nullopt;
  // A long composition is never reversible live preedit. It is an
  // explicit candidate for the verified suffix only, retaining all prior
  // native segmentation and text.
  return NativeClauseRepair{*begin,std::move(fixed->suggestion.value)};
}

std::optional<NativeClauseRepair> RepairPunctuatedNativeWorkObjects(
    std::span<const NativeClauseUnit> marks,std::span<const NativeParticleUnit> units,
    CorrectionPolicy policy,uint32_t app_style,const StemDictionary& nominals,
    const StemDictionary& actions){
  if(!policy.aggressive_candidates()||app_style>=4||units.size()<3||
     units.size()!=marks.size()||units.size()>kLongClauseUnits)return std::nullopt;
  size_t bytes=0,surface=0;
  bool marked=false;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];const auto& m=marks[i];
    if(u.reading!=m.reading||u.surface!=m.surface||u.reading.empty()||u.surface.empty()||
       u.reading.size()>kLongClauseReadingBytes-bytes||
       u.surface.size()>kLongClauseSurfaceBytes-surface)return std::nullopt;
    bytes+=u.reading.size();surface+=u.surface.size();
    if(m.mark){
      if(u.reading!=u.surface||
         (u.reading!="、"&&u.reading!="。"&&u.reading!="！"&&u.reading!="？"))return std::nullopt;
      marked=true;
    }else if(!IsKana(u.reading))return std::nullopt;
  }
  if(!marked)return std::nullopt;
  const size_t limit=units.size()>kShortClauseUnits||bytes>kShortClauseReadingBytes?
      kLongClauseSurfaceBytes:kShortClauseSurfaceBytes;
  size_t first=units.size(),cursor=0,repairs=0;
  std::string output;
  for(size_t from=0,end=0;end<=units.size();++end){
    if(end<units.size()&&!marks[end].mark)continue;
    bool following=false;
    for(size_t i=end+1;i<units.size();++i)following|=!marks[i].mark;
    // A trailing comma indicates an unfinished clause. Its reading stays
    // verbatim even when another completed clause was already repaired.
    if(end<units.size()&&!following&&marks[end].reading=="、")break;
    const auto scoped=units.subspan(from,end-from);
    size_t scope_bytes=0;for(const auto& u:scoped)scope_bytes+=u.reading.size();
    std::optional<NativeClauseRepair> fixed;
    if(scoped.size()>kShortClauseUnits||scope_bytes>kShortClauseReadingBytes)
      fixed=RepairLongNativeWorkObject(scoped,policy,app_style,nominals,actions);
    else if(auto match=RepairNativeWorkObject(scoped,policy,app_style,nominals,actions)){
      size_t offset=0;
      for(size_t i=0;i<scoped.size();++i){
        if(offset==match->offset){fixed=NativeClauseRepair{i,std::move(match->suggestion.value)};break;}
        offset+=scoped[i].reading.size();
      }
    }
    if(fixed){
      // One candidate may preserve multiple independent complete clauses.
      // Keep the work bounded and do not publish a partial batch.
      if(++repairs>4||fixed->start>=scoped.size())return std::nullopt;
      const size_t start=from+fixed->start;
      if(first==units.size()){first=start;cursor=start;}
      for(;cursor<start;++cursor)output.append(units[cursor].surface);
      output.append(fixed->value);cursor=end;
      if(output.size()>limit)return std::nullopt;
    }
    from=end+1;
  }
  if(first==units.size())return std::nullopt;
  for(;cursor<units.size();++cursor)output.append(units[cursor].surface);
  if(output.size()>limit)return std::nullopt;
  return NativeClauseRepair{first,std::move(output)};
}

std::optional<NativeClauseRepair> RepairLongNativeCaseAction(
    std::span<const NativeParticleUnit> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary) {
  if(!policy.aggressive_candidates()||app_style>=4||units.size()<3||
     units.size()>kLongClauseUnits)return std::nullopt;
  size_t reading_bytes=0,surface_bytes=0;
  std::optional<size_t> boundary;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||u.surface.empty()||!IsKana(u.reading)||
       u.reading.size()>kLongClauseReadingBytes-reading_bytes||
       u.surface.size()>kLongClauseSurfaceBytes-surface_bytes)return std::nullopt;
    reading_bytes+=u.reading.size();surface_bytes+=u.surface.size();
    // Do not jump over a later object or actual native case marker.
    if(u.reading.find("を")!=View::npos)boundary.reset();
    for(View marker:{"に","へ","で","と"}){
      if(u.particle_right&&u.reading.ends_with(marker)){
        boundary.reset();
        if(u.surface.ends_with(marker))boundary=i;
      }
    }
  }
  if(units.size()<=kShortClauseUnits&&reading_bytes<=kShortClauseReadingBytes)
    return std::nullopt;
  if(!boundary||*boundary+1>=units.size())return std::nullopt;
  const auto& particle=units[*boundary];
  const bool split=particle.reading==particle.surface&&
    (particle.reading=="に"||particle.reading=="へ"||particle.reading=="で"||particle.reading=="と");
  if(split&&*boundary==0)return std::nullopt;
  const size_t begin=*boundary-(split?1:0);
  if(units.size()-begin>kShortClauseUnits)return std::nullopt;
  const auto scoped=units.subspan(begin);
  auto match=RepairNativeCaseAction(scoped,policy,app_style,dictionary);
  if(!match)return std::nullopt;
  size_t witness_offset=0;
  for(size_t i=begin;i<=*boundary;++i)witness_offset+=units[i].reading.size();
  if(match->offset!=witness_offset)return std::nullopt;
  // Unlike a short scoped repair, a long composition is never eligible
  // for preedit preview; return only the candidate value and exact span.
  return NativeClauseRepair{*boundary+1,std::move(match->suggestion.value)};
}

std::optional<Suggestion> SuggestAfterMultipleObjects(
    const Input& input, size_t native_action_offset,
    const StemDictionary& dictionary) {
  // A raw substring or earlier object must not establish a native boundary.
  // Reuse the existing single-object grammar and dictionary gates without
  // interpreting or converting any earlier part of the composition.
  const View reading = input.reading;
  if (input.prediction || !input.policy.aggressive_candidates() ||
      input.app_style >= 4 || input.after_object_top.empty() ||
      reading.size() > kShortClauseReadingBytes || !IsKana(reading) ||
      native_action_offset < 3*kKana || native_action_offset >= reading.size() ||
      native_action_offset % kKana != 0 ||
      reading.substr(native_action_offset-kKana,kKana) != "を" ||
      reading.find("を",native_action_offset) != View::npos) {
    return std::nullopt;
  }
  const size_t marker = native_action_offset-kKana;
  const size_t previous = reading.rfind("を",marker-1);
  if (previous == View::npos || previous+kKana+2*kKana > marker) {
    return std::nullopt;
  }
  Input scoped = input;
  scoped.reading = reading.substr(previous+kKana);
  auto result = Suggest(scoped,dictionary);
  // Only the existing scoped reading-repair path can be reused. In
  // particular, never consume a style suggestion or a whole-reading repair.
  if (!result || result->kind != Kind::kReading || !result->after_object)
    return std::nullopt;
  return result;
}

std::optional<NativeClauseRepair> RepairLongNativeObjectTail(
    std::span<const NativeReadingSegment> units, CorrectionPolicy policy,
    uint32_t app_style, const StemDictionary& dictionary) {
  if (!policy.aggressive_candidates() || app_style>=4 || units.size()<3 ||
      units.size()>kLongClauseUnits) return std::nullopt;
  size_t reading_bytes=0,surface_bytes=0;
  std::optional<size_t> marker;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||u.surface.empty()||!IsKana(u.reading)||
       u.reading.size()>kLongClauseReadingBytes-reading_bytes||
       u.surface.size()>kLongClauseSurfaceBytes-surface_bytes)return std::nullopt;
    reading_bytes+=u.reading.size();surface_bytes+=u.surface.size();
    if(u.reading.find("を")!=View::npos){
      // Only an actual native terminal particle is a boundary. If a
      // later raw occurrence is not corroborated, the earlier one cannot
      // be substituted for the last native object.
      marker.reset();
      if(u.reading.ends_with("を")&&u.surface.ends_with("を"))marker=i;
    }
  }
  if(units.size()<=kShortClauseUnits&&reading_bytes<=kShortClauseReadingBytes)
    return std::nullopt;
  if(!marker||*marker==0||*marker+1>=units.size())return std::nullopt;
  const size_t target=*marker+1;
  size_t scope_start=*marker;
  if(units[scope_start].reading=="を")--scope_start;
  if(units.size()-scope_start>kShortClauseUnits)return std::nullopt;
  std::string scoped,native_action;
  for(size_t i=scope_start;i<units.size();++i){
    scoped+=units[i].reading;
    if(i>=target)native_action+=units[i].surface;
  }
  if(scoped.size()>kShortClauseReadingBytes||
     native_action.size()>kShortClauseSurfaceBytes)return std::nullopt;
  const size_t action_offset=scoped.size()-[&]{
    size_t n=0;for(size_t i=target;i<units.size();++i)n+=units[i].reading.size();
    return n;
  }();
  // This short slice must contain exactly the one final verified particle.
  const size_t one=scoped.find("を");
  if(one==View::npos||one<2*kKana||one+kKana!=action_offset||
     scoped.find("を",action_offset)!=View::npos)return std::nullopt;
  const auto result=Suggest({scoped,policy,false,app_style,false,units[target].surface},dictionary);
  if(!result||result->kind!=Kind::kReading||!result->after_object||
     result->value==native_action||result->value.empty())return std::nullopt;
  return NativeClauseRepair{target,result->value};
}

// Exact native prediction after an already proven technical case marker.
// The caller must verify the earlier technical term and particle separately.
std::optional<Suggestion> PredictNativeActionCompletion(View typed,View native,
    const StemDictionary& dictionary,bool require_chain){
  if(!IsKana(typed)||native.empty()||native.size()>kShortClauseSurfaceBytes)
    return std::nullopt;
  LookupBudget lookup(dictionary);
  auto result=ExactProductiveWorkPrediction(typed,lookup,native);
  if(!result.witnessed||result.conflict||!result.value||(require_chain&&result.chain_steps<2)||
     !native.starts_with(result.native_head)||
     (native!=result.native_head+result.typed_tail&&!result.value->starts_with(native))||
     *result.value==native||result.value->size()>kShortClauseSurfaceBytes)
    return std::nullopt;
  return Suggestion{Kind::kCompletion,std::move(*result.value)};
}

std::optional<Suggestion> PredictNativeCaseCompletion(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::array<size_t,kShortClauseUnits> key_ends{},value_ends{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    ka+=u.reading.size();va+=u.surface.size();key_ends[i]=ka;value_ends[i]=va;
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  const auto nominal_shape=[](const CollapsedGrammarUnit& u){
    return u.content_reading.size()>=2*kKana&&u.content_reading.size()<=9*kKana&&
      IsKana(u.content_reading)&&u.content_reading!=u.content_surface&&
      IsActionSurface(u.content_surface);
  };
  struct Boundary {size_t end;View noun,surface,marker;};
  std::optional<Boundary> boundary;
  for(size_t i=0;i+1<units.size();++i){
    const auto& u=units[i];
    for(View marker:{"を","に","へ","で","と","は","が","も"}){
      if(nominal_shape(u)&&u.reading.substr(u.content_reading.size())==marker&&
         u.surface.substr(u.content_surface.size())==marker)
        boundary=Boundary{i,u.content_reading,u.content_surface,marker};
      else if(i>0&&u.reading==marker&&u.surface==marker&&
              (u.content_reading.empty()||(u.content_reading==marker&&u.content_surface==marker))){
        const auto& prev=units[i-1];
        if(nominal_shape(prev)&&prev.reading==prev.content_reading&&prev.surface==prev.content_surface)
          boundary=Boundary{i,prev.content_reading,prev.content_surface,marker};
      }
    }
  }
  if(!boundary)return std::nullopt;
  const size_t key=key_ends[boundary->end],value=value_ends[boundary->end];
  const auto tail=typed.substr(key),native_tail=native.substr(value);
  // No guessed boundary if the latest actual nominal/particle pairing is
  // not independently confirmed. Do not fall back to an earlier object.
  if(!witness.Confirms(boundary->noun,boundary->surface,CollapsedCaseRole::kNominal)||
     !witness.Confirms(boundary->marker,boundary->marker,CollapsedCaseRole::kParticle))return std::nullopt;
  LookupBudget lookup(dictionary);
  auto result=ExactProductiveWorkPrediction(tail,lookup,native_tail);
  if(!result.witnessed||result.conflict||!result.value||
     !native_tail.starts_with(result.native_head))return std::nullopt;
  // Native action spelling must corroborate the dictionary result. Either
  // its whole typed grammar tail is still raw kana, or the existing native
  // surface is an exact prefix of the complete predicted surface.
  if(native_tail!=result.native_head+result.typed_tail&&!result.value->starts_with(native_tail))
    return std::nullopt;
  std::string completed(native.substr(0,value));completed+=*result.value;
  if(completed==native||completed.size()>kShortClauseSurfaceBytes)return std::nullopt;
  return Suggestion{Kind::kCompletion,std::move(completed)};
}

// All units/technical spelling have been validated by the caller's exact
// catalog witness. Restrict the completion to a witnessed suffix; the
// mixed prefix is reproduced byte for byte, not converted a second time.
std::optional<Suggestion> PredictMixedWorkCompletion(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,size_t mixed_key,size_t mixed_value,
    bool technical_head_verified,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.size()>kShortClauseSurfaceBytes||!mixed_key||!mixed_value||
     mixed_key>=typed.size()||mixed_value>=native.size())return std::nullopt;
  size_t ka=0,va=0,start=0;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty())return std::nullopt;
    ka+=u.reading.size();va+=u.surface.size();
    if(ka==mixed_key&&va==mixed_value)start=i+1;
  }
  if(ka!=typed.size()||va!=native.size()||start==0||start>=units.size())return std::nullopt;
  ka=mixed_key;va=mixed_value;
  auto completion=PredictNativeCaseCompletion(typed.substr(ka),native.substr(va),
      units.subspan(start),dictionary,witness);
  if(!completion){
    if(!technical_head_verified)return std::nullopt;
    const auto& term=units[start-1];
    auto marker=term.reading.substr(term.content_reading.size());
    if(marker!=term.surface.substr(term.content_surface.size()))return std::nullopt;
    if(marker.empty()){
      const auto& next=units[start];
      if(next.reading!=next.surface||
         (!next.content_reading.empty()&&(next.reading!=next.content_reading||next.surface!=next.content_surface)))
        return std::nullopt;
      marker=next.reading;ka+=next.reading.size();va+=next.surface.size();
    }
    constexpr View cases[]={"を","に","へ","で","と","は","が","も"};
    if(std::find(std::begin(cases),std::end(cases),marker)==std::end(cases)||
       !witness.Confirms(marker,marker,CollapsedCaseRole::kParticle))return std::nullopt;
    completion=PredictNativeActionCompletion(typed.substr(ka),native.substr(va),dictionary);
  }
  if(!completion||completion->kind!=Kind::kCompletion)return std::nullopt;
  std::string full(native.substr(0,va));full+=completion->value;
  if(full==native||full.size()>kShortClauseSurfaceBytes)return std::nullopt;
  return Suggestion{Kind::kCompletion,std::move(full)};
}

std::optional<Suggestion> RepairCollapsedRepeatedAction(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::array<NativeParticleUnit,kShortClauseUnits> exact{};
  std::array<size_t,kShortClauseUnits> key_offsets{},value_offsets{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    key_offsets[i]=ka;value_offsets[i]=va;
    exact[i]={u.reading,u.surface,u.content_reading,u.content_surface};
    ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  for(size_t i=0;i+1<units.size();++i){
    auto& first=exact[i];auto& second=exact[i+1];
    if(first.reading!=first.content_key||first.surface!=first.content_value||
       first.reading.size()<6||first.reading.size()>27||!IsActionSurface(first.surface)||
       second.content_key!=first.reading||second.content_value!=first.surface)continue;
    if(i>0&&exact[i-1].reading==first.reading&&exact[i-1].surface==first.surface)continue;
    const auto stem=dictionary.Lookup(first.reading);
    if(stem.surface!=first.surface||stem.cost>4200)continue;
    first.noun_left=first.noun_right=first.confirmed_action=true;
    second.noun_left=true;
    if(second.reading==second.content_key&&second.surface==second.content_value)second.noun_right=true;
  }
  const auto repaired=RepairNativeRepeatedAction(
      std::span<const NativeParticleUnit>(exact.data(),units.size()));
  if(!repaired)return std::nullopt;
  for(size_t i=0;i<units.size();++i)if(key_offsets[i]==repaired->offset){
    std::string out(native.substr(0,value_offsets[i]));out+=repaired->suggestion.value;
    if(out==native||out.size()>kShortClauseSurfaceBytes)return std::nullopt;
    return Suggestion{Kind::kReading,std::move(out),false,false};
  }
  return std::nullopt;
}

std::optional<Suggestion> RepairCollapsedRepeatedCasePhrase(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness){
  if(units.size()<3||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::array<NativeParticleUnit,kShortClauseUnits> exact{};
  std::array<size_t,kShortClauseUnits> key_offsets{},value_offsets{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    key_offsets[i]=ka;value_offsets[i]=va;
    exact[i]={u.reading,u.surface,u.content_reading,u.content_surface};
    ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  struct Phrase {View key,value,particle;size_t start,end;};
  auto phrase=[&](size_t i)->std::optional<Phrase>{
    if(i>=units.size())return std::nullopt;
    const auto& n=exact[i];
    if(n.content_key.size()<6||n.content_key.size()>27||!IsActionSurface(n.content_value)||
       n.content_key==n.content_value)return std::nullopt;
    constexpr View particles[]={"を","に","で","へ","が"};
    for(auto particle:particles){
      if(n.reading==std::string(n.content_key)+std::string(particle)&&
         n.surface==std::string(n.content_value)+std::string(particle))
        return Phrase{n.content_key,n.content_value,particle,i,i+1};
      if(i+1<units.size()&&n.reading==n.content_key&&n.surface==n.content_value){
        const auto& p=exact[i+1];
        if(p.reading==particle&&p.surface==particle&&
           (p.content_key.empty()||(p.content_key==p.reading&&p.content_value==p.surface)))
          return Phrase{n.content_key,n.content_value,particle,i,i+2};
      }
    }
    return std::nullopt;
  };
  auto same=[](const Phrase& a,const Phrase& b){return a.key==b.key&&a.value==b.value&&a.particle==b.particle;};
  std::optional<std::pair<Phrase,Phrase>> pair;
  for(size_t i=0;i<units.size();++i){
    const auto a=phrase(i);if(!a)continue;
    const auto b=phrase(a->end);if(!b||!same(*a,*b))continue;
    if(pair)return std::nullopt;
    if(const auto third=phrase(b->end);third&&same(*a,*third))return std::nullopt;
    pair=std::pair{*a,*b};
  }
  if(!pair)return std::nullopt;
  const auto& [a,b]=*pair;
  if(b.end>=units.size()||!witness.Confirms(a.key,a.value,CollapsedCaseRole::kNominal)||
     !witness.Confirms(a.particle,a.particle,CollapsedCaseRole::kParticle))return std::nullopt;
  auto& head=exact[b.end];
  if(head.content_key.empty()||head.content_key==head.content_value||
     !witness.Confirms(head.content_key,head.content_value,CollapsedCaseRole::kPredicate))return std::nullopt;
  for(const auto& part:{a,b}){
    auto& noun=exact[part.start];noun.noun_left=true;
    if(part.end==part.start+1)noun.particle_right=true;
    else{
      noun.noun_right=true;
      auto& particle=exact[part.start+1];particle.particle_left=particle.particle_right=true;
    }
  }
  head.predicate_left=head.predicate_right=true;
  const auto repaired=RepairNativeRepeatedCasePhrase(
      std::span<const NativeParticleUnit>(exact.data(),units.size()));
  if(!repaired)return std::nullopt;
  for(size_t i=0;i<units.size();++i)if(key_offsets[i]==repaired->offset){
    std::string out(native.substr(0,value_offsets[i]));out+=repaired->suggestion.value;
    if(out==native||out.size()>kShortClauseSurfaceBytes)return std::nullopt;
    return Suggestion{Kind::kReading,std::move(out),false,false};
  }
  return std::nullopt;
}

std::optional<Suggestion> RepairCollapsedDuplicateParticle(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness,bool allow_reversible_preview){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::array<size_t,kShortClauseUnits> key_offsets{},value_offsets{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    key_offsets[i]=ka;value_offsets[i]=va;ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  // A marker-only unit may have no lexical content or equal exact content.
  auto raw=[&](size_t j,View text){
    if(j>=units.size())return false;
    const auto& u=units[j];
    return u.reading==text&&u.surface==text&&
           (u.content_reading.empty()||(u.content_reading==text&&u.content_surface==text));
  };
  struct Edit {size_t noun,end,erase,erase_key;View marker;};
  std::optional<Edit> edit;
  constexpr View markers[]={"を","に","で","へ","が"};
  for(size_t i=0;i<units.size();++i){
    const auto& n=units[i];
    if(n.content_reading.size()<6||n.content_reading.size()>27||
       n.content_reading==n.content_surface||!IsActionSurface(n.content_surface))continue;
    const auto nk=n.reading.substr(n.content_reading.size());
    const auto nv=n.surface.substr(n.content_surface.size());
    for(View marker:markers){
      const std::string twice=std::string(marker)+std::string(marker);
      size_t end=0,erase=0,erase_key=0;
      if(nk==twice&&nv==twice){end=i+1;erase=value_offsets[i]+n.surface.size()-marker.size();erase_key=key_offsets[i]+n.reading.size()-marker.size();}
      else if(nk==marker&&nv==marker&&raw(i+1,marker)){end=i+2;erase=value_offsets[i+1];erase_key=key_offsets[i+1];}
      else if(nk.empty()&&nv.empty()&&raw(i+1,twice)){end=i+2;erase=value_offsets[i+1]+marker.size();erase_key=key_offsets[i+1]+marker.size();}
      else if(nk.empty()&&nv.empty()&&raw(i+1,marker)&&raw(i+2,marker)){end=i+3;erase=value_offsets[i+2];erase_key=key_offsets[i+2];}
      else continue;
      // A third marker or any independent duplicate is not a single edit.
      if(end<units.size()&&units[end].reading.starts_with(marker)&&units[end].surface.starts_with(marker))return std::nullopt;
      if(edit)return std::nullopt;
      edit=Edit{i,end,erase,erase_key,marker};
    }
  }
  if(!edit||edit->end>=units.size())return std::nullopt;
  const auto& n=units[edit->noun];const auto& head=units[edit->end];
  if(head.content_reading.empty()||head.content_reading==head.content_surface||
     !witness.Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
     !witness.Confirms(edit->marker,edit->marker,CollapsedCaseRole::kParticle)||
     !witness.Confirms(head.content_reading,head.content_surface,CollapsedCaseRole::kPredicate))return std::nullopt;
  constexpr View endings[]={"ます","ました","ません","ませんでした","ましょう",
    "ますか","ましたか","ませんか","ませんでしたか","ください",
    "いただけますか","いただけませんか","いただけましたか","いただけませんでした"};
  std::string tail_key,tail_value;
  for(size_t j=edit->end;j<units.size();++j){tail_key+=units[j].reading;tail_value+=units[j].surface;}
  bool complete=false;
  for(View ending:endings)if(tail_key.size()>=head.content_reading.size()+ending.size()&&
    tail_value.size()>=head.content_surface.size()+ending.size()&&tail_key.ends_with(ending)&&tail_value.ends_with(ending))complete=true;
  if(!complete||native.substr(edit->erase,edit->marker.size())!=edit->marker)return std::nullopt;
  std::string out(native);out.erase(edit->erase,edit->marker.size());
  if(out==native||out.empty()||out.size()>kShortClauseSurfaceBytes)return std::nullopt;
  // The corrected reading is NOT inferred from the converted surface.
  // It must be reconstructed by removing the same independently proven
  // second marker from the original reading, with all other bytes intact.
  bool preview=false;
  if(allow_reversible_preview&&typed.substr(edit->erase_key,edit->marker.size())==edit->marker){
    std::string corrected(typed);corrected.erase(edit->erase_key,edit->marker.size());
    preview=IsReversibleLiveReadingEdit(typed,corrected);
  }
  return Suggestion{Kind::kReading,std::move(out),false,preview};
}

std::optional<Suggestion> RepairCollapsedDuplicateConnective(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const CollapsedCaseWitness& witness){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::array<size_t,kShortClauseUnits> value_offsets{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    value_offsets[i]=va;ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  auto raw=[&](size_t j,View text){
    if(j>=units.size())return false;
    const auto& u=units[j];
    return u.reading==text&&u.surface==text&&
      (u.content_reading.empty()||(u.content_reading==text&&u.content_surface==text));
  };
  auto predicate=[&](const CollapsedGrammarUnit& u){
    return u.content_reading.size()>=2*kKana&&u.content_reading!=u.content_surface&&
      witness.Confirms(u.content_reading,u.content_surface,CollapsedCaseRole::kPredicate);
  };
  auto nominal=[&](const CollapsedGrammarUnit& u){
    return u.content_reading.size()>=2*kKana&&u.content_reading.size()<=27&&
      u.content_reading!=u.content_surface&&IsActionSurface(u.content_surface)&&
      witness.Confirms(u.content_reading,u.content_surface,CollapsedCaseRole::kNominal);
  };
  constexpr View prior_endings[]={"しました","しませんでした","します","しません",
      "ました","ませんでした","ます","ません","した","た","だ",
      "したいです","したくないです","できません","できませんでした",
      "です","でした","ではありません","ではありませんでした","でございます"};
  constexpr View prior_copulas[]={"です","でした","ではありません","ではありませんでした","でございます"};
  constexpr View markers[]={"ので","から","けれど","けど","のに","けれども","けども"};
  struct Edit{size_t index,end,erase;View marker;bool copula;};
  std::optional<Edit> edit;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.content_reading.empty()||u.content_reading==u.content_surface)continue;
    const auto rk=u.reading.substr(u.content_reading.size()),rv=u.surface.substr(u.content_surface.size());
    if(rk!=rv)continue;
    for(View ending:prior_endings)for(View marker:markers){
      const std::string one=std::string(ending)+std::string(marker),two=one+std::string(marker),
          twice=std::string(marker)+std::string(marker);
      size_t end=0,erase=0;
      if(rk==two){end=i+1;erase=value_offsets[i]+u.surface.size()-marker.size();}
      else if(rk==one&&raw(i+1,marker)){end=i+2;erase=value_offsets[i+1];}
      else if(rk==ending&&raw(i+1,twice)){end=i+2;erase=value_offsets[i+1]+marker.size();}
      else if(rk==ending&&raw(i+1,marker)&&raw(i+2,marker)){end=i+3;erase=value_offsets[i+2];}
      else if(rk.empty()&&raw(i+1,two)){end=i+2;erase=value_offsets[i+1]+one.size();}
      else if(rk.empty()&&raw(i+1,one)&&raw(i+2,marker)){end=i+3;erase=value_offsets[i+2];}
      else if(rk.empty()&&raw(i+1,ending)&&raw(i+2,twice)){end=i+3;erase=value_offsets[i+2]+marker.size();}
      else if(rk.empty()&&raw(i+1,ending)&&raw(i+2,marker)&&raw(i+3,marker)){end=i+4;erase=value_offsets[i+3];}
      else continue;
      if(end<units.size()&&units[end].reading.starts_with(marker)&&units[end].surface.starts_with(marker))return std::nullopt;
      if(edit)return std::nullopt;
      edit=Edit{i,end,erase,marker,std::find(std::begin(prior_copulas),std::end(prior_copulas),ending)!=std::end(prior_copulas)};
    }
  }
  if(!edit||edit->end>=units.size()||!(edit->copula?nominal(units[edit->index]):predicate(units[edit->index]))||
     !witness.Confirms(edit->marker,edit->marker,CollapsedCaseRole::kConnective))return std::nullopt;
  // A real following clause often starts with an object or location.
  // Admit at most two complete, independently witnessed ordinary
  // noun+case-particle phrases before the final predicate. The intervening
  // text is copied exactly, never generated or inferred from its reading.
  auto case_phrase=[&](size_t i)->std::optional<size_t>{
    if(i>=units.size())return std::nullopt;
    const auto& n=units[i];
    if(n.content_reading.size()<2*kKana||n.content_reading.size()>27||
       n.content_reading==n.content_surface||!IsActionSurface(n.content_surface))return std::nullopt;
    const auto k=n.reading.substr(n.content_reading.size()),v=n.surface.substr(n.content_surface.size());
    if(k!=v)return std::nullopt;
    constexpr View particles[]={"を","に","で","へ","が","は","も"};
    for(View particle:particles){
      size_t end=0;
      if(k==particle)end=i+1;
      else if(k.empty()&&raw(i+1,particle))end=i+2;
      else continue;
      if(!witness.Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
         !witness.Confirms(particle,particle,CollapsedCaseRole::kParticle))return std::nullopt;
      return end;
    }
    return std::nullopt;
  };
  size_t next_index=edit->end;
  for(size_t count=0;count<2;++count){
    const auto phrase=case_phrase(next_index);
    if(!phrase)break;
    next_index=*phrase;
  }
  if(next_index>=units.size()||case_phrase(next_index))return std::nullopt;
  const auto& next=units[next_index];

  auto nk=next.reading.substr(next.content_reading.size()),nv=next.surface.substr(next.content_surface.size());
  if(nk!=nv)return std::nullopt;
  std::string continuation(nk);
  for(size_t j=next_index+1;j<units.size();++j){
    if(!raw(j,units[j].reading))return std::nullopt;
    continuation+=units[j].reading;
  }
  // Require a complete finite second predicate, not an open composition
  // or a raw homograph. No other text is regenerated.
  constexpr View final_endings[]={"します","しました","しません","しませんでした","してください","していただけますか",
     "ます","ました","ません","ませんでした","てください","ていただけますか","ますか","しますか","しましたか",
     "したいです","したくないです","できません","できました","できませんでした","していただけませんか",
     "していただけましたか","してもらえますか","してもらえませんか","しておきます","しております",
     "していません","していませんでした","しなければなりません","ていただけませんか","てもらえますか"};
  constexpr View final_copulas[]={"です","でした","ではありません","ではありませんでした","でございます",
     "ですか","でしたか","ではありませんか","でしょう","でしょうか"};
  const bool verbal=std::find(std::begin(final_endings),std::end(final_endings),continuation)!=std::end(final_endings);
  const bool copula=std::find(std::begin(final_copulas),std::end(final_copulas),continuation)!=std::end(final_copulas);
  const bool complete=(verbal&&predicate(next))||(copula&&nominal(next));
  if(!complete||native.substr(edit->erase,edit->marker.size())!=edit->marker)return std::nullopt;
  std::string out(native);out.erase(edit->erase,edit->marker.size());
  return Suggestion{Kind::kReading,std::move(out),false,false};
}

// The known action nouns must actually occur at native lexical
// boundaries. This is not a phrase rewrite: the verified preceding
// procedure and final lexical head are copied byte-for-byte, and only
// the complete raw auxiliary ending may be corrected.
std::optional<Suggestion> RepairNativeProceduralTail(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness* witness,bool allow_reversible_preview){
  if(units.size()<2||units.size()>kShortClauseUnits||!IsKana(typed)||
     native.empty()||native.size()>kShortClauseSurfaceBytes)return std::nullopt;
  std::array<size_t,kShortClauseUnits> keys{},values{};
  size_t ka=0,va=0;
  auto raw=[](const CollapsedGrammarUnit& u){
    return u.reading==u.surface&&(u.content_reading.empty()||
           (u.content_reading==u.reading&&u.content_surface==u.surface));
  };
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-ka||u.surface.size()>native.size()-va||
       typed.substr(ka,u.reading.size())!=u.reading||native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&!raw(u)))return std::nullopt;
    keys[i]=ka;values[i]=va;ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  size_t end=units.size();
  while(end>0&&raw(units[end-1]))--end;
  if(end==0)return std::nullopt;
  const auto& last=units[end-1];
  const size_t key_end=keys[end-1]+last.content_reading.size();
  const size_t value_end=values[end-1]+last.content_surface.size();
  const auto tail=typed.substr(key_end);
  if(tail.empty()||tail!=native.substr(value_end))return std::nullopt;
  LookupBudget lookup(dictionary);
  auto action=[&](const CollapsedGrammarUnit& u){
    if(std::find(std::begin(kWorkStemReadings),std::end(kWorkStemReadings),u.content_reading)
         ==std::end(kWorkStemReadings)||u.content_reading==u.content_surface)return false;
    const auto* stem=lookup.Get(u.content_reading);
    return stem&&stem->known&&!stem->surface.empty()&&stem->cost<=4200&&stem->surface==u.content_surface;
  };
  if(!action(last))return std::nullopt;
  // Each action may have its own native noun/case phrase. Only move the
  // connector boundary past at most two exact, independently dictionary-
  // confirmed immediate nominal phrases. Without the case witness retain
  // the original adjacent-action rule. Never invent or rewrite the object.
  auto preceding_case_starts=[&](size_t at)->std::vector<size_t>{
    std::vector<size_t> starts;
    if(!witness)return starts;
    constexpr View cases[]={"を","に","へ","で","と","は","が","も"};
    for(size_t phrases=0;at>0&&phrases<2;++phrases){
      size_t noun_at=at-1;
      const auto& immediate=units[noun_at];
      View marker;
      if(raw(immediate)&&std::find(std::begin(cases),std::end(cases),immediate.reading)!=std::end(cases)){
        if(noun_at==0)break;
        marker=immediate.reading;--noun_at;
        const auto& n=units[noun_at];
        if(n.reading!=n.content_reading||n.surface!=n.content_surface)break;
      }else{
        const auto rk=immediate.reading.substr(immediate.content_reading.size());
        const auto rv=immediate.surface.substr(immediate.content_surface.size());
        if(rk!=rv)break;
        marker=rk;
      }
      const auto& n=units[noun_at];
      if(std::find(std::begin(cases),std::end(cases),marker)==std::end(cases)||
         n.content_reading.size()<2*kKana||n.content_reading.size()>27||
         n.content_reading==n.content_surface||!IsActionSurface(n.content_surface)||
         !witness->Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
         !witness->Confirms(marker,marker,CollapsedCaseRole::kParticle))break;
      at=noun_at;starts.push_back(at);
    }
    return starts;
  };
  size_t count=1,boundary=end-1;
  while(boundary>0){
    std::optional<size_t> previous;
    bool ambiguous=false;
    // First try the actual adjacent connector. In particular split
    // 上で/前に are themselves nominal-looking units; don't consume them
    // as objects if their original connector is already witnessed.
    auto find_previous=[&](size_t connector_end){
      for(size_t i=connector_end;i>0;){
        --i;
        const auto& prior=units[i];
        if(prior.content_reading.empty()||prior.content_reading==prior.content_surface)continue;
        const size_t k=keys[i]+prior.content_reading.size(),v=values[i]+prior.content_surface.size();
        const auto connector=typed.substr(k,keys[connector_end]-k);
        if(connector.size()>6*kKana)break;
        bool known=false;
        for(const auto& p:kProcedureConnectors)known|=connector==p.key;
        if(!known)continue;
        if(previous||!ProcedureConnector(connector,native.substr(v,values[connector_end]-v))||!action(prior)){
          ambiguous=true;return;
        }
        previous=i;
      }
    };
    find_previous(boundary);
    if(ambiguous)return std::nullopt;
    if(!previous){
      for(const size_t connector_end:preceding_case_starts(boundary)){
        if(connector_end==0)break;
        find_previous(connector_end);
        if(ambiguous)return std::nullopt;
        if(previous)break;
      }
    }
    if(!previous)break;
    if(count==4)return std::nullopt;
    ++count;boundary=*previous;
  }
  if(count<2)return std::nullopt;
  // Reversible preedit requires an exact native chain from the start, or
  // at most two independently witnessed preceding noun+case phrases.
  // The explicit candidate can still preserve other preceding text.
  bool preview_scope=allow_reversible_preview&&boundary==0;
  if(allow_reversible_preview&&boundary>0&&witness){
    size_t i=0,phrases=0;
    for(;i<boundary&&phrases<2;++phrases){
      const auto& n=units[i];
      if(n.content_reading.size()<2*kKana||n.content_reading.size()>27||
         n.content_reading==n.content_surface||!IsActionSurface(n.content_surface))break;
      const auto rk=n.reading.substr(n.content_reading.size()),rv=n.surface.substr(n.content_surface.size());
      View marker;size_t next=i+1;
      if(rk==rv&&!rk.empty())marker=rk;
      else if(rk.empty()&&rv.empty()&&next<boundary&&raw(units[next])){
        marker=units[next].reading;++next;
      }
      constexpr View cases[]={"を","に","へ","で","と","は","が","も"};
      if(std::find(std::begin(cases),std::end(cases),marker)==std::end(cases)||
         !witness->Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
         !witness->Confirms(marker,marker,CollapsedCaseRole::kParticle))break;
      i=next;
    }
    preview_scope=i==boundary;
  }
  std::optional<std::string> chosen;bool conflict=false,preview=true;
  auto offer=[&](View prefix,auto repair){
    if(!tail.starts_with(prefix))return;
    const auto suffix=tail.substr(prefix.size());
    if(suffix.empty())return;
    bool eligible=false;
    auto changed=repair(suffix,suffix,&eligible);
    if(!changed||*changed==suffix)return;
    std::string result(prefix);result+=*changed;
    if(chosen&&*chosen!=result)conflict=true;
    else{
      // A fully raw-kana, one-edit reversible ending only. No compound
      // correction, inferred reading for a kanji surface, or partial input.
      preview&=eligible&&IsReversibleLiveReadingEdit(tail,result);
      chosen=std::move(result);
    }
  };
  // Keep the typed conjugation and grammatical polarity. These are the
  // same reviewed finite-auxiliary repair families used for single native
  // verbs; we merely extend their scope to a verified procedural chain.
  if(tail.starts_with("して"))offer("して",RepairTeFormAuxiliary);
  else if(tail.starts_with("する"))offer("する",RepairNativeTerminalClause);
  else if(tail.starts_with("し")){
    // "した" is also the beginning of desire/past-conditional forms.
    // Examine both exact families and decline any disagreement.
    offer("した",RepairNativePastClause);
    offer("し",RepairNativePoliteAuxiliary);
    offer("し",RepairNativeNegativeAuxiliary);
    offer("し",RepairNativeDesireAuxiliary);
  }
  if(conflict||!chosen)return std::nullopt;
  std::string value(native.substr(0,value_end));value+=*chosen;
  if(value==native||value.size()>kShortClauseSurfaceBytes)return std::nullopt;
  const bool reversible=preview_scope&&preview;
  return Suggestion{Kind::kReading,std::move(value),false,reversible,
      reversible?std::string(native.substr(0,value_end)):std::string()};
}

std::optional<NativeMixedSpan> MixedCorrectionSpan(
    View typed,View native,View corrected,std::span<const NativeReadingSegment> outer,
    size_t protected_value){
  if(outer.empty()||outer.size()>kShortClauseUnits||typed.empty()||native.empty()||
     corrected.empty()||typed.size()>kShortClauseReadingBytes||
     native.size()>kShortClauseSurfaceBytes||corrected.size()>kShortClauseSurfaceBytes||
     !protected_value||protected_value>=native.size()||corrected==native||
     !corrected.starts_with(native.substr(0,protected_value)))return std::nullopt;
  size_t ka=0,va=0;NativeMixedSpan span{0,0,0};
  for(size_t i=0;i<outer.size();++i){
    const auto& u=outer[i];
    if(u.reading.empty()||u.surface.empty()||u.reading.size()>typed.size()-ka||
       u.surface.size()>native.size()-va||typed.substr(ka,u.reading.size())!=u.reading||
       native.substr(va,u.surface.size())!=u.surface)return std::nullopt;
    // Select only a nonempty suffix. Prefix matching is byte-exact and all
    // offsets are validated outer-unit boundaries, never guessed kana.
    if(corrected.size()>va&&corrected.starts_with(native.substr(0,va)))span={i,ka,va};
    ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size()||corrected.substr(span.value_offset)==native.substr(span.value_offset))return std::nullopt;
  return span;
}

// Correct a mistyped *internal* connective only in a complete procedure.
// Keep the actual action nouns, intervening case phrases, already converted
// connectors and grammatical meaning. One witnessed internal edit can
// qualify for reversible preview; combined independent internal/final
// repairs stay explicit. No generated action or unconstrained spelling.
std::optional<Suggestion> RepairNativeProcedureConnectors(
    View typed,View native,std::span<const CollapsedGrammarUnit> units,
    const StemDictionary& dictionary,const CollapsedCaseWitness& witness,bool allow_reversible_preview){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  std::array<size_t,kShortClauseUnits+1> keys{},values{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];const size_t k=keys[i],v=values[i];
    if(u.reading.empty()||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-k||u.surface.size()>native.size()-v||
       typed.substr(k,u.reading.size())!=u.reading||native.substr(v,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    keys[i+1]=k+u.reading.size();values[i+1]=v+u.surface.size();
  }
  if(keys[units.size()]!=typed.size()||values[units.size()]!=native.size())return std::nullopt;
  auto raw=[](const CollapsedGrammarUnit& u){
    return u.reading==u.surface&&(u.content_reading.empty()||
      (u.content_reading==u.reading&&u.content_surface==u.surface));
  };
  LookupBudget lookup(dictionary);
  auto action=[&](size_t i){
    if(i>=units.size())return false;
    const auto& u=units[i];
    if(u.content_reading==u.content_surface||
       std::find(std::begin(kWorkStemReadings),std::end(kWorkStemReadings),u.content_reading)
         ==std::end(kWorkStemReadings))return false;
    const auto* s=lookup.Get(u.content_reading);
    return s&&s->known&&s->cost<=4200&&s->surface==u.content_surface;
  };
  auto case_phrase=[&](size_t i)->std::optional<size_t>{
    if(i>=units.size())return std::nullopt;
    const auto& n=units[i];
    if(n.content_reading.size()<2*kKana||n.content_reading.size()>27||
       n.content_reading==n.content_surface||!IsActionSurface(n.content_surface))return std::nullopt;
    auto k=n.reading.substr(n.content_reading.size()),v=n.surface.substr(n.content_surface.size());
    if(k!=v)return std::nullopt;
    size_t end=i+1;
    if(k.empty()&&end<units.size()&&raw(units[end])){k=units[end].reading;++end;}
    constexpr View cases[]={"を","に","へ","で","と","は","が","も"};
    if(std::find(std::begin(cases),std::end(cases),k)==std::end(cases)||
       !witness.Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
       !witness.Confirms(k,k,CollapsedCaseRole::kParticle))return std::nullopt;
    return end;
  };
  // Only one interior repeated kana, transposition or missing kana. Keep
  // the conjugation prefix and final case/connector marker unchanged.
  auto edit_ok=[](View bad,View good){
    if(bad==good||!IsKana(bad)||good.size()<4*kKana)return false;
    size_t at=0;
    while(at<std::min(bad.size(),good.size())&&bad.substr(at,kKana)==good.substr(at,kKana))at+=kKana;
    if(at<2*kKana||at>=good.size())return false;
    if(bad.size()==good.size()+kKana)
      return good.size()>=at+kKana&&bad.substr(at,kKana)==bad.substr(at-kKana,kKana)&&
             bad.substr(at+kKana)==good.substr(at);
    if(bad.size()+kKana==good.size())
      return good.size()>=at+3*kKana&&bad.substr(at)==good.substr(at+kKana);
    if(bad.size()!=good.size()||good.size()<at+3*kKana)return false;
    return bad.substr(at,kKana)==good.substr(at+kKana,kKana)&&
       bad.substr(at+kKana,kKana)==good.substr(at,kKana)&&
       bad.substr(at+2*kKana)==good.substr(at+2*kKana);
  };
  auto connector=[&](View k,View v)->std::optional<View>{
    // A legitimate connector always wins over spelling alternatives.
    for(const auto& p:kProcedureConnectors)if(k==p.key)
      return ProcedureConnector(k,v)?std::optional<View>(v):std::nullopt;
    if(k!=v)return std::nullopt;
    std::optional<View> result;
    for(const auto& p:kProcedureConnectors)if(edit_ok(k,p.key)){
      if(result&&*result!=p.key)return std::nullopt;
      result=p.key;
    }
    return result;
  };
  // No new dictionary lookup on ordinary correct expressions. The cheap
  // shape gate first requires a raw witnessed-boundary connector typo.
  bool possible=false;
  for(size_t i=0;i+1<units.size()&&!possible;++i){
    const auto& u=units[i];
    if(u.content_reading==u.content_surface||
       std::find(std::begin(kWorkStemReadings),std::end(kWorkStemReadings),u.content_reading)
       ==std::end(kWorkStemReadings))continue;
    const size_t k=keys[i]+u.content_reading.size(),v=values[i]+u.content_surface.size();
    for(size_t end=i+1;end<units.size();++end){
      const auto ck=typed.substr(k,keys[end]-k),cv=native.substr(v,values[end]-v);
      if(ck.size()>7*kKana)break;
      if(end>i+1&&!raw(units[end-1]))break;
      if(ck!=cv)continue;
      const auto fix=connector(ck,cv);
      if(fix&&*fix!=cv){possible=true;break;}
    }
  }
  if(!possible)return std::nullopt;
  constexpr View endings[]={"する","した","します","しました","しません","しませんでした",
    "してください","していただけますか","していただけませんか","しておいてください",
    "しておきます","しないでください","したいです","したくないです","しております",
    "しています","していません","していました","していませんでした",
    "しなければなりません","してもらえますか","してもらえませんか"};
  size_t first=0;
  for(size_t count=0;count<2;++count){
    auto next=case_phrase(first);if(!next)break;first=*next;
  }
  if(!action(first))return std::nullopt;
  // Reuse only the existing complete finite grammar repair families at
  // the final *raw* auxiliary boundary. Never infer a second lexical head
  // or regenerate a previously converted tail. Combined edits are explicit.
  auto final_repair=[](View tail)->std::optional<std::string>{
    std::optional<std::string> found;bool conflict=false;
    auto offer=[&](View prefix,auto repair){
      if(!tail.starts_with(prefix)||tail.size()<=prefix.size())return;
      const auto suffix=tail.substr(prefix.size());
      bool preview=false;
      auto change=repair(suffix,suffix,&preview);
      if(!change||*change==suffix)return;
      std::string candidate(prefix);candidate+=*change;
      if(found&&*found!=candidate)conflict=true;
      else found=std::move(candidate);
    };
    if(tail.starts_with("して"))offer("して",RepairTeFormAuxiliary);
    else if(tail.starts_with("する"))offer("する",RepairNativeTerminalClause);
    else if(tail.starts_with("し")){
      offer("した",RepairNativePastClause);
      offer("し",RepairNativePoliteAuxiliary);
      offer("し",RepairNativeNegativeAuxiliary);
      offer("し",RepairNativeDesireAuxiliary);
    }
    if(conflict)return std::nullopt;
    return found;
  };
  struct Edit{size_t start,end;View value;bool preview;};
  std::vector<Edit> edits;
  std::optional<std::string> result;
  std::string required_prefix,compatible_partial;
  bool ambiguous=false,preview_ok=false;
  auto finish=[&](size_t tail_start,const std::optional<std::string>& changed_tail){
    std::string out;size_t cursor=0;
    for(auto e:edits){out.append(native.substr(cursor,e.start-cursor));out.append(e.value);cursor=e.end;}
    if(changed_tail){out.append(native.substr(cursor,tail_start-cursor));out.append(*changed_tail);}
    else out.append(native.substr(cursor));
    // The very same complete parse must independently prove the action
    // heads, any objects, the other connectors, and the unmodified ending.
    // Only one very conservative kana edit may be previewed.
    const bool reversible=allow_reversible_preview&&!changed_tail&&edits.size()==1&&edits.front().preview;
    const std::string witness_prefix=reversible?std::string(native.substr(0,edits.front().start)):std::string();
    const std::string partial=changed_tail?std::string(native.substr(0,tail_start))+*changed_tail:std::string();
    if(result){
      if(*result!=out){ambiguous=true;return;}
      if(!reversible||witness_prefix!=required_prefix){preview_ok=false;required_prefix.clear();}
      if(compatible_partial!=partial)compatible_partial.clear();
    }else{
      result=std::move(out);preview_ok=reversible;required_prefix=witness_prefix;compatible_partial=partial;
    }
  };
  auto search=[&](auto&& self,size_t at,size_t steps)->void{
    if(ambiguous||!action(at)||steps>4)return;
    const auto& head=units[at];
    const size_t k=keys[at]+head.content_reading.size();
    const size_t v=values[at]+head.content_surface.size();
    bool rest_raw=typed.substr(k)==native.substr(v);
    for(size_t j=at+1;j<units.size();++j)rest_raw&=raw(units[j]);
    if(rest_raw&&steps>=2){
      if(std::find(std::begin(endings),std::end(endings),typed.substr(k))!=std::end(endings)){
        finish(v,std::nullopt);return;
      }
      // One internal spelling error plus one independent finite ending
      // repair. The untouched native stem and every intervening unit stay.
      // Do not turn an unfinished prefix or an arbitrary string into a
      // completed sentence, and never combine more than two corrections.
      if(edits.size()==1){
        auto tail=final_repair(typed.substr(k));
        if(tail){finish(v,tail);return;}
      }
    }
    if(steps==4)return;
    for(size_t end=at+1;end<units.size();++end){
      const auto ck=typed.substr(k,keys[end]-k),cv=native.substr(v,values[end]-v);
      if(ck.size()>7*kKana)break;
      auto fix=connector(ck,cv);if(!fix)continue;
      const bool changed=*fix!=cv;
      // A changed connector must be entirely raw kana in every constituent
      // unit. Never correct a separately converted noun merely because its
      // concatenated display happens to resemble a connective.
      bool allowed=true;
      if(changed)for(size_t j=at+1;j<end;++j)allowed&=raw(units[j]);
      if(!allowed||(changed&&edits.size()==2))continue;
      size_t next=end;
      for(size_t count=0;count<2;++count){
        auto after=case_phrase(next);if(!after)break;next=*after;
      }
      if(!action(next))continue;
      if(changed)edits.push_back({v,values[end],*fix,IsReversibleLiveReadingEdit(cv,*fix)});
      self(self,next,steps+1);
      if(changed)edits.pop_back();
    }
  };
  search(search,first,1);
  if(ambiguous||!result||*result==native||result->size()>kShortClauseSurfaceBytes)return std::nullopt;
  return Suggestion{Kind::kReading,std::move(*result),false,preview_ok,std::move(required_prefix),std::move(compatible_partial)};
}

// A verified native collapsed inner noun+case boundary can have no outer
// POS IDs of its own. Require the exact raw lexical unit, independent
// system particle witness and an independently converted action head before
// reusing the ordinary reviewed lexical repair. No invented segmentation.
std::optional<Suggestion> RepairCollapsedWorkObject(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& nominals,
    const StemDictionary& actions,const CollapsedCaseWitness& witness,
    bool allow_reversible_preview){
  if(!IsKana(typed)||units.size()<2||units.size()>kShortClauseUnits||
     native.empty()||native.size()>kShortClauseSurfaceBytes)return std::nullopt;
  std::array<size_t,kShortClauseUnits> values{};
  size_t ka=0,va=0;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(!IsKana(u.reading)||u.surface.empty()||u.reading.size()>typed.size()-ka||
       u.surface.size()>native.size()-va||typed.substr(ka,u.reading.size())!=u.reading||
       native.substr(va,u.surface.size())!=u.surface||
       u.content_reading.empty()!=u.content_surface.empty()||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    values[i]=va;ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  std::optional<Suggestion> answer;
  constexpr View markers[]={"を","に","へ","で","と"};
  for(size_t i=0;i+1<units.size();++i){
    const auto& u=units[i];
    if(!u.exact_inner||u.reading!=u.surface||u.content_reading!=u.content_surface||
       u.content_reading.size()<3*kKana||u.content_reading.size()>9*kKana)continue;
    for(View marker:markers){
      const bool attached=u.reading.size()==u.content_reading.size()+marker.size()&&
                          u.reading.ends_with(marker);
      bool split=false;
      if(!attached&&i+2<units.size()&&u.reading==u.content_reading){
        const auto& p=units[i+1];
        split=p.exact_inner&&p.reading==marker&&p.surface==marker&&
                (p.content_reading.empty()||p.content_reading==marker);
      }
      if(!attached&&!split)continue;
      const size_t action_start=i+(split?2:1);
      const auto& a=units[action_start];
      // A separately converted content unit must be the complete lexical
      // action at the beginning of the suffix, not a guessed substring.
      if(a.content_reading.size()<3*kKana||a.content_reading==a.content_surface||
         a.content_surface.empty()||!IsActionSurface(a.content_surface))continue;
      std::array<NativeParticleUnit,kShortClauseUnits> scoped{};
      for(size_t j=i;j<units.size();++j){
        const auto& part=units[j];
        scoped[j-i]={part.reading,part.surface,part.content_reading,part.content_surface};
      }
      // The raw object is still not accepted as a known word: the ordinary
      // repair checks the original dictionary (including protected entries),
      // unique reviewed target/cost and exact complete native predicate.
      scoped[0].noun_left=true;
      scoped[0].noun_right=split;
      scoped[0].particle_right=attached;
      if(split){scoped[1].particle_left=true;scoped[1].particle_right=true;}
      auto repair=RepairNativeWorkObject(
          std::span<const NativeParticleUnit>(scoped.data(),units.size()-i),
          CorrectionPolicy{true,4},0,nominals,actions);
      if(!repair||repair->offset!=0)continue;
      // A plausible lexical repair is not enough. Verify the independent
      // actual inner action and case marker only for a complete candidate.
      if(!witness.Confirms(marker,marker,CollapsedCaseRole::kParticle))continue;
      const auto action=actions.Lookup(a.content_reading);
      if(action.surface!=a.content_surface||action.cost>4200)continue;
      if(answer)return std::nullopt;
      repair->suggestion.value=std::string(native.substr(0,values[i]))+repair->suggestion.value;
      if(repair->suggestion.value.size()>kShortClauseSurfaceBytes||repair->suggestion.value==native)return std::nullopt;
      repair->suggestion.reversible_live_preview=allow_reversible_preview&&repair->suggestion.reversible_live_preview;
      answer=std::move(repair->suggestion);
    }
  }
  return answer;
}

// Actual inner case+raw action unit, complete unchanged finite ending.
// The target is a unique reviewed exact system action reading, never a
// generic unbounded edit or a grammar guess.
namespace {
struct ReviewedWorkActionEdit {std::string surface; View reading; bool repeat;};
std::optional<ReviewedWorkActionEdit> ReviewedWorkAction(View raw,
    const StemDictionary& dictionary){
  if(!IsKana(raw)||raw.size()<3*kKana||raw.size()>8*kKana)return std::nullopt;
  View target;bool reviewed_repeat=false,ambiguous=false;
  for(View candidate:kWorkStemReadings){
    if(candidate==raw||candidate.size()<3*kKana||candidate.size()>8*kKana||
       raw.substr(0,kKana)!=candidate.substr(0,kKana)||
       raw.substr(raw.size()-kKana)!=candidate.substr(candidate.size()-kKana))continue;
    const int cost=EditCost(raw,candidate,true);
    if(cost<=0||cost>=kNoMatch)continue;
    // Only an internal repeated non-sokuon kana, adjacent swap, omission
    // or one conservative kana-modifier/bare-vowel substitution.
    bool repeat=false,swap=false,omission=false,substitution=false;
    if(raw.size()==candidate.size()+kKana){
      for(size_t j=kKana;j+kKana<raw.size();j+=kKana)
        if(raw.substr(j,kKana)==raw.substr(j-kKana,kKana)&&raw.substr(j,kKana)!="っ"&&
           raw.substr(0,j)==candidate.substr(0,j)&&raw.substr(j+kKana)==candidate.substr(j))repeat=true;
    }else if(raw.size()+kKana==candidate.size()){
      for(size_t j=kKana;j+kKana<candidate.size();j+=kKana)
        if(raw.substr(0,j)==candidate.substr(0,j)&&raw.substr(j)==candidate.substr(j+kKana))omission=true;
    }else if(raw.size()==candidate.size()){
      for(size_t j=kKana;j+kKana<candidate.size();j+=kKana){
        if(raw.substr(0,j)!=candidate.substr(0,j))continue;
        if(raw.substr(j+kKana)==candidate.substr(j+kKana)&&raw.substr(j,kKana)!=candidate.substr(j,kKana)&&cost<=3)substitution=true;
        if(j+2*kKana<candidate.size()&&raw.substr(j,kKana)==candidate.substr(j+kKana,kKana)&&
           raw.substr(j+kKana,kKana)==candidate.substr(j,kKana)&&raw.substr(j+2*kKana)==candidate.substr(j+2*kKana))swap=true;
      }
    }
    if(!repeat&&!swap&&!omission&&!substitution)continue;
    if(!target.empty()&&target!=candidate){ambiguous=true;break;}
    target=candidate;reviewed_repeat=repeat;
  }
  if(target.empty()||ambiguous)return std::nullopt;
  LookupBudget lookup(dictionary);
  const auto* original=lookup.Get(raw);
  if(!original||original->known)return std::nullopt;
  const auto* corrected=lookup.Get(target);
  if(!corrected||corrected->surface.empty()||corrected->cost>4200)return std::nullopt;
  const std::string repaired=corrected->surface;
  bool competing=false;
  const auto ordinary=RepairStem(raw,true,lookup,&competing);
  const auto missing=RepairMissingWorkStem(raw,lookup);
  if((competing&&ordinary.empty())||(!ordinary.empty()&&ordinary!=repaired)||
     (missing.plausible&&missing.surface!=repaired))return std::nullopt;
  return ReviewedWorkActionEdit{repaired,target,reviewed_repeat};
}
bool CompleteWorkActionTail(View key,View value){
  if(key.empty()||key!=value)return false;
  auto exact=[&](const Pair& p){
    return (p.key.starts_with("して")||p.key.starts_with("いたし")||
        p.key.starts_with("しま")||p.key.starts_with("しませ")||
        p.key.starts_with("でき")||p.key.starts_with("する")||
        p.key.starts_with("しない"))&&p.key==key&&p.surface==value;
  };
  return std::any_of(std::begin(kEndings),std::end(kEndings),exact)||
    std::any_of(std::begin(kLongAuxiliaryEndings),std::end(kLongAuxiliaryEndings),exact);
}
}  // namespace

std::optional<Suggestion> RepairCollapsedWorkAction(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,bool allow_reversible_preview){
  if(!IsKana(typed)||units.size()<2||units.size()>kShortClauseUnits||
     native.empty()||native.size()>kShortClauseSurfaceBytes)return std::nullopt;
  std::array<size_t,kShortClauseUnits> keys{},values{};
  size_t ka=0,va=0;
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];
    if(!IsKana(u.reading)||u.surface.empty()||u.reading.size()>typed.size()-ka||
       u.surface.size()>native.size()-va||typed.substr(ka,u.reading.size())!=u.reading||
       native.substr(va,u.surface.size())!=u.surface||
       u.content_reading.empty()!=u.content_surface.empty()||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    keys[i]=ka;values[i]=va;ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  std::optional<Suggestion> answer;
  constexpr View markers[]={"を","に","へ","で","と"};
  for(size_t i=1;i<units.size();++i){
    const auto& a=units[i];
    if(!a.exact_inner||a.reading!=a.surface||
       a.content_reading!=a.content_surface||a.content_reading.size()<3*kKana||
       a.content_reading.size()>8*kKana)continue;
    const View raw=a.content_reading;
    const View tail=typed.substr(keys[i]+raw.size());
    if(tail.empty()||native.substr(values[i]+raw.size())!=tail)continue;
    if(!CompleteWorkActionTail(tail,tail))continue;
    View marker,noun_key,noun_value;
    const auto& preceding=units[i-1];
    if(!preceding.exact_inner)continue;
    for(View m:markers){
      if(preceding.reading==m&&preceding.surface==m&&
         (preceding.content_reading.empty()||preceding.content_reading==m)&&i>=2){
        const auto& n=units[i-2];
        if(n.exact_inner&&n.content_reading==n.reading&&n.content_surface==n.surface&&
           n.reading!=n.surface){marker=m;noun_key=n.reading;noun_value=n.surface;}
      }else if(preceding.reading.size()==preceding.content_reading.size()+m.size()&&
         preceding.surface.size()==preceding.content_surface.size()+m.size()&&
         preceding.reading.ends_with(m)&&preceding.surface.ends_with(m)&&
         !preceding.content_reading.empty()&&preceding.content_reading!=preceding.content_surface){
        marker=m;noun_key=preceding.content_reading;noun_value=preceding.content_surface;
      }
    }
    if(marker.empty()||noun_key.size()<2*kKana||noun_key.size()>9*kKana||noun_value.empty())continue;
    const auto edit=ReviewedWorkAction(raw,dictionary);
    if(!edit)continue;
    if(!witness.Confirms(marker,marker,CollapsedCaseRole::kParticle)||
       !witness.Confirms(noun_key,noun_value,CollapsedCaseRole::kNominal))continue;
    if(answer)return std::nullopt;
    const bool preview=allow_reversible_preview&&edit->repeat&&
       IsReversibleLiveReadingEdit(raw,edit->reading,true);
    std::string value(native.substr(0,values[i]));
    value+=edit->surface;value+=tail;
    if(value==native||value.size()>kShortClauseSurfaceBytes)return std::nullopt;
    answer=Suggestion{Kind::kReading,std::move(value),false,preview};
  }
  return answer;
}


// A raw object and its raw work action must each have independently unique
// reviewed internal edits. Neither corrected lexical surface is inferred
// from the other. The exact native particle and finite tail stay untouched.
std::optional<Suggestion> RepairCollapsedObjectAndAction(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& nominals,
    const StemDictionary& actions,const CollapsedCaseWitness& witness){
  if(!IsKana(typed)||units.size()<2||units.size()>kShortClauseUnits||
     typed.size()>kShortClauseReadingBytes||native.empty()||native.size()>kShortClauseSurfaceBytes)
    return std::nullopt;
  std::array<size_t,kShortClauseUnits+1> keys{},values{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];const auto k=keys[i],v=values[i];
    if(!u.exact_inner||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-k||u.surface.size()>native.size()-v||
       typed.substr(k,u.reading.size())!=u.reading||native.substr(v,u.surface.size())!=u.surface||
       u.content_reading.empty()!=u.content_surface.empty()||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    keys[i+1]=k+u.reading.size();values[i+1]=v+u.surface.size();
  }
  if(keys[units.size()]!=typed.size()||values[units.size()]!=native.size())return std::nullopt;
  // Permit at most two already converted unchanged prefix units.
  size_t at=0;
  while(at<units.size()&&units[at].reading!=units[at].surface){
    if(++at>2)return std::nullopt;
  }
  if(at+1>=units.size())return std::nullopt;
  const auto& object=units[at];
  const View raw=object.content_reading;
  if(raw!=object.content_surface||raw.size()<3*kKana||raw.size()>9*kKana||
     object.reading!=object.surface)return std::nullopt;
  constexpr View markers[]={"を","に","へ","で","と"};
  View marker=object.reading.substr(raw.size());size_t ai=at+1;
  if(marker.empty()&&ai+1<units.size()){
    const auto& p=units[ai];
    if(p.reading!=p.surface||(!p.content_reading.empty()&&
       (p.content_reading!=p.reading||p.content_surface!=p.surface)))return std::nullopt;
    marker=p.reading;++ai;
  }
  if(std::find(std::begin(markers),std::end(markers),marker)==std::end(markers)||ai>=units.size())
    return std::nullopt;
  const auto& a=units[ai];
  if(a.reading!=a.surface||a.content_reading!=a.content_surface||
     a.content_reading.size()<3*kKana||a.content_reading.size()>8*kKana)return std::nullopt;
  for(size_t j=ai+1;j<units.size();++j){
    const auto& u=units[j];
    if(u.reading!=u.surface||(!u.content_reading.empty()&&
       (u.content_reading!=u.reading||u.content_surface!=u.surface)))return std::nullopt;
  }
  const View tail=typed.substr(keys[ai]+a.content_reading.size());
  if(!CompleteWorkActionTail(tail,native.substr(values[ai]+a.content_surface.size())))return std::nullopt;
  // Only the same conservative internal repeat, swap or omitted kana as
  // the established object lane. Consider all reviewed object and action
  // readings for ambiguity, but accept only an exact reviewed noun surface.
  View target;bool ambiguous=false;
  auto offer=[&](View k){
    if(!IsKana(k)||k==raw||k.size()<3*kKana||k.size()>8*kKana||
       k.substr(0,kKana)!=raw.substr(0,kKana)||
       k.substr(k.size()-kKana)!=raw.substr(raw.size()-kKana))return;
    bool match=false;
    if(raw.size()==k.size()+kKana){
      for(size_t j=kKana;j+kKana<raw.size();j+=kKana)
        if(raw.substr(j-kKana,kKana)==raw.substr(j,kKana)&&raw.substr(j,kKana)!="っ"&&
           raw.substr(0,j)==k.substr(0,j)&&raw.substr(j+kKana)==k.substr(j))match=true;
    }else if(raw.size()==k.size()&&raw.size()>=4*kKana){
      for(size_t j=kKana;j+2*kKana<raw.size();j+=kKana)
        if(raw.substr(j,kKana)!=raw.substr(j+kKana,kKana)&&
           raw.substr(0,j)==k.substr(0,j)&&raw.substr(j,kKana)==k.substr(j+kKana,kKana)&&
           raw.substr(j+kKana,kKana)==k.substr(j,kKana)&&raw.substr(j+2*kKana)==k.substr(j+2*kKana))match=true;
    }else if(raw.size()+kKana==k.size()){
      for(size_t j=kKana;j+kKana<k.size();j+=kKana)
        if(raw.substr(0,j)==k.substr(0,j)&&raw.substr(j)==k.substr(j+kKana))match=true;
    }
    if(!match)return;
    if(!target.empty()&&target!=k)ambiguous=true;
    else target=k;
  };
  for(const auto& p:kWorkObjectReadings)offer(p.key);
  for(View k:kWorkStemReadings)offer(k);
  if(target.empty()||ambiguous||nominals.Lookup(raw).known)return std::nullopt;
  const auto noun=nominals.Lookup(target);
  if(noun.surface.empty()||noun.cost>4200||!IsActionSurface(noun.surface))return std::nullopt;
  if(!std::any_of(std::begin(kWorkObjectReadings),std::end(kWorkObjectReadings),
      [&](const Pair& p){return p.key==target&&p.surface==noun.surface;}))return std::nullopt;
  const auto action=ReviewedWorkAction(a.content_reading,actions);
  if(!action||!witness.Confirms(target,noun.surface,CollapsedCaseRole::kNominal)||
     !witness.Confirms(marker,marker,CollapsedCaseRole::kParticle))return std::nullopt;
  std::string out(native.substr(0,values[at]));
  out+=noun.surface;out+=marker;out+=action->surface;out+=tail;
  std::string partial(native.substr(0,values[ai]));
  partial+=action->surface;partial+=tail;
  if(out==native||out.size()>kShortClauseSurfaceBytes)return std::nullopt;
  return Suggestion{Kind::kReading,std::move(out),false,false,{},std::move(partial)};
}

// A completed sequence of 2--4 reviewed, independently witnessed work
// actions. Repair lexical heads only, never an inferred connector or object.
// Every consumed boundary is from the actual decoded native candidate.
std::optional<Suggestion> RepairNativeProcedureWorkActions(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,bool allow_reversible_preview){
  if(!IsKana(typed)||units.size()<4||units.size()>kShortClauseUnits||
     native.empty()||native.size()>kShortClauseSurfaceBytes)return std::nullopt;
  std::array<size_t,kShortClauseUnits+1> keys{},values{};
  for(size_t i=0;i<units.size();++i){
    const auto& u=units[i];const auto k=keys[i],v=values[i];
    if(!u.exact_inner||!IsKana(u.reading)||u.surface.empty()||
       u.reading.size()>typed.size()-k||u.surface.size()>native.size()-v||
       typed.substr(k,u.reading.size())!=u.reading||native.substr(v,u.surface.size())!=u.surface||
       u.content_reading.empty()!=u.content_surface.empty()||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    keys[i+1]=k+u.reading.size();values[i+1]=v+u.surface.size();
  }
  if(keys[units.size()]!=typed.size()||values[units.size()]!=native.size())return std::nullopt;
  constexpr View markers[]={"を","に","へ","で","と"};
  auto case_phrase=[&](size_t at)->std::optional<size_t>{
    if(at>=units.size())return std::nullopt;
    const auto& n=units[at];
    if(n.content_reading.size()<2*kKana||n.content_reading.size()>9*kKana||
       n.content_reading==n.content_surface||!IsActionSurface(n.content_surface))return std::nullopt;
    View k=n.reading.substr(n.content_reading.size()),v=n.surface.substr(n.content_surface.size());
    if(k!=v)return std::nullopt;
    size_t end=at+1;
    if(k.empty()&&end<units.size()){
      const auto& p=units[end];
      if(p.reading!=p.surface||
         (!p.content_reading.empty()&&(p.content_reading!=p.reading||p.content_surface!=p.surface)))return std::nullopt;
      k=p.reading;++end;
    }
    if(std::find(std::begin(markers),std::end(markers),k)==std::end(markers)||
       !witness.Confirms(n.content_reading,n.content_surface,CollapsedCaseRole::kNominal)||
       !witness.Confirms(k,k,CollapsedCaseRole::kParticle))return std::nullopt;
    return end;
  };
  // Cheap gate: at least one actual raw lexical head, followed by a real
  // procedural connector. Do not look up every ordinary correct sentence.
  bool possible=false;
  for(size_t i=1;i+1<units.size()&&!possible;++i){
    const auto& u=units[i];
    if(u.reading!=u.surface||u.content_reading!=u.content_surface||
       u.content_reading.size()<3*kKana||u.content_reading.size()>8*kKana)continue;
    const auto k=keys[i]+u.content_reading.size(),v=values[i]+u.content_surface.size();
    for(size_t end=i+1;end<units.size();++end){
      if(keys[end]-k>7*kKana)break;
      if(ProcedureConnector(typed.substr(k,keys[end]-k),native.substr(v,values[end]-v))){
        possible=true;break;
      }
    }
  }
  if(!possible)return std::nullopt;
  // Start at the first independently witnessed case phrase, optionally
  // preceded by up to two unchanged, actually converted native units.
  size_t first=0;
  while(first<units.size()&&first<2&&!case_phrase(first)){
    const auto& p=units[first];
    if(p.reading==p.surface||p.content_reading.empty())return std::nullopt;
    ++first;
  }
  auto after_cases=[&](size_t at)->std::optional<size_t>{
    auto first_case=case_phrase(at);if(!first_case)return std::nullopt;
    if(auto second=case_phrase(*first_case))return second;
    return first_case;
  };
  auto first_action=after_cases(first);if(!first_action)return std::nullopt;
  struct Head{bool valid=false;std::optional<ReviewedWorkActionEdit> edit;};
  std::array<Head,kShortClauseUnits> heads{};
  std::array<bool,kShortClauseUnits> examined{};
  LookupBudget known(dictionary);
  auto head_at=[&](size_t at)->const Head&{
    auto& h=heads[at];if(examined[at])return h;
    examined[at]=true;const auto& u=units[at];
    if(u.content_reading.empty())return h;
    if(u.content_reading==u.content_surface){
      if(u.reading!=u.surface)return h;
      h.edit=ReviewedWorkAction(u.content_reading,dictionary);h.valid=h.edit.has_value();return h;
    }
    if(std::find(std::begin(kWorkStemReadings),std::end(kWorkStemReadings),u.content_reading)==std::end(kWorkStemReadings))return h;
    const auto* record=known.Get(u.content_reading);
    h.valid=record&&record->known&&record->cost<=4200&&record->surface==u.content_surface;
    return h;
  };
  struct Edit{size_t start,end;std::string surface;bool preview;};
  std::vector<Edit> edits;std::optional<Suggestion> answer;bool ambiguous=false;
  auto finish=[&](bool final_edited){
    if(edits.size()<=static_cast<size_t>(final_edited))return; // at least one internal edit
    std::string out;size_t pos=0;
    for(const auto& e:edits){out.append(native.substr(pos,e.start-pos));out+=e.surface;pos=e.end;}
    out.append(native.substr(pos));
    if(out==native||out.size()>kShortClauseSurfaceBytes)return;
    const bool preview=allow_reversible_preview&&edits.size()==1&&edits.front().preview;
    std::string partial;
    if(final_edited){
      const auto& e=edits.back();partial=std::string(native.substr(0,e.start))+e.surface+std::string(native.substr(e.end));
    }
    Suggestion candidate{Kind::kReading,std::move(out),false,preview,
      preview?std::string(native.substr(0,edits.front().start)):std::string(),std::move(partial)};
    if(answer){
      if(answer->value!=candidate.value){ambiguous=true;return;}
      if(!candidate.reversible_live_preview||candidate.live_preview_required_prefix!=answer->live_preview_required_prefix){
        answer->reversible_live_preview=false;answer->live_preview_required_prefix.clear();
      }
      if(answer->compatible_partial_repair!=candidate.compatible_partial_repair)answer->compatible_partial_repair.clear();
    }else answer=std::move(candidate);
  };
  // An independently witnessed internal lexical slip can coexist with
  // one finite final-auxiliary typo. Reuse the same closed repair families
  // as the procedural-tail lane; require the corrected full tail to be a
  // reviewed finite ending. Never infer a missing half sentence.
  auto terminal_edit=[&](View tail,View shown)->std::optional<std::string>{
    if(tail.empty()||tail!=shown||CompleteWorkActionTail(tail,shown))return std::nullopt;
    std::optional<std::string> fixed;bool conflict=false;
    auto offer=[&](View prefix,auto repair){
      if(!tail.starts_with(prefix)||tail.size()<=prefix.size())return;
      const auto suffix=tail.substr(prefix.size());
      auto changed=repair(suffix,suffix,nullptr);
      if(!changed||*changed==suffix)return;
      std::string whole(prefix);whole+=*changed;
      if(!CompleteWorkActionTail(whole,whole))return;
      if(fixed&&*fixed!=whole)conflict=true;
      else fixed=std::move(whole);
    };
    if(tail.starts_with("して"))offer("して",RepairTeFormAuxiliary);
    else if(tail.starts_with("する"))offer("する",RepairNativeTerminalClause);
    else if(tail.starts_with("し")){
      offer("した",RepairNativePastClause);
      offer("し",RepairNativePoliteAuxiliary);
      offer("し",RepairNativeNegativeAuxiliary);
      offer("し",RepairNativeDesireAuxiliary);
    }
    return conflict?std::nullopt:fixed;
  };
  auto search=[&](auto&& self,size_t at,size_t steps)->void{
    if(ambiguous||at>=units.size()||steps>4)return;
    const Head& h=head_at(at);
    if(!h.valid||(h.edit&&edits.size()>=2))return;
    const auto& u=units[at];const auto k=keys[at]+u.content_reading.size(),v=values[at]+u.content_surface.size();
    if(h.edit)edits.push_back({values[at],v,h.edit->surface,h.edit->repeat&&
        IsReversibleLiveReadingEdit(u.content_reading,h.edit->reading,true)});
    bool raw_tail=true;
    for(size_t j=at+1;j<units.size();++j){
      const auto& raw=units[j];
      raw_tail&=raw.reading==raw.surface&&(raw.content_reading.empty()||
        (raw.content_reading==raw.reading&&raw.content_surface==raw.surface));
    }
    const bool complete=steps>=2&&raw_tail&&CompleteWorkActionTail(typed.substr(k),native.substr(v));
    if(complete)finish(h.edit.has_value());
    else if(steps>=2&&raw_tail&&!h.edit&&edits.size()==1){
      // The one existing edit is an internal raw lexical head. The
      // independently verified final head and raw tail are disjoint.
      if(auto changed=terminal_edit(typed.substr(k),native.substr(v))){
        edits.push_back({v,native.size(),std::move(*changed),false});
        finish(true);edits.pop_back();
      }
    }
    if(!complete&&steps<4&&!ambiguous){
      for(size_t end=at+1;end<units.size();++end){
        if(keys[end]-k>7*kKana)break;
        if(!ProcedureConnector(typed.substr(k,keys[end]-k),native.substr(v,values[end]-v)))continue;
        auto next=after_cases(end);if(next)self(self,*next,steps+1);
      }
    }
    if(h.edit)edits.pop_back();
  };
  search(search,*first_action,1);
  return ambiguous?std::nullopt:answer;
}

std::optional<Suggestion> RepairNativeBoundaryWindow(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,const StemDictionary& dictionary,
    const CollapsedCaseWitness& witness,const StemDictionary* nominals){
  std::optional<Suggestion> chosen;bool conflict=false;
  auto offer=[&](std::optional<Suggestion> value){
    if(!value)return;
    if(chosen&&chosen->value!=value->value){conflict=true;return;}
    if(!chosen)chosen=std::move(value);
    else if(!value->reversible_live_preview||
            chosen->live_preview_required_prefix!=value->live_preview_required_prefix){
      chosen->reversible_live_preview=false;
      chosen->live_preview_required_prefix.clear();
    }
  };
  offer(RepairCollapsedRepeatedAction(typed,native,units,dictionary));
  offer(RepairCollapsedRepeatedCasePhrase(typed,native,units,witness));
  offer(RepairCollapsedDuplicateParticle(typed,native,units,witness,false));
  offer(RepairCollapsedDuplicateConnective(typed,native,units,witness));
  auto final_only=RepairNativeProceduralTail(typed,native,units,dictionary,&witness,true);
  auto procedure=RepairNativeProcedureConnectors(typed,native,units,dictionary,witness,true);
  auto actions=nominals?RepairNativeProcedureWorkActions(typed,native,units,dictionary,witness,false):std::nullopt;
  if(final_only&&actions&&actions->compatible_partial_repair==final_only->value)final_only.reset();
  // The compound result independently proves that exact same terminal
  // repair and a separate connector edit. Keep the complete alternative,
  // but preserve the usual ambiguity veto for any different result.
  if(final_only&&procedure&&procedure->compatible_partial_repair==final_only->value)final_only.reset();
  offer(std::move(final_only));
  offer(std::move(procedure));
  if(nominals){
    offer(RepairCollapsedWorkObject(typed,native,units,*nominals,dictionary,witness,false));
    auto final_action=RepairCollapsedWorkAction(typed,native,units,dictionary,witness,false);
    if(final_action&&actions&&actions->compatible_partial_repair==final_action->value)final_action.reset();
    offer(RepairCollapsedObjectAndAction(typed,native,units,*nominals,dictionary,witness));
    offer(std::move(final_action));offer(std::move(actions));
  }
  if(conflict||!chosen)return std::nullopt;
  return chosen;
}

std::optional<Suggestion> RepairCollapsedNativeGrammar(View typed,View native,
    std::span<const CollapsedGrammarUnit> units,bool allow_reversible_marker,
    bool allow_repeated_completed){
  if(units.size()<2||units.size()>kShortClauseUnits||typed.size()>kShortClauseReadingBytes||
     native.empty()||native.size()>kShortClauseSurfaceBytes||!IsKana(typed))return std::nullopt;
  size_t ka=0,va=0;
  std::vector<std::pair<size_t,size_t>> offsets;
  for(const auto& u:units){
    if(u.reading.empty()||u.surface.empty()||u.reading.size()>typed.size()-ka||
       u.surface.size()>native.size()-va||typed.substr(ka,u.reading.size())!=u.reading||
       native.substr(va,u.surface.size())!=u.surface||
       !u.reading.starts_with(u.content_reading)||!u.surface.starts_with(u.content_surface)||
       u.content_reading.empty()!=u.content_surface.empty()||
       (u.content_reading.empty()&&u.reading!=u.surface))return std::nullopt;
    offsets.emplace_back(ka,va);ka+=u.reading.size();va+=u.surface.size();
  }
  if(ka!=typed.size()||va!=native.size())return std::nullopt;
  // All separate following units must be entirely raw kana. Never skip a
  // converted later unit or reinterpret an already converted grammatical word.
  size_t end=units.size();
  while(end>0){
    const auto& u=units[end-1];if(u.reading!=u.surface||!IsKana(u.reading))break;
    --end;
  }
  if(end==0||end==units.size())return std::nullopt;
  const auto& u=units[end-1];const auto [head_key,head_value]=offsets[end-1];
  constexpr uint32_t allowed=kClausePolite|kClauseNegative|kClauseDesire|
      kClauseTerminal|kClauseAdjective|kClauseAdjectiveKu|kClauseTe|kClausePast|kClauseConditional|kClauseAspect|kClauseCopula|kClauseNounReport|kClauseHonorific|kClauseMergedHonorific;
  const uint32_t flags=u.flags&allowed;
  if(!flags||u.content_reading.size()<2*kKana||u.content_surface.empty()||
     u.content_reading==u.content_surface||!IsKana(u.content_reading))return std::nullopt;
  const size_t key_end=head_key+u.content_reading.size();
  const size_t value_end=head_value+u.content_surface.size();
  const auto tail=typed.substr(key_end);
  if(tail.empty()||native.substr(value_end)!=tail||!IsKana(tail))return std::nullopt;
  std::optional<std::string> chosen;bool preview=true,ambiguous=false;
  auto offer=[&](auto repair){
    bool reversible=false;auto candidate=repair(&reversible);
    if(!candidate||*candidate==tail)return;
    if(chosen&&*chosen!=*candidate){ambiguous=true;return;}
    if(!chosen)chosen=std::move(candidate);
    // The original raw-tail grammar helpers already prove their reversible
    // subset, including the witnessed fixed connective dakuten correction.
    preview&=reversible;
  };
  if(flags&kClauseTe){
    // The caller proved independent verb and connective dictionary tokens.
    // The marker itself must be a complete preserved attached suffix or
    // separate raw unit, never the first kana of an arbitrary longer unit.
    const auto rk=u.reading.substr(u.content_reading.size());
    const auto rv=u.surface.substr(u.content_surface.size());
    View marker;
    if(rk==rv&&(rk=="て"||rk=="で"))marker=rk;
    else if(rk.empty()&&rv.empty()&&end+1<units.size()){
      const auto& m=units[end];
      if(m.reading==m.surface&&(m.reading=="て"||m.reading=="で")&&
         (m.content_reading.empty()||
          (m.content_reading==m.reading&&m.content_surface==m.surface)))marker=m.reading;
    }
    if(!marker.empty()&&tail.starts_with(marker)){
      bool reversible=false;
      const auto auxiliary=tail.substr(marker.size());
      if(allow_repeated_completed){
        auto duplicate=RepairRepeatedCompletedAuxiliary(auxiliary,auxiliary,kClauseTe);
        if(duplicate)offer([&](bool* p)->std::optional<std::string>{
          *p=false;return std::string(marker)+*duplicate;
        });
      }
      if(flags&kClauseAspect){
        const size_t index=end+(rk.empty()?1:0);
        if(index+1<units.size()){
          const auto& aux=units[index];
          const NativeTeUnit witness{aux.reading,aux.surface,aux.reading,aux.surface};
          if(aux.reading==aux.surface&&
             (aux.content_reading.empty()||
              (aux.content_reading==aux.reading&&aux.content_surface==aux.surface))&&
             NativeAspectBoundary(witness,true,true,false,true,false)&&
             auxiliary.starts_with(aux.reading)){
            const auto raw=auxiliary.substr(aux.reading.size());
            bool safe=false;
            auto fixed=RepairNativeAspectClause(raw,raw,&safe);
            if(fixed&&*fixed!=raw)offer([&](bool* p)->std::optional<std::string>{
              *p=allow_reversible_marker&&safe&&IsReversibleLiveReadingEdit(raw,*fixed);
              return std::string(marker)+std::string(aux.reading)+*fixed;
            });
          }
        }
      }
      auto repaired=RepairTeFormAuxiliary(auxiliary,auxiliary,&reversible);
      if(repaired&&*repaired!=auxiliary)
        offer([&](bool* p)->std::optional<std::string>{
          *p=allow_reversible_marker&&reversible&&IsReversibleLiveReadingEdit(auxiliary,*repaired);
          return std::string(marker)+*repaired;
        });
    }
  }
  // A distinct witnessed marker is kept byte-for-byte. The dictionary
  // flags describe the independent stem and marker, while these checks
  // verify the actual inner-unit boundaries and conditional morphology.
  if(flags&(kClausePast|kClauseConditional)){
    const auto rk=u.reading.substr(u.content_reading.size());
    const auto rv=u.surface.substr(u.content_surface.size());
    auto known=[](View m){return m=="た"||m=="だ"||m=="ば";};
    View marker;
    if(rk==rv&&known(rk))marker=rk;
    else if(rk.empty()&&rv.empty()&&end+1<units.size()){
      const auto& m=units[end];
      if(m.reading==m.surface&&known(m.reading)&&
         (m.content_reading.empty()||
          (m.content_reading==m.reading&&m.content_surface==m.surface)))marker=m.reading;
    }
    if(!marker.empty()&&tail.starts_with(marker)){
      const bool past=(flags&kClausePast)&&(marker=="た"||marker=="だ");
      const NativeTeUnit prior{u.content_reading,u.content_surface,u.content_reading,u.content_surface};
      const NativeTeUnit next{marker,marker,marker,marker};
      const bool conditional=(flags&kClauseConditional)&&marker=="ば"&&
          NativeConditionalBoundary(next,&prior,false,true,true,true);
      const auto raw=tail.substr(marker.size());
      bool safe=false;
      auto repaired=past?RepairNativePastClause(raw,raw,&safe):
                    conditional?RepairNativeConditionalClause(raw,raw,&safe):
                    std::nullopt;
      if(repaired&&*repaired!=raw)offer([&](bool* p)->std::optional<std::string>{
        *p=allow_reversible_marker&&safe&&IsReversibleLiveReadingEdit(raw,*repaired);
        return std::string(marker)+*repaired;
      });
    }
  }
  const NativeTeUnit nominal{u.reading,u.surface,u.content_reading,u.content_surface};
  uint32_t repeated_flags=flags&kClausePolite;
  if((flags&kClauseCopula)&&NativeCopulaBoundary(nominal,true,true)){
    offer([&](bool* p){return RepairNativeCopulaAuxiliary(tail,tail,p);});
    repeated_flags|=kClauseCopula;
  }
  if((flags&kClauseNounReport)&&NativeCopulaBoundary(nominal,true,true))
    offer([&](bool* p){return RepairNativeNounReportConnector(tail,tail,p);});
  if(flags&kClauseMergedHonorific){
    const NativeTeUnit witness{u.reading,u.surface,u.content_reading,u.content_surface,true,true};
    if(NativeHonorificVerbBoundary(witness,true,false)){
      offer([&](bool* p){return RepairNativeHonorificAuxiliary(tail,tail,p);});
      repeated_flags|=kClauseHonorific;
    }
  }
  if((flags&kClauseHonorific)&&end>=2){
    const auto& prefix=units[end-2];
    const NativeTeUnit witness{u.reading,u.surface,u.content_reading,u.content_surface,true,true};
    if(prefix.reading=="お"&&prefix.surface=="お"&&
       (prefix.content_reading.empty()||
        (prefix.content_reading==prefix.reading&&prefix.content_surface==prefix.surface))&&
       NativeHonorificVerbBoundary(witness,false,true)){
      offer([&](bool* p){return RepairNativeHonorificAuxiliary(tail,tail,p);});
      repeated_flags|=kClauseHonorific;
    }
  }
  // Only a whole byte-identical duplication of a complete ending, not
  // ますます, triple repetitions, changed tense, or a converted tail.
  if(allow_repeated_completed&&repeated_flags)
    offer([&](bool* p){*p=false;return RepairRepeatedCompletedAuxiliary(tail,tail,repeated_flags);});
  if(flags&kClausePolite)offer([&](bool* p){return RepairNativePoliteAuxiliary(tail,tail,p);});
  if(flags&kClauseNegative)offer([&](bool* p){return RepairNativeNegativeAuxiliary(tail,tail,p);});
  if(flags&kClauseDesire)offer([&](bool* p){return RepairNativeDesireAuxiliary(tail,tail,p);});
  if(flags&kClauseTerminal)offer([&](bool* p){return RepairNativeTerminalClause(tail,tail,p);});
  if(flags&(kClauseTerminal|kClauseAdjective))offer([&](bool* p){return RepairNativeJudgementClause(tail,tail,(flags&kClauseAdjective)!=0,p);});
  if(flags&kClauseAdjectiveKu)offer([&](bool* p){return RepairNativeAdjectiveKu(tail,tail,p);});
  if(ambiguous||!chosen||chosen->empty())return std::nullopt;
  std::string output(native.substr(0,value_end));output+=*chosen;
  if(output.size()>kShortClauseSurfaceBytes||output==native)return std::nullopt;
  return Suggestion{Kind::kReading,std::move(output),false,preview};
}

}  // namespace mozc::rekey
