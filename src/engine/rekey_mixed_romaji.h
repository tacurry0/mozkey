// Licensed under the same terms as Mozc.
#ifndef MOZC_ENGINE_REKEY_MIXED_ROMAJI_H_
#define MOZC_ENGINE_REKEY_MIXED_ROMAJI_H_
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include "engine/rekey_mixed_romaji_table.h"

namespace mozc::engine::rekey_mixed {
using View=std::string_view;
struct Phrase { View reading; View surface; };
// Correct complete expressions and compositional verbal-noun grammar,
// never a list of raw typo strings. No changes to arbitrary English or names.
inline constexpr Phrase kGreetings[]={
    {"よろしく","よろしく"},{"よろしくおねがいします","よろしくお願いします"},
    {"よろしくおねがいいたします","よろしくお願いいたします"},
    {"おつかれさまです","お疲れ様です"},{"おつかれさまでした","お疲れ様でした"},
    {"おせわになっております","お世話になっております"},
    {"いつもおせわになっております","いつもお世話になっております"},
    {"おはようございます","おはようございます"},{"こんにちは","こんにちは"},
    {"こんばんは","こんばんは"},{"ありがとうございます","ありがとうございます"},
    {"ありがとうございました","ありがとうございました"},
    {"もうしわけございません","申し訳ございません"},
    {"かしこまりました","かしこまりました"},{"しょうちいたしました","承知いたしました"},
    {"おまたせしました","お待たせしました"},{"おさきにしつれいします","お先に失礼します"},
    {"ごたいおうありがとうございます","ご対応ありがとうございます"},
};
inline constexpr Phrase kActions[]={
    {"かくにん","確認"},{"ほうこく","報告"},{"れんらく","連絡"},{"たいおう","対応"},
    {"けんとう","検討"},{"しゅうせい","修正"},{"せってい","設定"},{"こうしん","更新"},
    {"ほぞん","保存"},{"きょうゆう","共有"},{"そうふ","送付"},{"ていしゅつ","提出"},
    {"へんしん","返信"},{"かいとう","回答"},{"ちょうせい","調整"},{"かくてい","確定"},
    {"しょうにん","承認"},{"にゅうりょく","入力"},{"とうろく","登録"},{"ついき","追記"},
    {"さいきどう","再起動"},{"せつぞく","接続"},{"さいせつぞく","再接続"},
    {"しゅつりょく","出力"},{"ぶんせき","分析"},
};
// Preserve politeness, tense, negation and the unchanged lexical head.
inline constexpr Phrase kEndings[]={
    {"してください","してください"},{"しておいてください","しておいてください"},
    {"していただけますか","していただけますか"},{"していただけますでしょうか","していただけますでしょうか"},
    {"していただけないでしょうか","していただけないでしょうか"},
    {"していただければさいわいです","していただければ幸いです"},
    {"します","します"},{"しました","しました"},{"いたします","いたします"},
    {"いたしました","いたしました"},{"しています","しています"},{"しておりません","しておりません"},
    {"しませんでした","しませんでした"},{"しないでください","しないでください"},
    {"をおねがいします","をお願いします"},{"をおねがいいたします","をお願いいたします"},
};
inline std::string Surface(View key) {
  for(const auto& p:kGreetings) if(p.reading==key)return std::string(p.surface);
  for(const auto& head:kActions){
    if(!key.starts_with(head.reading))continue;
    const auto tail=key.substr(head.reading.size());
    for(const auto& end:kEndings)
      if(tail==end.reading)return std::string(head.surface)+std::string(end.surface);
  }
  return {};
}
inline bool Hiragana(View s) {
  if(s.size()%3!=0)return false;
  for(size_t i=0;i<s.size();i+=3) {
    const auto a=static_cast<unsigned char>(s[i]),b=static_cast<unsigned char>(s[i+1]),c=static_cast<unsigned char>(s[i+2]);
    if(a!=0xe3||!((b==0x81&&c>=0x81&&c<=0xbf)||(b==0x82&&c>=0x80&&c<=0x96)))return false;
  }
  return true;
}
// Verify physical Roman input against the settled composer reading. The
// remaining literal consumes one or two unchanged adjacent physical keys; table
// matching is not a replacement composer. Actual settled reading required.
inline bool RawMatches(View raw,View reading,View literal) {
  if(raw.size()>96||reading.size()>145)return false;
  std::array<std::array<bool,146>,97> dp{};
  dp[0][0]=true;
  for(size_t i=0;i<=raw.size();++i)for(size_t j=0;j<=reading.size();++j){
    if(!dp[i][j]||i==raw.size()||j==reading.size())continue;
    const auto r=raw.substr(i),k=reading.substr(j);
    if(k.starts_with(literal)){
      if(r.starts_with(literal))dp[i+literal.size()][j+literal.size()]=true;
      continue;
    }
    for(const auto& unit:kRomanUnits)
      if(r.starts_with(unit.roman)&&k.starts_with(unit.kana))
        dp[i+unit.roman.size()][j+unit.kana.size()]=true;
    // Actual Roman table pending geminate transitions: kk -> っ + pending k,
    // and tch -> っ + pending ch. Keep the next consonant to be consumed.
    if(k.starts_with("っ")&&r.size()>=2&&
       ((r[0]==r[1]&&View("qvlxkgszjtdhfbpmyrwc").find(r[0])!=View::npos)||r.starts_with("tch")))
      dp[i+1][j+3]=true;
  }
  return dp[raw.size()][reading.size()];
}
struct Repair {std::string surface;std::string literal;};
inline bool AllowedOnset(View literal) {
  if(literal.size()==1)return View("bcdfghjkmprstwyz").find(literal.front())!=View::npos;
  constexpr View pairs[]={"sh","ch","ts","ky","gy","hy","my","ry","ny","by","py","sy","ty","zy","dy"};
  for(View p:pairs)if(literal==p)return true;
  return false;
}
inline std::optional<Repair> Find(View reading,View raw) {
  if(raw.size()<6||raw.size()>96||reading.size()>145||
     raw.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=View::npos)return std::nullopt;
  size_t pos=View::npos,end=View::npos;
  for(size_t i=0;i<reading.size();++i)
    if(static_cast<unsigned char>(reading[i])<128){
      if(pos==View::npos){pos=i;end=i+1;}
      else if(i==end&&end-pos<2)++end;
      else return std::nullopt;
    }
  if(pos==View::npos||reading.size()<10||reading.size()-end<3)return std::nullopt;
  const View literal=reading.substr(pos,end-pos);
  if(!AllowedOnset(literal)||
     !Hiragana(reading.substr(0,pos))||!Hiragana(reading.substr(end)))return std::nullopt;
  std::optional<Repair> result;
  // Fill the single omitted vowel after an actual one- or two-consonant
  // Roman onset, only complete known expressions and unique surfaces.
  for(const auto& unit:kRomanUnits){
    if(unit.roman.size()!=literal.size()+1||!unit.roman.starts_with(literal)||
       View("aiueo").find(unit.roman.back())==View::npos||
       (literal.size()==1&&unit.kana.size()!=3)||
       (literal.size()==2&&unit.kana.size()!=3&&unit.kana.size()!=6))continue;
    std::string key(reading.substr(0,pos));key+=unit.kana;key+=reading.substr(end);
    auto surface=Surface(key);
    if(surface.empty())continue;
    if(result&&result->surface!=surface)return std::nullopt;
    result=Repair{std::move(surface),std::string(literal)};
  }
  if(!result||!RawMatches(raw,reading,literal))return std::nullopt;
  return result;
}

}  // namespace mozc::engine::rekey_mixed
#endif
