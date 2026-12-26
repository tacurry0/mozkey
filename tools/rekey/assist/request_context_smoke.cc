// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/request_context.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace mozc::gui::assist::request_context;
int main(){
  const auto basic=Rewrite("確認お願いします。");
  assert(basic);
  assert((*basic)[0]=="ご確認をお願いいたします。");
  assert((*basic)[1]=="お手数ですが、ご確認いただけますと幸いです。");
  assert((*basic)[2]=="ご確認のほど、よろしくお願いいたします。");
  const std::string draft="お疲れ様です。\n\nFW 7.6.9の確認をお願いします。\n2026/12/23までに結果を共有してください。\nよろしくお願いします。";
  auto options=Rewrite(draft);assert(options);
  assert((*options)[0]=="お疲れ様です。\n\nFW 7.6.9のご確認をお願いいたします。\n2026/12/23までに結果を共有してください。\nよろしくお願いいたします。");
  assert((*options)[1]=="お疲れ様です。\n\nFW 7.6.9のご確認をお願いできれば幸いです。\n2026/12/23までに結果を共有していただけますと幸いです。\nどうぞよろしくお願いいたします。");
  assert((*options)[2]=="お疲れ様です。\n\nFW 7.6.9のご確認のほど、よろしくお願いいたします。\n2026/12/23までに結果を共有してくださいますようお願いいたします。\n何卒よろしくお願い申し上げます。");
  // All named actions and a set of grammatical constructions preserve the
  // prefix byte-for-byte, including version/date and indented multiline text.
  size_t positive=0;
  for(const auto& a:kActions){
    for(std::string tail:{"をお願いします。","お願いします。","してください。","していただけますか？","をお願いできますか？"}){
      for(std::string prefix:{"資料の","本日中に、","2026/12/23までに","FW 7.6.9を","　明日までに "}) {
        const auto input=prefix+std::string(a.core)+tail;
        const auto result=Rewrite(input);assert(result);
        for(const auto& v:*result){
          assert(v.starts_with(prefix)&&v.ends_with("。"));
          assert(v.find(a.core)!=std::string::npos);
          assert(v.find("をを")==std::string::npos);
        }
        ++positive;
      }
    }
  }
  auto after=Rewrite("    SW01を再起動してください\n\nこの後に確認をお願いします。");
  assert(after && (*after)[0].starts_with("    SW01を再起動してください。\n\n"));
  auto blank=Rewrite("確認お願いします。\n山田");
  assert(blank && (*blank)[0].ends_with("\n山田"));
  auto normal=Rewrite("確認しないでください。\n設定変更をお願いします。");
  assert(normal && (*normal)[0].starts_with("確認しないでください。\n"));
  auto suffix=Rewrite("添付資料をご提出ください。");
  assert(suffix && (*suffix)[0]=="添付資料をご提出ください。" && (*suffix)[1]=="添付資料をご提出いただけますと幸いです。");
  size_t guards=0;
  for(std::string_view text:{"","　","未確認お願いします。","山田確認お願いします。","確認お願いします。追記あり",
      "確認しないでください。","確認をしないでお願いします。","再起動禁止です。","入力不要です。",
      "「確認お願いします。」","確認お願いします。と言われました。","確認を完了しました。",
      "確認をお願いいたします。","確認していただけませんでした。","確認お願いしますというメモ",
      "確認してほしくありません。","設定を変更しないでください。","確認せずに進めてください。","確認しないでお願いします。",
      "本件は確認済みです。","確認お願いしますか。","確認したいです。","確認お願いします。未確定"}) {
    assert(!Rewrite(text));++guards;
  }
  assert(!Rewrite(std::string(33000,'a')));++guards;
  std::string many;for(int i=0;i<513;++i)many+="確認お願いします。";
  assert(!Rewrite(many));++guards;
  std::cout<<"request context "<<positive<<" affirmative action/context pairs, "<<guards<<" guards; multiline exact variants, protected negative statements and indentation PASS\n";
}
