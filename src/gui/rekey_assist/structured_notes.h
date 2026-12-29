// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#define MOZC_GUI_REKEY_ASSIST_STRUCTURED_NOTES_H_
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <tuple>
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
inline constexpr View ChangeItemTemplate() {
  return "変更項目：\n対象：\n変更前：\n変更後：\n実施手順：\n確認方法：\n期待結果：\n切戻し手順：\n切戻し確認：\n備考：";
}
inline std::optional<View> StructuredMemoTemplate(View task) {
  if(task=="incident-report")return "件名：\n時刻系：\n発生時刻：\n検知時刻：\n対象範囲：\n影響：\n現在の状態：\n暫定対応：\n原因：\n復旧時刻：\n復旧確認：\n対応担当：\n次回連絡：\n【時系列】\n時刻\t種別\t記録\n";
  if(task=="work-report")return "日時：\n対象：\n作業内容：\n結果：\n課題・影響：\n次の対応：\n補足：";
  if(task=="change-work-plan")return "作業名：\n予定日時：\n対象範囲：\n担当：\n影響：\n実施条件：\n中止条件：\n連絡方法：\n\n変更項目：\n対象：\n変更前：\n変更後：\n実施手順：\n確認方法：\n期待結果：\n切戻し手順：\n切戻し確認：\n備考：";
  if(task=="meeting-followup")return "日時：\n議題：\n【決定事項】\n\n対応事項：\n  担当：\n  期限：\n  状態：\n  対応：\n  補足：";
  if(task=="meeting-notes")return "日時：\n参加者：\n議題：\n確認・共有事項：\n決定事項：\n対応事項：\n補足：";
  if(task=="task-dependencies")return "ID\t作業\t担当\t状態\t前提ID\n";
  if(task=="task-register")return "課題：\n担当：\n期限：\n状態：\n対応：\n補足：";
  if(task=="verification-register")return "検証項目：\n対象：\n検証条件：\n期待結果：\n実際の結果：\n判定：\n根拠：\n次の対応：\n備考：";
  // Input scaffolds, never example records or fabricated dates/values.
  // For Excel sections leave the table slots empty for whole-table paste.
  if(task=="table-evidence-values")return "【対象表】\nキー列：\n【資料：】\nキー列：\n比較列：\t\n【資料：】\nキー列：\n比較列：\t\n";
  if(task=="table-evidence-coverage")return "【対象表】\nキー列：\n【資料：】\nキー列：\n【資料：】\nキー列：\n";
  if(task=="table-snapshot-history")return "キー列：\n追跡列：\n【時点：】\n【時点：】\n【時点：】\n";
  if(task=="table-network-identity")return "セグメント\tホスト名\tIPv4\tMAC\n";
  if(task=="table-message-drafts")return "【テンプレート】\n\n【データ】\n";
  if(task=="table-deployment-review")return "【対象】\n範囲\t端末\t更新ID\n\n【実績】\n範囲\t端末\t更新ID\t状態\n";
  if(task=="table-membership-review")return "【前回】\n範囲\tグループ\tメンバー\t収録状態\n\n【今回】\n範囲\tグループ\tメンバー\t収録状態\n";
  if(task=="table-capacity-review")return "対象\t前回使用量\t今回使用量\t総容量\n";
  if(task=="table-ipv4-ranges")return "IP列：\n範囲：\t\n【表】\n";
  if(task=="table-sort-select")return "出力列：\n並べ替え：\t文字\t昇順\n【表】\n";
  if(task=="table-filter")return "条件結合：すべて\n条件：\t一致\t\n【表】\n";
  if(task=="table-backup-freshness")return "基準時刻：\n範囲\t対象\t最終成功時刻\t許容間隔分\n";
  if(task=="table-duration")return "分類列：\n開始列：\n終了列：\n";
  if(task=="table-numeric-change")return "分類列：\n前回列：\n今回列：\n";
  if(task=="table-numeric-rollup")return "分類列：\n数値列：\n";
  if(task=="table-cross-count")return "行集計列：\n列集計列：\n";
  if(task=="table-value-audit")return "集計列：\n";
  if(task=="table-change-verification")return "範囲\t項目\t変更前\t予定値\t実績値\n";
  if(task=="table-compare"||task=="table-change-plan")return "照合列：\n【前回】\n\n【今回】\n";
  if(task=="reference-table-join")return "照合列：\n【元表】\n\n【参照表】\n";
  if(task=="task-compare"||task=="verification-compare")return "【前回】\n\n【今回】\n";
  if(task=="task-scope")return "抽出担当：\n課題：\n担当：\n期限：\n状態：\n対応：\n補足：";
  if(task=="task-progress")return "課題：\n担当：\n期限：\n状態：\n対応：\n補足：";
  if(task=="task-deadline-extract"||task=="task-reference-date")
    return "基準日：\n課題：\n担当：\n期限：\n状態：\n対応：\n補足：";
  if(task=="verification-extract")
    return "抽出対象：\n検証項目：\n対象：\n検証条件：\n期待結果：\n実際の結果：\n判定：\n根拠：\n次の対応：\n備考：";
  if(task=="verification-target"||task=="verification-handoff")
    return "検証項目：\n対象：\n検証条件：\n期待結果：\n実際の結果：\n判定：\n根拠：\n次の対応：\n備考：";
  return std::nullopt;
}
inline bool RegisterMemoTask(View task) {
  return task=="task-register"||task=="verification-register";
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
// Read-only handoff grouped by the exact entered owner, retaining each
// original task number and all entered details. Only expressly completed
// states are excluded; ambiguous, canceled or empty states remain visible.
struct TaskHandoff {std::string text;size_t pending=0,completed=0,missing_owner=0,missing_due=0,missing_status=0;};
inline std::optional<TaskHandoff> TaskHandoffReport(const TaskRegister& source) {
  struct Group {std::string owner;std::vector<size_t> indices;};
  std::vector<Group> groups;
  TaskHandoff result;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];
    if(row[3]=="完了"||row[3]=="対応済み"){++result.completed;continue;}
    ++result.pending;
    if(row[1].empty())++result.missing_owner;
    if(row[2].empty())++result.missing_due;
    if(row[3].empty())++result.missing_status;
    size_t group=0;
    while(group<groups.size()&&groups[group].owner!=row[1])++group;
    if(group==groups.size())groups.push_back({row[1],{}});
    groups[group].indices.push_back(i);
  }
  result.text="引継ぎ対象："+std::to_string(result.pending)+"件 / 全"+std::to_string(source.rows.size())+"件";
  result.text+=" / 完了・対応済み："+std::to_string(result.completed)+"件";
  result.text+="\n対象内の空欄：担当 "+std::to_string(result.missing_owner)+"件 / 期限 "+std::to_string(result.missing_due)+"件 / 状態 "+std::to_string(result.missing_status)+"件";
  result.text+="\n※ 状態が「完了」「対応済み」の行だけ除外。担当は入力値の完全一致で分類し、期限・優先順位は推定しません。";
  for(const auto& group:groups){
    result.text+="\n\n【担当";
    if(group.owner.empty())result.text+="未記入";
    else result.text+="："+group.owner;
    result.text+="】 "+std::to_string(group.indices.size())+"件";
    for(const auto i:group.indices){
      const auto& row=source.rows[i];
      result.text+="\n■ No."+std::to_string(i+1)+" "+row[0];
      for(size_t j=2;j<row.size();++j){
        if(row[j].empty()&&j>=4)continue;
        result.text+='\n';result.text+=kTaskLabels[j];result.text+="：";
        result.text+=row[j].empty()?"未記入":row[j];
      }
    }
  }
  if(result.text.size()>32768)return std::nullopt;
  return result;
}
// Only explicit, unambiguous full calendar dates are sortable. No
// current-year assumption, relative deadline interpretation, or clock.
inline std::optional<unsigned> ExplicitTaskDate(View text) {
  auto take=[&](size_t min,size_t max)->std::optional<unsigned>{
    size_t n=0;unsigned value=0;
    while(n<text.size()&&text[n]>='0'&&text[n]<='9'){
      if(n==max)return std::nullopt;
      value=value*10+static_cast<unsigned>(text[n]-'0');++n;
    }
    if(n<min)return std::nullopt;
    text.remove_prefix(n);return value;
  };
  auto eat=[&](View token){if(!text.starts_with(token))return false;text.remove_prefix(token.size());return true;};
  const auto year=take(4,4);if(!year||*year==0)return std::nullopt;
  View separator;bool japanese=false;
  if(eat("年"))japanese=true;
  else if(eat("/"))separator="/";
  else if(eat("-"))separator="-";
  else return std::nullopt;
  const auto month=take(1,2);
  if(!month||*month<1||*month>12||!eat(japanese?"月":separator))return std::nullopt;
  const auto day=take(1,2);
  if(!day||*day<1||(japanese&&!eat("日"))||!text.empty())return std::nullopt;
  constexpr unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
  const bool leap=*year%4==0&&(*year%100!=0||*year%400==0);
  if(*day>lengths[*month-1]+static_cast<unsigned>(*month==2&&leap))return std::nullopt;
  return *year*10000+*month*100+*day;
}
inline std::string TaskDateHeading(unsigned value) {
  const auto y=value/10000,m=value/100%100,d=value%100;
  auto pad=[](unsigned v,size_t width){auto s=std::to_string(v);return std::string(width-s.size(),'0')+s;};
  return pad(y,4)+"/"+pad(m,2)+"/"+pad(d,2);
}
struct TaskDeadlineReport {std::string text;size_t dated=0,unknown=0,missing=0,completed=0;};
inline std::optional<TaskDeadlineReport> TaskDeadlineOrder(const TaskRegister& source) {
  TaskDeadlineReport out;
  struct Item{unsigned date;size_t row;};
  std::vector<Item> dated;std::vector<size_t> unknown,missing;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& r=source.rows[i];
    if(r[3]=="完了"||r[3]=="対応済み"){++out.completed;continue;}
    if(r[2].empty())missing.push_back(i);
    else if(const auto date=ExplicitTaskDate(r[2]);date)dated.push_back({*date,i});
    else unknown.push_back(i);
  }
  std::stable_sort(dated.begin(),dated.end(),[](const Item& a,const Item& b){return a.date<b.date;});
  out.dated=dated.size();out.unknown=unknown.size();out.missing=missing.size();
  out.text="期限別の引継ぎ対象："+std::to_string(out.dated+out.unknown+out.missing)+"件 / 全"+std::to_string(source.rows.size())+"件";
  out.text+=" / 完了・対応済み："+std::to_string(out.completed)+"件";
  out.text+="\n年月日確定："+std::to_string(out.dated)+"件 / 日付未確定："+std::to_string(out.unknown)+"件 / 期限空欄："+std::to_string(out.missing)+"件";
  out.text+="\n※ 年月日を明示した期限だけ日付順。年のない日付、相対表現、無効な日付は原文を残します。優先度・期限超過は判定しません。";
  auto append=[&](size_t i){
    const auto& row=source.rows[i];out.text+="\n■ No."+std::to_string(i+1)+" "+row[0];
    for(size_t j=1;j<row.size();++j){
      if(row[j].empty()&&j>=4)continue;
      out.text+='\n';out.text+=kTaskLabels[j];out.text+="：";out.text+=row[j].empty()?"未記入":row[j];
    }
  };
  unsigned previous=0;
  for(const auto& item:dated){
    if(item.date!=previous){out.text+="\n\n【"+TaskDateHeading(item.date)+"】";previous=item.date;}
    append(item.row);
  }
  if(!unknown.empty()){out.text+="\n\n【日付未確定・原文保持】";for(auto i:unknown)append(i);}
  if(!missing.empty()){out.text+="\n\n【期限空欄】";for(auto i:missing)append(i);}
  if(out.text.size()>32768)return std::nullopt;
  return out;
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
// A focused handoff view for incomplete/failed checks. No inferred
// verdict, priority, owner, or deadline. Keep the original row number;
// repeated test names on different targets never merge.
struct VerificationFollowup {std::string text;size_t rows=0;};
inline std::optional<VerificationFollowup> VerificationFollowupReport(const VerificationRegister& source) {
  VerificationFollowup out;
  std::string details;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];
    const bool passed=row[5]=="OK"||row[5]=="合格";
    const bool failed=row[5]=="NG"||row[5]=="不合格";
    std::vector<std::string> why;
    if(!passed)why.push_back(row[5].empty()?"判定未記入":"入力判定："+row[5]);
    if(row[3].empty())why.emplace_back("期待結果未記入");
    if((passed||failed)&&row[4].empty())why.emplace_back("実際の結果未記入");
    if((passed||failed)&&row[6].empty())why.emplace_back("根拠未記入");
    if(why.empty())continue;
    ++out.rows;
    details+="\n\n■ No."+std::to_string(i+1)+" "+row[0];
    details+="\n確認項目：";
    for(size_t j=0;j<why.size();++j){if(j)details+=" / ";details+=why[j];}
    for(size_t j=1;j<row.size();++j){
      if(row[j].empty())continue;
      details+='\n';details+=kVerificationLabels[j];details+="：";details+=row[j];
    }
  }
  out.text="再確認候補："+std::to_string(out.rows)+"件 / 全"+std::to_string(source.rows.size())+"件";
  out.text+="\n※ 入力された判定と必須確認項目の空欄のみから抽出。合否・対応要否は判断しません。";
  out.text+=details;
  if(out.text.size()>32768)return std::nullopt;
  return out;
}

// Explicit editor action, not a relaxation of the existing strict
// conversion. Delete only optional label lines whose payload is exactly
// empty; all nonempty values and line terminators are copied untouched.
// Reject duplicate (including blank), unknown, missing required or unsafe
// data atomically. No invented status or verdict.
struct MemoEmptyCleanup {std::string text;size_t removed=0;};
inline std::optional<MemoEmptyCleanup> RemoveEmptyMemoOptionalFields(View source,View task) {
  if(!RegisterMemoTask(task)||source.empty()||source.size()>32768)return std::nullopt;
  const bool verification=task=="verification-register";
  std::array<bool,9> seen{};bool started=false;size_t lines=0;
  MemoEmptyCleanup out;
  while(!source.empty()){
    if(++lines>1000)return std::nullopt;
    const auto e=source.find('\n');const auto complete=source.substr(0,e==View::npos?source.size():e+1);
    View line=source.substr(0,e);source.remove_prefix(complete.size());
    if(line.ends_with('\r'))line.remove_suffix(1);
    if(line.empty()){out.text+=complete;continue;}
    int field=-1;View value;
    const size_t count=verification?kVerificationLabels.size():kTaskLabels.size();
    for(size_t i=0;i<count;++i){
      const auto label=verification?kVerificationLabels[i]:kTaskLabels[i];
      if(!line.starts_with(label))continue;
      const auto rest=line.substr(label.size());
      if(rest.starts_with("：")){field=static_cast<int>(i);value=rest.substr(View("：").size());}
      else if(rest.starts_with(":")){field=static_cast<int>(i);value=rest.substr(1);}
    }
    if(field<0)return std::nullopt;
    if(field==0){started=true;seen.fill(false);if(value.empty())return std::nullopt;}
    else if(!started||seen[field])return std::nullopt;
    seen[field]=true;
    if(field!=0&&value.empty()){++out.removed;continue;}
    out.text+=complete;
  }
  if(verification?!BuildVerificationRegister(out.text):!BuildTaskRegister(out.text))return std::nullopt;
  return out;
}
// Explicit reverse conversion from a plain-text Excel TSV. Only known
// literal headers are mapped, never column positions or inferred values.
// Verification No. is allowed only when it exactly matches the generated
// sequence; arbitrary identifiers cannot be silently discarded.
struct RegisterTableMemo {std::string text;size_t rows=0;};
inline std::vector<View> RegisterTSVCells(View line) {
  std::vector<View> cells;
  for(;;){const auto p=line.find('\t');cells.push_back(line.substr(0,p));
    if(p==View::npos)break;line.remove_prefix(p+1);}
  return cells;
}
// Render only the user's authored template against exact TSV column names.
// The result is a copy-only draft: no recipient lookup, send, model, or saved
// content. Retain every row number; hold missing and identical repeat rows.
struct TableMessageDrafts {std::vector<std::string> outputs;};
inline bool DraftBlank(View value){
 while(value.starts_with(" ")||value.starts_with("　"))
  value.remove_prefix(value.starts_with(" ")?1:View("　").size());
 return value.empty();
}
inline std::optional<TableMessageDrafts> BuildTableMessageDrafts(View source){
 constexpr View start="【テンプレート】\n",divider="\n【データ】\n",open="［",close="］";
 if(source.size()>32768||!source.starts_with(start))return std::nullopt;
 source.remove_prefix(start.size());
 const auto boundary=source.find(divider);
 if(boundary==View::npos)return std::nullopt;
 const auto pattern=source.substr(0,boundary);
 source.remove_prefix(boundary+divider.size());
 if(pattern.empty()||pattern.size()>1800||DraftBlank(pattern)||pattern.find('\t')!=View::npos||
    pattern.find('\r')!=View::npos||pattern.find("【テンプレート】")!=View::npos||
    pattern.find("【データ】")!=View::npos||source.find("【テンプレート】")!=View::npos||
    source.find("【データ】")!=View::npos)return std::nullopt;
 auto next=[&](){const auto end=source.find('\n');auto line=source.substr(0,end);
  source.remove_prefix(end==View::npos?source.size():end+1);return line;};
 const auto header=next();
 const auto names=RegisterTSVCells(header);
 if(names.empty()||names.size()>12)return std::nullopt;
 std::map<View,size_t> columns;
 for(size_t i=0;i<names.size();++i){
  const auto name=names[i];
  if(!TaskCellSafe(name)||name.find('"')!=View::npos||
     name.find(open)!=View::npos||name.find(close)!=View::npos||
     !columns.emplace(name,i).second)return std::nullopt;
 }
 struct Piece{View text;std::optional<size_t> column;};
 std::vector<Piece> pieces;
 std::vector<size_t> required;
 View remainder=pattern;
 size_t references=0;
 while(!remainder.empty()){
  const auto a=remainder.find(open),b=remainder.find(close);
  if(b!=View::npos&&(a==View::npos||b<a))return std::nullopt;
  if(a==View::npos){pieces.push_back({remainder,std::nullopt});break;}
  if(a>0)pieces.push_back({remainder.substr(0,a),std::nullopt});
  remainder.remove_prefix(a+open.size());
  const auto e=remainder.find(close);
  if(e==View::npos||remainder.substr(0,e).find(open)!=View::npos||++references>32)return std::nullopt;
  const auto key=remainder.substr(0,e);const auto found=columns.find(key);
  if(found==columns.end())return std::nullopt;
  const auto index=found->second;
  pieces.push_back({{},index});
  if(std::find(required.begin(),required.end(),index)==required.end())required.push_back(index);
  remainder.remove_prefix(e+close.size());
 }
 if(required.empty())return std::nullopt;
 struct Row{View literal;std::vector<View> values;};
 std::vector<Row> rows;
 std::map<View,size_t> frequency;
 while(!source.empty()){
  const auto line=next();
  if(line.empty()||rows.size()>=40||line.find('\r')!=View::npos)return std::nullopt;
  auto values=RegisterTSVCells(line);
  if(values.size()!=names.size())return std::nullopt;
  for(const auto value:values)
   if(!DraftBlank(value)&&(!TaskCellSafe(value)||value.find('"')!=View::npos))return std::nullopt;
  ++frequency[line];rows.push_back({line,std::move(values)});
 }
 if(rows.empty())return std::nullopt;
 TableMessageDrafts result;result.outputs.resize(3);
 result.outputs[2]="元データ行\t状態\t確認事項\t"+std::string(header);
 size_t ready=0,missing=0,repeated=0,held=0,bytes=0;
 result.outputs.reserve(3+rows.size());
 for(size_t i=0;i<rows.size();++i){
  const auto& row=rows[i];std::string reason;
  if(frequency[row.literal]>1){reason="入力行が完全に反復";++repeated;}
  std::string blank;
  for(const auto n:required)if(DraftBlank(row.values[n])){
   if(!blank.empty())blank+="、";blank+=names[n];
  }
  if(!blank.empty()){
   if(!reason.empty())reason+=" / ";reason+="空欄："+blank;++missing;
  }
  const auto number=std::to_string(i+1);
  result.outputs[2]+="\n"+number+"\t"+(reason.empty()?"作成済み":"保留")+"\t"+reason+"\t"+std::string(row.literal);
  if(!reason.empty()){
   ++held;result.outputs.push_back("作成保留（データ行 "+number+"）\n"+reason);
   continue;
  }
  std::string body;
  for(const auto& piece:pieces)body+=piece.column?row.values[*piece.column]:piece.text;
  if(body.empty()||body.size()>4096)return std::nullopt;
  ++ready;bytes+=body.size();
  if(bytes>20000)return std::nullopt;
  if(!result.outputs[1].empty())result.outputs[1]+="\n\n";
  result.outputs[1]+="■ データ行 "+number+"\n"+body;
  result.outputs.push_back(std::move(body));
 }
 if(result.outputs[1].empty())result.outputs[1]="作成できた文面はありません。保留行を確認してください。";
 result.outputs[0]="定型文の一括作成\n入力 "+std::to_string(rows.size())+"行 / 作成済み "+
  std::to_string(ready)+"行 / 保留 "+std::to_string(held)+"行\n空欄 "+std::to_string(missing)+
  "行 / 同一入力の反復 "+std::to_string(repeated)+"行（重複して集計する場合があります）\n";
 result.outputs[0]+="差し込み列：";
 for(size_t n=0;n<required.size();++n){if(n)result.outputs[0]+="、";result.outputs[0]+=names[required[n]];}
 result.outputs[0]+="\n※ 原文の列名と完全一致する［列名］だけを置換。値の再解釈・推測・送信は行いません。データ行ごとの候補を確認してコピーしてください。";
 for(const auto& value:result.outputs)if(value.size()>32768)return std::nullopt;
 return result;
}

inline std::optional<RegisterTableMemo> RegisterTableToMemo(View source,View task) {
  if(!RegisterMemoTask(task)||source.empty()||source.size()>32768)return std::nullopt;
  const bool verification=task=="verification-register";
  const size_t count=verification?kVerificationLabels.size():kTaskLabels.size();
  auto label=[&](size_t i){return verification?kVerificationLabels[i]:kTaskLabels[i];};
  auto next=[&](){const auto end=source.find('\n');View line=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  const auto heads=RegisterTSVCells(next());
  if(heads.size()<2||heads.size()>count+1)return std::nullopt;
  std::array<bool,10> seen{};std::vector<size_t> map;
  for(View h:heads){
    size_t field=count+1;
    for(size_t i=0;i<count;++i)if(h==label(i))field=i;
    if(verification&&h=="No.")field=count;
    if(field>count||seen[field])return std::nullopt;
    seen[field]=true;map.push_back(field);
  }
  if(!seen[0])return std::nullopt;
  RegisterTableMemo out;
  std::vector<std::array<std::string,9>> expected;
  while(!source.empty()){
    const auto line=next();
    if(line.empty()||out.rows>=100)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=map.size())return std::nullopt;
    std::array<std::string,9> values;
    for(size_t i=0;i<map.size();++i){
      const auto field=map[i];const View value=cells[i];
      if(field==count){if(value!=std::to_string(out.rows+1))return std::nullopt;continue;}
      if(value.empty())continue;
      if(!TaskCellSafe(value))return std::nullopt;
      values[field]=std::string(value);
    }
    if(values[0].empty())return std::nullopt;
    if(out.rows++)out.text+="\n\n";
    bool first=true;
    for(size_t i=0;i<count;++i){
      if(values[i].empty())continue;
      if(!first)out.text+='\n';first=false;
      // The parser strips exactly one leading ASCII space after the label.
      // Insert that separator even if the original cell starts with spaces.
      out.text+=label(i);out.text+="： ";out.text+=values[i];
    }
    if(out.text.size()>32768)return std::nullopt;
    expected.push_back(std::move(values));
  }
  if(!out.rows)return std::nullopt;
  // Use the existing strict register parser and compare every populated
  // and empty cell before returning an editable memo.
  const auto exact=[&](const auto& built){
    if(!built||built->rows.size()!=expected.size())return false;
    for(size_t i=0;i<expected.size();++i)for(size_t j=0;j<count;++j)
      if(built->rows[i][j]!=expected[i][j])return false;
    return true;
  };
  if(verification?!exact(BuildVerificationRegister(out.text)):!exact(BuildTaskRegister(out.text)))return std::nullopt;
  return out;
}
// Convert only explicitly entered next actions to a separate task-register
// draft. A missing/failed verdict is not itself an assigned action.
inline std::optional<VerificationRegister> ParseVerificationMemoOrTable(View source) {
  if(source.starts_with("検証項目：")||source.starts_with("検証項目:"))
    return BuildVerificationRegister(source);
  const auto memo=RegisterTableToMemo(source,"verification-register");
  return memo?BuildVerificationRegister(memo->text):std::nullopt;
}
// Optional exact verification scope, supplied only as leading named
// conditions. Missing filter means all rows; explicit empty means actual
// blank, never an inferred target or an omitted field.
using VerificationFilters=std::array<std::optional<std::string>,3>;
inline constexpr std::array<View,3> kVerificationScopeLabels={"抽出検証項目","抽出対象","抽出検証条件"};
struct VerificationScopeInput {VerificationRegister table;VerificationFilters filters;};
inline std::optional<VerificationScopeInput> ParseVerificationScope(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  VerificationFilters filters;
  bool any=false;
  while(!source.empty()){
    const auto end=source.find('\n');View line=source.substr(0,end);
    if(line.ends_with('\r'))line.remove_suffix(1);
    size_t field=kVerificationScopeLabels.size();View value;
    for(size_t i=0;i<kVerificationScopeLabels.size();++i){
      const auto label=kVerificationScopeLabels[i];if(!line.starts_with(label))continue;
      const auto rest=line.substr(label.size());
      if(rest.starts_with("：")){field=i;value=rest.substr(View("：").size());}
      else if(rest.starts_with(":")){field=i;value=rest.substr(1);}
      else return std::nullopt;
    }
    if(field==kVerificationScopeLabels.size())break;
    if(filters[field]||end==View::npos)return std::nullopt;
    if(value.starts_with(" "))value.remove_prefix(1);
    if(!value.empty()&&!TaskCellSafe(value))return std::nullopt;
    filters[field]=std::string(value);any=true;source.remove_prefix(end+1);
  }
  if(any)while(source.starts_with("\n")||source.starts_with("\r\n"))source.remove_prefix(source.starts_with("\r\n")?2:1);
  auto parsed=ParseVerificationMemoOrTable(source);if(!parsed)return std::nullopt;
  return VerificationScopeInput{std::move(*parsed),std::move(filters)};
}
inline bool VerificationMatchesFilters(const std::array<std::string,9>& row,const VerificationFilters& filters){
  for(size_t i=0;i<filters.size();++i)if(filters[i]&&row[i]!=*filters[i])return false;
  return true;
}
// Compact target-by-target matrix. Each row is counted once; missing
// target is a separate group and no status or validity is inferred.
inline constexpr std::array<View,3> kVerificationMatrixLabels={
    "検証条件別集計","対象・検証条件別集計","検証項目・検証条件別集計"};
struct VerificationTargetSummary {
  std::string summary,tsv;
  size_t rows=0,targets=0;
  std::array<std::string,kVerificationMatrixLabels.size()> matrices;
};
inline std::optional<VerificationTargetSummary> VerificationTargetReport(const VerificationRegister& source){
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  struct Group {
    std::string target;std::vector<size_t> indices;std::array<size_t,6> counts{};
    size_t expected=0,result=0,evidence=0,actions=0;
  };
  std::vector<Group> groups;
  struct MatrixGroup {
    std::string first,second;std::vector<size_t> indices;std::array<size_t,6> counts{};
    size_t expected=0,result=0,evidence=0,actions=0;
  };
  std::array<std::vector<MatrixGroup>,kVerificationMatrixLabels.size()> matrix_groups;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];if(row[0].empty())return std::nullopt;
    for(const auto& field:row)if(!field.empty()&&!TaskCellSafe(field))return std::nullopt;
    const auto& verdict=row[5];size_t category=5;
    if(verdict=="OK"||verdict=="合格")category=0;
    else if(verdict=="NG"||verdict=="不合格")category=1;
    else if(verdict=="未実施")category=2;
    else if(verdict=="要確認")category=3;
    else if(verdict=="保留")category=4;
    else if(!verdict.empty())return std::nullopt;
    auto g=std::find_if(groups.begin(),groups.end(),[&](const Group& x){return x.target==row[1];});
    if(g==groups.end()){groups.emplace_back();g=groups.end()-1;g->target=row[1];}
    g->indices.push_back(i+1);++g->counts[category];
    g->expected+=row[3].empty();g->result+=category<=1&&row[4].empty();
    g->evidence+=category<=1&&row[6].empty();g->actions+=!row[7].empty();
    for(size_t kind=0;kind<matrix_groups.size();++kind){
      auto& matrix=matrix_groups[kind];
      const auto& first=kind==0?row[2]:kind==1?row[1]:row[0];
      const std::string second=kind==0?std::string():row[2];
      auto group=std::find_if(matrix.begin(),matrix.end(),[&](const MatrixGroup& x){return x.first==first&&x.second==second;});
      if(group==matrix.end()){matrix.emplace_back();group=matrix.end()-1;group->first=first;group->second=second;}
      group->indices.push_back(i+1);++group->counts[category];
      group->expected+=row[3].empty();group->result+=category<=1&&row[4].empty();
      group->evidence+=category<=1&&row[6].empty();group->actions+=!row[7].empty();
    }
  }
  VerificationTargetSummary out;out.rows=source.rows.size();out.targets=groups.size();
  out.summary="検証表の対象別集計\n入力 "+std::to_string(out.rows)+"行 / 対象の分類 "+std::to_string(out.targets)+"組（空欄含む）";
  out.summary+="\n※ 対象の入力値が完全一致する行を集計し、判定・空欄・対応の明記を数えます。重複行の除外や実際の合否判定はしません。";
  constexpr std::array<View,6> labels={"合格・OK","不合格・NG","未実施","要確認","保留","判定空欄"};
  out.tsv="対象\t入力行数";
  for(View label:labels){out.tsv+='\t';out.tsv+=label;}
  out.tsv+="\t期待結果空欄\t合否表記あり・実際の結果空欄\t合否表記あり・根拠空欄\t次の対応記載\t元No.";
  for(const auto& g:groups){
    std::string numbers;for(size_t index:g.indices){if(!numbers.empty())numbers+=',';numbers+=std::to_string(index);}
    out.summary+="\n\n【対象 "+(g.target.empty()?std::string("（空欄）"):"「"+g.target+"」")+"】 "+std::to_string(g.indices.size())+"行";
    out.tsv+='\n';out.tsv+=g.target;out.tsv+='\t';out.tsv+=std::to_string(g.indices.size());
    for(size_t i=0;i<labels.size();++i){
      if(g.counts[i]){out.summary+=" / ";out.summary+=labels[i];out.summary+=" "+std::to_string(g.counts[i])+"行";}
      out.tsv+='\t';out.tsv+=std::to_string(g.counts[i]);
    }
    out.summary+="\n空欄：期待結果 "+std::to_string(g.expected)+"行 / 合否表記ありの実際の結果 "+std::to_string(g.result)+"行 / 同・根拠 "+std::to_string(g.evidence)+"行";
    out.summary+="\n次の対応記載 "+std::to_string(g.actions)+"行 / 元No."+numbers;
    for(size_t value:{g.expected,g.result,g.evidence,g.actions}){out.tsv+='\t';out.tsv+=std::to_string(value);}
    out.tsv+='\t';out.tsv+=numbers;
  }
  out.summary+="\n\n条件別、対象・条件別、項目・条件別のTSVも作成します。実際に入力された組合せだけを数え、未記載の組合せや未検証を作り出しません。";
  for(size_t kind=0;kind<matrix_groups.size();++kind){
    auto& table=out.matrices[kind];
    table=kind==0?"検証条件":kind==1?"対象":"検証項目";
    table+="\tキー状態";
    if(kind!=0)table+="\t検証条件\t条件キー状態";
    table+="\t入力行数";
    for(View label:labels){table+='\t';table+=label;}
    table+="\t期待結果空欄\t合否表記あり・実際の結果空欄\t合否表記あり・根拠空欄\t次の対応記載\t元No.";
    for(const auto& g:matrix_groups[kind]){
      table+='\n';table+=g.first;table+='\t';table+=g.first.empty()?"空欄":"記入";
      if(kind!=0){table+='\t';table+=g.second;table+='\t';table+=g.second.empty()?"空欄":"記入";}
      table+='\t';table+=std::to_string(g.indices.size());
      for(auto n:g.counts){table+='\t';table+=std::to_string(n);}
      for(size_t n:{g.expected,g.result,g.evidence,g.actions}){table+='\t';table+=std::to_string(n);}
      table+='\t';bool first=true;for(size_t n:g.indices){if(!first)table+=',';first=false;table+=std::to_string(n);}
    }
    if(table.size()>32768)return std::nullopt;
  }
  if(out.summary.size()>32768||out.tsv.size()>32768)return std::nullopt;
  return out;
}

