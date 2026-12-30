// Copyright 2026 Rekey contributors. BSD-3-Clause.
#include "rewriter/rekey_network_match.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <iterator>
using namespace mozc::rekey_tools::network_match;
std::string Read(const char* path){
  std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
  assert(argc==4);
  auto r=Match("192.0.2.12/24\tOffice\r\n192.0.2.128/25\tSub\n192.0.2.130/25\tDup\n2001:db8::/32\n::ffff:192.0.2.0/120",
               "192.0.2.140\r\n192.0.2.10\n2001:db8::1\n203.0.113.1\n::ffff:192.0.2.140\nnot-an-IP");
  assert(r.error.empty()&&r.networks.size()==5&&r.adjusted==2&&r.duplicate_rows==2&&r.contained==2);
  assert(r.matched==4&&r.outside==1&&r.invalid==1);
  assert(r.addresses[0].matches==3&&r.addresses[0].longest==25&&r.addresses[0].longest_count==2);
  assert(r.networks[0].canonical=="192.0.2.0/24"&&r.networks[1].parent_line==1&&r.networks[2].duplicates==1);
  assert(r.addresses[2].canonical=="2001:db8::1"&&r.addresses[4].matches==1&&r.addresses[4].longest==120);
  auto both=Match("0.0.0.0/0\n::/0\n0.0.0.0/32\n::/128","0.0.0.0\n::\n255.255.255.255\nffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff");
  assert(both.error.empty()&&both.matched==4&&both.addresses[0].longest==32&&both.addresses[1].longest==128);
  assert(both.addresses[2].longest==0&&both.addresses[3].longest==0);
  for(View bad:{"192.0.2.0/33","192.0.2.0","01.0.0.0/8","2001:db8::/129","::ffff:010.0.0.1/128","fe80::%eth0/64","192.0.2.0/24\tbad\tmore","192.0.2.0/024"}){
    auto invalid=Match("192.0.2.0/24\n"+std::string(bad),"192.0.2.1");
    assert(invalid.error=="net_invalid"&&invalid.invalid_networks==std::vector<size_t>{2}&&invalid.addresses.empty()&&invalid.networks.empty());
  }
  auto z=Match("192.0.2.0/24","192.0.2.1:80\n[2001:db8::1]:443\nfe80::1%eth0\n192.00.2.1\n\tbad\n192.0.2.2");
  assert(z.error.empty()&&z.invalid==5&&z.matched==1);
  assert(Match("","192.0.2.1").error=="net_empty");
  assert(Match(std::string(262145,'x'),"").error=="net_limit");
  auto audit=Match("192.0.2.1/24\t=example","");
  assert(audit.error.empty()&&audit.formula_like&&audit.addresses.empty()&&audit.adjusted==1);
  std::string many;for(int i=0;i<12;++i)many+="192.0.2.0/24\n";
  auto ties=Match(many,"192.0.2.1");
  assert(ties.addresses[0].matches==12&&ties.addresses[0].longest_count==12&&ties.addresses[0].best.size()==8);
  auto batch=Match(Read(argv[1]),Read(argv[2]));
  assert(batch.error.empty());
  std::ifstream f(argv[3]);std::string line;size_t i=0;
  while(std::getline(f,line)){
    std::istringstream row(line);std::string canonical;size_t count,longest,ties_count;
    std::getline(row,canonical,'\t');row>>count>>longest>>ties_count;
    assert(i<batch.addresses.size());const auto& a=batch.addresses[i++];
    assert(a.canonical==canonical&&a.matches==count&&a.longest==longest&&a.longest_count==ties_count);
  }
  assert(i==batch.addresses.size()&&i>=1000);
  std::cout<<"CIDR exact IPv4/IPv6 comparison "<<i<<" independent Python ipaddress rows, malformed/zero/mapped/tie/audit/limit PASS\n";
}
