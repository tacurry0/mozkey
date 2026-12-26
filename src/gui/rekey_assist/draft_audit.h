// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_DRAFT_AUDIT_H_
#define MOZC_GUI_REKEY_ASSIST_DRAFT_AUDIT_H_
#include "gui/rekey_assist/draft_diff.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace mozc::gui::assist::draft_audit {
using View=std::string_view;
struct Position {size_t line=1,column=1;};
struct Finding {Position at;std::string kind;std::string detail;};
struct Audit {std::vector<Finding> findings;size_t total=0;};
// No edit or inference: produce only a location and the nature of each
// possible issue. The source is never copied into the audit report.
inline std::optional<Audit> Inspect(View text) {
  if(text.empty()||text.size()>32768)return std::nullopt;
  const auto glyphs=DraftGlyphs(text);
  if(!glyphs)return std::nullopt;
  constexpr std::array<std::pair<View,View>,10> brackets={{{"(",")"},{"（","）"},
      {"[","]"},{"［","］"},{"{","}"},{"｛","｝"},{"「","」"},{"『","』"},
      {"【","】"},{"〈","〉"}}};
  Audit r;
  auto add=[&](Position at,std::string kind,std::string detail){
    ++r.total;if(r.findings.size()<100)r.findings.push_back({at,std::move(kind),std::move(detail)});
  };
  auto width=[](View g)->int {
    if(g.size()==1){
      char c=g.front();return (c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')?1:0;
    }
    if(g.size()==3&&static_cast<unsigned char>(g[0])==0xef){
      unsigned b=static_cast<unsigned char>(g[1]),c=static_cast<unsigned char>(g[2]);
      if((b==0xbc&&((c>=0x90&&c<=0x99)||(c>=0xa1&&c<=0xba)))||
         (b==0xbd&&c>=0x81&&c<=0x9a))return 2;
    }
    return 0;
  };
  struct Open {View expected;Position at;};
  std::vector<Open> stack;
  Position at,word_start,punct_at;
  unsigned word_mask=0;View prev_punct;
  std::string current_line,previous_line;
  size_t previous_line_number=0;
  auto finish_word=[&]{
    if(word_mask==3)add(word_start,"英数字の全角・半角混在","同一の連続した英数字");
    word_mask=0;
  };
  auto finish_line=[&]{
    const auto begin=current_line.find_first_not_of(" \t");
    if(begin==std::string::npos){previous_line.clear();previous_line_number=0;}
    else{
      const auto end=current_line.find_last_not_of(" \t");
      std::string trimmed=current_line.substr(begin,end-begin+1);
      auto chars=DraftGlyphs(trimmed);
      // Short labels, bullets and blank lines can intentionally repeat.
      if(chars&&chars->size()>=4&&trimmed==previous_line&&previous_line_number+1==at.line)
        add({at.line,1},"連続する同一行",std::to_string(previous_line_number)+"行目と同じ内容");
      previous_line=std::move(trimmed);previous_line_number=at.line;
    }
    current_line.clear();
  };
  for(size_t i=0;i<glyphs->size();++i){
    const View g=(*glyphs)[i];
    if(g=="\r"||g=="\n"){
      finish_word();finish_line();prev_punct={};++at.line;at.column=1;
      if(g=="\r"&&i+1<glyphs->size()&&(*glyphs)[i+1]=="\n")++i;
      continue;
    }
    current_line+=g;
    const int w=width(g);
    if(w){if(!word_mask)word_start=at;word_mask|=w;}
    else finish_word();
    if(g=="、"||g=="。"){
      if(prev_punct==g){
        // One warning per run, located at the first duplicated mark.
        if(punct_at.column+1==at.column)add(at,"句読点の重複","同じ句読点が連続");
      }else punct_at=at;
      prev_punct=g;
    }else prev_punct={};
    for(const auto& [open,close]:brackets){
      if(g==open){stack.push_back({close,at});break;}
      if(g==close){
        if(stack.empty())add(at,"閉じ括弧に対応する開き括弧なし",std::string(close));
        else if(stack.back().expected==close)stack.pop_back();
        else add(at,"括弧の種類・順序を確認","閉じ "+std::string(close)+" / 直前の対応 "+std::string(stack.back().expected));
        break;
      }
    }
    ++at.column;
  }
  finish_word();finish_line();
  for(const Open& item:stack)add(item.at,"閉じ括弧が見つからない",std::string(item.expected));
  std::stable_sort(r.findings.begin(),r.findings.end(),[](const Finding& a,const Finding& b){
    return a.at.line!=b.at.line?a.at.line<b.at.line:a.at.column<b.at.column;
  });
  return r;
}
inline std::optional<std::string> Report(View text){
  auto r=Inspect(text);if(!r)return std::nullopt;
  std::string out="文章チェック（確認候補） "+std::to_string(r->total)+"件\n";
  if(!r->total)return out+"対象の規則では指摘なし。内容・事実・文法の正しさを保証するものではありません。";
  for(const auto& f:r->findings)
    out+=std::to_string(f.at.line)+"行 "+std::to_string(f.at.column)+"文字目："+f.kind+"（"+f.detail+"）\n";
  if(r->total>r->findings.size())out+="残り "+std::to_string(r->total-r->findings.size())+"件は表示上限により省略。\n";
  out+="表示位置は対象範囲の先頭から数えています。原文の変更はありません。";
  return out;
}
}
#endif
