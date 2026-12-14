// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_REWRITER_REKEY_TOOLS_H_
#define MOZC_REWRITER_REKEY_TOOLS_H_

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>

namespace mozc::rekey_tools {
struct Phrase {
  const char* key;
  const char* value;
  const char* category;
};
inline constexpr Phrase kTemplates[] = {
    {"ていけい", "お世話になっております。", "挨拶"},
    {"ていけい", "ご確認のほどよろしくお願いいたします。", "確認"},
    {"ていけい", "ありがとうございます。", "お礼"},
    {"ていけいおつかれ", "お疲れ様です。", "挨拶"},
    {"ていけいおせわ", "いつもお世話になっております。", "挨拶"},
    {"ていけいかくにん", "ご確認のほどよろしくお願いいたします。", "確認"},
    {"ていけいおれい", "ご対応いただきありがとうございます。", "お礼"},
    {"ていけいかんりょう", "対応が完了いたしました。", "対応完了"},
    {"ていけいしょうち", "承知いたしました。", "確認"},
    {"ていけいへんしん", "ご返信ありがとうございます。", "お礼"},
    {"ていけいいらい", "お手数ですが、ご対応をお願いいたします。", "依頼"},
    {"ていけいおわび", "ご不便をおかけし、申し訳ございません。", "お詫び"},
    {"ていけいしょうがい", "現在、障害の原因と影響範囲を調査しております。", "障害報告"},
    {"ていけいにってい", "ご都合のよい日時をいくつかお知らせいただけますか。", "日程調整"},
};

// Original compact picker catalog. Does not replace the full Mozc rewriters.
// Only literal whole readings can trigger an opt-in contextual candidate.
struct Symbol {
  const char* glyph;
  const char* group;
  const char* terms;
  const char* reading;
};
inline constexpr Symbol kSymbols[] = {
    {"😊", "表情", "えがお 笑顔 うれしい", "うれしい"},
    {"😄", "表情", "にこにこ 楽しい", "たのしい"},
    {"😂", "表情", "わらう 笑う 涙", "おもしろい"},
    {"😅", "表情", "あせ 汗 困る", ""},
    {"😭", "表情", "なく 泣く 悲しい", "かなしい"},
    {"😴", "表情", "ねる 寝る 眠い", "おやすみ"},
    {"😲", "表情", "びっくり 驚く", "びっくり"},
    {"🙏", "気持ち", "おねがい お願い 感謝 ありがとう", "ありがとう"},
    {"👍", "気持ち", "いいね 了解 りょうかい", "いいね"},
    {"👏", "気持ち", "はくしゅ 拍手 すごい", "すごい"},
    {"🙌", "気持ち", "ばんざい 万歳", "やった"},
    {"❤", "気持ち", "はーと ハート 愛", ""},
    {"🎉", "気持ち", "お祝い おいわい 誕生日", "おめでとう"},
    {"✨", "気持ち", "きらきら 星", ""},
    {"🌸", "自然", "さくら 桜 春", "さくら"},
    {"🌞", "自然", "はれ 晴れ 太陽", "おはよう"},
    {"🌙", "自然", "つき 月 夜", "こんばんは"},
    {"☔", "自然", "あめ 雨 傘", ""},
    {"🐈", "自然", "ねこ 猫", ""},
    {"🐕", "自然", "いぬ 犬", ""},
    {"⚾", "暮らし", "やきゅう 野球", "やきゅう"},
    {"⚽", "暮らし", "さっかー サッカー", "さっかー"},
    {"☕", "暮らし", "こーひー コーヒー 休憩", "おつかれさま"},
    {"🍙", "暮らし", "おにぎり ご飯", ""},
    {"📧", "暮らし", "めーる メール 連絡", ""},
    {"✅", "暮らし", "ちぇっく 確認 済み", ""},
    {"(^^)", "顔文字", "にこ 笑顔 えがお", ""},
    {"(≧▽≦)", "顔文字", "嬉しい うれしい", ""},
    {"(T_T)", "顔文字", "かなしい 涙 泣く", ""},
    {"m(_ _)m", "顔文字", "おじぎ お願い お詫び ごめん", "ごめんなさい"},
    {"(・ω・)ノ", "顔文字", "あいさつ 挨拶", "こんにちは"},
    {"(｀・ω・´)ゞ", "顔文字", "了解 りょうかい", "りょうかい"},
    {"(´・ω・｀)", "顔文字", "しょんぼり 悲しい", ""},
    {"( ˘ω˘ )", "顔文字", "おやすみ 眠い", ""},
};

inline const Symbol* ContextSymbol(std::string_view key) {
  if (key.empty() || key.size() > 36) return nullptr;
  for (const Symbol& symbol : kSymbols) {
    if (key == symbol.reading) return &symbol;
  }
  return nullptr;
}

inline std::chrono::year_month_day Today() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  if (localtime_s(&local, &now) != 0) return {};
#else
  if (localtime_r(&now, &local) == nullptr) return {};
#endif
  return std::chrono::year{local.tm_year + 1900} /
         (local.tm_mon + 1) / local.tm_mday;
}

