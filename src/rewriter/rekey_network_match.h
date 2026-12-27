// Copyright 2026 Rekey contributors. BSD-3-Clause.
#ifndef MOZC_REWRITER_REKEY_NETWORK_MATCH_H_
#define MOZC_REWRITER_REKEY_NETWORK_MATCH_H_
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "rewriter/rekey_tools.h"

namespace mozc::rekey_tools::network_match {
using View=std::string_view;
struct IP {
  unsigned bits=0;
  std::array<uint8_t,16> bytes{};
  bool operator==(const IP&)const=default;
};
inline View Trim(View v) {
  while(!v.empty()&&v.front()==' ')v.remove_prefix(1);
  while(!v.empty()&&v.back()==' ')v.remove_suffix(1);
  return v;
}
inline std::optional<IP> ParseIP(View v) {
  using namespace address_extract;
  if(v.empty()||v.size()>120||v.find('%')!=v.npos)return std::nullopt;
  IP ip;
  if(auto x=IPv4(v)){
    ip.bits=32;
    for(size_t i=0;i<4;++i)ip.bytes[i]=(*x)[i];
    return ip;
  }
  // Keep IPv4-mapped IPv6 in its original family. Scoped/link-local
  // addresses with zone labels require an interface and are refused.
  if(v.find(':')==v.npos)return std::nullopt;
  const auto colon=v.find("::");
  std::vector<unsigned> a,b;
  if(colon==v.npos){
    if(!Groups(v,&a,true)||a.size()!=8)return std::nullopt;
  }else{
    if(v.find("::",colon+2)!=v.npos||!Groups(v.substr(0,colon),&a,false)||
       !Groups(v.substr(colon+2),&b,true)||a.size()+b.size()>=8)return std::nullopt;
    a.resize(8-b.size(),0);a.insert(a.end(),b.begin(),b.end());
  }
  ip.bits=128;
  for(size_t i=0;i<8;++i){ip.bytes[2*i]=a[i]>>8;ip.bytes[2*i+1]=a[i]&255;}
  return ip;
}
inline std::string Text(const IP& ip){
  using namespace address_extract;
  if(ip.bits==32)return IPv4Text({ip.bytes[0],ip.bytes[1],ip.bytes[2],ip.bytes[3]});
  if(ip.bits!=128)return {};
  std::string full;
  for(size_t i=0;i<16;i+=2){if(i)full+=':';full+=HexGroup(unsigned(ip.bytes[i])*256+ip.bytes[i+1]);}
  const auto normalized=IPv6(full);
  return normalized.value_or(full);
}
inline IP Mask(IP ip,unsigned prefix){
  for(unsigned i=0;i<ip.bits/8;++i){
    const unsigned used=prefix>8*i?std::min(8u,prefix-8*i):0;
    if(used<8)ip.bytes[i]&=static_cast<uint8_t>(used?(0xffu<<(8-used)):0u);
  }
  return ip;
}
inline bool Contains(const IP& net,unsigned prefix,const IP& ip){
  if(net.bits!=ip.bits||prefix>net.bits||!net.bits)return false;
  const unsigned whole=prefix/8,remain=prefix%8;
  for(unsigned i=0;i<whole;++i)if(net.bytes[i]!=ip.bytes[i])return false;
  if(!remain)return true;
  const unsigned mask=0xffu<<(8-remain);
  return (net.bytes[whole]&mask)==(ip.bytes[whole]&mask);
}
inline bool Control(View s){
  for(unsigned char c:s)if(c<32||c==127)return true;
  return false;
}
inline bool Formula(View s) {
  s=Trim(s);return !s.empty()&&View("=+-@").find(s.front())!=View::npos;
}
struct Network {
  size_t line=0;
  std::string original,canonical,label;
  IP ip;
  unsigned prefix=0;
  bool normalized=false;
  size_t duplicates=0;
  size_t parent_line=0;
};
struct Address {
  size_t line=0;
  std::string original,canonical;
  bool valid=false;
  size_t matches=0;
  size_t longest_count=0;
  unsigned longest=0;
  std::vector<size_t> best;  // first 8 rule indexes; count records all matches
};
struct Result {
  std::string error;
  std::vector<size_t> invalid_networks;
  std::vector<Network> networks;
  std::vector<Address> addresses;
  size_t matched=0,outside=0,invalid=0,adjusted=0,duplicate_rows=0,contained=0;
  bool formula_like=false;
};
inline bool Lines(View input,size_t max_lines,std::vector<std::pair<size_t,View>>* out){
  if(input.size()>256*1024)return false;
  size_t line=1;
  while(!input.empty()){
    if(line>max_lines)return false;
    size_t at=input.find_first_of("\r\n");
    auto part=input.substr(0,at);
    if(!Trim(part).empty())out->emplace_back(line,part);
    if(at==input.npos)break;
    const bool crlf=input[at]=='\r'&&at+1<input.size()&&input[at+1]=='\n';
    input.remove_prefix(at+(crlf?2:1));++line;
  }
  return true;
}
inline std::optional<Network> ParseNetwork(View source,size_t line){
  if(source.size()>512)return std::nullopt;
  size_t tab=source.find('\t');
  const View value=Trim(source.substr(0,tab));
  const View label=tab==source.npos?View():source.substr(tab+1);
  if(Control(value)||Control(label)||label.size()>256)return std::nullopt;
  const auto slash=value.find('/');
  if(slash==value.npos||value.find('/',slash+1)!=value.npos)return std::nullopt;
  const auto ip=ParseIP(value.substr(0,slash));
  if(!ip)return std::nullopt;
  const auto prefix=address_extract::Decimal(value.substr(slash+1),ip->bits,true);
  if(!prefix)return std::nullopt;
  const IP network=Mask(*ip,*prefix);
  return Network{line,std::string(value),Text(network)+"/"+std::to_string(*prefix),
                 std::string(label),network,*prefix,network!=*ip,0,0};
}
inline Result Match(View networks,View addresses){
  Result r;
  std::vector<std::pair<size_t,View>> net_lines,ip_lines;
  if(!Lines(networks,2048,&net_lines)){r.error="net_limit";return r;}
  if(!Lines(addresses,4096,&ip_lines)){r.error="ip_limit";return r;}
  if(net_lines.empty()){r.error="net_empty";return r;}
  for(const auto& [line,t]:net_lines){
    auto n=ParseNetwork(t,line);
    if(!n){r.invalid_networks.push_back(line);continue;}
    r.adjusted+=n->normalized;r.formula_like|=Formula(n->label);
    r.networks.push_back(std::move(*n));
  }
  // Never return a reassuring "outside" when one or more rules are invalid.
  if(!r.invalid_networks.empty()){r.error="net_invalid";r.networks.clear();return r;}
  for(size_t i=0;i<r.networks.size();++i){
    auto& n=r.networks[i];int parent_prefix=-1;
    for(size_t j=0;j<r.networks.size();++j){
      if(i==j)continue;
      const auto& candidate=r.networks[j];
      if(candidate.prefix==n.prefix&&candidate.ip==n.ip){++n.duplicates;continue;}
      if(candidate.prefix<n.prefix&&int(candidate.prefix)>parent_prefix&&
         Contains(candidate.ip,candidate.prefix,n.ip)){
        parent_prefix=int(candidate.prefix);n.parent_line=candidate.line;
      }
    }
    r.duplicate_rows+=n.duplicates>0;r.contained+=n.parent_line!=0;
  }
  for(const auto& [line,t]:ip_lines){
    Address a;a.line=line;
    if(t.size()<=512)a.original=std::string(t);
    else a.original="[入力行が長すぎます]";
    const auto ip=t.size()<=512&&!Control(t)?ParseIP(Trim(t)):std::nullopt;
    if(!ip){++r.invalid;r.formula_like|=Formula(t);r.addresses.push_back(std::move(a));continue;}
    a.valid=true;a.canonical=Text(*ip);
    for(size_t j=0;j<r.networks.size();++j){
      const auto& n=r.networks[j];
      if(!Contains(n.ip,n.prefix,*ip))continue;
      ++a.matches;
      if(a.longest_count==0||n.prefix>a.longest){a.longest=n.prefix;a.longest_count=0;a.best.clear();}
      if(n.prefix==a.longest){++a.longest_count;if(a.best.size()<8)a.best.push_back(j);}
    }
    if(a.matches)++r.matched;else ++r.outside;
    r.addresses.push_back(std::move(a));
  }
  return r;
}
// Classify a pasted IP inventory without dropping the host ID, department,
// or other original cells. This is prefix arithmetic, not route/firewall
// evaluation; a tied longest prefix is never given an invented winner.
struct InventoryResult {
  std::string table,summary,error,duplicate_ips,duplicate_error,device_ips,device_error;
  size_t rows=0,unique=0,ambiguous=0,outside=0,blank=0,invalid=0,error_row=0,
      distinct_ips=0,duplicate_ip_groups=0,duplicate_ip_rows=0,multiple_key_groups=0,unknown_key_groups=0,
      known_device_keys=0,multi_address_keys=0,no_valid_address_keys=0,keyless_rows=0;
  bool formula_like=false;
};
inline InventoryResult ClassifyInventory(View networks,View input,size_t ip_column,bool csv=false,bool header=true,size_t device_key_column=0){
  InventoryResult r;
  auto fail=[&](std::string e,size_t row=0){r={};r.error=std::move(e);r.error_row=row;return r;};
  std::vector<std::pair<size_t,View>> net_lines;
  if(!Lines(networks,2048,&net_lines)||input.size()>262144)return fail("limit");
  if(net_lines.empty())return fail("net_empty");
  std::vector<Network> rules;
  for(const auto& [line,value]:net_lines){
    auto n=ParseNetwork(value,line);
    if(!n)return fail("net_invalid",line);
    if(n->normalized)return fail("host_bits",line);
    rules.push_back(std::move(*n));
  }
  const auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;
  const size_t first=header?1:0;
  if(rows.size()<=first)return fail("empty");
  const size_t width=rows.front().size();
  if(width+8>256||rows.size()>2048)return fail("limit");
  if(!ip_column||ip_column>width||device_key_column>width||device_key_column==ip_column)return fail("columns");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)target+='\t';const auto& value=row[i];
      const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&View("=+-@").find(value[q])!=View::npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='"';
      for(char c:value){if(c=='"')target+='"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='"';if(target.size()>1048576)return false;
    }return true;
  };
  TableRow heads={"原表レコード","判定","正規化IP","一致件数","最長候補数","最長CIDR","分類","参照行"};
  if(header)heads.insert(heads.end(),rows[0].begin(),rows[0].end());
  else for(size_t j=0;j<width;++j)heads.push_back("第"+std::to_string(j+1)+"列");
  if(!append(r.table,heads)||!append(r.summary,{"参照行","CIDR","分類","一意分類件数","最長同率候補件数","一意分類IP種類数","一意分類重複行数","最長同率IP種類数"}))return fail("limit");
  std::vector<size_t> unique(rules.size()),ties(rules.size());
  std::vector<std::set<std::string>> unique_ips(rules.size()),tie_ips(rules.size());
  std::map<std::string,std::vector<size_t>> ip_rows;
  std::vector<std::string> classification(rows.size()),canonical_by_row(rows.size());
  std::map<std::string,std::vector<size_t>> device_rows;
  r.rows=rows.size()-first;
  for(size_t i=first;i<rows.size();++i){
    const auto& raw=rows[i];TableRow out(8);out[0]=std::to_string(i+1);
    const auto value=Trim(raw[ip_column-1]);
    if(value.empty()){out[1]="空欄";++r.blank;}
    else if(auto ip=ParseIP(value);ip&&!Control(value)){
      out[2]=Text(*ip);canonical_by_row[i]=out[2];ip_rows[out[2]].push_back(i);size_t all=0;std::vector<size_t> best;unsigned longest=0;
      for(size_t j=0;j<rules.size();++j){
        const auto& n=rules[j];
        if(!Contains(n.ip,n.prefix,*ip))continue;
        ++all;
        if(best.empty()||n.prefix>longest){best.clear();longest=n.prefix;}
        if(n.prefix==longest)best.push_back(j);
      }
      out[3]=std::to_string(all);out[4]=std::to_string(best.size());
      if(best.empty()){out[1]="該当なし";++r.outside;}
      else if(best.size()==1){
        const auto& n=rules[best[0]];out[1]="一意";out[5]=n.canonical;out[6]=n.label;out[7]=std::to_string(n.line);
        ++r.unique;++unique[best[0]];unique_ips[best[0]].insert(out[2]);
      }else{
        out[1]="最長同率・要確認";out[5]=rules[best[0]].canonical;++r.ambiguous;
        for(auto j:best){++ties[j];tie_ips[j].insert(out[2]);if(!out[7].empty())out[7]+=",";out[7]+=std::to_string(rules[j].line);}
      }
    }else{out[1]="IP形式不正";++r.invalid;}
    if(device_key_column){
      const auto& key=raw[device_key_column-1];
      if(key.find_first_not_of(" \t\r\n")==key.npos)++r.keyless_rows;
      else device_rows[key].push_back(i);
    }
    classification[i]=out[1];out.insert(out.end(),raw.begin(),raw.end());
    if(!append(r.table,out))return fail("limit");
  }
  for(size_t j=0;j<rules.size();++j){
    const auto& n=rules[j];
    if(!append(r.summary,{std::to_string(n.line),n.canonical,n.label,std::to_string(unique[j]),std::to_string(ties[j]),
        std::to_string(unique_ips[j].size()),std::to_string(unique[j]-unique_ips[j].size()),std::to_string(tie_ips[j].size())}))return fail("limit");
  }
  // Repeated canonical address rows are evidence of repeated inventory
  // observations, not proof that two devices are simultaneously online.
  // Explicit exact nonblank key values distinguish observations of the same
  // device from records for multiple keys; no device identity is inferred.
  r.distinct_ips=ip_rows.size();
  TableRow dup_head={"正規化IP","記録行数","既知キー種類数","キー空欄行数","確認区分","原表レコード","CIDR判定"};
  if(header)dup_head.insert(dup_head.end(),rows[0].begin(),rows[0].end());
  else for(size_t j=0;j<width;++j)dup_head.push_back("第"+std::to_string(j+1)+"列");
  auto append_duplicate=[&](const TableRow& row){
    if(r.duplicate_error.empty()&&!append(r.duplicate_ips,row)){r.duplicate_ips.clear();r.duplicate_error="limit";}
  };
  append_duplicate(dup_head);
  for(const auto& [canonical,indices]:ip_rows){
    if(indices.size()<2)continue;
    ++r.duplicate_ip_groups;r.duplicate_ip_rows+=indices.size();
    std::set<std::string> keys;size_t missing=0;
    if(device_key_column)for(size_t i:indices){
      const auto& key=rows[i][device_key_column-1];
      if(key.find_first_not_of(" \t\r\n")==key.npos)++missing;else keys.insert(key);
    }
    if(keys.size()>1)++r.multiple_key_groups;
    if(device_key_column&&missing)++r.unknown_key_groups;
    std::string label=!device_key_column?"重複記録・キー未指定":keys.size()>1?"複数キーの記録":missing?"キー空欄あり":"同一キーの複数記録";
    if(keys.size()>1&&missing)label+="・キー空欄あり";
    for(size_t i:indices){
      TableRow row={canonical,std::to_string(indices.size()),device_key_column?std::to_string(keys.size()):"",
          device_key_column?std::to_string(missing):"",label,std::to_string(i+1),classification[i]};
      row.insert(row.end(),rows[i].begin(),rows[i].end());append_duplicate(row);
    }
  }
  // The inverse inventory view groups only the explicit exact device key.
  // It treats multiple addresses as recorded values, never as proof of a
  // change over time, concurrent attachment, stale records or a conflict.
  if(device_key_column){
    TableRow device_head={"端末キー","記録行数","有効IP種類数","IPv4種類数","IPv6種類数","空欄IP行数","不正IP行数","原表レコード"};
    if(header)device_head.insert(device_head.end(),rows[0].begin(),rows[0].end());
    else for(size_t j=0;j<width;++j)device_head.push_back("第"+std::to_string(j+1)+"列");
    auto append_device=[&](const TableRow& row){
      if(r.device_error.empty()&&!append(r.device_ips,row)){r.device_ips.clear();r.device_error="limit";}
    };
    append_device(device_head);
    r.known_device_keys=device_rows.size();
    for(const auto& [key,indices]:device_rows){
      std::set<std::string> v4,v6;size_t empty=0,invalid=0;
      for(size_t i:indices){
        const auto& canonical=canonical_by_row[i];
        if(canonical.empty()){
          if(classification[i]=="空欄")++empty;else ++invalid;
        }else if(canonical.find(':')!=canonical.npos)v6.insert(canonical);
        else v4.insert(canonical);
      }
      const size_t distinct=v4.size()+v6.size();
      if(distinct>1)++r.multi_address_keys;
      if(distinct==0)++r.no_valid_address_keys;
      for(size_t i:indices){
        TableRow line={key,std::to_string(indices.size()),std::to_string(distinct),
          std::to_string(v4.size()),std::to_string(v6.size()),std::to_string(empty),std::to_string(invalid),std::to_string(i+1)};
        line.insert(line.end(),rows[i].begin(),rows[i].end());append_device(line);
      }
    }
  }
  return r;
}

