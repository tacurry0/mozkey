// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#define MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace mozc::gui::assist::structured_notes {
using View=std::string_view;
struct Section {View title;std::array<View,5> labels;};
inline constexpr std::array<Section,7> kReport={{
  {"日時",{"日時","日付","実施日時","",""}},
  {"対象",{"対象","対象機器","対象範囲","対象環境",""}},
  {"実施内容",{"実施内容","作業内容","対応内容","作業",""}},
  {"結果",{"結果","確認結果","検証結果","完了内容",""}},
  {"課題・影響",{"課題","影響","問題","課題・影響","残課題"}},
  {"次の対応",{"次の対応","次回対応","今後の対応","予定","次の作業"}},
  {"補足",{"補足","参考","備考","メモ",""}}
}};
inline constexpr std::array<Section,7> kMinutes={{
  {"日時",{"日時","日付","開催日時","",""}},
  {"参加者",{"参加者","出席者","出席","",""}},
  {"議題",{"議題","テーマ","議事","",""}},
  {"確認・共有事項",{"確認事項","共有事項","確認・共有事項","報告","内容"}},
  {"決定事項",{"決定事項","決定","結論","",""}},
  {"対応事項",{"対応事項","次の対応","宿題","TODO","アクション"}},
  {"補足",{"補足","参考","備考","メモ",""}}
}};
// Only reorder expressly labeled notes. Never infer a date, decision,
// assignee, outcome, or action from free prose. Non-empty continuation lines
// must have an explicit indentation or bullet; unknown standalone labels fail.
inline std::optional<std::string> Format(View input,bool minutes) {
  if(input.empty()||input.size()>32768)return std::nullopt;
  const auto& sections=minutes?kMinutes:kReport;
  std::array<std::vector<std::string>,7> rows;
  int current=-1;size_t count=0,lines=0;
  auto nonblank=[](View s){while(s.starts_with(" ")||s.starts_with("\t"))s.remove_prefix(1);return !s.empty();};
  while(!input.empty()){
    if(++lines>1000)return std::nullopt;
    const size_t e=input.find('\n');View line=input.substr(0,e);
    if(e==View::npos)input={};else input.remove_prefix(e+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(!nonblank(line))continue;
    View marker=line;
    if(marker.starts_with("■"))marker.remove_prefix(View("■").size());
    if(marker.starts_with("【")){
      const size_t end=marker.find("】");
      if(end!=View::npos){
        // Match the entire bracketed heading. Preserve bytes of its payload.
        View label=marker.substr(View("【").size(),end-View("【").size());
        int found=-1;
        for(size_t i=0;i<sections.size();++i)for(View known:sections[i].labels)
          if(!known.empty()&&known==label)found=static_cast<int>(i);
        if(found>=0){
          current=found;View payload=marker.substr(end+View("】").size());
          if(payload.starts_with("："))payload.remove_prefix(View("：").size());
          else if(payload.starts_with(":"))payload.remove_prefix(1);
          if(payload.starts_with(" "))payload.remove_prefix(1);
          if(nonblank(payload)){rows[current].emplace_back(payload);++count;}
          continue;
        }
        return std::nullopt;
      }
    }
    int found=-1;size_t delim=0;
    for(size_t i=0;i<sections.size();++i)for(View label:sections[i].labels){
      if(label.empty()||!marker.starts_with(label))continue;
      View tail=marker.substr(label.size());
      if(tail.starts_with("：")){found=static_cast<int>(i);delim=label.size()+View("：").size();}
      else if(tail.starts_with(":")){found=static_cast<int>(i);delim=label.size()+1;}
    }
    if(found>=0){
      current=found;View payload=marker.substr(delim);
      if(payload.starts_with(" "))payload.remove_prefix(1);
      if(nonblank(payload)){rows[current].emplace_back(payload);++count;}
      continue;
    }
    if(current<0||!(line.starts_with(" ")||line.starts_with("\t")||
       line.starts_with("・")||line.starts_with("　")))return std::nullopt;
    rows[current].emplace_back(line);++count;
  }
  if(count<2)return std::nullopt;
  size_t groups=0;std::string result;
  for(size_t i=0;i<rows.size();++i){
    if(rows[i].empty())continue;
    ++groups;if(!result.empty())result+="\n\n";
    result+="■ ";result+=sections[i].title;
    for(const auto& row:rows[i]){result+='\n';result+=row;}
  }
  if(groups<2||result.size()>32768)return std::nullopt;
  return result;
}
}  // namespace mozc::gui::assist::structured_notes
#endif
