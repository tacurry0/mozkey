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
 // Arbitrary safe converted prefixes, longest exact grammar witness.
 const std::pair<std::string_view,std::string_view> prefixes[]={
   {"さーばーをさいきどう","サーバーを再起動"},{"しりょうをていしゅつ","資料を提出"},
   {"さぎょうをじっし","作業を実施"},{"ふぁいるをほぞん","ファイルを保存"},
   {"れぽーとをさくせい","レポートを作成"},{"じょうきょうをかくにん","状況を確認"},
   {"すけじゅーるをちょうせい","スケジュールを調整"},{"せっていをへんこう","設定を変更"},
   {"あっぷでーとをじっこう","アップデートを実行"},{"おんらいんでせつぞく","オンラインで接続"},
   {"ふくすうかいさいしこう","複数回再試行"},{"こうほのないようをかくにん","候補の内容を確認"},
 };
 struct Finish { std::string_view typed; std::string_view first; std::string_view second; };
 const Finish grammar[]={
   {"していただけま","すか。","せんか。"},
   {"していただけませ","んか。",""},
   {"していただけないでしょ","うか。",""},
   {"していただけますでしょ","うか。",""},
   {"していただければ","幸いです。",""},
   {"していただけると","助かります。",""},
   {"していただきありがと","うございます。",""},
   {"していただきありがとうございま","す。",""},
   {"してくださりありがと","うございます。",""},
   {"してくださいますよう","お願いいたします。",""},
   {"しておいてくださ","い。",""},
   {"できませ","ん。","んでした。"},
   {"できませんで","した。",""},
   {"していませ","ん。","んでした。"},
   {"していませんで","した。",""},
   {"しておりませ","ん。",""},
   {"させていただきま","す。","した。"},
 };
 size_t productive=0;
 for(auto [key,surface]:prefixes){
   for(auto action:grammar){
     const std::string k=std::string(key)+std::string(action.typed);
     const std::string n=std::string(surface)+std::string(action.typed);
     const auto values=continuation(k,n);
     std::vector<std::string> expected{n+std::string(action.first)};
     if(!action.second.empty())expected.push_back(n+std::string(action.second));
     assert(values==expected);
     assert(continuation(k,n+"済み").empty());
     assert(continuation(k+"x",n).empty());
     ++productive;
   }
 }
 assert(continuation("せつぞくできませ","接続できませ")==
        std::vector<std::string>({"接続できません。","接続できませんでした。"}));
 assert(continuation("さぎょうしていませんで","作業していませんで")==
        std::vector<std::string>({"作業していませんでした。"}));
 assert(continuation("さぎょうさせていただきま","作業させていただきま")==
        std::vector<std::string>({"作業させていただきます。","作業させていただきました。"}));
 assert(continuation("こうしんがかんりょうしま","更新が完了しま")==
        std::vector<std::string>({"更新が完了しました。","更新が完了します。"}));
 assert(continuation("ごかくにんいただければ","ご確認いただければ")==
        std::vector<std::string>({"ご確認いただければ幸いです。"}));
 assert(continuation("ごたいおういただけないでしょ","ご対応いただけないでしょ")==
        std::vector<std::string>({"ご対応いただけないでしょうか。"}));
 assert(continuation("しりょうをおおくりくださ","資料をお送りくださ")==
        std::vector<std::string>({"資料をお送りください。"}));
 assert(continuation("かくにんとぞんじま","確認と存じま")==
        std::vector<std::string>({"確認と存じます。"}));
 assert(continuation("いただけませ","いただけませ").empty());
 std::cout<<productive<<" generated productive grammar pairs and exact guards passed\n";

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
 assert(Compute("rate:1GB,0:00:08")=="平均：約125MB/s / 119.209MiB/s / 1000Mbps");
 assert(Compute("rate:1GiB,0:00:01")=="平均：約1073.74MB/s / 1024MiB/s / 8589.93Mbps");
 assert(Compute("files:3600,1:00")=="平均：約1件/秒 / 60件/分 / 3600件/時間");
 assert(Compute("compression:30TB,11.01TB").find("63.3%")!=std::string::npos);
 assert(Compute("compression:1GB,2GB").find("増加率：100%")!=std::string::npos);
 assert(Compute("sizechange:0GB,1GB").find("増加率：—")!=std::string::npos);
 assert(Compute("sizechange:1GB,1GB").find("増減率：0%")!=std::string::npos);
 for(auto invalid:{"rate:1GB,0:00:00","rate:1gb,1:00:00","rate:-0GB,1:00:00","rate:1GB,1:60:00","rate:1GB,1:00:60","rate:1GB,1:0","rate:1GB,10000:00","files:-1,1:00","files:1.5,1:00","files:1000000000001,1:00","compression:0GB,1GB","sizechange:1Gbps,1GB","sizechange:1GB,2GB,3GB"})assert(Compute(invalid).empty());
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
