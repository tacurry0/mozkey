// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#define MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#include <array>
#include <initializer_list>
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
// Explicit business chat reply templates. The user supplies the facts in
// labeled fields; the renderer only adds conventional polite phrasing.
// Each value is copied exactly once, including dates, names and identifiers.
enum class ReplyField { kKind,kRecipient,kPreferred,kAvailable,kAttendee,kReceived,kSubject,kResult,kNext,kRequest,kDeadline,kNote };
inline constexpr std::array<View,12> kReplyLabels={
  "種類","宛名","第一希望","調整可能","同席","受領物","確認対象","確認結果","次の対応","依頼事項","期限","補足"
};
inline std::optional<View> QuickReplyTemplate(View kind) {
  if(kind=="日程")return "種類：日程\n第一希望：";
  if(kind=="受領")return "種類：受領\n受領物：";
  if(kind=="確認")return "種類：確認\n確認対象：\n確認結果：";
  if(kind=="依頼")return "種類：依頼\n依頼事項：";
  return std::nullopt;
}
inline bool ReplyFragment(View value) {
  if(value.empty()||value.size()>320)return false;
  for(View ending:{"。","！","？","!","?","です","ます","でした","ました","ません","ください","でしょうか","お願いいたします"})
    if(value.ends_with(ending))return false;
  return true;
}
inline std::optional<std::array<std::string,3>> QuickReply(View source) {
  if(source.empty()||source.size()>8192)return std::nullopt;
  std::array<std::string,12> data;
  std::array<bool,12> seen{};
  size_t lines=0;
  while(!source.empty()){
    if(++lines>20)return std::nullopt;
    const size_t end=source.find('\n');
    View line=source.substr(0,end);
    if(end==View::npos)source={};else source.remove_prefix(end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line.empty())continue;
    // Ignore blank separator lines only; no implicit continuation or
    // unknown labels. Values are not normalized or interpreted.
    int field=-1;View payload;
    for(size_t i=0;i<data.size();++i){
      View label=kReplyLabels[i];
      if(!line.starts_with(label))continue;
      View tail=line.substr(label.size());
      if(tail.starts_with("：")){field=static_cast<int>(i);payload=tail.substr(View("：").size());}
      else if(tail.starts_with(":")){field=static_cast<int>(i);payload=tail.substr(1);}
    }
    if(field<0||seen[field])return std::nullopt;
    if(payload.starts_with(" "))payload.remove_prefix(1);
    if(payload.empty()||payload.size()>1024||payload.find('\t')!=payload.npos||payload.find('\r')!=payload.npos)return std::nullopt;
    View rest=payload;
    while(rest.starts_with(" ")||rest.starts_with("　"))rest.remove_prefix(rest.starts_with(" ")?1:View("　").size());
    if(rest.empty())return std::nullopt;
    seen[field]=true;data[field]=std::string(payload);
  }
  auto get=[&](ReplyField f)->const std::string& {return data[static_cast<size_t>(f)];};
  auto has=[&](ReplyField f){return seen[static_cast<size_t>(f)];};
  const std::string& kind=get(ReplyField::kKind);
  unsigned mask=0;auto bit=[](ReplyField f){return 1u<<static_cast<unsigned>(f);};
  for(size_t i=0;i<seen.size();++i)if(seen[i])mask|=1u<<i;
  unsigned allowed=bit(ReplyField::kKind)|bit(ReplyField::kRecipient)|bit(ReplyField::kNote);
  auto allow=[&](std::initializer_list<ReplyField> fs){for(auto f:fs)allowed|=bit(f);};
  if(kind=="日程"){
    allow({ReplyField::kPreferred,ReplyField::kAvailable,ReplyField::kAttendee});
    if(!has(ReplyField::kPreferred)||!ReplyFragment(get(ReplyField::kPreferred)))return std::nullopt;
    for(auto f:{ReplyField::kAvailable,ReplyField::kAttendee})if(has(f)&&!ReplyFragment(get(f)))return std::nullopt;
  }else if(kind=="受領"){
    allow({ReplyField::kReceived,ReplyField::kNext});
    if(!has(ReplyField::kReceived)||!ReplyFragment(get(ReplyField::kReceived)))return std::nullopt;
  }else if(kind=="確認"){
    allow({ReplyField::kSubject,ReplyField::kResult,ReplyField::kNext});
    if(!has(ReplyField::kSubject)||!has(ReplyField::kResult)||!ReplyFragment(get(ReplyField::kSubject)))return std::nullopt;
  }else if(kind=="依頼"){
    allow({ReplyField::kRequest,ReplyField::kDeadline});
    if(!has(ReplyField::kRequest))return std::nullopt;
  }else return std::nullopt;
  if(mask&~allowed)return std::nullopt;
  std::array<std::string,3> result;
  for(size_t i=0;i<result.size();++i){
    auto& out=result[i];
    const bool soft=i==1,brief=i==2;
    auto row=[&](View text){if(!out.empty())out+='\n';out+=text;};
    auto fill=[&](View before,ReplyField field,View after){
      if(!has(field))return;
      std::string line(before);line+=get(field);line+=after;row(line);
    };
    if(has(ReplyField::kRecipient))row(get(ReplyField::kRecipient));
    if(kind=="日程"){
      row(brief?"ご連絡ありがとうございます。":soft?"日程のご調整ありがとうございます。":"ご連絡ありがとうございます。");
      fill(brief?"":soft?"可能でしたら、":"第一希望は",ReplyField::kPreferred,brief?"を希望します。":soft?"でお願いできますと幸いです。":"です。");
      fill("",ReplyField::kAvailable,brief?"でも大丈夫です。":"でも調整可能です。");
      fill("",ReplyField::kAttendee,brief?"の同席もお願いします。":soft?"も同席させていただけますと幸いです。":"も同席させていただけますでしょうか。");
    }else if(kind=="受領"){
      row(soft?"お送りいただきありがとうございます。":"ご連絡ありがとうございます。");
      fill("",ReplyField::kReceived,brief?"を受け取りました。":"を受領いたしました。");
      if(has(ReplyField::kNext))row(get(ReplyField::kNext));
    }else if(kind=="確認"){
      fill(brief?"確認対象：":"",ReplyField::kSubject,brief?"":"について、確認状況です。");
      fill(soft?"確認結果は以下のとおりです。\n":"確認結果：",ReplyField::kResult,"");
      if(has(ReplyField::kNext))row(get(ReplyField::kNext));
    }else{
      row(brief?"お願いがあります。":soft?"お手数をおかけしますが、以下の件についてお願いできますと幸いです。":"以下の件について、お願いできますでしょうか。");
      row(get(ReplyField::kRequest));
      fill("期限：",ReplyField::kDeadline,"");
    }
    if(has(ReplyField::kNote))row(get(ReplyField::kNote));
    row(brief?"よろしくお願いします。":soft?"どうぞよろしくお願いいたします。":"よろしくお願いいたします。");
    if(out.size()>16384)return std::nullopt;
  }
  return result;
}