// Next-run input sheets copy only the four original test-definition
// fields. No previous result, verdict, evidence, action or note becomes
// a new observation. A separate cross-reference preserves the original
// source row and the precise reason for inclusion in the follow-up sheet.
inline constexpr std::array<View,3> kVerificationRetestLabels={
  "全件・次回検証用","再確認候補・次回検証用","再確認候補・元記録対応表"};
struct VerificationRetestPlan {
  std::array<std::string,3> tables;
  size_t all=0,followup=0;
};
// A single exact follow-up predicate shared by the next-run sheet and
// the longitudinal follow-up view. Empty means no recording gap under
// these particular rules, not a guarantee of actual passing.
inline std::optional<std::string> VerificationRetestReason(const std::array<std::string,9>& row){
  const auto& v=row[5];bool passed=v=="OK"||v=="合格",failed=v=="NG"||v=="不合格";
  if(!passed&&!failed&&v!="未実施"&&v!="要確認"&&v!="保留"&&!v.empty())return std::nullopt;
  std::string why;
  auto reason=[&](View text){if(!why.empty())why+=" / ";why+=text;};
  if(!passed)reason(v.empty()?std::string("判定未記入"):"入力判定："+v);
  if(row[3].empty())reason("期待結果未記入");
  if((passed||failed)&&row[4].empty())reason("実際の結果未記入");
  if((passed||failed)&&row[6].empty())reason("根拠未記入");
  return why;
}
inline std::optional<VerificationRetestPlan> VerificationRetestReport(const VerificationRegister& source){
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  VerificationRetestPlan out;
  out.tables[0]="No.";
  for(View label:kVerificationLabels){out.tables[0]+='\t';out.tables[0]+=label;}
  out.tables[1]=out.tables[0];
  out.tables[2]="次回No.\t元No.\t抽出根拠";
  for(View label:kVerificationLabels){out.tables[2]+="\t前回";out.tables[2]+=label;}
  auto template_row=[](std::string& table,const auto& row,size_t number){
    table+='\n';table+=std::to_string(number);
    for(size_t i=0;i<row.size();++i){table+='\t';if(i<4)table+=row[i];}
  };
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];
    if(row[0].empty())return std::nullopt;
    for(const auto& value:row)if(!value.empty()&&!TaskCellSafe(value))return std::nullopt;
    const auto why=VerificationRetestReason(row);if(!why)return std::nullopt;
    template_row(out.tables[0],row,++out.all);
    if(!why->empty()){
      template_row(out.tables[1],row,++out.followup);
      auto& mapping=out.tables[2];mapping+='\n';mapping+=std::to_string(out.followup);
      mapping+='\t';mapping+=std::to_string(i+1);mapping+='\t';mapping+=*why;
      for(const auto& value:row){mapping+='\t';mapping+=value;}
    }
    for(const auto& table:out.tables)if(table.size()>32768)return std::nullopt;
  }
  return out;
}

// Copy-ready TSV subsets, with every original cell and original row number.
inline constexpr std::array<View,9> kVerificationExtractLabels={
  "不合格・NG","未実施","要確認","保留","判定空欄","期待結果空欄",
  "合否表記あり・実際の結果空欄","合否表記あり・根拠空欄","次の対応記載"};
struct VerificationExtract {std::array<std::string,9> tables;std::array<size_t,9> counts{};};
inline std::optional<VerificationExtract> VerificationExtractReport(const VerificationRegister& source,const VerificationFilters& filters={}){
  for(const auto& filter:filters)if(filter&&!filter->empty()&&!TaskCellSafe(*filter))return std::nullopt;
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  VerificationExtract out;
  std::string headers="元No.";
  for(View label:kVerificationLabels){headers+='\t';headers+=label;}
  out.tables.fill(headers);
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];if(row[0].empty())return std::nullopt;
    for(const auto& value:row)if(!value.empty()&&!TaskCellSafe(value))return std::nullopt;
    const auto& v=row[5];bool passed=v=="OK"||v=="合格",failed=v=="NG"||v=="不合格";
    if(!passed&&!failed&&v!="未実施"&&v!="要確認"&&v!="保留"&&!v.empty())return std::nullopt;
    if(!VerificationMatchesFilters(row,filters))continue;
    const std::array<bool,9> mask={failed,v=="未実施",v=="要確認",v=="保留",v.empty(),
      row[3].empty(),(passed||failed)&&row[4].empty(),(passed||failed)&&row[6].empty(),!row[7].empty()};
    std::string line="\n"+std::to_string(i+1);
    for(const auto& value:row){line+='\t';line+=value;}
    for(size_t k=0;k<mask.size();++k)if(mask[k]){
      ++out.counts[k];out.tables[k]+=line;
      if(out.tables[k].size()>32768)return std::nullopt;
    }
  }
  return out;
}

struct VerificationActionHandoff {
  std::string summary,memo,tsv;
  size_t total=0,explicit_actions=0,missing_actions=0;
};
inline std::optional<VerificationActionHandoff> VerificationToTaskHandoff(const VerificationRegister& source) {
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  VerificationActionHandoff out;out.total=source.rows.size();
  std::vector<std::array<std::string,6>> expected;
  std::string details,missing;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];const auto number=std::to_string(i+1);
    if(row[7].empty()){
      ++out.missing_actions;
      missing+="\nNo."+number+" "+row[0];
      if(!row[1].empty())missing+=" / 対象："+row[1];
      continue;
    }
    ++out.explicit_actions;
    std::array<std::string,6> task;
    task[0]=row[0];task[4]=row[7];
    task[5]="元検証No."+number;
    if(!row[1].empty())task[5]+=" / 対象："+row[1];
    if(!row[2].empty())task[5]+=" / 検証条件："+row[2];
    if(!row[5].empty())task[5]+=" / 入力判定："+row[5];
    for(size_t f:{0u,4u,5u})if(!TaskCellSafe(task[f]))return std::nullopt;
    if(!out.memo.empty())out.memo+="\n\n";
    out.memo+="課題： "+task[0]+"\n対応： "+task[4]+"\n補足： "+task[5];
    details+="\n\n■ No."+number+" "+row[0];
    for(size_t j=1;j<row.size();++j)if(!row[j].empty()){
      details+='\n';details+=kVerificationLabels[j];details+="：";details+=row[j];
    }
    expected.push_back(std::move(task));
  }
  out.summary="検証記録から対応事項を引継ぎ\n検証 "+std::to_string(out.total)+"件 / 明記された対応 "+std::to_string(out.explicit_actions)+"件 / 次の対応未記入 "+std::to_string(out.missing_actions)+"件";
  out.summary+="\n※ 明記された「次の対応」だけを課題に転記します。担当・期限・状態は空欄。判定や未記入から対応を推定しません。";
  if(!details.empty())out.summary+="\n\n【転記対象】"+details;
  if(!missing.empty())out.summary+="\n\n【次の対応の記載なし】"+missing;
  if(!out.memo.empty()){
    const auto task=BuildTaskRegister(out.memo);
    if(!task||task->rows!=expected)return std::nullopt;
    out.tsv=task->tsv;
  }
  if(out.summary.size()>32768||out.memo.size()>32768||out.tsv.size()>32768)return std::nullopt;
  return out;
}

// Compare two explicit verification snapshots. Exact composite keys only;
// duplicate keys on either side remain separate and never match by row order.
struct VerificationComparisonInput {
  VerificationRegister previous,current;
};
inline std::optional<VerificationComparisonInput> ParseVerificationComparison(View source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  std::array<std::string,2> parts;
  int section=-1;
  while(!source.empty()){
    const size_t end=source.find('\n');View line=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line=="【前回】"){if(section!=-1)return std::nullopt;section=0;continue;}
    if(line=="【今回】"){if(section!=0||parts[0].empty())return std::nullopt;section=1;continue;}
    if(section<0)return std::nullopt;
    if(line.empty()&&parts[section].empty())continue;
    parts[section]+=line;parts[section]+='\n';
  }
  if(section!=1||parts[1].empty())return std::nullopt;
  auto parse=[](std::string& value)->std::optional<VerificationRegister>{
    // Outer blank separator lines are not rows; all internal TSV blanks
    // and cells remain subject to the existing strict table parser.
    while(value.ends_with("\n"))value.pop_back();
    if(value.starts_with("検証項目：")||value.starts_with("検証項目:"))
      return BuildVerificationRegister(value);
    const auto memo=RegisterTableToMemo(value,"verification-register");
    return memo?BuildVerificationRegister(memo->text):std::nullopt;
  };
  auto previous=parse(parts[0]),current=parse(parts[1]);
  if(!previous||!current)return std::nullopt;
  return VerificationComparisonInput{std::move(*previous),std::move(*current)};
}
// Track previous follow-up candidates using exact unique composite keys.
 // Changed expected results are never declared resolved. A current-only
 // row is merely an input appearance, not necessarily a newly run test.
inline constexpr std::array<View,5> kVerificationFollowupTrackingLabels={
  "前回再確認・今回合格記録あり","前回再確認・継続確認候補",
  "前回再確認・対応保留","今回のみ再確認候補","今回再確認・対応保留"};
struct VerificationFollowupTracking {
  std::array<std::string,5> tables;
  std::array<size_t,5> counts{};
};
inline std::optional<VerificationFollowupTracking> TrackVerificationFollowup(const VerificationComparisonInput& input){
  using Row=std::array<std::string,9>;
  const auto& old=input.previous.rows;const auto& now=input.current.rows;
  if(old.empty()||now.empty()||old.size()>100||now.size()>100)return std::nullopt;
  std::array<std::vector<std::string>,2> reasons;
  for(size_t side=0;side<2;++side){
    for(const auto& row:side?now:old){
      if(row[0].empty())return std::nullopt;
      for(const auto& value:row)if(!value.empty()&&!TaskCellSafe(value))return std::nullopt;
      auto why=VerificationRetestReason(row);if(!why)return std::nullopt;
      reasons[side].push_back(std::move(*why));
    }
  }
  const auto same=[](const Row& a,const Row& b){
    return a[0]==b[0]&&a[1]==b[1]&&a[2]==b[2];
  };
  const auto matches=[&](const auto& rows,const Row& key){
    std::vector<size_t> hits;for(size_t i=0;i<rows.size();++i)if(same(rows[i],key))hits.push_back(i);return hits;
  };
  VerificationFollowupTracking out;
  std::string header="分類\t前回No.\t今回No.\t対応根拠\t前回の再確認理由\t今回の再確認理由";
  for(const auto& prefix:{View("前回"),View("今回")})for(auto label:kVerificationLabels){header+='\t';header+=prefix;header+=label;}
  for(auto& table:out.tables)table=header;
  const auto append=[&](size_t category,int a,int b,View rationale){
    auto& table=out.tables[category];table+='\n';table+=kVerificationFollowupTrackingLabels[category];
    table+='\t';if(a>=0)table+=std::to_string(a+1);table+='\t';if(b>=0)table+=std::to_string(b+1);
    table+='\t';table+=rationale;table+='\t';if(a>=0)table+=reasons[0][a];table+='\t';if(b>=0)table+=reasons[1][b];
    for(size_t side=0;side<2;++side){int n=side?b:a;const auto& rows=side?now:old;
      for(size_t field=0;field<kVerificationLabels.size();++field){table+='\t';if(n>=0)table+=rows[n][field];}}
    ++out.counts[category];
  };
  std::vector<bool> used(now.size(),false);
  for(size_t i=0;i<old.size();++i){
    if(reasons[0][i].empty())continue;
    const auto before=matches(old,old[i]),after=matches(now,old[i]);
    if(before.size()!=1||after.size()!=1){
      append(2,int(i),-1,before.size()!=1||after.size()>1?"重複キー・対応保留":"今回に一致行なし");continue;
    }
    const size_t j=after[0];used[j]=true;
    if(!reasons[1][j].empty())append(1,int(i),int(j),"今回も記録上の再確認候補");
    else if(old[i][3]!=now[j][3])append(1,int(i),int(j),"期待結果変更・継続確認");
    else append(0,int(i),int(j),"期待結果一致・今回合格表記と結果・根拠あり");
  }
  for(size_t j=0;j<now.size();++j){
    if(used[j]||reasons[1][j].empty())continue;
    const auto before=matches(old,now[j]),after=matches(now,now[j]);
    if(before.size()>1||after.size()!=1){append(4,-1,int(j),"重複キー・対応保留");continue;}
    if(before.empty()){append(3,-1,int(j),"前回に一致行なし");continue;}
    const size_t i=before[0];
    if(!reasons[0][i].empty())return std::nullopt; // would already be used
    append(3,int(i),int(j),"前回は記録上の再確認対象外");
  }
  for(const auto& table:out.tables)if(table.size()>32768)return std::nullopt;
  return out;
}

inline constexpr std::array<View,23> kVerificationComparisonLabels={
  "一致","変更あり","前回のみ","今回のみ","重複キー・比較保留",
  "合格表記から不合格表記","不合格表記から合格表記",
  "合否未確定から合格表記","合否未確定から不合格表記",
  "合否表記から未確定","未確定内の判定変更","同じ合否区分の表記変更",
  "期待結果変更","実際の結果変更","根拠変更","次の対応変更","備考変更",
  "実際の結果が空欄になった","根拠が空欄になった",
  "実際の結果が記入された","根拠が記入された",
  "合否表記あり・結果空欄が新規発生","合否表記あり・根拠空欄が新規発生"};
inline std::optional<size_t> VerificationVerdictClass(View v){
  if(v=="OK"||v=="合格")return 0;
  if(v=="NG"||v=="不合格")return 1;
  if(v=="未実施")return 2;
  if(v=="要確認")return 3;
  if(v=="保留")return 4;
  if(v.empty())return 5;
  return std::nullopt;
}
// Seven optional subsets partition changes of the explicit verdict field
// on exact one-to-one keys. They overlap the overall changed-row subset
// by design; they never claim the actual outcome or cause changed.
inline std::optional<size_t> VerificationVerdictTransition(View old,View now){
  if(old==now)return std::nullopt;
  const auto a=VerificationVerdictClass(old),b=VerificationVerdictClass(now);
  if(!a||!b)return std::nullopt;
  if(*a==0&&*b==1)return 5;
  if(*a==1&&*b==0)return 6;
  if(*a>=2&&*b==0)return 7;
  if(*a>=2&&*b==1)return 8;
  if(*a<=1&&*b>=2)return 9;
  if(*a>=2&&*b>=2)return 10;
  return 11;
}
inline constexpr std::array<View,2> kVerificationRollupLabels={"対象別比較集計","検証条件別比較集計"};
struct VerificationComparison {
  std::string tsv,summary;
  std::array<std::string,kVerificationComparisonLabels.size()> tables;
  std::array<size_t,kVerificationComparisonLabels.size()> counts{};
  std::array<std::string,kVerificationRollupLabels.size()> rollups;
};
inline std::optional<VerificationComparison> CompareVerificationRuns(const VerificationComparisonInput& input) {
  const auto& before=input.previous.rows;const auto& after=input.current.rows;
  if(before.empty()||after.empty()||before.size()>100||after.size()>100)return std::nullopt;
  using Row=std::array<std::string,9>;
  for(const auto* rows:{&before,&after})for(const auto& row:*rows)
    if(!VerificationVerdictClass(row[5]))return std::nullopt;
  auto same_key=[](const Row& a,const Row& b){return a[0]==b[0]&&a[1]==b[1]&&a[2]==b[2];};
  auto count=[&](const auto& rows,const Row& key){return std::count_if(rows.begin(),rows.end(),[&](const Row& row){return same_key(row,key);});};
  VerificationComparison out;
  out.tsv="比較状態\t前回No.\t今回No.\t検証項目\t対象\t検証条件\t変更項目";
  for(size_t i=3;i<kVerificationLabels.size();++i){
    out.tsv+="\t前回";out.tsv+=kVerificationLabels[i];out.tsv+="\t今回";out.tsv+=kVerificationLabels[i];
  }
  out.tables.fill(out.tsv);
  std::string details;
  constexpr auto& states=kVerificationComparisonLabels;
  std::vector<bool> used(after.size(),false);
  // Group input rows independently from exact comparison records. Duplicate
  // keys stay separate raw input rows and are only counted as held records.
  struct Group {
    std::string key;
    std::array<std::array<size_t,7>,2> input{};
    std::array<size_t,9> comparison{};
  };
  std::array<std::vector<Group>,2> groups;
  auto group_for=[&](size_t kind,const Row& row)->Group&{
    auto& selected=groups[kind];
    const auto& key=row[kind+1];
    auto it=std::find_if(selected.begin(),selected.end(),[&](const Group& g){return g.key==key;});
    if(it!=selected.end())return *it;
    selected.push_back({key});return selected.back();
  };
  for(size_t side=0;side<2;++side)for(const auto& row:side==0?before:after){
    const size_t verdict=*VerificationVerdictClass(row[5]);
    for(size_t kind=0;kind<groups.size();++kind){
      auto& count=group_for(kind,row).input[side];++count[0];
      ++count[verdict<=1?verdict+1:verdict==5?4:3];
      if(verdict<=1&&row[4].empty())++count[5];
      if(verdict<=1&&row[6].empty())++count[6];
    }
  }
  auto add_row=[&](size_t category,int old_index,int new_index){
    ++out.counts[category];
    const Row* old=old_index>=0?&before[old_index]:nullptr;
    const Row* now=new_index>=0?&after[new_index]:nullptr;
    const Row& key=old?*old:*now;
    const std::string old_no=old?std::to_string(old_index+1):"",new_no=now?std::to_string(new_index+1):"";
    std::string line;
    line+='\n';line+=states[category];line+='\t';line+=old_no;line+='\t';line+=new_no;
    for(size_t i=0;i<3;++i){line+='\t';line+=key[i];}
    std::string changed;
    if(old&&now)for(size_t i=3;i<key.size();++i)if((*old)[i]!=(*now)[i]){
      if(!changed.empty())changed+=" / ";changed+=kVerificationLabels[i];
    }
    line+='\t';line+=changed;
    for(size_t i=3;i<key.size();++i){
      line+='\t';if(old)line+=(*old)[i];line+='\t';if(now)line+=(*now)[i];
    }
    out.tsv+=line;out.tables[category]+=line;
    auto group_count=[&](size_t index){for(size_t kind=0;kind<groups.size();++kind)++group_for(kind,key).comparison[index];};
    group_count(category);
    if(category==1&&old&&now){
      auto subset=[&](size_t index){
        ++out.counts[index];out.tables[index]+=line;
        if(index==5||index==6)group_count(index);
        if(index==21||index==22)group_count(index-14);
      };
      if(const auto transition=VerificationVerdictTransition((*old)[5],(*now)[5]))subset(*transition);
      constexpr std::array<size_t,5> fields={3,4,6,7,8};
      for(size_t i=0;i<fields.size();++i)
        if((*old)[fields[i]]!=(*now)[fields[i]])subset(12+i);
      for(size_t i=0;i<2;++i){
        const size_t field=i==0?4:6;
        if(!(*old)[field].empty()&&(*now)[field].empty())subset(17+i);
        if((*old)[field].empty()&&!(*now)[field].empty())subset(19+i);
        // A newly apparent recording gap can arise even if the cell was
        // already blank, when a verdict is first explicitly entered.
        const bool before_gap=*VerificationVerdictClass((*old)[5])<=1&&(*old)[field].empty();
        const bool after_gap=*VerificationVerdictClass((*now)[5])<=1&&(*now)[field].empty();
        if(after_gap&&!before_gap)subset(21+i);
      }
    }
    if(category==0)return;
    details+="\n\n■ ";details+=states[category];details+="：前回No."+(old?old_no:"なし")+" / 今回No."+(now?new_no:"なし");
    for(size_t i=0;i<3;++i){details+='\n';details+=kVerificationLabels[i];details+="：";details+=key[i].empty()?"（空欄）":key[i];}
    if(old&&now){
      for(size_t i=3;i<key.size();++i)if((*old)[i]!=(*now)[i]){
        details+='\n';details+=kVerificationLabels[i];details+="：前回";
        details+=(*old)[i].empty()?"（空欄）":"「"+(*old)[i]+"」";
        details+=" → 今回";details+=(*now)[i].empty()?"（空欄）":"「"+(*now)[i]+"」";
      }
    }else{
      const Row& row=old?*old:*now;
      details+="\n入力判定：";details+=row[5].empty()?"（空欄）":row[5];
    }
  };
  for(size_t i=0;i<before.size();++i){
    const auto& row=before[i];const auto old_count=count(before,row),new_count=count(after,row);
    if(old_count>1||new_count>1){add_row(4,int(i),-1);continue;}
    if(!new_count){add_row(2,int(i),-1);continue;}
    const auto it=std::find_if(after.begin(),after.end(),[&](const Row& item){return same_key(row,item);});
    const size_t j=static_cast<size_t>(it-after.begin());used[j]=true;
    add_row(row==*it?0:1,int(i),int(j));
  }
  for(size_t j=0;j<after.size();++j)if(!used[j]){
    const auto& row=after[j];add_row(count(before,row)>1||count(after,row)>1?4:3,-1,int(j));
  }
  out.summary="検証の前回・今回比較\n前回 "+std::to_string(before.size())+"件 / 今回 "+std::to_string(after.size())+"件";
  for(size_t i=0;i<5;++i){out.summary+="\n";out.summary+=states[i];out.summary+=" "+std::to_string(out.counts[i])+(i==4?"行":"件");}
  out.summary+="\n\n【判定欄の変化（変更ありの内訳）】";
  for(size_t i=5;i<12;++i){out.summary+="\n";out.summary+=states[i];out.summary+=" "+std::to_string(out.counts[i])+"件";}
  out.summary+="\n\n【記録項目の変化（重複あり）】";
  for(size_t i=12;i<states.size();++i){out.summary+="\n";out.summary+=states[i];out.summary+=" "+std::to_string(out.counts[i])+"件";}
  out.summary+="\n※ 新規発生は入力された合否表記と空欄の組合せが前回になかったことを示します。実際の検証結果や根拠の喪失は断定しません。";
  out.summary+="\n※ 検証項目・対象・検証条件の完全一致のみで対応付け。重複キーは比較保留。片側のみは追加・削除と断定せず、判定の正否も判断しません。";
  out.summary+="\n対象別・検証条件別の集計TSVでは、前回・今回の入力行数と明記判定、空欄、比較保留行を分けて確認できます。";
  out.summary+=details;
  constexpr std::array<View,7> input_labels={"入力行数","合格表記","不合格表記","未確定表記","判定空欄","合否表記あり結果空欄","合否表記あり根拠空欄"};
  constexpr std::array<size_t,9> category_indices={0,1,2,3,4,5,6,21,22};
  for(size_t kind=0;kind<groups.size();++kind){
    auto& table=out.rollups[kind];
    table=kind==0?"対象":"検証条件";table+="\tキー状態";
    for(size_t side=0;side<2;++side)for(auto label:input_labels){
      table+='\t';table+=side==0?"前回":"今回";table+=label;
    }
    for(size_t index:category_indices){table+='\t';table+=states[index];if(index==4)table+="行数";}
    for(const auto& g:groups[kind]){
      table+='\n';table+=g.key;table+='\t';table+=g.key.empty()?"空欄":"記入";
      for(const auto& side:g.input)for(auto count:side){table+='\t';table+=std::to_string(count);}
      for(auto count:g.comparison){table+='\t';table+=std::to_string(count);}
    }
    if(table.size()>32768)return std::nullopt;
  }
  if(out.tsv.size()>32768||out.summary.size()>32768)return std::nullopt;
  for(const auto& table:out.tables)if(table.size()>32768)return std::nullopt;
  return out;
}

// Explicit reference day: no device clock, timezone, assumed year,
// business-day calendar, or inferred task status.
struct TaskReferenceInput {unsigned reference=0;TaskRegister tasks;};
inline std::optional<unsigned> ParseTaskReferenceHeading(View& source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto end=source.find('\n');if(end==View::npos)return std::nullopt;
  View heading=source.substr(0,end);source.remove_prefix(end+1);
  if(heading.ends_with("\r"))heading.remove_suffix(1);
  if(heading.starts_with("基準日："))heading.remove_prefix(View("基準日：").size());
  else if(heading.starts_with("基準日:"))heading.remove_prefix(View("基準日:").size());
  else return std::nullopt;
  if(heading.starts_with(" "))heading.remove_prefix(1);
  const auto reference=ExplicitTaskDate(heading);if(!reference)return std::nullopt;
  while(source.starts_with("\n")||source.starts_with("\r\n"))source.remove_prefix(source.starts_with("\r\n")?2:1);
  while(source.ends_with("\n")){source.remove_suffix(1);if(source.ends_with("\r"))source.remove_suffix(1);}
  return reference;
}
inline std::optional<TaskReferenceInput> ParseTaskReference(View source) {
  const auto reference=ParseTaskReferenceHeading(source);if(!reference)return std::nullopt;
  std::optional<TaskRegister> tasks;
  if(source.starts_with("課題：")||source.starts_with("課題:"))tasks=BuildTaskRegister(source);
  else if(const auto memo=RegisterTableToMemo(source,"task-register");memo)tasks=BuildTaskRegister(memo->text);
  if(!tasks)return std::nullopt;
  return TaskReferenceInput{*reference,std::move(*tasks)};
}
inline int TaskCalendarOrdinal(unsigned date) {
  const unsigned y=date/10000,m=date/100%100,d=date%100;
  constexpr unsigned days[]={0,31,59,90,120,151,181,212,243,273,304,334};
  const unsigned prior=y-1;
  const bool leap=y%4==0&&(y%100!=0||y%400==0);
  return static_cast<int>(prior*365+prior/4-prior/100+prior/400+days[m-1]+
      static_cast<unsigned>(leap&&m>2)+d);
}
inline constexpr std::array<View,7> kTaskDeadlineLabels={"期限が基準日より前","基準日が期限","翌日～7日以内","8日以降","日付未確定","期限空欄","完了・対応済み表記あり"};
struct TaskReferenceChoice {size_t category;std::optional<int> days;};
inline TaskReferenceChoice ClassifyTaskReferenceRow(const std::array<std::string,6>& row,int base){
  if(row[3]=="完了"||row[3]=="対応済み")return {6,std::nullopt};
  if(row[2].empty())return {5,std::nullopt};
  if(const auto date=ExplicitTaskDate(row[2]);date){
    const int delta=TaskCalendarOrdinal(*date)-base;
    return {delta<0?0u:delta==0?1u:delta<=7?2u:3u,delta};
  }
  return {4,std::nullopt};
}
struct TaskReferenceReport {
  std::string summary,tsv,owner_tsv,priority_tsv;
  // Past, same day, 1–7 days, later, unconfirmed, blank, explicitly complete.
  std::array<size_t,7> counts{};
};
inline std::optional<TaskReferenceReport> TaskReferenceDateReport(const TaskReferenceInput& input) {
  if(input.tasks.rows.empty()||input.tasks.rows.size()>100||input.reference<10101||input.reference>99991231)return std::nullopt;
  const auto canonical=TaskDateHeading(input.reference);
  if(ExplicitTaskDate(canonical)!=input.reference)return std::nullopt;
  const int base=TaskCalendarOrdinal(input.reference);
  struct Row{size_t pos;std::optional<int> days;};
  std::array<std::vector<Row>,7> groups;
  constexpr auto& labels=kTaskDeadlineLabels;
  TaskReferenceReport out;
  struct Owner {std::string key;std::array<size_t,7> counts{};size_t total=0,blank_status=0;};
  std::vector<Owner> owners;
  auto owner=[&](View key)->Owner& {
    auto it=std::find_if(owners.begin(),owners.end(),[&](const Owner& o){return o.key==key;});
    if(it!=owners.end())return *it;
    owners.push_back(Owner{std::string(key)});return owners.back();
  };
  for(size_t i=0;i<input.tasks.rows.size();++i){
    const auto choice=ClassifyTaskReferenceRow(input.tasks.rows[i],base);
    groups[choice.category].push_back({i,choice.days});++out.counts[choice.category];
    auto& o=owner(input.tasks.rows[i][1]);++o.total;++o.counts[choice.category];o.blank_status+=input.tasks.rows[i][3].empty();
  }
  for(size_t g=0;g<4;++g)std::stable_sort(groups[g].begin(),groups[g].end(),
    [](const Row& a,const Row& b){return a.days.value()<b.days.value();});
  out.summary="基準日による課題期限の確認\n基準日："+canonical+" / 全"+std::to_string(input.tasks.rows.size())+"件";
  for(size_t g=0;g<groups.size();++g){out.summary+='\n';out.summary+=labels[g];out.summary+=" "+std::to_string(out.counts[g])+"件";}
  out.summary+="\n※ 入力された年月日のみ暦日で比較（7日以内は基準日の翌日から7日後まで）。完了・対応済み表記のある行は別分類。実際の未完了・期限超過や営業日は断定しません。";
  out.tsv="基準日\t期限の分類\t基準日からの日数\t元No.";
  for(View field:kTaskLabels){out.tsv+='\t';out.tsv+=field;}
  for(size_t g=0;g<groups.size();++g){
    if(groups[g].empty())continue;
    out.summary+="\n\n【";out.summary+=labels[g];out.summary+="】";
    for(const auto& item:groups[g]){
      const auto& row=input.tasks.rows[item.pos];const auto pos=std::to_string(item.pos+1);
      std::string delta;
      if(item.days)delta=*item.days<0?std::to_string(-*item.days)+"日前":*item.days==0?"同日":std::to_string(*item.days)+"日後";
      out.tsv+='\n';out.tsv+=canonical;out.tsv+='\t';out.tsv+=labels[g];out.tsv+='\t';out.tsv+=delta;out.tsv+='\t';out.tsv+=pos;
      for(auto& field:row){out.tsv+='\t';out.tsv+=field;}
      out.summary+="\n■ No."+pos+" "+row[0];
      if(!delta.empty())out.summary+=" ("+delta+")";
      for(size_t field=1;field<row.size();++field){
        if(row[field].empty()&&field>=4)continue;
        out.summary+='\n';out.summary+=kTaskLabels[field];out.summary+="：";out.summary+=row[field].empty()?"（空欄）":row[field];
      }
    }
  }
  out.summary+="\n\n担当別期限集計では全入力行を担当の完全一致で集計。優先確認表は完了・対応済み表記がなく、入力期限が基準日以前または翌日から7日以内の行だけを担当別・期限順で表示します。";
  out.owner_tsv="基準日\t担当\t担当キー状態\t入力行数\t状態空欄";
  for(View label:labels){out.owner_tsv+='\t';out.owner_tsv+=label;}
  out.owner_tsv+="\t優先確認候補";
  out.priority_tsv="基準日\t担当キー状態\t期限の分類\t基準日からの日数\t元No.";
  for(View field:kTaskLabels){out.priority_tsv+='\t';out.priority_tsv+=field;}
  for(const auto& o:owners){
    auto& table=out.owner_tsv;table+='\n';table+=canonical;table+='\t';table+=o.key;table+='\t';
    table+=o.key.empty()?"空欄":"記入";table+='\t';table+=std::to_string(o.total);table+='\t';table+=std::to_string(o.blank_status);
    for(auto count:o.counts){table+='\t';table+=std::to_string(count);}
    table+='\t';table+=std::to_string(o.counts[0]+o.counts[1]+o.counts[2]);
    for(size_t g=0;g<3;++g)for(const auto& item:groups[g]){
      const auto& row=input.tasks.rows[item.pos];if(row[1]!=o.key)continue;
      auto& priority=out.priority_tsv;priority+='\n';priority+=canonical;priority+='\t';priority+=o.key.empty()?"空欄":"記入";
      priority+='\t';priority+=labels[g];priority+='\t';
      const int days=item.days.value();
      priority+=days<0?std::to_string(-days)+"日前":days==0?"同日":std::to_string(days)+"日後";
      priority+='\t';priority+=std::to_string(item.pos+1);
      for(const auto& field:row){priority+='\t';priority+=field;}
    }
  }
  if(out.summary.size()>32768||out.tsv.size()>32768||out.owner_tsv.size()>32768||out.priority_tsv.size()>32768)return std::nullopt;
  return out;
}

