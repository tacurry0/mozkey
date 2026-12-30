// Synthetic inputs only; no IME, GUI, user profile, model or network.
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "rewriter/rekey_kana.h"

namespace {
using namespace mozc::rekey;
using View = std::string_view;
using Clock = std::chrono::steady_clock;

std::vector<View> Split(View s) {
  std::vector<View> row;
  for (;;) {
    size_t cut = s.find('\t');
    row.push_back(s.substr(0, cut));
    if (cut == View::npos) break;
    s.remove_prefix(cut + 1);
  }
  return row;
}

int Number(View s) {
  int n = 0;
  const auto result = std::from_chars(s.data(), s.data() + s.size(), n);
  if (result.ec != std::errc()) std::abort();
  return n;
}

// Replay raw OSS entries through the same ranker as the real rewriter.
// This intentionally does not simulate native suppression, token filtering,
// cost adjustments, ML ranking, the IME or a Windows user dictionary.
class Dictionary final : public StemDictionary {
 public:
  explicit Dictionary(const std::string& base) {
    std::ifstream ids(base + "/id.def");
    std::set<int> verbs, proper;
    std::string line;
    while (std::getline(ids, line)) {
      const int id = Number(line);
      if (line.find(" 名詞,サ変接続,") != std::string::npos) verbs.insert(id);
      if (line.find(" 名詞,固有名詞,") != std::string::npos) proper.insert(id);
    }
    if (proper.empty() || verbs.empty()) std::abort();
    for (int i = 0; i != 10; ++i) {
      std::ifstream in(base + "/dictionary0" + std::to_string(i) + ".txt");
      if (!in) std::abort();
      while (std::getline(in, line)) {
        auto row = Split(line);
        if (row.size() < 5 || row[0].size() > 27 || row[0].size() < 9) continue;
        const int l = Number(row[1]), r = Number(row[2]);
        auto& rank = data_[std::string(row[0])];
        rank.Consider(row[4], Number(row[3]), verbs.count(l) && verbs.count(r),
                      false, proper.count(l) || proper.count(r));
      }
    }
  }
  Stem Lookup(View reading) const override {
    ++calls;
    auto it = data_.find(std::string(reading));
    return it == data_.end() ? Stem{} : it->second.Finish();
  }
  mutable int calls = 0;

 private:
  std::unordered_map<std::string, StemRanker> data_;
};

struct Record {
  std::string group;
  std::string reading;
  std::string surface;
  int level;
  int style;
  bool predict;
  bool polite;
  bool known_abstention;
  std::string action_top;
  int preview = -1;  // -1 means this fixture does not test preview eligibility.
};

struct Totals {
  int count = 0;
  int correct = 0;
  int wrong = 0;
};

int main_impl(int argc, char** argv) {
  if (argc != 3 && argc != 4) return 2;
  // Override only maximum rows so the identical fixtures can run as Strong.
  const int override_max = argc == 4 ? Number(argv[3]) : 4;
  if (override_max != 3 && override_max != 4) return 2;
  Dictionary dictionary(argv[1]);
  std::ifstream file(argv[2]);
  std::vector<Record> records;
  std::string line;
  while (std::getline(file, line)) {
    if (line.empty() || line[0] == '#') continue;
    const auto row = Split(line);
    if (row.size() < 7 || row.size() > 9) return 2;
    bool abstain = false;
    View top;
    int preview = -1;
    for (size_t field = 7; field < row.size(); ++field) {
      const View option = row[field];
      if (option == "abstain" && row[2] != "-" && !abstain) {
        abstain = true;
      } else if (option.starts_with("top=") && option.size() > 4 &&
                 top.empty()) {
        top = option.substr(4);
      } else if ((option == "preview=0" || option == "preview=1") &&
                 preview == -1) {
        preview = option.back() - '0';
      } else {
        return 2;
      }
    }
    records.push_back({std::string(row[0]), std::string(row[1]),
                       std::string(row[2]),
                       row[3] == "4" ? override_max : Number(row[3]),
                       Number(row[4]),
                       Number(row[5]) != 0, PoliteContext(row[6]),
                       abstain, std::string(top), preview});
  }
  if (records.empty()) return 2;
  std::map<std::string, Totals> totals;
  const auto run = [&](const Record& r) {
    return Suggest({r.reading, {true, static_cast<uint32_t>(r.level)}, r.predict,
                    static_cast<uint32_t>(r.style), r.polite, r.action_top},
                   dictionary);
  };
  int max_probes = 0;
  size_t failures = 0;
  for (size_t i = 0; i < records.size(); ++i) {
    auto& r = records[i];
    dictionary.calls = 0;
    auto suggestion = run(r);
    max_probes = std::max(max_probes, dictionary.calls);
    auto& t = totals[r.group];
    ++t.count;
    const auto actual = suggestion ? suggestion->value : "-";
    const bool preview = suggestion && suggestion->reversible_live_preview;
    if (r.preview >= 0 && preview != (r.preview == 1)) {
      ++failures;
      std::cout << "preview mismatch fixture=" << i + 1 << '\n';
    }
    if (actual == r.surface &&
        (!suggestion || suggestion->after_object == !r.action_top.empty())) {
      ++t.correct;
    } else {
      if (!r.known_abstention || suggestion) ++failures;
      if (suggestion) ++t.wrong;
      // Only the fixture index is emitted. Never print the input text.
      std::cout << "miss fixture=" << i + 1 << (suggestion ? " wrong" : " abstain")
                << '\n';
    }
  }
  for (auto& [group, t] : totals) {
    std::cout << group << " correct=" << t.correct << "/" << t.count
              << " unwanted=" << t.wrong << '\n';
  }
  constexpr int cycles = 1000;
  std::vector<long long> times;
  times.reserve(records.size() * cycles);
  size_t offered = 0;
  for (int i = 0; i < cycles; ++i) {
    for (const auto& r : records) {
      const auto before = Clock::now();
      auto result = run(r);
      const auto after = Clock::now();
      offered += result.has_value();
      times.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(
                          after - before).count());
    }
  }
  std::sort(times.begin(), times.end());
  std::cout << "fixtures=" << records.size() << " probes_max=" << max_probes
            << " calls=" << times.size() << " offered=" << offered
            << " ns_p50=" << times[times.size()/2]
            << " ns_p95=" << times[times.size()*95/100]
            << " ns_max=" << times.back() << '\n';
  std::cout << "unexpected_failures=" << failures << '\n';
  return max_probes > 16 || failures != 0 ? 1 : 0;
}
}  // namespace

int main(int argc, char** argv) { return main_impl(argc, argv); }
