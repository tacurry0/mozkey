// Match Qt keyword macro visibility in the Windows config dialog.
#define slots
#include "rewriter/rekey_tools.h"
#undef slots
#include <cassert>
#include <iostream>
int main(){
 using namespace mozc::rekey_tools;
 assert(InlineReading("おつかれ"));
 assert(InlineReading("ふぉーてぃ"));
 assert(!InlineReading("ーふぉてぃ"));
 for(auto s: {"おつ", "おつかれx", "確認お願い", "１２３４", "かくにん\n"}) assert(!InlineReading(s));
 InlinePhraseCollector p("ごかくにん");
 for(auto e : kInlinePhrases) p.Offer(e.key,e.value);
 assert(p.values().size()==2);
 assert(p.values()[0]=="ご確認のほどよろしくお願いいたします。");
 InlinePhraseCollector custom("せつぞく");
 custom.Offer("せつぞくかくにん","接続確認が完了しました。");
 custom.Offer("せつぞくかくにん","接続確認が完了しました。");
 custom.Offer("せつぞく","短い完全一致");
 custom.Offer("せつぞくかくにん","改行\n不可");
 custom.Offer("せつぞくかくにん","{{対象}}");
 custom.Offer("せつぞくかくにん","接続確認をお願いします。");
 custom.Offer("せつぞくしゅうりょう","接続終了しました。");
 custom.Offer("せつぞくさき","四つ目は不要");
 assert(custom.values().size()==3);
 assert(custom.values()[0]=="接続確認が完了しました。");
 for(auto e:kInlinePhrases){
   assert(InlineReading(e.key));
   InlinePhraseCollector test(std::string_view(e.key).substr(0,12));
   test.Offer(e.key,e.value);
   assert(test.values().size()==1);
 }
 const auto continuation=[](std::string_view key,std::string_view native){
   InlinePhraseCollector out(key);
   OfferSentenceContinuations(key,native,&out);
   return out.values();
 };
 assert(continuation("せっていをへんこうしていま","設定を変更していま") ==
        std::vector<std::string>({"設定を変更しています。","設定を変更していました。"}));
 assert(continuation("さいどかくにんしてくださ","再度確認してくださ") ==
        std::vector<std::string>({"再度確認してください。"}));
 assert(continuation("せつぞくじょうたいをごかくにん","接続状態をご確認") ==
        std::vector<std::string>({"接続状態をご確認ください。","接続状態をご確認いただけますか。"}));
 assert(continuation("しゅうせいをおねがい","修正をお願い") ==
        std::vector<std::string>({"修正をお願いします。","修正をお願いいたします。"}));
 assert(continuation("さぎょうをしていただ","作業をしていただ") ==
        std::vector<std::string>({"作業をしていただけますか。","作業をしていただきありがとうございます。"}));
 assert(continuation("せっていをへんこうしていま","設定を変更しています").empty());
 assert(continuation("していま","していま").empty());
 assert(continuation("さぎょうしてくださ","作業を確認").empty());
 assert(continuation("さぎょうしてくださx","作業してくださ").empty());
 assert(Compute("12+3*4")=="24");
 assert(Compute("(12+3)*4")=="60");
 assert(Compute("(-6+2)/2")=="-2");
 assert(Compute("40/8/2")=="2.5");
 assert(Compute("1000+8%")=="1080");
 assert(Compute("1.5TiB")=="1536GiB");
 assert(Compute("3TB")=="3000GB");
 assert(Compute("192.168.1.17/26")=="192.168.1.0/26");
 assert(Compute("mask:192.168.1.17/26")=="255.255.255.192");
 assert(Compute("broadcast:192.168.1.17/26")=="192.168.1.63");
 assert(Compute("range:192.168.1.17/26")=="192.168.1.1 ～ 192.168.1.62");
 assert(Compute("hosts:192.168.1.17/26")=="62");
 assert(Compute("hosts:0.0.0.0/0")=="4294967294");
 assert(Compute("range:10.0.0.5/31")=="10.0.0.4 ～ 10.0.0.5");
 assert(Compute("broadcast:10.0.0.5/31")=="該当なし");
 assert(Compute("hosts:10.0.0.5/32")=="1");
 assert(Compute("cidr:10.0.0.5/30")=="10.0.0.4/30 / マスク 255.255.255.252 / 使用可能 2 IP");
 assert(Compute("in:192.168.1.20,192.168.1.17/26")=="範囲内：192.168.1.0/26");
 assert(Compute("in:192.168.1.80,192.168.1.17/26")=="範囲外：192.168.1.0/26");
 assert(Compute("in:192.168.1.0,192.168.1.17/26")=="範囲内（ネットワークアドレス）：192.168.1.0/26");
 assert(Compute("in:192.168.1.63,192.168.1.17/26")=="範囲内（ブロードキャスト）：192.168.1.0/26");
 assert(Compute("in:0.0.0.0,0.0.0.0/32")=="範囲内：0.0.0.0/32");
 assert(Compute("work:9:00~18:00-1:00")=="8時間0分");
 assert(Compute("work:23:00~7:00-0:45")=="7時間15分");
 assert(Compute("sum:1:30+2:45-0:15")=="4時間0分");
 assert(Compute("sum:20:00+12:30")=="32時間30分");
 assert(Compute("9:57~10:59")=="1時間2分");
 assert(Compute("23:50~0:15")=="0時間25分");
 assert(Compute("8:00~8:00")=="0時間0分");
 assert(Compute("30TB/1Gbps")=="理論値：約2日18時間40分0秒");
 assert(Compute("1GiB/128MiB/s")=="理論値：約0時間0分8秒");
 assert(Compute("1GB/100MB/s")=="理論値：約0時間0分10秒");
 assert(Compute("1GB/0Gbps").empty());
 assert(Compute("-1GB/1Gbps").empty());
 for (const auto* invalid : {"work:9:00~10:00-2:00","work:09:00~10:00","sum:1:00-2:00","sum:1:00+","sum:10000:00+0:01","in:192.168.1.256,192.168.1.17/26","in:192.168.1.2,192.168.1.17","00:00~000:00","1.2.3.256/24", "1.2.3.4/33", "1.2.3.4/", "1.2.3.4/24extra", "1.2.3/24", "1.2.3.4.5/24", "mask:1.2.3.4/-1", "24:00~01:00", "9:60~10:00", "9:0~10:00", "9:00~10:00~11:00"}) assert(Compute(invalid).empty());
 for (const auto* invalid : {"12", "9/0", "1/(3-3)", "10+", "(2+3",
                              "2(3)", "server/1km", "12..5", "1e9kg",
                              "(((((((((1)))))))))"}) assert(Compute(invalid).empty());
 const auto day = std::chrono::year{2026}/12/23;
 assert(Calendar("2026/12/17~2026/12/23=",day)=="6日");
 assert(Calendar("weekdays:2026/12/17~2026/12/23=",day)=="4平日（祝日考慮なし）");
 assert(Calendar("weekdays:2026/12/25~2026/12/27=",day)=="0平日（祝日考慮なし）");
 assert(Calendar("weekdays:2026/12/23~2026/12/23=",day)=="0平日（祝日考慮なし）");
 assert(Calendar("weekdays:2026/12/24~2026/12/23=",day).empty());
 assert(Calendar("2026/12/23+5平日=",day)=="2026年12月30日（水）（祝日考慮なし）");
 assert(Calendar("2026/12/23-3平日=",day)=="2026年12月18日（金）（祝日考慮なし）");
 assert(Calendar("2024/02/28+2平日=",day)=="2024年3月1日（金）（祝日考慮なし）");
 assert(Calendar("2024/02/28~2024/03/01=",day)=="2日");
 assert(Calendar("2026/12/23~2026/12/23=",day)=="0日");
 assert(Calendar("2026/12/23~2026/12/17=",day).empty());
 assert(Calendar("2023/02/29~2024/03/01=",day).empty());
 assert(Calendar("あした=",day)=="2026年12月24日（木）");
 assert(Calendar("今週金曜日=",day)=="2026年12月25日（金）");
 assert(Calendar("らいしゅうげつようび=",day)=="2026年12月28日（月）");
 assert(Calendar("再来週月曜日=",day)=="2027年1月4日（月）");
 assert(Calendar("せんしゅうにちようび=",day)=="2026年12月20日（日）");
 assert(Calendar("今日+7=",day)=="2026年12月30日（水）");
 assert(Calendar("来週金曜日",day).empty());
 assert(Calendar("来週金曜日=1",day).empty());
 const TemplateClock stamp{std::chrono::year{2026}/12/31,9,5};
 assert(ExpandLocalTemplate("作業日：{{rekey:今日}} / {{rekey:時刻}}",stamp)==
        "作業日：2026年12月31日（木） / 09:05");
 assert(ExpandLocalTemplate("明日={{rekey:明日}} / 月末={{rekey:月末}} / {{rekey:日時}}",stamp)==
        "明日=2027年1月1日（金） / 月末=2026年12月31日（木） / 2026/12/31 09:05");
 assert(ExpandLocalTemplate("対象={{対象}}",stamp)=="対象={{対象}}");
 assert(ExpandLocalTemplate("{{rekey:来週月曜}}",stamp)=="2027年1月4日（月）");
 assert(!ExpandLocalTemplate("{{rekey:存在しない}}",stamp));
 assert(!ExpandLocalTemplate("{{rekey:時刻",stamp));
 assert(!ExpandLocalTemplate("{{rekey:日付}}",TemplateClock{}));
 assert(ExpandLocalTemplate("現状\n{{rekey:曜日}}",stamp)=="現状\n木曜日");
 const std::string form="対象：{{rekey-input:対象}}\n実施：{{rekey:日付}}\n{{rekey-input:対象}} / {{rekey-input:作業}}";
 auto fields=ManualTemplateFields(form);
 assert(fields && *fields==std::vector<std::string>({"対象","作業"}));
 assert(FillManualTemplate(form,stamp,{{"対象","PC-001"},{"作業","更新"}})==
        "対象：PC-001\n実施：2026/12/31\nPC-001 / 更新");
 assert(FillManualTemplate("{{対象}} {{rekey:曜日}}",stamp,{})=="{{対象}} 木曜日");
 assert(!FillManualTemplate(form,stamp,{{"対象","PC-001"}}));
 assert(!FillManualTemplate(form,stamp,{{"対象","PC-001"},{"作業"," "}}));
 assert(!FillManualTemplate(form,stamp,{{"対象","PC-001"},{"作業","更新"},{"余計","値"}}));
 assert(!FillManualTemplate(form,stamp,{{"対象","PC-001"},{"作業","a\nb"}}));
 assert(!ManualTemplateFields("{{rekey-input:}}"));
 assert(!ManualTemplateFields("{{rekey-input:対象"));
 assert(!ManualTemplateFields("{{rekey-input:{{rekey:今日}}}}"));
 assert(!ManualTemplateFields("{{rekey-input:対象:部署}}"));
 assert(!ManualTemplateFields("{{rekey-input:　}}"));
 assert(!SafeManualFieldText("\xED\xA0\x80",false));
 assert(!SafeManualFieldText("\u202e悪",false));
 assert(FillManualTemplate("{{rekey-input:x}}",stamp,{{"x","{{rekey:日時}}"}})=="{{rekey:日時}}");
 std::string fields13;
 for(int i=0;i<13;++i)fields13+="{{rekey-input:"+std::to_string(i)+"}}";
 assert(!ManualTemplateFields(fields13));
 std::string repeated;
 for(int i=0;i<65;++i)repeated+="{{rekey-input:x}}";
 assert(!ManualTemplateFields(repeated));
 assert(!FillManualTemplate("{{rekey-input:x}}{{rekey-input:x}}{{rekey-input:x}}{{rekey-input:x}}{{rekey-input:x}}",stamp,{{"x",std::string(4096,'a')}}));

 std::cout<<"20 seeded completions plus arbitrary personal phrase prefix, limits and dedupe passed\n";
}