// Exact union of address ranges, never a covering supernet that includes gaps.
// This is address arithmetic, not firewall policy analysis. Labels are rejected
// to avoid silently combining addresses with different rules or priorities.
struct IPRange {
  IP low, high;
};
inline IP LastAddress(IP ip,unsigned prefix){
  ip=Mask(ip,prefix);
  for(unsigned bit=prefix;bit<ip.bits;++bit)
    ip.bytes[bit/8]|=static_cast<uint8_t>(0x80u>>(bit%8));
  return ip;
}
inline std::optional<IP> NextAddress(IP ip){
  for(unsigned i=ip.bits/8;i>0;--i){
    auto& byte=ip.bytes[i-1];
    if(byte!=255){++byte;return ip;}
    byte=0;
  }
  return std::nullopt;
}
inline bool AddressLess(const IP& a,const IP& b){
  return a.bits!=b.bits?a.bits<b.bits:a.bytes<b.bytes;
}
struct UnionResult {
  std::string error;
  std::vector<size_t> invalid_lines, host_bit_lines;
  size_t input_rows=0, merged_ranges=0, ipv4_count=0, ipv6_count=0;
  std::vector<std::string> cidrs;
};
inline std::vector<IPRange> ParseMergedRanges(View source,UnionResult& result){
  std::vector<std::pair<size_t,View>> lines;
  if(!Lines(source,2048,&lines)){result.error="limit";return {};}
  if(lines.empty()){result.error="empty";return {};}
  std::vector<IPRange> ranges;
  result.input_rows=lines.size();
  for(const auto& [line,raw]:lines){
    auto value=Trim(raw);
    if(value.size()>256||Control(value)){result.invalid_lines.push_back(line);continue;}
    const auto dash=value.find('-');
    if(dash!=value.npos){
      auto low=ParseIP(Trim(value.substr(0,dash)));
      auto high=ParseIP(Trim(value.substr(dash+1)));
      if(!low||!high||low->bits!=high->bits||AddressLess(*high,*low)){
        result.invalid_lines.push_back(line);continue;
      }
      ranges.push_back({*low,*high});
    }else if(value.find('/')!=value.npos){
      const auto net=ParseNetwork(value,line);
      if(!net){result.invalid_lines.push_back(line);continue;}
      // Require explicit network prefixes. A host/prefix typo should not
      // silently broaden the user's intended set.
      if(net->normalized){result.host_bit_lines.push_back(line);continue;}
      ranges.push_back({net->ip,LastAddress(net->ip,net->prefix)});
    }else{
      const auto ip=ParseIP(value);
      if(!ip){result.invalid_lines.push_back(line);continue;}
      ranges.push_back({*ip,*ip});
    }
  }
  if(!result.invalid_lines.empty()||!result.host_bit_lines.empty()){
    result.error="invalid";return {};
  }
  std::sort(ranges.begin(),ranges.end(),[](const IPRange& a,const IPRange& b){
    if(a.low!=b.low)return AddressLess(a.low,b.low);
    return AddressLess(a.high,b.high);
  });
  std::vector<IPRange> merged;
  for(const auto& range:ranges){
    if(merged.empty()||range.low.bits!=merged.back().low.bits){
      merged.push_back(range);continue;
    }
    auto& last=merged.back();
    const auto next=NextAddress(last.high);
    if(!AddressLess(last.high,range.low)||(next&&*next==range.low)){
      if(AddressLess(last.high,range.high))last.high=range.high;
    }else merged.push_back(range);
  }
  result.merged_ranges=merged.size();
  return merged;
}
inline UnionResult CoverRanges(const std::vector<IPRange>& merged,UnionResult result={}){
  result.merged_ranges=merged.size();
  for(const auto& range:merged){
    IP current=range.low;
    for(;;){
      // Greedy largest aligned block entirely inside the merged interval.
      // For any contiguous interval this produces its minimal exact cover.
      unsigned prefix=current.bits;
      IP high=current;
      while(prefix>0&&Mask(current,prefix-1)==current){
        const IP proposed=LastAddress(current,prefix-1);
        if(AddressLess(range.high,proposed))break;
        high=proposed;--prefix;
      }
      if(result.cidrs.size()>=8192){
        result.cidrs.clear();result.ipv4_count=result.ipv6_count=0;
        result.error="output_limit";return result;
      }
      result.cidrs.push_back(Text(current)+"/"+std::to_string(prefix));
      if(current.bits==32)++result.ipv4_count;else ++result.ipv6_count;
      if(high==range.high)break;
      const auto following=NextAddress(high);
      // Mathematically unreachable given high < range.high, but fail
      // closed rather than wrap if a future representation changes.
      if(!following){
        result.cidrs.clear();result.ipv4_count=result.ipv6_count=0;
        result.error="overflow";return result;
      }
      current=*following;
    }
  }
  return result;
}
inline UnionResult ExactUnion(View source){
  UnionResult result;
  auto merged=ParseMergedRanges(source,result);
  if(!result.error.empty())return result;
  return CoverRanges(merged,std::move(result));
}
inline std::optional<IP> PreviousAddress(IP ip){
  for(unsigned i=ip.bits/8;i>0;--i){
    auto& byte=ip.bytes[i-1];
    if(byte!=0){--byte;return ip;}
    byte=255;
  }
  return std::nullopt;
}
// Each input is sorted, disjoint and has merged adjacent intervals.
// Sweep in address order without enumerating hosts, including /0 and IPv6.
inline std::vector<IPRange> DifferenceRanges(const std::vector<IPRange>& a,
                                              const std::vector<IPRange>& b){
  std::vector<IPRange> result;
  size_t j=0;
  for(const auto& range:a){
    IP cursor=range.low;
    while(j<b.size()&&AddressLess(b[j].high,cursor))++j;
    size_t k=j;
    bool remaining=true;
    for(;k<b.size()&&!AddressLess(range.high,b[k].low);++k){
      const auto& cut=b[k];
      if(cut.low.bits!=range.low.bits)break;
      if(AddressLess(cursor,cut.low)){
        const auto before=PreviousAddress(cut.low);
        if(before)result.push_back({cursor,*before});
      }
      if(!AddressLess(cut.high,range.high)){remaining=false;break;}
      const auto next=NextAddress(cut.high);
      if(!next){remaining=false;break;}
      cursor=*next;
    }
    j=k;
    if(remaining)result.push_back({cursor,range.high});
  }
  return result;
}
inline std::vector<IPRange> IntersectionRanges(const std::vector<IPRange>& a,
                                                const std::vector<IPRange>& b){
  std::vector<IPRange> result;
  size_t i=0,j=0;
  while(i<a.size()&&j<b.size()){
    if(AddressLess(a[i].high,b[j].low)){++i;continue;}
    if(AddressLess(b[j].high,a[i].low)){++j;continue;}
    const auto low=AddressLess(a[i].low,b[j].low)?b[j].low:a[i].low;
    const auto high=AddressLess(a[i].high,b[j].high)?a[i].high:b[j].high;
    result.push_back({low,high});
    if(a[i].high==b[j].high){++i;++j;}
    else if(AddressLess(a[i].high,b[j].high))++i;
    else ++j;
  }
  return result;
}
struct RangeComparison {
  std::string error;
  UnionResult before,after,removed,added,common;
};
inline RangeComparison CompareRanges(View before,View after){
  RangeComparison r;
  const auto a=ParseMergedRanges(before,r.before);
  const auto b=ParseMergedRanges(after,r.after);
  if(!r.before.error.empty()||!r.after.error.empty()){r.error="invalid_input";return r;}
  r.removed=CoverRanges(DifferenceRanges(a,b));
  r.added=CoverRanges(DifferenceRanges(b,a));
  r.common=CoverRanges(IntersectionRanges(a,b));
  if(!r.removed.error.empty()||!r.added.error.empty()||!r.common.error.empty()||
      r.removed.cidrs.size()+r.added.cidrs.size()+r.common.cidrs.size()>8192){
    r.error="output_limit";
    r.removed={};r.added={};r.common={};
  }
  return r;
}
// Split one canonical parent network into equal aligned children. Never
// normalize host bits or enumerate individual hosts. For IPv6, report the
// exact total address count, not a guessed usable-host count.
struct SubnetChild {
  std::string cidr,first,last,total,usable_first,usable_last,usable_count,broadcast;
};
struct SubnetSplit {
  std::string parent,error;
  unsigned parent_prefix=0,child_prefix=0,bits=0;
  std::vector<SubnetChild> rows;
};
inline std::string PowerOfTwoDecimal(unsigned n) {
  std::string result="1";
  for(unsigned k=0;k<n;++k){
    unsigned carry=0;
    for(size_t i=result.size();i>0;--i){
      const unsigned x=2u*static_cast<unsigned>(result[i-1]-'0')+carry;
      result[i-1]=static_cast<char>('0'+x%10);carry=x/10;
    }
    if(carry)result.insert(result.begin(),static_cast<char>('0'+carry));
  }
  return result;
}
inline SubnetSplit SplitNetwork(View input,unsigned prefix) {
  SubnetSplit r;
  // One unlabelled, canonical network; spaces around the single entry OK.
  if(input.size()>256||Control(input)||input.find('\t')!=input.npos){
    r.error="input";return r;
  }
  auto net=ParseNetwork(Trim(input),1);
  if(!net){r.error="input";return r;}
  if(net->normalized){r.error="host_bits";return r;}
  if(prefix<net->prefix||prefix>net->ip.bits){r.error="prefix";return r;}
  if(prefix-net->prefix>12){r.error="limit";return r;}
  r.parent=net->canonical;r.parent_prefix=net->prefix;r.child_prefix=prefix;r.bits=net->ip.bits;
  size_t count=size_t{1}<<(prefix-net->prefix);
  auto low=net->ip;
  const auto total=PowerOfTwoDecimal(r.bits-prefix);
  for(size_t i=0;i<count;++i){
    const auto high=LastAddress(low,prefix);
    SubnetChild row{Text(low)+"/"+std::to_string(prefix),Text(low),Text(high),total,{},{},{},{}};
    if(r.bits==32){
      if(prefix>=31){
        // RFC 3021 point-to-point /31 and host /32 convention.
        row.usable_first=row.first;row.usable_last=row.last;row.usable_count=total;
      }else{
        row.usable_first=Text(*NextAddress(low));row.usable_last=Text(*PreviousAddress(high));
        row.usable_count=std::to_string((uint64_t{1}<<(32-prefix))-2);
        row.broadcast=row.last;
      }
    }
    r.rows.push_back(std::move(row));
    if(i+1<count){
      auto next=NextAddress(high);
      if(!next){r.rows.clear();r.error="overflow";return r;}
      low=*next;
    }else if(high!=LastAddress(net->ip,net->prefix)){
      r.rows.clear();r.error="coverage";return r;
    }
  }
  return r;
}
inline std::string SubnetSplitText(const SubnetSplit& result,bool details) {
  if(!result.error.empty()||result.rows.empty())return {};
  std::string output;
  if(details)output="CIDR\t先頭IP\t末尾IP\tアドレス総数\tIPv4使用可能先頭\tIPv4使用可能末尾\tIPv4使用可能数\tIPv4ブロードキャスト";
  for(const auto& row:result.rows){
    if(!output.empty())output+='\n';
    output+=row.cidr;
    if(details)output+='\t'+row.first+'\t'+row.last+'\t'+row.total+'\t'+row.usable_first+'\t'+row.usable_last+'\t'+row.usable_count+'\t'+row.broadcast;
  }
  return output;
}

