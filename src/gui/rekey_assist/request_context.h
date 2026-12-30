// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_REQUEST_CONTEXT_H_
#define MOZC_GUI_REKEY_ASSIST_REQUEST_CONTEXT_H_

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace mozc::gui::assist {
namespace request_context {
using Variants = std::array<std::string, 3>;
using std::string_view;

inline bool Ends(string_view str, string_view end) {
  return str.size() >= end.size() && str.substr(str.size()-end.size()) == end;
}
inline size_t SpaceSuffix(string_view str) {
  size_t n = 0;
  while (!str.empty()) {
    size_t width = 0;
    if (Ends(str," ") || Ends(str,"\t") || Ends(str,"\r")) width=1;
    else if (Ends(str,"　")) width=3;
    if (!width) break;
    n += width;
    str.remove_suffix(width);
  }
  return n;
}
inline bool Boundary(string_view prefix) {
  if (prefix.empty() || SpaceSuffix(prefix)) return true;
  for (string_view tail : {"を","の","に","へ","は","も","で","から","まで",
                           "より","について","として","および","、",",","：",":","】","）",")"}) {
    if (Ends(prefix,tail)) return true;
  }
  return false;
}
struct Action {
  string_view core;
  bool honorific;
};
inline constexpr Action kActions[] = {
  {"確認",true},{"検討",true},{"対応",true},{"返信",true},{"連絡",true},
  {"調整",true},{"回答",true},{"提出",true},{"送付",true},{"報告",true},
  {"承認",true},{"手配",true},{"記入",true},{"入力",true},{"案内",true},
  {"登録",true},{"修正",true},{"再確認",true},{"再送",true},
  {"共有",false},{"変更",false},{"更新",false},{"設定",false},
  {"設定変更",false},{"再設定",false},{"再起動",false},{"接続",false},
  {"再接続",false},{"切断",false},{"保存",false},{"取得",false},
  {"追加",false},{"削除",false},{"追記",false},{"実施",false},{"調査",false},
  {"確認作業",false},{"インストール",false},{"アンインストール",false},
  {"バックアップ",false},{"リストア",false},{"エクスポート",false},{"インポート",false},
};

inline std::optional<Variants> Sentence(string_view original) {
  const size_t space=SpaceSuffix(original);
  string_view str=original.substr(0,original.size()-space);
  const string_view trailing=original.substr(str.size());
  size_t lead=0;
  while (lead<str.size()) {
    const auto rest=str.substr(lead);
    if (rest.starts_with(" ") || rest.starts_with("\t")) ++lead;
    else if(rest.starts_with("　")) lead+=3;
    else break;
  }
  const auto text=str.substr(lead);
  if(text=="よろしくお願いします" || text=="よろしくお願い致します") {
    Variants v={"よろしくお願いいたします。","どうぞよろしくお願いいたします。","何卒よろしくお願い申し上げます。"};
    for(auto& x:v)x=std::string(str.substr(0,lead))+x+std::string(trailing);
    return v;
  }
  // Match only a named action plus an explicit affirmative request at the
  // sentence boundary. Never use a fuzzy edit, change an object, or alter tense.
  size_t best=0;
  Action selected{};
  string_view prefix;
  for (const auto& a : kActions) {
    for (bool honor : {false,true}) {
      if (honor && !a.honorific) continue;
      const std::string noun=(honor?"ご":"")+std::string(a.core);
      for (string_view tail : {"をお願いします","お願いします","をお願い致します","お願い致します",
            "をお願いしたいです","をお願いできますか","してください","して下さい",
            "していただけますか","してもらえますか","してほしいです",
            "ください","下さい","いただけますか","いただけませんか"}) {
        const bool short_honor=(tail=="ください" || tail=="下さい" ||
          tail=="いただけますか" || tail=="いただけませんか");
        if(short_honor && !honor)continue;
        const std::string suffix=noun+std::string(tail);
        if(suffix.size()<=best || !Ends(str,suffix))continue;
        auto p=str.substr(0,str.size()-suffix.size());
        if(!Boundary(p))continue;
        best=suffix.size();selected=a;prefix=p;
      }
    }
  }
  if(!best)return std::nullopt;
  // Object particle + nominal request would double the を particle. Choose a
  // verbal request there. Preserve all of the original object and spacing.
  const string_view visible=prefix.substr(0,prefix.size()-SpaceSuffix(prefix));
  const bool object=Ends(visible,"を");
  const bool nominal=Ends(visible,"の");
  const std::string action=(selected.honorific?"ご":"")+std::string(selected.core);
  const std::string verb=action+(selected.honorific?"":"して");
  Variants out;
  out[0]=object ? verb+"ください。" : action+"をお願いいたします。";
  // ご<行為>ください and <行為>してください are valid different forms.
  out[1]=nominal ? action+"をお願いできれば幸いです。" : verb+"いただけますと幸いです。";
  out[2]=(!object && selected.honorific)
    ? action+"のほど、よろしくお願いいたします。"
    : (nominal ? action+"をお願い申し上げます。" : verb+"くださいますようお願いいたします。");
  // Retain the established short, standalone alternative.
  if(visible.empty() && selected.honorific)out[1]="お手数ですが、"+out[1];
  for(auto& x:out)x=std::string(prefix)+x+std::string(trailing);
  return out;
}

inline std::optional<Variants> Rewrite(string_view source) {
  if(source.empty() || source.size()>32768)return std::nullopt;
  // Quoted/reported wording belongs to another speaker; do not rewrite it.
  for(string_view needle:{"「","」","『","』","“","”","\"","と言われ","と言った","と伝えた","と書かれ","と書いた"}) {
    if(source.find(needle)!=string_view::npos)return std::nullopt;
  }
  Variants out;
  size_t pos=0, changes=0, sentences=0;
  string_view last_delimiter;
  while(pos<source.size()) {
    if(++sentences>512)return std::nullopt;
    size_t end=source.size();string_view delimiter;
    for(string_view token:{"。","！","？","!","?","\n"}) {
      const auto found=source.find(token,pos);
      if(found<end){end=found;delimiter=token;}
    }
    auto sentence=source.substr(pos,end-pos);
    auto options=Sentence(sentence);
    // An incomplete trailing prose fragment on the same line may mean the
    // request itself is quoted or still being edited. Fail closed.
    if(!options && end==source.size() && changes>0 &&
       !sentence.empty() && SpaceSuffix(sentence)!=sentence.size() && last_delimiter!="\n")
      return std::nullopt;
    if(options) {
      ++changes;
      for(size_t i=0;i<out.size();++i){
        out[i]+=(*options)[i];
        if(delimiter=="\n")out[i]+="\n";
      }
    } else {
      for(auto& x:out){x.append(sentence);x.append(delimiter);}
    }
    if(end==source.size())break;
    last_delimiter=delimiter;
    pos=end+delimiter.size();
  }
  if(!changes)return std::nullopt;
  for(const auto& x:out)if(x.size()>49152)return std::nullopt;
  return out;
}
}  // namespace request_context
}  // namespace mozc::gui::assist
#endif
