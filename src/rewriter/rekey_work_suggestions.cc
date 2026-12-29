// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#include "rewriter/rekey_work_suggestions.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "rewriter/rekey_tools.h"

namespace mozc::rekey_work {
namespace {
using namespace std::chrono;
using std::string;
using std::string_view;
using std::to_string;
using rekey_tools::UnsignedDecimal;
constexpr string_view kDigits = "0123456789";
constexpr std::array<string_view, 7> kDays = {"日","月","火","水","木","金","土"};
constexpr std::array<string_view, 7> kReadings = {
    "にち","げつ","か","すい","もく","きん","ど"};

bool Take(string_view& s, std::initializer_list<string_view> words) {
  for (auto word : words) {
    if (s.starts_with(word)) {
      s.remove_prefix(word.size());
      return true;
    }
  }
  return false;
}

std::optional<unsigned> Digits(string_view& s, size_t width, unsigned maximum) {
  const auto n = std::min(s.size(), s.find_first_not_of(kDigits));
  if (!n || n > width) return {};
  auto result = UnsignedDecimal(s.substr(0, n), maximum);
  if (result) s.remove_prefix(n);
  return result;
}

string Two(unsigned n) { return (n < 10 ? "0" : "") + to_string(n); }

string Weekday(sys_days d) {
  return "(" + string(kDays[weekday(d).c_encoding()]) + ")";
}

string ShortDate(sys_days d, bool month_part = true) {
  const year_month_day ymd(d);
  return (month_part ? to_string(unsigned(ymd.month())) + "月" : "") +
         to_string(unsigned(ymd.day())) + "日" + Weekday(d);
}

string YearLabel(int y, int current) {
  return to_string(y) + "年" + (y == current ? "・今年" :
      y == current + 1 ? "・来年" : y == current - 1 ? "・昨年" : "");
}

struct MonthDay {
  int y = 0;
  unsigned m = 0;
  unsigned d = 0;
  bool slash = false;
};

// Do not accept dots, arbitrary separators, short years or implicit MMDD.
// They occur frequently in IPs, versions, device names and ticket numbers.
std::optional<MonthDay> ReadDate(string_view& s) {
  MonthDay date;
  if (s.size() > 4 && s.find_first_not_of(kDigits) == 4) {
    auto y = Digits(s, 4, 9999);
    if (!y || *y < 1000) return {};
    date.y = *y;
    date.slash = Take(s, {"/"});
    if (!date.slash && !Take(s, {"年","ねん"})) return {};
  }
  auto m = Digits(s, 2, 12);
  if (!m || !*m) return {};
  const bool slash = Take(s, {"/"});
  if (date.y && date.slash != slash) return {};
  if (!slash && !Take(s, {"月","がつ"})) return {};
  auto d = Digits(s, 2, 31);
  if (!d || !*d) return {};
  if (!slash) Take(s, {"日","にち"});
  date.m = *m;
  date.d = *d;
  date.slash = slash;
  return date;
}

// Keep this year's date visible. At a year boundary prefer the nearby
// occurrence, including a recent December date in early January.
std::vector<sys_days> Occurrences(const MonthDay& md, year_month_day today) {
  const int y = int(today.year());
  std::vector<sys_days> dates;
  const auto add = [&](int n) {
    const year_month_day d = year(n) / md.m / md.d;
    if (n >= 1 && n <= 9999 && d.ok()) dates.emplace_back(d);
  };
  if (md.y) {
    add(md.y);
    return dates;
  }
  add(y);
  add(y + 1);
  if (md.m >= 11 && unsigned(today.month()) <= 2) add(y - 1);
  const auto distance = [&](sys_days date) {
    return std::chrono::abs(date - sys_days(today));
  };
  std::stable_sort(dates.begin(), dates.end(), [&](sys_days a, sys_days b) {
    return distance(a) < distance(b);
  });
  if (dates.size() > 2) dates.resize(2);
  return dates;
}

std::optional<unsigned> ReadWeekday(string_view s) {
  if (!Take(s, {"("}) || !s.ends_with(')')) return {};
  s.remove_suffix(1);
  for (unsigned i = 0; i < kDays.size(); ++i) {
    auto tail = s;
    if (Take(tail, {kDays[i], kReadings[i]})) {
      Take(tail, {"曜日","ようび","曜","よう"});
      if (tail.empty()) return i;
    }
  }
  return {};
}

void DateExpression(string_view s, year_month_day today, Result& out) {
  const auto md = ReadDate(s);
  if (!md) return;
  auto dates = Occurrences(*md, today);
  if (dates.empty()) return;
  const int current = int(today.year());
  const auto written = ReadWeekday(s);
  if (written && !md->y) {
    // Do not warn about an ambiguous year. Respect a weekday which
    // identifies the intended year, even if a different year is closer.
    std::erase_if(dates, [&](sys_days date) {
      return weekday(date).c_encoding() != *written;
    });
  }
  if (s.empty() || written) {
    for (const auto date : dates) {
      const int y = int(year_month_day(date).year());
      const string prefix = md->y ? to_string(y) + "年" : "";
      const bool mismatch = written && *written != weekday(date).c_encoding();
      if (mismatch) out.warning = "曜日不一致・正しくは" + Weekday(date);
      const string label = mismatch ? "曜日を修正・" + to_string(y) + "年"
                                    : YearLabel(y, current);
      const string compact = (md->y ? to_string(y) + "/" : "") +
          to_string(md->m) + "/" + to_string(md->d) + Weekday(date);
      if (written && md->slash) out.Add(compact, label);
      out.Add(prefix + ShortDate(date), label);
    }
    if (!written && out.items.size() < kMaxItems) {
      const auto first = dates.front();
      const int y = int(year_month_day(first).year());
      out.Add((md->y ? to_string(y) + "/" : "") + to_string(md->m) + "/" +
              to_string(md->d) + Weekday(first), YearLabel(y, current));
      if (md->y) out.Add(rekey_tools::BusinessIso(first), "日付");
    }
    return;
  }

  const bool range = Take(s, {"から","~","〜"});
  if (!range && !Take(s, {"と","、"})) return;
  const sys_days start = dates.front();
  const auto y = year_month_day(start).year();
  string text = (md->y ? to_string(int(y)) + "年" : "") + ShortDate(start);
  string label = YearLabel(int(y), current);
  for (int count = 1; count < 7; ++count) {
    const auto d = Digits(s, 2, 31);
    if (!d || !*d) return;
    Take(s, {"日","にち"});
    const year_month_day next = y / md->m / *d;
    if (!next.ok()) return;
    if (range) {
      const auto elapsed = (sys_days(next) - start).count();
      if (!s.empty() || elapsed < 0) return;
      out.Add(text + "～" + ShortDate(next, false),
              to_string(int(y)) + "年・" + to_string(elapsed + 1) + "日間");
      return;
    }
    text += "、" + ShortDate(next);
    if (s.empty()) {
      out.Add(text, label);
      return;
    }
    if (!Take(s, {"と","、"})) return;
  }
}

// A written date anchors a deadline or bounded repeated schedule. A count
// is explicit; no holiday guessing, prose completion or recurring action.
void AnchoredDateExpression(string_view s, year_month_day today,
                            const Settings& prefs, Result& out) {
  const auto md = ReadDate(s);
  if (!md) return;
  const bool from = Take(s, {"から"});
  if (!from && !Take(s, {"の"})) return;
  if (s.empty()) return;
  int cadence = 0;
  if (from && Take(s, {"毎週","まいしゅう"})) cadence = 7;
  else if (from && Take(s, {"隔週","かくしゅう"})) cadence = 14;
  if (from && cadence == 0) {
    auto q = s;
    auto n = Digits(q, 2, 52);
    if (n && *n && Take(q, {"週間ごと","しゅうかんごと","週間毎","しゅうかんおき","週間おき"})) {
      cadence = int(*n) * 7;
      s = q;
    }
  }
  const auto dates = Occurrences(*md, today);
  if (dates.empty()) return;
  const int current = int(today.year());
  if (cadence) {
    auto count = Digits(s, 1, 8);
    if (!count || *count < 2 || !Take(s, {"回","かい"}) || !s.empty()) return;
    for (const auto start : dates) {
      const int y = int(year_month_day(start).year());
      const auto last = start + days(cadence * int(*count - 1));
      const int ey = int(year_month_day(last).year());
      if (ey > 9999) continue;
      const bool with_year = md->y || ey != y;
      string value;
      for (unsigned i = 0; i < *count; ++i) {
        const auto date = start + days(cadence * int(i));
        if (i) value += "、";
        if (with_year) value += to_string(int(year_month_day(date).year())) + "年";
        value += ShortDate(date);
      }
      const string label = (ey == y ? YearLabel(y,current) : to_string(y)+"年→"+to_string(ey)+"年") +
          "・" + (cadence == 7 ? string("毎週") : cadence == 14 ? string("隔週") : to_string(cadence/7)+"週間ごと") + to_string(*count) + "回";
      out.Add(std::move(value), label);
    }
    return;
  }
  const auto n = Digits(s,4,3660);
  if (!n || !*n) return;
  const bool business = Take(s, {"営業日","えいぎょうび"});
  const bool weeks = !business && Take(s, {"週間","しゅうかん"});
  if (!business && !weeks && !Take(s, {"日","にち"})) return;
  const bool before = Take(s, {"前","まえ"});
  if ((!before && !Take(s,{"後","ご"})) || !s.empty()) return;
  std::optional<rekey_tools::BusinessCalendar> calendar;
  if (business) {
    if (prefs.holidays.size() > 8192) return;
    string holidays(prefs.holidays);
    std::replace(holidays.begin(),holidays.end(),',','\n');
    calendar = rekey_tools::ParseBusinessCalendar(holidays,{});
    if (!calendar->error.empty()) return;
  }
  const int delta = int(*n) * (weeks ? 7 : 1) * (before ? -1 : 1);
  for (const auto start : dates) {
    auto date = start + days(delta);
    string rule;
    if (business) {
      const auto r = rekey_tools::BusinessDayOffsetWithCalendar(start,delta,*calendar);
      if (!r.error.empty()) continue;
      auto resolved = rekey_tools::BusinessDate(r.iso);
      if (!resolved) continue;
      date = *resolved;
      rule = r.holiday_count ? "・土日と指定休日除外" : "・土日のみ除外";
    }
    const int y = int(year_month_day(start).year()), ey = int(year_month_day(date).year());
    if (ey < 1 || ey > 9999) continue;
    const string value = (md->y || ey != y ? to_string(ey)+"年" : "") + ShortDate(date);
    const string label = to_string(y)+"年"+ShortDate(start)+"の"+to_string(*n)+
        (business ? "営業日" : weeks ? "週間" : "日") + (before ? "前" : "後") + rule;
    out.Add(value,label);
  }
}

void RelativeDate(string_view s, year_month_day today, const Settings& prefs,
                  string_view previous, Result& out) {
  const auto start = sys_days(today);
  const int y = int(today.year());
  if (s == "よくしゅう" || s == "翌週" || s == "さらによくしゅう") {
    if (previous.empty() || previous.size() > 64) return;
    const auto md = ReadDate(previous);
    const auto day = ReadWeekday(previous);
    if (!md || !day) return;
    for (auto d : Occurrences(*md, today)) {
      if (weekday(d).c_encoding() != *day) continue;
      d += days(7);
      if (int(year_month_day(d).year()) > 9999) return;
      out.Add(ShortDate(d), to_string(int(year_month_day(d).year())) + "年・前の日付の翌週");
      return;
    }
    return;
  }
  if (s == "こんねんど" || s == "今年度" || s == "らいねんど" ||
      s == "来年度" || s == "ねんどまつ" || s == "年度末") {
    if (prefs.fiscal_month < 1 || prefs.fiscal_month > 12) return;
    const int fy = y - (unsigned(today.month()) < prefs.fiscal_month);
    const auto next = sys_days(year(fy + 1) / prefs.fiscal_month / 1);
    if (s == "こんねんど" || s == "今年度") {
      out.Add(to_string(fy) + "年度", to_string(prefs.fiscal_month) + "月始まり");
    } else {
      const bool end = s == "ねんどまつ" || s == "年度末";
      const auto d = next - days(end ? 1 : 0);
      out.Add(to_string(int(year_month_day(d).year())) + "年" + ShortDate(d),
              to_string(end ? fy : fy + 1) + (end ? "年度末" : "年度開始"));
    }
    return;
  }
  auto tail = s;
  if (const auto n = Digits(tail, 4, 3660); n && *n) {
    if (Take(tail, {"営業日","えいぎょうび"})) {
      const bool before = Take(tail, {"前","まえ"});
      if ((!before && !Take(tail, {"後","ご"})) || !tail.empty() ||
          prefs.holidays.size() > 8192) return;
      string exclusions(prefs.holidays);
      std::replace(exclusions.begin(), exclusions.end(), ',', '\n');
      const auto result = rekey_tools::BusinessDayOffset(
          rekey_tools::BusinessIso(start), before ? -int(*n) : int(*n), exclusions);
      if (!result.error.empty()) return;
      const auto d = rekey_tools::BusinessDate(result.iso);
      if (d) out.Add(ShortDate(*d), result.iso.substr(0, 4) +
          (result.holiday_count ? "年・土日と指定休日除外" : "年・土日のみ除外"));
      return;
    }
    const bool weeks = Take(tail, {"週間","しゅうかん"});
    if (!weeks && !Take(tail, {"日","にち"})) return;
    const bool before = Take(tail, {"前","まえ"});
    if ((!before && !Take(tail, {"後","ご"})) || !tail.empty()) return;
    const int delta = int(*n) * (weeks ? 7 : 1);
    const auto date = start + days(before ? -delta : delta);
    const int target = int(year_month_day(date).year());
    if (target > 0 && target <= 9999)
      out.Add(ShortDate(date), to_string(target) + "年・" + to_string(delta) +
                              (before ? "日前" : "日後"));
    return;
  }

  // Reuse Rekey's Monday-based week and nth/last-weekday rules.
  string command;
  struct Prefix { string_view reading, word; };
  constexpr Prefix prefixes[] = {
      {"こんしゅう","今週"}, {"らいしゅう","来週"}, {"さらいしゅう","再来週"},
      {"せんしゅう","先週"}, {"こんげつ","今月"}, {"らいげつ","来月"},
      {"さらいげつ","再来月"}, {"せんげつ","先月"}};
  for (const auto& prefix : prefixes) {
    if (!Take(s, {prefix.reading, prefix.word})) continue;
    command = prefix.word;
    break;
  }
  if (command.empty() || s.empty()) return;
  if (s == "まつ" || s == "末" || s == "ついたち" || s == "初") {
    command += s;
  } else {
    if (Take(s, {"だい","第"})) {
      auto index = Digits(s, 1, 5);
      if (!index || !*index) return;
      command += "第" + to_string(*index);
    } else if (Take(s, {"さいしゅう","最終"})) {
      command += "最終";
    }
    bool found = false;
    for (size_t i = 0; i < kDays.size(); ++i) {
      if (!Take(s, {kReadings[i], kDays[i]})) continue;
      Take(s, {"ようび","曜日","よう","曜"});
      if (!s.empty()) return;
      command += string(kDays[i]) + "曜日";
      found = true;
      break;
    }
    if (!found) return;
  }
  const string label = rekey_tools::Calendar(command + "=", today);
  const auto sep = label.find("年");
  if (sep == string::npos) return;
  string date = rekey_tools::Normalize(label.substr(sep + string_view("年").size()));
  out.Add(std::move(date), label.substr(0, sep) + "年");
}

string TimeText(unsigned minutes) {
  return (minutes >= 1440 ? "翌" : "") + to_string(minutes / 60 % 24) +
         ":" + Two(minutes % 60);
}

string Duration(unsigned minutes) {
  if (minutes < 60) return to_string(minutes) + "分";
  if (minutes % 60 == 0) return to_string(minutes / 60) + "時間";
  return rekey_tools::DurationText(minutes);
}

std::optional<unsigned> WallTime(string_view s) {
  if (s.find(':') != s.npos) return rekey_tools::TimeMinutes(s, 23);
  bool am = Take(s, {"午前","ごぜん"});
  bool pm = !am && Take(s, {"午後","ごご"});
  const auto h = Digits(s, 2, (am || pm) ? 11 : 23);
  if (!h || !Take(s, {"時","じ"})) return {};
  const unsigned hour = *h + (pm ? 12 : 0);
  if (s.empty()) return hour * 60;
  if (s == "半" || s == "はん") return hour * 60 + 30;
  const auto m = Digits(s, 2, 59);
  if (!m) return {};
  // The complete explicit hour and minute are enough before the IME
  // user types the final 分. Ambiguous Japanese AM/PM 12 remains rejected.
  Take(s, {"分","ふん","ぷん"});
  if (!s.empty()) return {};
  return hour * 60 + *m;
}

// Explicit start/end dates, optionally both with clocks. Retain the real
// years in cross-year ranges. Never infer a reversed same-month range,
// a missing clock, or a rollover other than December to January.
struct RangeEndpoint {
  MonthDay date;
  std::optional<unsigned> clock;
};
std::optional<RangeEndpoint> ReadRangeEndpoint(string_view s) {
  const auto original = s;
  const auto md = ReadDate(s);
  if (!md) return {};
  if (s.empty()) return RangeEndpoint{*md, {}};
  const auto date_text = original.substr(0, original.size() - s.size());
  const bool marker = date_text.ends_with("日") || date_text.ends_with("にち");
  const bool separated = Take(s, {" ", "　"}) || (marker && Take(s, {"の"}));
  if (!marker && !separated) return {};
  const auto clock = WallTime(s);
  if (!clock) return {};
  return RangeEndpoint{*md, clock};
}
void FullDateRange(string_view s, year_month_day today, bool times, Result& out) {
  size_t offset = s.npos, separator_size = 0;
  for (auto sep : {string_view("から"), string_view("~"), string_view("〜")}) {
    const auto i = s.find(sep);
    if (i == s.npos) continue;
    if (offset != s.npos || s.find(sep, i + sep.size()) != s.npos) return;
    offset = i; separator_size = sep.size();
  }
  if (offset == s.npos) return;
  auto right = s.substr(offset + separator_size);
  if (right.ends_with("まで")) right.remove_suffix(string_view("まで").size());
  const bool next_year = Take(right, {"翌年", "よくねん"});
  const auto first = ReadRangeEndpoint(s.substr(0, offset));
  const auto last = ReadRangeEndpoint(right);
  if (!first || !last || (next_year && last->date.y) ||
      bool(first->clock) != bool(last->clock) || (first->clock && !times)) return;
  // If only the end has a written year, the start would be ambiguous.
  if (!first->date.y && last->date.y) return;
  const int current = int(today.year());
  for (const auto start : Occurrences(first->date, today)) {
    const int y = int(year_month_day(start).year());
    const bool rollover = next_year || (!last->date.y && first->date.m == 12 && last->date.m == 1);
    const int end_year = last->date.y ? last->date.y : y + int(rollover);
    if (end_year > 9999) continue;
    const year_month_day emd = year(end_year) / last->date.m / last->date.d;
    if (!emd.ok()) continue;
    const sys_days end(emd);
    const auto elapsed = (end - start).count();
    if (elapsed < 0 || elapsed > 3660) continue;
    const bool cross_year = end_year != y;
    const auto label_date = [&](sys_days date, int year, bool explicit_year) {
      return (explicit_year ? to_string(year) + "年" : "") + ShortDate(date);
    };
    string value = label_date(start, y, first->date.y || cross_year);
    string label = cross_year ? to_string(y) + "年→" + to_string(end_year) + "年" : YearLabel(y, current);
    if (first->clock) {
      const auto minutes = elapsed * 1440 + int(*last->clock) - int(*first->clock);
      if (minutes <= 0) continue;
      value += " " + TimeText(*first->clock) + "～" + label_date(end, end_year, last->date.y || cross_year) + " " + TimeText(*last->clock);
      const unsigned whole_days = static_cast<unsigned>(minutes / 1440);
      const unsigned remainder = static_cast<unsigned>(minutes % 1440);
      label += "・所要" + (whole_days ? to_string(whole_days) + "日" : "") + (remainder ? Duration(remainder) : "");
    } else {
      value += "～" + label_date(end, end_year, last->date.y || cross_year);
      label += "・" + to_string(elapsed + 1) + "日間";
    }
    out.Add(std::move(value), std::move(label));
  }
}

// A date followed by an explicit clock or same-day range. The date/time
// boundary must be witnessed by 日/にち, one space, or the day marker + の.
// Never absorb prose or interpret an earlier ending hour as tomorrow.
void DateClockExpression(string_view s, year_month_day today, Result& out) {
  const string_view original = s;
  const auto md = ReadDate(s);
  if (!md || s.empty()) return;
  const auto date_text = original.substr(0, original.size() - s.size());
  const bool day_marker = date_text.ends_with("日") || date_text.ends_with("にち");
  const bool separated = Take(s, {" ","　"}) || (day_marker && Take(s, {"の"}));
  if (!day_marker && !separated) return;
  std::optional<unsigned> start, end;
  for (string_view sep : {"から","~","〜"}) {
    const auto i = s.find(sep);
    if (i == s.npos) continue;
    if (start || end) return;
    start = WallTime(s.substr(0, i));
    auto tail = s.substr(i + sep.size());
    if (tail.ends_with("まで")) tail.remove_suffix(string_view("まで").size());
    end = WallTime(tail);
    if (!start || !end || *end <= *start) return;
  }
  if (!end) start = WallTime(s);
  if (!start) return;
  const auto dates = Occurrences(*md, today);
  if (dates.empty()) return;
  const string clock = TimeText(*start) + (end ? "～" + TimeText(*end) : "");
  const string duration = end ? "・所要" + Duration(*end - *start) : "";
  const int current = int(today.year());
  for (const auto day : dates) {
    const int y = int(year_month_day(day).year());
    const string prefix = md->y ? to_string(y) + "年" : "";
    out.Add(prefix + ShortDate(day) + " " + clock, YearLabel(y, current) + duration);
  }
  if (!md->y && out.items.size() < kMaxItems) {
    const auto day = dates.front();
    const int y = int(year_month_day(day).year());
    out.Add(to_string(y) + "年" + ShortDate(day) + " " + clock,
            YearLabel(y, current) + duration);
  }
}

// Only whole minutes are representable. Reject fractions which would
// silently change an end time, and distinguish 時 (clock) from 時間.
std::optional<unsigned> ReadDuration(string_view s) {
  const auto n = Digits(s, 5, 99999);
  if (!n) return {};
  if (s == "ふん" || s == "ぷん" || s == "分") return *n;
  unsigned extra = 0;
  if (Take(s, {"."})) {
    const size_t len = s.find_first_not_of(kDigits);
    const auto fraction = Digits(s, 2, 99);
    if (!fraction) return {};
    const unsigned hundredths = *fraction * (len == 1 ? 10 : 1);
    if (hundredths * 60 % 100) return {};
    extra = hundredths * 60 / 100;
  }
  if (!Take(s, {"じかん","時間"})) return {};
  if (!s.empty()) {
    if (extra) return {};
    if (s == "はん" || s == "半") extra = 30;
    else {
      const auto minutes = Digits(s, 2, 59);
      if (!minutes || !Take(s, {"分","ふん","ぷん"}) || !s.empty()) return {};
      extra = *minutes;
    }
  }
  return *n * 60 + extra;
}

void TimeExpression(string_view s, const Clock& now, Result& out) {
  if (s.size() == 4 && s.find_first_not_of(kDigits) == s.npos) {
    const auto h = UnsignedDecimal(s.substr(0, 2), 23);
    const auto m = UnsignedDecimal(s.substr(2), 59);
    if (h && m) {
      out.Add(string(s.substr(0, 2)) + ":" + string(s.substr(2)),
              string(*h >= 12 ? "午後" : "午前") + to_string(*h % 12) +
              "時" + Two(*m) + "分");
    }
    return;
  }
  if (Take(s, {"いまから","今から"})) {
    const auto length = ReadDuration(s);
    if (length && *length && *length <= 1440 && now.hour >= 0 &&
        now.hour < 24 && now.minute >= 0 && now.minute < 60)
      out.Add(TimeText(now.hour * 60 + now.minute + *length), Duration(*length) + "後");
    return;
  }
  for (string_view sep : {"から","~","〜"}) {
    const auto index = s.find(sep);
    if (index == s.npos) continue;
    const auto start = WallTime(s.substr(0, index));
    if (!start) return;
    s.remove_prefix(index + sep.size());
    std::optional<unsigned> rest;
    for (string_view marker : {"きゅうけい","休憩"}) {
      const auto pos = s.find(marker);
      if (pos == s.npos) continue;
      const auto value = s.substr(pos + marker.size());
      rest = ReadDuration(value);
      if (!rest) {
        const auto h = UnsignedDecimal(value, 24);
        if (!h) return;
        rest = *h * 60;
      }
      s = s.substr(0, pos);
      break;
    }
    auto length = ReadDuration(s);
    if (!length) {
      const auto end = WallTime(s);
      if (!end) return;
      length = (*end + 1440 - *start) % 1440;
    }
    if (*length > 1440 || rest.value_or(0) > *length) return;
    const string range = TimeText(*start) + "～" + TimeText(*start + *length);
    const unsigned actual = *length - rest.value_or(0);
    const string duration = (rest ? "実働" : "") + Duration(actual);
    const string note = rest ? "休憩" + Duration(*rest) : to_string(actual) + "分";
    out.Add(range, duration);
    out.Add(range + "（" + duration + "）", note);
    out.Add(Duration(actual), rest ? "実働" : "所要時間");
    return;
  }
  if (const auto at = WallTime(s)) {
    out.Add(TimeText(*at), "時刻");
  } else if (const auto minutes = ReadDuration(s)) {
    if (*minutes >= 60) {
      out.Add(Duration(*minutes), to_string(*minutes) + "分");
      out.Add(to_string(*minutes) + "分", Duration(*minutes));
      if (*minutes % 3 == 0)
        out.Add(rekey_tools::Format(*minutes / 60.0) + "時間", "時間換算");
    }
  } else {
    const auto n = Digits(s, 7, 9999999);
    if (!n) return;
    if (s == "びょう" || s == "秒") {
      if (*n && *n % 60 == 0) out.Add(Duration(*n / 60), "秒換算");
    } else if (s == "ms") {
      out.Add(rekey_tools::Format(*n / 1000.0) + "秒", "ミリ秒換算");
    } else if (s == "にちほかん" || s == "日保管") {
      out.Add(to_string(*n * 24) + "時間", "1日24時間");
    }
  }
}

string Counter(string_view& s) {
  if (Take(s, {"台","だい"})) return "台";
  if (Take(s, {"件","けん"})) return "件";
  if (Take(s, {"人","にん"})) return "人";
  if (Take(s, {"名","めい"})) return "名";
  if (Take(s, {"個","こ"})) return "個";
  if (Take(s, {"社","しゃ"})) return "社";
  return {};
}

string Percentage(uint64_t part, uint64_t total) {
  // Up to nine digits per operand. Round once, in integer tenths.
  const uint64_t tenths = (part * 1000 + total / 2) / total;
  if (part && !tenths) return "0.1%未満";
  if (part < total && tenths == 1000) return "99.9%超";
  return to_string(tenths / 10) +
      (tenths % 10 ? "." + to_string(tenths % 10) : "") + "%";
}

string Commas(uint64_t n) {
  string text = to_string(n);
  for (size_t i = text.size(); i > 3; i -= 3) text.insert(i - 3, ",");
  return text;
}

void Counts(string_view s, Result& out) {
  if (s.size() > 1 && s.front() == '0' && kDigits.find(s[1]) != s.npos) return;
  const auto a = Digits(s, 9, 999999999);
  if (!a) return;
  if (Take(s, {"えん","円"})) {
    if (!Take(s, {"×","*","かける"})) return;
    const auto b = Digits(s, 6, 999999);
    if (!b || !*b || !Take(s, {"人","にん","名","めい"}) || !s.empty()) return;
    out.Add(Commas(uint64_t(*a) * *b) + "円", to_string(*b) + "人分");
    return;
  }
  if (Take(s, {"から","→"})) {
    const auto b = Digits(s, 9, 999999999);
    if (!b || !s.empty() || !*a || *a == *b) return;
    const unsigned delta = *b > *a ? *b - *a : *a - *b;
    out.Add(to_string(*a) + "→" + to_string(*b) + "（" +
            Percentage(delta, *a) + (*b > *a ? "増）" : "減）"),
            (*b > *a ? "+" : "-") + to_string(delta));
    return;
  }
  const bool fraction = Take(s, {"/"});
  string unit;
  if (!fraction) {
    unit = Counter(s);
    if (unit.empty() || !Take(s, {"中","ちゅう"})) return;
  }
  const auto b = Digits(s, 9, 999999999);
  if (!b) return;
  const string end = Counter(s);
  if (fraction) unit = end;
  if (unit.empty() || (!end.empty() && end != unit)) return;
  const bool complete = Take(s, {"かんりょう","完了"});
  if (!s.empty()) return;
  const unsigned total = fraction ? *b : *a;
  const unsigned done = fraction ? *a : *b;
  if (!total || done > total) return;
  const string pct = Percentage(done, total);
  const string left = "残り" + to_string(total - done) + unit;
  const string base = (fraction ? to_string(done) + unit + "／" + to_string(total) + unit
                               : to_string(total) + unit + "中" + to_string(done) + unit) +
                      (complete ? "完了" : "");
  out.Add(base, pct + "・" + left);
  out.Add(base + "（" + pct + "）", left);
  out.Add(left, "全" + to_string(total) + unit);
}

void Technical(string_view s, Result& out) {
  if (s.find('/') != s.npos && s.find('.') != s.npos) {
    const string input(s);
    const auto mask = rekey_tools::Subnet("mask:" + input);
    if (!mask.empty()) {
      const auto hosts = rekey_tools::Subnet("hosts:" + input);
      out.Add(mask, "サブネットマスク");
      out.Add("使用可能" + hosts + "アドレス", "IPv4・計算上");
      out.Add(rekey_tools::Subnet("range:" + input), "ホスト範囲");
      return;
    }
  }
  if (s.size() == 20 && s[10] == ' ' &&
      (s.ends_with(" UTC") || s.ends_with(" JST"))) {
    string date_time(s.substr(0, 16));
    if (date_time[4] == '/' && date_time[7] == '/')
      std::replace(date_time.begin(), date_time.end(), '/', '-');
    const bool utc = s.ends_with(" UTC");
    const auto stamp = rekey_tools::TimestampNanos(
        "ts:" + date_time + (utc ? ":00Z" : ":00+09:00"));
    if (!stamp) return;
    const auto fields = rekey_tools::FormatTimestamp(*stamp);
    string converted = (utc ? fields.jst : fields.utc).substr(0, 16);
    std::replace(converted.begin(), converted.end(), '-', '/');
    out.Add(converted + (utc ? " JST" : " UTC"), utc ? "+9時間" : "-9時間");
    return;
  }
  for (string_view separator : {"から", "→", "を"}) {
    const auto i = s.find(separator);
    if (i == s.npos) continue;
    auto right = s.substr(i + separator.size());
    const bool compression = separator == "を";
    if (compression) {
      if (right.ends_with("にあっしゅく")) right.remove_suffix(string_view("にあっしゅく").size());
      else if (right.ends_with("に圧縮")) right.remove_suffix(string_view("に圧縮").size());
      else return;
    }
    const auto a = rekey_tools::BackupBytes(s.substr(0, i));
    const auto b = rekey_tools::BackupBytes(right);
    if (!a || !b || !*a || *a == *b) return;
    const auto change = *b - *a;
    string amount = rekey_tools::BackupSizeText(change, false);
    // Keep matching user units in the report (e.g. 0.81TB, not 810GB).
    const auto left = s.substr(0, i);
    for (string_view unit : {"TiB","GiB","MiB","KiB","TB","GB","MB","kB","KB"}) {
      if (!left.ends_with(unit) || !right.ends_with(unit)) continue;
      const auto scale = rekey_tools::BackupBytes("1" + string(unit));
      if (scale) amount = rekey_tools::BackupFormat(std::abs(change) / *scale) + string(unit);
      break;
    }
    const string pct = "約" + rekey_tools::BackupFormat(
        std::round(std::abs(change) / *a * 1000.0) / 10.0) + "%";
    const string direction = change > 0 ? "増加" : (compression ? "削減" : "減少");
    if (compression) out.Add(pct + direction, amount);
    out.Add(amount + direction + "（" + pct + "）", "容量差");
    return;
  }
  struct Rate { string_view unit, target; double factor; };
  constexpr Rate rates[] = {{"Gbps","MB/s",125}, {"gbps","MB/s",125},
                            {"Mbps","MB/s",0.125}, {"mbps","MB/s",0.125},
                            {"kbps","kB/s",0.125}};
  for (const auto& rate : rates) {
    if (!s.ends_with(rate.unit)) continue;
    const auto number = rekey_tools::Number(s.substr(0, s.size() - rate.unit.size()));
    if (number && *number > 0)
      out.Add(rekey_tools::Format(*number * rate.factor) + string(rate.target), "理論値");
    return;
  }
  // Keep SI and IEC units, and bits and bytes, distinct.
  constexpr string_view si[] = {"B","kB","MB","GB","TB"};
  constexpr string_view iec[] = {"B","KiB","MiB","GiB","TiB"};
  const auto bytes = rekey_tools::BackupBytes(s);
  if (!bytes || !*bytes) return;
  const bool binary = s.ends_with("iB");
  const auto* units = binary ? iec : si;
  const double radix = binary ? 1024 : 1000;
  for (int i = 4; i >= 1; --i) {
    if (!s.ends_with(units[i])) continue;
    const auto n = rekey_tools::Number(s.substr(0, s.size() - units[i].size()));
    if (!n) return;
    if (i < 4 && *n >= radix)
      out.Add(rekey_tools::Format(*n / radix) + string(units[i + 1]), "容量換算");
    out.Add(rekey_tools::Compute(s), "容量換算");
    return;
  }
}

void FileDate(string_view key, const Clock& now, Result& out) {
  const auto today = now.today;
  const int y = int(today.year());
  const string stamp = to_string(y) + Two(unsigned(today.month())) + Two(unsigned(today.day()));
  if (key == "きょうふぁいる" || key == "今日ファイル") {
    out.Add(stamp, "ファイル名");
  } else if (key == "きょうはいふん") {
    out.Add(stamp.substr(0, 4) + "-" + stamp.substr(4, 2) + "-" + stamp.substr(6), "日付");
  } else if (key == "いまふぁいる" && now.hour >= 0 && now.hour < 24 &&
             now.minute >= 0 && now.minute < 60 && now.second >= 0 && now.second < 60) {
    out.Add(stamp + "_" + Two(now.hour) + Two(now.minute) + Two(now.second), "ファイル名");
  } else if (key == "れいわ" && today >= year(2019)/5/1) {
    out.Add("令和" + (y == 2019 ? string("元") : to_string(y - 2018)) + "年",
            to_string(y) + "年");
  } else if (key == "ていれいふぁいる") {
    out.Add(stamp + "_定例会議事録", "ファイル名");
  } else if (key == "せんげつぶん" || key == "こんげつぶん") {
    const auto m = today.year() / today.month() - months(key == "せんげつぶん" ? 1 : 0);
    out.Add(to_string(int(m.year())) + "年" + to_string(unsigned(m.month())) + "月分", "対象月");
  } else if (key == "きょうげんざい" || key == "きょうじてん") {
    out.Add(to_string(y) + "年" + to_string(unsigned(today.month())) + "月" +
            to_string(unsigned(today.day())) + "日" +
            (key == "きょうげんざい" ? "現在" : "時点"), "今日");
  }
}
}  // namespace

void Result::Add(std::string value, std::string description) {
  if (value.empty() || items.size() >= kMaxItems) return;
  for (const auto& item : items) {
    if (item.value == value) return;
  }
  items.push_back({std::move(value), std::move(description)});
}

bool MayMatch(std::string_view key) {
  if (key.size() < 3 || key.size() > kMaxBytes) return false;
  if ('0' <= key.front() && key.front() <= '9') return true;
  if (key.starts_with("\xef\xbc")) return true;
  return Take(key, {"こん","らい","さら","せん","よく","ねんど","いま",
                    "きょう","ていれい","れいわ","ごぜん","ごご","午前","午後","今","来","再来","先","翌","年度"});
}

Result CheckWeekday(std::string_view reading, std::string_view surface) {
  if (reading.size() > kMaxBytes || surface.size() > kMaxBytes ||
      surface.find_first_of("\r\n\t") != surface.npos) return {};
  const string r = rekey_tools::Normalize(reading);
  const string v = rekey_tools::Normalize(surface);
  string_view key = r, text = v;
  const auto a = ReadDate(key), b = ReadDate(text);
  if (!a || !b || !a->y || a->y != b->y || a->m != b->m || a->d != b->d)
    return {};
  const auto left = key.find(')'), right = text.find(')');
  if (left == key.npos || right == text.npos) return {};
  const auto typed = ReadWeekday(key.substr(0, left + 1));
  const auto shown = ReadWeekday(text.substr(0, right + 1));
  if (!typed || typed != shown) return {};
  auto tail = key.substr(left + 1);
  if (!tail.empty() && !Take(tail, {"に","の","は","から","まで","と","を","で","、","。"}))
    return {};
  const year_month_day date = year(a->y) / a->m / a->d;
  if (!date.ok() || weekday(sys_days(date)).c_encoding() == *typed) return {};
  // Keep the original date, parentheses, zero padding and following text.
  const size_t open = surface.find('(');
  const size_t wide = surface.find("（");
  if (open == surface.npos && wide == surface.npos) return {};
  const size_t position = open < wide ? open + 1 : wide + string_view("（").size();
  if (!surface.substr(position).starts_with(kDays[*typed])) return {};
  string fixed(surface);
  fixed.replace(position, kDays[*typed].size(), kDays[weekday(sys_days(date)).c_encoding()]);
  Result result;
  result.warning = "曜日不一致・正しくは" + Weekday(date);
  result.Add(std::move(fixed), "曜日を修正・" + to_string(a->y) + "年");
  return result;
}

Clock LocalClock() {
  const auto now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  if (localtime_s(&local, &now) != 0) return {};
#else
  if (localtime_r(&now, &local) == nullptr) return {};
#endif
  return {std::chrono::year(local.tm_year + 1900) / (local.tm_mon + 1) / local.tm_mday,
          local.tm_hour, local.tm_min, local.tm_sec};
}

Result Suggest(std::string_view key, const Clock& now, const Settings& settings,
               std::string_view previous_date) {
  Result result;
  if (!MayMatch(key) || key.ends_with('=') || key.ends_with("＝")) return result;
  const string normalized = rekey_tools::Normalize(key);
  const string_view s(normalized);
  const bool numeric = !s.empty() && '0' <= s.front() && s.front() <= '9';
  if (settings.dates && now.today.ok()) {
    if (numeric) {
      AnchoredDateExpression(s, now.today, settings, result);
      if (result.items.empty()) FullDateRange(s, now.today, settings.times, result);
      if (result.items.empty() && settings.times) DateClockExpression(s, now.today, result);
      if (result.items.empty()) DateExpression(s, now.today, result);
    }
    else FileDate(s, now, result);
    if (result.items.empty()) RelativeDate(s, now.today, settings, previous_date, result);
  }
  if (result.items.empty() && settings.counts && numeric) Counts(s, result);
  if (result.items.empty() && settings.times) TimeExpression(s, now, result);
  if (result.items.empty() && settings.technical && numeric) Technical(s, result);
  return result;
}
}  // namespace mozc::rekey_work
