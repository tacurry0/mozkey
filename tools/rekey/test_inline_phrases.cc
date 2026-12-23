#include "rewriter/rekey_tools.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace mozc::rekey_tools;
 assert(InlineReading("おつかれ"));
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
 std::cout<<"20 seeded completions plus arbitrary personal phrase prefix, limits and dedupe passed\n";
}
