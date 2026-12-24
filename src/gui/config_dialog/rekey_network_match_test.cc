// Copyright 2026 Rekey contributors. BSD-3-Clause.
#include "rewriter/rekey_network_match.h"
#include "gtest/gtest.h"
namespace mozc::rekey_tools::network_match {
TEST(RekeyNetworkMatchTest, MatchLongestAndKeepAddressFamilies) {
  const auto r=Match("192.0.2.12/24\tOffice\n192.0.2.128/25\tSub\n192.0.2.130/25\tDup\n2001:db8::/32\n::ffff:192.0.2.0/120",
                     "192.0.2.140\n192.0.2.10\n2001:db8::1\n203.0.113.1\n::ffff:192.0.2.140\nnot-an-IP");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(r.matched,4);
  EXPECT_EQ(r.outside,1);
  EXPECT_EQ(r.invalid,1);
  EXPECT_EQ(r.adjusted,2);
  EXPECT_EQ(r.duplicate_rows,2);
  EXPECT_EQ(r.contained,2);
  ASSERT_EQ(r.addresses.size(),6);
  EXPECT_EQ(r.addresses[0].longest,25);
  EXPECT_EQ(r.addresses[0].longest_count,2);
  EXPECT_EQ(r.addresses[0].matches,3);
  EXPECT_EQ(r.addresses[4].matches,1);
  EXPECT_EQ(r.addresses[4].longest,120);
}
TEST(RekeyNetworkMatchTest, InvalidNetworkCannotYieldOutside) {
  for(View s:{"192.0.2.0/33","192.0.2.0","01.1.1.1/8","2001:db8::/129","fe80::%eth0/64","192.0.2.0/24\tx\textra"}) {
    const auto r=Match("192.0.2.0/24\n"+std::string(s),"203.0.113.7");
    EXPECT_EQ(r.error,"net_invalid");
    EXPECT_EQ(r.invalid_networks,std::vector<size_t>{2});
    EXPECT_TRUE(r.addresses.empty());
  }
}
TEST(RekeyNetworkMatchTest, ExtremesAndLabels) {
  const auto r=Match("0.0.0.0/0\n0.0.0.0/32\n::/0\n::/128\t=label","0.0.0.0\n255.255.255.255\n::\nffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff");
  ASSERT_TRUE(r.error.empty());
  ASSERT_EQ(r.addresses.size(),4);
  EXPECT_EQ(r.addresses[0].longest,32);
  EXPECT_EQ(r.addresses[1].longest,0);
  EXPECT_EQ(r.addresses[2].longest,128);
  EXPECT_EQ(r.addresses[3].longest,0);
  EXPECT_TRUE(r.formula_like);
}
}  // namespace mozc::rekey_tools::network_match
