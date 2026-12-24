// Copyright 2026 Rekey contributors. BSD-3-Clause.
#ifndef MOZC_REWRITER_REKEY_NETWORK_MATCH_H_
#define MOZC_REWRITER_REKEY_NETWORK_MATCH_H_
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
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
}  // namespace mozc::rekey_tools::network_match
#endif
