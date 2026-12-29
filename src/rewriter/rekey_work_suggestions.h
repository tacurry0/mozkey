// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_REWRITER_REKEY_WORK_SUGGESTIONS_H_
#define MOZC_REWRITER_REKEY_WORK_SUGGESTIONS_H_

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mozc::rekey_work {

struct Settings {
  bool dates = true;
  bool times = true;
  bool counts = true;
  bool technical = true;
  unsigned fiscal_month = 4;
  std::string_view holidays;  // Explicit local exclusions, comma separated.
};

struct Clock {
  std::chrono::year_month_day today{};
  int hour = -1;
  int minute = -1;
  int second = -1;
};

struct Suggestion {
  std::string value;
  std::string description;  // Never appended to the submitted text.
};

struct Result {
  std::vector<Suggestion> items;
  std::string warning;  // Only for a literal, uncorrected explicit date.
  void Add(std::string value, std::string description);
};

inline constexpr size_t kMaxBytes = 144;
inline constexpr size_t kMaxItems = 3;

// Match complete expressions only. All context is scoped to this request.
bool MayMatch(std::string_view key);
Clock LocalClock();
// Replace only the written weekday of a fully specified leading date.
// Both the reading and the literal native candidate must agree.
Result CheckWeekday(std::string_view reading, std::string_view surface);
Result Suggest(std::string_view key, const Clock& now, const Settings& settings,
               std::string_view previous_date = {});

}  // namespace mozc::rekey_work
#endif  // MOZC_REWRITER_REKEY_WORK_SUGGESTIONS_H_
