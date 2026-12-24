#include "rewriter/rekey_tools.h"
#include <iostream>
#include <iterator>
int main(int argc,char** argv){
 std::string input((std::istreambuf_iterator<char>(std::cin)),{});
 const auto b=mozc::rekey_tools::TimestampBatch(input,argc>1&&std::string_view(argv[1])=="sort");
 std::cout<<b.valid<<' '<<b.invalid<<' '<<b.escaped<<' '<<b.too_large<<' '<<b.span.value_or(-1)<<'\n';
 std::cout<<mozc::rekey_tools::TimestampBatchTSV(b)<<'\n';
}
