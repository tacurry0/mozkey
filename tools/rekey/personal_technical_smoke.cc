#include "rewriter/rekey_lexicon.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace mozc::rekey;
int main(){
 size_t positive=0,guarded=0;
 for(const auto& [input,preferred]:std::vector<std::pair<std::string,std::string>>{
   {"labrouter","LabRouter"},{"syncworker","SyncWorker"},{"reportbridge","ReportBridge"},{"queueagent","QueueAgent"}}){
   const std::array<PersonalRawTechnicalRule,1> r{{{input,preferred,true,false}}};
   for(size_t i=1;i+1<input.size();i++){
     auto missing=input;missing.erase(i,1);
     assert(FindPersonalRawTechnicalTypo(missing,r).spelling==preferred);++positive;
     auto repeated=input;repeated.insert(i,1,input[i]);
     assert(FindPersonalRawTechnicalTypo(repeated,r).spelling==preferred);++positive;
     if(i+2<input.size()&&input[i]!=input[i+1]){
       auto swapped=input;std::swap(swapped[i],swapped[i+1]);
       assert(FindPersonalRawTechnicalTypo(swapped,r).spelling==preferred);++positive;
     }
   }
   for(auto x:{input,input.substr(0,input.size()-1),std::string("X")+input.substr(1),
               input+"x",std::string("!") + input}){
     assert(FindPersonalRawTechnicalTypo(x,r).spelling.empty());++guarded;
   }
 }
 auto run=[](std::string_view raw,std::initializer_list<PersonalRawTechnicalRule> r){
   return FindPersonalRawTechnicalTypo(raw,std::span(r.begin(),r.size()));};
 // Earlier candidate-only pack's same-word entry is treated like any eligible
 // owner once explicitly enabled at the rewriter boundary.
 assert(FindRawTechnicalTypo("snaphsot")=="snapshot");
 assert(run("snaphsot",{{"snapshot","snapshot",true,false}}).spelling=="snapshot");
 assert(run("snappshot",{{"snapshot","snapshot",true,false}}).spelling=="snapshot");
 assert(run("snaphsot",{{"snapshot","snapshot",false,false}}).blocked);
 assert(run("snaphsot",{{"snapshot","snapshot",true,true}}).spelling.empty());
 assert(run("snapshot",{{"snapshot","snapshot",true,false}}).spelling.empty());
 assert(run("labruoter",{{"labrouter","LabRouter",true,false}}).spelling=="LabRouter");
 assert(run("labrputer",{{"labrouter","LabRouter",true,false}}).spelling=="LabRouter");
 assert(run("labrputer",{{"labrouter","LabRouter",false,false}}).blocked);
 assert(run("labrputer",{{"labrouter","LabRouter",true,true}}).spelling.empty());
 assert(run("labrputer",{{"labrouter","LabRouter",true,false},{"labrluter","LabrLuter",true,false}}).blocked);
 assert(run("labruoter",{{"labrouter","LabRouter",false,false}}).blocked);
 assert(run("labruoter",{{"labrouter","LabRouter",true,true}}).spelling.empty());
 assert(run("labruoter",{{"labrouter","LabRouter",true,false},{"labrouter","LabRouter",false,true}}).blocked);
 assert(run("labrouer",{{"labrouter","LabRouter",true,false},{"labrouver","LabRouver",true,false}}).blocked);
 assert(run("labruoter",{{"labrouter","LAB-ROUTER",true,false}}).blocked);
 assert(run("labruoter",{{"labrouter","OtherWord",true,false}}).blocked);
 assert(run("LABRUOTER",{{"labrouter","LabRouter",true,false}}).spelling.empty());
 assert(run("backup",{{"backupp","Backupp",true,false}}).spelling.empty());
 assert(run("firewall",{{"firewalal","Firewalal",true,false}}).spelling.empty());
 assert(run("directory",{{"directorry","Directorry",true,false}}).spelling.empty());
 assert(run("labrouter",{{"labrouter","LabRouter",false,false},{"labrouver","LabRouver",true,false}}).spelling.empty());
 assert(run("labruoter2",{{"labrouter","LabRouter",true,false}}).spelling.empty());
 // Bound the search even with a user's large registered dictionary.
 std::vector<PersonalRawTechnicalRule> oversized(4097);
 assert(FindPersonalRawTechnicalTypo("labruoter",oversized).spelling.empty());
 printf("personal technical spelling tests %zu generated interior repairs, %zu+13 guards PASS\n",positive,guarded);
}
