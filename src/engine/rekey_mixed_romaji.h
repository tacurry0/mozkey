// Licensed under the same terms as Mozc.
#ifndef MOZC_ENGINE_REKEY_MIXED_ROMAJI_H_
#define MOZC_ENGINE_REKEY_MIXED_ROMAJI_H_
#include <array>
#include <cstddef>
#include <vector>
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
    // Additional exact, unambiguous s-verb nouns in the OSS dictionary.
    {"ついか","追加"},
    {"さくじょ","削除"},
    {"しゅとく","取得"},
    {"しゅうけい","集計"},
    {"ちょうさ","調査"},
    {"ちゅうしゅつ","抽出"},
    {"どうにゅう","導入"},
    {"ほりゅう","保留"},
    {"せいり","整理"},
    {"きょか","許可"},
    {"きょひ","拒否"},
    {"けんしゅつ","検出"},
    {"ていあん","提案"},
    {"いんさつ","印刷"},
    {"けいさん","計算"},
    {"くぶん","区分"},
    {"せつめい","説明"},
    {"あんない","案内"},
    {"けんさ","検査"},
    {"てんけん","点検"},
    {"にんしょう","認証"},
    {"かいけつ","解決"},
    {"かんそく","観測"},
    {"そくてい","測定"},
    {"こうちく","構築"},
    {"かくちょう","拡張"},
    {"しゅくしょう","縮小"},
    {"けいさい","掲載"},
    {"きろく","記録"},
    {"けいそく","計測"},
    {"りよう","利用"},
    {"ひょうか","評価"},
    {"しんだん","診断"},
    {"しょり","処理"},
    {"てきごう","適合"},
    {"じゅんび","準備"},
    {"きにゅう","記入"},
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
    {"してもよろしいでしょうか","してもよろしいでしょうか"},
    {"してもだいじょうぶでしょうか","しても大丈夫でしょうか"},
    {"していただきたいです","していただきたいです"},
    {"していただけるとたすかります","していただけると助かります"},
    {"してもらえますか","してもらえますか"},
    {"していただけませんか","していただけませんか"},
    {"しておきます","しておきます"},
    {"しておきました","しておきました"},
    {"していません","していません"},
    {"していませんでした","していませんでした"},
    {"しません","しません"},
    {"しているところです","しているところです"},
    {"するひつようがあります","する必要があります"},
    {"するひつようはありません","する必要はありません"},
    {"したいとおもいます","したいと思います"},
    {"させていただきます","させていただきます"},
    {"させていただきました","させていただきました"},
    // Explicit ability, observed passive state, plan and necessity.
    {"できます","できます"},
    {"できました","できました"},
    {"できません","できません"},
    {"できませんでした","できませんでした"},
    {"できますか","できますか"},
    {"できませんか","できませんか"},
    {"できるかどうかかくにんしてください","できるかどうか確認してください"},
    {"できるようになりました","できるようになりました"},
    {"できないじょうたいです","できない状態です"},
    {"されています","されています"},
    {"されました","されました"},
    {"されていません","されていません"},
    {"されていました","されていました"},
    {"されていませんでした","されていませんでした"},
    {"するよていです","する予定です"},
    {"するよていはありません","する予定はありません"},
    {"しなければなりません","しなければなりません"},
    {"しなくてもだいじょうぶです","しなくても大丈夫です"},
    {"しなくてもよろしいでしょうか","しなくてもよろしいでしょうか"},
    {"してよろしいでしょうか","してよろしいでしょうか"},
    {"することにしました","することにしました"},
    {"したかかくにんしてください","したか確認してください"},
    // Explicit operational advice, prohibition and next actions.
    {"したほうがよいです","したほうがよいです"},
    {"したほうがいいです","したほうがいいです"},
    {"しないほうがよいです","しないほうがよいです"},
    {"しないほうがいいです","しないほうがいいです"},
    {"したほうがよいでしょうか","したほうがよいでしょうか"},
    {"しないほうがよいでしょうか","しないほうがよいでしょうか"},
    {"してももんだいありません","しても問題ありません"},
    {"してももんだいないでしょうか","しても問題ないでしょうか"},
    {"しなくてももんだいありません","しなくても問題ありません"},
    {"しなくてももんだいないでしょうか","しなくても問題ないでしょうか"},
    {"しないといけません","しないといけません"},
    {"しなくてはいけません","しなくてはいけません"},
    {"してはいけません","してはいけません"},
    {"しておくひつようがあります","しておく必要があります"},
    {"しておくひつようはありません","しておく必要はありません"},
    {"しておいたほうがよいです","しておいたほうがよいです"},
    {"してかられんらくします","してから連絡します"},
    {"してからほうこくします","してから報告します"},
    {"したあとでかくにんします","した後で確認します"},
    {"してからはんだんします","してから判断します"},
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
// Honorific noun and native verb-stem requests are a separate grammar.
// Explicitly enumerate the supported stems, as in the established kana
// repair family. Never insert ご/お or infer an honorific from a bare noun.
inline constexpr Phrase kHonorificHeads[]={
    {"ごかくにん","ご確認"},{"ごほうこく","ご報告"},{"ごれんらく","ご連絡"},
    {"ごたいおう","ご対応"},{"ごけんとう","ご検討"},{"ごしゅうせい","ご修正"},
    {"ごせってい","ご設定"},{"ごこうしん","ご更新"},{"ごほぞん","ご保存"},
    {"ごきょうゆう","ご共有"},{"ごそうふ","ご送付"},{"ごていしゅつ","ご提出"},
    {"ごへんしん","ご返信"},{"ごかいとう","ご回答"},{"ごちょうせい","ご調整"},
    {"ごしょうにん","ご承認"},{"ごにゅうりょく","ご入力"},{"ごとうろく","ご登録"},
    {"ごりよう","ご利用"},{"ごさんしょう","ご参照"},
    {"ごきょうりょく","ご協力"},{"ごせつめい","ご説明"},{"ごあんない","ご案内"},
    {"おしらせ","お知らせ"},{"おまち","お待ち"},{"おおくり","お送り"},
    {"おうけとり","お受け取り"},{"おもち","お持ち"},{"おわたし","お渡し"},
    {"おもうしこみ","お申し込み"},{"おしはらい","お支払い"},
    {"おつかい","お使い"},{"おためし","お試し"},{"おえらび","お選び"},
    {"おしらべ","お調べ"},{"おこし","お越し"},{"おもどり","お戻り"},
    {"おたずね","お尋ね"},{"おつたえ","お伝え"},{"おかえし","お返し"},
    {"おあずけ","お預け"},{"および","お呼び"},{"おたちより","お立ち寄り"},
    {"おとりかえ","お取り替え"},{"おひきとり","お引き取り"},
    {"おはらいこみ","お払い込み"},{"おとどけ","お届け"},
};
inline constexpr Phrase kHonorificEndings[]={
    {"ください","ください"},{"くださいませ","くださいませ"},
    {"いただけますか","いただけますか"},{"いただけませんか","いただけませんか"},
    {"いただけますでしょうか","いただけますでしょうか"},
    {"いただけないでしょうか","いただけないでしょうか"},
    {"いただければさいわいです","いただければ幸いです"},
    {"いただけるとたすかります","いただけると助かります"},
    {"いただきありがとうございます","いただきありがとうございます"},
    {"くださりありがとうございます","くださりありがとうございます"},
    {"くださいますようおねがいいたします","くださいますようお願いいたします"},
};
struct HonorificMatch {
  std::string surface;
  View head;
};
inline std::optional<HonorificMatch> HonorificSurface(View corrected,View original) {
  // The entire stem must be physically settled. Only the grammatical
  // suffix may contain omitted vowel(s). The engine additionally requires
  // the same native converted stem rather than guessing a lexical head.
  for(const auto& head:kHonorificHeads){
    if(!corrected.starts_with(head.reading)||!original.starts_with(head.reading))continue;
    const auto tail=corrected.substr(head.reading.size());
    for(const auto& end:kHonorificEndings)
      if(tail==end.reading)return HonorificMatch{std::string(head.surface)+std::string(end.surface),head.surface};
  }
  return std::nullopt;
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
inline std::array<bool,97> RawEndpoints(View raw,View reading) {
  if(raw.size()>96||reading.size()>145)return {};
  std::array<std::array<bool,146>,97> dp{};
  dp[0][0]=true;
  for(size_t i=0;i<=raw.size();++i)for(size_t j=0;j<=reading.size();++j){
    if(!dp[i][j]||i==raw.size()||j==reading.size())continue;
    const auto r=raw.substr(i),k=reading.substr(j);
    if(static_cast<unsigned char>(k.front())<128){
      size_t n=0;while(n<k.size()&&static_cast<unsigned char>(k[n])<128)++n;
      if(n>2)return {};
      const auto literal=k.substr(0,n);
      if(r.starts_with(literal))dp[i+n][j+n]=true;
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
  std::array<bool,97> endpoints{};
  for(size_t i=0;i<=raw.size();++i)endpoints[i]=dp[i][reading.size()];
  return endpoints;
}
inline bool RawMatches(View raw,View reading) {
  return raw.size()<=96&&RawEndpoints(raw,reading)[raw.size()];
}
struct Repair {
  std::string surface;
  std::string literal;  // First onset; existing single-onset callers unchanged.
  std::array<std::string,2> onsets{};
  size_t onset_count=0;
  std::string preserved_head;  // Nonempty for honorific suffix-only repairs.
};
// Per-native-segment proof: no missed onset may migrate to an unrelated
// converted word. Compare runs without allocating or interpreting kanji.
inline bool NativeAsciiRunsEqual(View reading,View surface){
  auto next=[](View& text)->View{
    size_t begin=0;while(begin<text.size()&&static_cast<unsigned char>(text[begin])>=128)++begin;
    text.remove_prefix(begin);size_t end=0;
    while(end<text.size()&&static_cast<unsigned char>(text[end])<128)++end;
    const auto run=text.substr(0,end);text.remove_prefix(end);return run;
  };
  while(true){
    const auto a=next(reading),b=next(surface);
    if(a!=b)return false;
    if(a.empty())return true;
  }
}
// Native conversion must preserve the same complete ASCII runs in the same
// order, with actual non-ASCII text between. Joining two runs is not proof.
inline bool NativeOnsetsMatch(View native,const Repair& repair){
  if(repair.onset_count==0||repair.onset_count>2||
     (!repair.preserved_head.empty()&&!native.starts_with(repair.preserved_head)))return false;
  size_t count=0;
  for(size_t i=0;i<native.size();){
    if(static_cast<unsigned char>(native[i])>=128){++i;continue;}
    size_t end=i+1;
    while(end<native.size()&&static_cast<unsigned char>(native[end])<128)++end;
    if(count>=repair.onset_count||native.substr(i,end-i)!=repair.onsets[count++])return false;
    if(repair.onset_count==2&&count==2&&end==native.size())return false;
    i=end;
  }
  return count==repair.onset_count;
}
inline bool AllowedOnset(View literal) {
  if(literal.size()==1)return View("bcdfghjkmprstwyz").find(literal.front())!=View::npos;
  constexpr View pairs[]={"sh","ch","ts","ky","gy","hy","my","ry","ny","by","py","sy","ty","zy","dy"};
  for(View p:pairs)if(literal==p)return true;
  return false;
}
// Cheap session-side filter before accessing the composer's exact raw keys.
// The engine still independently proves each table transition and expression.
inline bool EligibleRawReadingShape(View reading){
  if(reading.size()<10||reading.size()>145)return false;
  size_t previous=0,count=0;
  for(size_t i=0;i<reading.size();){
    if(static_cast<unsigned char>(reading[i])>=128){++i;continue;}
    if(count==2||!Hiragana(reading.substr(previous,i-previous))||
       (count==1&&i-previous<6))return false;
    size_t end=i+1;
    while(end<reading.size()&&static_cast<unsigned char>(reading[end])<128)++end;
    if(!AllowedOnset(reading.substr(i,end-i)))return false;
    ++count;previous=end;i=end;
  }
  return count>0&&reading.size()-previous>=3&&Hiragana(reading.substr(previous))&&
      (count==1||reading.size()>=24);
}
// Complete productive action endings, independent of any lexical head.
// The caller must establish a real, dictionary-verified native verbal noun
// at an actual conversion boundary; this table is never used for free text.
inline constexpr Phrase kProductiveEndings[]={
    {"していただけませんか","していただけませんか"},
    {"していただきました","していただきました"},
    {"していただけるとたすかります","していただけると助かります"},
    {"していただきありがとうございます","していただきありがとうございます"},
    {"してくださりありがとうございます","してくださりありがとうございます"},
    {"しておいていただけますか","しておいていただけますか"},
    {"しておいていただけませんか","しておいていただけませんか"},
    {"しておきました","しておきました"},
    {"していません","していません"},
    {"していませんでした","していませんでした"},
    {"しておりませんでした","しておりませんでした"},
    {"してもらえますか","してもらえますか"},
    {"してもらえませんか","してもらえませんか"},
    {"してもらえるとたすかります","してもらえると助かります"},
    {"できます","できます"},{"できました","できました"},
    {"できません","できません"},{"できませんでした","できませんでした"},
    // Productive complete plans, permission, necessity and past state.
    // The independently established native verbal noun stays untouched.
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
};
inline std::string ProductiveComposedTail(View key);
inline std::string ProductiveTail(View key) {
  for(const auto& e:kEndings)
    if(e.reading==key)return std::string(e.surface);
  for(const auto& e:kProductiveEndings)
    if(e.reading==key)return std::string(e.surface);
  return ProductiveComposedTail(key);
}
inline std::string HonorificTail(View key) {
  for(const auto& e:kHonorificEndings)
    if(e.reading==key)return std::string(e.surface);
  return {};
}
// A physically settled explicit honorific is separate from the dictionary
// verbal noun. Accept the native spelling (ご/お/御), never invent a prefix.
inline bool HonorificMarker(View key,View value){
  return (key=="ご"||key=="お")&&(value==key||value=="御");
}
// Complete post-te/de auxiliary endings. The lexical verb and connector
// must already be native, settled and witnessed by the converter POS.
inline constexpr Phrase kNativeTeEndings[]={
    {"ください","ください"},{"くださいませんか","くださいませんか"},
    {"いただけますか","いただけますか"},{"いただけませんか","いただけませんか"},
    {"いただけますでしょうか","いただけますでしょうか"},{"いただけないでしょうか","いただけないでしょうか"},
    {"いただければさいわいです","いただければ幸いです"},
    {"いただいております","いただいております"},{"いただいていました","いただいていました"},
    {"いただいていません","いただいていません"},{"いただきたいです","いただきたいです"},
    {"いただけるとたすかります","いただけると助かります"},
    {"おくひつようがあります","おく必要があります"},{"おくひつようはありません","おく必要はありません"},
    {"おいてください","おいてください"},{"いるところです","いるところです"},
    {"いるさいちゅうです","いる最中です"},{"もよろしいでしょうか","もよろしいでしょうか"},
    {"もかまいませんか","も構いませんか"},
    {"いくよていです","いく予定です"},{"いきたいとおもいます","いきたいと思います"},
    // Aspect, ongoing work, completion, preparation and obligation.
    {"います","います"},
    {"いました","いました"},
    {"いません","いません"},
    {"いませんでした","いませんでした"},
    {"おります","おります"},
    {"おりました","おりました"},
    {"おりません","おりません"},
    {"おりませんでした","おりませんでした"},
    {"いますか","いますか"},
    {"いましたか","いましたか"},
    {"いませんか","いませんか"},
    {"いるかもしれません","いるかもしれません"},
    {"いるとおもいます","いると思います"},
    {"いないとおもいます","いないと思います"},
    {"いたとおもいます","いたと思います"},
    {"いますので","いますので"},
    {"いましたので","いましたので"},
    {"いませんので","いませんので"},
    {"いますが","いますが"},
    {"いましたが","いましたが"},
    {"おりますので","おりますので"},
    {"おりますが","おりますが"},
    {"おきます","おきます"},
    {"おきました","おきました"},
    {"おきません","おきません"},
    {"おいていただけますか","おいていただけますか"},
    {"しまいます","しまいます"},
    {"しまいました","しまいました"},
    {"しまわないようにします","しまわないようにします"},
    {"しまいもうしわけありません","しまい申し訳ありません"},
    {"しまいもうしわけございません","しまい申し訳ございません"},
    {"もだいじょうぶです","も大丈夫です"},
    {"もだいじょうぶでしょうか","も大丈夫でしょうか"},
    {"はいけません","はいけません"},
    {"はなりません","はなりません"},
    {"みます","みます"},
    {"みました","みました"},
    {"みたいです","みたいです"},
    {"みたいとおもいます","みたいと思います"},
    {"いきます","いきます"},
    {"まいります","まいります"},
    {"いくひつようがあります","いく必要があります"},
    {"いただきありがとうございます","いただきありがとうございます"},
    {"いただきありがとうございました","いただきありがとうございました"},
};
// Complete aspect constructions following an independently witnessed te/de
// verb. Both parts must be present in the typed reading. The fixed explicit
// mapping never invents polarity, an auxiliary, an aspect or a reported fact.
// These are input-repair alternatives, not text generation or completion.
// Explicit recipient/benefactive auxiliaries keep the original politeness,
// tense, polarity and ability. These combine only with an already witnessed
// native te/de lexical stem and fully typed report, connective and action.
inline constexpr View kNativeTeRecipientHeads[]={
    "いただく","いただいた","いただかない","いただかなかった",
    "いただける","いただけない","いただけた","いただけなかった",
    "いただいている","いただいていない","いただいていた","いただいていなかった",
    "もらう","もらった","もらわない","もらわなかった",
    "もらえる","もらえない","もらえた","もらえなかった",
    "もらっている","もらっていない","もらっていた","もらっていなかった",
};
// The polite recipient variants are explicit, never promoted from plain
// speech. Separate conditionals already contain their own connector.
inline constexpr View kNativeTePoliteRecipientHeads[]={
    "いただきます","いただきました","いただきません","いただきませんでした",
    "いただけます","いただけました","いただけません","いただけませんでした",
    "いただいています","いただいていました","いただいていません","いただいていませんでした",
    "もらいます","もらいました","もらいません","もらいませんでした",
    "もらえます","もらえました","もらえません","もらえませんでした",
    "もらっています","もらっていました","もらっていません","もらっていませんでした",
};
inline constexpr View kNativeTeRecipientConditionalHeads[]={
    "いただければ","いただけなければ","いただいたら","いただかなかったら",
    "いただけたら","いただけなかったら","いただけましたら","いただけませんでしたら",
    "もらえれば","もらえなければ","もらったら","もらわなかったら",
    "もらえたら","もらえなかったら","もらえましたら","もらえませんでしたら",
};
inline constexpr View kNativeTeReportHeads[]={
    "いる","いない","いた","いなかった","おる","ある","あった",
    "おく","おいた","おいている","しまう","しまった","しまっている","みた",
};
inline constexpr Phrase kNativeTeReportEndings[]={
    {"ことをかくにんしました","ことを確認しました"},
    {"ことをかくにんしております","ことを確認しております"},
    {"ことがわかりました","ことが分かりました"},
    {"ことをはあくしています","ことを把握しています"},
    {"ことをにんしきしております","ことを認識しております"},
    {"ことをほうこくいたします","ことを報告いたします"},
    {"ことをごれんらくいたします","ことをご連絡いたします"},
    {"かどうかかくにんしてください","かどうか確認してください"},
    {"かどうかかくにんしております","かどうか確認しております"},
    {"かどうかおしえてください","かどうか教えてください"},
    {"かどうかおしえていただけますか","かどうか教えていただけますか"},
    {"かどうかわかりません","かどうか分かりません"},
    {"とにんしきしています","と認識しています"},
    {"とにんしきしております","と認識しております"},
    {"とかんがえています","と考えています"},
    {"とおもいます","と思います"},
    {"かもしれません","かもしれません"},
    {"のではないでしょうか","のではないでしょうか"},
    {"のでごかくにんください","のでご確認ください"},
    {"ようにみえます","ように見えます"},
};
inline std::string NativeTeContinuationTail(View key);
inline std::string NativeTeTail(View key){
  for(const auto& e:kNativeTeEndings)if(e.reading==key)return std::string(e.surface);
  std::optional<std::string> found;
  auto offer=[&](const auto& heads){
    for(const auto head:heads){
      if(!key.starts_with(head))continue;
      const View tail=key.substr(head.size());
      for(const auto& e:kNativeTeReportEndings){
        if(e.reading!=tail)continue;
        std::string value(head);value+=e.surface;
        if(found&&*found!=value)return false;
        found=std::move(value);
      }
    }
    return true;
  };
  if(!offer(kNativeTeReportHeads))return {};
  if((key.starts_with("いただ")||key.starts_with("もら"))&&(!offer(kNativeTeRecipientHeads)||!offer(kNativeTePoliteRecipientHeads)))return {};
  const auto continuation=NativeTeContinuationTail(key);
  if(!continuation.empty()){
    if(found&&*found!=continuation)return {};
    return continuation;
  }
  return found?std::move(*found):std::string{};
}
// An independent native renyo stem is already settled. Permit a short
// suffix such as mす only in this separately witnessed grammatical route.
inline constexpr Phrase kNativePoliteEndings[]={
    {"ます","ます"},{"ました","ました"},{"ません","ません"},{"ませんでした","ませんでした"},
    {"ますか","ますか"},{"ましたか","ましたか"},{"ませんか","ませんか"},{"ませんでしたか","ませんでしたか"},
    {"ましょう","ましょう"},{"ましょうか","ましょうか"},
    {"ますので","ますので"},{"ましたので","ましたので"},{"ませんので","ませんので"},
    {"ましたが","ましたが"},{"ますが","ますが"},{"ませんが","ませんが"},
    {"ますでしょうか","ますでしょうか"},{"たいです","たいです"},{"たくありません","たくありません"},
    {"たいとおもいます","たいと思います"},{"たかったです","たかったです"},
};
// Complete polite connective and action combinations after an independently
// dictionary-proven continuative verb. Both the exact tense/polarity and
// the request/report must already be typed; do not generate an action.
inline constexpr View kNativePoliteContinuationHeads[]={
    "ますので","ましたので","ませんので","ませんでしたので",
    "ますが","ましたが","ませんが","ませんでしたが",
};
inline constexpr Phrase kNativePoliteContinuationEndings[]={
    {"ごかくにんください","ご確認ください"},
    {"かくにんしてください","確認してください"},
    {"ごかくにんいただけますか","ご確認いただけますか"},
    {"ごかくにんをおねがいいたします","ご確認をお願いいたします"},
    {"ごたいおうをおねがいいたします","ご対応をお願いいたします"},
    {"よろしくおねがいいたします","よろしくお願いいたします"},
    {"よろしくおねがいします","よろしくお願いします"},
    {"しょうしょうおまちください","少々お待ちください"},
    {"もうしょうしょうおまちください","もう少々お待ちください"},
    {"あらためてごれんらくいたします","改めてご連絡いたします"},
    {"ごれんらくいたします","ご連絡いたします"},
    {"あとでかくにんします","後で確認します"},
    {"あとでかくにんいたします","後で確認いたします"},
    {"おしえていただけますか","教えていただけますか"},
    {"へんこうしてください","変更してください"},
    {"たいおうします","対応します"},
    {"おてすうをおかけします","お手数をおかけします"},
    {"ごめいわくをおかけします","ご迷惑をおかけします"},
};
// Reuse the established exact action vocabulary and explicit endings for
// a fully typed second clause, after the preceding native witness. No
// arbitrary verb/noun or honorific is generated; a conflicting reading
// is withheld. Existing special request/report endings retain priority
// only when their surface agrees with the productive action grammar.
inline std::string NativeContinuationAction(View key){
  std::optional<std::string> found;
  auto offer=[&](std::string v){
    if(found&&*found!=v)return false;
    found=std::move(v);return true;
  };
  for(const auto& item:kNativePoliteContinuationEndings)
    if(item.reading==key&&!offer(std::string(item.surface)))return {};
  for(const auto& head:kActions){
    if(!key.starts_with(head.reading))continue;
    const auto tail=key.substr(head.reading.size());
    for(const auto& ending:kEndings)
      if(ending.reading==tail&&!offer(std::string(head.surface)+std::string(ending.surface)))return {};
  }
  return found?std::move(*found):std::string{};
}
// A verified proposition can continue with an explicit evidence/reporting
// clause, then an explicit action. The whole connector and action must be
// physically present. No new assertion of fact or lexical stem is generated.
inline constexpr Phrase kNativeEvidenceBridges[]={
    {"ことをかくにんしたので","ことを確認したので"},
    {"ことをかくにんしましたので","ことを確認しましたので"},
    {"ことがわかったため","ことが分かったため"},
    {"ことがわかりましたので","ことが分かりましたので"},
    {"ときいているので","と聞いているので"},
    {"とにんしきしているので","と認識しているので"},
    {"とはんだんしたため","と判断したため"},
    {"とおもいますので","と思いますので"},
    {"というれんらくがあったので","という連絡があったので"},
    {"かどうかわからないので","かどうか分からないので"},
    {"かどうかわかりませんので","かどうか分かりませんので"},
};
inline constexpr View kEvidenceTerminalPrefixes[]={""};
inline constexpr View kEvidenceTePrefixes[]={"いる","いない","いた","いなかった"};
inline constexpr View kEvidenceNegativePrefixes[]={"ない","なかった"};
inline constexpr View kEvidenceNominalPrefixes[]={"である","ではない","だった","ではなかった"};
inline constexpr View kEvidenceAdjectiveKuPrefixes[]={"ない","なかった","なった"};
template<size_t N>
inline std::string NativeEvidenceActionTail(View key,const View (&prefixes)[N]){
  std::optional<std::string> found;
  for(View proposition:prefixes){
    if(!key.starts_with(proposition))continue;
    auto remainder=key.substr(proposition.size());
    for(const auto& bridge:kNativeEvidenceBridges){
      if(!remainder.starts_with(bridge.reading))continue;
      auto action=remainder.substr(bridge.reading.size());
      auto ending=NativeContinuationAction(action);
      if(ending.empty())continue;
      std::string value(proposition);value+=bridge.surface;value+=ending;
      if(found&&*found!=value)return {};
      found=std::move(value);
    }
  }
  return found?std::move(*found):std::string{};
}
// Aspect + an explicitly typed causal/contrastive/conditional connector
// + an explicitly typed request or response. The te/de stem has the same
// independent dictionary witness as NativeTeTail; preserve negation,
// preparation, completion and tense rather than inventing the report.
inline constexpr Phrase kNativeTeContinuationHeads[]={
    // The preceding te/de form is native-witnessed. Temporal sequence and
    // ensuing action must both be typed; never add a task or time relation.
    {"から","から"},{"からすぐに","からすぐに"},{"からしばらくして","からしばらくして"},
    {"からのちほど","から後ほど"},{"からもういちど","からもう一度"},{"からさいど","から再度"},
    {"おいてから","おいてから"},{"みてから","みてから"},{"しまってから","しまってから"},
    {"いただいてから","いただいてから"},{"もらってから","もらってから"},
    {"すぐに","すぐに"},{"そのあとで","その後で"},
    {"いるので","いるので"},{"いないので","いないので"},{"いたので","いたので"},{"いなかったので","いなかったので"},
    {"いますので","いますので"},{"いませんので","いませんので"},{"いましたので","いましたので"},{"いませんでしたので","いませんでしたので"},
    {"おりますので","おりますので"},{"おりませんので","おりませんので"},{"おりましたので","おりましたので"},{"おりませんでしたので","おりませんでしたので"},
    {"いますが","いますが"},{"いませんが","いませんが"},{"いましたが","いましたが"},{"いませんでしたが","いませんでしたが"},
    {"おりますが","おりますが"},{"おりませんが","おりませんが"},
    {"あったので","あったので"},{"おいたので","おいたので"},{"しまったので","しまったので"},{"みたので","みたので"},
    {"いるばあいは","いる場合は"},{"いないばあいは","いない場合は"},{"いたばあいは","いた場合は"},{"いなかったばあいは","いなかった場合は"},
    {"いたら","いたら"},{"いなかったら","いなかったら"},{"いなければ","いなければ"},
    {"いるなら","いるなら"},{"いないなら","いないなら"},{"おいたら","おいたら"},{"しまったら","しまったら"},
};
inline constexpr Phrase kNativeTeRecipientConnectors[]={
    {"ので","ので"},{"ため","ため"},{"が","が"},{"けれども","けれども"},
    {"ばあいは","場合は"},{"ばあいには","場合には"},{"ときは","時は"},
    {"なら","なら"},{"のであれば","のであれば"},
};
// No proposal, inferred event or recipient is inserted. The complete
// auxiliary + connective + action must be present in the physical reading.
inline constexpr Phrase kNativeTePoliteRecipientConnectors[]={
    {"ので","ので"},{"が","が"},{"けれども","けれども"},
    {"ばあいは","場合は"},{"ばあいには","場合には"},{"ため","ため"},
};
inline std::string NativeTeRecipientContinuation(View key){
  if(!key.starts_with("いただ")&&!key.starts_with("もら"))return {};
  std::optional<std::string> found;
  auto offer=[&](const auto& heads,const auto& connectors){
    for(View aux:heads){
      if(!key.starts_with(aux))continue;
      const auto rest=key.substr(aux.size());
      for(const auto& connector:connectors){
        if(!rest.starts_with(connector.reading))continue;
        const auto action=rest.substr(connector.reading.size());
        const auto ending=NativeContinuationAction(action);
        if(ending.empty())continue;
        std::string value(aux);value+=connector.surface;value+=ending;
        if(found&&*found!=value)return false;
        found=std::move(value);
      }
    }
    return true;
  };
  if(!offer(kNativeTeRecipientHeads,kNativeTeRecipientConnectors)||
     !offer(kNativeTePoliteRecipientHeads,kNativeTePoliteRecipientConnectors))return {};
  // Conditional auxiliaries only accept complete explicit action/request
  // text, including established conditional requests, without adding words.
  for(View aux:kNativeTeRecipientConditionalHeads){
    if(!key.starts_with(aux))continue;
    const auto action=key.substr(aux.size());
    const auto ending=NativeContinuationAction(action);
    if(ending.empty())continue;
    std::string value(aux);value+=ending;
    if(found&&*found!=value)return {};
    found=std::move(value);
  }
  const auto evidence=NativeEvidenceActionTail(key,kNativeTeRecipientHeads);
  const auto polite_evidence=NativeEvidenceActionTail(key,kNativeTePoliteRecipientHeads);
  for(const auto& item:{evidence,polite_evidence}){
    if(item.empty())continue;
    if(found&&*found!=item)return {};
    found=item;
  }
  return found?std::move(*found):std::string{};
}
inline std::string NativeTeContinuationTail(View key){
  std::optional<std::string> found;
  for(const auto& h:kNativeTeContinuationHeads){
    if(!key.starts_with(h.reading))continue;
    const View tail=key.substr(h.reading.size());
    const auto ending=NativeContinuationAction(tail);
    if(ending.empty())continue;
    std::string value(h.surface);value+=ending;
    if(found&&*found!=value)return {};
    found=std::move(value);
  }
  const auto recipient=NativeTeRecipientContinuation(key);
  if(!recipient.empty()){
    if(found&&*found!=recipient)return {};
    return recipient;
  }
  return found?std::move(*found):NativeEvidenceActionTail(key,kEvidenceTePrefixes);
}
inline std::string NativePoliteTail(View key){
  for(const auto& e:kNativePoliteEndings)if(e.reading==key)return std::string(e.surface);
  std::optional<std::string> found;
  for(const auto head:kNativePoliteContinuationHeads){
    if(!key.starts_with(head))continue;
    const View tail=key.substr(head.size());
    const auto ending=NativeContinuationAction(tail);
    if(ending.empty())continue;
    std::string value(head);value+=ending;
    if(found&&*found!=value)return {};
    found=std::move(value);
  }
  return found?std::move(*found):std::string{};
}
// Only complete negative constructions following a witnessed native
// mizen stem. Never insert negation into a positive lexical prefix.
inline constexpr Phrase kNativeNegativeEndings[]={
    {"なかった","なかった"},{"ないです","ないです"},{"なかったです","なかったです"},
    {"ないでください","ないでください"},{"ないでいただけますか","ないでいただけますか"},
    {"ないでいただけませんか","ないでいただけませんか"},
    {"ないようにしてください","ないようにしてください"},{"ないようにします","ないようにします"},
    {"なくてもよいです","なくてもよいです"},{"なくてもかまいません","なくても構いません"},
    {"なくてもだいじょうぶです","なくても大丈夫です"},
    {"なければなりません","なければなりません"},
    {"なければいけません","なければいけません"},
    {"ないほうがよいです","ない方がよいです"},
    {"なかったので","なかったので"},{"なかったから","なかったから"},
    {"ないことをかくにんしました","ないことを確認しました"},
    {"なかったことをかくにんしました","なかったことを確認しました"},
    {"ないかもしれません","ないかもしれません"},
    {"ないとおもいます","ないと思います"},{"なかったとおもいます","なかったと思います"},
};
// Complete negative, negative-change and connective clauses after a
// separately dictionary-witnessed mizen stem. Both the negative construction
// and its reporting/action clause must already exist in the physical keys.
// Reuse the same explicit ending grammar as te/de and polite continuations;
// the repair cannot invent negation, tense, a factual outcome or a request.
inline constexpr View kNativeNegativeReportHeads[]={
    "ない","なかった","なくなる","なくなった","なくなっている","なくなっていない",
};
inline constexpr View kNativeNegativeContinuationHeads[]={
    "ないので","なかったので","ないため","なかったため",
    "ないが","なかったが","ないものの","なかったものの",
    "なければ","なかったら","ないなら","なくなったら","なくなれば",
};
inline std::string NativeNegativeTail(View key){
  for(const auto& e:kNativeNegativeEndings)if(e.reading==key)return std::string(e.surface);
  std::optional<std::string> found;
  bool ambiguous=false;
  auto offer=[&](const auto& heads,const auto& endings){
    for(const auto head:heads){
      if(!key.starts_with(head))continue;
      const View tail=key.substr(head.size());
      for(const auto& e:endings){
        if(e.reading!=tail)continue;
        std::string value(head);value+=e.surface;
        if(found&&*found!=value){ambiguous=true;return;}
        found=std::move(value);
      }
    }
  };
  offer(kNativeNegativeReportHeads,kNativeTeReportEndings);
  for(View head:kNativeNegativeContinuationHeads){
    if(!key.starts_with(head))continue;
    const auto ending=NativeContinuationAction(key.substr(head.size()));
    if(ending.empty())continue;
    std::string value(head);value+=ending;
    if(found&&*found!=value){ambiguous=true;break;}
    found=std::move(value);
  }
  if(ambiguous)return {};
  return found?std::move(*found):NativeEvidenceActionTail(key,kEvidenceNegativePrefixes);
}
// Shared judgement and reporting clauses only after an independently
// confirmed complete native dictionary-form or completed past verb.
// They do not repair the lexical verb itself or determine its tense.
inline constexpr Phrase kNativeVerbJudgementEndings[]={
    {"とおもいます","と思います"},
    {"とおもいました","と思いました"},
    {"とはおもいません","とは思いません"},
    {"とおもっています","と思っています"},
    {"とおもっております","と思っております"},
    {"とかんがえています","と考えています"},
    {"とかんがえております","と考えております"},
    {"とりかいしています","と理解しています"},
    {"とにんしきしています","と認識しています"},
    {"とにんしきしております","と認識しております"},
    {"とはんだんしました","と判断しました"},
    {"とはんだんしています","と判断しています"},
    {"とかくにんしました","と確認しました"},
    {"かもしれません","かもしれません"},
    {"かもしれないです","かもしれないです"},
    {"かもしれないでしょうか","かもしれないでしょうか"},
    {"のではないでしょうか","のではないでしょうか"},
    {"のではありませんか","のではありませんか"},
    {"のではないかとおもいます","のではないかと思います"},
    {"のですか","のですか"},
    {"のですが","のですが"},
    {"のでしょうか","のでしょうか"},
    {"かどうかかくにんしてください","かどうか確認してください"},
    {"かどうかおしえてください","かどうか教えてください"},
    {"かどうかわかりません","かどうか分かりません"},
    {"かどうかおしえていただけますか","かどうか教えていただけますか"},
};
inline std::string NativeVerbJudgementTail(View key){
  for(const auto& e:kNativeVerbJudgementEndings)if(e.reading==key)return std::string(e.surface);
  return {};
}
// Complete clause continuations after a separately witnessed native
// dictionary-form verb. Never apply these relaxed lexical boundaries to
// an unknown noun, partial stem, adjective or user-dictionary spelling.
inline constexpr Phrase kNativeTerminalEndings[]={
    {"ひつようがあります","必要があります"},{"ひつようはありません","必要はありません"},
    {"よていです","予定です"},{"よていはありません","予定はありません"},
    {"ことにします","ことにします"},{"ことにしました","ことにしました"},
    {"ことになります","ことになります"},{"ことになりました","ことになりました"},
    {"ことができます","ことができます"},{"ことができました","ことができました"},
    {"ことができません","ことができません"},{"ことができませんでした","ことができませんでした"},
    {"ことができるでしょうか","ことができるでしょうか"},{"ことはできますか","ことはできますか"},
    {"ことがあります","ことがあります"},{"ことはありません","ことはありません"},
    {"ようにします","ようにします"},{"ようにしました","ようにしました"},
    {"ようにしてください","ようにしてください"},{"ようにしていただけますか","ようにしていただけますか"},
    {"ようにしておきます","ようにしておきます"},{"ようにしております","ようにしております"},
    {"までおまちください","までお待ちください"},{"までおまちいただけますか","までお待ちいただけますか"},
};
// Independently confirmed dictionary or past form + a fully typed
// causal, conditional, or temporal connector + a fully typed action.
// Reuse the established explicit action grammar. "前に" only follows
// a dictionary form here and "後で/後に" only an actual completed past.
// No insertion of time, causality, tense, request, or lexical verb.
inline constexpr Phrase kNativeVerbContinuationHeads[]={
    {"ので","ので"},{"から","から"},{"ため","ため"},
    {"が","が"},{"けれども","けれども"},
    {"ばあいは","場合は"},{"ばあいには","場合には"},
    {"ときは","時は"},
};
inline constexpr Phrase kNativeDictionaryContinuationHeads[]={
    {"まえに","前に"},{"なら","なら"},{"のであれば","のであれば"},
};
inline constexpr Phrase kNativePastContinuationHeads[]={
    {"あとで","後で"},{"あとに","後に"},{"ら","ら"},{"のであれば","のであれば"},
};
inline std::string NativeVerbContinuationTail(View key,bool past){
  std::optional<std::string> found;bool ambiguous=false;
  auto offer=[&](const auto& heads){
    for(const auto& h:heads){
      if(!key.starts_with(h.reading))continue;
      const View tail=key.substr(h.reading.size());
      const auto ending=NativeContinuationAction(tail);
      if(ending.empty())continue;
      std::string value(h.surface);value+=ending;
      if(found&&*found!=value){ambiguous=true;return;}
      found=std::move(value);
    }
  };
  offer(kNativeVerbContinuationHeads);
  if(past)offer(kNativePastContinuationHeads);
  else offer(kNativeDictionaryContinuationHeads);
  return !ambiguous&&found?std::move(*found):std::string{};
}
inline std::string NativeTerminalTail(View key){
  for(const auto& e:kNativeTerminalEndings)if(e.reading==key)return std::string(e.surface);
  auto judgment=NativeVerbJudgementTail(key);
  if(!judgment.empty())return judgment;
  auto continuation=NativeVerbContinuationTail(key,false);
  return continuation.empty()?NativeEvidenceActionTail(key,kEvidenceTerminalPrefixes):continuation;
}
// Post-past clauses require a separately witnessed ta/da auxiliary and
// the exact independent lexical stem. Never manufacture a past tense.
inline constexpr Phrase kNativePastEndings[]={
    {"ことがあります","ことがあります"},{"ことがありました","ことがありました"},
    {"ことはありません","ことはありません"},{"ことはありませんでした","ことはありませんでした"},
    {"こともあります","こともあります"},{"こともありました","こともありました"},
    {"ことがありますか","ことがありますか"},{"ことはありますか","ことはありますか"},
    {"ばかりです","ばかりです"},{"ばかりでした","ばかりでした"},
    {"ばかりなのですが","ばかりなのですが"},{"ばかりでしょうか","ばかりでしょうか"},
    {"ほうがいいです","方がいいです"},{"ほうがよいです","方がよいです"},
    {"ほうがいいでしょうか","方がいいでしょうか"},{"ほうがよいでしょうか","方がよいでしょうか"},
    {"ほうがよかったです","方がよかったです"},{"ほうがいいとおもいます","方がいいと思います"},
    {"のでかくにんしてください","ので確認してください"},{"のでれんらくします","ので連絡します"},
    {"のでよろしくおねがいします","のでよろしくお願いします"},{"のでしょうか","のでしょうか"},
    {"あとで","後で"},{"あとに","後に"},{"ときに","時に"},{"ときは","時は"},
};
inline std::string NativePastTail(View key){
  for(const auto& e:kNativePastEndings)if(e.reading==key)return std::string(e.surface);
  auto judgment=NativeVerbJudgementTail(key);
  if(!judgment.empty())return judgment;
  auto continuation=NativeVerbContinuationTail(key,true);
  return continuation.empty()?NativeEvidenceActionTail(key,kEvidenceTerminalPrefixes):continuation;
}
// Conditional requests require a real dictionary conjugation and the
// explicit native ba marker; no condition is invented from free text.
inline constexpr Phrase kNativeConditionalEndings[]={
    {"いいです","いいです"},{"いいでしょうか","いいでしょうか"},{"いいですか","いいですか"},
    {"いいのですが","いいのですが"},{"いいとおもいます","いいと思います"},
    {"よいです","よいです"},{"よいでしょうか","よいでしょうか"},{"よいですか","よいですか"},
    {"よいかもしれません","よいかもしれません"},{"よろしいですか","よろしいですか"},
    {"よろしいでしょうか","よろしいでしょうか"},{"よろしいかとおもいます","よろしいかと思います"},
    {"もんだいありません","問題ありません"},{"もんだいないです","問題ないです"},
    {"だいじょうぶです","大丈夫です"},{"だいじょうぶでしょうか","大丈夫でしょうか"},
    {"おしえてください","教えてください"},{"おしえていただけますか","教えていただけますか"},
    {"ごれんらくください","ご連絡ください"},{"ごれんらくいただけますか","ご連絡いただけますか"},
    {"ごかくにんください","ご確認ください"},{"ごかくにんいただけますか","ご確認いただけますか"},
    {"たすかります","助かります"},{"ありがたいです","ありがたいです"},
    {"さいわいです","幸いです"},{"どうなりますか","どうなりますか"},
};
inline std::string NativeConditionalTail(View key){
  for(const auto& e:kNativeConditionalEndings)if(e.reading==key)return std::string(e.surface);
  return NativeContinuationAction(key);
}
// Independently witnessed native nominal or terminal i-adjective predicates.
enum class NativePredicateTail { kNone,kNominal,kAdjective,kAdjectiveKu };
// Reuse the explicit native auxiliary grammar after a dictionary-verified
// verbal noun only. The typed suru/dekiru form remains literal; no lexical
// action, subject, honorific prefix, tense or polarity is inferred. The
// separately confirmed honorific route still uses HonorificTail, not this.
inline std::string ProductiveComposedTail(View key){
  if(!key.starts_with("し")&&!key.starts_with("す")&&!key.starts_with("させて")&&!key.starts_with("でき"))return {};
  struct Prefix {View reading;std::string (*tail)(View);};
  constexpr Prefix prefixes[]={
    {"し",NativePoliteTail},{"し",NativeNegativeTail},
    {"して",NativeTeTail},{"させて",NativeTeTail},
    {"する",NativeTerminalTail},{"した",NativePastTail},{"すれば",NativeConditionalTail},
    {"でき",NativePoliteTail},{"でき",NativeNegativeTail},
    {"できる",NativeTerminalTail},{"できた",NativePastTail},{"できれば",NativeConditionalTail},
  };
  std::optional<std::string> found;
  for(const auto& p:prefixes){
    if(!key.starts_with(p.reading))continue;
    auto tail=p.tail(key.substr(p.reading.size()));
    if(tail.empty())continue;
    std::string value(p.reading);value+=tail;
    if(found&&*found!=value)return {};
    found=std::move(value);
  }
  return found?std::move(*found):std::string{};
}
inline constexpr Phrase kNativeNominalEndings[]={
    {"です","です"},
    {"ですか","ですか"},
    {"ですね","ですね"},
    {"ですよね","ですよね"},
    {"でしょう","でしょう"},
    {"でしょうか","でしょうか"},
    {"でしょうね","でしょうね"},
    {"ですので","ですので"},
    {"ですが","ですが"},
    {"ですから","ですから"},
    {"でしたか","でしたか"},
    {"でした","でした"},
    {"でございます","でございます"},
    {"でございました","でございました"},
    {"ではありません","ではありません"},
    {"ではありませんでした","ではありませんでした"},
    {"ではないです","ではないです"},
    {"ではないでしょうか","ではないでしょうか"},
    {"ではなかったです","ではなかったです"},
    {"じゃありません","じゃありません"},
    {"じゃありませんでした","じゃありませんでした"},
    {"じゃないです","じゃないです"},
    {"だとおもいます","だと思います"},
    {"だとおもいました","だと思いました"},
    {"だったとおもいます","だったと思います"},
    {"だとおもいません","だと思いません"},
    {"かもしれません","かもしれません"},
    {"だったかもしれません","だったかもしれません"},
};
inline constexpr Phrase kNativeAdjectiveEndings[]={
    {"です","です"},
    {"ですか","ですか"},
    {"ですね","ですね"},
    {"ですよね","ですよね"},
    {"でしょう","でしょう"},
    {"でしょうか","でしょうか"},
    {"でしょうね","でしょうね"},
    {"ですので","ですので"},
    {"ですが","ですが"},
    {"ですから","ですから"},
    {"とおもいます","と思います"},
    {"とおもいました","と思いました"},
    {"とはおもいません","とは思いません"},
    {"とおもっています","と思っています"},
    {"とおもっております","と思っております"},
    {"かもしれません","かもしれません"},
    {"かもしれないです","かもしれないです"},
    {"かもしれないでしょうか","かもしれないでしょうか"},
    {"のではないでしょうか","のではないでしょうか"},
    {"のではありませんか","のではありませんか"},
    {"のではないかとおもいます","のではないかと思います"},
    {"のですか","のですか"},
    {"のですが","のですが"},
    {"のでしょうか","のでしょうか"},
};
// -ku is a separate adjective inflection; only the native exact-token
// witness can enable these dependent negation/transition/action clauses.
inline constexpr Phrase kNativeAdjectiveKuEndings[]={
    {"なかった","なかった"},
    {"ないです","ないです"},
    {"なかったです","なかったです"},
    {"ないでしょうか","ないでしょうか"},
    {"ないとおもいます","ないと思います"},
    {"なかったとおもいます","なかったと思います"},
    {"ありません","ありません"},
    {"ありませんでした","ありませんでした"},
    {"ありませんか","ありませんか"},
    {"はありません","はありません"},
    {"はありませんでした","はありませんでした"},
    {"はないです","はないです"},
    {"はないでしょうか","はないでしょうか"},
    {"なります","なります"},
    {"なりました","なりました"},
    {"なりません","なりません"},
    {"なりませんでした","なりませんでした"},
    {"なりましたか","なりましたか"},
    {"なっています","なっています"},
    {"なっております","なっております"},
    {"なってきました","なってきました"},
    {"なってしまいました","なってしまいました"},
    {"ならないようにします","ならないようにします"},
    {"ならないようにしてください","ならないようにしてください"},
    {"してほしいです","してほしいです"},
    {"してください","してください"},
    {"していただけますか","していただけますか"},
    {"したいです","したいです"},
    {"しておきます","しておきます"},
    {"してみます","してみます"},
    {"てもよいです","てもよいです"},
    {"てもかまいません","ても構いません"},
    {"てもだいじょうぶです","ても大丈夫です"},
};
// Causal, contrastive and conditional business clauses after native
// nominal, terminal adjective, or independently confirmed -ku forms.
// Each family retains its own inflection witness. Both the connector and
// action must be present in physical input; do not infer a cause or fact.
inline constexpr Phrase kNativeNominalContinuationHeads[]={
    // The topical or relational particle and following action are both typed.
    // The existing independent nominal witness remains mandatory.
    {"について","について"},{"については","については"},
    {"にかんして","に関して"},{"にかんしては","に関しては"},
    {"のけんで","の件で"},{"のけんについて","の件について"},
    {"にたいして","に対して"},{"にたいしては","に対しては"},
    {"にもとづいて","に基づいて"},{"にもとづき","に基づき"},
    {"にともない","に伴い"},{"にともなって","に伴って"},
    {"にあわせて","に合わせて"},{"とあわせて","と合わせて"},
    {"のかくにんご","の確認後"},{"のへんこうご","の変更後"},
    {"のまえに","の前に"},{"のあとで","の後で"},

    {"ですので","ですので"},{"ですから","ですから"},{"ですが","ですが"},
    {"でしたので","でしたので"},{"でしたが","でしたが"},
    {"ではないので","ではないので"},{"ではなかったので","ではなかったので"},
    {"ではありませんので","ではありませんので"},{"ではありませんでしたので","ではありませんでしたので"},
    {"なら","なら"},{"のばあいは","の場合は"},
    {"でしたら","でしたら"},{"であれば","であれば"},{"でなければ","でなければ"},{"ではなければ","ではなければ"},
};
inline constexpr Phrase kNativeAdjectiveContinuationHeads[]={
    {"ので","ので"},{"から","から"},{"が","が"},{"けれども","けれども"},
    {"ときは","時は"},{"ばあいは","場合は"},
    {"ですので","ですので"},{"ですから","ですから"},{"ですが","ですが"},
    {"なら","なら"},{"のであれば","のであれば"},
};
inline constexpr Phrase kNativeAdjectiveKuContinuationHeads[]={
    {"ないので","ないので"},{"なかったので","なかったので"},
    {"ないから","ないから"},{"なかったから","なかったから"},
    {"なったので","なったので"},{"なっているので","なっているので"},
    {"ありませんので","ありませんので"},{"ありませんでしたので","ありませんでしたので"},
    {"なりましたので","なりましたので"},
    {"ないばあいは","ない場合は"},{"なったばあいは","なった場合は"},
    {"なければ","なければ"},{"なかったら","なかったら"},{"ないなら","ないなら"},
    {"なれば","なれば"},{"なったら","なったら"},
};
template <size_t N>
inline std::string NativePredicateContinuationTail(View key,const Phrase (&heads)[N]){
  std::optional<std::string> found;
  for(const auto& h:heads){
    if(!key.starts_with(h.reading))continue;
    const View tail=key.substr(h.reading.size());
    const auto ending=NativeContinuationAction(tail);
    if(ending.empty())continue;
    std::string value(h.surface);value+=ending;
    if(found&&*found!=value)return {};
    found=std::move(value);
  }
  return found?std::move(*found):std::string{};
}
inline std::string NativePredicateSurface(View key,NativePredicateTail type){
  if(type==NativePredicateTail::kNominal){
    for(const auto& e:kNativeNominalEndings)if(e.reading==key)return std::string(e.surface);
    auto continuation=NativePredicateContinuationTail(key,kNativeNominalContinuationHeads);
    return continuation.empty()?NativeEvidenceActionTail(key,kEvidenceNominalPrefixes):continuation;
  }else if(type==NativePredicateTail::kAdjective){
    for(const auto& e:kNativeAdjectiveEndings)if(e.reading==key)return std::string(e.surface);
    auto continuation=NativePredicateContinuationTail(key,kNativeAdjectiveContinuationHeads);
    return continuation.empty()?NativeEvidenceActionTail(key,kEvidenceTerminalPrefixes):continuation;
  }else if(type==NativePredicateTail::kAdjectiveKu){
    for(const auto& e:kNativeAdjectiveKuEndings)if(e.reading==key)return std::string(e.surface);
    auto continuation=NativePredicateContinuationTail(key,kNativeAdjectiveKuContinuationHeads);
    return continuation.empty()?NativeEvidenceActionTail(key,kEvidenceAdjectiveKuPrefixes):continuation;
  }
  return {};
}
struct ActionStemWitness {View reading,value;bool honorific=false;};
inline std::optional<ActionStemWitness> ProductiveActionStem(
    View key,View value,View previous_key={},View previous_value={}){
  if(!Hiragana(key)||value.empty())return std::nullopt;
  bool honorific=false;
  if((key.starts_with("ご")||key.starts_with("お"))&&value.size()>3&&HonorificMarker(key.substr(0,3),value.substr(0,3))){
    if(!previous_key.empty())return std::nullopt;
    key.remove_prefix(3);value.remove_prefix(3);honorific=true;
  }else if(!previous_key.empty()){
    if(!HonorificMarker(previous_key,previous_value))return std::nullopt;
    honorific=true;
  }
  if(key.size()<9||key.size()>27||value.empty())return std::nullopt;
  return ActionStemWitness{key,value,honorific};
}
inline std::optional<Repair> Find(View reading,View raw,bool grammar_tail=false,bool honorific_tail=false,bool native_te_tail=false,bool native_polite_tail=false,bool native_negative_tail=false,bool native_terminal_tail=false,bool native_past_tail=false,bool native_conditional_tail=false,NativePredicateTail native_predicate=NativePredicateTail::kNone) {
  const bool predicate=native_predicate!=NativePredicateTail::kNone;
  if(predicate&&(!grammar_tail||honorific_tail||native_te_tail||native_polite_tail||native_negative_tail||native_terminal_tail||native_past_tail||native_conditional_tail))return std::nullopt;
  if((native_te_tail)&&(!grammar_tail||honorific_tail))return std::nullopt;
  if((native_polite_tail||native_negative_tail||native_terminal_tail||native_past_tail||native_conditional_tail)&&
     (!grammar_tail||honorific_tail||native_te_tail||
      (static_cast<int>(native_polite_tail)+static_cast<int>(native_negative_tail)+
       static_cast<int>(native_terminal_tail)+static_cast<int>(native_past_tail)+static_cast<int>(native_conditional_tail)>1)))return std::nullopt;
  if(raw.size()<((native_polite_tail||predicate)?3:((native_te_tail||native_negative_tail||native_past_tail||native_conditional_tail)?4:6))||raw.size()>96||reading.size()>145||
     raw.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=View::npos)return std::nullopt;
  struct Run{size_t begin,end;};
  std::array<Run,2> runs{};
  size_t count=0,previous=0;
  for(size_t i=0;i<reading.size();){
    if(static_cast<unsigned char>(reading[i])>=128){++i;continue;}
    if(count==runs.size()||!Hiragana(reading.substr(previous,i-previous)))return std::nullopt;
    size_t end=i+1;
    while(end<reading.size()&&static_cast<unsigned char>(reading[end])<128)++end;
    if(end-i>2||!AllowedOnset(reading.substr(i,end-i)))return std::nullopt;
    runs[count++]={i,end};previous=end;i=end;
  }
  if(count==0||reading.size()<((native_polite_tail||predicate)?4:((native_te_tail||native_negative_tail||native_past_tail||native_conditional_tail)?7:10))||reading.size()-previous<3||
     !Hiragana(reading.substr(previous)))return std::nullopt;
  // Two missed vowels need a substantial complete phrase and separated
  // settled kana. Short words, adjacent fragments and partial input abstain.
  if(count==2&&((!grammar_tail&&(reading.size()<24||raw.size()<12))||
       (grammar_tail&&(reading.size()<15||raw.size()<9))||
       runs[1].begin-runs[0].end<6))
    return std::nullopt;
  std::array<std::vector<View>,2> choices;
  for(size_t i=0;i<count;++i){
    const auto literal=reading.substr(runs[i].begin,runs[i].end-runs[i].begin);
    for(const auto& unit:kRomanUnits){
      if(unit.roman.size()!=literal.size()+1||!unit.roman.starts_with(literal)||
         View("aiueo").find(unit.roman.back())==View::npos||
         (literal.size()==1&&unit.kana.size()!=3)||
         (literal.size()==2&&unit.kana.size()!=3&&unit.kana.size()!=6))continue;
      bool seen=false;for(View k:choices[i])seen|=k==unit.kana;
      if(!seen)choices[i].push_back(unit.kana);
    }
    if(choices[i].empty()||choices[i].size()>5)return std::nullopt;
  }
  if(count==1)choices[1].push_back({});
  std::optional<Repair> result;
  // At most 5x5 candidates; only the already-supported complete expressions
  // and unique canonical surfaces. Never use a guessed arbitrary dictionary.
  for(View a:choices[0])for(View b:choices[1]){
    std::string key(reading.substr(0,runs[0].begin));key+=a;
    if(count==2){
      key+=reading.substr(runs[0].end,runs[1].begin-runs[0].end);key+=b;
      key+=reading.substr(runs[1].end);
    }else key+=reading.substr(runs[0].end);
    auto surface=grammar_tail?(predicate?NativePredicateSurface(key,native_predicate):(native_conditional_tail?NativeConditionalTail(key):(native_past_tail?NativePastTail(key):(native_terminal_tail?NativeTerminalTail(key):(native_negative_tail?NativeNegativeTail(key):((native_polite_tail||predicate)?NativePoliteTail(key):(native_te_tail?NativeTeTail(key):(honorific_tail?HonorificTail(key):ProductiveTail(key))))))))):Surface(key);
    std::string preserved_head;
    if(surface.empty()){
      if(grammar_tail)continue;
      auto honorific=HonorificSurface(key,reading);
      if(!honorific)continue;
      surface=std::move(honorific->surface);
      preserved_head=honorific->head;
    }
    if(result&&(result->surface!=surface||result->preserved_head!=preserved_head))return std::nullopt;
    Repair found;found.surface=std::move(surface);found.onset_count=count;
    found.preserved_head=std::move(preserved_head);
    for(size_t i=0;i<count;++i)found.onsets[i]=std::string(reading.substr(runs[i].begin,runs[i].end-runs[i].begin));
    found.literal=found.onsets[0];result=std::move(found);
  }
  if(!result||!RawMatches(raw,reading))return std::nullopt;
  return result;
}

// Only called at a genuine native conversion-segment boundary. A clean
// settled Japanese prefix ending in an explicit particle stays verbatim in
// the native candidate, and the supported complete suffix is repaired alone.
// A unique exact physical Roman split must reproduce both parts.
inline std::optional<Repair> FindSuffixAtBoundary(View reading,View raw,size_t prefix_bytes){
  if(raw.size()<9||raw.size()>96||reading.size()>145||prefix_bytes<6||
     prefix_bytes>=reading.size()||raw.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=raw.npos)
    return std::nullopt;
  const View prefix=reading.substr(0,prefix_bytes),suffix=reading.substr(prefix_bytes);
  if(!Hiragana(prefix)||!(prefix.ends_with("を")||prefix.ends_with("に")||
      prefix.ends_with("で")||prefix.ends_with("へ")))return std::nullopt;
  bool has_literal=false;for(unsigned char c:suffix)has_literal|=c<128;
  if(!has_literal)return std::nullopt;
  const auto ends=RawEndpoints(raw,prefix);
  std::optional<Repair> result;
  for(size_t split=1;split+6<=raw.size();++split){
    if(!ends[split])continue;
    auto candidate=Find(suffix,raw.substr(split));
    if(!candidate)continue;
    // Even an equal surface with a different raw split is ambiguous.
    if(result)return std::nullopt;
    result=std::move(candidate);
  }
  return result;
}

// The prefix includes the entire verified native verbal-noun segment.
// It is retained verbatim. The tail may repair only physical omitted onsets;
// require the unique split and leave all unproved/partial input untouched.
inline std::optional<Repair> FindGrammarTailAtBoundary(View reading,View raw,size_t prefix_bytes,bool honorific_tail=false,bool native_te_tail=false,bool native_polite_tail=false,bool native_negative_tail=false,bool native_terminal_tail=false,bool native_past_tail=false,bool native_conditional_tail=false,NativePredicateTail native_predicate=NativePredicateTail::kNone){
  const bool predicate=native_predicate!=NativePredicateTail::kNone;
  if(raw.size()<((native_polite_tail||predicate)?5:((native_te_tail||native_negative_tail||native_past_tail||native_conditional_tail)?6:9))||raw.size()>96||reading.size()>145||prefix_bytes<((native_polite_tail||native_negative_tail||predicate)?3:((native_te_tail||native_terminal_tail||native_past_tail||native_conditional_tail)?6:9))||
     prefix_bytes>=reading.size()||raw.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=raw.npos)
    return std::nullopt;
  const View prefix=reading.substr(0,prefix_bytes),tail=reading.substr(prefix_bytes);
  if(!Hiragana(prefix)||(native_predicate==NativePredicateTail::kAdjectiveKu&&!prefix.ends_with("く"))||(native_te_tail&&(!prefix.ends_with("て")&&!prefix.ends_with("で")))||(native_past_tail&&(!prefix.ends_with("た")&&!prefix.ends_with("だ")))||(native_conditional_tail&&!prefix.ends_with("ば")))return std::nullopt;
  const auto ends=RawEndpoints(raw,prefix);
  std::optional<Repair> result;
  for(size_t split=1;split+((native_polite_tail||predicate)?3:((native_te_tail||native_negative_tail||native_past_tail||native_conditional_tail)?4:6))<=raw.size();++split){
    if(!ends[split])continue;
    auto found=Find(tail,raw.substr(split),true,honorific_tail,native_te_tail,native_polite_tail,native_negative_tail,native_terminal_tail,native_past_tail,native_conditional_tail,native_predicate);
    if(!found)continue;
    if(result)return std::nullopt;
    result=std::move(found);
  }
  return result;
}
}  // namespace mozc::engine::rekey_mixed
#endif
