// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_REWRITER_REKEY_STATS_H_
#define MOZC_REWRITER_REKEY_STATS_H_

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <locale>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace mozc::rekey_tools {
inline constexpr char kStatsPath[] = "user://rekey-conversions.v1";
inline constexpr char kStatsLock[] = "rekey-conversions-v1";
struct Counts {
  uint64_t chars = 0;
  uint64_t conversions = 0;
  uint64_t templates = 0;
  uint64_t offered = 0;
  uint64_t accepted = 0;
  uint64_t timed_chars = 0;
  uint64_t active_ms = 0;
  void Add(const Counts& c) {
    chars += c.chars;
    conversions += c.conversions;
    templates += c.templates;
    offered += c.offered;
    accepted += c.accepted;
    timed_chars += c.timed_chars;
    active_ms += c.active_ms;
  }
};

inline int DayKey(std::chrono::year_month_day day) {
  return static_cast<int>(day.year()) * 10000 +
         static_cast<int>(static_cast<unsigned>(day.month())) * 100 +
         static_cast<int>(static_cast<unsigned>(day.day()));
}
inline int64_t NowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

struct Ledger {
  // A deletion watermark prevents old unsynced in-memory results from
  // restoring erased counters. No per-conversion times are persisted.
  int64_t cleared_ms = 0;
  std::map<int, Counts> days;

  void Merge(const Ledger& pending) {
    for (const auto& [day, c] : pending.days) days[day].Add(c);
    while (days.size() > 366) days.erase(days.begin());
  }

  std::string Encode() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "1 " << cleared_ms << '\n';
    for (const auto& [day, c] : days) {
      out << day << ' ' << c.chars << ' ' << c.conversions << ' ' << c.templates
          << ' ' << c.offered << ' ' << c.accepted << ' ' << c.timed_chars
          << ' ' << c.active_ms << '\n';
    }
    return out.str();
  }
  static bool Decode(std::istream& in, Ledger* dest) {
    Ledger result;
    in.imbue(std::locale::classic());
    int version = 0;
    if (!(in >> version >> result.cleared_ms) || version != 1 ||
        result.cleared_ms < 0) return false;
    while ((in >> std::ws) && in.peek() != std::char_traits<char>::eof()) {
      int day;
      Counts c;
      if (!(in >> day >> c.chars >> c.conversions >> c.templates >>
            c.offered >> c.accepted >> c.timed_chars >> c.active_ms) ||
          day < 10000101 || day > 99991231 ||
          c.chars > 1000000000 || c.conversions > 1000000000 ||
          c.timed_chars > c.chars || c.active_ms > 1000000000 ||
          c.templates > c.conversions || c.offered > c.conversions ||
          c.accepted > c.offered || result.days.size() >= 366 ||
          !result.days.emplace(day, c).second) return false;
    }
    if (in.bad()) return false;
    *dest = std::move(result);
    return true;
  }
};

// Designed to accept only counts and booleans, never the committed text.
struct Pending {
  Ledger ledger;
  int64_t first_ms = 0;
  int64_t previous_ms = 0;
  int previous_day = 0;
  void Add(int day, int64_t now, uint64_t chars, bool from_template,
           bool offered, bool accepted) {
    if (ledger.days.empty()) first_ms = now;
    auto& c = ledger.days[day];
    c.chars += chars;
    ++c.conversions;
    c.templates += from_template;
    c.offered += offered || accepted;
    c.accepted += accepted;
    const int64_t elapsed = now - previous_ms;
    if (day == previous_day && elapsed > 0 && elapsed <= 30000) {
      c.active_ms += elapsed;
      c.timed_chars += chars;
    }
    previous_day = day;
    previous_ms = now;
    while (ledger.days.size() > 366) ledger.days.erase(ledger.days.begin());
  }
  void BreakInterval() { previous_day = 0; }
  bool Apply(Ledger* saved) const {
    if (ledger.days.empty() || first_ms <= saved->cleared_ms) return false;
    saved->Merge(ledger);
    return true;
  }
};
}  // namespace mozc::rekey_tools
#endif  // MOZC_REWRITER_REKEY_STATS_H_
