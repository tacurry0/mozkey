// Licensed under the same terms as Mozc.
#include "engine/rekey_mixed_romaji.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace mozc::engine::rekey_mixed;
int main(int argc,char** argv) {
  assert(argc==2);
  for(const auto& [reading,raw,wanted]:std::array<std::array<View,3>,5>{{
    {"yろしく","yroshiku","よろしく"},
    {"あrがとうございます","argatougozaimasu","ありがとうございます"},
    {"かくにんしてくdさい","kakuninshitekudsai","確認してください"},
    {"ほうこkしました","houkoksimasita","報告しました"},
    {"かくにんしないでくdさい","kakuninshinaidekudsai","確認しないでください"},
  }}){
    auto r=Find(reading,raw);assert(r&&r->surface==wanted);
  }
  for(const auto& [reading,raw]:std::array<std::array<View,2>,14>{{
    {"よろしく","yoroshiku"},{"yろしく","yoroshiku"},
    {"yろしく","Yroshiku"},{"yろしく","yroshiku1"},
    {"yろしく","yroshikufunction"},{"yろsく","yrosku"},
    {"よろしk","yoroshik"},{"かくにんしてくdさい","kakuninshitekudasai"},
    {"かくにんしてくdさい","kakuninshitekutsai"},{"かくにんしてくdさい","kakuninshitekudsai1"},
    {"さくらrい","sakurarui"},{"nろしく","nroshiku"},
    {"xよろしく","xyoroshiku"},{"あrがとうございます","argatougozaimas"},
  }})
    assert(!Find(reading,raw));
  assert(Find("かくにんshてください","kakuninnshtekudasai")->literal=="sh");
  assert(Find("syつりょくします","sytsuryokushimasu")->surface=="出力します");
  assert(!Find("かくにんshてください","kakuninnshitekudasai"));
  assert(!Find("かくにんshて","kakuninnshte"));
  assert(!Find("かくにんshてくださいx","kakuninnshtekudasaix"));
  std::ifstream f(argv[1]);std::string line;
  size_t cases=0,accepted=0,abstain=0;
  while(std::getline(f,line)){
    std::istringstream row(line);std::string reading,raw,expected;
    std::getline(row,reading,'\t');std::getline(row,raw,'\t');std::getline(row,expected);
    auto result=Find(reading,raw);++cases;
    if(!result){++abstain;continue;}
    // The conservative grammar refuses ambiguous targets.
    assert(expected.find('|')==std::string::npos);
    if(result->surface!=expected){std::cerr<<reading<<" "<<raw<<" "<<result->surface<<" != "<<expected<<"\n";return 1;}
    ++accepted;
    assert(!Find(reading,raw+"0"));
  }
  assert(accepted>=500&&cases==accepted+abstain);
  std::cout<<"actual Roman-table matched fixtures "<<cases<<" / accepted "<<accepted<<" / safe abstentions "<<abstain<<" / zero wrong repairs; direct live-reading cases and guards PASS\n";
}
