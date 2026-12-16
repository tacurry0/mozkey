// Deterministic adversarial inputs and work bounds, no production profile.
#include "rewriter/rekey_kana.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <random>
#include <string>

namespace {
using namespace mozc::rekey;
struct NoMatch final : StemDictionary {
  mutable int calls = 0;
  Stem Lookup(std::string_view) const override {
    ++calls;
    return {};
  }
};
}  // namespace

int main() {
  std::mt19937 rng(66);
  const std::string chars =
      "あかたなかあきけきつゃっしやゆょよがはばぱねさすいひをゅうよたおてのせけもに";
  const std::string endings[] = {"します", "した", "おねがします", "しました",
                                 "いたしました", "おね", "ありがとうござます",
                                 "おねがいいたします"};
  NoMatch dict;
  int max_calls = 0;
  for (int i = 0; i < 100000; ++i) {
    std::string s;
    if (i % 3 == 0) {
      const int n = rng() % 180;
      for (int j = 0; j < n; ++j) s += static_cast<char>(rng() % 256);
    } else {
      const int n = rng() % 15;
      for (int j = 0; j < n; ++j) {
        s += chars.substr(3 * (rng() % (chars.size() / 3)), 3);
      }
      s += endings[rng() % 8];
    }
    if (i % 5 == 0) {
      s += "をかくにんしてくたさい";
    }
    const unsigned int level = i % 6;
    const unsigned int app = (i / 6) % 6;
    dict.calls = 0;
    auto result = Suggest(
        {s, {true, level}, bool(i % 2), app, bool(i % 7), "確認して"}, dict);
    if (level < 2 || level > 4 || app >= 4) {
      assert(!result && dict.calls == 0);
    }
    if (result) assert(!result->value.empty());
    assert(dict.calls <= 16);
    max_calls = std::max(max_calls, dict.calls);
  }
  dict.calls = 0;
  assert(!Suggest({"かきくけこさしすしました", {true, 3}}, dict));
  assert(dict.calls == 16);
  std::cout << "stress=100000 random_probes_max=" << max_calls
            << " boundary_probes=" << dict.calls << '\n';
}