// A task register from explicit labels. One 課題 line starts each block;
// no inferred assignee, deadline, status, or completion. Empty optional
// fields stay empty, duplicate labels and unknown lines fail the whole input.
// TSV is intended for preformatted text cells, not an executable formula.
inline constexpr std::array<View,6> kTaskLabels={
  "課題","担当","期限","状態","対応","補足"
};
struct TaskRegister {
  std::vector<std::array<std::string,6>> rows;
  std::string tsv;
  std::string summary;
};
inline bool TaskCellSafe(View cell) {
  if(cell.empty()||cell.size()>1024)return false;
  for(unsigned char c:cell)if(c<0x20||c==0x7f)return false;
  // Quotes can change tab-paste interpretation. Refuse a cell which could
  // be interpreted as a formula after leading spaces, fullwidth spaces,
  // or Unicode normalization. The Qt caller also checks NFKC text.
  View head=cell;
  while(head.starts_with(" ")||head.starts_with("　"))
    head.remove_prefix(head.starts_with(" ")?1:View("　").size());
  if(head.empty())return false;
  for(View prefix:{"=","+","-","@","'","\"", "＝","＋","－","＠","＇","＂"})
    if(head.starts_with(prefix))return false;
  return true;
}
inline std::optional<TaskRegister> BuildTaskRegister(View source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  TaskRegister result;
  std::array<bool,6> seen{};
  size_t lines=0;
  while(!source.empty()){
    if(++lines>1000)return std::nullopt;
    const size_t end=source.find('\n');
    View line=source.substr(0,end);
    if(end==View::npos)source={};else source.remove_prefix(end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line.empty())continue;
    int field=-1;View value;
    for(size_t i=0;i<kTaskLabels.size();++i){
      View label=kTaskLabels[i];
      if(!line.starts_with(label))continue;
      View tail=line.substr(label.size());
      if(tail.starts_with("：")){field=static_cast<int>(i);value=tail.substr(View("：").size());}
      else if(tail.starts_with(":")){field=static_cast<int>(i);value=tail.substr(1);}
    }
    if(field<0)return std::nullopt;
    if(value.starts_with(" "))value.remove_prefix(1);
    if(!TaskCellSafe(value))return std::nullopt;
    if(field==0){
      if(result.rows.size()>=100)return std::nullopt;
      result.rows.emplace_back();seen.fill(false);
    }else if(result.rows.empty()||seen[field])return std::nullopt;
    seen[field]=true;
    result.rows.back()[field]=std::string(value);
  }
  if(result.rows.empty())return std::nullopt;
  for(size_t i=0;i<kTaskLabels.size();++i){
    if(i)result.tsv+='\t';
    result.tsv+=kTaskLabels[i];
  }
  for(size_t n=0;n<result.rows.size();++n){
    const auto& row=result.rows[n];
    result.tsv+='\n';
    if(n)result.summary+="\n\n";
    result.summary+="■ "+row[0];
    for(size_t i=0;i<row.size();++i){
      if(i)result.tsv+='\t';
      result.tsv+=row[i];
      if(i&&!row[i].empty()){
        result.summary+='\n';
        result.summary+=kTaskLabels[i];
        result.summary+="：";
        result.summary+=row[i];
      }
    }
  }
  if(result.tsv.size()>32768||result.summary.size()>32768)return std::nullopt;
  return result;
}
// A distinct verification register, not a task tracker. A test case may
// have repeated names across targets/conditions; never merge them. All
// results and judgements must be supplied by the user.
inline constexpr std::array<View,9> kVerificationLabels={
  "検証項目","対象","検証条件","期待結果","実際の結果","判定","根拠","次の対応","備考"
};
struct VerificationRegister {
  std::vector<std::array<std::string,9>> rows;
  std::string tsv,summary;
  // Explicit pass, fail, not run, check, hold, not entered.
  std::array<size_t,6> counts{};
  size_t judged_without_result=0,judged_without_evidence=0,missing_expected=0;
};
inline std::optional<VerificationRegister> BuildVerificationRegister(View source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  VerificationRegister result;
  std::array<bool,9> seen{};
  size_t lines=0;
  while(!source.empty()){
    if(++lines>1000)return std::nullopt;
    const size_t end=source.find('\n');
    View line=source.substr(0,end);
    if(end==View::npos)source={};else source.remove_prefix(end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line.empty())continue;
    int field=-1;View value;
    for(size_t i=0;i<kVerificationLabels.size();++i){
      const auto name=kVerificationLabels[i];if(!line.starts_with(name))continue;
      const auto tail=line.substr(name.size());
      if(tail.starts_with("：")){field=static_cast<int>(i);value=tail.substr(View("：").size());}
      else if(tail.starts_with(":")){field=static_cast<int>(i);value=tail.substr(1);}
    }
    if(field<0)return std::nullopt;
    if(value.starts_with(" "))value.remove_prefix(1);
    // Blank omitted fields remain distinguishable from actual values.
    if(!TaskCellSafe(value))return std::nullopt;
    if(field==0){
      if(result.rows.size()>=100)return std::nullopt;
      result.rows.emplace_back();seen.fill(false);
    }else if(result.rows.empty()||seen[field])return std::nullopt;
    seen[field]=true;result.rows.back()[field]=std::string(value);
  }
  if(result.rows.empty())return std::nullopt;
  result.tsv="No.";
  std::string details;
  for(const auto label:kVerificationLabels){result.tsv+='\t';result.tsv+=label;}
  for(size_t n=0;n<result.rows.size();++n){
    const auto& row=result.rows[n];
    const auto& verdict=row[5];
    size_t category=5;
    if(verdict=="合格"||verdict=="OK")category=0;
    else if(verdict=="不合格"||verdict=="NG")category=1;
    else if(verdict=="未実施")category=2;
    else if(verdict=="要確認")category=3;
    else if(verdict=="保留")category=4;
    else if(!verdict.empty())return std::nullopt;
    ++result.counts[category];
    if(row[3].empty())++result.missing_expected;
    if(category<=1&&row[4].empty())++result.judged_without_result;
    if(category<=1&&row[6].empty())++result.judged_without_evidence;
    const auto number=std::to_string(n+1);
    result.tsv+='\n';result.tsv+=number;
    details+="\n\n■ "+number+" "+row[0];
    for(size_t i=0;i<row.size();++i){
      result.tsv+='\t';result.tsv+=row[i];
      if(i>=1&&(!row[i].empty()||i==5)){
        details+='\n';details+=kVerificationLabels[i];details+="：";
        details+=row[i].empty()?"未記入":row[i];
      }
    }
  }
  result.summary="検証結果（入力された判定の集計）\n対象："+std::to_string(result.rows.size())+"件";
  constexpr std::array<View,6> counts={"合格・OK","不合格・NG","未実施","要確認","保留","判定未記入"};
  for(size_t i=0;i<counts.size();++i){
    result.summary+=" / ";result.summary+=counts[i];result.summary+=" "+std::to_string(result.counts[i])+"件";
  }
  result.summary+="\n期待結果の未記入 "+std::to_string(result.missing_expected)+"件";
  result.summary+=" / 合格・不合格判定あり、実際の結果未記入 "+std::to_string(result.judged_without_result)+"件";
  result.summary+=" / 同、根拠未記入 "+std::to_string(result.judged_without_evidence)+"件";
  result.summary+="\n※ 判定は入力値の集計です。原文の検証内容・合否の妥当性は判定しません。";
  result.summary+=details;
  if(result.tsv.size()>32768||result.summary.size()>32768)return std::nullopt;
  return result;
}
}  // namespace mozc::gui::assist::structured_notes
#endif