// Copy-ready subsets by the same explicit calendar classification. The
// source cells and original row IDs are retained, with the calculated day
// offset as a separate derived field. Completed status is only an input label.
struct TaskDeadlineExtract {std::array<std::string,7> tables;std::array<size_t,7> counts{};};
using TaskFilters=std::array<std::optional<std::string>,4>;
inline bool TaskMatchesFilters(const std::array<std::string,6>& row,const TaskFilters& filters){
  for(size_t i=0;i<filters.size();++i)if(filters[i]&&row[i]!=*filters[i])return false;
  return true;
}
inline std::optional<TaskDeadlineExtract> ExtractTaskDeadlineRows(const TaskReferenceInput& input,const TaskFilters& filters={}){
  for(const auto& value:filters)if(value&&!value->empty()&&!TaskCellSafe(*value))return std::nullopt;
  if(input.tasks.rows.empty()||input.tasks.rows.size()>100||input.reference<10101||input.reference>99991231)return std::nullopt;
  const auto canonical=TaskDateHeading(input.reference);
  if(ExplicitTaskDate(canonical)!=input.reference)return std::nullopt;
  const int base=TaskCalendarOrdinal(input.reference);
  struct Row {size_t pos;std::optional<int> days;};
  std::array<std::vector<Row>,7> groups;
  for(size_t i=0;i<input.tasks.rows.size();++i){
    const auto& row=input.tasks.rows[i];if(row[0].empty())return std::nullopt;
    for(const auto& field:row)if(!field.empty()&&!TaskCellSafe(field))return std::nullopt;
    if(!TaskMatchesFilters(row,filters))continue;
    const auto choice=ClassifyTaskReferenceRow(row,base);
    groups[choice.category].push_back({i,choice.days});
  }
  for(size_t i=0;i<4;++i)std::stable_sort(groups[i].begin(),groups[i].end(),
    [](const Row& a,const Row& b){return a.days.value()<b.days.value();});
  TaskDeadlineExtract out;
  std::string head="基準日\t期限の分類\t基準日からの日数\t元No.";
  for(View field:kTaskLabels){head+='\t';head+=field;}
  out.tables.fill(head);
  for(size_t i=0;i<groups.size();++i){
    out.counts[i]=groups[i].size();
    for(const auto& item:groups[i]){
      std::string days;
      if(item.days)days=*item.days<0?std::to_string(-*item.days)+"日前":*item.days==0?"同日":std::to_string(*item.days)+"日後";
      auto& table=out.tables[i];
      table+='\n';table+=canonical;table+='\t';table+=kTaskDeadlineLabels[i];table+='\t';
      table+=days;table+='\t';table+=std::to_string(item.pos+1);
      for(const auto& field:input.tasks.rows[item.pos]){table+='\t';table+=field;}
      if(table.size()>32768)return std::nullopt;
    }
  }
  return out;
}

// Compact read-only group counts, not a reconstructed task identity or
// inferred progress. Every input row, including duplicates and blanks,
// contributes exactly once to the exact owner/state pair.
inline std::optional<TaskRegister> ParseTaskMemoOrTable(View source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  if(source.starts_with("課題：")||source.starts_with("課題:"))return BuildTaskRegister(source);
  const auto memo=RegisterTableToMemo(source,"task-register");
  return memo?BuildTaskRegister(memo->text):std::nullopt;
}
// Explicit exact filters are supplied on dedicated leading lines. An
// omitted filter means all; a present empty value means actual blank,
// never the literal string （空欄）. No fuzzy or inferred status matching.
struct TaskScopeInput {
  TaskFilters filters;
  TaskRegister tasks;
};
inline constexpr std::array<View,4> kTaskScopeLabels={"抽出課題","抽出担当","抽出期限","抽出状態"};
inline std::optional<TaskScopeInput> ParseTaskScope(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  TaskScopeInput out;size_t count=0;
  while(!source.empty()){
    const size_t end=source.find('\n');View line=source.substr(0,end);
    if(line.ends_with('\r'))line.remove_suffix(1);
    size_t field=kTaskScopeLabels.size();View value;
    for(size_t i=0;i<kTaskScopeLabels.size();++i){
      const auto label=kTaskScopeLabels[i];if(!line.starts_with(label))continue;
      const auto rest=line.substr(label.size());
      if(rest.starts_with("：")){field=i;value=rest.substr(View("：").size());}
      else if(rest.starts_with(":")){field=i;value=rest.substr(1);}
    }
    if(field==kTaskScopeLabels.size())break;
    if(out.filters[field]||++count>kTaskScopeLabels.size())return std::nullopt;
    if(value.starts_with(" "))value.remove_prefix(1);
    if(!value.empty()&&!TaskCellSafe(value))return std::nullopt;
    out.filters[field]=std::string(value);
    if(end==View::npos)return std::nullopt;
    source.remove_prefix(end+1);
  }
  if(!count)return std::nullopt;
  while(source.starts_with("\n")||source.starts_with("\r\n"))source.remove_prefix(source.starts_with("\r\n")?2:1);
  const auto tasks=ParseTaskMemoOrTable(source);if(!tasks)return std::nullopt;
  out.tasks=std::move(*tasks);return out;
}
// A deadline extraction may additionally specify exact scope fields after
// its reference day. A malformed filter must not silently become all rows.
struct ScopedTaskDeadlineInput {TaskReferenceInput input;TaskFilters filters;};
inline std::optional<ScopedTaskDeadlineInput> ParseScopedTaskDeadline(View source){
  const auto reference=ParseTaskReferenceHeading(source);if(!reference)return std::nullopt;
  bool scoped=false;
  for(const auto label:kTaskScopeLabels)if(source.starts_with(label)){scoped=true;break;}
  if(scoped){
    auto scope=ParseTaskScope(source);if(!scope)return std::nullopt;
    return ScopedTaskDeadlineInput{{*reference,std::move(scope->tasks)},std::move(scope->filters)};
  }
  auto tasks=ParseTaskMemoOrTable(source);if(!tasks)return std::nullopt;
  return ScopedTaskDeadlineInput{{*reference,std::move(*tasks)},{}};
}
struct TaskScopeReport {std::string summary,tsv;size_t rows=0,selected=0;};
inline std::optional<TaskScopeReport> ExtractTaskScope(const TaskScopeInput& source){
  if(source.tasks.rows.empty()||source.tasks.rows.size()>100)return std::nullopt;
  bool has_filter=false;
  TaskScopeReport out;out.rows=source.tasks.rows.size();
  std::string description;
  for(size_t i=0;i<source.filters.size();++i){
    if(!source.filters[i])continue;
    const auto& filter=*source.filters[i];
    if(!filter.empty()&&!TaskCellSafe(filter))return std::nullopt;
    if(has_filter)description+=" / ";has_filter=true;
    description+=kTaskLabels[i];description+="＝";
    description+=filter.empty()?"（空欄）":"「"+filter+"」";
  }
  if(!has_filter)return std::nullopt;
  out.tsv="元No.";
  for(View field:kTaskLabels){out.tsv+='\t';out.tsv+=field;}
  std::string details;
  for(size_t i=0;i<source.tasks.rows.size();++i){
    const auto& row=source.tasks.rows[i];if(row[0].empty())return std::nullopt;
    for(const auto& cell:row)if(!cell.empty()&&!TaskCellSafe(cell))return std::nullopt;
    if(!TaskMatchesFilters(row,source.filters))continue;
    ++out.selected;const auto number=std::to_string(i+1);
    out.tsv+='\n';out.tsv+=number;
    details+="\n\n■ No."+number+" "+row[0];
    for(size_t j=0;j<row.size();++j){
      out.tsv+='\t';out.tsv+=row[j];
      if(j>=1){details+='\n';details+=kTaskLabels[j];details+="：";
        details+=row[j].empty()?"（空欄）":"「"+row[j]+"」";}
    }
  }
  out.summary="指定条件に一致する課題： "+std::to_string(out.selected)+"行 / 全"+std::to_string(out.rows)+"行";
  out.summary+="\n条件："+description+"\n※ 指定された入力値の完全一致で抽出。実際の進捗・期限は判断せず、同名行も元No.ごとに保持します。";
  if(!out.selected)out.summary+="\n該当行なし。";
  out.summary+=details;
  if(out.summary.size()>32768||out.tsv.size()>32768)return std::nullopt;
  return out;
}

struct TaskProgress {
  std::string summary,tsv;
  size_t rows=0,explicit_complete=0,blank_owner=0,blank_due=0,blank_state=0;
};
inline std::optional<TaskProgress> TaskProgressReport(const TaskRegister& source) {
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  struct State {std::string value;std::vector<size_t> indices;};
  struct Owner {std::string value;std::vector<State> states;size_t count=0,complete=0;};
  std::vector<Owner> owners;TaskProgress out;
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];
    if(row[0].empty())return std::nullopt;
    for(const auto& cell:row)if(!cell.empty()&&!TaskCellSafe(cell))return std::nullopt;
    const bool complete=row[3]=="完了"||row[3]=="対応済み";
    ++out.rows;out.explicit_complete+=complete;
    out.blank_owner+=row[1].empty();out.blank_due+=row[2].empty();out.blank_state+=row[3].empty();
    auto owner=std::find_if(owners.begin(),owners.end(),[&](const Owner& o){return o.value==row[1];});
    if(owner==owners.end()){owners.push_back({row[1],{},0,0});owner=owners.end()-1;}
    ++owner->count;owner->complete+=complete;
    auto state=std::find_if(owner->states.begin(),owner->states.end(),[&](const State& a){return a.value==row[3];});
    if(state==owner->states.end()){owner->states.push_back({row[3],{}});state=owner->states.end()-1;}
    state->indices.push_back(i+1);
  }
  out.summary="課題管理表の担当・状態別集計\n入力 "+std::to_string(out.rows)+"行 / 完了・対応済み表記 "+
      std::to_string(out.explicit_complete)+"行 / その他 "+std::to_string(out.rows-out.explicit_complete)+"行";
  out.summary+="\n空欄：担当 "+std::to_string(out.blank_owner)+"行 / 期限 "+std::to_string(out.blank_due)+"行 / 状態 "+std::to_string(out.blank_state)+"行";
  out.summary+="\n※ 入力行を完全一致の担当と状態で集計。重複課題名も別行として数え、実際の完了や未完了は推定しません。";
  out.tsv="担当\t状態\t行数\t完了表記\t元No.";
  const auto display=[](const std::string& value){return value.empty()?std::string("（空欄）"):"「"+value+"」";};
  for(const auto& owner:owners){
    out.summary+="\n\n【担当 "+display(owner.value)+"】 "+std::to_string(owner.count)+"行 / 完了表記 "+std::to_string(owner.complete)+"行";
    for(const auto& state:owner.states){
      std::string numbers;
      for(const auto index:state.indices){if(!numbers.empty())numbers+=',';numbers+=std::to_string(index);}
      const bool complete=state.value=="完了"||state.value=="対応済み";
      out.summary+="\n・状態 "+display(state.value)+"："+std::to_string(state.indices.size())+"行（No."+numbers+"）";
      out.tsv+='\n';out.tsv+=owner.value;out.tsv+='\t';out.tsv+=state.value;out.tsv+='\t';
      out.tsv+=std::to_string(state.indices.size());out.tsv+='\t';out.tsv+=complete?"あり":"なし";out.tsv+='\t';out.tsv+=numbers;
    }
  }
  if(out.summary.size()>32768||out.tsv.size()>32768)return std::nullopt;
  return out;
}

// Carry forward every row except the two exact explicit completion labels.
// No task is removed from the supplied input and no owner, date, status or
// action is inferred. Both output tables use the importable task schema.
// Mapping is a separate audit table so duplicate titles are never conflated.
inline constexpr std::array<View,3> kTaskCarryForwardLabels={
  "次回用・完了表記なし","別保管用・完了表記あり","全行・元記録対応表"};
struct TaskCarryForward {
  std::array<std::string,3> tables;
  size_t carry=0,archive=0;
};
inline std::optional<TaskCarryForward> TaskCarryForwardReport(const TaskRegister& source){
  if(source.rows.empty()||source.rows.size()>100)return std::nullopt;
  TaskCarryForward out;
  for(auto label:kTaskLabels){if(!out.tables[0].empty())out.tables[0]+='\t';out.tables[0]+=label;}
  out.tables[1]=out.tables[0];
  out.tables[2]="区分\t新表行No.\t元行No.";
  for(auto label:kTaskLabels){out.tables[2]+='\t';out.tables[2]+=label;}
  auto append_cells=[](std::string& table,const auto& row,bool leading){
    for(size_t j=0;j<row.size();++j){if(j||leading)table+='\t';table+=row[j];}
  };
  for(size_t i=0;i<source.rows.size();++i){
    const auto& row=source.rows[i];
    if(row[0].empty())return std::nullopt;
    for(const auto& cell:row)if(!cell.empty()&&!TaskCellSafe(cell))return std::nullopt;
    const bool complete=row[3]=="完了"||row[3]=="対応済み";
    auto& table=out.tables[complete?1:0];
    const auto number=complete?++out.archive:++out.carry;
    table+='\n';append_cells(table,row,false);
    auto& mapping=out.tables[2];mapping+='\n';
    mapping+=complete?"完了表記あり":"完了表記なし";
    mapping+='\t';mapping+=std::to_string(number);mapping+='\t';mapping+=std::to_string(i+1);
    append_cells(mapping,row,true);
    for(const auto& value:out.tables)if(value.size()>32768)return std::nullopt;
  }
  // An empty subset intentionally has only its header; every nonempty
  // subset must round-trip through the *existing* strict task importer.
  for(size_t k=0;k<2;++k){
    const size_t expected=k?out.archive:out.carry;
    if(!expected)continue;
    const auto parsed=ParseTaskMemoOrTable(out.tables[k]);
    if(!parsed||parsed->rows.size()!=expected)return std::nullopt;
    size_t j=0;
    for(const auto& row:source.rows){
      const bool complete=row[3]=="完了"||row[3]=="対応済み";
      if(complete==(k==1)&&parsed->rows[j++]!=row)return std::nullopt;
    }
  }
  return out;
}

// A separate task comparison. A title must be unique on both sides;
// mutable owner/deadline/status are never used as identities or guessed.
struct TaskComparisonInput {TaskRegister previous,current;};
inline std::optional<TaskComparisonInput> ParseTaskComparison(View source) {
  if(source.empty()||source.size()>32768)return std::nullopt;
  std::array<std::string,2> parts;
  int section=-1;
  while(!source.empty()){
    const size_t end=source.find('\n');View line=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line=="【前回】"){if(section!=-1)return std::nullopt;section=0;continue;}
    if(line=="【今回】"){if(section!=0||parts[0].empty())return std::nullopt;section=1;continue;}
    if(section<0)return std::nullopt;
    if(line.empty()&&parts[section].empty())continue;
    parts[section]+=line;parts[section]+='\n';
  }
  if(section!=1||parts[1].empty())return std::nullopt;
  auto parse=[](std::string& value)->std::optional<TaskRegister>{
    while(value.ends_with("\n"))value.pop_back();
    if(value.starts_with("課題：")||value.starts_with("課題:"))return BuildTaskRegister(value);
    const auto memo=RegisterTableToMemo(value,"task-register");
    return memo?BuildTaskRegister(memo->text):std::nullopt;
  };
  auto previous=parse(parts[0]),current=parse(parts[1]);
  if(!previous||!current)return std::nullopt;
  return TaskComparisonInput{std::move(*previous),std::move(*current)};
}
inline constexpr std::array<View,16> kTaskComparisonLabels={
  "一致","変更あり","前回のみ","今回のみ","重複課題・比較保留","完了表記に変更","完了表記がなくなった",
  "担当変更","期限変更","状態変更","対応変更","補足変更",
  "担当が空欄になった","期限が空欄になった","担当が記入された","期限が記入された"
};
inline constexpr std::array<View,2> kTaskRollupLabels={"担当別比較集計","期限別比較集計"};
struct TaskComparison {
  std::string summary,tsv;
  std::array<std::string,kTaskComparisonLabels.size()> tables;
  std::array<size_t,5> counts{};
  size_t newly_completed=0,completion_removed=0;
  std::array<size_t,9> field_changes{};
  std::array<std::string,kTaskRollupLabels.size()> rollups;
};
inline std::optional<TaskComparison> CompareTaskRegisters(const TaskComparisonInput& input) {
  const auto& before=input.previous.rows;const auto& after=input.current.rows;
  if(before.empty()||after.empty()||before.size()>100||after.size()>100)return std::nullopt;
  using Row=std::array<std::string,6>;
  auto count=[](const auto& rows,const Row& key){
    return std::count_if(rows.begin(),rows.end(),[&](const Row& row){return row[0]==key[0];});
  };
  auto complete=[](View status){return status=="完了"||status=="対応済み";};
  constexpr auto& states=kTaskComparisonLabels;
  TaskComparison out;
  // Owner and deadline are mutable, not identities. Count each side separately;
  // only an exact unique matched title can contribute to movement columns.
  struct Group {
    std::string key;
    // rows, explicit completion, blank status, blank owner, blank deadline,
    // exact match, changed, this side only, duplicate held.
    std::array<std::array<size_t,9>,2> side{};
    size_t entered=0,left=0,completed_here=0,completion_removed_here=0;
  };
  std::array<std::vector<Group>,2> groups;
  auto group=[&](size_t kind,View key)->Group&{
    auto& rows=groups[kind];
    auto it=std::find_if(rows.begin(),rows.end(),[&](const Group& g){return g.key==key;});
    if(it!=rows.end())return *it;
    rows.push_back(Group{std::string(key)});return rows.back();
  };
  for(size_t kind=0;kind<groups.size();++kind){
    for(size_t side=0;side<2;++side)for(const auto& row:side==0?before:after){
      auto& v=group(kind,row[kind+1]).side[side];
      ++v[0];v[1]+=complete(row[3]);v[2]+=row[3].empty();v[3]+=row[1].empty();v[4]+=row[2].empty();
    }
  }
  out.tsv="比較状態\t前回No.\t今回No.\t課題\t完了表記の変化\t変更項目";
  for(size_t j=1;j<kTaskLabels.size();++j){
    out.tsv+="\t前回";out.tsv+=kTaskLabels[j];out.tsv+="\t今回";out.tsv+=kTaskLabels[j];
  }
  out.tables.fill(out.tsv);
  std::vector<bool> used(after.size(),false);
  std::string details;
  auto add=[&](size_t category,int a,int b){
    ++out.counts[category];
    const Row* old=a>=0?&before[a]:nullptr;
    const Row* now=b>=0?&after[b]:nullptr;
    const Row& row=old?*old:*now;
    for(size_t kind=0;kind<groups.size();++kind){
      const size_t idx=category==0?5:category==1?6:category==4?8:7;
      if(old)++group(kind,(*old)[kind+1]).side[0][idx];
      if(now)++group(kind,(*now)[kind+1]).side[1][idx];
      if(old&&now){
        if((*old)[kind+1]!=(*now)[kind+1]){
          ++group(kind,(*old)[kind+1]).left;
          ++group(kind,(*now)[kind+1]).entered;
        }
        auto& current=group(kind,(*now)[kind+1]);
        if(!complete((*old)[3])&&complete((*now)[3]))++current.completed_here;
        if(complete((*old)[3])&&!complete((*now)[3]))++current.completion_removed_here;
      }
    }
    std::string transition,changed;
    if(old&&now){
      if(!complete((*old)[3])&&complete((*now)[3])){++out.newly_completed;transition="完了表記あり";}
      if(complete((*old)[3])&&!complete((*now)[3])){++out.completion_removed;transition="完了表記なし";}
      for(size_t j=1;j<row.size();++j)if((*old)[j]!=(*now)[j]){
        if(!changed.empty())changed+=" / ";changed+=kTaskLabels[j];
      }
    }
    const std::string a_no=old?std::to_string(a+1):"",b_no=now?std::to_string(b+1):"";
    std::string line;
    line+='\n';line+=states[category];line+='\t';line+=a_no;line+='\t';line+=b_no;
    line+='\t';line+=row[0];line+='\t';line+=transition;line+='\t';line+=changed;
    for(size_t j=1;j<row.size();++j){
      line+='\t';if(old)line+=(*old)[j];line+='\t';if(now)line+=(*now)[j];
    }
    out.tsv+=line;out.tables[category]+=line;
    if(transition=="完了表記あり")out.tables[5]+=line;
    if(transition=="完了表記なし")out.tables[6]+=line;
    // These overlapping, exact subsets retain the full old/new row and No.
    // Never infer a change for an unmatched or ambiguous task.
    if(category==1&&old&&now){
      auto subset=[&](size_t index){out.tables[7+index]+=line;++out.field_changes[index];};
      for(size_t j=1;j<row.size();++j)if((*old)[j]!=(*now)[j])subset(j-1);
      for(size_t j=1;j<=2;++j){
        if(!(*old)[j].empty()&&(*now)[j].empty())subset(4+j);
        if((*old)[j].empty()&&!(*now)[j].empty())subset(6+j);
      }
    }
    if(!category)return;
    details+="\n\n■ ";details+=states[category];details+="："+row[0];
    details+="\n前回No."+(old?a_no:"なし")+" / 今回No."+(now?b_no:"なし");
    if(!transition.empty())details+="\n"+transition;
    for(size_t j=1;j<row.size();++j){
      if(old&&now&&(*old)[j]==(*now)[j])continue;
      details+='\n';details+=kTaskLabels[j];details+="：";
      if(old&&now){
        details+=(*old)[j].empty()?"（空欄）":"「"+(*old)[j]+"」";
        details+=" → ";details+=(*now)[j].empty()?"（空欄）":"「"+(*now)[j]+"」";
      }else details+=row[j].empty()?"（空欄）":row[j];
    }
  };
  for(size_t i=0;i<before.size();++i){
    const auto& row=before[i];const auto old_count=count(before,row),new_count=count(after,row);
    if(old_count>1||new_count>1){add(4,int(i),-1);continue;}
    if(!new_count){add(2,int(i),-1);continue;}
    const auto it=std::find_if(after.begin(),after.end(),[&](const Row& other){return row[0]==other[0];});
    const size_t j=static_cast<size_t>(it-after.begin());used[j]=true;
    add(row==*it?0:1,int(i),int(j));
  }
  for(size_t j=0;j<after.size();++j)if(!used[j]){
    const auto& row=after[j];add(count(before,row)>1||count(after,row)>1?4:3,-1,int(j));
  }
  out.summary="課題管理表の前回・今回比較\n前回 "+std::to_string(before.size())+"件 / 今回 "+std::to_string(after.size())+"件";
  for(size_t i=0;i<out.counts.size();++i){out.summary+='\n';out.summary+=states[i];out.summary+=" "+std::to_string(out.counts[i])+(i==4?"行":"件");}
  out.summary+="\n完了表記に変更 "+std::to_string(out.newly_completed)+"件 / 完了表記がなくなった "+std::to_string(out.completion_removed)+"件";
  out.summary+="\n変更項目別（重複あり）";
  for(size_t i=0;i<out.field_changes.size();++i){
    out.summary+='\n';out.summary+=states[7+i];out.summary+=" "+std::to_string(out.field_changes[i])+"件";
  }
  out.summary+="\n※ 課題名の完全一致かつ双方で一意の行のみ比較。重複、改名、片側のみの行は自動対応付けしません。完了表記は入力値だけを比較し、実際の完了や削除は断定しません。";
  out.summary+="\n担当別・期限別集計は前回側／今回側の入力行を分け、双方一意の課題だけが集計区分間の移動として数えられます。期限は入力文字列の完全一致で、日付の解釈はしません。";
  out.summary+=details;
  constexpr std::array<View,9> labels={"入力行数","完了表記","状態空欄","担当空欄","期限空欄","一致行数","変更行数","片側のみ行数","重複保留行数"};
  for(size_t kind=0;kind<groups.size();++kind){
    auto& table=out.rollups[kind];
    table=kind==0?"担当":"期限";table+="\tキー状態";
    for(size_t side=0;side<2;++side)for(auto label:labels){
      table+='\t';table+=side==0?"前回":"今回";table+=label;
    }
    table+="\t区分に入った一意課題\t区分から出た一意課題\t今回区分で完了表記に変更\t今回区分で完了表記がなくなった";
    for(const auto& g:groups[kind]){
      table+='\n';table+=g.key;table+='\t';table+=g.key.empty()?"空欄":"記入";
      for(const auto& side:g.side)for(auto count:side){table+='\t';table+=std::to_string(count);}
      for(auto count:{g.entered,g.left,g.completed_here,g.completion_removed_here}){table+='\t';table+=std::to_string(count);}
    }
    if(table.size()>32768)return std::nullopt;
  }
  if(out.summary.size()>32768||out.tsv.size()>32768)return std::nullopt;
  for(const auto& table:out.tables)if(table.size()>32768)return std::nullopt;
  return out;
}

// Explicit task dependency map. This is a local review aid, not an
// execution plan, approval check or claim that a task really completed.
// No dependency or status is inferred from prose, names or dates.
inline constexpr std::array<View,7> kTaskDependencyLabels={
    "前提確認概要","全作業の判定","前提条件を満たす未着手候補",
    "前提待ち・保留・矛盾の作業","前提ID別の参照確認",
    "依存関係上の段階","後続作業への影響範囲"};
struct TaskDependencyReview{std::array<std::string,7> outputs;};
inline std::optional<TaskDependencyReview> ReviewTaskDependencies(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  const auto next=[&](){
    const auto p=source.find('\n');View line=source.substr(0,p);
    source.remove_prefix(p==View::npos?source.size():p+1);
    if(line.ends_with('\r'))line.remove_suffix(1);return line;
  };
  auto safe=[](View value){return value.empty()||(TaskCellSafe(value)&&value.find('"')==View::npos);};
  auto id_ok=[](View id){
    if(id.empty()||id.size()>64)return false;
    auto alnum=[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9');};
    return alnum(id.front())&&std::all_of(id.begin(),id.end(),[&](char c){
      return alnum(c)||c=='.'||c=='_'||c=='-';
    });
  };
  constexpr std::array<View,5> required={"ID","作業","担当","状態","前提ID"};
  constexpr std::array<View,6> extra={"元データ行","前提判定","依存段階","直接前提数","未完了の前提元行","確認理由"};
  const auto header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<required.size()||heads.size()>32)return std::nullopt;
  std::array<size_t,5> fields{};fields.fill(heads.size());
  for(size_t i=0;i<heads.size();++i){
    if(heads[i].empty()||!safe(heads[i])||
       std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i||
       std::find(extra.begin(),extra.end(),heads[i])!=extra.end())return std::nullopt;
    for(size_t j=0;j<required.size();++j)if(heads[i]==required[j])fields[j]=i;
  }
  for(auto x:fields)if(x==heads.size())return std::nullopt;
  enum State {kUnknown,kTodo,kRunning,kDone,kHeld};
  struct Edge {View id;std::vector<size_t> refs;View status;};
  struct Row {
    View line,id,work,owner,state,deps;State mode=kUnknown;
    bool valid_id=false,structural=true,record=true,cycle=false,graph_ok=false,contradiction=false;
    size_t level=0;
    std::vector<Edge> edges;
    std::vector<size_t> links;
    std::string why,waiting;
    View verdict;
  };
  std::vector<Row> rows;
  std::map<View,std::vector<size_t>> by_id;
  auto reason=[](Row& row,View what){
    if(!row.why.empty())row.why+=" / ";row.why+=what;
  };
  while(!source.empty()){
    if(rows.size()>=100)return std::nullopt;
    const auto line=next();const auto cells=RegisterTSVCells(line);
    if(line.empty()||cells.size()!=heads.size())return std::nullopt;
    for(auto cell:cells)if(!safe(cell))return std::nullopt;
    Row row;
    row.line=line;row.id=cells[fields[0]];row.work=cells[fields[1]];row.owner=cells[fields[2]];
    row.state=cells[fields[3]];row.deps=cells[fields[4]];
    row.valid_id=id_ok(row.id);
    if(!row.valid_id){row.structural=false;reason(row,row.id.empty()?"ID空欄":"ID形式不正");}
    else by_id[row.id].push_back(rows.size());
    if(row.work.empty()){row.record=false;reason(row,"作業未記入");}
    if(row.state=="未着手")row.mode=kTodo;
    else if(row.state=="進行中")row.mode=kRunning;
    else if(row.state=="完了")row.mode=kDone;
    else if(row.state=="保留")row.mode=kHeld;
    else{row.record=false;reason(row,row.state.empty()?"状態空欄":"状態対象外");}
    rows.push_back(std::move(row));
  }
  if(rows.empty())return std::nullopt;
  const size_t n=rows.size();
  auto refs=[](const std::vector<size_t>& items){
    std::string out;
    for(size_t i:items){if(!out.empty())out+=",";out+=std::to_string(i+1);}
    return out;
  };
  for(size_t i=0;i<n;++i){
    auto& row=rows[i];
    if(row.valid_id&&by_id.at(row.id).size()!=1){row.structural=false;reason(row,"ID重複");}
    if(row.deps=="なし")continue;
    if(row.deps.empty()){
      row.structural=false;reason(row,"前提未記入（なしと区別）");row.edges.push_back({{},{},"前提未記入"});continue;
    }
    View remaining=row.deps;
    for(;;){
      if(row.edges.size()>=12)return std::nullopt;
      const auto p=remaining.find(',');const auto id=remaining.substr(0,p);
      Edge edge{};
      if(!id_ok(id)){
        // Never export an unsafe or malformed subcell separately. The
        // original full dependency cell remains in the all-rows report.
        edge.status="前提ID形式不正";row.structural=false;reason(row,edge.status);
      }else{
        edge.id=id;
        if(std::any_of(row.edges.begin(),row.edges.end(),[&](const Edge& e){return e.id==id;})){
          edge.status="前提ID重複指定";row.structural=false;reason(row,edge.status);
        }else{
          const auto found=by_id.find(id);
          if(found==by_id.end()){edge.status="前提ID未収録";row.structural=false;reason(row,edge.status);}
          else{
            edge.refs=found->second;
            if(edge.refs.size()!=1){edge.status="前提ID重複";row.structural=false;reason(row,edge.status);}
            else{edge.status="一意照合";row.links.push_back(edge.refs.front());}
          }
        }
      }
      row.edges.push_back(std::move(edge));
      if(p==View::npos)break;remaining.remove_prefix(p+1);
    }
  }
  // Reachability is exact for the explicitly resolved edges. No inferred
  // ordering. Cycles and all tasks depending on one are held separately;
  // duplicate/missing references never turn into zero prerequisites.
  std::vector<std::vector<bool>> reach(n,std::vector<bool>(n,false));
  for(size_t i=0;i<n;++i)for(auto j:rows[i].links)reach[i][j]=true;
  for(size_t k=0;k<n;++k)for(size_t i=0;i<n;++i)if(reach[i][k])
    for(size_t j=0;j<n;++j)if(reach[k][j])reach[i][j]=true;
  for(size_t i=0;i<n;++i)rows[i].cycle=reach[i][i];
  for(size_t i=0;i<n;++i){
    auto& row=rows[i];std::vector<size_t> broken,cycles,unclear,waiting;
    for(size_t j=0;j<n;++j)if(i!=j&&reach[i][j]){
      if(!rows[j].structural)broken.push_back(j);
      if(rows[j].cycle)cycles.push_back(j);
      if(!rows[j].record)unclear.push_back(j);
      if(rows[j].mode!=kDone)waiting.push_back(j);
    }
    row.waiting=refs(waiting);
    row.graph_ok=row.structural&&!row.cycle&&broken.empty()&&cycles.empty();
    if(row.cycle)reason(row,"循環の構成行");
    if(!broken.empty())reason(row,"構造保留の前提元行 "+refs(broken));
    if(!cycles.empty())reason(row,"循環前提元行 "+refs(cycles));
    if(!unclear.empty())reason(row,"記録保留の前提元行 "+refs(unclear));
    // A claimed started/finished task with incomplete predecessors is a
    // record conflict, not evidence that the task actually ran or failed.
    row.contradiction=row.graph_ok&&row.record&&unclear.empty()&&
        (row.mode==kDone||row.mode==kRunning)&&!waiting.empty();
    if(row.contradiction)reason(row,"進行・完了記載と未完了前提の不一致");
    if(!row.graph_ok)row.verdict="構造保留";
    else if(!row.record||!unclear.empty())row.verdict="記録保留";
    else if(row.contradiction)row.verdict="記録矛盾";
  }
  for(size_t i=0;i<n;++i){
    auto& row=rows[i];std::vector<size_t> conflicts;
    for(size_t j=0;j<n;++j)if(i!=j&&reach[i][j]&&rows[j].contradiction)conflicts.push_back(j);
    if(!conflicts.empty()){
      reason(row,"記録矛盾の前提元行 "+refs(conflicts));
      if(row.verdict.empty())row.verdict="記録保留";
    }
    if(row.verdict.empty()){
      if(row.mode==kDone)row.verdict="完了記載";
      else if(row.mode==kHeld)row.verdict="保留記載";
      else if(!row.waiting.empty())row.verdict="前提待ち";
      else if(row.mode==kRunning)row.verdict="進行中記載";
      else if(row.mode==kTodo)row.verdict="前提条件充足";
      else return std::nullopt;
    }
    if(!row.waiting.empty())reason(row,"未完了前提元行 "+row.waiting);
    if(row.owner.empty())reason(row,"担当未記入");
  }
  // Stages are graph depth from a root with an explicit 'なし', not
  // dates, durations, staffing capacity, approval or a proposed execution.
  for(size_t pass=0;pass<n;++pass)for(auto& row:rows){
    if(!row.graph_ok||row.level)continue;
    size_t level=1;bool ready=true;
    for(auto j:row.links){if(!rows[j].level){ready=false;break;}level=std::max(level,rows[j].level+1);}
    if(ready)row.level=level;
  }
  TaskDependencyReview result;
  auto& [summary,all,ready,held,edges,layers,impact]=result.outputs;
  const std::string table_header="元データ行\t前提判定\t依存段階\t直接前提数\t未完了の前提元行\t確認理由\t"+std::string(header);
  all=ready=held=layers=table_header;
  edges="元データ行\t作業ID\t前提番号\t前提ID\t照合\t参照元行\t参照先の入力状態\t参照先の前提判定";
  impact="元データ行\t作業ID\t前提判定\t直接後続数\t直接後続元行\t全後続数\t全後続元行";
  const auto row_text=[&](size_t i){
    const auto& r=rows[i];
    return std::to_string(i+1)+"\t"+std::string(r.verdict)+"\t"+
      (r.level?std::to_string(r.level):"")+"\t"+
      (r.deps=="なし"?"0":r.deps.empty()?"":std::to_string(r.edges.size()))+"\t"+
      r.waiting+"\t"+r.why+"\t"+std::string(r.line);
  };
  constexpr std::array<View,8> classifications={"前提条件充足","進行中記載","完了記載",
      "前提待ち","保留記載","構造保留","記録保留","記録矛盾"};
  std::array<size_t,8> counts{};size_t no_owner=0,cycle_members=0,max_level=0;
  for(size_t i=0;i<n;++i){
    const auto& row=rows[i];
    const auto cls=std::find(classifications.begin(),classifications.end(),row.verdict);
    if(cls==classifications.end()||(row.graph_ok&&!row.level))return std::nullopt;
    ++counts[cls-classifications.begin()];no_owner+=row.owner.empty();cycle_members+=row.cycle;
    all+="\n"+row_text(i);
    if(row.verdict=="前提条件充足")ready+="\n"+row_text(i);
    else if(row.verdict!="完了記載"&&row.verdict!="進行中記載")held+="\n"+row_text(i);
    max_level=std::max(max_level,row.level);
    for(size_t k=0;k<row.edges.size();++k){
      const auto& e=row.edges[k];
      edges+="\n"+std::to_string(i+1)+"\t"+(row.valid_id?std::string(row.id):"")+"\t"+std::to_string(k+1)+"\t"+
        std::string(e.id)+"\t"+std::string(e.status)+"\t"+refs(e.refs)+"\t";
      if(e.refs.size()==1)edges+=rows[e.refs.front()].state;
      edges+='\t';if(e.refs.size()==1)edges+=rows[e.refs.front()].verdict;
    }
    if(row.valid_id&&by_id.at(row.id).size()==1){
      std::vector<size_t> direct,all_after;
      for(size_t j=0;j<n;++j)if(i!=j){
        if(std::find(rows[j].links.begin(),rows[j].links.end(),i)!=rows[j].links.end())direct.push_back(j);
        if(reach[j][i])all_after.push_back(j);
      }
      impact+="\n"+std::to_string(i+1)+"\t"+std::string(row.id)+"\t"+std::string(row.verdict)+"\t"+
          std::to_string(direct.size())+"\t"+refs(direct)+"\t"+std::to_string(all_after.size())+"\t"+refs(all_after);
    }
  }
  for(size_t stage=1;stage<=max_level;++stage)for(size_t i=0;i<n;++i)
    if(rows[i].level==stage)layers+="\n"+row_text(i);
  summary="作業前提の入力記録："+std::to_string(n)+"行";
  for(size_t i=0;i<classifications.size();++i)
    summary+="\n"+std::string(classifications[i])+" "+std::to_string(counts[i])+"行";
  summary+="\n循環の構成行 "+std::to_string(cycle_members)+"行 / 担当未記入 "+std::to_string(no_owner)+"行";
  summary+="\n依存段階の最大 "+std::to_string(max_level)+"（構造を確認できた行のみ）";
  summary+="\n前提IDは半角のIDをカンマ区切りで完全一致。なし・空欄は別。完了・進行中は記載のみです。";
  summary+="\n前提条件充足は着手指示・承認ではありません。後続範囲は一意に照合できた入力リンクのみで、欠落や重複も含まないため部分的な場合があります。";
  summary+="\n元データ行は見出しの次を1行目とします。日程・実際の完了・優先順位・担当者の空きは推定しません。";
  for(const auto& output:result.outputs)if(output.size()>32768)return std::nullopt;
  return result;
}