inline std::string UnionText(const UnionResult& result){
  if(!result.error.empty())return {};
  std::string output;
  for(const auto& cidr:result.cidrs){
    if(!output.empty())output+='\n';
    output+=cidr;
  }
  return output;
}
// Offline IPv4 scope reconciliation. "Unrecorded" means absence from the
// supplied table only, not a live or safe-to-assign IP address.
struct PoolRange { uint64_t first=0,last=0; };
inline std::optional<uint64_t> PoolIP(View raw){
  const auto ip=ParseIP(Trim(raw));if(!ip||ip->bits!=32)return std::nullopt;
  uint64_t result=0;for(size_t i=0;i<4;++i)result=result*256+ip->bytes[i];return result;
}
inline std::string PoolIPText(uint64_t n){
  return std::to_string((n>>24)&255)+"."+std::to_string((n>>16)&255)+"."+std::to_string((n>>8)&255)+"."+std::to_string(n&255);
}
inline std::vector<PoolRange> MergePoolRanges(std::vector<PoolRange> ranges){
  std::sort(ranges.begin(),ranges.end(),[](const auto& a,const auto& b){return a.first<b.first||(a.first==b.first&&a.last<b.last);});
  std::vector<PoolRange> result;
  for(const auto& x:ranges){
    if(result.empty()||x.first>result.back().last+1)result.push_back(x);
    else result.back().last=std::max(result.back().last,x.last);
  }
  return result;
}
inline uint64_t PoolRangeCount(const std::vector<PoolRange>& ranges){
  uint64_t n=0;for(const auto& r:ranges)n+=r.last-r.first+1;return n;
}
struct PoolScope {
  std::string cidr,label;PoolRange range;
  std::vector<PoolRange> exclusions,unrecorded;
  std::set<uint64_t> recorded,excluded_recorded;
  size_t duplicate_rows=0;
};
struct PoolAudit {
  std::string summary,gaps,audit,error;
  size_t error_row=0,rows=0,outside=0,invalid=0,blank=0,excluded_rows=0,duplicate_rows=0;
  uint64_t capacity=0,excluded=0,recorded=0,unrecorded=0;
  bool formula_like=false;
  std::vector<PoolScope> scopes;
};
inline PoolAudit AuditIPv4Pools(View pool_text,View exclusion_text,View inventory,size_t ip_column,bool csv,bool header){
  PoolAudit r;
  auto fail=[](std::string why,size_t row=0){PoolAudit x;x.error=std::move(why);x.error_row=row;return x;};
  if(pool_text.size()>65536||inventory.size()>262144||exclusion_text.size()>65536)return fail("limit");
  const auto pools=ParseTable(pool_text,'\t');
  if(!pools.error.empty()||pools.rows.empty()||pools.rows.size()>256)return fail("pools");
  for(size_t i=0;i<pools.rows.size();++i){
    const auto& row=pools.rows[i];
    if(row.size()!=1&&row.size()!=3&&row.size()!=4)return fail("pool_columns",i+1);
    const auto net=ParseNetwork(row[0],i+1);
    if(!net||net->ip.bits!=32||net->prefix>30||net->normalized)return fail("pool_cidr",i+1);
    const auto ip=PoolIP(Text(net->ip));if(!ip)return fail("pool_cidr",i+1);
    const uint64_t low=*ip+1,high=*ip+(uint64_t{1}<<(32-net->prefix))-2;
    uint64_t first=low,last=high;
    if(row.size()>=3&&(!Trim(row[1]).empty()||!Trim(row[2]).empty())){
      const auto a=PoolIP(row[1]),b=PoolIP(row[2]);
      if(!a||!b||*a<low||*b>high||*a>*b)return fail("pool_bounds",i+1);
      first=*a;last=*b;
    }
    for(const auto& scope:r.scopes)if(first<=scope.range.last&&last>=scope.range.first)return fail("pool_overlap",i+1);
    r.scopes.push_back({net->canonical,row.size()==4?row[3]:"",{first,last},{},{},{},{},0});
  }
  std::vector<std::pair<size_t,View>> exclusions;
  if(!Lines(exclusion_text,2048,&exclusions))return fail("exclusion_limit");
  auto owner=[&](uint64_t a,uint64_t b)->PoolScope*{
    for(auto& scope:r.scopes)if(a>=scope.range.first&&b<=scope.range.last)return &scope;return nullptr;
  };
  for(const auto& [line,value]:exclusions){
    const size_t dash=value.find('-');const auto a=PoolIP(value.substr(0,dash));
    const auto b=dash==value.npos?a:PoolIP(value.substr(dash+1));
    if(!a||!b||*a>*b)return fail("exclusion_invalid",line);
    auto* scope=owner(*a,*b);if(!scope)return fail("exclusion_outside",line);
    scope->exclusions.push_back({*a,*b});
  }
  for(auto& s:r.scopes)s.exclusions=MergePoolRanges(std::move(s.exclusions));
  const auto parsed=inventory.empty()?ParsedTable{}:ParseTable(inventory,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t first=header&&!rows.empty()?1:0;
  const size_t width=rows.empty()?ip_column:rows.front().size();
  if(ip_column<1||ip_column>width||width>250||rows.size()>4096)return fail("inventory_columns");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  std::map<uint64_t,size_t> multiplicity;
  for(size_t i=first;i<rows.size();++i)if(auto ip=PoolIP(rows[i][ip_column-1]))++multiplicity[*ip];
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';const auto& s=row[i];r.formula_like|=Formula(s);
      const bool q=s.find_first_of("\t\r\n\"")!=s.npos;if(q)out+='"';
      for(char c:s){if(c=='"')out+='"';out+=c;if(out.size()>1048576)return false;}if(q)out+='"';
    }return out.size()<=1048576;
  };
  TableRow heads={"元レコード","判定","正規化IPv4","スコープCIDR","同一IP記録数","スコープ名称","範囲開始IP","範囲終了IP"};
  if(first)heads.insert(heads.end(),rows.front().begin(),rows.front().end());
  else for(size_t i=0;i<width;++i)heads.push_back("第"+std::to_string(i+1)+"列");
  if(!append(r.audit,heads)||!append(r.summary,{"CIDR","名称","開始IP","終了IP","範囲件数","除外件数","照合対象件数","記録済IP種類数","一覧に未記録","記録率(%)","除外にも記録されたIP種類数","重複記録行数"})||
     !append(r.gaps,{"CIDR","名称","未記録開始IP","未記録終了IP","件数"}))return fail("output_limit");
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];const View raw=row[ip_column-1];++r.rows;
    TableRow out={std::to_string(i+1),"","","","","","",""};
    if(Trim(raw).empty()){++r.blank;out[1]="空欄";}
    else if(const auto ip=PoolIP(raw)){
      out[2]=PoolIPText(*ip);out[4]=std::to_string(multiplicity[*ip]);
      const bool duplicate=multiplicity[*ip]>1;r.duplicate_rows+=duplicate;
      if(auto* scope=owner(*ip,*ip)){
        out[3]=scope->cidr;out[5]=scope->label;out[6]=PoolIPText(scope->range.first);out[7]=PoolIPText(scope->range.last);scope->duplicate_rows+=duplicate;
        const bool excluded=std::any_of(scope->exclusions.begin(),scope->exclusions.end(),[&](const auto& x){return *ip>=x.first&&*ip<=x.last;});
        if(excluded){out[1]="除外にも記録";++r.excluded_rows;scope->excluded_recorded.insert(*ip);}
        else{out[1]="記録あり";scope->recorded.insert(*ip);}
      }else{out[1]="範囲外";++r.outside;}
    }else{out[1]="IPv4不正・対象外";++r.invalid;}
    out.insert(out.end(),row.begin(),row.end());if(!append(r.audit,out))return fail("output_limit");
  }
  for(auto& s:r.scopes){
    const auto capacity=s.range.last-s.range.first+1,ex=PoolRangeCount(s.exclusions);
    const uint64_t eligible=capacity-ex,active=s.recorded.size(),missing=eligible-active;
    const uint64_t tenths=eligible?(1000*active+eligible/2)/eligible:0;
    const std::string rate=eligible?std::to_string(tenths/10)+"."+std::to_string(tenths%10):"";
    r.capacity+=eligible;r.excluded+=ex;r.recorded+=active;r.unrecorded+=missing;
    auto occupied=s.exclusions;for(uint64_t ip:s.recorded)occupied.push_back({ip,ip});
    occupied=MergePoolRanges(std::move(occupied));
    uint64_t cursor=s.range.first;
    for(const auto& x:occupied){if(cursor<x.first)s.unrecorded.push_back({cursor,x.first-1});cursor=x.last+1;}
    if(cursor<=s.range.last)s.unrecorded.push_back({cursor,s.range.last});
    if(PoolRangeCount(s.unrecorded)!=missing)return fail("coverage");
    if(!append(r.summary,{s.cidr,s.label,PoolIPText(s.range.first),PoolIPText(s.range.last),std::to_string(capacity),std::to_string(ex),std::to_string(eligible),std::to_string(active),std::to_string(missing),rate,std::to_string(s.excluded_recorded.size()),std::to_string(s.duplicate_rows)}))return fail("output_limit");
    for(const auto& x:s.unrecorded)if(!append(r.gaps,{s.cidr,s.label,PoolIPText(x.first),PoolIPText(x.last),std::to_string(x.last-x.first+1)}))return fail("output_limit");
  }
  return r;
}

}  // namespace mozc::rekey_tools::network_match
#endif
