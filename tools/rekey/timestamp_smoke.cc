#include "rewriter/rekey_tools.h"
#include <iostream>
#include <string>
int main() {
  std::string line;
  while(std::getline(std::cin,line))
    std::cout << mozc::rekey_tools::Compute(mozc::rekey_tools::Normalize(line)) << '\n';
}
