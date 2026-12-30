// Qt keyword macros are visible before this header in the config UI.
#define emit
#define slots
#define signals public
#include "gui/rekey_assist/draft_diff.h"
#undef signals
#undef slots
#undef emit
#include <cassert>
#include <cstdio>
using namespace mozc::gui::assist;
void check(std::string_view a,std::string_view b,bool coarse=false) {
  auto d=CompareDrafts(a,b);assert(d&&d->coarse==coarse);
  std::string x,y;
  for(const auto& c:d->chunks){
    assert(!c.text.empty()&&DraftGlyphs(c.text));
    if(c.change!=DraftChange::kInserted)x+=c.text;
    if(c.change!=DraftChange::kRemoved)y+=c.text;
  }
  assert(x==a&&y==b);
}
int main(){
  check("確認してくたさい。","確認してください。");
  auto d=CompareDrafts("確認してくたさい。","確認してください。");
  assert(d&&d->removed==1&&d->inserted==1);
  check("１２３日、FW 7.6.9","１２３日、FW 7.6.9を確認しました。");
  check("😀あ\n資料","😀ア\n資料を更新");
  check("","追記");check("削除","");check("同一","同一");
  check("かきくけこ","きかくけこ");check("a a a","a b a");
  check(std::string(1500,'a'),std::string(1500,'b'),true);
  assert(!CompareDrafts("\xff","valid"));
  assert(!CompareDrafts(std::string(65537,'a'),"x"));
  for(int i=0;i<32;i++)for(int j=0;j<32;j++){
    std::string a,b;for(int k=0;k<5;k++){
      a+=(i&(1<<k))?"甲":"乙";b+=(j&(1<<k))?"甲":"乙";
    }
    check(a,b);
  }
  const std::string before="対象は機器Aです。\n3台は再利用する予定です。\n同一1\n同一2\n同一3\n同一4\n同一5\n納期は未確認です。\n終わり";
  const std::string after="対象は機器Aです。\n3台は新設する予定です。\n同一1\n同一2\n同一3\n同一4\n同一5\n納期は確認済みです。\n終わり";
  auto review=ChangedDraftContext(*CompareDrafts(before,after));
  assert(review.hunks.size()==2);
  assert(review.hunks[0].rows.size()==3&&review.hunks[1].rows.size()==3);
  assert(review.hunks[0].rows[1].original_line==2&&review.hunks[1].rows[1].original_line==8);
  assert(review.hunks[1].omitted_before==3);
  assert(review.hunks[0].rows[1].changed&&review.hunks[1].rows[1].changed);
  auto none=ChangedDraftContext(*CompareDrafts("same","same"));
  assert(none.hunks.empty());
  auto newline=ChangedDraftContext(*CompareDrafts("a\nb","ab"));
  bool marker=false;
  for(const auto& h:newline.hunks)for(const auto& row:h.rows)for(const auto& c:row.chunks)
    if(c.text=="［改行削除］"&&c.change==DraftChange::kRemoved)marker=true;
  assert(marker);
  auto added=ChangedDraftContext(*CompareDrafts("ab","a\nb"));
  marker=false;
  for(const auto& h:added.hunks)for(const auto& row:h.rows)for(const auto& c:row.chunks)
    if(c.text=="［改行追加］"&&c.change==DraftChange::kInserted)marker=true;
  assert(marker);
  auto coarse=CompareDrafts(std::string(1500,'a'),std::string(1500,'b'));
  assert(coarse->coarse&&ChangedDraftContext(*coarse).hunks.size()==1);
  puts("PASS changed-only two separate numbered hunks, unchanged context omission, newline markers, coarse and no-change cases.");
  puts("PASS exact reconstruction of both UTF8 drafts: 1,024 pairs plus formatting/length guards.");
}
