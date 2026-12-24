// Copyright 2026 Rekey contributors. BSD-3-Clause.
#ifndef MOZC_GUI_REKEY_ASSIST_DRAFT_DIFF_H_
#define MOZC_GUI_REKEY_ASSIST_DRAFT_DIFF_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mozc::gui::assist {
enum class DraftChange { kSame, kRemoved, kInserted };
struct DraftChunk {
  DraftChange change;
  std::string text;
};
struct DraftDifference {
  std::vector<DraftChunk> chunks;
  size_t removed = 0;
  size_t inserted = 0;
  bool coarse = false;
};

// Return exact UTF-8 codepoint boundaries. The preview never splits one
// multibyte character or normalizes text, including fullwidth numbers.
inline std::optional<std::vector<std::string_view>> DraftGlyphs(std::string_view text) {
  if (text.size() > 65536) return std::nullopt;
  std::vector<std::string_view> out;
  for (size_t i=0; i<text.size();) {
    const auto start=i;
    const auto first=static_cast<unsigned char>(text[i++]);
    uint32_t cp=first;
    unsigned tail=0;
    if(first>=0xc2&&first<=0xdf){cp=first&0x1f;tail=1;}
    else if(first>=0xe0&&first<=0xef){cp=first&0xf;tail=2;}
    else if(first>=0xf0&&first<=0xf4){cp=first&7;tail=3;}
    else if(first>=0x80)return std::nullopt;
    const auto count=tail;
    if(i+tail>text.size())return std::nullopt;
    for(unsigned j=0;j<tail;++j){
      const auto c=static_cast<unsigned char>(text[i++]);
      if((c&0xc0)!=0x80)return std::nullopt;
      cp=(cp<<6)|(c&0x3f);
    }
    if((count==1&&cp<0x80)||(count==2&&cp<0x800)||
       (count==3&&cp<0x10000)||cp>0x10ffff||
       (cp>=0xd800&&cp<=0xdfff))return std::nullopt;
    out.push_back(text.substr(start,i-start));
  }
  return out;
}

// Bounded LCS in the differing middle; for large rewrites show an honest
// coarse deleted/added block instead of blocking the UI thread. This is a
// display-only diff and never modifies, reconstructs or uploads the source.
inline std::optional<DraftDifference> CompareDrafts(
    std::string_view original,std::string_view revised) {
  const auto a=DraftGlyphs(original), b=DraftGlyphs(revised);
  if(!a||!b)return std::nullopt;
  DraftDifference result;
  auto append_chunk=[&](DraftChange kind,std::string_view glyph){
    if(kind==DraftChange::kRemoved)++result.removed;
    if(kind==DraftChange::kInserted)++result.inserted;
    if(!result.chunks.empty()&&result.chunks.back().change==kind)
      result.chunks.back().text.append(glyph);
    else result.chunks.push_back({kind,std::string(glyph)});
  };
  size_t left=0,right=0;
  while(left<a->size()&&left<b->size()&&(*a)[left]==(*b)[left])++left;
  while(right<a->size()-left&&right<b->size()-left&&
        (*a)[a->size()-1-right]==(*b)[b->size()-1-right])++right;
  for(size_t i=0;i<left;++i)append_chunk(DraftChange::kSame,(*a)[i]);
  const size_t n=a->size()-left-right,m=b->size()-left-right;
  constexpr size_t kMaxCells=1000000;
  if(n==0||m==0||(n+1)>kMaxCells/(m+1)) {
    result.coarse=n>0&&m>0;
    for(size_t i=0;i<n;++i)append_chunk(DraftChange::kRemoved,(*a)[left+i]);
    for(size_t j=0;j<m;++j)append_chunk(DraftChange::kInserted,(*b)[left+j]);
  } else {
    std::vector<uint16_t> dp((n+1)*(m+1));
    auto at=[&](size_t i,size_t j)->uint16_t&{return dp[i*(m+1)+j];};
    for(size_t i=n;i-->0;)
      for(size_t j=m;j-->0;)
        at(i,j)=(*a)[left+i]==(*b)[left+j]
          ? static_cast<uint16_t>(at(i+1,j+1)+1)
          : std::max(at(i+1,j),at(i,j+1));
    size_t i=0,j=0;
    while(i<n||j<m){
      if(i<n&&j<m&&(*a)[left+i]==(*b)[left+j]){
        append_chunk(DraftChange::kSame,(*a)[left+i]);++i;++j;
      }else if(i<n&&(j==m||at(i+1,j)>=at(i,j+1))){
        append_chunk(DraftChange::kRemoved,(*a)[left+i]);++i;
      }else{
        append_chunk(DraftChange::kInserted,(*b)[left+j]);++j;
      }
    }
  }
  for(size_t i=a->size()-right;i<a->size();++i)
    append_chunk(DraftChange::kSame,(*a)[i]);
  return result;
}
// A read-only projection of the merged diff. The two line coordinates
// identify the source and revised text at the beginning of each review row.
// Inserted/deleted line breaks remain explicitly marked, never silently hidden.
struct DraftReviewRow {
  size_t original_line=1;
  size_t revised_line=1;
  bool changed=false;
  std::vector<DraftChunk> chunks;
};
struct DraftReviewHunk {
  size_t omitted_before=0;
  std::vector<DraftReviewRow> rows;
};
struct DraftReviewContext {
  std::vector<DraftReviewHunk> hunks;
  size_t omitted_after=0;
};
inline DraftReviewContext ChangedDraftContext(const DraftDifference& diff) {
  std::vector<DraftReviewRow> rows(1);
  size_t original=1,revised=1;
  for(const auto& chunk:diff.chunks) {
    std::string_view rest=chunk.text;
    while(!rest.empty()) {
      const auto nl=rest.find('\n');
      const size_t len=nl==rest.npos?rest.size():nl;
      if(len)rows.back().chunks.push_back({chunk.change,std::string(rest.substr(0,len))});
      if(chunk.change!=DraftChange::kSame)rows.back().changed=true;
      if(nl==rest.npos)break;
      if(chunk.change!=DraftChange::kSame)
        rows.back().chunks.push_back({chunk.change,chunk.change==DraftChange::kRemoved?"［改行削除］":"［改行追加］"});
      if(chunk.change!=DraftChange::kInserted)++original;
      if(chunk.change!=DraftChange::kRemoved)++revised;
      rows.push_back({original,revised,false,{}});
      rest.remove_prefix(len+1);
    }
  }
  DraftReviewContext out;
  std::vector<bool> keep(rows.size(),false);
  for(size_t i=0;i<rows.size();++i)if(rows[i].changed){
    if(i)keep[i-1]=true;
    keep[i]=true;
    if(i+1<rows.size())keep[i+1]=true;
  }
  size_t last=0;
  for(size_t i=0;i<rows.size();) {
    if(!keep[i]){++i;continue;}
    DraftReviewHunk h;
    h.omitted_before=i-last;
    while(i<rows.size()&&keep[i])h.rows.push_back(std::move(rows[i++]));
    last=i;
    out.hunks.push_back(std::move(h));
  }
  out.omitted_after=rows.size()-last;
  return out;
}
} // namespace mozc::gui::assist
#endif
