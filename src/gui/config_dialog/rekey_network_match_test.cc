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
TEST(RekeyNetworkMatchTest, ExactUnionPreservesGapsAndFamilies) {
  auto r=ExactUnion("192.0.2.0/26\n192.0.2.64/26\n192.0.2.130 - 192.0.2.131\n192.0.2.130\n:: - ::1");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(UnionText(r),"192.0.2.0/25\n192.0.2.130/31\n::/127");
  EXPECT_EQ(r.input_rows,5);
  EXPECT_EQ(r.merged_ranges,3);
  EXPECT_EQ(r.ipv4_count,2);
  EXPECT_EQ(r.ipv6_count,1);
  r=ExactUnion("0.0.0.0 - 255.255.255.255\n:: - ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff");
  EXPECT_EQ(UnionText(r),"0.0.0.0/0\n::/0");
  r=ExactUnion("255.255.255.255\n0.0.0.0");
  EXPECT_EQ(UnionText(r),"0.0.0.0/32\n255.255.255.255/32");
}
TEST(RekeyNetworkMatchTest, ExactUnionFailsClosed) {
  const auto r=ExactUnion("192.0.2.0/24\n192.0.2.1/24\n192.0.2.2 - 192.0.2.1\n::1 - 192.0.2.1\n192.0.2.0/24\tlabel");
  EXPECT_EQ(r.error,"invalid");
  EXPECT_EQ(r.host_bit_lines,std::vector<size_t>{2});
  EXPECT_EQ(r.invalid_lines,(std::vector<size_t>{3,4,5}));
  EXPECT_TRUE(r.cidrs.empty());
  EXPECT_TRUE(UnionText(r).empty());
  EXPECT_EQ(ExactUnion("").error,"empty");
  EXPECT_EQ(ExactUnion(std::string(262145,'x')).error,"limit");
}
TEST(RekeyNetworkMatchTest, ComparingRangesByCoverageNotText) {
  auto r=CompareRanges("192.0.2.0/24\n2001:db8::/32",
                       "192.0.2.128/25\n203.0.113.1\n2001:db8::/32");
  ASSERT_TRUE(r.error.empty());
  EXPECT_EQ(UnionText(r.added),"203.0.113.1/32");
  EXPECT_EQ(UnionText(r.removed),"192.0.2.0/25");
  EXPECT_EQ(UnionText(r.common),"192.0.2.128/25\n2001:db8::/32");
  r=CompareRanges("192.0.2.0/24","192.0.2.0/25\n192.0.2.128 - 192.0.2.255");
  ASSERT_TRUE(r.error.empty());
  EXPECT_TRUE(r.added.cidrs.empty());
  EXPECT_TRUE(r.removed.cidrs.empty());
  EXPECT_EQ(UnionText(r.common),"192.0.2.0/24");
  r=CompareRanges("0.0.0.0/0\n::/0","0.0.0.0\n255.255.255.255\n::\nffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff");
  ASSERT_TRUE(r.error.empty());
  EXPECT_TRUE(r.added.cidrs.empty());
  EXPECT_EQ(r.removed.cidrs.size(),316);
  EXPECT_EQ(r.common.cidrs.size(),4);
}
TEST(RekeyNetworkMatchTest, EqualSubnetSplitPreservesParentExactly) {
  auto r=SplitNetwork("192.0.2.0/24",26);
  ASSERT_TRUE(r.error.empty());
  ASSERT_EQ(r.rows.size(),4);
  EXPECT_EQ(r.rows[0].cidr,"192.0.2.0/26");
  EXPECT_EQ(r.rows[0].usable_first,"192.0.2.1");
  EXPECT_EQ(r.rows[0].usable_last,"192.0.2.62");
  EXPECT_EQ(r.rows[0].usable_count,"62");
  EXPECT_EQ(r.rows.back().last,"192.0.2.255");
  r=SplitNetwork("::/0",0);
  ASSERT_EQ(r.rows.size(),1);
  EXPECT_EQ(r.rows[0].total,"340282366920938463463374607431768211456");
  EXPECT_TRUE(r.rows[0].usable_count.empty());
  r=SplitNetwork("255.255.255.254/31",32);
  ASSERT_EQ(r.rows.size(),2);
  EXPECT_EQ(r.rows.back().usable_count,"1");
  EXPECT_TRUE(r.rows.back().broadcast.empty());
  EXPECT_EQ(SplitNetwork("192.0.2.1/24",26).error,"host_bits");
  EXPECT_EQ(SplitNetwork("192.0.2.0/24",23).error,"prefix");
  EXPECT_EQ(SplitNetwork("::/0",13).error,"limit");
  EXPECT_EQ(SplitNetwork("::/0\tlabel",0).error,"input");
}

TEST(RekeyNetworkMatchTest, ComparingInvalidInputNeverYieldsEmptyDiff) {
  for(View invalid:{"", "192.0.2.1/24","192.0.2.3 - 192.0.2.2","::/0\tlabel"}){
    auto r=CompareRanges("192.0.2.0/24",invalid);
    EXPECT_EQ(r.error,"invalid_input");
    EXPECT_FALSE(r.after.error.empty());
    EXPECT_TRUE(r.added.cidrs.empty());
    EXPECT_TRUE(r.removed.cidrs.empty());
    EXPECT_TRUE(r.common.cidrs.empty());
  }
}
}  // namespace mozc::rekey_tools::network_match