// Audit an explicitly named column of plain TSV. No numeric/type inference,
// trim, case folding, deduplication, sorting or mutation of source rows.
inline constexpr std::array<View,4> kTableValueAuditLabels={
  "集計概要","値別件数","重複値の元行","空欄の元行"
};
struct TableValueAudit {std::array<std::string,4> outputs;};
inline std::optional<TableValueAudit> AuditTableValues(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  const auto next=[&](){
    const auto end=source.find('\n');
    View line=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    return line;
  };
  View directive=next();
  if(directive.starts_with("集計列："))directive.remove_prefix(View("集計列：").size());
  else if(directive.starts_with("集計列:"))directive.remove_prefix(View("集計列:").size());
  else return std::nullopt;
  if(directive.empty()||source.empty())return std::nullopt;
  const View header=next();
  const auto heads=RegisterTSVCells(header);
  if(heads.empty()||heads.size()>32)return std::nullopt;
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  size_t selected=heads.size();
  for(size_t i=0;i<heads.size();++i){
    const View h=heads[i];
    if(h.empty()||h=="元データ行"||!safe(h)||
       std::find(heads.begin(),heads.begin()+i,h)!=heads.begin()+i)return std::nullopt;
    if(h==directive)selected=i;
  }
  if(selected==heads.size())return std::nullopt;
  struct Group {View value;size_t count=0;std::string indices;};
  struct Row {View line;size_t group;};
  std::vector<Group> groups;std::vector<Row> rows;
  while(!source.empty()){
    if(rows.size()>=500)return std::nullopt;
    const View line=next();
    // A wholly empty single-column row is ambiguous in a paste, including
    // a terminal newline. Require a tabular row or an explicit nonempty cell.
    if(line.empty())return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size())return std::nullopt;
    for(const auto cell:cells)if(!safe(cell))return std::nullopt;
    const View value=cells[selected];
    auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& g){return g.value==value;});
    if(it==groups.end()){groups.push_back({value});it=groups.end()-1;}
    if(it->count++)it->indices+=",";
    it->indices+=std::to_string(rows.size()+1);
    rows.push_back({line,static_cast<size_t>(it-groups.begin())});
  }
  if(rows.empty())return std::nullopt;
  TableValueAudit result;
  auto& [summary,counts,duplicates,blanks]=result.outputs;
  counts="値\t入力状態\t件数\t元データ行";
  duplicates="元データ行\t"+std::string(header);
  blanks=duplicates;
  size_t empty=0,distinct=0,duplicate_keys=0,duplicate_rows=0;
  for(const auto& g:groups){
    counts+='\n';counts+=g.value;counts+='\t';
    counts+=g.value.empty()?"空欄":"記入";
    counts+='\t';counts+=std::to_string(g.count);counts+='\t';counts+=g.indices;
    if(g.value.empty())empty=g.count;
    else {++distinct;if(g.count>1){++duplicate_keys;duplicate_rows+=g.count;}}
  }
  for(size_t i=0;i<rows.size();++i){
    const auto& row=rows[i];const auto& g=groups[row.group];
    auto* out=g.value.empty()?&blanks:g.count>1?&duplicates:nullptr;
    if(out){*out+='\n';*out+=std::to_string(i+1);*out+='\t';*out+=row.line;}
  }
  summary="列の値別集計："+std::string(directive)+"\n入力 "+std::to_string(rows.size())+
    "行 / 記入 "+std::to_string(rows.size()-empty)+"行 / 空欄 "+std::to_string(empty)+
    "行\n異なる記入値 "+std::to_string(distinct)+"種類\n重複値 "+std::to_string(duplicate_keys)+
    "種類（"+std::to_string(duplicate_rows)+"行）\n元データ行は見出しの次を1行目とします。"+
    "空欄は重複と別に扱い、大文字小文字・全角半角・先頭ゼロ・前後の空白を区別します。";
  for(const auto& out:result.outputs)if(out.size()>32768)return std::nullopt;
  return result;
}
// Compare any two plain TSV tables with an explicitly named, exact key.
// Matching headers may be reordered, but no field is guessed or dropped.
// Empty keys or a duplicate on either side hold *all* associated rows.
inline constexpr std::array<View,5> kGenericTableComparisonLabels={
  "比較概要","変更項目","前回のみ","今回のみ","照合保留"
};
inline constexpr std::array<View,2> kGenericChangePlanLabels={"変更行・今回値","変更行・前回値"};
struct GenericTableComparison {std::array<std::string,5> outputs;std::array<std::string,2> plans;};
inline std::optional<GenericTableComparison> CompareGenericTables(View source,bool include_plans=false){
  if(source.empty()||source.size()>32768)return std::nullopt;
  const auto next=[&](){
    const auto end=source.find('\n');View line=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;
  };
  View key=next();
  if(key.starts_with("照合列："))key.remove_prefix(View("照合列：").size());
  else if(key.starts_with("照合列:"))key.remove_prefix(View("照合列:").size());
  else return std::nullopt;
  using Row=std::vector<View>;
  const auto keys=RegisterTSVCells(key);
  auto marker=next();Row requested;
  if(marker.starts_with("比較列：")||marker.starts_with("比較列:")){
    marker.remove_prefix(marker.starts_with("比較列：")?View("比較列：").size():View("比較列:").size());
    requested=RegisterTSVCells(marker);marker=next();
    if(requested.empty()||requested.size()>32)return std::nullopt;
  }
  if(keys.empty()||keys.size()>4||marker!="【前回】"||source.empty())return std::nullopt;
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  const View header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  std::vector<size_t> keycols,comparecols;
  const auto valid_names=[&](const Row& names){
    for(size_t i=0;i<names.size();++i)if(names[i].empty()||!safe(names[i])||
      std::find(names.begin(),names.begin()+i,names[i])!=names.begin()+i)return false;
    return true;
  };
  if(!valid_names(keys)||!valid_names(requested))return std::nullopt;
  for(size_t i=0;i<heads.size();++i){
    const View h=heads[i];
    if(h.empty()||h=="照合側"||h=="保留理由"||h=="元データ行"||!safe(h)||
       std::find(heads.begin(),heads.begin()+i,h)!=heads.begin()+i)return std::nullopt;

  }
  for(View k:keys){const auto it=std::find(heads.begin(),heads.end(),k);
    if(it==heads.end())return std::nullopt;keycols.push_back(static_cast<size_t>(it-heads.begin()));}
  const auto is_key=[&](size_t j){return std::find(keycols.begin(),keycols.end(),j)!=keycols.end();};
  if(requested.empty()){for(size_t i=0;i<heads.size();++i)if(!is_key(i))comparecols.push_back(i);}
  else for(View col:requested){const auto it=std::find(heads.begin(),heads.end(),col);
    if(it==heads.end())return std::nullopt;const auto j=static_cast<size_t>(it-heads.begin());
    if(is_key(j))return std::nullopt;comparecols.push_back(j);}
  if(comparecols.empty())return std::nullopt;
  std::array<std::vector<Row>,2> rows;
  auto valid_row=[&](View text)->std::optional<Row>{
    if(text.empty())return std::nullopt;
    auto r=RegisterTSVCells(text);
    if(r.size()!=heads.size())return std::nullopt;
    for(const auto cell:r)if(!safe(cell))return std::nullopt;
    return r;
  };
  bool found=false;
  while(!source.empty()){
    const View line=next();
    if(line=="【今回】"){found=true;break;}
    if(rows[0].size()>=500)return std::nullopt;
    auto row=valid_row(line);if(!row)return std::nullopt;
    rows[0].push_back(std::move(*row));
  }
  if(!found||source.empty())return std::nullopt;
  const auto newheads=RegisterTSVCells(next());
  if(newheads.size()!=heads.size())return std::nullopt;
  std::vector<size_t> reorder;
  for(const auto h:heads){
    const auto it=std::find(newheads.begin(),newheads.end(),h);
    if(it==newheads.end()||std::find(it+1,newheads.end(),h)!=newheads.end())return std::nullopt;
    reorder.push_back(static_cast<size_t>(it-newheads.begin()));
  }
  while(!source.empty()){
    if(rows[1].size()>=500)return std::nullopt;
    auto row=valid_row(next());if(!row)return std::nullopt;
    Row canonical;for(const size_t i:reorder)canonical.push_back((*row)[i]);
    rows[1].push_back(std::move(canonical));
  }
  const auto make_key=[&](const Row& row){Row tuple;for(auto j:keycols)tuple.push_back(row[j]);return tuple;};
  const auto incomplete=[](const Row& tuple){return std::any_of(tuple.begin(),tuple.end(),[](View v){return v.empty();});};
  struct Group {Row key;std::array<std::vector<size_t>,2> indices;};
  std::vector<Group> groups;
  std::array<std::vector<size_t>,2> row_group;
  for(size_t side=0;side<2;++side)for(size_t i=0;i<rows[side].size();++i){
    const auto value=make_key(rows[side][i]);
    auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& g){return g.key==value;});
    if(it==groups.end()){groups.push_back({value});it=groups.end()-1;}
    it->indices[side].push_back(i);
    row_group[side].push_back(static_cast<size_t>(it-groups.begin()));
  }
  GenericTableComparison result;
  auto& [summary,changes,old_only,new_only,held]=result.outputs;
  auto append_key=[](std::string& dst,const Row& tuple){for(size_t i=0;i<tuple.size();++i){if(i)dst+='\t';dst+=tuple[i];}};
  if(keys.size()==1)changes="照合値";
  else for(View name:keys){if(!changes.empty())changes+='\t';changes+="照合：";changes+=name;}
  changes+="\t前回元行\t今回元行\t変更列\t前回値\t今回値";
  if(include_plans){
    for(auto& out:result.plans){
      out="前回元行\t今回元行";
      for(View name:keys){out+="\t照合：";out+=name;}
      for(const size_t j:comparecols){out+="\t値：";out+=heads[j];}
    }
  }
  old_only="元データ行\t"+std::string(header);new_only=old_only;
  held="照合側\t保留理由\t元データ行\t"+std::string(header);
  size_t matched=0,unchanged=0,changed=0,cell_changes=0;
  std::array<size_t,2> only{},hold{};
  const auto blocked=[&](const Group& g){return incomplete(g.key)||g.indices[0].size()>1||g.indices[1].size()>1;};
  // Cell differences in original previous-row and header order.
  for(const auto& g:groups){
    if(blocked(g)||g.indices[0].empty()||g.indices[1].empty())continue;
    ++matched;const size_t a=g.indices[0][0],b=g.indices[1][0];
    bool any=false;
    for(const size_t j:comparecols){
      if(rows[0][a][j]==rows[1][b][j])continue;
      any=true;++cell_changes;
      changes+='\n';append_key(changes,g.key);changes+='\t';changes+=std::to_string(a+1);
      changes+='\t';changes+=std::to_string(b+1);changes+='\t';changes+=heads[j];
      changes+='\t';changes+=rows[0][a][j];changes+='\t';changes+=rows[1][b][j];
      if(changes.size()>32768)return std::nullopt;
    }
    if(any){
      ++changed;
      if(include_plans)for(size_t side=0;side<2;++side){
        auto& out=result.plans[side];const auto& record=rows[1-side][side?a:b];
        out+='\n';out+=std::to_string(a+1);out+='\t';out+=std::to_string(b+1);out+='\t';append_key(out,g.key);
        for(const size_t j:comparecols){out+='\t';out+=record[j];}
        if(out.size()>32768)return std::nullopt;
      }
    }else ++unchanged;
  }
  // All original fields, including blanks and duplicate rows, retain their
  // 1-based source row numbers in each side's original row order.
  for(size_t side=0;side<2;++side)for(size_t i=0;i<rows[side].size();++i){
    const auto& g=groups[row_group[side][i]];
    std::string* out=nullptr;
    if(blocked(g)){
      ++hold[side];out=&held;*out+='\n';*out+=side?"今回":"前回";
      *out+='\t';*out+=incomplete(g.key)?"照合値空欄":"重複する照合値";*out+='\t';
    }else if(g.indices[1-side].empty()){
      ++only[side];out=side?&new_only:&old_only;*out+='\n';
    }
    if(!out)continue;
    *out+=std::to_string(i+1);
    for(const auto cell:rows[side][i]){*out+='\t';*out+=cell;}
    if(out->size()>32768)return std::nullopt;
  }
  std::string key_description;
  for(View name:keys){if(!key_description.empty())key_description+=" ＋ ";key_description+=name;}
  summary="表の前回・今回比較：照合列 "+key_description+"\n前回 "+std::to_string(rows[0].size())+
    "行 / 今回 "+std::to_string(rows[1].size())+"行\n双方一意で一致 "+std::to_string(matched)+
    "行（変更なし "+std::to_string(unchanged)+" / 変更あり "+std::to_string(changed)+
    "）\n変更セル "+std::to_string(cell_changes)+"件\n前回のみ "+std::to_string(only[0])+
    "行 / 今回のみ "+std::to_string(only[1])+"行\n照合保留 前回 "+std::to_string(hold[0])+
    "行 / 今回 "+std::to_string(hold[1])+"行\n※ 完全一致かつ両側一意の照合値のみ比較。空欄・重複は推定せず保留します。片側のみは実際の追加・削除を断定しません。元行番号は各見出しの次を1行目とし、出力列は前回の並びです。";
  if(keys.size()>1)summary+="\n複合キー："+std::to_string(keys.size())+"列の完全一致。1列でも空欄なら保留。";
  if(!requested.empty()){summary+="\n比較対象列：";for(size_t i=0;i<requested.size();++i){if(i)summary+=" / ";summary+=requested[i];}
    summary+="（指定外の列は変更判定に含めません）。";}
  if(include_plans)summary+="\n変更行表は双方一意で一致し、比較対象列が変わった行だけです。片側のみ・保留は転記しません。値の確認用であり、自動更新・実際の復旧を行いません。";
  for(const auto& out:result.outputs)if(out.size()>32768)return std::nullopt;
  return result;
}
// Enrich a base TSV from a uniquely keyed reference TSV, without changing
// either input, dropping base rows, or silently using the first duplicate.
inline constexpr std::array<View,5> kReferenceTableJoinLabels={
  "照合概要","参照列を付けた表","未照合の元表","未使用の参照表","重複・空欄の参照表"
};
struct ReferenceTableJoin {std::array<std::string,5> outputs;};
inline std::optional<ReferenceTableJoin> JoinReferenceTable(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto e=source.find('\n');View line=source.substr(0,e);
    source.remove_prefix(e==View::npos?source.size():e+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  View key=next();
  if(key.starts_with("照合列："))key.remove_prefix(View("照合列：").size());
  else if(key.starts_with("照合列:"))key.remove_prefix(View("照合列:").size());
  else return std::nullopt;
  const auto keys=RegisterTSVCells(key);
  auto marker=next();
  std::vector<View> requested;
  if(marker.starts_with("追加列：")||marker.starts_with("追加列:")){
    marker.remove_prefix(marker.starts_with("追加列：")?View("追加列：").size():View("追加列:").size());
    requested=RegisterTSVCells(marker);marker=next();
    if(requested.empty()||requested.size()>32)return std::nullopt;
  }
  if(keys.empty()||keys.size()>4||marker!="【元表】"||source.empty())return std::nullopt;
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  using Row=std::vector<View>;
  std::array<Row,2> headers;
  std::array<std::vector<Row>,2> rows;
  const auto valid_names=[&](const Row& names){
    for(size_t i=0;i<names.size();++i)if(names[i].empty()||!safe(names[i])||
      std::find(names.begin(),names.begin()+i,names[i])!=names.begin()+i)return false;
    return true;
  };
  if(!valid_names(keys)||!valid_names(requested))return std::nullopt;
  std::array<std::vector<size_t>,2> cols;
  for(size_t side=0;side<2;++side){
    if(source.empty())return std::nullopt;
    headers[side]=RegisterTSVCells(next());
    const auto& h=headers[side];
    if(h.size()<2||h.size()>32)return std::nullopt;

    for(size_t j=0;j<h.size();++j){
      if(h[j].empty()||!safe(h[j])||h[j]=="元データ行"||h[j]=="参照元行"||h[j]=="照合状態"||
         h[j].starts_with("参照：")||std::find(h.begin(),h.begin()+j,h[j])!=h.begin()+j)return std::nullopt;

    }
    for(View name:keys){
      const auto it=std::find(h.begin(),h.end(),name);if(it==h.end())return std::nullopt;
      cols[side].push_back(static_cast<size_t>(it-h.begin()));
    }
    bool separator=false;
    while(!source.empty()){
      const View line=next();
      if(side==0&&line=="【参照表】"){separator=true;break;}
      if(line.empty()||rows[side].size()>=500)return std::nullopt;
      auto row=RegisterTSVCells(line);
      if(row.size()!=h.size()||!std::all_of(row.begin(),row.end(),safe))return std::nullopt;
      rows[side].push_back(std::move(row));
    }
    if(side==0&&!separator)return std::nullopt;
  }
  const auto make_key=[&](size_t side,const Row& row){
    Row tuple;for(const auto col:cols[side])tuple.push_back(row[col]);return tuple;
  };
  const auto incomplete=[](const Row& tuple){return std::any_of(tuple.begin(),tuple.end(),[](View v){return v.empty();});};
  std::vector<size_t> output_cols;
  const auto is_key=[&](size_t i){return std::find(cols[1].begin(),cols[1].end(),i)!=cols[1].end();};
  if(requested.empty()){
    for(size_t i=0;i<headers[1].size();++i)if(!is_key(i))output_cols.push_back(i);
  }else{
    for(View name:requested){
      const auto it=std::find(headers[1].begin(),headers[1].end(),name);
      if(it==headers[1].end())return std::nullopt;
      const size_t i=static_cast<size_t>(it-headers[1].begin());
      if(is_key(i))return std::nullopt;
      output_cols.push_back(i);
    }
  }
  if(output_cols.empty())return std::nullopt;
  std::map<Row,std::vector<size_t>> index;
  for(size_t i=0;i<rows[1].size();++i)index[make_key(1,rows[1][i])].push_back(i);
  std::vector<bool> used(rows[1].size(),false);
  ReferenceTableJoin result;
  auto& [summary,joined,unmatched,unused,invalid]=result.outputs;
  auto append_cells=[](std::string& dst,const Row& row){for(View cell:row){dst+='\t';dst+=cell;}};
  joined="元データ行\t照合状態\t参照元行";append_cells(joined,headers[0]);
  for(const size_t j:output_cols){joined+="\t参照：";joined+=headers[1][j];}
  unmatched="元データ行\t照合状態";append_cells(unmatched,headers[0]);
  unused="参照元行";append_cells(unused,headers[1]);
  invalid="参照元行\t照合状態";append_cells(invalid,headers[1]);
  size_t matched=0,missing=0,blank=0,ambiguous=0,unused_count=0,invalid_count=0;
  for(size_t i=0;i<rows[0].size();++i){
    const auto& row=rows[0][i];const auto value=make_key(0,row);
    const auto it=index.find(value);std::optional<size_t> ref;
    View status;
    if(incomplete(value)){status="元表キー空欄";++blank;}
    else if(it==index.end()){status="参照なし";++missing;}
    else if(it->second.size()!=1){status="参照キー重複";++ambiguous;}
    else{status="一致";ref=it->second.front();used[*ref]=true;++matched;}
    joined+='\n';joined+=std::to_string(i+1);joined+='\t';joined+=status;joined+='\t';
    if(ref)joined+=std::to_string(*ref+1);
    append_cells(joined,row);
    for(const size_t j:output_cols){
      joined+='\t';if(ref)joined+=rows[1][*ref][j];
    }
    if(!ref){unmatched+='\n';unmatched+=std::to_string(i+1);unmatched+='\t';unmatched+=status;append_cells(unmatched,row);}
    if(joined.size()>32768||unmatched.size()>32768)return std::nullopt;
  }
  for(size_t i=0;i<rows[1].size();++i){
    const auto& row=rows[1][i];const auto value=make_key(1,row);
    if(incomplete(value)||index.at(value).size()>1){
      ++invalid_count;invalid+='\n';invalid+=std::to_string(i+1);invalid+='\t';
      invalid+=incomplete(value)?"参照キー空欄":"参照キー重複";append_cells(invalid,row);
    }else if(!used[i]){++unused_count;unused+='\n';unused+=std::to_string(i+1);append_cells(unused,row);}
  }
  std::string key_description;
  for(View name:keys){if(!key_description.empty())key_description+=" ＋ ";key_description+=name;}
  summary="参照表の列を追加：照合列 "+key_description+"\n元表 "+std::to_string(rows[0].size())+
    "行 / 参照表 "+std::to_string(rows[1].size())+"行\n一致 "+std::to_string(matched)+
    "行 / 参照なし "+std::to_string(missing)+"行\n元表キー空欄 "+std::to_string(blank)+
    "行 / 参照キー重複で未照合 "+std::to_string(ambiguous)+"行\n未使用の一意参照 "+
    std::to_string(unused_count)+"行 / 重複・空欄参照 "+std::to_string(invalid_count)+
    "行\n※ 元表の全行を保持し、一意な参照キーのみ列を追加。元表の同じキーは複数行でも可。未照合の参照欄は空欄、照合状態を別列に保持。参照列名には「参照：」を付けます。行番号は各見出しの次を1行目とします。";
  if(keys.size()>1)summary+="\n複合キー："+std::to_string(keys.size())+"列すべての完全一致。1列でも空欄なら未照合。";
  if(!requested.empty()){summary+="\n指定した追加列：";for(size_t i=0;i<requested.size();++i){if(i)summary+=" / ";summary+=requested[i];}}
  for(const auto& output:result.outputs)if(output.size()>32768)return std::nullopt;
  return result;
}
// Explicit start/end calendar intervals. Treat dates as one declared local
// clock, not UTC or DST-aware elapsed time; minute-precision input is
// calculated with :00 seconds and identified separately. No system clock.
// Reconcile one authoritative target list with independent evidence exports.
// Explicit per-source key column names allow different schemas and order.
// No case folding, numeric conversion, guessing, row merging or network I/O.
inline constexpr std::array<View,6> kEvidenceCoverageLabels={
 "照合概要","全対象の資料別照合TSV","未一致・保留対象TSV","資料別集計TSV","全資料の元行照合TSV","資料側の未照合・保留TSV"};
inline constexpr std::array<View,6> kEvidenceValuesLabels={
 "照合概要","項目別の全比較TSV","不一致・保留項目TSV","資料・項目別集計TSV","対象別の照合結果TSV","資料側の未照合・保留TSV"};
struct EvidenceCoverage {std::array<std::string,6> outputs;};
inline std::optional<EvidenceCoverage> ReconcileEvidenceCoverage(View source,bool compare_values=false){
 if(source.empty()||source.size()>32768)return std::nullopt;
 using Row=std::vector<View>;
 struct Export {View name;Row header,keys;std::vector<size_t> cols;std::vector<Row> rows;
   std::map<Row,std::vector<size_t>> index;std::vector<std::pair<size_t,size_t>> pairs;};
 auto next=[&](){const auto n=source.find('\n');auto line=source.substr(0,n);
   source.remove_prefix(n==View::npos?source.size():n+1);if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
 auto valid_names=[&](const Row& row,size_t max){
   if(row.empty()||row.size()>max)return false;
   for(size_t i=0;i<row.size();++i)if(row[i].empty()||!safe(row[i])||
     std::find(row.begin(),row.begin()+i,row[i])!=row.begin()+i)return false;
   return true;
 };
 auto key_for=[](const Export& x,const Row& row){Row key;for(auto col:x.cols)key.push_back(row[col]);return key;};
 auto incomplete=[](const Row& row){return std::any_of(row.begin(),row.end(),[](View cell){return cell.empty();});};
 auto marker=next();if(marker!="【対象表】")return std::nullopt;
 std::vector<Export> exports;size_t total=0;
 while(true){
   if(exports.size()>=5)return std::nullopt;
   Export x;
   if(exports.empty())x.name="対象表";
   else{
     if(!marker.starts_with("【資料：")||!marker.ends_with("】"))return std::nullopt;
     marker.remove_prefix(View("【資料：").size());marker.remove_suffix(View("】").size());
     if(marker.empty()||marker.size()>100||!safe(marker)||marker.find("【")!=View::npos||marker.find("】")!=View::npos||
       std::any_of(exports.begin(),exports.end(),[&](const Export& old){return old.name==marker;}))return std::nullopt;
     x.name=marker;
   }
   auto directive=next();
   if(directive.starts_with("キー列："))directive.remove_prefix(View("キー列：").size());
   else if(directive.starts_with("キー列:"))directive.remove_prefix(View("キー列:").size());
   else return std::nullopt;
   x.keys=RegisterTSVCells(directive);
   auto line=next();std::vector<Row> requested;
   if(compare_values&&!exports.empty()){
     while(line.starts_with("比較列：")||line.starts_with("比較列:")){
       const auto prefix=line.starts_with("比較列：")?View("比較列："):View("比較列:");
       auto pair=RegisterTSVCells(line.substr(prefix.size()));
       if(pair.size()!=2||pair[0].empty()||pair[1].empty()||!safe(pair[0])||!safe(pair[1])||requested.size()>=4||
          std::find(requested.begin(),requested.end(),pair)!=requested.end())return std::nullopt;
       requested.push_back(std::move(pair));line=next();
     }
     if(requested.empty())return std::nullopt;
   }
   x.header=RegisterTSVCells(line);
   if(!valid_names(x.keys,4)||!valid_names(x.header,32)||
     (!exports.empty()&&x.keys.size()!=exports.front().keys.size()))return std::nullopt;
   for(auto key:x.keys){auto it=std::find(x.header.begin(),x.header.end(),key);
     if(it==x.header.end())return std::nullopt;x.cols.push_back(static_cast<size_t>(it-x.header.begin()));}
   if(compare_values&&!exports.empty())for(const auto& pair:requested){
     const auto& target=exports.front();
     auto t=std::find(target.header.begin(),target.header.end(),pair[0]);
     auto e=std::find(x.header.begin(),x.header.end(),pair[1]);
     if(t==target.header.end()||e==x.header.end())return std::nullopt;
     size_t ti=static_cast<size_t>(t-target.header.begin()),ei=static_cast<size_t>(e-x.header.begin());
     if(std::find(target.cols.begin(),target.cols.end(),ti)!=target.cols.end()||
        std::find(x.cols.begin(),x.cols.end(),ei)!=x.cols.end())return std::nullopt;
     x.pairs.emplace_back(ti,ei);
   }
   // Matrix adds source-status and source-row columns with reserved names.
   if(exports.empty())for(auto h:x.header)if(h=="対象元行"||h=="対象キー状態"||h=="全資料照合"||
      h.starts_with("資料状態：")||h.starts_with("資料元行："))return std::nullopt;
   marker={};
   while(!source.empty()){
     auto line=next();if(line.starts_with("【資料：")){marker=line;break;}
     if(line.empty()||++total>500)return std::nullopt;
     auto cells=RegisterTSVCells(line);
     if(cells.size()!=x.header.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
     auto key=key_for(x,cells);
     if(!incomplete(key))x.index[key].push_back(x.rows.size());
     x.rows.push_back(std::move(cells));
   }
   exports.push_back(std::move(x));if(marker.empty())break;
 }
 if(exports.size()<3)return std::nullopt;
 const auto& target=exports.front();
 EvidenceCoverage out;auto& [summary,matrix,unmatched,rollup,all_rows,issues]=out.outputs;
 auto append=[](std::string& row,View value){row+='\t';row+=value;};
 auto add_row=[&](std::string& dst,const std::string& row){dst+='\n';dst+=row;return dst.size()<=32768;};
 auto references=[](const std::vector<size_t>& ids){std::string text;for(auto i:ids){if(!text.empty())text+=",";text+=std::to_string(i+1);}return text;};
 if(compare_values){
   // Exact target values versus each independently matched evidence row.
   // Explicit field mapping only; empty expected/actual values never match.
   constexpr std::array<View,8> kinds={"一致","不一致","期待値空欄","実績値空欄","双方空欄","対象キー保留","資料なし","資料キー重複保留"};
   using Counts=std::array<size_t,8>;
   std::vector<std::vector<Counts>> counts(exports.size());
   size_t fields=0;for(size_t j=1;j<exports.size();++j){counts[j].resize(exports[j].pairs.size());fields+=exports[j].pairs.size();}
   matrix="対象元行\t資料名\t資料元行\t期待列\t実績列\t期待値\t実績値\t判定";
   for(auto name:target.keys)append(matrix,"対象キー："+std::string(name));
   unmatched=matrix;
   all_rows="対象元行\t対象キー状態\t総合判定\t比較項目数\t一致\t不一致\t保留";
   for(auto name:target.keys)append(all_rows,"対象キー："+std::string(name));
   rollup="資料名\t期待列\t実績列\t全対象行";
   for(auto k:kinds)append(rollup,k);
   issues="資料名\t資料元行\t資料キー状態\t対象キー状態\t対象元行";
   for(auto name:target.keys)append(issues,"対象キー："+std::string(name));
   Counts totals{};size_t full=0,mismatched=0,held=0,both=0,source_issues=0;
   for(size_t i=0;i<target.rows.size();++i){
     const auto& t=target.rows[i];const auto key=key_for(target,t);
     const bool blank=incomplete(key),duplicate=!blank&&target.index.at(key).size()>1;
     Counts each{};
     for(size_t j=1;j<exports.size();++j){
       const auto& x=exports[j];const auto iter=x.index.find(key);
       const bool present=!blank&&!duplicate&&iter!=x.index.end();
       const bool usable=present&&iter->second.size()==1;
       std::string refs=present?references(iter->second):"";
       for(size_t pi=0;pi<x.pairs.size();++pi){
         const auto [tc,sc]=x.pairs[pi];View expected=t[tc],actual;
         size_t status;
         if(blank||duplicate)status=5;
         else if(!present)status=6;
         else if(!usable)status=7;
         else {
           actual=x.rows[iter->second.front()][sc];
           if(expected.empty()&&actual.empty())status=4;
           else if(expected.empty())status=2;
           else if(actual.empty())status=3;
           else status=expected==actual?0:1;
         }
         ++counts[j][pi][status];++each[status];++totals[status];
         std::string row=std::to_string(i+1);append(row,x.name);append(row,refs);
         append(row,target.header[tc]);append(row,x.header[sc]);append(row,expected);append(row,actual);append(row,kinds[status]);
         for(auto cell:key)append(row,cell);
         if(!add_row(matrix,row)||(status!=0&&!add_row(unmatched,row)))return std::nullopt;
       }
     }
     const size_t holds=fields-each[0]-each[1];View state;
     if(each[1]&&holds){state="不一致・保留あり";++both;}
     else if(each[1]){state="不一致あり";++mismatched;}
     else if(holds){state="保留あり";++held;}
     else{state="全項目一致";++full;}
     std::string row=std::to_string(i+1);append(row,blank?"空欄":duplicate?"重複保留":"一意");append(row,state);
     for(auto n:{fields,each[0],each[1],holds})append(row,std::to_string(n));
     for(auto cell:key)append(row,cell);
     if(!add_row(all_rows,row))return std::nullopt;
   }
   for(size_t j=1;j<exports.size();++j){
     const auto& x=exports[j];
     for(size_t pi=0;pi<x.pairs.size();++pi){
       const auto [tc,sc]=x.pairs[pi];std::string row(x.name);
       append(row,target.header[tc]);append(row,x.header[sc]);append(row,std::to_string(target.rows.size()));
       for(auto n:counts[j][pi])append(row,std::to_string(n));
       if(!add_row(rollup,row))return std::nullopt;
     }
     for(size_t i=0;i<x.rows.size();++i){
       const auto key=key_for(x,x.rows[i]);const bool blank=incomplete(key);
       const bool duplicate=!blank&&x.index.at(key).size()>1;auto it=target.index.find(key);
       const bool orphan=!blank&&it==target.index.end(),target_dup=!blank&&!orphan&&it->second.size()>1;
       if(!(blank||duplicate||orphan||target_dup))continue;
       ++source_issues;std::string row(x.name);
       append(row,std::to_string(i+1));append(row,blank?"空欄":duplicate?"重複保留":"一意");
       append(row,blank?"判定保留":orphan?"対象なし":target_dup?"対象重複保留":"対象一意");
       append(row,blank||orphan?"":references(it->second));for(auto cell:key)append(row,cell);
       if(!add_row(issues,row))return std::nullopt;
     }
   }
   summary="複数資料の期待値・実績値照合\n対象 "+std::to_string(target.rows.size())+"行 / 資料 "+std::to_string(exports.size()-1)+"件 / 比較指定 "+std::to_string(fields)+"項目";
   summary+="\n全項目一致 "+std::to_string(full)+"行 / 不一致のみ "+std::to_string(mismatched)+"行 / 保留のみ "+std::to_string(held)+"行 / 不一致と保留 "+std::to_string(both)+"行";
   summary+="\n比較件数（対象行×比較指定） "+std::to_string(target.rows.size()*fields)+"件";
   for(size_t k=0;k<totals.size();++k){summary+="\n";summary+=kinds[k];summary+=" "+std::to_string(totals[k])+"件";}
   summary+="\n資料側の未照合・保留 "+std::to_string(source_issues)+"元行";
   summary+="\n※ キーが双方一意のときだけ実績値を対応付け、指定した列間の原文を完全一致で比較。空欄・重複・未収録は保留、入力上の一致は実機の設定・検証の合格を保証しません。資料の元行・対象の元行は各見出しの次を1行目とします。";
   for(const auto& v:out.outputs)if(v.empty()||v.size()>32768)return std::nullopt;
   return out;
 }
 matrix="対象元行\t対象キー状態\t全資料照合";for(auto h:target.header)append(matrix,h);
 for(size_t j=1;j<exports.size();++j){append(matrix,"資料状態："+std::string(exports[j].name));append(matrix,"資料元行："+std::string(exports[j].name));}
 unmatched=matrix;
 rollup="資料名\t資料入力行\t対象一意行\t一致\t資料なし\t資料重複保留\t資料キー空欄行\t資料キー重複行\t対象外キー行\t対象重複キーに対応する資料行";
 all_rows="資料名\t資料元行\t資料キー状態\t対象キー状態\t対象元行";
 for(size_t i=0;i<target.keys.size();++i){append(all_rows,"キー"+std::to_string(i+1)+"（"+std::string(target.keys[i])+"と対応）");}
 issues=all_rows;
 struct Count {size_t match=0,missing=0,duplicate=0,blank=0,source_dup=0,orphan=0,target_dup=0;};
 std::vector<Count> counts(exports.size());
 size_t valid=0,blank=0,dup=0,complete=0,incomplete_target=0;
 for(size_t i=0;i<target.rows.size();++i){
   const auto& cells=target.rows[i];const auto key=key_for(target,cells);
   const bool empty=incomplete(key),ambiguous=!empty&&target.index.at(key).size()>1;
   const bool unique=!empty&&!ambiguous;
   if(empty)++blank;else if(ambiguous)++dup;else ++valid;
   bool covered=unique;std::vector<std::pair<View,std::string>> states;
   for(size_t j=1;j<exports.size();++j){
     const auto& x=exports[j];auto it=x.index.find(key);auto& c=counts[j];
     View status;std::string refs;
     if(!unique){status="対象保留";covered=false;}
     else if(it==x.index.end()){status="資料なし";covered=false;++c.missing;}
     else if(it->second.size()!=1){status="資料重複保留";covered=false;++c.duplicate;refs=references(it->second);}
     else{status="一致";++c.match;refs=references(it->second);}
     states.emplace_back(status,std::move(refs));
   }
   if(covered)++complete;else if(unique)++incomplete_target;
   std::string row=std::to_string(i+1);append(row,empty?"空欄":ambiguous?"重複保留":"一意");
   append(row,covered?"全資料一致":unique?"未一致あり":"対象保留");
   for(auto cell:cells)append(row,cell);
   for(const auto& [status,refs]:states){append(row,status);append(row,refs);}
   if(!add_row(matrix,row)||(!covered&&!add_row(unmatched,row)))return std::nullopt;
 }
 for(size_t j=1;j<exports.size();++j){
   const auto& x=exports[j];auto& c=counts[j];
   for(size_t i=0;i<x.rows.size();++i){
     const auto key=key_for(x,x.rows[i]);const bool empty=incomplete(key);
     const bool record_dup=!empty&&x.index.at(key).size()>1;
     const auto it=target.index.find(key);
     const bool absent=!empty&&it==target.index.end(),target_dup=!empty&&!absent&&it->second.size()>1;
     if(empty)++c.blank;if(record_dup)++c.source_dup;if(absent)++c.orphan;if(target_dup)++c.target_dup;
     std::string row(x.name);append(row,std::to_string(i+1));append(row,empty?"空欄":record_dup?"重複保留":"一意");
     append(row,empty?"判定保留":absent?"対象なし":target_dup?"対象重複保留":"対象一意");
     append(row,empty||absent?"":references(it->second));
     for(auto cell:key)append(row,cell);
     if(!add_row(all_rows,row)||((empty||record_dup||absent||target_dup)&&!add_row(issues,row)))return std::nullopt;
   }
   std::string row(x.name);
   for(auto n:{x.rows.size(),valid,c.match,c.missing,c.duplicate,c.blank,c.source_dup,c.orphan,c.target_dup})append(row,std::to_string(n));
   if(!add_row(rollup,row))return std::nullopt;
 }
 summary="複数資料の対象照合\n対象 "+std::to_string(target.rows.size())+"行 / 一意 "+std::to_string(valid)+
    "行 / 対象キー空欄 "+std::to_string(blank)+"行 / 対象キー重複保留 "+std::to_string(dup)+
    "行\n全資料一致 "+std::to_string(complete)+"行 / 一意だが未一致あり "+std::to_string(incomplete_target)+
    "行 / 資料 "+std::to_string(exports.size()-1)+"件";
 for(size_t j=1;j<exports.size();++j){
   const auto& x=exports[j];const auto& c=counts[j];summary+="\n";summary+=x.name;
   summary+="：一致 "+std::to_string(c.match)+" / 資料なし "+std::to_string(c.missing)+" / 資料重複保留 "+std::to_string(c.duplicate);
 }
 summary+="\n※ 各資料の指定列を記載順に完全一致。双方のキーが一意なら一致とし、空欄・重複は保留。資料なしは入力表に見つからないという意味で、作業の未実施・削除・異常は断定しません。資料側集計は元行数で一部重複計上。各見出しの次を1行目とします。";
 for(const auto& value:out.outputs)if(value.empty()||value.size()>32768)return std::nullopt;
 return out;
}

inline constexpr std::array<View,5> kTableDurationLabels={
  "集計概要","分類別所要時間TSV","各行の所要時間TSV","重複除外区間TSV","集計対象外の元行"
};
struct TableDuration {std::array<std::string,5> outputs;};
struct TableClock {int64_t seconds;bool minutes_only;};
inline std::optional<TableClock> ParseTableClock(View value){
  if(value.size()!=16&&value.size()!=19)return std::nullopt;
  if((value[4]!='-'&&value[4]!='/')||value[7]!=value[4]||
     (value[10]!=' '&&value[10]!='T')||value[13]!=':'||
     (value.size()==19&&value[16]!=':'))return std::nullopt;
  const auto day=ExplicitTaskDate(value.substr(0,10));if(!day)return std::nullopt;
  auto two=[&](size_t at)->int{
    if(value[at]<'0'||value[at]>'9'||value[at+1]<'0'||value[at+1]>'9')return -1;
    return (value[at]-'0')*10+value[at+1]-'0';
  };
  const int h=two(11),m=two(14),s=value.size()==19?two(17):0;
  if(h<0||h>23||m<0||m>59||s<0||s>59)return std::nullopt;
  return TableClock{static_cast<int64_t>(TaskCalendarOrdinal(*day))*86400+h*3600+m*60+s,value.size()==16};
}
inline std::string FormatTableDuration(int64_t sec){
  auto pad=[](int64_t v){return (v<10?"0":"")+std::to_string(v);};
  return pad(sec/3600)+":"+pad(sec/60%60)+":"+pad(sec%60);
}

// Incident communication from explicit user-supplied records. No system
// access, causal inference, automatic status or sending. Time differences
// describe supplied timestamps only; minute precision retains uncertainty.
inline constexpr std::array<View,13> kIncidentFields={
  "件名","時刻系","発生時刻","検知時刻","対象範囲","影響","現在の状態",
  "暫定対応","原因","復旧時刻","復旧確認","対応担当","次回連絡"
};
inline constexpr std::array<View,5> kIncidentLabels={
  "共有用の障害状況案","時系列TSV","時刻・記録保留TSV","未記入・確認事項","元行順の全記録TSV"
};
struct IncidentReport {std::array<std::string,5> outputs;};
inline std::optional<IncidentReport> BuildIncidentReport(View input){
  if(input.empty()||input.size()>32768)return std::nullopt;
  std::array<View,kIncidentFields.size()> values{};
  std::array<bool,kIncidentFields.size()> seen{};
  auto next=[&](){const auto e=input.find('\n');View line=input.substr(0,e);
    input.remove_prefix(e==View::npos?input.size():e+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  const auto safe=[](View v){return v.empty()||(TaskCellSafe(v)&&v.find('"')==View::npos);};
  bool table=false;size_t physical=0;
  while(!input.empty()){
    if(++physical>1000)return std::nullopt;
    auto line=next();
    if(line=="【時系列】"){table=true;break;}
    if(line.empty())continue;
    bool matched=false;
    for(size_t i=0;i<kIncidentFields.size();++i){
      const auto field=kIncidentFields[i];if(!line.starts_with(field))continue;
      auto value=line.substr(field.size());
      if(value.starts_with("："))value.remove_prefix(View("：").size());
      else if(value.starts_with(":"))value.remove_prefix(1);
      else continue;
      if(value.starts_with(" "))value.remove_prefix(1);
      if(seen[i]||!safe(value))return std::nullopt;
      seen[i]=true;values[i]=value;matched=true;break;
    }
    if(!matched)return std::nullopt;
  }
  if(!table||values[0].empty()||input.empty()||next()!="時刻\t種別\t記録")return std::nullopt;
  ++physical;
  const bool clock_scope=values[1]=="JST"||values[1]=="UTC"||values[1]=="KST"||
    values[1]=="日本時間"||values[1]=="台湾時間"||values[1]=="同一時刻系";
  struct Row{size_t line;View raw;std::vector<View> cells;std::optional<TableClock> time;View reason;};
  std::vector<Row> rows;
  while(!input.empty()){
    ++physical;if(physical>1100||rows.size()>=100)return std::nullopt;
    const auto line=next();auto cells=RegisterTSVCells(line);
    if(cells.size()!=3)return std::nullopt;
    for(auto cell:cells)if(!safe(cell))return std::nullopt;
    const auto clock=ParseTableClock(cells[0]);
    View why;
    if(cells[0].empty())why="時刻空欄";
    else if(cells[0]=="未確認"||cells[0]=="未記録")why="時刻未確認の記載";
    else if(!clock)why="時刻形式対象外";
    else if(cells[1].empty()||cells[2].empty())why="種別または記録空欄";
    else if(!clock_scope)why="時刻系未確定";
    rows.push_back({physical,line,std::move(cells),clock,why});
  }
  bool any=!rows.empty();for(size_t i=1;i<values.size();++i)any|=!values[i].empty();
  if(!any)return std::nullopt;
  IncidentReport out;auto& [message,timeline,held,gaps,all]=out.outputs;
  message="障害状況の共有案（入力記録）";
  gaps="未記入・確認事項";
  for(size_t i=0;i<values.size();++i){
    const auto label=kIncidentFields[i],value=values[i];
    if(value.empty()){
      gaps+="\n・";gaps+=label;gaps+="：未記入";
      continue;
    }
    message+="\n";message+=label;message+="：";message+=value;
    if((i==2||i==3||i==9)&&!ParseTableClock(value)){
      gaps+="\n・";gaps+=label;gaps+="：時刻確定不可（入力：";gaps+=value;gaps+="）";
    }
  }
  if(!clock_scope)gaps+="\n・時刻系：同一時刻系が確認できないため時刻順と時刻差を保留";
  auto duration=[&](size_t end,View label){
    if(!clock_scope)return;
    if(values[2].empty()||values[end].empty())return;
    const auto start=ParseTableClock(values[2]),finish=ParseTableClock(values[end]);
    if(!start||!finish)return;
    const int64_t lo=finish->seconds-start->seconds-(start->minutes_only?59:0);
    const int64_t hi=finish->seconds-start->seconds+(finish->minutes_only?59:0);
    if(lo<0){gaps+="\n・";gaps+=label;gaps+="：時刻の前後関係が確定しません";return;}
    message+="\n";message+=label;message+="（入力時刻の差）：";
    message+=FormatTableDuration(lo);
    if(hi!=lo)message+="～"+FormatTableDuration(hi);
  };
  duration(3,"検知まで");duration(9,"復旧時刻まで");
  constexpr View header="元入力行\t整理状態\t時刻精度\t時刻\t種別\t記録";
  timeline=header;held=header;all=header;
  std::vector<size_t> sorted;size_t minute=0,seconds=0,unknown=0;
  for(size_t i=0;i<rows.size();++i){
    const auto& row=rows[i];
    const View precision=!row.time?"不明":row.time->minutes_only?"分":"秒";
    const auto line="\n"+std::to_string(row.line)+"\t"+std::string(row.reason.empty()?"記録あり":row.reason)+"\t"+std::string(precision)+"\t"+std::string(row.raw);
    all+=line;
    if(!row.reason.empty()){held+=line;++unknown;}
    else {sorted.push_back(i);if(row.time->minutes_only)++minute;else ++seconds;}
  }
  // Stable original order for identical times; minute-only records use
  // their minute's lower bound, not an invented exact sequence.
  std::stable_sort(sorted.begin(),sorted.end(),[&](size_t a,size_t b){return rows[a].time->seconds<rows[b].time->seconds;});
  for(size_t i:sorted){
    const auto& row=rows[i];
    timeline+="\n"+std::to_string(row.line)+"\t記録あり\t"+std::string(row.time->minutes_only?"分":"秒")+"\t"+std::string(row.raw);
  }
  gaps+="\n時系列：入力 "+std::to_string(rows.size())+"行 / 秒精度 "+std::to_string(seconds)+"行 / 分精度 "+std::to_string(minute)+"行 / 保留 "+std::to_string(unknown)+"行";
  gaps+="\n※ 同じ時刻系の記録だけを時刻順に整理。分精度は同分内順序未確定、空欄は未記入です。時刻差は停止時間を意味せず、原因・復旧・完了は判定しません。";
  message+="\n※ 入力記録を整理した案です。原因・復旧・実停止時間を自動判定していません。";
  for(const auto& value:out.outputs)if(value.empty()||value.size()>32768)return std::nullopt;
  return out;
}

// Explicit last-success evidence, not a backup server query or restore test.
// Minute precision is an interval; do not claim a threshold decision when
// the unknown seconds might change it. Repeated exact scope/target is held.
inline constexpr std::array<View,5> kBackupFreshnessLabels={
 "確認概要","全行の経過時間TSV","範囲別集計TSV","期限超過の元行","確認保留の元行"
};
struct BackupFreshness {std::array<std::string,5> outputs;};
inline std::optional<BackupFreshness> ReviewBackupFreshness(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 auto next=[&](){const auto e=source.find('\n');View line=source.substr(0,e);
   source.remove_prefix(e==View::npos?source.size():e+1);
   if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 auto reference=next();
 if(!reference.starts_with("基準時刻："))return std::nullopt;
 reference.remove_prefix(View("基準時刻：").size());
 const auto now=ParseTableClock(reference);
 if(!now||now->minutes_only||source.empty())return std::nullopt;
 constexpr View header="範囲\t対象\t最終成功時刻\t許容間隔分";
 if(next()!=header)return std::nullopt;
 struct Row{View original;std::vector<View> cells;};
 std::vector<Row> rows;std::map<std::pair<View,View>,size_t> counts;
 while(!source.empty()){
   const auto line=next();auto cells=RegisterTSVCells(line);
   if(cells.size()!=4||rows.size()>=100)return std::nullopt;
   for(auto cell:cells)if(!cell.empty()&&(!TaskCellSafe(cell)||cell.find('"')!=View::npos))return std::nullopt;
   if(!cells[0].empty()&&!cells[1].empty())++counts[{cells[0],cells[1]}];
   rows.push_back({line,std::move(cells)});
 }
 if(rows.empty())return std::nullopt;
 BackupFreshness out;
 auto& [summary,all,groups,late,held]=out.outputs;
 constexpr View metadata="元データ行\t状態\t確認事項\t経過秒下限\t経過秒上限\t";
 all=std::string(metadata)+std::string(header);
 late=all;held=all;
 using Stats=std::array<size_t,5>; // total, within, overdue, held, explicit none
 std::map<View,Stats> by_scope;Stats total{};
 size_t n=0;
 for(const auto& row:rows){
   ++n;const auto& f=row.cells;
   auto& g=by_scope[f[0]];
   ++total[0];++g[0];
   size_t kind=3;View why;
   std::string lo,hi;
   if(f[0].empty()||f[1].empty())why="対象キー空欄";
   else if(counts[{f[0],f[1]}]>1)why="対象キー重複";
   else if(f[2]=="未記録"){why="最終成功記録なし";kind=4;}
   else if(f[2].empty())why="最終成功時刻空欄";
   else {
      uint64_t minutes=0;bool valid=!f[3].empty()&&f[3].size()<=7;
      for(char c:f[3]){if(c<'0'||c>'9'){valid=false;break;}minutes=minutes*10+c-'0';}
      if(!valid||minutes==0||minutes>5256000)why="許容間隔不明・形式対象外";
      else if(const auto stamp=ParseTableClock(f[2]);stamp){
        const auto max_age=now->seconds-stamp->seconds;
        const auto min_age=max_age-(stamp->minutes_only?59:0);
        if(min_age<0)why=max_age<0?"基準より未来":"分精度のため未来か未確定";
        else {
          lo=std::to_string(min_age);hi=std::to_string(max_age);
          const int64_t limit=static_cast<int64_t>(minutes)*60;
          if(max_age<=limit){kind=1;why="記録上の経過が許容以内";}
          else if(min_age>limit){kind=2;why="記録上の経過が許容超過";}
          else why="分精度のため境界を判定不能";
        }
      }else why="最終成功時刻の形式対象外";
   }
   ++total[kind];++g[kind];
   const View label=kind==1?"許容以内":kind==2?"期限超過":kind==4?"未記録":"保留";
   const auto line=std::to_string(n)+"\t"+std::string(label)+"\t"+std::string(why)+"\t"+lo+"\t"+hi+"\t"+std::string(row.original);
   all+="\n"+line;
   if(kind==2)late+="\n"+line;
   if(kind>=3)held+="\n"+line;
 }
 groups="範囲\t全入力行\t許容以内\t期限超過\t保留\t未記録";
 for(const auto& [scope,v]:by_scope){
   groups+="\n";groups+=scope;
   for(size_t count:v)groups+="\t"+std::to_string(count);
 }
 summary="記録上の最終成功時刻の確認\n基準時刻："+std::string(reference)+
   "\n入力 "+std::to_string(total[0])+"行 / 許容以内 "+std::to_string(total[1])+
   "行 / 期限超過 "+std::to_string(total[2])+"行 / 保留 "+std::to_string(total[3])+
   "行 / 未記録 "+std::to_string(total[4])+"行";
 summary+="\n※ 同じ現地時刻系の入力記録のみで経過を計算。バックアップ成功・復元可能性・完全性は確認していません。分精度は00～59秒の幅として扱い、境界・未来・重複・空欄は保留。許容間隔の一致は以内。全件の元行は保持します。";
 for(const auto& value:out.outputs)if(value.empty()||value.size()>32768)return std::nullopt;
 return out;
}

struct TableClockInterval{
  int64_t start,end;View start_text,end_text;
  std::vector<size_t> rows;
};
inline std::vector<TableClockInterval> MergeTableIntervals(std::vector<TableClockInterval> intervals){
  std::stable_sort(intervals.begin(),intervals.end(),[](const auto& a,const auto& b){
    return std::tie(a.start,a.end)<std::tie(b.start,b.end);
  });
  std::vector<TableClockInterval> merged;
  for(auto& x:intervals){
    if(x.start==x.end)continue; // A point has zero interval length.
    if(merged.empty()||x.start>merged.back().end)merged.push_back(std::move(x));
    else {
      auto& last=merged.back();
      if(x.end>last.end){last.end=x.end;last.end_text=x.end_text;}
      last.rows.insert(last.rows.end(),x.rows.begin(),x.rows.end());
    }
  }
  for(auto& x:merged)std::sort(x.rows.begin(),x.rows.end());
  return merged;
}
inline int64_t TableUnionSeconds(const std::vector<TableClockInterval>& intervals){
  int64_t result=0;for(const auto& x:intervals)result+=x.end-x.start;return result;
}
inline std::string TableIntervalRows(const std::vector<size_t>& rows){
  std::string out;for(auto row:rows){if(!out.empty())out+=',';out+=std::to_string(row);}return out;
}
inline std::optional<TableDuration> SummarizeTableDuration(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto p=source.find('\n');View line=source.substr(0,p);
    source.remove_prefix(p==View::npos?source.size():p+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto directive=[&](View jp,View ascii)->std::optional<View>{
    View line=next();if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());else return std::nullopt;
    return line.empty()?std::nullopt:std::optional<View>(line);};
  const auto keys=directive("分類列：","分類列:");
  const auto start=directive("開始列：","開始列:");
  const auto end=directive("終了列：","終了列:");
  if(!keys||!start||!end||*start==*end||source.empty())return std::nullopt;
  const auto key_names=RegisterTSVCells(*keys);
  if(key_names.empty()||key_names.size()>2)return std::nullopt;
  const auto header=next();const auto heads=RegisterTSVCells(header);
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  if(heads.size()<3||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i){
    if(heads[i].empty()||heads[i]=="元データ行"||heads[i]=="集計状態"||
       heads[i]=="所要秒"||heads[i]=="所要時間"||heads[i]=="時刻精度"||!safe(heads[i])||
       std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  }
  std::vector<size_t> cols;
  for(auto key:key_names){const auto it=std::find(heads.begin(),heads.end(),key);
    if(key.empty()||key==*start||key==*end||it==heads.end())return std::nullopt;
    const size_t n=it-heads.begin();if(std::find(cols.begin(),cols.end(),n)!=cols.end())return std::nullopt;cols.push_back(n);}
  const auto si=std::find(heads.begin(),heads.end(),*start),ei=std::find(heads.begin(),heads.end(),*end);
  if(si==heads.end()||ei==heads.end())return std::nullopt;
  const size_t start_col=si-heads.begin(),end_col=ei-heads.begin();
  struct Group {
    std::vector<View> key;std::vector<TableClockInterval> entries;
    int64_t sum=0,min=0,max=0;std::vector<size_t> rows;size_t minute=0;
  };
  std::vector<Group> groups;std::vector<TableClockInterval> all;
  TableDuration result;auto& [summary,group_table,used,merged_table,held]=result.outputs;
  used="元データ行\t所要秒\t所要時間\t時刻精度\t"+std::string(header);
  held="元データ行\t集計状態\t"+std::string(header);
  size_t n=0,valid=0,key_blank=0,time_blank=0,invalid=0,reversed=0,minute=0;
  int64_t sum=0;
  while(!source.empty()){
    const View line=next();if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;std::vector<View> key;bool blank=false;
    for(auto i:cols){key.push_back(cells[i]);blank=blank||cells[i].empty();}
    const auto a=ParseTableClock(cells[start_col]),b=ParseTableClock(cells[end_col]);
    View reason;
    if(blank){++key_blank;reason="分類列空欄";}
    else if(cells[start_col].empty()||cells[end_col].empty()){++time_blank;reason="開始・終了空欄";}
    else if(!a||!b){++invalid;reason="日時形式対象外";}
    else if(b->seconds<a->seconds){++reversed;reason="終了が開始より前";}
    if(!reason.empty()){held+='\n';held+=std::to_string(n);held+='\t';held+=reason;held+='\t';held+=line;continue;}
    const int64_t duration=b->seconds-a->seconds;const bool approx=a->minutes_only||b->minutes_only;
    auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& g){return g.key==key;});
    if(it==groups.end()){groups.push_back({key});it=groups.end()-1;it->min=it->max=duration;}
    const TableClockInterval x{a->seconds,b->seconds,cells[start_col],cells[end_col],{n}};
    it->entries.push_back(x);all.push_back(x);it->rows.push_back(n);
    it->sum+=duration;it->min=std::min(it->min,duration);it->max=std::max(it->max,duration);it->minute+=approx;
    ++valid;sum+=duration;minute+=approx;
    used+='\n';used+=std::to_string(n)+"\t"+std::to_string(duration)+"\t"+FormatTableDuration(duration)+"\t"+(approx?"分までを含む":"秒まで")+"\t";used+=line;
  }
  if(!n)return std::nullopt;
  for(View k:key_names){if(!group_table.empty())group_table+='\t';group_table+="分類："+std::string(k);}
  merged_table=group_table+"\t統合開始\t統合終了\t区間秒\t区間長\t元データ行";
  group_table+="\t件数\t所要秒合計\t所要時間合計\t重複除外秒\t重複除外時間\t重複分秒\t最短秒\t最長秒\t分精度あり\t元データ行";
  auto append_key=[](std::string& out,const std::vector<View>& key){out+='\n';
    for(size_t i=0;i<key.size();++i){if(i)out+='\t';out+=key[i];}};
  for(const auto& g:groups){
    const auto merged=MergeTableIntervals(g.entries);const int64_t union_sec=TableUnionSeconds(merged);
    append_key(group_table,g.key);
    group_table+="\t"+std::to_string(g.rows.size())+"\t"+std::to_string(g.sum)+"\t"+FormatTableDuration(g.sum)+
      "\t"+std::to_string(union_sec)+"\t"+FormatTableDuration(union_sec)+"\t"+std::to_string(g.sum-union_sec)+
      "\t"+std::to_string(g.min)+"\t"+std::to_string(g.max)+"\t"+std::to_string(g.minute)+"\t"+TableIntervalRows(g.rows);
    for(const auto& x:merged){append_key(merged_table,g.key);merged_table+='\t';merged_table+=x.start_text;merged_table+='\t';merged_table+=x.end_text;
      const int64_t length=x.end-x.start;merged_table+="\t"+std::to_string(length)+"\t"+FormatTableDuration(length)+"\t"+TableIntervalRows(x.rows);}
  }
  const int64_t global_union=TableUnionSeconds(MergeTableIntervals(all));
  summary="開始・終了の所要時間： "+std::string(*start)+" → "+std::string(*end)+"\n入力 "+std::to_string(n)+"行 / 集計 "+std::to_string(valid)+"行";
  if(valid)summary+="\n行別合計 "+FormatTableDuration(sum)+" / 全分類の重複除外区間長 "+FormatTableDuration(global_union)+
    " / 重複分 "+FormatTableDuration(sum-global_union);
  else summary+="\n対象なし";
  summary+="\n分類列空欄 "+std::to_string(key_blank)+"行 / 開始・終了空欄 "+std::to_string(time_blank)+
    "行 / 日時形式対象外 "+std::to_string(invalid)+"行 / 終了が開始より前 "+std::to_string(reversed)+"行 / 分精度あり "+std::to_string(minute)+"行";
  summary+="\n※ 日付つきの同じ現地時刻系で計算。秒省略は00として計算し、実測秒ではありません。時差・夏時間・中断は推定しません。重複除外は入力区間の和集合であり実際の稼働時間ではありません。時刻区間が0秒の行は合計・個別表に含め、区間表には含めません。元データ行は見出しの次を1行目とします。";
  for(const auto& o:result.outputs)if(o.size()>32768)return std::nullopt;
  return result;
}


// Compare explicit before/planned/observed values without inferring that an
// operation was applied or that a blank was a configured empty value.
// The exact 【空値】 marker is reserved, not a literal configuration string.
inline constexpr std::array<View,7> kChangeVerificationLabels={
 "確認概要","全項目照合TSV","範囲別件数TSV","予定値と一致した変更","旧値のまま","予定外の実績値","確認保留"
};
struct ChangeVerification {std::array<std::string,7> outputs;};
inline std::optional<ChangeVerification> VerifyPlannedChanges(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 auto next=[&](){const auto e=source.find('\n');View line=source.substr(0,e);
   source.remove_prefix(e==View::npos?source.size():e+1);
   if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 constexpr View header="範囲\t項目\t変更前\t予定値\t実績値";
 constexpr View empty_value="【空値】";
 if(next()!=header)return std::nullopt;
 struct Row{View original;std::vector<View> values;};
 std::vector<Row> rows;std::map<std::pair<View,View>,size_t> counts;
 while(!source.empty()){
  auto line=next();auto f=RegisterTSVCells(line);
  if(f.size()!=5||rows.size()>=100)return std::nullopt;
  for(auto v:f)if(!v.empty()&&(!TaskCellSafe(v)||v.find('"')!=View::npos))return std::nullopt;
  if(f[0]==empty_value||f[1]==empty_value)return std::nullopt;
  if(!f[0].empty()&&!f[1].empty())++counts[{f[0],f[1]}];
  rows.push_back({line,std::move(f)});
 }
 if(rows.empty())return std::nullopt;
 ChangeVerification out;
 auto &[summary,all,groups,changed,old,unexpected,held]=out.outputs;
 constexpr View result_head="元データ行\t状態\t確認事項\t範囲\t項目\t変更前\t予定値\t実績値";
 all=changed=old=unexpected=held=std::string(result_head);
 // 0 total, 1 match changed, 2 match unchanged, 3 old, 4 unexpected, 5 held
 using Counts=std::array<size_t,6>;Counts total{};std::map<View,Counts> by_scope;
 size_t n=0;
 for(const auto& row:rows){
  ++n;const auto& f=row.values;auto& scope=by_scope[f[0]];
  ++total[0];++scope[0];size_t state=5;std::string why;
  if(f[0].empty()||f[1].empty())why="範囲・項目のキー空欄";
  else if(counts[{f[0],f[1]}]>1)why="同一範囲・項目が重複";
  else if(f[2].empty()||f[3].empty()||f[4].empty()){
   why="未記入：";
   constexpr View names[]={"変更前","予定値","実績値"};
   bool first=true;
   for(size_t i=2;i<=4;++i)if(f[i].empty()){
    if(!first)why+="、";why+=names[i-2];first=false;
   }
  }else if(f[4]==f[3]){
   if(f[2]==f[3]){state=2;why="変更前・予定値・実績値の一致";}
   else{state=1;why="変更前と異なる予定値に実績値が一致";}
  }else if(f[4]==f[2]){
   state=3;why="予定値と異なり変更前の値に一致";
  }else{
   state=4;why=f[2]==f[3]?"変更なし予定と異なる実績値":"変更前・予定値のどちらとも不一致";
  }
  ++total[state];++scope[state];
  constexpr View labels[]={"","予定値一致","変更なし予定一致","旧値一致","予定外の値","保留"};
  std::string line=std::to_string(n)+"\t"+std::string(labels[state])+"\t"+why+"\t"+std::string(row.original);
  all+="\n"+line;
  if(state==1)changed+="\n"+line;
  else if(state==3)old+="\n"+line;
  else if(state==4)unexpected+="\n"+line;
  else if(state==5)held+="\n"+line;
 }
 groups="範囲\t全入力行\t予定値一致\t変更なし予定一致\t旧値一致\t予定外の値\t保留";
 for(const auto& [scope,count]:by_scope){
  groups+="\n";groups+=scope;
  for(size_t c:count)groups+="\t"+std::to_string(c);
 }
 summary="変更前・予定値・実績値の照合\n入力 "+std::to_string(total[0])+
  "行 / 予定値一致 "+std::to_string(total[1])+"行 / 変更なし予定一致 "+std::to_string(total[2])+
  "行 / 旧値一致 "+std::to_string(total[3])+"行 / 予定外の値 "+std::to_string(total[4])+
  "行 / 保留 "+std::to_string(total[5])+"行";
 summary+="\n※ 入力された文字列を完全一致で比較しています。空欄は未記入、明示の【空値】は確認された空値。実際の設定変更や適用成功・障害・切戻し要否は断定しません。重複や不明項目は保留し、元データを保持します。";
 for(const auto& v:out.outputs)if(v.empty()||v.size()>32768)return std::nullopt;
 return out;
}

// Exact nonnegative decimal totals for one explicitly named numeric column.
// No units, commas, exponent, sign, coercion, rounding or floating point.
inline constexpr std::array<View,4> kTableNumericRollupLabels={
  "集計概要","分類別数値集計TSV","集計した元行","集計対象外の元行"
};
struct TableNumericRollup {std::array<std::string,4> outputs;};
inline std::optional<uint64_t> DecimalMilli(View value){
  const auto dot=value.find('.');
  const auto integer=value.substr(0,dot);
  const auto frac=dot==View::npos?View{}:value.substr(dot+1);
  if(integer.empty()||integer.size()>12||frac.size()>3||
     (dot!=View::npos&&frac.empty()))return std::nullopt;
  uint64_t whole=0,fraction=0;
  for(char c:integer){if(c<'0'||c>'9')return std::nullopt;whole=whole*10+(c-'0');}
  for(char c:frac){if(c<'0'||c>'9')return std::nullopt;fraction=fraction*10+(c-'0');}
  for(size_t i=frac.size();i<3;++i)fraction*=10;
  return whole*1000+fraction;
}
inline std::string FormatMilli(uint64_t n){
  std::string out=std::to_string(n/1000);
  if(n%1000){std::string tail=std::to_string(1000+n%1000).substr(1);
    while(tail.back()=='0')tail.pop_back();out+="."+tail;}
  return out;
}
// Generic explicit row filtering. Literal text is never normalized or
// interpreted as regex; only the separate safety gate uses NFKC.
// Numeric comparisons use the same bounded exact nonnegative milliunits as
// numeric rollups. A missing/malformed numeric cell is unknown, not zero.
inline constexpr std::array<View,6> kTableFilterLabels={
  "抽出概要","該当行TSV","非該当行TSV","判定保留行TSV","全行の判定根拠TSV","条件別件数TSV"
};
struct TableFilter{std::array<std::string,6> outputs;};
enum class TableFilterTruth{No,Yes,Unknown};
inline std::optional<TableFilter> FilterGenericTable(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const size_t p=source.find('\n');View line=source.substr(0,p);
    source.remove_prefix(p==View::npos?source.size():p+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto strip=[](View line,View jp,View ascii)->std::optional<View>{
    if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());else return std::nullopt;
    return line;};
  const auto mode=strip(next(),"条件結合：","条件結合:");
  if(!mode||(*mode!="すべて"&&*mode!="いずれか"))return std::nullopt;
  const bool all=*mode=="すべて";
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  struct Rule{
    View column,op,value;size_t col=0;std::optional<uint64_t> limit;
    size_t yes=0,no=0,unknown=0;
  };
  std::vector<Rule> rules;bool table=false;
  constexpr View text_ops[]={"一致","不一致","含む","含まない","先頭","末尾","空欄","入力あり"};
  constexpr View number_ops[]={"数値以上","数値以下","数値超","数値未満","数値一致"};
  while(!source.empty()){
    const auto line=next();if(line=="【表】"){table=true;break;}
    const auto raw=strip(line,"条件：","条件:");if(!raw||rules.size()>=8)return std::nullopt;
    const auto cells=RegisterTSVCells(*raw);if(cells.size()<2||cells.size()>3||
        cells[0].empty()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    const View op=cells[1],value=cells.size()==3?cells[2]:View{};
    const bool text=std::find(std::begin(text_ops),std::end(text_ops),op)!=std::end(text_ops);
    const bool numeric=std::find(std::begin(number_ops),std::end(number_ops),op)!=std::end(number_ops);
    if(!text&&!numeric)return std::nullopt;
    const bool empty_op=op=="空欄"||op=="入力あり";
    if(empty_op?!value.empty():value.empty())return std::nullopt;
    const auto limit=numeric?DecimalMilli(value):std::optional<uint64_t>{};
    if(numeric&&!limit)return std::nullopt;
    if(std::any_of(rules.begin(),rules.end(),[&](const Rule& r){return r.column==cells[0]&&r.op==op&&r.value==value;}))
      return std::nullopt;
    rules.push_back({cells[0],op,value,0,limit});
  }
  if(!table||rules.empty()||source.empty())return std::nullopt;
  const auto header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i)
    if(heads[i].empty()||!safe(heads[i])||std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  for(auto& rule:rules){
    const auto it=std::find(heads.begin(),heads.end(),rule.column);
    if(it==heads.end())return std::nullopt;
    rule.col=it-heads.begin();
  }
  TableFilter out;
  auto& [summary,matched,excluded,held,audit,conditions]=out.outputs;
  matched=excluded=held=std::string(header);
  audit="元データ行\t全体判定";
  conditions="条件番号\t列名\t比較方法\t指定値\t一致行数\t不一致行数\t判定保留行数";
  for(size_t n=0;n<rules.size();++n)audit+="\t条件"+std::to_string(n+1);
  const auto evaluate=[](const Rule& rule,View v)->TableFilterTruth{
    bool yes=false;
    if(rule.limit){
      const auto number=DecimalMilli(v);if(!number)return TableFilterTruth::Unknown;
      if(rule.op=="数値以上")yes=*number>=*rule.limit;
      else if(rule.op=="数値以下")yes=*number<=*rule.limit;
      else if(rule.op=="数値超")yes=*number>*rule.limit;
      else if(rule.op=="数値未満")yes=*number<*rule.limit;
      else yes=*number==*rule.limit;
    }else if(rule.op=="一致")yes=v==rule.value;
    else if(rule.op=="不一致")yes=v!=rule.value;
    else if(rule.op=="含む")yes=v.find(rule.value)!=View::npos;
    else if(rule.op=="含まない")yes=v.find(rule.value)==View::npos;
    else if(rule.op=="先頭")yes=v.starts_with(rule.value);
    else if(rule.op=="末尾")yes=v.ends_with(rule.value);
    else if(rule.op=="空欄")yes=v.empty();
    else if(rule.op=="入力あり")yes=!v.empty();
    return yes?TableFilterTruth::Yes:TableFilterTruth::No;
  };
  auto label=[](TableFilterTruth t)->View{
    return t==TableFilterTruth::Yes?"一致":t==TableFilterTruth::No?"不一致":"判定保留";
  };
  size_t n=0,yes_rows=0,no_rows=0,unknown_rows=0;
  while(!source.empty()){
    const auto line=next();if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;bool any_yes=false,any_no=false,any_unknown=false;std::string details;
    for(auto& rule:rules){
      const auto v=evaluate(rule,cells[rule.col]);details+='\t';details+=label(v);
      if(v==TableFilterTruth::Yes){++rule.yes;any_yes=true;}
      else if(v==TableFilterTruth::No){++rule.no;any_no=true;}
      else{++rule.unknown;any_unknown=true;}
    }
    const auto result=all?(any_no?TableFilterTruth::No:any_unknown?TableFilterTruth::Unknown:TableFilterTruth::Yes):
      (any_yes?TableFilterTruth::Yes:any_unknown?TableFilterTruth::Unknown:TableFilterTruth::No);
    auto* target=&held;
    if(result==TableFilterTruth::Yes){target=&matched;++yes_rows;}
    else if(result==TableFilterTruth::No){target=&excluded;++no_rows;}
    else ++unknown_rows;
    *target+='\n';*target+=line;
    audit+='\n';audit+=std::to_string(n);audit+='\t';audit+=label(result);audit+=details;
  }
  if(!n)return std::nullopt;
  for(size_t i=0;i<rules.size();++i){
    const auto& r=rules[i];conditions+='\n';conditions+=std::to_string(i+1);conditions+='\t';conditions+=r.column;
    conditions+='\t';conditions+=r.op;conditions+='\t';conditions+=r.value;
    conditions+="\t"+std::to_string(r.yes)+"\t"+std::to_string(r.no)+"\t"+std::to_string(r.unknown);
  }
  summary="表の行抽出： "+std::string(*mode)+"の条件（"+std::to_string(rules.size())+"件）\n入力 "+std::to_string(n)+
    "行 / 該当 "+std::to_string(yes_rows)+"行 / 非該当 "+std::to_string(no_rows)+"行 / 判定保留 "+std::to_string(unknown_rows)+"行";
  summary+="\n※ 文字は大文字小文字・全角半角・先頭ゼロを区別する完全な元文字列で比較。不一致・含まないは空欄も条件に該当します。空欄を除くには「すべて」で入力ありも指定してください。数値比較は半角数字・整数12桁、小数3桁以内の非負値のみ。空欄や形式対象外をゼロにせず判定保留にします。";
  summary+="\nすべて：不一致があれば非該当、他に保留があれば判定保留。いずれか：一致があれば該当、他に保留があれば判定保留。元の行順、重複行、列をそのまま保持。元データ行は見出しの次を1行目とします。";
  for(const auto& v:out.outputs)if(v.size()>32768)return std::nullopt;
  return out;
}

// Stable, explicit multi-column sorting and projection for paste-only TSV.
// Preserve original values and row identity. No locale-dependent collation,
// numeric coercion, time-zone assumptions, or mutation of the source.
inline constexpr std::array<View,6> kTableSortLabels={
  "整理概要","指定列の並べ替えTSV","全列の並べ替えTSV","並べ替え保留の元行TSV","元行対応TSV","保留理由TSV"
};
struct TableSort {std::array<std::string,6> outputs;};
inline std::optional<TableSort> SortSelectGenericTable(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto p=source.find('\n');View line=source.substr(0,p);
    source.remove_prefix(p==View::npos?source.size():p+1);if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto directive=[](View line,View jp,View ascii)->std::optional<View>{
    if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());else return std::nullopt;
    return line;};
  const auto selected=directive(next(),"出力列：","出力列:");
  if(!selected||selected->empty())return std::nullopt;
  const auto selection=RegisterTSVCells(*selected);
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  if(selection.empty()||selection.size()>32||!std::all_of(selection.begin(),selection.end(),safe))return std::nullopt;
  for(size_t i=0;i<selection.size();++i)if(selection[i].empty()||
      std::find(selection.begin(),selection.begin()+i,selection[i])!=selection.begin()+i)return std::nullopt;
  struct Key {View column,type,order;size_t col=0;};
  std::vector<Key> keys;bool table=false;
  while(!source.empty()){
    const View line=next();if(line=="【表】"){table=true;break;}
    const auto raw=directive(line,"並べ替え：","並べ替え:");if(!raw||keys.size()>=4)return std::nullopt;
    const auto cells=RegisterTSVCells(*raw);
    if(cells.size()!=3||cells[0].empty()||!std::all_of(cells.begin(),cells.end(),safe)||
       (cells[1]!="文字"&&cells[1]!="数値"&&cells[1]!="日時")||(cells[2]!="昇順"&&cells[2]!="降順")||
       std::any_of(keys.begin(),keys.end(),[&](const Key& k){return k.column==cells[0];}))return std::nullopt;
    keys.push_back({cells[0],cells[1],cells[2]});
  }
  if(!table||keys.empty()||source.empty())return std::nullopt;
  const View header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i)
    if(heads[i].empty()||!safe(heads[i])||std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  std::vector<size_t> out_cols;
  for(auto col:selection){const auto it=std::find(heads.begin(),heads.end(),col);if(it==heads.end())return std::nullopt;out_cols.push_back(it-heads.begin());}
  for(auto& key:keys){const auto it=std::find(heads.begin(),heads.end(),key.column);if(it==heads.end())return std::nullopt;key.col=it-heads.begin();}
  struct Row {size_t n;View line;std::vector<View> cells;std::vector<uint64_t> numeric;};
  std::vector<Row> valid;
  TableSort out;auto& [summary,projected,all_rows,held,mapping,reasons]=out.outputs;
  all_rows=held=std::string(header);
  auto projection=[&](const auto& cells){std::string value;for(size_t i=0;i<out_cols.size();++i){
      if(i)value+='\t';value+=cells[out_cols[i]];}return value;};
  projected=projection(heads);
  mapping="出力データ行\t元データ行";
  reasons="元データ行\t条件番号\t列名\t保留理由";
  size_t n=0,held_n=0,minute_rows=0;
  while(!source.empty()){
    const auto line=next();if(line.empty()||n>=500)return std::nullopt;
    auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;bool bad=false,minute=false;std::vector<uint64_t> values(keys.size());
    for(size_t i=0;i<keys.size();++i){
      const auto& k=keys[i];const View v=cells[k.col];View why;
      if(v.empty())why="空欄";
      else if(k.type=="数値"){
        const auto value=DecimalMilli(v);if(!value)why="数値形式対象外";else values[i]=*value;
      }else if(k.type=="日時"){
        const auto value=ParseTableClock(v);if(!value)why="日時形式対象外";
        else{values[i]=static_cast<uint64_t>(value->seconds);minute|=value->minutes_only;}
      }
      if(!why.empty()){bad=true;reasons+='\n';reasons+=std::to_string(n)+"\t"+std::to_string(i+1)+"\t";
        reasons+=k.column;reasons+='\t';reasons+=why;}
    }
    if(bad){++held_n;held+='\n';held+=line;continue;}
    minute_rows+=minute;valid.push_back({n,line,std::move(cells),std::move(values)});
  }
  if(!n)return std::nullopt;
  std::stable_sort(valid.begin(),valid.end(),[&](const Row& a,const Row& b){
    for(size_t i=0;i<keys.size();++i){
      const auto& k=keys[i];int cmp=0;
      if(k.type=="文字")cmp=a.cells[k.col].compare(b.cells[k.col]);
      else cmp=a.numeric[i]<b.numeric[i]?-1:a.numeric[i]>b.numeric[i]?1:0;
      if(cmp!=0)return k.order=="昇順"?cmp<0:cmp>0;
    }
    return false;
  });
  for(size_t i=0;i<valid.size();++i){
    const auto& r=valid[i];projected+='\n';projected+=projection(r.cells);
    all_rows+='\n';all_rows+=r.line;
    mapping+='\n';mapping+=std::to_string(i+1)+"\t"+std::to_string(r.n);
  }
  summary="表の並べ替え・列選択\n入力 "+std::to_string(n)+"行 / 並べ替え "+std::to_string(valid.size())+
    "行 / 保留 "+std::to_string(held_n)+"行 / 出力 "+std::to_string(selection.size())+"列";
  summary+="\n並べ替え優先順：";
  for(size_t i=0;i<keys.size();++i){if(i)summary+=" → ";summary+=keys[i].column;
    summary+="（"+std::string(keys[i].type)+"・"+std::string(keys[i].order)+"）";}
  summary+="\n日時分精度を含む有効行 "+std::to_string(minute_rows)+"行。";
  summary+="\n※ 文字は元UTF-8文字列の順序（読み順ではない）で、大文字小文字・全角半角・先頭ゼロを区別。数値は半角数字・非負・整数12桁／小数3桁まで。日時は日付つき同一現地時刻系、秒省略は00とし時差・夏時間を推定しません。どれかの並べ替え列が空欄・形式対象外なら保留。全キー同値なら元の行順を維持し、重複行は削除しません。元データ行は見出しの次を1行目とします。";
  for(const auto& value:out.outputs)if(value.size()>32768)return std::nullopt;
  return out;
}

// Offline classification against explicitly supplied IPv4 CIDR ranges.
// No probing, route inference, DNS, or assertion of reachability.
inline constexpr std::array<View,7> kTableIpv4Labels={
  "分類概要","単一範囲の元行TSV","複数範囲の元行TSV","範囲外の元行TSV","判定保留の元行TSV","元行・範囲対応TSV","範囲別件数TSV"
};
struct TableIpv4Ranges{std::array<std::string,7> outputs;};
inline std::optional<uint32_t> ParseTableIpv4(View value){
  uint32_t result=0;
  for(int i=0;i<4;++i){
    const auto dot=value.find('.');
    if((i==3)!=(dot==View::npos))return std::nullopt;
    const auto part=value.substr(0,dot);
    if(part.empty()||part.size()>3||(part.size()>1&&part.front()=='0'))return std::nullopt;
    unsigned octet=0;for(char c:part){if(c<'0'||c>'9')return std::nullopt;octet=octet*10+c-'0';}
    if(octet>255)return std::nullopt;
    result=(result<<8)|octet;
    if(dot!=View::npos)value.remove_prefix(dot+1);
  }
  return result;
}
inline std::optional<std::pair<uint32_t,uint32_t>> ParseTableCidr(View value){
  const auto slash=value.find('/');
  if(slash==View::npos)return std::nullopt;
  const auto address=ParseTableIpv4(value.substr(0,slash));
  const auto prefix=value.substr(slash+1);
  if(!address||prefix.empty()||prefix.size()>2||(prefix.size()>1&&prefix.front()=='0'))return std::nullopt;
  unsigned n=0;for(char c:prefix){if(c<'0'||c>'9')return std::nullopt;n=n*10+c-'0';}
  if(n>32)return std::nullopt;
  const uint32_t mask=n==0?0u:static_cast<uint32_t>(0xffffffffu<<(32-n));
  // A host address is not silently rewritten as a network.
  if((*address&mask)!=*address)return std::nullopt;
  return std::pair{*address,mask};
}
inline std::optional<TableIpv4Ranges> ClassifyTableIpv4(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto end=source.find('\n');View v=source.substr(0,end);
    source.remove_prefix(end==View::npos?source.size():end+1);if(v.ends_with("\r"))v.remove_suffix(1);return v;};
  auto directive=[](View line,View jp,View ascii)->std::optional<View>{
    if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());else return std::nullopt;
    return line;};
  const auto ip_col=directive(next(),"IP列：","IP列:");
  const auto safe=[](View v){return v.empty()||(TaskCellSafe(v)&&v.find('"')==View::npos);};
  if(!ip_col||ip_col->empty()||!safe(*ip_col)||ip_col->find('\t')!=View::npos)return std::nullopt;
  struct Range{View label,cidr;uint32_t network,mask;size_t count=0;};
  std::vector<Range> ranges;bool table=false;
  while(!source.empty()){
    const auto line=next();if(line=="【表】"){table=true;break;}
    const auto val=directive(line,"範囲：","範囲:");if(!val||ranges.size()>=16)return std::nullopt;
    const auto cells=RegisterTSVCells(*val);
    if(cells.size()!=2||cells[0].empty()||!safe(cells[0])||!safe(cells[1])||
      std::any_of(ranges.begin(),ranges.end(),[&](const Range& r){return r.label==cells[0];}))return std::nullopt;
    const auto parsed=ParseTableCidr(cells[1]);if(!parsed)return std::nullopt;
    ranges.push_back({cells[0],cells[1],parsed->first,parsed->second});
  }
  if(!table||ranges.empty()||source.empty())return std::nullopt;
  const auto header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i)if(heads[i].empty()||!safe(heads[i])||
    std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  const auto it=std::find(heads.begin(),heads.end(),*ip_col);if(it==heads.end())return std::nullopt;
  const size_t col=it-heads.begin();
  TableIpv4Ranges out;auto& [summary,single,multiple,outside,held,evidence,counts]=out.outputs;
  single=multiple=outside=held=std::string(header);
  evidence="元データ行\tIP原文\t判定\t範囲番号\t範囲名\tCIDR";
  counts="範囲番号\t範囲名\tCIDR\t一致行数";
  size_t n=0;std::array<size_t,4> totals{};
  while(!source.empty()){
    const auto line=next();if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;const auto ip=ParseTableIpv4(cells[col]);std::vector<size_t> hits;
    if(ip)for(size_t i=0;i<ranges.size();++i)if((*ip&ranges[i].mask)==ranges[i].network){hits.push_back(i);++ranges[i].count;}
    const size_t category=!ip?3:hits.empty()?2:hits.size()==1?0:1;
    ++totals[category];auto& bucket=out.outputs[category+1];bucket+='\n';bucket+=line;
    const auto prefix=std::to_string(n)+"\t"+std::string(cells[col])+"\t";
    if(hits.empty())evidence+="\n"+prefix+(!ip?(cells[col].empty()?"空欄":"IPv4形式対象外"):"範囲外")+"\t\t\t";
    else for(size_t i:hits){const auto& r=ranges[i];evidence+="\n"+prefix+(hits.size()==1?"単一":"複数");
      evidence+="\t"+std::to_string(i+1)+"\t"+std::string(r.label)+"\t"+std::string(r.cidr);}
  }
  if(!n)return std::nullopt;
  for(size_t i=0;i<ranges.size();++i){const auto& r=ranges[i];counts+="\n"+std::to_string(i+1)+"\t"+std::string(r.label)+"\t"+std::string(r.cidr)+"\t"+std::to_string(r.count);}
  summary="IPv4台帳の範囲分類\n入力 "+std::to_string(n)+"行 / 単一範囲 "+std::to_string(totals[0])+
    "行 / 複数範囲 "+std::to_string(totals[1])+"行 / 範囲外 "+std::to_string(totals[2])+"行 / 判定保留 "+std::to_string(totals[3])+"行";
  summary+="\n※ 指定されたCIDRの数値上の包含だけを判定します。通信可否・実際の経路・機器の所属・ネットワーク／ブロードキャストアドレスの使用可否は推定しません。重複範囲はすべて表示し、最長一致で勝手に選びません。範囲別件数は重複計上があります。CIDRのホスト部は0、IPv4は半角4オクテット・先頭ゼロなし。元行・重複は保持し、見出しの次を1行目とします。";
  for(const auto& v:out.outputs)if(v.size()>32768)return std::nullopt;
  return out;
}

// Offline comparison of an explicit same-scope device inventory. Multiple
// observations are potential review points, never device identity or an
// assertion of duplicate active IPs, due to DHCP, aliases, VM/NIC changes.
inline constexpr std::array<View,6> kNetworkIdentityLabels={
 "端末台帳照合概要","全行・正規化と確認事項TSV","複数対応グループTSV",
 "複数対応・元行証跡TSV","同一対応の反復元行TSV","確認保留元行TSV"
};
struct NetworkIdentityReview {std::array<std::string,6> outputs;};
inline std::optional<std::string> NormalizeInventoryHost(View value){
 if(value.size()>254||value.empty())return std::nullopt;
 if(value.ends_with("."))value.remove_suffix(1);
 if(value.empty()||value.size()>253)return std::nullopt;
 std::string out;size_t label=0;char last=0;
 for(char c:value){
  if(c=='.'){
   if(!label||label>63||last=='-')return std::nullopt;
   out+=c;label=0;last=c;continue;
  }
  const bool alpha=(c>='a'&&c<='z')||(c>='A'&&c<='Z'),digit=c>='0'&&c<='9';
  if(!alpha&&!digit&&c!='-')return std::nullopt;
  if(!label&&c=='-')return std::nullopt;
  out+=c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;
  ++label;last=c;
 }
 if(!label||label>63||last=='-')return std::nullopt;
 // Numeric dotted addresses are not host identifiers in this lane.
 if(ParseTableIpv4(out))return std::nullopt;
 return out;
}
inline std::optional<std::string> NormalizeInventoryIpv4(View value){
 auto ip=ParseTableIpv4(value);if(!ip)return std::nullopt;
 const auto first=*ip>>24;
 if(first==0||first==127||first>=224)return std::nullopt;
 return std::to_string(first)+"."+std::to_string((*ip>>16)&255)+"."+
   std::to_string((*ip>>8)&255)+"."+std::to_string(*ip&255);
}
inline std::optional<std::string> NormalizeInventoryMac(View value){
 const auto hex=[](char c)->int {
  return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
 };
 std::array<unsigned,6> bytes{};
 auto fill=[&](View digits){
   if(digits.size()!=12)return false;
   for(size_t i=0;i<6;++i){
    const int a=hex(digits[i*2]),b=hex(digits[i*2+1]);
    if(a<0||b<0)return false;bytes[i]=static_cast<unsigned>(a*16+b);
   }
   return true;
 };
 std::string digits;
 if(value.size()==12){if(!fill(value))return std::nullopt;}
 else if(value.size()==17||value.size()==14){
  const char sep=value.size()==14?'.':value[2];
  if(value.size()==17&&sep!=':'&&sep!='-')return std::nullopt;
  const size_t len=sep=='.'?4:2,groups=sep=='.'?3:6;
  for(size_t i=0;i<groups;++i){
   digits+=value.substr(i*(len+1),len);
   if(i+1<groups&&value[i*(len+1)+len]!=sep)return std::nullopt;
  }
  if(!fill(digits))return std::nullopt;
 }else return std::nullopt;
 if((bytes[0]&1)||std::all_of(bytes.begin(),bytes.end(),[](auto b){return b==0;}))return std::nullopt;
 std::string result;
 for(auto b:bytes){if(!result.empty())result+=':';result+="0123456789ABCDEF"[b>>4];result+="0123456789ABCDEF"[b&15];}
 return result;
}
inline std::optional<NetworkIdentityReview> ReviewNetworkIdentity(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 auto next=[&](){const auto end=source.find('\n');auto line=source.substr(0,end);source.remove_prefix(end==View::npos?source.size():end+1);if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 const auto header=next();
 if(header!="セグメント\tホスト名\tIPv4\tMAC")return std::nullopt;
 struct Row{View line,scope;std::array<std::optional<std::string>,3> values;std::string notes;std::vector<std::string> flags;};
 std::vector<Row> rows;
 const std::array<View,3> labels={"ホスト名","IPv4","MAC"};
 using FullKey=std::tuple<std::string,std::string,std::string,std::string>;
 std::map<FullKey,std::vector<size_t>> duplicates;
 struct Relation{size_t anchor,target;View label;};
 constexpr std::array<Relation,6> relations{{
  {1,2,"IPv4→複数MAC"},{1,0,"IPv4→複数ホスト名"},{2,1,"MAC→複数IPv4"},
  {2,0,"MAC→複数ホスト名"},{0,1,"ホスト名→複数IPv4"},{0,2,"ホスト名→複数MAC"}}};
 using GroupKey=std::tuple<size_t,std::string,std::string>;
 std::map<GroupKey,std::map<std::string,std::vector<size_t>>> groups;
 auto add=[](std::string& text,View v){if(!text.empty())text+=" / ";text+=v;};
 while(!source.empty()){
  const auto line=next();if(line.empty()||rows.size()>=300)return std::nullopt;
  const auto f=RegisterTSVCells(line);
  if(f.size()!=4)return std::nullopt;
  for(auto v:f)if(!v.empty()&&(!TaskCellSafe(v)||v.find('"')!=View::npos))return std::nullopt;
  Row row{line,f[0],{NormalizeInventoryHost(f[1]),NormalizeInventoryIpv4(f[2]),NormalizeInventoryMac(f[3])},{},{}};
  if(row.scope.empty())add(row.notes,"セグメント空欄");
  for(size_t j=0;j<3;++j)if(!row.values[j])add(row.notes,std::string(labels[j])+(f[j+1].empty()?"空欄":"形式対象外または端末アドレス対象外"));
  const auto n=rows.size();
  if(!row.scope.empty()){
   for(size_t r=0;r<relations.size();++r){
    const auto rel=relations[r];
    if(row.values[rel.anchor]&&row.values[rel.target])
     groups[{r,std::string(row.scope),*row.values[rel.anchor]}][*row.values[rel.target]].push_back(n);
   }
   if(std::all_of(row.values.begin(),row.values.end(),[](const auto& x){return x.has_value();}))
    duplicates[{std::string(row.scope),*row.values[0],*row.values[1],*row.values[2]}].push_back(n);
  }
  rows.push_back(std::move(row));
 }
 if(rows.empty())return std::nullopt;
 NetworkIdentityReview result;auto& [summary,all,many,evidence,repeat,held]=result.outputs;
 all="元データ行\tセグメント\tホスト名原文\tIPv4原文\tMAC原文\tホスト名照合値\tIPv4照合値\tMAC照合値\t確認事項";
 many="対応グループID\tセグメント\t確認区分\t基準照合値\t相手値の種類数\t元行数";
 evidence="対応グループID\t元データ行\tセグメント\tホスト名原文\tIPv4原文\tMAC原文\t相手照合値";
 repeat="反復ID\t元データ行\tセグメント\tホスト名\tIPv4\tMAC";
 held="元データ行\tセグメント\tホスト名\tIPv4\tMAC\t保留理由";
 size_t conflict_groups=0,repeat_groups=0,conflict_rows=0,repeated_rows=0,held_rows=0;
 std::array<size_t,6> categories{};
 for(const auto& [key,targets]:groups){
  if(targets.size()<2)continue;
  const auto& [r,scope,value]=key;
  ++conflict_groups;++categories[r];
  const std::string id="G"+std::to_string(conflict_groups);
  size_t lines=0;
  for(const auto& [target,indices]:targets){
   lines+=indices.size();
   for(size_t i:indices){
    rows[i].flags.push_back(std::string(relations[r].label)+"（"+id+"）");
    evidence+="\n"+id+"\t"+std::to_string(i+1)+"\t"+std::string(rows[i].line)+"\t"+target;
   }
  }
  many+="\n"+id+"\t"+scope+"\t"+std::string(relations[r].label)+"\t"+value+"\t"+std::to_string(targets.size())+"\t"+std::to_string(lines);
 }
 for(const auto& [key,indices]:duplicates){
  if(indices.size()<2)continue;
  const std::string id="R"+std::to_string(++repeat_groups);
  for(size_t i:indices){
   ++repeated_rows;rows[i].flags.push_back("同一対応反復（"+id+"）");
   repeat+="\n"+id+"\t"+std::to_string(i+1)+"\t"+std::string(rows[i].line);
  }
 }
 for(size_t i=0;i<rows.size();++i){
  const auto& row=rows[i];
  if(std::any_of(row.flags.begin(),row.flags.end(),[](const auto& f){return f.starts_with("IPv4→")||f.starts_with("MAC→")||f.starts_with("ホスト名→");}))++conflict_rows;
  std::string notes=row.notes;
  if(!row.notes.empty()){++held_rows;held+="\n"+std::to_string(i+1)+"\t"+std::string(row.line)+"\t"+row.notes;}
  for(const auto& f:row.flags)add(notes,f);
  all+="\n"+std::to_string(i+1)+"\t"+std::string(row.line);
  for(const auto& v:row.values)all+="\t"+v.value_or("");
  all+="\t"+(notes.empty()?"提示範囲に複数対応なし":notes);
 }
 summary="端末台帳・アドレス対応の確認\n入力 "+std::to_string(rows.size())+"行 / 複数対応 "+std::to_string(conflict_groups)+
 "グループ・"+std::to_string(conflict_rows)+"行 / 同一対応反復 "+std::to_string(repeat_groups)+"グループ・"+
 std::to_string(repeated_rows)+"行 / 確認保留 "+std::to_string(held_rows)+"行";
 for(size_t r=0;r<relations.size();++r)summary+="\n"+std::string(relations[r].label)+"："+std::to_string(categories[r])+"グループ";
 summary+="\n※ 同じ明示セグメント内の貼付記録だけを比較します。ホスト名はASCIIの大文字小文字・末尾ドット、MACは区切り表記を統一します。IPとMACの端末アドレス対象外・空欄は保留し、判明した項目だけでも比較。DHCP再割当、複数NIC、別名、仮想端末などの正常な事情もあり、実際の二重IP・同一端末・障害とは断定しません。DNS・通信・実機確認なし。元行と反復は保持し、グループ間の行は重複します。";
 for(const auto& v:result.outputs)if(v.size()>32768)return std::nullopt;
 return result;
}

// Compare directly observed membership pairs, not effective permission.
// Every group is scoped by exact input strings; only explicit full
// enumeration or an explicitly empty group supports absence inference.
inline constexpr std::array<View,7> kMembershipReviewLabels={
 "比較の概要","グループ別の収録状況","前回のみ（今回全件確認）","今回のみ（前回全件確認）",
 "両時点で確認","保留・未確定","反復行"};
struct MembershipReview {std::array<std::string,7> outputs;};
inline std::optional<MembershipReview> ReviewMembershipSnapshots(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 constexpr View header="範囲\tグループ\tメンバー\t収録状態";
 using Key=std::pair<std::string,std::string>;
 struct Row{size_t index=0;View scope,group,member,status;std::string reason;};
 struct Side{
  std::vector<size_t> rows;
  std::map<std::string,std::vector<size_t>> members;
  bool full=false,partial=false,empty=false,invalid=false;
 };
 std::array<std::vector<Row>,2> rows;
 std::map<Key,std::array<Side,2>> groups;
 int section=-1;bool needs_header=false;
 while(!source.empty()){
  const size_t end=source.find('\n');View line=source.substr(0,end);
  source.remove_prefix(end==View::npos?source.size():end+1);
  if(line.ends_with("\r"))line.remove_suffix(1);
  if(line.empty())continue;
  if(line=="【前回】"||line=="【今回】"){
   const int expected=line=="【前回】"?0:1;
   if(expected!=section+1||needs_header)return std::nullopt;
   section=expected;needs_header=true;continue;
  }
  if(section<0)return std::nullopt;
  if(needs_header){if(line!=header)return std::nullopt;needs_header=false;continue;}
  if(rows[section].size()>=200)return std::nullopt;
  const auto cells=RegisterTSVCells(line);
  if(cells.size()!=4)return std::nullopt;
  for(View cell:cells)if(!cell.empty()&&(!TaskCellSafe(cell)||cell.find('"')!=View::npos))return std::nullopt;
  Row row{rows[section].size()+1,cells[0],cells[1],cells[2],cells[3],{}};
  if(row.scope.empty()||row.group.empty())row.reason="範囲またはグループ空欄";
  else{
   auto& side=groups[{std::string(row.scope),std::string(row.group)}][section];
   side.rows.push_back(row.index);
   if(row.status=="空集合"&&row.member.empty())side.empty=true;
   else if((row.status=="全件"||row.status=="一部")&&!row.member.empty()){
    if(row.status=="全件")side.full=true;else side.partial=true;
    side.members[std::string(row.member)].push_back(row.index);
   }else{
    side.invalid=true;row.reason="収録状態またはメンバー欄不整合";
   }
  }
  rows[section].push_back(std::move(row));
 }
 if(section!=1||needs_header||(rows[0].empty()&&rows[1].empty()))return std::nullopt;
 auto complete=[](const Side& s){return !s.invalid&&!s.partial&&
  ((s.full&&!s.empty)||(!s.full&&s.empty));};
 auto label=[&](const Side& s)->View {
  if(s.rows.empty())return "未収録";
  if(s.invalid||(s.empty&&(s.full||s.partial))||(s.full&&s.partial))return "状態不整合・保留";
  if(s.empty)return "明示空集合";
  if(s.full)return "全件";
  if(s.partial)return "一部";
  return "不明";
 };
 auto numbers=[](const std::vector<size_t>& v){
  std::string out;for(size_t n:v){if(!out.empty())out+=',';out+=std::to_string(n);}return out;
 };
 MembershipReview result;auto& [summary,overview,prior,now,both,held,repeats]=result.outputs;
 overview="範囲\tグループ\t前回の収録状態\t今回の収録状態\t前回確認メンバー数\t今回確認メンバー数\t前回データ行\t今回データ行";
 prior=now=both="範囲\tグループ\tメンバー\t前回データ行\t今回データ行\t比較根拠";
 held="時点\t元データ行\t範囲\tグループ\tメンバー\t入力収録状態\t保留理由";
 repeats="時点\t範囲\tグループ\tメンバー\t反復元データ行\t確認件数";
 size_t prior_count=0,now_count=0,both_count=0,unresolved=0,held_rows=0,repeat_count=0,comparable=0;
 auto emit_held=[&](int k,const Row& r,View reason){
  ++held_rows;held+="\n"+std::string(k==0?"前回":"今回")+"\t"+std::to_string(r.index)+"\t"+
    std::string(r.scope)+"\t"+std::string(r.group)+"\t"+std::string(r.member)+"\t"+std::string(r.status)+"\t"+std::string(reason);
 };
 for(int k=0;k<2;++k)for(const auto& r:rows[k])if(!r.reason.empty())emit_held(k,r,r.reason);
 for(const auto& [key,pair]:groups){
  const auto& [scope,group]=key;const auto& a=pair[0];const auto& b=pair[1];
  const std::string prefix="\n"+scope+"\t"+group+"\t";
  const bool ca=complete(a),cb=complete(b);if(ca&&cb)++comparable;
  overview+=prefix+std::string(label(a))+"\t"+std::string(label(b))+"\t"+std::to_string(a.members.size())+
    "\t"+std::to_string(b.members.size())+"\t"+numbers(a.rows)+"\t"+numbers(b.rows);
  std::map<std::string,std::array<std::vector<size_t>,2>> union_members;
  for(int k=0;k<2;++k){
   const auto& side=pair[k];
   if(label(side)=="状態不整合・保留"){
    // Even valid observations remain observations; they cannot prove absence
    // on this side. Preserve every implicated original row separately.
    for(size_t i:side.rows){const auto& r=rows[k][i-1];if(r.reason.empty())emit_held(k,r,"同一グループ内の収録状態不整合");}
   }
   for(const auto& [member,ids]:side.members){
    union_members[member][k]=ids;
    if(ids.size()>1){
     ++repeat_count;
     repeats+="\n"+std::string(k==0?"前回":"今回")+"\t"+scope+"\t"+group+"\t"+member+"\t"+numbers(ids)+"\t"+std::to_string(ids.size());
    }
   }
  }
  for(const auto& [member,ids]:union_members){
   const bool pa=!ids[0].empty(),pb=!ids[1].empty();
   const std::string detail=prefix+member+"\t"+numbers(ids[0])+"\t"+numbers(ids[1])+"\t";
   if(pa&&pb){++both_count;both+=detail+"両時点の入力に収録";}
   else if(pa&&cb){++prior_count;prior+=detail+"今回の全件または明示空集合に未収録";}
   else if(pb&&ca){++now_count;now+=detail+"前回の全件または明示空集合に未収録";}
   else{
    ++unresolved;const int k=pa?0:1;const auto opposite=label(pair[1-k]);
    for(size_t i:ids[k]){
     const auto& r=rows[k][i-1];
     // Rows already held for an inconsistent group keep their original
     // reason; the opposite-side absence remains represented as unknown.
     emit_held(k,r,std::string(k==0?"今回":"前回")+"の収録状態："+std::string(opposite)+" / 片側のみ確認");
    }
   }
  }
 }
 summary="グループ所属の2時点比較（入力の直接所属のみ）\n前回 "+std::to_string(rows[0].size())+"行 / 今回 "+std::to_string(rows[1].size())+
   "行 / グループ "+std::to_string(groups.size())+"組 / 両側全件または空集合 "+std::to_string(comparable)+"組";
 summary+="\n前回のみ（今回全件確認） "+std::to_string(prior_count)+"組 / 今回のみ（前回全件確認） "+std::to_string(now_count)+
   "組 / 両時点で確認 "+std::to_string(both_count)+"組 / 片側のみ・相手不明 "+std::to_string(unresolved)+"組";
 summary+="\n保留明細 "+std::to_string(held_rows)+"行（理由別・同一元行の再掲あり） / 反復 "+std::to_string(repeat_count)+"組";
 summary+="\n※ 範囲・グループ・メンバーを完全一致で比較。同名別範囲、大小文字、先頭ゼロは別扱い。全件は入力者が全件取得したと明示した行、空集合はメンバーなしの明示。一部・未収録・不整合の相手側に存在しないとは判断しません。実際の権限変更・入れ子展開・継承・有効アクセスを確認する機能ではありません。ADやファイルサーバーへの接続・操作なし。Excelへの転記は識別子列を文字列形式にしてください。";
 for(const auto& out:result.outputs)if(out.empty()||out.size()>32768)return std::nullopt;
 return result;
}

// Reconcile explicit deployment targets and observed status records. This is
// not a device scan, installation command, or inference from missing rows.
inline constexpr std::array<View,7> kDeploymentReviewLabels={
 "配布確認の概要","範囲・更新別の集計","全対象の照合TSV","対応・再確認が必要な対象",
 "未取得・不整合の対象","予定外の実績","反復・不正元行"};
struct DeploymentReview{std::array<std::string,7> outputs;};
inline std::optional<DeploymentReview> ReviewDeploymentCoverage(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 constexpr View target_header="範囲\t端末\t更新ID";
 constexpr View observed_header="範囲\t端末\t更新ID\t状態";
 constexpr std::array<View,6> states={"成功","失敗","処理中","未適用","対象外","不明"};
 using Key=std::array<std::string,3>;
 struct Row{Key key;std::string status;size_t n;};
 struct Match{std::vector<size_t> targets,observed;};
 std::array<std::vector<Row>,2> rows;
 std::map<Key,Match> joined;
 int side=-1;bool header=false;
 while(!source.empty()){
  const size_t end=source.find('\n');View line=source.substr(0,end);
  source.remove_prefix(end==View::npos?source.size():end+1);
  if(line.ends_with("\r"))line.remove_suffix(1);
  if(line.empty())continue;
  if(line=="【対象】"||line=="【実績】"){
   int next=line=="【対象】"?0:1;
   if(next!=side+1||header)return std::nullopt;
   side=next;header=true;continue;
  }
  if(side<0)return std::nullopt;
  if(header){if(line!=(side==0?target_header:observed_header))return std::nullopt;header=false;continue;}
  if(rows[side].size()>=200)return std::nullopt;
  const auto cells=RegisterTSVCells(line);
  if(cells.size()!=static_cast<size_t>(3+side))return std::nullopt;
  for(View c:cells)if(!c.empty()&&(!TaskCellSafe(c)||c.find('"')!=View::npos))return std::nullopt;
  Row row{{std::string(cells[0]),std::string(cells[1]),std::string(cells[2])},side==1?std::string(cells[3]):"",rows[side].size()+1};
  if(std::none_of(row.key.begin(),row.key.end(),[](const auto& v){return v.empty();})){
   auto& pair=joined[row.key];(side==0?pair.targets:pair.observed).push_back(row.n);
  }
  rows[side].push_back(std::move(row));
 }
 if(side!=1||header||rows[0].empty())return std::nullopt;
 DeploymentReview result;auto& [summary,groups,all,action,held,extra,invalid]=result.outputs;
 const std::string detail_header="範囲\t端末\t更新ID\t照合状態\t対象元行\t実績元行";
 all=action=held=extra=detail_header;
 groups="範囲\t更新ID\t対象組数\t成功\t失敗\t処理中\t未適用\t対象外\t不明\t未収録\t不整合\t成功率（全対象）";
 invalid="区分\t元行\t範囲\t端末\t更新ID\t入力状態\t確認理由";
 std::map<std::pair<std::string,std::string>,std::array<size_t,8>> totals;
 std::array<size_t,8> global{};size_t outside=0,invalid_count=0,repeat_groups=0;
 auto keytext=[](const Key& k){return k[0]+"\t"+k[1]+"\t"+k[2];};
 auto list=[](const std::vector<size_t>& ids){std::string s;for(size_t i:ids){if(!s.empty())s+=',';s+=std::to_string(i);}return s;};
 auto emit_invalid=[&](int s,const Row& r,View reason){
  ++invalid_count;invalid+="\n"+std::string(s==0?"対象":"実績")+"\t"+std::to_string(r.n)+"\t"+keytext(r.key)+"\t"+r.status+"\t"+std::string(reason);
 };
 for(int s=0;s<2;++s)for(const auto& r:rows[s]){
  if(std::any_of(r.key.begin(),r.key.end(),[](const auto& v){return v.empty();}))emit_invalid(s,r,"照合キー空欄");
  else if(s==1&&std::find(states.begin(),states.end(),r.status)==states.end())emit_invalid(s,r,"状態不明または未定義");
 }
 for(const auto& [key,m]:joined){
  size_t status=6;
  if(!m.observed.empty()){
   const auto& first=rows[1][m.observed.front()-1].status;
   auto st=std::find(states.begin(),states.end(),first);
   status=st==states.end()?7:static_cast<size_t>(st-states.begin());
   for(size_t n:m.observed)if(rows[1][n-1].status!=first)status=7;
  }
  if(m.targets.size()>1){++repeat_groups;for(size_t n:m.targets)emit_invalid(0,rows[0][n-1],"対象の反復（組数は1）");}
  if(m.observed.size()>1){++repeat_groups;for(size_t n:m.observed)emit_invalid(1,rows[1][n-1],status==7?"実績反復・状態不整合":"同一状態の実績反復");}
  const View label=status<states.size()?states[status]:status==6?"未収録":"不整合・保留";
  const std::string line="\n"+keytext(key)+"\t"+std::string(label)+"\t"+list(m.targets)+"\t"+list(m.observed);
  if(m.targets.empty()){++outside;extra+=line;continue;}
  ++global[status];++totals[{key[0],key[2]}][status];all+=line;
  if(status>=1&&status<=4)action+=line;
  else if(status>=5)held+=line;
 }
 auto count=[](const auto& a){size_t n=0;for(size_t v:a)n+=v;return n;};
 auto rate=[&](const auto& a){size_t n=count(a);if(!n)return std::string("算出不可");size_t p=(1000*a[0]+n/2)/n;return std::to_string(p/10)+"."+std::to_string(p%10)+"%";};
 for(const auto& [key,a]:totals){
  groups+="\n"+key.first+"\t"+key.second+"\t"+std::to_string(count(a));
  for(size_t v:a)groups+="\t"+std::to_string(v);
  groups+="\t"+rate(a);
 }
 summary="配布対象・実績照合（貼付データのみ）\n対象入力 "+std::to_string(rows[0].size())+"行 / 実績入力 "+std::to_string(rows[1].size())+
  "行 / 有効な対象 "+std::to_string(count(global))+"組 / 成功率（全対象） "+rate(global);
 for(size_t i=0;i<global.size();++i){summary+="\n";summary+=i<states.size()?states[i]:i==6?"未収録":"不整合・保留";summary+=" "+std::to_string(global[i])+"組";}
 summary+="\n予定外の実績 "+std::to_string(outside)+"組 / 反復 "+std::to_string(repeat_groups)+"組 / 確認元行 "+std::to_string(invalid_count)+"行（理由別）";
 summary+="\n※ 範囲・端末・更新IDの完全一致。欠けた実績は失敗・未適用と断定しません。対象外も成功に含めず、成功率は全有効対象が分母です。同じキーの異なる状態は保留。反復は組数1で元行を保持。範囲の異なる同名端末・大文字小文字・先頭ゼロは別扱い。実際のWSUSや端末に接続・変更しません。Excelの識別子列は文字列形式にしてください。";
 for(const auto& v:result.outputs)if(v.empty()||v.size()>32768)return std::nullopt;
 return result;
}

// Offline storage capacity review. The suffix defines the unit; bare numbers
// and ambiguous suffixes are held. Displayed input values are not measurements.
inline constexpr std::array<View,5> kCapacityReviewLabels={
 "容量確認概要","全行容量比較TSV","前回・今回比較可能行TSV","容量超過行TSV","確認保留元行TSV"
};
struct CapacityReview{std::array<std::string,5> outputs;};
struct CapacityBytes{uint64_t bytes;bool rounded;};
inline std::optional<CapacityBytes> ParseCapacityBytes(View v){
 constexpr std::array<std::pair<View,uint64_t>,11> units={{
  {"B",1},{"KB",1000},{"MB",1000000},{"GB",1000000000},{"TB",1000000000000ULL},{"PB",1000000000000000ULL},
  {"KiB",1024},{"MiB",1048576},{"GiB",1073741824},{"TiB",1099511627776ULL},{"PiB",1125899906842624ULL}
 }};
 const auto end=v.find_first_not_of("0123456789.");
 if(end==View::npos||end==0)return std::nullopt;
 const auto number=v.substr(0,end);v.remove_prefix(end);
 if(v.starts_with(" "))v.remove_prefix(1);
 const auto unit=std::find_if(units.begin(),units.end(),[&](const auto& x){return x.first==v;});
 if(unit==units.end())return std::nullopt;
 const auto dot=number.find('.');
 const auto whole=number.substr(0,dot),frac=dot==View::npos?View{}:number.substr(dot+1);
 if(whole.empty()||whole.size()>19||(dot!=View::npos&&(frac.empty()||frac.size()>3)))return std::nullopt;
 constexpr uint64_t max=9223372036854775807ULL;
 uint64_t n=0,f=0,scale=1;
 for(char c:whole){if(c<'0'||c>'9'||n>(max-static_cast<unsigned>(c-'0'))/10)return std::nullopt;n=n*10+c-'0';}
 for(char c:frac){if(c<'0'||c>'9')return std::nullopt;f=f*10+c-'0';scale*=10;}
 const auto factor=unit->second;
 if(n>max/factor)return std::nullopt;
 const uint64_t fraction=f*factor,extra=fraction/scale+((fraction%scale)*2>=scale);
 const uint64_t base=n*factor;
 if(extra>max-base)return std::nullopt;
 return CapacityBytes{base+extra,fraction%scale!=0};
}
inline std::string CapacityText(uint64_t bytes){return std::to_string(bytes)+" B";}
inline std::string CapacityDelta(uint64_t old,uint64_t now){
 return (now>old?"増加 ":now<old?"減少 ":"変化なし ")+CapacityText(now>=old?now-old:old-now);
}
// Utilization only for used<=capacity. Compute truncated four fractional
// decimal digits without multiplying potentially huge uint64_t operands.
inline std::string CapacityPercent(uint64_t used,uint64_t cap){
 if(!cap||used>cap)return {};
 const uint64_t integer=used/cap;
 uint64_t r=used%cap,digits=0;
 for(int j=0;j<4;++j){
  uint64_t next=0,digit=0;
  for(int i=0;i<10;++i){
   if(next>=cap-r){next-=cap-r;++digit;}else next+=r;
  }
  digits=digits*10+digit;r=next;
 }
 const auto hundredths=integer*10000+digits;
 return std::to_string(hundredths/100)+"."+((hundredths%100)<10?"0":"")+std::to_string(hundredths%100)+"%";
}
inline std::optional<CapacityReview> ReviewCapacityTable(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 auto next=[&](){const auto end=source.find('\n');auto line=source.substr(0,end);source.remove_prefix(end==View::npos?source.size():end+1);if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 const auto header=next();
 if(header!="対象\t前回使用量\t今回使用量\t総容量")return std::nullopt;
 struct Row{View line;std::array<View,4> fields;std::array<std::optional<CapacityBytes>,3> values;};
 std::vector<Row> rows;std::map<View,size_t> names;
 while(!source.empty()){
  const auto line=next();if(line.empty()||rows.size()>=300)return std::nullopt;
  const auto fields=RegisterTSVCells(line);
  if(fields.size()!=4||fields[0].empty())return std::nullopt;
  for(const auto v:fields)if(!v.empty()&&(!TaskCellSafe(v)||v.find('"')!=View::npos))return std::nullopt;
  Row row{line,{fields[0],fields[1],fields[2],fields[3]},{}};
  for(size_t i=0;i<3;++i)row.values[i]=ParseCapacityBytes(fields[i+1]);
  ++names[fields[0]];rows.push_back(row);
 }
 if(rows.empty())return std::nullopt;
 CapacityReview result;auto& [summary,all,comparable,exceeded,held]=result.outputs;
 all=comparable=exceeded="元データ行\t対象\t前回原文\t今回原文\t総容量原文\t前回換算\t今回換算\t総容量換算\t使用量増減\t今回残容量\t今回使用率（切捨て）\t判定";
 held="元データ行\t対象\t前回使用量\t今回使用量\t総容量\t保留理由";
 size_t compared=0,over=0,holds=0,rounded=0,valid_capacity=0;
 for(size_t i=0;i<rows.size();++i){
  const auto& row=rows[i];const auto& [old,now,cap]=row.values;
  std::string reason;auto add=[&](View s){if(!reason.empty())reason+=" / ";reason+=s;};
  const bool unique=names[row.fields[0]]==1;
  if(!unique)add("対象名重複");
  constexpr std::array<View,3> labels={"前回","今回","総容量"};
  for(size_t j=0;j<3;++j){
   if(!row.values[j]){add(std::string(labels[j])+(row.fields[j+1].empty()?"空欄":"形式対象外"));}
   else if(row.values[j]->rounded){add(std::string(labels[j])+"のバイト端数丸め");}
  }
  const bool is_rounded=(old&&old->rounded)||(now&&now->rounded)||(cap&&cap->rounded);
  if(is_rounded)++rounded;
  if(cap&&cap->bytes==0)add("総容量ゼロ");
  const bool compare=unique&&old&&now;
  const bool usable=unique&&now&&cap&&cap->bytes>0;
  const bool overflow=usable&&now->bytes>cap->bytes;
  if(compare)++compared;if(usable)++valid_capacity;if(overflow)++over;
  std::string output=std::to_string(i+1)+"\t"+std::string(row.line);
  for(const auto& val:row.values){output+='\t';if(val)output+=CapacityText(val->bytes)+(val->rounded?"（換算丸め）":"");}
  output+='\t';if(compare)output+=CapacityDelta(old->bytes,now->bytes);
  output+='\t';if(usable)output+=overflow?"超過 "+CapacityText(now->bytes-cap->bytes):CapacityText(cap->bytes-now->bytes);
  output+='\t';if(usable&&!overflow)output+=CapacityPercent(now->bytes,cap->bytes);
  output+='\t';output+=overflow?"容量超過（入力値）":unique&&usable?"容量内（入力値）":"容量判定保留";
  if(!reason.empty())output+=" / "+reason;
  all+='\n';all+=output;
  if(compare){comparable+='\n';comparable+=output;}
  if(overflow){exceeded+='\n';exceeded+=output;}
  if(!reason.empty()||!usable||!compare){
   ++holds;held+="\n"+std::to_string(i+1)+"\t"+std::string(row.line)+"\t"+(reason.empty()?"判定に必要な値不足":reason);
  }
 }
 summary="容量・増減の確認\n入力 "+std::to_string(rows.size())+"行 / 前回・今回比較可能 "+std::to_string(compared)+
 "行 / 今回容量判定可能 "+std::to_string(valid_capacity)+"行 / 容量超過 "+std::to_string(over)+"行 / 確認保留・注記 "+std::to_string(holds)+
 "行 / バイト端数丸め "+std::to_string(rounded)+"行";
 summary+="\n※ B・KB・MB・GB・TB・PBは10進、KiB・MiB・GiB・TiB・PiBは2進。単位のない値は保留。小数3桁まで、バイト端数は四捨五入。使用率は小数2桁で切捨て。原文の表示値からの換算で、実測値の精度や将来の容量を推定しません。対象名重複は比較保留、共有領域の重複を避けるため異なる対象間の合算はしません。各表は重複して表示される場合があります。";
 for(const auto& s:result.outputs)if(s.size()>32768)return std::nullopt;
 return result;
}

// Explicitly ordered three-to-five inventory observations. Absence is
// non-observation, not deletion; duplicate keys are never resolved by choice.
inline constexpr std::array<View,7> kSnapshotHistoryLabels={
 "履歴概要","キー別履歴TSV","隣接時点の変化TSV","直近2時点の比較TSV","元行対応TSV","保留元行TSV","時点別件数TSV"
};
struct SnapshotHistory{std::array<std::string,7> outputs;};
inline std::optional<SnapshotHistory> TraceTableSnapshots(View source){
 if(source.empty()||source.size()>32768)return std::nullopt;
 auto next=[&](){const auto n=source.find('\n');auto line=source.substr(0,n);
   source.remove_prefix(n==View::npos?source.size():n+1);if(line.ends_with("\r"))line.remove_suffix(1);return line;};
 auto directive=[](View l,View jp,View ascii)->std::optional<View>{
   if(l.starts_with(jp))l.remove_prefix(jp.size());else if(l.starts_with(ascii))l.remove_prefix(ascii.size());else return std::nullopt;
   return l;};
 const auto kr=directive(next(),"キー列：","キー列:");
 const auto tr=directive(next(),"追跡列：","追跡列:");
 if(!kr||!tr)return std::nullopt;
 const auto keys=RegisterTSVCells(*kr),track=RegisterTSVCells(*tr);
 auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
 auto valid_columns=[&](const auto& cs,size_t max){
   if(cs.empty()||cs.size()>max)return false;
   for(size_t i=0;i<cs.size();++i)if(cs[i].empty()||!safe(cs[i])||std::find(cs.begin(),cs.begin()+i,cs[i])!=cs.begin()+i)return false;
   return true;
 };
 if(!valid_columns(keys,2)||!valid_columns(track,3))return std::nullopt;
 for(auto k:keys)if(std::find(track.begin(),track.end(),k)!=track.end())return std::nullopt;
 struct SourceRow{size_t index;View original;std::vector<View> cells,key;};
 struct Point{View name;std::vector<SourceRow> rows;std::map<std::vector<View>,std::vector<size_t>> ids;};
 std::vector<Point> points;std::vector<View> header;
 std::vector<size_t> key_cols,track_cols;
 std::vector<std::vector<View>> ordered_keys;std::map<std::vector<View>,bool> seen;
 size_t total=0;
 auto parse_label=[](View line)->std::optional<View>{
   if(!line.starts_with("【時点：")||!line.ends_with("】"))return std::nullopt;
   line.remove_prefix(View("【時点：").size());line.remove_suffix(View("】").size());
   if(line.empty()||line.size()>96||line.find('\t')!=View::npos||line.find("】")!=View::npos)return std::nullopt;
   return line;};
 while(!source.empty()){
   const auto l=next();
   if(l.starts_with("【時点：")){
     auto name=parse_label(l);
     if(!name||!safe(*name)||points.size()>=5||
        std::any_of(points.begin(),points.end(),[&](const Point& p){return p.name==*name;}))return std::nullopt;
     if(source.empty())return std::nullopt;
     const auto h=next();const auto c=RegisterTSVCells(h);
     if(c.size()<2||c.size()>32||!valid_columns(c,32))return std::nullopt;
     if(points.empty()){
       header=c;
       for(auto name:keys){const auto it=std::find(header.begin(),header.end(),name);if(it==header.end())return std::nullopt;key_cols.push_back(it-header.begin());}
       for(auto name:track){const auto it=std::find(header.begin(),header.end(),name);if(it==header.end())return std::nullopt;track_cols.push_back(it-header.begin());}
     }else if(header!=c)return std::nullopt;
     points.push_back({*name,{},{}});
     continue;
   }
   if(points.empty()||l.empty()||++total>500)return std::nullopt;
   auto cells=RegisterTSVCells(l);
   if(cells.size()!=header.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
   std::vector<View> id;bool blank=false;
   for(auto k:key_cols){id.push_back(cells[k]);blank|=cells[k].empty();}
   auto& point=points.back();
   const size_t index=point.rows.size()+1;
   point.rows.push_back({index,l,std::move(cells),id});
   if(!blank){point.ids[id].push_back(index-1);if(seen.emplace(id,true).second)ordered_keys.push_back(id);}
 }
 if(points.size()<3)return std::nullopt;
 SnapshotHistory result;auto& [summary,history,changes,latest,evidence,held,counts]=result.outputs;
 auto append=[](std::string& row,View v){row+='\t';row+=v;};
 auto joined=[](const std::vector<View>& vals){std::string s;for(size_t i=0;i<vals.size();++i){if(i)s+='\t';s+=vals[i];}return s;};
 std::string key_header;for(size_t i=0;i<keys.size();++i){if(i)key_header+='\t';key_header+="キー："+std::string(keys[i]);}
 history=key_header;
 for(size_t i=0;i<points.size();++i){
   const auto& p=points[i];const std::string label=std::to_string(i+1)+" "+std::string(p.name);
   append(history,label+"：収録判定");
   for(auto field:track)append(history,label+"：値："+std::string(field));
 }
 changes=key_header+"\t前時点\t次時点\t変化判定";
 for(auto f:track){append(changes,"前："+std::string(f));append(changes,"次："+std::string(f));}
 latest=changes;
 evidence=held="時点\t元データ行\t収録判定";
 for(auto col:header){append(evidence,"元表："+std::string(col));append(held,"元表："+std::string(col));}
 counts="時点\t元行数\t一意キー行\t重複保留行\tキー空欄行\t一意キー数";
 size_t blocked=0,valid=0,missing=0,duplicate=0,difference=0,appear=0,disappear=0,unknown=0;
 for(const auto& p:points){
   size_t unique=0,dup=0,blank=0;
   for(const auto& row:p.rows){
     auto it=p.ids.find(row.key);View state;
     if(it==p.ids.end()){state="キー空欄";++blank;}
     else if(it->second.size()!=1){state="重複保留";++dup;}
     else{state="一意";++unique;}
     std::string text=std::string(p.name)+"\t"+std::to_string(row.index)+"\t"+std::string(state)+"\t"+std::string(row.original);
     evidence+="\n"+text;if(state!="一意")held+="\n"+text;
   }
   blocked+=blank+dup;valid+=unique;
   counts+="\n"+std::string(p.name)+"\t"+std::to_string(p.rows.size())+"\t"+std::to_string(unique)+"\t"+std::to_string(dup)+"\t"+std::to_string(blank)+"\t"+std::to_string(unique);
 }
 struct Observation{View status;const SourceRow* row;};
 for(const auto& key:ordered_keys){
   std::vector<Observation> obs;
   std::string h=joined(key);
   for(const auto& p:points){
     const auto it=p.ids.find(key);Observation o;
     if(it==p.ids.end()){o={"未収録",nullptr};++missing;}
     else if(it->second.size()!=1){o={"重複保留",nullptr};++duplicate;}
     else{o={"一意",&p.rows[it->second.front()]};}
     obs.push_back(o);append(h,o.status);
     for(auto col:track_cols)append(h,o.row?o.row->cells[col]:View{});
   }
   history+="\n"+h;
   for(size_t i=1;i<obs.size();++i){
     const auto& before=obs[i-1];const auto& now=obs[i];View kind;
     if(before.status=="重複保留"||now.status=="重複保留"){kind="判定保留";++unknown;}
     else if(before.row&&now.row){
       bool changed=false;for(auto col:track_cols)changed|=before.row->cells[col]!=now.row->cells[col];
       kind=changed?"追跡値変化":"追跡値一致";difference+=changed;
     }else if(now.row){kind="今回収録";++appear;}
     else if(before.row){kind="今回未収録";++disappear;}
     else kind="両時点未収録";
     std::string row=joined(key);append(row,points[i-1].name);append(row,points[i].name);append(row,kind);
     for(auto col:track_cols){append(row,before.row?before.row->cells[col]:View{});append(row,now.row?now.row->cells[col]:View{});}
     changes+="\n"+row;if(i+1==obs.size())latest+="\n"+row;
   }
 }
 summary="複数時点の台帳履歴\n時点 "+std::to_string(points.size())+"件 / 元行 "+std::to_string(total)+
   "行 / 一意参照できる元行 "+std::to_string(valid)+"行 / 保留元行 "+std::to_string(blocked)+"行 / 全時点の異なる非空キー "+std::to_string(ordered_keys.size())+"件";
 summary+="\n時点×キーの未収録 "+std::to_string(missing)+"件 / 重複保留 "+std::to_string(duplicate)+"件";
 summary+="\n隣接比較：追跡値変化 "+std::to_string(difference)+"件 / 今回収録 "+std::to_string(appear)+"件 / 今回未収録 "+std::to_string(disappear)+"件 / 判定保留 "+std::to_string(unknown)+"件";
 summary+="\n※ 時点の順序は入力順です。未収録は削除／新規導入を意味しません。一意行の空欄は実際の空欄、未収録・重複の値欄は未確定。元行番号は各時点の見出しの次を1行目とします。キー・追跡列は元の文字列で完全比較し、先頭ゼロ・全角半角・重複を保持します。追跡列以外の変更は判定しません。";
 for(const auto& v:result.outputs)if(v.size()>32768)return std::nullopt;
 return result;
}

inline std::optional<TableNumericRollup> RollupTableNumbers(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto pos=source.find('\n');View line=source.substr(0,pos);
    source.remove_prefix(pos==View::npos?source.size():pos+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto directive=[&](View jp,View ascii)->std::optional<View>{
    View line=next();if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());
    else return std::nullopt;
    return line.empty()?std::nullopt:std::optional<View>(line);};
  const auto keys=directive("分類列：","分類列:");
  const auto value=directive("数値列：","数値列:");
  if(!keys||!value||source.empty())return std::nullopt;
  const auto key_names=RegisterTSVCells(*keys);
  if(key_names.empty()||key_names.size()>2)return std::nullopt;
  const auto header=next();const auto heads=RegisterTSVCells(header);
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i)
    if(heads[i].empty()||heads[i]=="元データ行"||heads[i]=="集計状態"||!safe(heads[i])||
       std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  std::vector<size_t> cols;
  for(auto key:key_names){const auto it=std::find(heads.begin(),heads.end(),key);
    if(key.empty()||key==*value||it==heads.end())return std::nullopt;
    const size_t n=it-heads.begin();if(std::find(cols.begin(),cols.end(),n)!=cols.end())return std::nullopt;cols.push_back(n);}
  const auto vi=std::find(heads.begin(),heads.end(),*value);
  if(vi==heads.end())return std::nullopt;
  const size_t value_col=vi-heads.begin();
  struct Group{std::vector<View> key;uint64_t sum=0,min=0,max=0;size_t count=0;std::string rows;};
  std::vector<Group> groups;TableNumericRollup result;
  auto& [summary,table,used,held]=result.outputs;
  used="元データ行\t"+std::string(header);held="元データ行\t集計状態\t"+std::string(header);
  size_t n=0,valid=0,key_blank=0,value_blank=0,invalid=0;uint64_t total=0;
  while(!source.empty()){
    const auto line=next();if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;std::vector<View> key;bool blank=false;
    for(auto i:cols){key.push_back(cells[i]);blank=blank||cells[i].empty();}
    const auto parsed=DecimalMilli(cells[value_col]);
    View reason;
    if(blank){++key_blank;reason="分類列空欄";}
    else if(cells[value_col].empty()){++value_blank;reason="数値列空欄";}
    else if(!parsed){++invalid;reason="数値形式対象外";}
    if(!reason.empty()){held+='\n';held+=std::to_string(n);held+='\t';held+=reason;held+='\t';held+=line;continue;}
    auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& g){return g.key==key;});
    if(it==groups.end()){groups.push_back({key});it=groups.end()-1;it->min=it->max=*parsed;}
    it->sum+=*parsed;it->min=std::min(it->min,*parsed);it->max=std::max(it->max,*parsed);
    if(it->count++)it->rows+=',';it->rows+=std::to_string(n);
    ++valid;total+=*parsed;used+='\n';used+=std::to_string(n);used+='\t';used+=line;
  }
  if(!n)return std::nullopt;
  for(size_t i=0;i<key_names.size();++i){if(i)table+='\t';table+="分類："+std::string(key_names[i]);}
  table+="\t集計件数\t合計\t最小\t最大\t元データ行";
  for(const auto& g:groups){table+='\n';for(size_t i=0;i<g.key.size();++i){if(i)table+='\t';table+=g.key[i];}
    table+="\t"+std::to_string(g.count)+"\t"+FormatMilli(g.sum)+"\t"+FormatMilli(g.min)+"\t"+FormatMilli(g.max)+"\t"+g.rows;}
  summary="分類別数値集計："+std::string(*value)+"\n入力 "+std::to_string(n)+"行 / 集計 "+std::to_string(valid)+"行 / 合計 "+(valid?FormatMilli(total):"（対象なし）")+
    "\n分類列空欄 "+std::to_string(key_blank)+"行 / 数値列空欄 "+std::to_string(value_blank)+"行 / 数値形式対象外 "+std::to_string(invalid)+"行\n※ 数値は半角数字・小数3桁以内・整数12桁以内。単位変換や丸めをせず、同じ単位の列だけ集計します。分類の完全一致と元データ行番号を保持。複数の対象外条件は分類列空欄を優先します。";
  for(const auto& o:result.outputs)if(o.size()>32768)return std::nullopt;
  return result;
}
// Compare explicitly paired measurements within each original TSV row.
// Only rows with both numeric cells and all classification keys participate.
inline constexpr std::array<View,6> kTableNumericChangeLabels={
  "差分集計概要","分類別の前回・今回・増減","全有効行の差分","増加行","減少行","集計対象外の元行"
};
struct TableNumericChange{std::array<std::string,6> outputs;};
inline std::string SignedMilli(uint64_t before,uint64_t after){
  return after>=before?FormatMilli(after-before):"-"+FormatMilli(before-after);
}
inline std::optional<TableNumericChange> CompareTableNumbers(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto pos=source.find('\n');View line=source.substr(0,pos);
    source.remove_prefix(pos==View::npos?source.size():pos+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto directive=[&](View jp,View ascii)->std::optional<View>{
    View line=next();if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());
    else return std::nullopt;return line.empty()?std::nullopt:std::optional<View>(line);};
  const auto keys=directive("分類列：","分類列:");
  const auto old=directive("前回列：","前回列:");
  const auto now=directive("今回列：","今回列:");
  if(!keys||!old||!now||*old==*now||source.empty())return std::nullopt;
  const auto key_names=RegisterTSVCells(*keys);
  if(key_names.empty()||key_names.size()>2)return std::nullopt;
  const auto header=next();const auto heads=RegisterTSVCells(header);
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  if(heads.size()<3||heads.size()>32)return std::nullopt;
  for(size_t i=0;i<heads.size();++i)
    if(heads[i].empty()||heads[i]=="元データ行"||heads[i]=="集計状態"||heads[i]=="増減"||!safe(heads[i])||
       std::find(heads.begin(),heads.begin()+i,heads[i])!=heads.begin()+i)return std::nullopt;
  std::vector<size_t> cols;
  for(auto key:key_names){const auto it=std::find(heads.begin(),heads.end(),key);
    if(key.empty()||key==*old||key==*now||it==heads.end())return std::nullopt;
    const size_t n=it-heads.begin();if(std::find(cols.begin(),cols.end(),n)!=cols.end())return std::nullopt;cols.push_back(n);}
  const auto oi=std::find(heads.begin(),heads.end(),*old),ni=std::find(heads.begin(),heads.end(),*now);
  if(oi==heads.end()||ni==heads.end())return std::nullopt;
  const size_t old_col=oi-heads.begin(),new_col=ni-heads.begin();
  struct Group{std::vector<View> key;uint64_t before=0,after=0;size_t count=0,up=0,down=0,same=0;std::string rows;};
  std::vector<Group> groups;TableNumericChange result;
  auto& [summary,table,used,up_rows,down_rows,held]=result.outputs;
  used="元データ行\t増減\t集計状態\t"+std::string(header);up_rows=down_rows=used;
  held="元データ行\t集計状態\t"+std::string(header);
  size_t n=0,valid=0,up=0,down=0,same=0,key_blank=0,old_blank=0,new_blank=0,both_blank=0,invalid=0;
  uint64_t before_total=0,after_total=0;
  while(!source.empty()){
    const auto line=next();if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    ++n;std::vector<View> key;bool blank=false;
    for(auto i:cols){key.push_back(cells[i]);blank=blank||cells[i].empty();}
    const auto before=DecimalMilli(cells[old_col]),after=DecimalMilli(cells[new_col]);
    View reason;
    if(blank){++key_blank;reason="分類列空欄";}
    else if(cells[old_col].empty()&&cells[new_col].empty()){++both_blank;reason="両方空欄";}
    else if(cells[old_col].empty()){++old_blank;reason="前回空欄";}
    else if(cells[new_col].empty()){++new_blank;reason="今回空欄";}
    else if(!before||!after){++invalid;reason="数値形式対象外";}
    if(!reason.empty()){held+='\n';held+=std::to_string(n);held+='\t';held+=reason;held+='\t';held+=line;continue;}
    auto it=std::find_if(groups.begin(),groups.end(),[&](const Group& g){return g.key==key;});
    if(it==groups.end()){groups.push_back({key});it=groups.end()-1;}
    it->before+=*before;it->after+=*after;before_total+=*before;after_total+=*after;
    if(it->count++)it->rows+=',';it->rows+=std::to_string(n);++valid;
    View status;std::string* subset=nullptr;
    if(*after>*before){++up;++it->up;status="増加";subset=&up_rows;}
    else if(*after<*before){++down;++it->down;status="減少";subset=&down_rows;}
    else{++same;++it->same;status="同じ";}
    std::string row="\n"+std::to_string(n)+"\t"+SignedMilli(*before,*after)+"\t"+std::string(status)+"\t"+std::string(line);
    used+=row;if(subset)*subset+=row;
  }
  if(!n)return std::nullopt;
  for(size_t i=0;i<key_names.size();++i){if(i)table+='\t';table+="分類："+std::string(key_names[i]);}
  table+="\t比較件数\t前回合計\t今回合計\t増減\t増加件数\t減少件数\t同じ件数\t元データ行";
  for(const auto& g:groups){table+='\n';for(size_t i=0;i<g.key.size();++i){if(i)table+='\t';table+=g.key[i];}
    table+="\t"+std::to_string(g.count)+"\t"+FormatMilli(g.before)+"\t"+FormatMilli(g.after)+"\t"+SignedMilli(g.before,g.after)+"\t"+
      std::to_string(g.up)+"\t"+std::to_string(g.down)+"\t"+std::to_string(g.same)+"\t"+g.rows;}
  summary="数値差分集計："+std::string(*old)+" → "+std::string(*now)+"\n入力 "+std::to_string(n)+"行 / 両方有効 "+std::to_string(valid)+"行";
  if(valid)summary+="\n前回合計 "+FormatMilli(before_total)+" / 今回合計 "+FormatMilli(after_total)+" / 増減 "+SignedMilli(before_total,after_total);
  else summary+="\n比較対象なし";
  summary+="\n増加 "+std::to_string(up)+"行 / 減少 "+std::to_string(down)+"行 / 同じ "+std::to_string(same)+"行\n分類列空欄 "+std::to_string(key_blank)+"行 / 前回空欄 "+std::to_string(old_blank)+"行 / 今回空欄 "+std::to_string(new_blank)+"行 / 両方空欄 "+std::to_string(both_blank)+"行 / 数値形式対象外 "+std::to_string(invalid)+"行\n※ 同じ行に入力された同じ単位の前回・今回のみ集計。空欄・形式対象外をゼロとみなさず、重複行の削除や単位変換・丸めはしません。増減は今回－前回、分類は完全一致です。";
  for(const auto& o:result.outputs)if(o.size()>32768)return std::nullopt;
  return result;
}
// Count explicitly selected two-dimensional categories; every original row,
// including duplicates and blanks, contributes exactly once.
inline constexpr std::array<View,4> kTableCrossCountLabels={
  "集計概要","クロス集計表","組み合わせ別の元行番号","集計項目空欄の元行"
};
struct TableCrossCount {std::array<std::string,4> outputs;};
inline std::optional<TableCrossCount> CrossCountTable(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  auto next=[&](){const auto pos=source.find('\n');View line=source.substr(0,pos);
    source.remove_prefix(pos==View::npos?source.size():pos+1);
    if(line.ends_with("\r"))line.remove_suffix(1);return line;};
  auto directive=[&](View jp,View ascii)->std::optional<View>{
    View line=next();if(line.starts_with(jp))line.remove_prefix(jp.size());
    else if(line.starts_with(ascii))line.remove_prefix(ascii.size());
    else return std::nullopt;
    return line.empty()?std::nullopt:std::optional<View>(line);
  };
  const auto row_key=directive("行集計列：","行集計列:");
  const auto col_key=directive("列集計列：","列集計列:");
  if(!row_key||!col_key||*row_key==*col_key||source.empty())return std::nullopt;
  const View header=next();const auto heads=RegisterTSVCells(header);
  if(heads.size()<2||heads.size()>32)return std::nullopt;
  const auto safe=[](View cell){return cell.empty()||(TaskCellSafe(cell)&&cell.find('"')==View::npos);};
  size_t rcol=heads.size(),ccol=heads.size();
  for(size_t i=0;i<heads.size();++i){
    const auto h=heads[i];
    if(h.empty()||h=="元データ行"||!safe(h)||
      std::find(heads.begin(),heads.begin()+i,h)!=heads.begin()+i)return std::nullopt;
    if(h==*row_key)rcol=i;if(h==*col_key)ccol=i;
  }
  if(rcol==heads.size()||ccol==heads.size())return std::nullopt;
  std::vector<View> row_values,col_values;
  auto index=[](std::vector<View>& values,View value){
    auto it=std::find(values.begin(),values.end(),value);
    if(it==values.end()){values.push_back(value);return values.size()-1;}
    return static_cast<size_t>(it-values.begin());
  };
  std::map<std::pair<size_t,size_t>,std::vector<size_t>> pairs;
  std::vector<size_t> row_total,col_total;
  TableCrossCount out;
  auto& [summary,matrix,detail,blanks]=out.outputs;
  blanks="元データ行\t"+std::string(header);
  size_t n=0,blank_row=0,blank_col=0,both=0;
  while(!source.empty()){
    const View line=next();
    if(line.empty()||n>=500)return std::nullopt;
    const auto cells=RegisterTSVCells(line);
    if(cells.size()!=heads.size()||!std::all_of(cells.begin(),cells.end(),safe))return std::nullopt;
    const size_t r=index(row_values,cells[rcol]),c=index(col_values,cells[ccol]);
    // Bound matrix size independently of source length.
    if(row_values.size()*col_values.size()>10000)return std::nullopt;
    row_total.resize(row_values.size());col_total.resize(col_values.size());
    ++row_total[r];++col_total[c];pairs[{r,c}].push_back(++n);
    if(cells[rcol].empty())++blank_row;
    if(cells[ccol].empty())++blank_col;
    if(cells[rcol].empty()&&cells[ccol].empty())++both;
    if(cells[rcol].empty()||cells[ccol].empty()){
      blanks+='\n';blanks+=std::to_string(n);blanks+='\t';blanks+=line;
    }
  }
  if(n==0)return std::nullopt;
  matrix="行値\t行値の状態";
  for(const auto v:col_values){matrix+='\t';if(v.empty())matrix+="列空欄";else{matrix+="列値：";matrix+=v;}}
  matrix+="\t合計";
  detail="行値\t行値の状態\t列値\t列値の状態\t件数\t元データ行";
  for(size_t r=0;r<row_values.size();++r){
    matrix+='\n';matrix+=row_values[r];matrix+='\t';matrix+=row_values[r].empty()?"空欄":"記入";
    for(size_t c=0;c<col_values.size();++c){
      const auto it=pairs.find({r,c});
      matrix+='\t';matrix+=std::to_string(it==pairs.end()?0:it->second.size());
      if(it==pairs.end())continue;
      detail+='\n';detail+=row_values[r];detail+='\t';detail+=row_values[r].empty()?"空欄":"記入";
      detail+='\t';detail+=col_values[c];detail+='\t';detail+=col_values[c].empty()?"空欄":"記入";
      detail+='\t';detail+=std::to_string(it->second.size());detail+='\t';
      bool first=true;for(const size_t i:it->second){if(!first)detail+=',';first=false;detail+=std::to_string(i);}
    }
    matrix+='\t';matrix+=std::to_string(row_total[r]);
    if(matrix.size()>32768||detail.size()>32768)return std::nullopt;
  }
  matrix+="\n\t合計";for(const auto n:col_total){matrix+='\t';matrix+=std::to_string(n);}
  matrix+='\t';matrix+=std::to_string(n);
  summary="2列のクロス集計：行 "+std::string(*row_key)+" / 列 "+std::string(*col_key)+
    "\n入力 "+std::to_string(n)+"行 / 実在の組み合わせ "+std::to_string(pairs.size())+
    "種類\n行 "+std::to_string(row_values.size())+"区分 / 列 "+std::to_string(col_values.size())+
    "区分（空欄を含む）\n行集計列空欄 "+std::to_string(blank_row)+"行 / 列集計列空欄 "+
    std::to_string(blank_col)+"行 / 両方空欄 "+std::to_string(both)+
    "行\n※ 全データ行を1回ずつ集計。元の文字列で完全一致し、先頭ゼロ・全角半角・大文字小文字・空白を区別。元データ行は見出しの次を1行目とします。0件は集計対象表内に該当行がない意味です。";
  for(const auto& v:out.outputs)if(v.size()>32768)return std::nullopt;
  return out;
}
// Turn expressly labeled meeting decisions/actions into copy-only outputs.
// No dates, people, statuses or facts are inferred from prose. Keep the
// physical source line and hold ambiguous nested details instead of guessing.
inline constexpr std::array<View,5> kMeetingFollowupLabels={
  "抽出概要","決定事項TSV","対応事項TSV","課題メモへの転記","確認保留（原文行付き）"
};
struct MeetingFollowup {
  std::array<std::string,5> outputs;
  std::vector<std::string> cells;
};
inline std::optional<MeetingFollowup> ExtractMeetingFollowup(View source){
  if(source.empty()||source.size()>32768)return std::nullopt;
  struct Item {
    std::array<std::string,6> values;
    std::array<bool,6> seen{};
    size_t line=0;
    std::vector<std::pair<size_t,std::string>> raw;
    std::string reason;
  };
  std::vector<Item> actions;
  std::vector<std::pair<size_t,std::string>> decisions;
  std::vector<std::tuple<size_t,std::string,std::string>> held;
  int section=-1;
  bool heading_block=false;
  std::optional<size_t> active;
  size_t physical=0,ignored=0;
  const auto safe=[](View v){return !v.empty()&&TaskCellSafe(v)&&v.find('"')==View::npos;};
  const auto blank=[](View v){
    while(!v.empty()&&(v.starts_with(" ")||v.starts_with("\t")||v.starts_with("　")))
      v.remove_prefix(v.starts_with("　")?View("　").size():1);
    return v.empty();
  };
  const auto trim_leading=[](View v){
    while(v.starts_with(" ")||v.starts_with("\t")||v.starts_with("　"))
      v.remove_prefix(v.starts_with("　")?View("　").size():1);
    return v;
  };
  const auto label_value=[](View line,View label)->std::optional<View>{
    if(!line.starts_with(label))return std::nullopt;
    View rest=line.substr(label.size());
    if(rest.starts_with("："))rest.remove_prefix(View("：").size());
    else if(rest.starts_with(":"))rest.remove_prefix(1);
    else return std::nullopt;
    if(rest.starts_with(" "))rest.remove_prefix(1);
    return rest;
  };
  auto hold=[&](size_t line,View reason,View raw){
    held.emplace_back(line,std::string(reason),std::string(raw));
  };
  auto new_action=[&](View value,size_t line,View raw)->bool{
    active.reset();
    if(blank(value))return true;
    if(actions.size()>=100)return false;
    Item item;item.line=line;item.values[0]=std::string(value);item.seen[0]=true;
    item.raw.emplace_back(line,std::string(raw));
    if(!safe(value))item.reason="対応事項の形式を確認";
    actions.push_back(std::move(item));active=actions.size()-1;
    return true;
  };
  auto new_decision=[&](View value,size_t line,View raw)->bool{
    if(blank(value))return true;
    if(decisions.size()>=100)return false;
    if(!safe(value)){hold(line,"決定事項の形式を確認",raw);return true;}
    decisions.emplace_back(line,std::string(value));return true;
  };
  while(!source.empty()){
    if(++physical>1000)return std::nullopt;
    const auto e=source.find('\n');
    View raw=source.substr(0,e);
    source.remove_prefix(e==View::npos?source.size():e+1);
    if(raw.ends_with("\r"))raw.remove_suffix(1);
    if(blank(raw)){active.reset();continue;}
    View line=trim_leading(raw);
    const bool indented=line.size()!=raw.size();
    // Only subordinate action labels, including explicit empty fields.
    // A top-level 補足/備考 belongs to the meeting, not the prior action.
    int field=-1;std::optional<View> detail;
    for(size_t k=1;k<kTaskLabels.size();++k){
      if(k==5&&!indented)continue;
      if(auto v=label_value(line,kTaskLabels[k])){field=static_cast<int>(k);detail=v;break;}
    }
    if(field>=0){
      if(section!=5||!active){
        // A blank input scaffold is not an orphaned factual assignment.
        if(!blank(*detail))hold(physical,"対応事項との紐付けが不明",raw);
        continue;
      }
      auto& item=actions[*active];
      item.raw.emplace_back(physical,std::string(raw));
      if(item.seen[field])item.reason="同一対応事項に項目重複";
      else if(!blank(*detail)&&!safe(*detail))item.reason="対応項目の形式を確認";
      else {item.seen[field]=true;if(!blank(*detail))item.values[field]=std::string(*detail);}
      continue;
    }
    // Exact top-level labels, including the existing formatted minutes
    // heading (■ 決定事項 / ■ 対応事項) and bracketed labels.
    int next=-1;View payload;bool labeled=false;
    if(!indented){
      View marker=raw;
      const bool square=marker.starts_with("【");
      const bool heading=marker.starts_with("■");
      if(heading){marker.remove_prefix(View("■").size());marker=trim_leading(marker);}
      for(size_t i=0;i<kMinutes.size();++i)for(View name:kMinutes[i].labels){
        if(name.empty())continue;
        if(square){
          const std::string start="【"+std::string(name)+"】";
          if(!marker.starts_with(start))continue;
          payload=marker.substr(start.size());
          if(payload.starts_with("："))payload.remove_prefix(View("：").size());
          else if(payload.starts_with(":"))payload.remove_prefix(1);
          if(payload.starts_with(" "))payload.remove_prefix(1);
          next=static_cast<int>(i);labeled=true;
        }else if(heading&&marker==name){next=static_cast<int>(i);payload={};labeled=true;}
        else if(auto v=label_value(marker,name)){next=static_cast<int>(i);payload=*v;labeled=true;}
      }
      if(!labeled&&(square||heading)){section=-1;heading_block=false;active.reset();++ignored;continue;}
    }
    if(labeled){
      section=next;heading_block=blank(payload);active.reset();
      if(section==4){if(!new_decision(payload,physical,raw))return std::nullopt;}
      else if(section==5){if(!new_action(payload,physical,raw))return std::nullopt;}
      else ++ignored;
      continue;
    }
    // A bullet is an explicit entry in a decision/action section; a
    // plain unindented line is accepted only inside an explicit heading
    // block. An unclassified indented continuation is held, not attached
    // as a guessed action or silently discarded.
    const bool bullet=line.starts_with("・");
    if(bullet){line.remove_prefix(View("・").size());if(line.starts_with(" "))line.remove_prefix(1);}
    if(section==4||section==5){
      if(bullet||(heading_block&&!indented)){
        // A new unfamiliar label is not a task inferred from that label.
        // An explicitly bullet-marked item may contain a colon as prose.
        const size_t c=std::min(line.find(':'),line.find("："));
        if(!bullet&&c!=View::npos&&c<=36){
          hold(physical,"未対応の項目名・区切りを確認",raw);active.reset();continue;
        }
        if(section==4){if(!new_decision(line,physical,raw))return std::nullopt;}
        else if(!new_action(line,physical,raw))return std::nullopt;
      }else if(section==5&&active&&indented){
        auto& item=actions[*active];item.raw.emplace_back(physical,std::string(raw));
        if(item.reason.empty())item.reason="対応事項の続き・項目名を確認";
      }else {hold(physical,"決定・対応の区切りを確認",raw);active.reset();}
    }else ++ignored;
  }
  if(decisions.empty()&&actions.empty()&&held.empty())return std::nullopt;
  MeetingFollowup out;
  auto& [summary,decision_table,action_table,task_memo,hold_text]=out.outputs;
  decision_table="元の行番号\t決定事項";
  action_table="元の行番号\t課題\t担当\t期限\t状態\t対応\t補足";
  size_t exported=0,bad=0,missing_owner=0,missing_due=0,missing_state=0;
  for(const auto& [line,value]:decisions){
    decision_table+='\n';decision_table+=std::to_string(line);decision_table+='\t';decision_table+=value;
    out.cells.push_back(value);
  }
  for(const auto& item:actions){
    if(!item.reason.empty()){
      ++bad;for(const auto& [line,value]:item.raw)hold(line,item.reason,value);
      continue;
    }
    ++exported;
    missing_owner+=item.values[1].empty();missing_due+=item.values[2].empty();missing_state+=item.values[3].empty();
    action_table+='\n';action_table+=std::to_string(item.line);
    for(const auto& value:item.values){action_table+='\t';action_table+=value;if(!value.empty())out.cells.push_back(value);}
    if(!task_memo.empty())task_memo+="\n\n";
    for(size_t j=0;j<item.values.size();++j){
      if(item.values[j].empty())continue;
      if(j)task_memo+='\n';
      task_memo+=kTaskLabels[j];task_memo+="：";
      // BuildTaskRegister consumes one formatting space after the label.
      // Preserve a genuine leading ASCII space in the extracted value.
      if(item.values[j].starts_with(" "))task_memo+=' ';
      task_memo+=item.values[j];
    }
  }
  if(task_memo.empty())task_memo="転記できる対応事項はありません。";
  std::stable_sort(held.begin(),held.end(),[](const auto& a,const auto& b){return std::get<0>(a)<std::get<0>(b);});
  hold_text="確認保留の原文行："+std::to_string(held.size())+"行";
  for(const auto& [line,reason,raw]:held){
    hold_text+="\n\n行 "+std::to_string(line)+"：";hold_text+=reason;
    // Plain-text report, not an Excel formula cell. Keep real line
    // number and visible original content; display indentation tabs.
    hold_text+="\n原文：";
    for(const char ch:raw){if(ch=='\t')hold_text+="［TAB］";else hold_text+=ch;}
  }
  summary="議事録から明記された事項を抽出\n決定事項 "+std::to_string(decisions.size())+
    "件 / 転記できる対応事項 "+std::to_string(exported)+
    "件 / 保留対応事項 "+std::to_string(bad)+"件\n転記対象の空欄：担当 "+
    std::to_string(missing_owner)+"件 / 期限 "+std::to_string(missing_due)+
    "件 / 状態 "+std::to_string(missing_state)+"件\n確認保留の原文 "+
    std::to_string(held.size())+"行 / 他の記載 "+std::to_string(ignored)+
    "行\n※ 決定・対応の明記された欄のみ転記。担当・期限・状態を推定しません。確認保留は原文行で確認してください（タブは［TAB］表示）。元の行番号は空行を含む入力内の行番号です。";
  for(const auto& value:out.outputs)if(value.size()>32768)return std::nullopt;
  return out;
}

// A change preparation record, not a script or an authorization engine.
// The user supplies every environment, time, procedure, success criterion
// and rollback step. Output is a draft, never an actual operation/status.
inline constexpr std::array<View,8> kChangeHeader={
  "作業名","予定日時","対象範囲","担当","影響","実施条件","中止条件","連絡方法"
};
inline constexpr std::array<View,10> kChangeFields={
  "変更項目","対象","変更前","変更後","実施手順","確認方法","期待結果","切戻し手順","切戻し確認","備考"
};
inline constexpr std::array<View,6> kChangeWorkPlanLabels={
  "作業計画案","当日の作業チェック","検証メモ","Excel用検証TSV","切戻し準備チェック","未記入・確認事項"
};
struct ChangeWorkPlan {
  std::array<std::string,6> outputs;
  std::vector<std::string> cells;
  size_t row_count=0;
};
inline std::optional<ChangeWorkPlan> BuildChangeWorkPlan(View input){
  if(input.empty()||input.size()>32768)return std::nullopt;
  struct Row {
    std::array<std::string,10> value;
    std::array<bool,10> seen{};
    size_t line=0;
  };
  std::array<std::string,8> common;
  std::array<bool,8> seen{};
  std::vector<Row> rows;
  size_t physical=0;
  ChangeWorkPlan out;
  const auto read_field=[](View line,View name)->std::optional<View>{
    if(!line.starts_with(name))return std::nullopt;
    View v=line.substr(name.size());
    if(v.starts_with("："))v.remove_prefix(View("：").size());
    else if(v.starts_with(":"))v.remove_prefix(1);
    else return std::nullopt;
    if(v.starts_with(" "))v.remove_prefix(1);
    return v;
  };
  while(!input.empty()){
    if(++physical>1000)return std::nullopt;
    const auto pos=input.find('\n');View line=input.substr(0,pos);
    input.remove_prefix(pos==View::npos?input.size():pos+1);
    if(line.ends_with("\r"))line.remove_suffix(1);
    if(line.empty())continue;
    bool matched=false;
    auto save=[&](View value,std::string& dest,bool& used)->bool{
      if(used||(!value.empty()&&(!TaskCellSafe(value)||value.find('"')!=View::npos)))return false;
      used=true;dest=value;if(!value.empty())out.cells.emplace_back(value);return true;
    };
    // Common fields may not be inserted between unrelated change records.
    for(size_t i=0;i<common.size();++i)if(auto v=read_field(line,kChangeHeader[i])){
      if(!rows.empty()||!save(*v,common[i],seen[i]))return std::nullopt;
      matched=true;break;
    }
    if(matched)continue;
    for(size_t i=0;i<kChangeFields.size();++i)if(auto v=read_field(line,kChangeFields[i])){
      if(i==0){
        if(common[0].empty()||v->empty()||rows.size()>=100)return std::nullopt;
        rows.emplace_back();rows.back().line=physical;
      }
      if(rows.empty()||!save(*v,rows.back().value[i],rows.back().seen[i]))return std::nullopt;
      matched=true;break;
    }
    if(!matched)return std::nullopt;
  }
  if(common[0].empty()||rows.empty())return std::nullopt;
  out.row_count=rows.size();
  auto& [plan,steps,verification,verification_tsv,rollback,gaps]=out.outputs;
  plan="作業計画（案）\n※ 入力内容を整理した案です。実施・承認・完了を示すものではありません。";
  steps="作業チェックリスト（案）\n作業名："+common[0]+"\n入力順。実施条件・影響・中止条件・切戻し準備を実行前に確認してください。";
  rollback="切戻し準備チェック（案）\n作業名："+common[0]+"\n※ 入力された手順のみ。実行可否・実行順・所要時間は判断していません。";
  gaps="未記入・確認事項\n作業名："+common[0];
  size_t missing_header=0,missing_fields=0;
  auto label=[&](std::string& dst,View field,View value,bool checkbox=false){
    dst+='\n';if(checkbox)dst+="□ ";dst+=field;dst+="：";dst+=value.empty()?"未記入":value;
  };
  auto memo=[&](View field,View value){
    // The existing verification register accepts omitted fields, not a
    // fabricated judgement. Keep any genuine first ASCII space.
    if(value.empty())return;
    verification+=field;verification+="：";
    if(value.starts_with(" "))verification+=' ';
    verification+=value;verification+='\n';
  };
  for(size_t i=0;i<common.size();++i){
    label(plan,kChangeHeader[i],common[i]);
    if(i>=1)label(steps,kChangeHeader[i],common[i],true);
    if(i>=1&&common[i].empty()){
      ++missing_header;gaps+="\n共通欄：";gaps+=kChangeHeader[i];gaps+=" 未記入";
    }
  }
  label(rollback,"中止条件",common[6],true);
  for(size_t i=0;i<rows.size();++i){
    const auto& row=rows[i];const auto& v=row.value;
    const std::string reference=std::to_string(i+1)+" "+v[0]+"（元行 "+std::to_string(row.line)+"）";
    for(auto* dest:{&plan,&steps,&rollback}){*dest+="\n\n■ ";*dest+=reference;}
    for(size_t j=1;j<v.size();++j)label(plan,kChangeFields[j],v[j]);
    for(size_t j:{1u,2u,3u,4u,5u,6u})label(steps,kChangeFields[j],v[j],true);
    for(size_t j:{1u,2u,3u,7u,8u})label(rollback,kChangeFields[j],v[j],true);
    // No guessed reverse operation from the before/after values.
    if(v[7].empty()||v[8].empty())rollback+="\n切戻しの実施手順・確認方法を事前に確認してください。";
    if(!verification.empty())verification+='\n';
    memo("検証項目",v[0]);memo("対象",v[1]);memo("検証条件",v[5]);memo("期待結果",v[6]);
    memo("備考","変更元行 "+std::to_string(row.line));
    bool heading=false;
    for(size_t j=1;j<9;++j)if(v[j].empty()){
      if(!heading){gaps+="\n\n■ "+reference;heading=true;}
      ++missing_fields;gaps+="\n・";gaps+=kChangeFields[j];gaps+=" 未記入";
    }
  }
  if(!verification.empty()&&verification.back()=='\n')verification.pop_back();
  const auto register_data=BuildVerificationRegister(verification);
  if(!register_data||register_data->rows.size()!=rows.size())return std::nullopt;
  verification_tsv=register_data->tsv;
  // Empty actual results, verdicts and evidence are not assertions that
  // the work has run or succeeded. The existing register also preserves them.
  const std::string tally="\n共通欄の未記入 "+std::to_string(missing_header)+
      "件 / 変更項目の未記入 "+std::to_string(missing_fields)+"件";
  gaps+=tally;
  if(missing_header==0&&missing_fields==0)gaps+="\n対象欄に未記入はありません。実施可否は別途確認してください。";
  plan+="\n\n変更項目 "+std::to_string(rows.size())+"件"+tally;
  for(const auto& v:out.outputs)if(v.empty()||v.size()>32768)return std::nullopt;
  return out;
}

inline bool CanAppendMemoRecord(View text,View task) {
  if(task=="change-work-plan")if(const auto report=BuildChangeWorkPlan(text);report)return report->row_count<100;
  if(task=="task-register")if(const auto report=BuildTaskRegister(text);report)return report->rows.size()<100;
  if(task=="verification-register")if(const auto report=BuildVerificationRegister(text);report)return report->rows.size()<100;
  return false;
}

}  // namespace mozc::gui::assist::structured_notes
#endif
