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

string TimeText(unsigned minutes);
std::optional<unsigned> WallTime(string_view s);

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
  bool business_cadence = false;
  string cadence_label;
  if (from && Take(s, {"毎週","まいしゅう"})) {
    cadence = 7; cadence_label = "毎週";
  } else if (from && Take(s, {"隔週","かくしゅう"})) {
    cadence = 14; cadence_label = "隔週";
  } else if (from && Take(s, {"毎日","まいにち"})) {
    cadence = 1; cadence_label = "毎日";
  } else if (from && Take(s, {"毎営業日","まいえいぎょうび"})) {
    cadence = 1; business_cadence = true; cadence_label = "毎営業日";
  }
  if (from && cadence == 0) {
    auto q = s;
    const auto n = Digits(q, 3, 366);
    if (n && *n) {
      if (*n <= 52 && Take(q, {"週間ごと","しゅうかんごと","週間毎","しゅうかんおき","週間おき"})) {
        cadence = int(*n) * 7;
        cadence_label = *n == 1 ? "毎週" : *n == 2 ? "隔週" : to_string(*n)+"週間ごと";
      } else if (Take(q, {"営業日ごと","えいぎょうびごと","営業日毎"})) {
        cadence = int(*n); business_cadence = true;
        cadence_label = to_string(*n)+"営業日ごと";
      } else if (Take(q, {"日ごと","にちごと","日毎"})) {
        cadence = int(*n); cadence_label = to_string(*n)+"日ごと";
      }
      if (cadence) s = q;
    }
  }
  const auto dates = Occurrences(*md, today);
  if (dates.empty()) return;
  const int current = int(today.year());
  if (cadence) {
    const auto count = Digits(s, 1, 8);
    if (!count || *count < 2 || !Take(s, {"回","かい"})) return;
    std::optional<unsigned> clock;
    if (!s.empty()) {
      if (!prefs.times || !Take(s, {"各","かく","、各","、かく"})) return;
      clock = WallTime(s);
      if (!clock) return;
    }
    std::optional<rekey_tools::BusinessCalendar> calendar;
    if (business_cadence) {
      if (prefs.holidays.size() > 8192) return;
      string holidays(prefs.holidays);
      std::replace(holidays.begin(), holidays.end(), ',', '\n');
      calendar = rekey_tools::ParseBusinessCalendar(holidays, {});
      if (!calendar->error.empty()) return;
    }
    for (const auto start : dates) {
      // Always include the written start. For business cadence, a holiday
      // or weekend anchor is an inconsistent input, not an implicit shift.
      if (calendar && (weekday(start).iso_encoding() > 5 ||
                       calendar->holidays.contains(start))) continue;
      std::vector<sys_days> schedule{start};
      bool valid = true;
      for (unsigned i = 1; i < *count; ++i) {
        auto date = schedule.back() + days(cadence);
        if (calendar) {
          const auto r = rekey_tools::BusinessDayOffsetWithCalendar(schedule.back(), cadence, *calendar);
          const auto resolved = rekey_tools::BusinessDate(r.iso);
          if (!r.error.empty() || !resolved) { valid = false; break; }
          date = *resolved;
        }
        if (int(year_month_day(date).year()) > 9999) { valid = false; break; }
        schedule.push_back(date);
      }
      if (!valid) continue;
      const int y = int(year_month_day(start).year());
      const int ey = int(year_month_day(schedule.back()).year());
      const bool with_year = md->y || ey != y;
      string value;
      for (const auto date : schedule) {
        if (!value.empty()) value += "、";
        if (with_year) value += to_string(int(year_month_day(date).year())) + "年";
        value += ShortDate(date);
      }
      if (clock) value += " 各" + TimeText(*clock);
      const string label = (ey == y ? YearLabel(y,current) : to_string(y)+"年→"+to_string(ey)+"年") +
          "・" + cadence_label + to_string(*count) + "回" +
          (calendar ? (calendar->holidays.empty() ? "・土日のみ除外" : "・土日と指定休日除外") : "");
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

// Gregorian dates in the modern eras. The first supported Meiji date
// is 1873-01-01: earlier civil dates were not on the Gregorian calendar.
// Unlike a year-only era conversion, compare the actual transition day.
struct ModernEra {
  string_view word, reading;
  int first_year;
  year_month_day begin, end;
};
constexpr ModernEra kModernEras[] = {
    {"明治", "めいじ", 1868, year(1873)/1/1, year(1912)/7/29},
    {"大正", "たいしょう", 1912, year(1912)/7/30, year(1926)/12/24},
    {"昭和", "しょうわ", 1926, year(1926)/12/25, year(1989)/1/7},
    {"平成", "へいせい", 1989, year(1989)/1/8, year(2019)/4/30},
    {"令和", "れいわ", 2019, year(2019)/5/1, year(9999)/12/31}};
const ModernEra* EraFor(year_month_day date) {
  if (!date.ok()) return nullptr;
  for (const auto& era : kModernEras)
    if (date >= era.begin && date <= era.end) return &era;
  return nullptr;
}
string EraText(const ModernEra& era, year_month_day date) {
  const int era_year = int(date.year()) - era.first_year + 1;
  return string(era.word) + (era_year == 1 ? "元" : to_string(era_year)) +
         "年" + ShortDate(sys_days(date));
}
string IsoDate(sys_days date) {
  string value = rekey_tools::BusinessIso(date);
  std::replace(value.begin(), value.end(), '/', '-');
  return value;
}
void EraDateExpression(string_view s, Result& out) {
  for (const auto& era : kModernEras) {
    if (!Take(s, {era.word, era.reading})) continue;
    unsigned era_year = 1;
    if (!Take(s, {"元", "がん"})) {
      const auto n = Digits(s, 4, 9999);
      if (!n || !*n) return;
      era_year = *n;
    }
    if (!Take(s, {"年", "ねん"})) return;
    const auto md = ReadDate(s);
    if (!md || md->y || era_year > unsigned(9999 - era.first_year + 1)) return;
    // The day is explicit, regardless of whether the optional 日 was typed.
    const int ad = era.first_year + int(era_year) - 1;
    const auto d = year(ad) / md->m / md->d;
    if (EraFor(d) != &era) return;
    const bool ad_only = Take(s, {"を西暦に", "をせいれきに", "を西暦", "をせいれき", "西暦", "せいれき"});
    if (!s.empty()) return;
    const auto day = sys_days(d);
    const string label = EraText(era, d);
    out.Add(to_string(ad) + "年" + ShortDate(day), label);
    out.Add(IsoDate(day), label + "・ISO日付");
    if (!ad_only) out.Add(label, to_string(ad) + "年");
    return;
  }
  const auto md = ReadDate(s);
  if (!md || !md->y ||
      !Take(s, {"を和暦に", "をわれきに", "を和暦", "をわれき", "和暦", "われき"}) ||
      !s.empty()) return;
  const auto date = year(md->y) / md->m / md->d;
  const auto era = EraFor(date);
  if (!era) return;
  out.Add(EraText(*era,date), to_string(md->y) + "年" + ShortDate(sys_days(date)));
}

// Fiscal years are named for their start year. Calendar quarters use
// January regardless of the fiscal-start setting. Never guess which one
// is meant by an unqualified quarter or an unfinished expression.
void ReportingPeriod(string_view s, year_month_day today,
                     const Settings& prefs, Result& out) {
  int y = int(today.year());
  bool fiscal = true;
  bool relative = false;
  struct Prefix { string_view kana, word; int delta; bool fiscal; };
  constexpr Prefix prefixes[] = {
      {"こんねんど", "今年度", 0, true},
      {"らいねんど", "来年度", 1, true},
      {"ぜんねんど", "前年度", -1, true},
      {"きょねんど", "昨年度", -1, true},
      {"ことし", "今年", 0, false},
      {"らいねん", "来年", 1, false},
      {"きょねん", "去年", -1, false}};
  for (const auto& prefix : prefixes) {
    if (!Take(s, {prefix.kana, prefix.word})) continue;
    fiscal = prefix.fiscal;
    if (fiscal && (prefs.fiscal_month < 1 || prefs.fiscal_month > 12)) return;
    if (fiscal && unsigned(today.month()) < prefs.fiscal_month) --y;
    y += prefix.delta;
    relative = true;
    break;
  }
  if (!relative) {
    const auto n = Digits(s, 4, 9999);
    if (!n || *n < 1000) return;
    y = int(*n);
    fiscal = Take(s, {"年度", "ねんど"});
    if (!fiscal && !Take(s, {"年", "ねん"})) return;
  }
  if (fiscal && (prefs.fiscal_month < 1 || prefs.fiscal_month > 12)) return;
  unsigned offset = 0, length = 12;
  bool whole = false;
  string label = to_string(y) + (fiscal ? "年度" : "年");
  if (Take(s, {"第", "だい"})) {
    const auto quarter = Digits(s, 1, 4);
    if (!quarter || !*quarter || !Take(s, {"四半期", "しはんき"})) return;
    offset = (*quarter - 1) * 3;
    length = 3;
    label += "第" + to_string(*quarter) + "四半期";
  } else if (Take(s, {"上期", "かみき", "上半期", "じょうはんき"})) {
    length = 6;
    label += fiscal ? "上期" : "上半期";
  } else if (Take(s, {"下期", "しもき", "下半期", "かはんき"})) {
    offset = length = 6;
    label += fiscal ? "下期" : "下半期";
  } else {
    // A bare year or fiscal year retains the normal IME behavior.
    if (!fiscal || !Take(s, {"期間", "きかん"})) return;
    whole = true;
  }
  enum Mode { Range, Begin, End };
  Mode mode = Range;
  if (Take(s, {"開始日", "かいしび", "初日", "しょにち"})) mode = Begin;
  else if (Take(s, {"終了日", "しゅうりょうび", "末日", "まつじつ"})) mode = End;
  else if (!whole) Take(s, {"期間", "きかん"});
  if (!s.empty() || y < 1000 || y > 9999) return;
  const auto first_month = year(y) / (fiscal ? prefs.fiscal_month : 1) + months(offset);
  const auto last_month = first_month + months(length - 1);
  if (int(first_month.year()) < 1000 || int(last_month.year()) > 9999) return;
  const auto begin = sys_days(first_month / 1);
  const auto end = sys_days(last_month / last);
  const auto full = [](sys_days d) {
    return to_string(int(year_month_day(d).year())) + "年" + ShortDate(d);
  };
  label += fiscal ? "・" + to_string(prefs.fiscal_month) + "月始まり" : "・暦年";
  if (mode == Begin) out.Add(full(begin), label + "・開始日");
  else if (mode == End) out.Add(full(end), label + "・終了日");
  else {
    out.Add(full(begin) + "～" + full(end), label);
    out.Add(IsoDate(begin) + "～" + IsoDate(end), label + "・ISO日付");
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

// Relative week/day expressions are anchored to this request's local
// date. Weekdays use the same Monday start as Calendar(). Only an
// explicit second week may cross a week boundary; never infer rollover.
struct RelativeAnchor {
  sys_days day;
  std::optional<sys_days> monday;
  string label;
};
std::optional<unsigned> ReadBareWeekday(string_view& s) {
  for(size_t i=0;i<kDays.size();++i){
    if(!Take(s,{kReadings[i],kDays[i]}))continue;
    Take(s,{"ようび","曜日","よう","曜"});
    return static_cast<unsigned>(i);
  }
  return {};
}
std::optional<RelativeAnchor> ReadRelativeAnchor(string_view& s,sys_days today,
                                                  const std::optional<sys_days>& inherited={}) {
  struct WeekPrefix{string_view kana,word;int delta;};
  constexpr WeekPrefix weeks[]={{"さらいしゅう","再来週",2},{"らいしゅう","来週",1},
      {"こんしゅう","今週",0},{"せんしゅう","先週",-1}};
  auto tail=s;
  for(const auto& week:weeks){
    if(!Take(tail,{week.kana,week.word}))continue;
    Take(tail,{"の"});
    const auto weekday_index=ReadBareWeekday(tail);
    if(!weekday_index)return {};
    const auto monday=today-days((weekday(today).c_encoding()+6)%7)+days(week.delta*7);
    s=tail;
    return RelativeAnchor{monday+days((*weekday_index+6)%7),monday,string(week.word)};
  }
  struct DayPrefix{string_view kana,word;int delta;};
  constexpr DayPrefix dates[]={{"おととい","一昨日",-2},{"あさって","明後日",2},
      {"きのう","昨日",-1},{"あした","明日",1},{"あす","明日",1},{"きょう","今日",0}};
  for(const auto& day:dates){
    if(!Take(tail,{day.kana,day.word}))continue;
    s=tail;return RelativeAnchor{today+days(day.delta),{},string(day.word)};
  }
  if(inherited){
    const auto w=ReadBareWeekday(tail);
    if(w){s=tail;return RelativeAnchor{*inherited+days((*w+6)%7),inherited,"同じ週"};}
  }
  return {};
}

// Monthly operational deadlines from an explicit starting month and rule.
// A fixed day must exist in every month; last/first business day uses only
// the user's configured exclusions, never guessed public holidays.
void MonthlyDeadlineSchedule(string_view s,year_month_day today,const Settings& prefs,Result& out){
  int explicit_year=0;
  if(s.find_first_not_of(kDigits)==4){
    const auto y=Digits(s,4,9999);
    if(!y||*y<1000||!Take(s,{"年","ねん"}))return;
    explicit_year=int(*y);
  }
  const auto m=Digits(s,2,12);
  if(!m||!*m||!Take(s,{"月","がつ"})||!Take(s,{"から"})||
     !Take(s,{"毎月","まいつき","まいげつ"}))return;
  enum Mode{Fixed,Last,FirstBusiness,LastBusiness};
  Mode mode=Fixed;
  unsigned day=0;
  string rule;
  if(Take(s,{"最終営業日","さいしゅうえいぎょうび","末営業日","まつえいぎょうび"})){
    mode=LastBusiness;rule="最終営業日";
  }else if(Take(s,{"第1営業日","だい1えいぎょうび","初営業日","はつえいぎょうび"})){
    mode=FirstBusiness;rule="第1営業日";
  }else if(Take(s,{"末日","まつじつ","末","まつ"})){
    mode=Last;rule="末";
  }else{
    const auto d=Digits(s,2,31);
    if(!d||!*d||!Take(s,{"日","にち"}))return;
    day=*d;rule=to_string(day)+"日";
  }
  const auto count=Digits(s,2,12);
  if(!count||*count<2||!Take(s,{"回","かい"}))return;
  std::optional<unsigned> clock;
  if(!s.empty()){
    if(!prefs.times||!Take(s,{"各","かく","、各","、かく"}))return;
    clock=WallTime(s);
    if(!clock)return;
  }
  std::optional<rekey_tools::BusinessCalendar> calendar;
  if(mode==FirstBusiness||mode==LastBusiness){
    if(prefs.holidays.size()>8192)return;
    string holidays(prefs.holidays);
    std::replace(holidays.begin(),holidays.end(),',','\n');
    calendar=rekey_tools::ParseBusinessCalendar(holidays,{});
    if(!calendar->error.empty())return;
  }
  const auto pick=[&](year_month ym)->std::optional<sys_days>{
    const int y=int(ym.year());
    if(y<1||y>9999)return {};
    if(mode==Fixed){
      const year_month_day date=ym/day;
      if(!date.ok())return {};
      return sys_days(date);
    }
    const sys_days last=ym/std::chrono::last;
    if(mode==Last)return last;
    const sys_days first=ym/1;
    auto d=mode==FirstBusiness?first:last;
    const days step(mode==FirstBusiness?1:-1);
    while(d>=first&&d<=last){
      if(weekday(d).iso_encoding()<=5&&!calendar->holidays.contains(d))return d;
      d+=step;
    }
    return {};
  };
  for(const auto anchor:Occurrences(MonthDay{explicit_year,*m,1,false},today)){
    const year_month_day md(anchor);const auto ym=md.year()/md.month();
    const int y=int(md.year());
    string value;bool valid=true;
    for(unsigned i=0;i<*count;++i){
      const auto d=pick(ym+months(i));
      if(!d){valid=false;break;}
      if(!value.empty())value+="、";
      value+=to_string(int(year_month_day(*d).year()))+"年"+ShortDate(*d);
    }
    if(!valid)continue;
    if(clock)value+=" 各"+TimeText(*clock);
    out.Add(std::move(value),YearLabel(y,int(today.year()))+"・毎月"+rule+to_string(*count)+"回"+
       (calendar?(calendar->holidays.empty()?"・土日のみ除外":"・土日と指定休日除外"):""));
  }
}

// Explicit month + ordinal weekday, independent of calendar locale. A
// recurring date list requires both a monthly cadence and bounded count.
// If the requested fifth weekday does not exist, decline the whole list.
void MonthlyWeekdaySchedule(string_view s,year_month_day today,bool times,Result& out) {
  int explicit_year=0;
  if(s.find_first_not_of(kDigits)==4){
    const auto y=Digits(s,4,9999);
    if(!y||*y<1000||!Take(s,{"年","ねん"}))return;
    explicit_year=int(*y);
  }
  const auto m=Digits(s,2,12);
  if(!m||!*m||!Take(s,{"月","がつ"}))return;
  Take(s,{"の"});
  unsigned ordinal=0;
  if(Take(s,{"第","だい"})){
    const auto n=Digits(s,1,5);
    if(!n||!*n)return;
    ordinal=*n;
  }else if(!Take(s,{"最終","さいしゅう"}))return;
  const auto w=ReadBareWeekday(s);
  if(!w)return;
  if(Take(s,{"の"})&&s.empty())return;
  Take(s,{" ","　"});
  unsigned count=1;
  bool repeated=false;
  std::optional<unsigned> begin,end;
  if(!s.empty()){
    if(Take(s,{"から"})){
      if(!Take(s,{"毎月","まいつき","まいげつ"}))return;
      const auto n=Digits(s,2,12);
      if(!n||*n<2||!Take(s,{"回","かい"})||!s.empty())return;
      count=*n;repeated=true;
    }else{
      if(!times)return;
      for(const auto sep:{string_view("から"),string_view("~"),string_view("〜")}){
        const auto at=s.find(sep);
        if(at==s.npos)continue;
        if(begin||end)return;
        begin=WallTime(s.substr(0,at));
        auto right=s.substr(at+sep.size());
        if(right.ends_with("まで"))right.remove_suffix(string_view("まで").size());
        end=WallTime(right);
        if(!begin||!end||*end<=*begin)return;
      }
      if(!end)begin=WallTime(s);
      if(!begin)return;
    }
  }
  const auto pick=[&](year_month month)->std::optional<sys_days>{
    const int y=int(month.year());
    if(y<1||y>9999)return {};
    if(ordinal){
      const auto first=sys_days(month/1);
      const unsigned offset=(*w+7-weekday(first).c_encoding())%7+7*(ordinal-1);
      const auto date=first+days(offset);
      if(year_month_day(date).month()!=month.month())return {};
      return date;
    }
    const auto last=sys_days(month/std::chrono::last);
    return last-days((weekday(last).c_encoding()+7-*w)%7);
  };
  const auto clock=begin?" "+TimeText(*begin)+(end?"～"+TimeText(*end):""):"";
  const string rule=(ordinal?"第"+to_string(ordinal):"最終")+string(kDays[*w])+"曜日";
  for(const auto anchor:Occurrences(MonthDay{explicit_year,*m,1,false},today)){
    const auto ym=year_month_day(anchor).year()/year_month_day(anchor).month();
    const int y=int(ym.year());
    string value;bool valid=true;
    for(unsigned i=0;i<count;++i){
      const auto date=pick(ym+months(i));
      if(!date){valid=false;break;}
      if(!value.empty())value+="、";
      if(explicit_year||repeated)value+=to_string(int(year_month_day(*date).year()))+"年";
      value+=ShortDate(*date)+clock;
    }
    if(!valid)continue;
    const string label=YearLabel(y,int(today.year()))+"・"+rule+
      (repeated?"・毎月"+to_string(count)+"回":"")+
      (end?"・所要"+Duration(*end-*begin):"");
    out.Add(std::move(value),label);
  }
}

void RelativeSchedule(string_view s,year_month_day today,bool times,Result& out) {
  const sys_days base(today);
  const auto first=ReadRelativeAnchor(s,base);
  if(!first)return;
  const auto year_of=[](sys_days day){return int(year_month_day(day).year());};
  const auto valid=[&](sys_days day){return year_of(day)>=1&&year_of(day)<=9999;};
  if(!valid(first->day))return;
  if(s.empty()){
    // Keep the established year label for an explicit single weekday.
    out.Add(ShortDate(first->day),to_string(year_of(first->day))+"年"+(first->monday?"":"・"+first->label));
    return;
  }
  Take(s,{" ","　","の"});
  const auto date_text=[&](sys_days day,bool full){
    return (full?to_string(year_of(day))+"年":"")+ShortDate(day);
  };
  auto tail=s;
  if(Take(tail,{"から","~","〜"})){
    const auto end=ReadRelativeAnchor(tail,base,first->monday);
    if(!end)return;
    Take(tail,{"まで"});
    if(!tail.empty()||!valid(end->day)||end->day<first->day)return;
    const bool cross=year_of(first->day)!=year_of(end->day);
    const string label=cross?to_string(year_of(first->day))+"年→"+to_string(year_of(end->day))+"年":to_string(year_of(first->day))+"年・"+first->label;
    out.Add(date_text(first->day,cross)+"～"+date_text(end->day,cross),
        label+"・"+to_string((end->day-first->day).count()+1)+"日間");
    return;
  }
  if(Take(tail,{"と","、"})){
    std::vector<sys_days> dates{first->day};
    auto inherited=first->monday;
    for(;;){
      const auto next=ReadRelativeAnchor(tail,base,inherited);
      if(!next||!valid(next->day)||next->day<=dates.back()||dates.size()>=8)return;
      dates.push_back(next->day);inherited=next->monday;
      if(tail.empty())break;
      if(!Take(tail,{"と","、"}))return;
    }
    const bool cross=year_of(dates.front())!=year_of(dates.back());
    string value;
    for(auto date:dates){if(!value.empty())value+="、";value+=date_text(date,cross);}
    const string label=cross?to_string(year_of(dates.front()))+"年→"+to_string(year_of(dates.back()))+"年":to_string(year_of(dates.front()))+"年・"+first->label;
    out.Add(value,label+"・"+to_string(dates.size())+"日");
    return;
  }
  if(!times||s.empty())return;
  std::optional<unsigned> begin,end;
  for(string_view sep:{"から","~","〜"}){
    const auto i=s.find(sep);
    if(i==s.npos)continue;
    if(begin||end)return;
    begin=WallTime(s.substr(0,i));
    auto right=s.substr(i+sep.size());
    if(right.ends_with("まで"))right.remove_suffix(string_view("まで").size());
    end=WallTime(right);
    if(!begin||!end||*end<=*begin)return;
  }
  if(!end)begin=WallTime(s);
  if(!begin)return;
  const string label=to_string(year_of(first->day))+"年・"+first->label+(end?"・所要"+Duration(*end-*begin):"");
  const string clock=TimeText(*begin)+(end?"～"+TimeText(*end):"");
  out.Add(date_text(first->day,false)+" "+clock,label);
  out.Add(date_text(first->day,true)+" "+clock,label);
}

// Explicit log clock conversion from the input itself; this does not
// consult the computer timezone, DST, or any network source. Reuse the
// existing bounded integer nanosecond parser for ISO and Unix values.
struct ZoneTarget {
  string_view suffix;
  bool jst;
};
constexpr std::array<ZoneTarget,8> kZoneTargets={{
  {"→JST",true},{"->JST",true},{"を日本時間",true},{"をにほんじかん",true},
  {"→UTC",false},{"->UTC",false},{"をUTC",false},{"をせかいじ",false}
}};
string ISOField(string value) {
  if(value.size()>10)value[10]='T';
  return value;
}
void AddZoneLog(int64_t instant,bool jst,Result& out) {
  const auto fields=rekey_tools::FormatTimestamp(instant);
  const string iso=ISOField(jst?fields.jst:fields.utc);
  const auto label=jst?"指定時差→JST（UTC+09:00）":"指定時差→UTC（UTC+00:00）";
  out.Add(iso,label);
  // Human-readable alternative preserves the numerical second/fraction.
  const string value=iso.substr(0,10)+" "+iso.substr(11,iso.size()-11-(jst?6:1))+
      (jst?" JST":" UTC");
  out.Add(value,label);
}

bool ZonedTimeExpression(string_view s,Result& out) {
  // Distinct suffixes explicitly identify Unix seconds vs milliseconds.
  // A bare integer is never interpreted as an epoch.
  for(const auto& spec:std::array<std::pair<string_view,bool>,4>{{
      {"えぽっくびょう",false},{"UNIX秒",false},
      {"えぽっくみりびょう",true},{"UNIXミリ秒",true}}}){
    if(!s.ends_with(spec.first))continue;
    const string_view number=s.substr(0,s.size()-spec.first.size());
    if(number.empty()||(number.starts_with('0')&&number.size()>1)||
       number.find_first_not_of(kDigits)!=number.npos)return true;
    const auto instant=rekey_tools::TimestampNanos(string(spec.second?"unixms:":"unix:")+string(number));
    if(!instant)return true;
    const auto f=rekey_tools::FormatTimestamp(*instant);
    const string unit=spec.second?"UNIXミリ秒":"UNIX秒";
    out.Add(ISOField(f.jst),unit+"→JST（UTC+09:00）");
    out.Add(ISOField(f.utc),unit+"→UTC（UTC+00:00）");
    return true;
  }
  // Both source and target are fully specified. Lower-case ISO separators
  // are accepted only here, not as raw input reconstruction.
  for(const auto& target:kZoneTargets){
    if(!s.ends_with(target.suffix))continue;
    // The literal ISO shape must be present before claiming this suffix.
    if(s.size()<20||s[4]!='-'||s[7]!='-')continue;
    string stamp(s.substr(0,s.size()-target.suffix.size()));
    if(stamp.size()>19&&stamp[4]=='-'&&stamp[7]=='-'){
      if(stamp[10]=='t')stamp[10]='T';
      if(stamp.back()=='z')stamp.back()='Z';
      const auto instant=rekey_tools::TimestampNanos("ts:"+stamp);
      if(instant)AddZoneLog(*instant,target.jst,out);
    }
    return true;
  }
  // A fully kana-readable work input avoids requiring Latin characters or
  // punctuation in Roman input mode. No implied year or clock zone.
  bool to_jst=false;bool found=false;
  for(const auto& spec:std::array<std::pair<string_view,bool>,4>{{
      {"をせかいじからにほんじかん",true},{"をUTCからJST",true},
      {"をにほんじかんからせかいじ",false},{"をJSTからUTC",false}}}){
    if(!s.ends_with(spec.first))continue;
    s.remove_suffix(spec.first.size());to_jst=spec.second;found=true;break;
  }
  if(!found)return false;
  const auto original=s;
  const auto md=ReadDate(s);
  if(!md||md->y<1900||md->y>2100||s.empty())return true;
  const auto date_text=original.substr(0,original.size()-s.size());
  const bool marked=date_text.ends_with("日")||date_text.ends_with("にち");
  const bool separated=Take(s,{" ","　"})||(marked&&Take(s,{"の"}));
  if(!marked&&!separated)return true;
  // Preserve written minute precision. Seconds are not invented when
  // only an hour/minute was supplied. A fully explicit seconds component
  // uses the minute-marked Japanese form or a strict H:MM:SS.
  std::optional<unsigned> sec;
  string_view clock=s;
  if(clock.ends_with("秒")||clock.ends_with("びょう")){
    const auto suffix=clock.ends_with("秒")?string_view("秒"):string_view("びょう");
    clock.remove_suffix(suffix.size());
    const auto last=clock.find_last_not_of(kDigits);
    if(last==clock.npos||last+1==clock.size())return true;
    auto digits=clock.substr(last+1);
    sec=Digits(digits,2,59);
    clock=clock.substr(0,last+1);
    if(!sec||!digits.empty()||!(clock.ends_with("分")||clock.ends_with("ふん")||clock.ends_with("ぷん")))return true;
  }else if(std::count(clock.begin(),clock.end(),':')==2){
    const auto last=clock.rfind(':');
    auto digits=clock.substr(last+1);
    if(digits.size()!=2)return true;
    sec=Digits(digits,2,59);
    if(!sec||!digits.empty())return true;
    clock=clock.substr(0,last);
  }
  const auto minute=WallTime(clock);
  const year_month_day date=year(md->y)/md->m/md->d;
  if(!minute||!date.ok())return true;
  const string stamp="ts:"+to_string(md->y)+"-"+Two(md->m)+"-"+Two(md->d)+"T"+
      Two(*minute/60)+":"+Two(*minute%60)+":"+Two(sec.value_or(0))+(to_jst?"Z":"+09:00");
  const auto instant=rekey_tools::TimestampNanos(stamp);
  if(!instant)return true;
  const auto f=rekey_tools::FormatTimestamp(*instant);
  const auto value=to_jst?f.jst:f.utc;
  const auto target=sys_time<nanoseconds>{nanoseconds(*instant)}+(to_jst?hours(9):hours(0));
  const sys_days day=floor<days>(target);
  const string label=to_jst?"UTC→JST（UTC+09:00）":"JST→UTC（UTC+00:00）";
  const auto length=sec?8:5;
  const string human=to_string(int(year_month_day(day).year()))+"年"+ShortDate(day)+" "+
      value.substr(11,length)+(to_jst?" JST":" UTC");
  out.Add(human,label);
  if(sec)out.Add(ISOField(value),label);
  return true;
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
// Direct conversion of explicitly named inclusive interval counts. No
// calendar guessing or public-holiday lookup. Invalid configured holidays
// block business counts, but do not change the independent calendar counts.
void DateRangeCount(string_view s,year_month_day today,const Settings& prefs,Result& out) {
  enum Kind{Business,WeekdayOnly,Calendar,Weekend};
  struct Suffix{string_view text;Kind kind;};
  constexpr Suffix suffixes[]={
    {"までの営業日数",Business},{"までのえいぎょうびすう",Business},
    {"までの営業日",Business},{"までのえいぎょうび",Business},
    {"までの平日数",WeekdayOnly},{"までのへいじつすう",WeekdayOnly},
    {"までの暦日数",Calendar},{"までのれきじつすう",Calendar},
    {"までの日数",Calendar},{"までのにっすう",Calendar},
    {"までの土日数",Weekend},{"までのどにちすう",Weekend}};
  std::optional<Kind> kind;
  for(const auto& suffix:suffixes){
    if(!s.ends_with(suffix.text))continue;
    s.remove_suffix(suffix.text.size());kind=suffix.kind;break;
  }
  if(!kind)return;
  std::vector<sys_days> starts;
  auto tail=s;
  const auto md=ReadDate(tail);
  bool anchored=false;
  if(md)starts=Occurrences(*md,today);
  else{
    tail=s;
    const auto relative=ReadRelativeAnchor(tail,sys_days(today));
    if(!relative)return;
    starts.push_back(relative->day);anchored=true;
  }
  if(starts.empty()||!Take(tail,{"から","~","〜"}))return;
  const bool next_year=Take(tail,{"翌年","よくねん"});
  const auto last=ReadDate(tail);
  if(!last||!tail.empty()||(next_year&&last->y)||
      (!anchored&&md&&!md->y&&last->y))return;
  std::optional<rekey_tools::BusinessCalendar> calendar;
  if(*kind==Business){
    if(prefs.holidays.size()>8192)return;
    string holidays(prefs.holidays);
    std::replace(holidays.begin(),holidays.end(),',','\n');
    calendar=rekey_tools::ParseBusinessCalendar(holidays,{});
    if(!calendar->error.empty())return;
  }
  for(const auto start:starts){
    const auto start_date=year_month_day(start);
    const int y=int(start_date.year());
    const bool rollover=next_year||(!last->y&&unsigned(start_date.month())==12&&last->m==1);
    const int end_year=last->y?last->y:y+int(rollover);
    if(y<1||y>9999||end_year<1||end_year>9999)continue;
    const year_month_day end_date=year(end_year)/last->m/last->d;
    if(!end_date.ok())continue;
    const sys_days finish(end_date);
    const auto elapsed=(finish-start).count();
    if(elapsed<0||elapsed>3660)continue;
    int count=0,holiday_weekdays=0;
    for(auto day=start;day<=finish;day+=days(1)){
      const bool work=weekday(day).iso_encoding()<=5;
      const bool excluded=calendar&&calendar->holidays.contains(day);
      if(work&&excluded)++holiday_weekdays;
      if(*kind==Calendar||(*kind==Weekend&&!work)||
         (*kind==WeekdayOnly&&work)||(*kind==Business&&work&&!excluded))++count;
    }
    const string interval=to_string(y)+"年"+ShortDate(start)+"～"+
        (end_year==y?"":to_string(end_year)+"年")+ShortDate(finish);
    string label=interval+"・両端含む";
    if(*kind==Business)label+="・土日・指定休日"+to_string(holiday_weekdays)+"日除外";
    else if(*kind==WeekdayOnly)label+="・平日・土日のみ除外";
    else if(*kind==Weekend)label+="・土日のみ";
    const string unit=*kind==Business?"営業日":"日";
    out.Add(to_string(count)+unit,label);
  }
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

// Candidate dates for maintenance/meeting coordination. Each date is
// explicit; only an abbreviated day inherits its preceding month. A shared
// clock/range requires 各/いずれも. Nothing is booked or automatically submitted.
void DateCandidateList(string_view s, year_month_day today, bool times, Result& out) {
  std::optional<unsigned> begin, end;
  for (auto marker : {string_view("各"), string_view("かく"), string_view("いずれも")}) {
    const auto pos=s.find(marker);
    if(pos==s.npos)continue;
    if(!times || begin)return;
    auto clock=s.substr(pos+marker.size());
    s=s.substr(0,pos);
    const auto range=clock.find("から");
    if(range!=clock.npos){
      begin=WallTime(clock.substr(0,range));
      auto tail=clock.substr(range+string_view("から").size());
      if(tail.ends_with("まで"))tail.remove_suffix(string_view("まで").size());
      end=WallTime(tail);
      if(!begin||!end||*end<=*begin)return;
    } else {
      begin=WallTime(clock);
      if(!begin)return;
    }
    break;
  }
  struct Entry { MonthDay date; bool next_year; };
  std::vector<Entry> entries;
  bool expanded=begin.has_value();
  while(!s.empty()){
    if(entries.size()==6)return;
    size_t pos=s.npos,length=0;
    for(auto sep:{string_view("、"),string_view("と"),string_view("・")}){
      const auto i=s.find(sep);
      if(i<pos){pos=i;length=sep.size();}
    }
    auto part=s.substr(0,pos);
    if(part.empty())return;
    const bool next_year=Take(part,{"翌年","よくねん"});
    if(next_year&&entries.empty())return;
    auto tail=part;
    auto date=ReadDate(tail);
    if(date){
      if(!tail.empty()||(next_year&&date->y)||
         (!entries.empty()&&!entries.front().date.y&&date->y))return;
      if(!entries.empty())expanded=true;
    } else {
      if(entries.empty()||next_year)return;
      tail=part;
      auto day=Digits(tail,2,31);
      if(!day||!*day)return;
      Take(tail,{"日","にち"});
      if(!tail.empty())return;
      date=MonthDay{0,entries.back().date.m,*day,false};
    }
    entries.push_back({*date,next_year});
    if(pos==s.npos)break;
    if(s.substr(pos,length)=="・")expanded=true;
    s.remove_prefix(pos+length);
    if(s.empty())return;
  }
  // The pre-existing same-month list keeps its established behavior.
  if(entries.size()<2||!expanded)return;
  for(const auto start:Occurrences(entries.front().date,today)){
    auto previous=start;
    std::vector<sys_days> dates{start};
    bool valid=true;
    for(size_t i=1;i<entries.size();++i){
      const auto& e=entries[i];
      const year_month_day prior(previous);
      const int y=int(prior.year());
      const int next=e.date.y?e.date.y:y+int(e.next_year||
          (unsigned(prior.month())==12&&e.date.m==1));
      const year_month_day day=year(next)/e.date.m/e.date.d;
      if(next<1||next>9999||!day.ok()||sys_days(day)<=previous||
          (sys_days(day)-start).count()>3660){valid=false;break;}
      previous=sys_days(day);
      dates.push_back(previous);
    }
    if(!valid)continue;
    const int y=int(year_month_day(start).year());
    const int last_year=int(year_month_day(dates.back()).year());
    const bool show_year=entries.front().date.y||y!=last_year;
    string value;
    for(auto day:dates){
      if(!value.empty())value+="、";
      if(show_year)value+=to_string(int(year_month_day(day).year()))+"年";
      value+=ShortDate(day);
    }
    if(begin)value+=" 各"+TimeText(*begin)+(end?"～"+TimeText(*end):"");
    string label=(y==last_year?YearLabel(y,int(today.year())):
        to_string(y)+"年→"+to_string(last_year)+"年")+"・"+to_string(dates.size())+"候補";
    if(end)label+="・各"+Duration(*end-*begin);
    out.Add(std::move(value),std::move(label));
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


// Multiple explicit same-day wall-clock intervals. Reject overnight and
// overlaps unless the user explicitly requests a union with duplicates removed.
void MultiIntervalTime(string_view s, Result& out) {
  enum Mode { Sum, Gap, Union };
  std::optional<Mode> mode;
  for (auto suffix : {string_view("の重複除外"), string_view("のじゅうふくじょがい")})
    if (s.ends_with(suffix)) {s.remove_suffix(suffix.size()); mode=Union; break;}
  if (!mode) for (auto suffix : {string_view("の空き時間"), string_view("のあきじかん")})
    if (s.ends_with(suffix)) {s.remove_suffix(suffix.size()); mode=Gap; break;}
  if (!mode) for (auto suffix : {string_view("の合計"), string_view("のごうけい"),
                                string_view("の実働"), string_view("のじつどう")})
    if (s.ends_with(suffix)) {s.remove_suffix(suffix.size()); mode=Sum; break;}
  if (!mode) return;
  std::vector<std::pair<unsigned,unsigned>> ranges;
  while (true) {
    size_t split=s.npos; string_view separator;
    for (auto candidate : {string_view("と"),string_view("、"),string_view(",")}) {
      const size_t pos=s.find(candidate);
      if(pos<split){split=pos;separator=candidate;}
    }
    string_view part=s.substr(0,split);
    size_t index=part.npos; string_view connector;
    for (auto candidate : {string_view("から"),string_view("~"),string_view("〜")}) {
      const size_t pos=part.find(candidate);
      if(pos<index){index=pos;connector=candidate;}
    }
    if (index==part.npos || ranges.size()>=8) return;
    const auto start=WallTime(part.substr(0,index));
    auto end_text=part.substr(index+connector.size());
    for(auto suffix:{string_view("まで"),string_view("迄")})
      if(end_text.ends_with(suffix)){end_text.remove_suffix(suffix.size());break;}
    const auto end=WallTime(end_text);
    if(!start||!end||*end<=*start)return;
    ranges.emplace_back(*start,*end);
    if(split==s.npos)break;
    s.remove_prefix(split+separator.size());
  }
  if(ranges.size()<2)return;
  std::sort(ranges.begin(),ranges.end());
  unsigned begin=ranges[0].first,end=ranges[0].second,actual=end-begin;
  for(size_t i=1;i<ranges.size();++i){
    const auto [a,b]=ranges[i];
    if(a<end){
      if(*mode!=Union)return;
      if(b>end)actual+=b-end;
    }else actual+=b-a;
    end=std::max(end,b);
  }
  const unsigned gap=end-begin-actual,answer=*mode==Gap?gap:actual;
  const string note=*mode==Gap?"区間内の空き時間":*mode==Union?"重複を除いた実働":"同日・区間の実働合計";
  out.Add(Duration(answer),note);
  out.Add(to_string(answer)+"分",note);
  out.Add(TimeText(begin)+"～"+TimeText(end)+"（実働"+Duration(actual)+"、空き"+Duration(gap)+"）",
          to_string(ranges.size())+"区間・同日");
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

// Convert a complete integer-counter progress target using exact rational
// math. Never round a minimum required quantity down or guess a missing unit.
std::optional<unsigned> TargetPercent(string_view& s) {
  const auto whole = Digits(s,3,100);
  if (!whole) return {};
  unsigned hundredths = *whole * 100;
  if (Take(s, {"."})) {
    const auto count = std::min(s.size(),s.find_first_not_of(kDigits));
    const auto fraction = Digits(s,2,99);
    if (!fraction || !count || count > 2) return {};
    hundredths += *fraction * (count == 1 ? 10 : 1);
  }
  if (hundredths > 10000 || !Take(s, {"%","ぱーせんと","パーセント"})) return {};
  return hundredths;
}
void ProgressTarget(string_view s, Result& out) {
  if (s.size()>1 && s.front()=='0' && kDigits.find(s[1])!=s.npos) return;
  const auto total=Digits(s,9,999999999);
  if (!total || !*total) return;
  const string unit=Counter(s);
  if (unit.empty()) return;
  if (Take(s, {"から","→"})) {
    const auto after=Digits(s,9,999999999);
    if (!after || Counter(s)!=unit || !s.empty()) return;
    const uint64_t delta=*after>*total?uint64_t(*after)-*total:uint64_t(*total)-*after;
    const string direction=*after>*total?"増加":*after<*total?"減少":"変化なし";
    out.Add(to_string(*total)+unit+"→"+to_string(*after)+unit,
            delta?to_string(delta)+unit+" "+direction:"変化なし");
    if(delta) out.Add(to_string(delta)+unit+direction+"（"+Percentage(delta,*total)+"）","変更前を基準");
    return;
  }
  unsigned done=0;
  bool has_done=false;
  if (Take(s, {"中","ちゅう"})) {
    const auto value=Digits(s,9,999999999);
    if (!value || *value>*total || Counter(s)!=unit) return;
    done=*value;has_done=true;
    if (!Take(s, {"で","から"})) return;
  } else if (!Take(s, {"の"})) return;
  const auto ratio=TargetPercent(s);
  if (!ratio) return;
  if (has_done) {
    if (!Take(s, {"まで","達成まで","たっせいまで","以上","いじょう"}) || !s.empty()) return;
  } else if (!Take(s, {"以上","いじょう"}) || !s.empty()) return;
  // Minimum integral count meeting an explicitly entered ratio.
  const uint64_t minimum=(uint64_t(*total)* *ratio+9999)/10000;
  const string target=to_string(minimum)+unit;
  string pct=to_string(*ratio/100);
  if(*ratio%100){
    auto frac=Two(*ratio%100);
    if(frac.back()=='0')frac.pop_back();
    pct+="."+frac;
  }
  pct+="%";
  if(has_done) {
    const uint64_t remaining=minimum>done?minimum-done:0;
    out.Add(remaining?"あと"+to_string(remaining)+unit:"目標達成済み",pct+"以上・最低"+target);
    out.Add(target+"以上（"+pct+"目標）","全"+to_string(*total)+unit);
    out.Add(to_string(done)+unit+"／"+to_string(*total)+unit+"（"+Percentage(done,*total)+"）","現在");
  }else{
    out.Add(target+"以上",pct+"以上の最低件数");
    out.Add(to_string(minimum)+unit+"／"+to_string(*total)+unit,"整数切り上げ");
  }
}

// Explicit workload allocation: integer quantities, no lost remainder,
// no guessed worker count/schedule. A batch limit is not an observed rate.
string AllocationGroup(string_view& s) {
  if(Take(s,{"営業日","えいぎょうび"}))return "営業日";
  if(Take(s,{"日","にち"}))return "日";
  if(Take(s,{"週","しゅう"}))return "週";
  if(Take(s,{"人","にん","名","めい"}))return "人";
  if(Take(s,{"班","はん"}))return "班";
  if(Take(s,{"拠点","きょてん"}))return "拠点";
  if(Take(s,{"回","かい"}))return "回";
  return {};
}
std::optional<unsigned> AllocationNumber(string_view& s,unsigned max) {
  if(s.size()>1&&s.front()=='0'&&kDigits.find(s[1])!=s.npos)return {};
  auto n=Digits(s,9,max);
  if(!n||!*n)return {};
  return n;
}

// Explicit person-time, with the user supplying day length rather than
// assuming an eight-hour day, work calendar, productivity or staffing.
string PersonTime(uint64_t minutes) {
  if(minutes%60==0)return to_string(minutes/60)+"人時";
  if(minutes%3==0)return rekey_tools::Format(double(minutes)/60.0)+"人時";
  return (minutes>=60?to_string(minutes/60)+"人時":"")+to_string(minutes%60)+"人・分";
}
void StaffHours(string_view s,Result& out){
  auto original=s;
  auto count=AllocationNumber(s,1000);
  if(count&&Take(s,{"人","にん","名","めい"})){
    const bool product=Take(s,{"×","*","かける"});
    if(product||Take(s,{"で"})){
      const auto days=AllocationNumber(s,366);
      if(!days||!Take(s,{"日間","にちかん","日","にち"}))return;
      if(product){if(!Take(s,{"×","*","かける"}))return;}
      else if(!Take(s,{"1日","1にち"}))return;
      bool command=false;
      for(auto suffix:{string_view("の工数"),string_view("のこうすう")}){
        if(s.ends_with(suffix)){s.remove_suffix(suffix.size());command=true;break;}
      }
      const auto length=ReadDuration(s);
      if(!command||!length||!*length||*length>1440)return;
      const uint64_t person_days=uint64_t(*count)* *days;
      const uint64_t minutes=person_days* *length;
      out.Add(PersonTime(minutes),to_string(*count)+"人×"+to_string(*days)+"日×"+Duration(*length)+"・計算上");
      out.Add(to_string(person_days)+"人日（1日"+Duration(*length)+"）","日あたりの入力時間を維持");
      return;
    }
  }
  s=original;
  size_t pos=s.npos;string_view unit;
  for(auto marker:{string_view("人時"),string_view("にんじ")}){
    const auto i=s.find(marker);if(i<pos){pos=i;unit=marker;}
  }
  if(pos==s.npos||pos==0)return;
  const auto quantity=s.substr(0,pos);
  if(quantity.size()>1&&quantity.front()=='0'&&kDigits.find(quantity[1])!=s.npos)return;
  const auto amount=ReadDuration(string(quantity)+"時間");
  if(!amount||!*amount)return;
  s.remove_prefix(pos+unit.size());
  if(!Take(s,{"を"}))return;
  const auto workers=AllocationNumber(s,1000);
  if(!workers||!Take(s,{"人","にん","名","めい"})||!Take(s,{"で"}))return;
  std::optional<unsigned> days;
  if(!s.empty()&&kDigits.find(s.front())!=s.npos){
    days=AllocationNumber(s,366);
    if(!days||!Take(s,{"日間","にちかん","日","にち"})||!Take(s,{"に"}))return;
  }
  if(!Take(s,{"配分","はいぶん","均等配分","きんとうはいぶん"})||!s.empty())return;
  const uint64_t groups=uint64_t(*workers)*days.value_or(1),total=*amount;
  const uint64_t whole=(total+groups-1)/groups;
  if(days&&whole>1440)return;
  out.Add("1人あたり"+string(days?"1日":"")+Duration(static_cast<unsigned>(whole)),
    string(total%groups?"1分単位で切り上げ・":"均等配分・")+to_string(*workers)+"人"+(days?"×"+to_string(*days)+"日":""));
  out.Add("総工数"+PersonTime(total),"入力された総工数・予定登録なし");
}


// Date-linked work planning. Calendar, quantity and throughput are explicit;
// the computed finish date is not a claim of actual completion.
void DatedWorkPlan(string_view s,year_month_day today,const Settings& prefs,Result& out){
  const auto first=ReadDate(s);
  if(!first||!Take(s,{"から"}))return;
  bool inverse=false,next_year=false;
  std::optional<MonthDay> last;
  auto tail=s;
  next_year=Take(tail,{"翌年","よくねん"});
  const auto end=ReadDate(tail);
  if(end&&Take(tail,{"までに"})){
    if(!first->y||(next_year&&end->y))return;
    s=tail;last=end;inverse=true;
  }
  const auto total=AllocationNumber(s,999999999);
  if(!total)return;
  const string unit=Counter(s);
  if(unit.empty()||!Take(s,{"を"}))return;
  bool business=false;
  unsigned daily=0;
  if(inverse){
    business=Take(s,{"営業日で均等配分","えいぎょうびできんとうはいぶん","営業日に均等配分","えいぎょうびにきんとうはいぶん"});
    if(!business&&!Take(s,{"暦日で均等配分","れきじつできんとうはいぶん","毎日に均等配分","まいにちにきんとうはいぶん"}))return;
    if(!s.empty())return;
  }else{
    business=Take(s,{"毎営業日","まいえいぎょうび"});
    if(!business&&!Take(s,{"毎日","まいにち"}))return;
    const auto cap=AllocationNumber(s,999999999);
    if(!cap||Counter(s)!=unit||!Take(s,{"ずつ","づつ"})||!s.empty())return;
    daily=*cap;
  }
  std::optional<rekey_tools::BusinessCalendar> cal;
  if(business){
    if(prefs.holidays.size()>8192)return;
    string holidays(prefs.holidays);
    std::replace(holidays.begin(),holidays.end(),',','\n');
    cal=rekey_tools::ParseBusinessCalendar(holidays,{});
    if(!cal->error.empty())return;
  }
  const string period=business?"営業日":"日";
  const auto working=[&](sys_days date){
    return !business||(weekday(date).iso_encoding()<=5&&!cal->holidays.contains(date));
  };
  const auto full=[](sys_days date){return to_string(int(year_month_day(date).year()))+"年"+ShortDate(date);};
  const sys_days upper=year(9999)/12/31;
  for(const auto start:Occurrences(*first,today)){
    if(inverse){
      const int y=int(year_month_day(start).year());
      const bool rollover=next_year||(!last->y&&first->m==12&&last->m==1);
      const int ey=last->y?last->y:y+int(rollover);
      if(ey<1||ey>9999)continue;
      const year_month_day ed=year(ey)/last->m/last->d;
      if(!ed.ok())continue;
      const sys_days finish(ed);
      const auto elapsed=(finish-start).count();
      if(elapsed<0||elapsed>3660)continue;
      unsigned n=0;
      for(auto day=start;day<=finish;day+=days(1))if(working(day))++n;
      if(!n)continue;
      const unsigned low=*total/n,high=*total%n;
      const string label=full(start)+"～"+full(finish)+"・"+to_string(n)+period+"・両端含む";
      out.Add("最低"+to_string(low+int(high>0))+unit+"/"+period,label);
      string allocation;
      if(high)allocation=to_string(low+1)+unit+"×"+to_string(high)+period+"、";
      allocation+=to_string(low)+unit+"×"+to_string(n-high)+period;
      out.Add(allocation,"合計"+to_string(*total)+unit+"・計算上の均等配分");
      continue;
    }
    if(!working(start))continue;
    const unsigned needed=(*total-1)/daily+1;
    if(needed>3660)continue;
    sys_days finish=start;
    if(cal){
      const auto r=rekey_tools::BusinessDayOffsetWithCalendar(start,int(needed)-1,*cal);
      const auto date=rekey_tools::BusinessDate(r.iso);
      if(!r.error.empty()||!date)continue;
      finish=*date;
    }else finish+=days(needed-1);
    if(finish>upper)continue;
    const unsigned final_count=*total-(needed-1)*daily;
    out.Add(full(finish),"計算上の完了日・"+full(start)+"から"+to_string(needed)+period+"・最終"+to_string(final_count)+unit+
      (business?(cal->holidays.empty()?"・土日のみ除外":"・土日と指定休日除外"):""));
    if(first->y&&needed<=8){
      string list;
      const bool cross=int(year_month_day(start).year())!=int(year_month_day(finish).year());
      unsigned index=0;
      for(auto day=start;day<=finish;day+=days(1)){
        if(!working(day))continue;
        if(!list.empty())list+="、";
        list+=(cross?full(day):ShortDate(day))+to_string(++index==needed?final_count:daily)+unit;
      }
      out.Add(list,"合計"+to_string(*total)+unit+"・計算上の日別配分");
    }
  }
}

void Allocation(string_view s,Result& out) {
  const auto total=AllocationNumber(s,999999999);
  if(!total)return;
  const string unit=Counter(s);
  if(unit.empty()||!Take(s,{"を"}))return;
  const auto n=AllocationNumber(s,999999999);
  if(!n)return;
  auto batch=s;
  if(Counter(batch)==unit&&Take(batch,{"ずつ","づつ"})){
    if(!Take(batch,{"に分割","にぶんかつ","分割","ぶんかつ"})||!batch.empty())return;
    const uint64_t full=*total / *n, remainder=*total % *n, count=full+int(remainder>0);
    string detail;
    if(full)detail=to_string(*n)+unit+"×"+to_string(full)+"回";
    if(remainder)detail+=(detail.empty()?"":"、")+to_string(remainder)+unit+"×1回";
    out.Add(to_string(count)+"回（"+detail+"）","合計"+to_string(*total)+unit+"・1回最大"+to_string(*n)+unit);
    out.Add(to_string(count)+"回",detail);
    return;
  }
  const string group=AllocationGroup(s);
  if(group.empty())return;
  if(Take(s,{"に均等配分","にきんとうはいぶん","に均等分割","にきんとうぶんかつ","で均等配分","できんとうはいぶん"})&&s.empty()){
    const uint64_t low=*total / *n,high_count=*total % *n,low_count=*n-high_count;
    string value;
    if(high_count)value=to_string(low+1)+unit+"×"+to_string(high_count)+group;
    value+=(value.empty()?"":"、")+to_string(low)+unit+"×"+to_string(low_count)+group;
    out.Add(value,"全"+to_string(*total)+unit+"・"+to_string(*n)+group+"へ整数配分");
    out.Add(high_count?to_string(low)+unit+"～"+to_string(low+1)+unit+"/"+group:
        to_string(low)+unit+"/"+group,"1"+group+"あたり・端数を残さない");
    return;
  }
  // Count of groups plus an explicit per-group maximum. Report the
  // capacity gap, not an estimate of actually completed work.
  if(!Take(s,{"で各","でかく","で"}))return;
  const auto limit=AllocationNumber(s,999999999);
  if(!limit||Counter(s)!=unit||!Take(s,{"ずつ","づつ"})||!s.empty())return;
  const uint64_t capacity=uint64_t(*n)* *limit;
  const string cap=Commas(capacity)+unit;
  const string detail=capacity<*total?Commas(*total-capacity)+unit+"不足":
     capacity>*total?Commas(capacity-*total)+unit+"余裕":"過不足なし";
  out.Add("最大"+cap+"（"+detail+"）",to_string(*n)+group+"×"+to_string(*limit)+unit+"・計算上");
  if(capacity<*total){
    const uint64_t minimum=(uint64_t(*total)+*limit-1)/ *limit;
    out.Add("最低"+to_string(minimum)+group,"1"+group+"最大"+to_string(*limit)+unit);
  }
}
// Explicit combined progress: denominators weight the result. A
// percentage-point difference is NOT a relative percent change.
struct WorkRatio {uint64_t done,total;string unit;};
std::optional<WorkRatio> ReadWorkRatio(string_view& input){
  auto s=input;
  const auto a=AllocationNumber(s,999999999);
  if(!a){
    // Zero completed is valid, but leading zeros are not identifiers to
    // reinterpret. A zero total remains invalid below.
    s=input;if(!Take(s,{"0"})||(!s.empty()&&kDigits.find(s.front())!=s.npos))return {};
  }
  const uint64_t first=a?*a:0;
  if(Take(s,{"/"})){
    const auto total=AllocationNumber(s,999999999);
    if(!total||first>*total)return {};
    const string unit=Counter(s);if(unit.empty())return {};
    input=s;return WorkRatio{first,*total,unit};
  }
  const string unit=Counter(s);
  if(unit.empty()||!first||!Take(s,{"中","ちゅう"}))return {};
  if(s.size()>1&&s.front()=='0'&&kDigits.find(s[1])!=s.npos)return {};
  auto b=Digits(s,9,999999999);
  if(!b||*b>first||Counter(s)!=unit)return {};
  input=s;return WorkRatio{*b,first,unit};
}
string RatioText(const WorkRatio& r){
 return to_string(r.done)+r.unit+"／"+to_string(r.total)+r.unit+"（"+Percentage(r.done,r.total)+"）";
}
// 0<=n<=d<=10^18: each digit multiply is <10^19, hence exact
// in uint64 even on MSVC (no __int128 or floating-point rounding).
uint64_t RatioTenths(uint64_t n,uint64_t d){
 uint64_t q=n/d,r=n%d;
 for(int i=0;i<3;++i){r*=10;q=q*10+r/d;r%=d;}
 return q+uint64_t(r>=d-r);
}
string PointDelta(const WorkRatio& a,const WorkRatio& b){
 const uint64_t left=a.done*b.total,right=b.done*a.total,den=a.total*b.total;
 if(left==right)return "差なし";
 const uint64_t diff=left>right?left-right:right-left;
 const uint64_t q=RatioTenths(diff,den);
 const string sign=right>left?"+":"-";
 return sign+(q?to_string(q/10)+(q%10?"."+to_string(q%10):"")+"ポイント":"0.1ポイント未満");
}
void CombinedProgress(string_view s,Result& out){
 enum Mode{Aggregate,Compare};
 std::optional<Mode> mode;
 for(auto suffix:{string_view("の合計"),string_view("のごうけい"),string_view("を合計"),string_view("をごうけい")}){
  if(s.ends_with(suffix)){s.remove_suffix(suffix.size());mode=Aggregate;break;}
 }
 if(!mode)for(auto suffix:{string_view("の比較"),string_view("のひかく"),string_view("の差"),string_view("のさ")}){
  if(s.ends_with(suffix)){s.remove_suffix(suffix.size());mode=Compare;break;}
 }
 if(!mode)return;
 std::vector<WorkRatio> rows;
 for(;;){
  const auto r=ReadWorkRatio(s);
  if(!r||rows.size()>=8||(!rows.empty()&&r->unit!=rows.front().unit))return;
  rows.push_back(*r);
  if(s.empty())break;
  if(!Take(s,{"と","、","→","から"}))return;
 }
 if(rows.size()<2)return;
 if(*mode==Compare){
  if(rows.size()!=2)return;
  out.Add(PointDelta(rows[0],rows[1]),"後者－前者・割合の差");
  out.Add(RatioText(rows[0])+"→"+RatioText(rows[1]),"入力値をそのまま比較");
  return;
 }
 WorkRatio sum{0,0,rows.front().unit};
 for(const auto& r:rows){sum.done+=r.done;sum.total+=r.total;}
 out.Add(RatioText(sum),"全"+to_string(rows.size())+"区分・分母を合算");
 out.Add("残り"+to_string(sum.total-sum.done)+sum.unit,"合計"+to_string(sum.total)+sum.unit);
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

// Explicit data-size and elapsed-time / link-rate phrases. The result is
// arithmetic on the supplied values, never an observed network measurement.
std::optional<double> TransferRate(string_view s) {
  struct Unit {string_view suffix;double factor;};
  constexpr Unit units[]={{"Gbps",1e9/8},{"Mbps",1e6/8},{"kbps",1e3/8},
      {"Gb/s",1e9/8},{"Mb/s",1e6/8},{"kb/s",1e3/8},{"bps",1.0/8}};
  for (const auto& unit : units) {
    if (!s.ends_with(unit.suffix)) continue;
    const auto value = rekey_tools::Number(s.substr(0,s.size()-unit.suffix.size()));
    if (!value || *value <= 0 || *value > 1e12) return {};
    const double rate = *value * unit.factor;
    return rate >= 0.125 && rate <= 1e18 ? std::optional<double>(rate) : std::nullopt;
  }
  if (s.ends_with("B/s")) {
    s.remove_suffix(2);
    const auto bytes = rekey_tools::BackupBytes(s);
    if (bytes && *bytes > 0) return bytes;
  }
  return {};
}

std::optional<uint64_t> TransferSeconds(string_view s) {
  constexpr uint64_t kMaxSeconds = 9999ull*86400;
  if (const auto clock = rekey_tools::BackupDuration(s);clock && *clock <= kMaxSeconds) return clock;
  if (const auto minute = ReadDuration(s);minute && *minute && uint64_t(*minute)*60<=kMaxSeconds)
    return uint64_t(*minute)*60;
  // 日/にち is a duration only after an explicit byte quantity and を.
  for (auto marker : {string_view("日"),string_view("にち")}) {
    const auto pos=s.find(marker);
    if (pos==s.npos) continue;
    const auto count=rekey_tools::Number(s.substr(0,pos));
    if (!count || *count<=0 || *count>9999) return {};
    const double exact=*count*86400;
    const auto whole=static_cast<uint64_t>(std::llround(exact));
    if (!whole || std::abs(exact-double(whole))>1e-6) return {};
    const auto rest=s.substr(pos+marker.size());
    if (rest.empty()) return whole;
    if (std::floor(*count)!=*count) return {};
    const auto minutes=ReadDuration(rest);
    if (!minutes || !*minutes || *minutes>=1440 || whole+uint64_t(*minutes)*60>kMaxSeconds) return {};
    return whole+uint64_t(*minutes)*60;
  }
  for(auto suffix:{string_view("秒"),string_view("びょう")}) {
    if(!s.ends_with(suffix))continue;
    const auto n=UnsignedDecimal(s.substr(0,s.size()-suffix.size()),999999999);
    if(n&&*n&&*n<=kMaxSeconds)return *n;
  }
  return {};
}

string TransferDuration(uint64_t seconds) {
  string value;
  constexpr std::pair<uint64_t,string_view> parts[]={{86400,"日"},{3600,"時間"},{60,"分"},{1,"秒"}};
  for (auto [unit,label] : parts) {
    if (seconds>=unit) {value+=to_string(seconds/unit)+string(label);seconds%=unit;}
  }
  return value.empty()?"1秒未満":value;
}

// Fixed interval retention arithmetic: at the instant the newest
// snapshot is created, N generations span N-1 intervals. A count alone
// never establishes actual oldest backup, successful snapshots or policy.
void RetentionWindow(string_view s, bool dates, Result& out) {
  constexpr uint64_t kMax=9999ull*86400;
  constexpr unsigned kMaxGenerations=999999;
  auto duration=[](uint64_t n){return n?TransferDuration(n):string("0秒");};
  auto interval=[](string_view text)->std::optional<uint64_t>{
    // A bare clock is a time of day, not a recurrence. Require a unit.
    if (text.find(':')!=text.npos||text.find('=')!=text.npos||
        (text.size()>1&&text[0]=='0'&&kDigits.find(text[1])!=text.npos))return {};
    if (!text.ends_with("分")&&!text.ends_with("ふん")&&!text.ends_with("ぷん")&&
        !text.ends_with("時間")&&!text.ends_with("じかん")&&
        !text.ends_with("日")&&!text.ends_with("にち")&&!text.ends_with("秒")&&
        !text.ends_with("びょう")&&!text.ends_with("半")&&!text.ends_with("はん"))return {};
    return TransferSeconds(text);
  };
  auto cut_suffix=[](string_view& text,std::initializer_list<string_view> suffixes){
    for(auto suffix:suffixes)if(text.ends_with(suffix)){
      text.remove_suffix(suffix.size());return true;
    }
    return false;
  };
  // An explicitly dated newest snapshot yields a theoretical oldest
  // timestamp, without interpreting any local clock or actual storage log.
  std::optional<sys_seconds> anchor;
  for(auto marker:{string_view("を最新として"),string_view("をさいしんとして")}){
    const auto pos=s.find(marker);
    if(pos==s.npos)continue;
    if(!dates)return;
    const auto endpoint=ReadRangeEndpoint(s.substr(0,pos));
    if(!endpoint||!endpoint->date.y||!endpoint->clock)return;
    const auto md=endpoint->date;
    const year_month_day d=year(md.y)/md.m/md.d;
    if(!d.ok())return;
    anchor=sys_days(d)+minutes(*endpoint->clock);
    s.remove_prefix(pos+marker.size());break;
  }
  // Explicit target span, rounded upward. The two endpoints are both
  // snapshots, so ceil(target/interval)+1 is the required generation count.
  const auto target_sep=s.find("を");
  if(target_sep!=s.npos){
    if(anchor)return;
    auto target_text=s.substr(0,target_sep),rhs=s.substr(target_sep+string_view("を").size());
    if(!cut_suffix(rhs,{"間隔で保持","かんかくでほじ"}))return;
    for (auto unit:{string_view("日間"),string_view("にちかん"),string_view("分間"),
                    string_view("ふんかん"),string_view("ぷんかん"),string_view("秒間"),string_view("びょうかん")}){
      if(target_text.ends_with(unit)){
        const auto extra=unit.ends_with("間")?string_view("間"):string_view("かん");
        target_text.remove_suffix(extra.size());break;
      }
    }
    const auto target=interval(target_text),period=interval(rhs);
    if(!target||!period||!*target||!*period||*target>kMax||*period>kMax)return;
    const uint64_t needed=(*target+*period-1)/ *period+1;
    if(needed>kMaxGenerations||(needed-1)>kMax/ *period)return;
    out.Add("最低"+to_string(needed)+"世代","指定間隔で両端のスナップショットを保持する計算");
    out.Add("最古まで"+duration((needed-1)* *period),"定間隔・最新取得直後の計算値");
    return;
  }
  if(!cut_suffix(s,{"世代保持","せだいほじ","世代保管","せだいほかん"}))return;
  for(auto separator:{string_view("ごとに"),string_view("毎に"),string_view("間隔で"),string_view("かんかくで")}){
    const auto pos=s.find(separator);
    if(pos==s.npos)continue;
    const auto period=interval(s.substr(0,pos));auto count=s.substr(pos+separator.size());
    if(!period||!*period||*period>kMax||(count.size()>1&&count[0]=='0'))return;
    const auto generations=Digits(count,6,kMaxGenerations);
    if(!generations||!*generations||!count.empty()||(*generations-1)>kMax/ *period)return;
    const uint64_t span=uint64_t(*generations-1)* *period;
    if(anchor){
      const auto oldest=*anchor-seconds(span);
      const auto day=floor<days>(oldest);
      const year_month_day d(day);
      if(!d.ok()||int(d.year())<1000||int(d.year())>9999)return;
      const auto seconds_in_day=duration_cast<seconds>(oldest-day).count();
      const auto remainder=seconds_in_day%60;
      const string clock=TimeText(unsigned(seconds_in_day/60))+
          (remainder?":"+Two(unsigned(remainder)):string());
      out.Add(to_string(int(d.year()))+"年"+ShortDate(day)+" "+clock,
              "計算上の最古・最新時刻と等間隔、実績ではない");
    }
    out.Add("最古まで"+duration(span),"最新取得直後・等間隔・"+to_string(*generations)+"世代");
    out.Add(to_string(*generations)+"世代（"+duration(*period)+"間隔）","世代数×間隔ではなく、（世代数−1）×間隔");
    return;
  }
}

// Complete counter + elapsed time / per-item time phrases. These are
// estimates from the given workload, not monitored progress or appointments.
void TaskEstimate(string_view s,Result& out) {
  if(s.size()>1&&s.front()=='0'&&kDigits.find(s[1])!=s.npos)return;
  const auto total=Digits(s,6,999999);
  if(!total||!*total)return;
  const string unit=Counter(s);
  if(unit.empty())return;
  const bool progress=Take(s,{"中","ちゅう"});
  unsigned done=*total;
  if(progress){
    const auto n=Digits(s,6,999999);
    if(!n||!*n||*n>*total||Counter(s)!=unit)return;
    done=*n;
  }
  if(!Take(s,{"を"}))return;
  bool complete=false;
  for(auto suffix:{string_view("で完了"),string_view("でかんりょう"),string_view("で")}){
    if(s.ends_with(suffix)){s.remove_suffix(suffix.size());complete=true;break;}
  }
  if(!complete)return;
  bool per_item=false;
  if(!progress){
    auto tail=s;
    const auto n=Digits(tail,1,1);
    if(n&&*n==1&&Counter(tail)==unit){s=tail;per_item=true;}
  }
  const auto seconds=TransferSeconds(s);
  if(!seconds||!*seconds)return;
  constexpr uint64_t kMax=9999ull*86400;
  const auto estimate=[](uint64_t n){return n==0?string("0秒"):"約"+TransferDuration(n);};
  if(per_item){
    const uint64_t all=uint64_t(*total)* *seconds;
    if(all>kMax)return;
    out.Add(estimate(all),to_string(*total)+unit+"・1"+unit+"あたり"+TransferDuration(*seconds)+"・連続作業の目安");
    out.Add("合計"+TransferDuration(all),"単純合計・準備時間等を含まない");
    return;
  }
  const double hourly=double(done)*3600.0/double(*seconds);
  const string rate="平均約"+rekey_tools::BackupFormat(hourly)+unit+"/時間";
  if(progress){
    const unsigned left=*total-done;
    const uint64_t numerator=uint64_t(left)* *seconds;
    const uint64_t remaining=(numerator+done-1)/done;
    if(remaining>kMax)return;
    const string prefix=to_string(*total)+unit+"中"+to_string(done)+unit+"（"+Percentage(done,*total)+"）";
    const string rest="残り"+to_string(left)+unit;
    out.Add(prefix,rest+(left?"・残り時間"+estimate(remaining):"・完了"));
    out.Add(left?rest+"・"+estimate(remaining):rest,"同じペースが続くと仮定した目安");
    out.Add(rate,"入力済み実績から算出");
    return;
  }
  out.Add(rate,"入力済み実績から算出");
  const uint64_t per=(*seconds+done-1)/done;
  out.Add("1"+unit+"あたり"+(*seconds<done?string("1秒未満"):estimate(per)),"単純平均・並行作業を考慮しない");
}

bool TransferExpression(string_view s,Result& out) {
  const auto pos=s.find("を");
  if(pos==s.npos)return false;
  const auto size=s.substr(0,pos);
  auto tail=s.substr(pos+string_view("を").size());
  // Require the full, explicit measurement expression. A bare number or
  // arbitrary report sentence must never become a transfer estimate.
  bool complete=false;
  for(auto suffix:{string_view("で転送"),string_view("でてんそう"),string_view("でコピー"),string_view("でこぴー"),string_view("で")}) {
    if(tail.ends_with(suffix)){tail.remove_suffix(suffix.size());complete=true;break;}
  }
  if(!complete)return false;
  const auto bytes=rekey_tools::BackupBytes(size);
  if(!bytes||!*bytes)return false;
  if (auto rate=TransferRate(tail)) {
    const double seconds=*bytes/ *rate;
    if(!std::isfinite(seconds)||seconds>9999.0*86400)return true;
    const string duration=seconds<1 ? "1秒未満" : TransferDuration(static_cast<uint64_t>(std::ceil(seconds-1e-9)));
    out.Add((seconds<1 ? "" : "約")+duration,"転送時間・理論値（転送ロス除外）");
    return true;
  }
  if(auto seconds=TransferSeconds(tail)) {
    const double rate=*bytes/double(*seconds);
    const double bits=rate*8;
    out.Add("平均約"+rekey_tools::BackupSizeText(rate,false)+"/s","入力容量÷経過時間");
    const string value=bits>=1e9?rekey_tools::BackupFormat(bits/1e9)+"Gbps":bits>=1e6?rekey_tools::BackupFormat(bits/1e6)+"Mbps":bits>=1e3?rekey_tools::BackupFormat(bits/1e3)+"kbps":rekey_tools::BackupFormat(bits)+"bps";
    out.Add("平均約"+value,"ビット換算・入力値から算出");
    return true;
  }
  return false;
}

// Explicit capacity limit and usage, optionally a threshold and a measured
// daily increase. Estimates from the supplied numbers, not disk queries.
bool CapacityHeadroom(string_view s,Result& out) {
  auto pos=s.find("中");size_t separator=string_view("中").size();
  if(pos==s.npos){pos=s.find("ちゅう");separator=string_view("ちゅう").size();}
  if(pos==s.npos)return false;
  const auto total_text=s.substr(0,pos);
  const auto total=rekey_tools::BackupBytes(total_text);
  if(!total||!*total)return false;
  s.remove_prefix(pos+separator);
  pos=s.find("使用");separator=string_view("使用").size();
  if(pos==s.npos){pos=s.find("しよう");separator=string_view("しよう").size();}
  if(pos==s.npos)return false;
  const auto used=rekey_tools::BackupBytes(s.substr(0,pos));
  if(!used||*used>*total)return false;
  s.remove_prefix(pos+separator);
  std::optional<double> growth;
  unsigned threshold=10000;
  bool explicit_threshold=false;
  if(!s.empty()){
    if(!Take(s,{"で","、"}))return true;
    auto tail=s;
    if(Take(tail,{"1日","1にち","毎日","まいにち"})){
      auto growth_end=tail.find("増加");size_t marker=string_view("増加").size();
      if(growth_end==tail.npos){growth_end=tail.find("ぞうか");marker=string_view("ぞうか").size();}
      if(growth_end==tail.npos)return true;
      growth=rekey_tools::BackupBytes(tail.substr(0,growth_end));
      if(!growth||!*growth)return true;
      s=tail.substr(growth_end+marker);
      if(!s.empty()&&(!Take(s,{"、","で"})||s.empty()))return true;
    }
    if(!s.empty()){
      const auto ratio=TargetPercent(s);
      if(!ratio||!Take(s,{"まで","到達まで","とうたつまで"})||!s.empty())return true;
      threshold=*ratio;explicit_threshold=true;
    }else if(!growth)return true;
  }
  const double free=*total-*used;
  const double target=*total*(double(threshold)/10000.0);
  const double room=std::max(0.0,target-*used);
  const bool binary=total_text.ends_with("iB");
  const auto size=[&](double n){return rekey_tools::BackupSizeText(n,binary);};
  const double used_percent=*used/ *total*100.0;
  const string pct=(*used>0&&used_percent<.01)?"0.01%未満":
      (free>0&&used_percent>99.99)?"99.99%超":rekey_tools::BackupFormat(std::round(used_percent*100)/100)+"%";
  const string threshold_text=rekey_tools::BackupFormat(double(threshold)/100)+"%";
  const string current=size(*used)+"／"+size(*total)+"（"+pct+"）";
  const string cap=explicit_threshold?threshold_text+"まで":"容量上限まで";
  const string reached=(explicit_threshold?threshold_text:"容量上限")+"到達済み";
  const string headroom=room>0?cap+"あと"+size(room):reached;
  if(growth){
    const double seconds=room/ *growth*86400;
    if(room==0)out.Add(reached,"入力容量から算出");
    else if(std::isfinite(seconds)&&seconds<=9999.0*86400){
      const string estimated=seconds<1?"1秒未満":"約"+TransferDuration(static_cast<uint64_t>(std::ceil(seconds-1e-7)));
      out.Add(estimated,"1日"+size(*growth)+"増加が続くと仮定・"+cap);
    }
    out.Add(headroom,"しきい値"+size(target)+"・現在"+pct);
    out.Add(current,"空き"+size(free)+"・入力値から算出");
    return true;
  }
  if(explicit_threshold){
    out.Add(headroom,"しきい値"+size(target)+"・現在"+pct);
    out.Add(current,"空き"+size(free)+"・入力値から算出");
  }else{
    out.Add(current,"空き"+size(free)+"・入力値から算出");
    out.Add("空き"+size(free),"容量上限まで・入力値から算出");
  }
  return true;
}

// User-entered IPv4 address arithmetic only. Exact canonical octets
// prevent ambiguous zero-padded identifiers. No DNS/traffic or firewall I/O.
std::optional<uint32_t> CanonicalIPv4(string_view s) {
  const auto address=rekey_tools::ParseIPv4(s);
  return address&&rekey_tools::IPv4Text(*address)==s?address:std::nullopt;
}
struct IPv4Block {
  uint64_t first,last;
  unsigned prefix;
};
std::optional<IPv4Block> ReadIPv4Block(string_view s) {
  const auto slash=s.find('/');
  if(slash==s.npos)return {};
  const auto ip=CanonicalIPv4(s.substr(0,slash));
  const auto raw=s.substr(slash+1);
  const auto prefix=UnsignedDecimal(raw,32);
  if(!ip||!prefix||to_string(*prefix)!=raw)return {};
  const uint64_t length=uint64_t{1}<<(32-*prefix);
  const uint64_t first=uint64_t(*ip)/length*length;
  return IPv4Block{first,first+length-1,*prefix};
}
string BlockText(const IPv4Block& b) {
  return rekey_tools::IPv4Text(static_cast<uint32_t>(b.first))+"/"+to_string(b.prefix);
}
bool IPv4RangeExpression(string_view s,Result& out) {
  for(auto suffix:{string_view("をCIDR"),string_view("をcidr"),string_view("をしーあいでぃーあーる")}){
    if(!s.ends_with(suffix))continue;
    s.remove_suffix(suffix.size());
    size_t pos=s.npos,n=0;
    for(auto separator:{string_view("から"),string_view("~"),string_view("〜")}){
      const auto at=s.find(separator);
      if(at!=s.npos){if(pos!=s.npos)return true;pos=at;n=separator.size();}
    }
    if(pos==s.npos)return true;
    const auto lo=CanonicalIPv4(s.substr(0,pos)),hi=CanonicalIPv4(s.substr(pos+n));
    if(!lo||!hi||*hi<*lo)return true;
    uint64_t cursor=*lo;const uint64_t end=*hi;
    string list;unsigned blocks=0;
    while(cursor<=end){
      // Largest aligned power-of-two block fitting the remaining range.
      uint64_t length=uint64_t{1}<<32;unsigned prefix=0;
      while(cursor%length||length>end-cursor+1){length>>=1;++prefix;}
      if(!list.empty())list+=", ";
      list+=BlockText({cursor,cursor+length-1,prefix});++blocks;
      cursor+=length;
    }
    out.Add(list,to_string(blocks)+" CIDR・"+to_string(uint64_t(*hi)-*lo+1)+"アドレス・両端含む");
    return true;
  }
  for(auto suffix:{string_view("に含まれるか"),string_view("にふくまれるか"),
                   string_view("の範囲内か"),string_view("のはんいないか")}){
    if(!s.ends_with(suffix))continue;
    s.remove_suffix(suffix.size());
    const auto pos=s.find("が");if(pos==s.npos)return true;
    const auto ip=CanonicalIPv4(s.substr(0,pos));
    const auto block=ReadIPv4Block(s.substr(pos+string_view("が").size()));
    if(!ip||!block)return true;
    const bool inside=uint64_t(*ip)>=block->first&&uint64_t(*ip)<=block->last;
    string label=inside?"範囲内":"範囲外";
    if(inside&&block->prefix<31){
      if(*ip==block->first)label+="（ネットワークアドレス）";
      else if(*ip==block->last)label+="（ブロードキャスト）";
    }
    out.Add(label+"："+BlockText(*block),"IPv4・計算上の包含");
    return true;
  }
  for(auto suffix:{string_view("の重複"),string_view("のちょうふく"),string_view("のじゅうふく")}){
    if(!s.ends_with(suffix))continue;
    s.remove_suffix(suffix.size());
    const auto pos=s.find("と");if(pos==s.npos)return true;
    const auto a=ReadIPv4Block(s.substr(0,pos));
    const auto b=ReadIPv4Block(s.substr(pos+string_view("と").size()));
    if(!a||!b)return true;
    if(a->last<b->first||b->last<a->first)out.Add("重複なし","IPv4・CIDR範囲の比較");
    else {
      const auto intersection=a->prefix>=b->prefix?*a:*b;
      out.Add("重複あり："+BlockText(intersection),to_string(intersection.last-intersection.first+1)+"アドレス重複");
    }
    return true;
  }
  return false;
}

void Technical(string_view s, Result& out) {
  if (IPv4RangeExpression(s,out)) return;
  if (CapacityHeadroom(s,out)) return;
  if (TransferExpression(s,out)) return;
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
                    "きょう","あした","あす","あさって","きのう","おととい","ぜんねんど","きょねん","ことし","今年","去年","前年度","昨年度","明日","明後日","昨日","一昨日","ていれい","れいわ","へいせい","しょうわ","たいしょう","めいじ","令和","平成","昭和","大正","明治","ごぜん","ごご","午前","午後","今","来","再来","先","翌","年度"});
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
  if (settings.dates && settings.times && settings.technical && numeric && ZonedTimeExpression(s,result)) return result;
  if (settings.dates && now.today.ok()) {
    EraDateExpression(s,result);
    if(!result.items.empty())return result;
    ReportingPeriod(s,now.today,settings,result);
    if(!result.items.empty())return result;
    if(settings.counts)DateRangeCount(s,now.today,settings,result);
    if(!result.items.empty())return result;
    if (numeric) {
      if(settings.counts)DatedWorkPlan(s,now.today,settings,result);
      if(result.items.empty())MonthlyDeadlineSchedule(s,now.today,settings,result);
      if(result.items.empty())MonthlyWeekdaySchedule(s,now.today,settings.times,result);
      if(result.items.empty())AnchoredDateExpression(s, now.today, settings, result);
      if (result.items.empty()) DateCandidateList(s, now.today, settings.times, result);
      if (result.items.empty()) FullDateRange(s, now.today, settings.times, result);
      if (result.items.empty() && settings.times) DateClockExpression(s, now.today, result);
      if (result.items.empty()) DateExpression(s, now.today, result);
    }
    else {
      RelativeSchedule(s,now.today,settings.times,result);
      if(result.items.empty())FileDate(s,now,result);
    }
    if (result.items.empty()) RelativeDate(s, now.today, settings, previous_date, result);
  }
  if (result.items.empty() && settings.counts && settings.times && numeric) RetentionWindow(s,settings.dates,result);
  if (result.items.empty() && settings.counts && settings.times && numeric) TaskEstimate(s,result);
  if (result.items.empty() && settings.counts && settings.times && numeric) StaffHours(s,result);
  if (result.items.empty() && settings.counts && numeric) ProgressTarget(s,result);
  if (result.items.empty() && settings.counts && numeric) Allocation(s,result);
  if (result.items.empty() && settings.counts && numeric) CombinedProgress(s,result);
  if (result.items.empty() && settings.counts && numeric) Counts(s, result);
  if (result.items.empty() && settings.times) MultiIntervalTime(s, result);
  if (result.items.empty() && settings.times) TimeExpression(s, now, result);
  if (result.items.empty() && settings.technical && numeric) Technical(s, result);
  return result;
}
}  // namespace mozc::rekey_work