inline std::string Normalize(std::string_view key) {
  // Only convert full-width ASCII. Never partially parse other characters.
  std::string s;
  s.reserve(key.size());
  for (size_t i = 0; i < key.size(); ++i) {
    if (i + 2 < key.size() && static_cast<unsigned char>(key[i]) == 0xef) {
      const auto b = static_cast<unsigned char>(key[i + 1]);
      const auto c = static_cast<unsigned char>(key[i + 2]);
      if ((b == 0xbc && c >= 0x81 && c <= 0xbf) ||
          (b == 0xbd && c >= 0x80 && c <= 0x9e)) {
        s += static_cast<char>(b == 0xbc ? c - 0x60 : c - 0x20);
        i += 2;
        continue;
      }
    }
    s += key[i];
  }
  return s;
}

inline std::optional<double> Number(std::string_view s) {
  if (s.empty() || s.size() > 15 ||
      s.find_first_not_of("0123456789.-") != s.npos) return std::nullopt;
  double value = 0.0;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), value,
                                 std::chars_format::fixed);
  if (r.ec != std::errc() || r.ptr != s.data() + s.size() ||
      !std::isfinite(value)) return std::nullopt;
  return value;
}

inline std::string Format(double value) {
  char out[48];
  const auto r = std::to_chars(out, out + sizeof(out), value,
                               std::chars_format::general, 12);
  return r.ec == std::errc() ? std::string(out, r.ptr) : std::string();
}

inline std::string Compute(std::string_view expr) {
  if (expr.ends_with('%')) {
    expr.remove_suffix(1);
    const size_t op = expr.find_first_of("*+-", 1);
    const auto lhs = Number(expr.substr(0, op));
    if (!lhs) return {};
    if (op == expr.npos) return Format(*lhs / 100);
    const auto pct = Number(expr.substr(op + 1));
    if (!pct || *pct < 0) return {};
    const double ratio = *pct / 100;
    return Format(*lhs * (expr[op] == '+' ? 1 + ratio :
                          expr[op] == '-' ? 1 - ratio : ratio));
  }
  struct Unit {
    std::string_view source;
    std::string_view target;
    double factor;
    double offset = 0;
  };
  constexpr Unit units[] = {
      {"km", "m", 1000}, {"cm", "m", 0.01}, {"mm", "cm", 0.1},
      {"kg", "g", 1000}, {"mg", "g", 0.001}, {"ml", "L", 0.001},
      {"in", "cm", 2.54}, {"ft", "m", 0.3048}, {"mi", "km", 1.609344},
      {"lb", "kg", 0.45359237}, {"g", "kg", 0.001}, {"m", "cm", 100},
      {"GiB", "MiB", 1024}, {"MiB", "KiB", 1024}, {"GB", "MB", 1000},
      {"℃", "℉", 1.8, 32}, {"℉", "℃", 5.0 / 9, -160.0 / 9},
  };
  for (const auto& unit : units) {
    if (!expr.ends_with(unit.source)) continue;
    const auto n = Number(expr.substr(0, expr.size() - unit.source.size()));
    if (n) return Format(*n * unit.factor + unit.offset) + std::string(unit.target);
  }
  return {};
}

// Relative dates use calendar days, not 24-hour increments across DST.
inline std::string Calendar(std::string_view expr,
                            std::chrono::year_month_day today) {
  using namespace std::chrono;
  if (!today.ok()) return {};
  sys_days date(today);
  if (expr == "らいしゅう" || expr == "来週") {
    date += days(7);
  } else {
    if (!expr.ends_with('=')) return {};
    expr.remove_suffix(1);
    if (expr.starts_with("きょう")) expr.remove_prefix(sizeof("きょう") - 1);
    else if (expr.starts_with("今日")) expr.remove_prefix(sizeof("今日") - 1);
    else if (expr.size() >= 10 && expr[4] == '/' && expr[7] == '/') {
      auto read = [](std::string_view n) {
        unsigned out = 0;
        auto r = std::from_chars(n.data(), n.data() + n.size(), out);
        return r.ec == std::errc() && r.ptr == n.data() + n.size() ? out : 0u;
      };
      const unsigned y = read(expr.substr(0, 4));
      const year_month_day specified = year(static_cast<int>(y)) /
          read(expr.substr(5, 2)) / read(expr.substr(8, 2));
      if (y < 1 || !specified.ok()) return {};
      date = sys_days(specified);
      expr.remove_prefix(10);
    } else return {};
    if (!expr.empty()) {
      if (expr.front() != '+' && expr.front() != '-') return {};
      const int sign = expr.front() == '-' ? -1 : 1;
      expr.remove_prefix(1);
      if (expr.ends_with("日")) expr.remove_suffix(sizeof("日") - 1);
      if (expr.empty() || expr.size() > 4) return {};
      unsigned delta = 0;
      const auto r = std::from_chars(expr.data(), expr.data() + expr.size(), delta);
      if (r.ec != std::errc() || r.ptr != expr.data() + expr.size() ||
          delta > 3660) return {};
      date += days(sign * static_cast<int>(delta));
    }
  }
  const year_month_day d(date);
  const int y = static_cast<int>(d.year());
  if (y < 1 || y > 9999) return {};
  constexpr std::array kWeek = {"日", "月", "火", "水", "木", "金", "土"};
  return std::to_string(y) + "年" + std::to_string(static_cast<unsigned>(d.month())) +
      "月" + std::to_string(static_cast<unsigned>(d.day())) + "日（" +
      kWeek[weekday(date).c_encoding()] + "）";
}
}  // namespace mozc::rekey_tools

#endif  // MOZC_REWRITER_REKEY_TOOLS_H_
