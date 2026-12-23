#include "rewriter/rekey_tools.h"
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
 for (const auto* invalid : {"12", "9/0", "1/(3-3)", "10+", "(2+3",
                              "2(3)", "server/1km", "12..5", "1e9kg",
                              "(((((((((1)))))))))"}) assert(Compute(invalid).empty());
 const auto day = std::chrono::year{2026}/12/23;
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
 std::cout<<"20 seeded completions plus arbitrary personal phrase prefix, limits and dedupe passed\n";
}
