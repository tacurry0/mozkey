// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/draft_diff.h"
#include "gui/rekey_assist/structured_notes.h"

#include "gtest/gtest.h"
#include <chrono>

namespace mozc::gui::assist {
namespace {
TEST(DraftTest, DateAuditPreservesOriginalExceptProvenWeekday) {
  const QString source=QStringLiteral("案内：2027年1月12日(月) 9:30～10:00\n"
      "２０２６年１２月２９日（水曜日）\n"
      "2028/2/29(月)、2000-02-29(火)\n"
      "1900年2月29日（月）、1月12日(月)、2/30(火)\n"
      "2027/1-12(月) と 2027/1/12（月)\n"
      "ID_2027-01-12(月) 123452027年1月12日(月) 令和9年1月12日(月)\n"
      "2027年1月12日  末尾\n");
  const auto out=Suggestions("draft-date-audit",source);
  ASSERT_EQ(out.size(),3);
  EXPECT_TRUE(out[0].contains("対象 9件 / 一致 1件 / 不一致 3件 / 年なし 1件 / 日付・形式保留 4件"))<<out[0].toStdString();
  EXPECT_TRUE(out[1].contains("1行 4文字目：2027年1月12日(月)　不一致：月 → 火"));
  EXPECT_TRUE(out[1].contains("年の記載なし"));
  auto expected=source;
  expected.replace(QStringLiteral("案内：2027年1月12日(月)"),QStringLiteral("案内：2027年1月12日(火)"));
  expected.replace(QStringLiteral("２０２６年１２月２９日（水曜日）"),QStringLiteral("２０２６年１２月２９日（火曜日）"));
  expected.replace(QStringLiteral("2028/2/29(月)"),QStringLiteral("2028/2/29(火)"));
  EXPECT_EQ(out[2],expected);
  EXPECT_TRUE(AssistantTaskMatches("draft-date-audit","日付・曜日","カレンダー 予定",1));
  EXPECT_FALSE(AssistantTaskMatches("draft-date-audit","日付・曜日","カレンダー",3));
}
TEST(DraftTest, DateAuditCalendarGridAndStrictScope) {
  using namespace std::chrono;
  const QString names=QStringLiteral("日月火水木金土");
  int tested=0;
  for(const int y:{1900,2000,2026,2027,2028,2100}){
    QString before,after;
    for(int m=1;m<=12;++m)for(int d=1;d<=31;++d){
      const year_month_day date{year{y},month{static_cast<unsigned>(m)},day{static_cast<unsigned>(d)}};
      if(!date.ok())continue;
      const auto day=weekday{sys_days{date}}.c_encoding();
      const auto fmt=QStringLiteral("%1年%2月%3日(%4)\n");
      before+=fmt.arg(y).arg(m).arg(d).arg(names.mid((day+1)%7,1));
      after+=fmt.arg(y).arg(m).arg(d).arg(names.mid(day,1));++tested;
      if(tested%50==0){
        const auto out=Suggestions("draft-date-audit",before);ASSERT_EQ(out.size(),3);
        EXPECT_EQ(out[2],after);before.clear();after.clear();
      }
    }
    if(!before.isEmpty()){
      const auto out=Suggestions("draft-date-audit",before);ASSERT_EQ(out.size(),3);EXPECT_EQ(out[2],after);
    }
  }
  EXPECT_EQ(tested,2192);
  const auto none=Suggestions("draft-date-audit",QStringLiteral("2027年1月12日、令和9年1月12日(月)、作業予定"));
  ASSERT_EQ(none.size(),3);EXPECT_TRUE(none[0].contains("対象 0件"));
  EXPECT_TRUE(none[0].contains("判断できません"));
  EXPECT_TRUE(Suggestions("draft-date-audit",QStringLiteral("password 2027/1/12(月)")).isEmpty());
  EXPECT_TRUE(Suggestions("draft-date-audit",QStringLiteral("2027/1/12(月)\n").repeated(101)).isEmpty());
  EXPECT_FALSE(SafeRuleSelection("draft-date-audit",QStringLiteral("2027/1/12(月)"),QStringLiteral("未許可の保護語")));
}
TEST(DraftTest, NetworkIdentityKeepsScopeAndAllSixRelations) {
  const QString header=QStringLiteral("セグメント\tホスト名\tIPv4\tMAC\n");
  const QString input=header+QStringLiteral(
      "VLAN10\tPC01.EXAMPLE.\t192.0.2.10\t02-00-00-00-00-01\n"
      "VLAN10\tpc01.example\t192.0.2.10\t0200.0000.0001\n"
      "VLAN10\tpc02.example\t192.0.2.10\t02:00:00:00:00:02\n"
      "VLAN10\tpc01.example\t192.0.2.11\t020000000001\n"
      "VLAN10\talias.example\t192.0.2.11\t02:00:00:00:00:01\n"
      "VLAN10\tpc01.example\t192.0.2.12\t02:00:00:00:00:03\n"
      "VLAN20\tpc02.example\t192.0.2.10\t02:00:00:00:00:02\n"
      "VLAN10\t\t192.0.2.10\t02:00:00:00:00:04\n"
      "VLAN10\tpc03\t192.0.2.13\t01:00:00:00:00:01\n"
      "\tpc01.example\t192.0.2.10\t02:00:00:00:00:01");
  const auto out=Suggestions("table-network-identity",input);
  ASSERT_EQ(out.size(),6);
  EXPECT_TRUE(out[0].contains("入力 10行 / 複数対応 7グループ・7行 / 同一対応反復 1グループ・2行 / 確認保留 3行"));
  EXPECT_TRUE(out[0].contains("IPv4→複数MAC：1グループ"));
  EXPECT_TRUE(out[0].contains("IPv4→複数ホスト名：2グループ"));
  EXPECT_TRUE(out[0].contains("MAC→複数IPv4：1グループ"));
  EXPECT_TRUE(out[0].contains("MAC→複数ホスト名：1グループ"));
  EXPECT_TRUE(out[0].contains("ホスト名→複数IPv4：1グループ"));
  EXPECT_TRUE(out[0].contains("ホスト名→複数MAC：1グループ"));
  EXPECT_TRUE(out[1].contains("PC01.EXAMPLE.\t192.0.2.10\t02-00-00-00-00-01\tpc01.example\t192.0.2.10\t02:00:00:00:00:01"));
  EXPECT_TRUE(out[1].contains("7\tVLAN20\tpc02.example\t192.0.2.10\t02:00:00:00:00:02\tpc02.example\t192.0.2.10\t02:00:00:00:00:02\t提示範囲に複数対応なし"));
  EXPECT_TRUE(out[2].contains("VLAN10\tIPv4→複数MAC\t192.0.2.10\t3\t4"));
  EXPECT_FALSE(out[2].contains("VLAN20"));
  EXPECT_TRUE(out[3].contains("8\tVLAN10\t\t192.0.2.10\t02:00:00:00:00:04\t02:00:00:00:00:04"));
  EXPECT_FALSE(out[3].contains("VLAN20"));
  EXPECT_TRUE(out[4].contains("R1\t1\tVLAN10\tPC01.EXAMPLE."));
  EXPECT_TRUE(out[4].contains("R1\t2\tVLAN10\tpc01.example"));
  EXPECT_FALSE(out[4].contains("VLAN20"));
  EXPECT_TRUE(out[5].contains("ホスト名空欄"));
  EXPECT_TRUE(out[5].contains("MAC形式対象外または端末アドレス対象外"));
  EXPECT_TRUE(out[5].contains("セグメント空欄"));
  EXPECT_TRUE(AssistantTaskMatches("table-network-identity","端末対応","DHCP MAC セグメント",1));
}
TEST(DraftTest, NetworkIdentityStrictNormalizationAndUnsafeInput) {
  using namespace structured_notes;
  EXPECT_EQ(NormalizeInventoryHost("HOST-001.Example."),"host-001.example");
  EXPECT_EQ(NormalizeInventoryHost("001"),"001");
  EXPECT_FALSE(NormalizeInventoryHost("a..b"));
  EXPECT_FALSE(NormalizeInventoryHost("a-.b"));
  EXPECT_FALSE(NormalizeInventoryHost("a_01"));
  EXPECT_FALSE(NormalizeInventoryHost("192.0.2.1"));
  EXPECT_FALSE(NormalizeInventoryHost("HOST "));
  EXPECT_FALSE(NormalizeInventoryHost("ホスト"));
  EXPECT_EQ(NormalizeInventoryIpv4("192.0.2.1"),"192.0.2.1");
  EXPECT_FALSE(NormalizeInventoryIpv4("192.0.002.1"));
  EXPECT_FALSE(NormalizeInventoryIpv4("127.0.0.1"));
  EXPECT_FALSE(NormalizeInventoryIpv4("224.0.0.1"));
  EXPECT_FALSE(NormalizeInventoryIpv4("0.0.0.0"));
  EXPECT_FALSE(NormalizeInventoryIpv4("255.255.255.255"));
  for(const auto& mac:{"02:ab:cd:ef:00:12","02-AB-CD-EF-00-12","02ab.cdef.0012","02abcdef0012"})
    EXPECT_EQ(NormalizeInventoryMac(mac),"02:AB:CD:EF:00:12");
  EXPECT_FALSE(NormalizeInventoryMac("02:ab-cd:ef:00:12"));
  EXPECT_FALSE(NormalizeInventoryMac("01:00:5e:00:00:01"));
  EXPECT_FALSE(NormalizeInventoryMac("FF:FF:FF:FF:FF:FF"));
  EXPECT_FALSE(NormalizeInventoryMac("000000000000"));
  EXPECT_FALSE(NormalizeInventoryMac("02000000ZZ01"));
  const QString h=QStringLiteral("セグメント\tホスト名\tIPv4\tMAC\n");
  EXPECT_TRUE(Suggestions("table-network-identity",h+QStringLiteral("＝1\tPC\t192.0.2.1\t020000000001")).isEmpty());
  EXPECT_TRUE(Suggestions("table-network-identity",h+QStringLiteral("A\tPC\t192.0.2.1\t020000000001\t追加")).isEmpty());
  EXPECT_TRUE(Suggestions("table-network-identity",QStringLiteral("セグメント\tIP\tMAC\nA\t192.0.2.1\t020000000001")).isEmpty());
  const auto clean=Suggestions("table-network-identity",h+QStringLiteral("A\tPC\t192.0.2.1\t020000000001\na\tpc\t192.0.2.1\t020000000002"));
  ASSERT_EQ(clean.size(),6);
  EXPECT_TRUE(clean[0].contains("複数対応 0グループ・0行"));
  const auto partial=Suggestions("table-network-identity",h+QStringLiteral("A\tPC\t\t020000000001\nA\tpc\t\t020000000002"));
  ASSERT_EQ(partial.size(),6);
  EXPECT_TRUE(partial[0].contains("複数対応 1グループ・2行"));
  EXPECT_TRUE(partial[0].contains("確認保留 2行"));
}

TEST(DraftTest, CapacityReviewMixedUnitsAndPartialRecords) {
  const QString header=QStringLiteral("対象\t前回使用量\t今回使用量\t総容量\n");
  const QString data=header+QStringLiteral(
      "NAS-A\t787.69 GB\t12.177 TB\t20 TB\n"
      "NAS-B\t1 TiB\t1024 GiB\t2 TiB\n"
      "NAS-C\t1 TB\t1.1 TB\t1 TB\n"
      "NAS-D\t100 GB\t99 GB\t\n"
      "NAS-E\t\t0 B\t1 GB\n"
      "NAS-F\t10 GB\t12\t20 GB\n"
      "NAS-G\t1.1 GiB\t2 GiB\t4 GiB\n"
      "NAS-H\t1 B\t2 B\t0 B\n"
      "NAS-I\t1 GB\t2 GB\t3 GB\n"
      "NAS-I\t1 GB\t2 GB\t3 GB");
  const auto out=Suggestions("table-capacity-review",data);
  ASSERT_EQ(out.size(),5);
  EXPECT_TRUE(out[0].contains("入力 10行"));
  EXPECT_TRUE(out[0].contains("前回・今回比較可能 6行"));
  EXPECT_TRUE(out[0].contains("今回容量判定可能 5行"));
  EXPECT_TRUE(out[0].contains("容量超過 1行"));
  EXPECT_TRUE(out[0].contains("バイト端数丸め 1行"));
  EXPECT_TRUE(out[1].contains("変化なし 0 B\t1099511627776 B\t50.00%"));
  EXPECT_TRUE(out[1].contains("増加 100000000000 B\t超過 100000000000 B\t\t容量超過"));
  EXPECT_TRUE(out[1].contains("減少 1000000000 B\t\t\t容量判定保留"));
  EXPECT_TRUE(out[1].contains("1181116006 B（換算丸め）"));
  EXPECT_TRUE(out[1].contains("0.00%"));
  EXPECT_TRUE(out[1].contains("対象名重複"));
  EXPECT_TRUE(out[2].contains("NAS-D"));
  EXPECT_FALSE(out[2].contains("NAS-I"));
  EXPECT_TRUE(out[3].contains("NAS-C"));
  EXPECT_FALSE(out[3].contains("NAS-A"));
  EXPECT_TRUE(out[4].contains("NAS-F\t10 GB\t12\t20 GB"));
  EXPECT_TRUE(out[4].contains("今回形式対象外"));
  EXPECT_TRUE(out[4].contains("総容量ゼロ"));
  EXPECT_TRUE(AssistantTaskMatches("table-capacity-review","容量確認","NAS GiB 増減",1));
}
TEST(DraftTest, CapacityReviewByteBoundariesAndSpreadsheetSafety) {
  using namespace structured_notes;
  const auto max=ParseCapacityBytes("9223372036854775807 B");
  ASSERT_TRUE(max); EXPECT_EQ(max->bytes,9223372036854775807ULL);
  EXPECT_FALSE(ParseCapacityBytes("9223372036854775808 B"));
  EXPECT_FALSE(ParseCapacityBytes("9223372036854775 PB"));
  EXPECT_FALSE(ParseCapacityBytes("1000"));
  EXPECT_FALSE(ParseCapacityBytes("1.0001 GB"));
  EXPECT_FALSE(ParseCapacityBytes("1 Gb"));
  EXPECT_FALSE(ParseCapacityBytes("1..1 GB"));
  EXPECT_FALSE(ParseCapacityBytes("1,000 GB"));
  EXPECT_FALSE(ParseCapacityBytes("1  GB"));
  EXPECT_FALSE(ParseCapacityBytes("1 GB "));
  const auto round=ParseCapacityBytes("0.5 B");ASSERT_TRUE(round);
  EXPECT_EQ(round->bytes,1);EXPECT_TRUE(round->rounded);
  EXPECT_EQ(CapacityPercent(1,3),"33.33%");
  EXPECT_EQ(CapacityPercent(2,3),"66.66%");
  EXPECT_EQ(CapacityPercent(9223372036854775806ULL,9223372036854775807ULL),"99.99%");
  EXPECT_EQ(CapacityPercent(9223372036854775807ULL,9223372036854775807ULL),"100.00%");
  EXPECT_EQ(CapacityPercent(0,9223372036854775807ULL),"0.00%");
  EXPECT_TRUE(CapacityPercent(1,0).empty());
  EXPECT_TRUE(CapacityPercent(2,1).empty());
  const QString header=QStringLiteral("対象\t前回使用量\t今回使用量\t総容量\n");
  EXPECT_TRUE(Suggestions("table-capacity-review",header+QStringLiteral("＝1\t1 B\t1 B\t2 B")).isEmpty());
  EXPECT_TRUE(Suggestions("table-capacity-review",header+QStringLiteral("NAS\t1 B\t1 B\t2 B\t追加")).isEmpty());
  EXPECT_TRUE(Suggestions("table-capacity-review",header+QStringLiteral("NAS\t1 B\n")).isEmpty());
  EXPECT_TRUE(Suggestions("table-capacity-review",QStringLiteral("対象\t前回\t今回\t総容量\nNAS\t1 B\t2 B\t3 B")).isEmpty());
  EXPECT_EQ(Suggestions("table-capacity-review",header+QStringLiteral("NAS\t1 B\t2 B\t3 B")).size(),5);
}

TEST(DraftTest, TaskDependenciesIdentifyReadyWaitCycleAndTransitiveConflicts) {
 const auto input=QStringLiteral(
 "ID\t作業\t担当\t状態\t前提ID\t期限\n"
 "001\t作業A\t田中\t完了\tなし\t12/28\n"
 "01\t作業別\t田中\t未着手\tなし\t\n"
 "B\t確認\t佐藤\t未着手\t001\t12/29\n"
 "C\t照合\t佐藤\t未着手\t001,01\t\n"
 "D\t集計\t佐藤\t未着手\tC\t\n"
 "E\t報告\t佐藤\t完了\tC\t\n"
 "F\t後続報告\t佐藤\t未着手\tE\t\n"
 "G\t確認中\t田中\t進行中\t001\t\n"
 "H\t保留理由確認\t田中\t保留\tなし\t\n"
 "X\t循環X\t田中\t未着手\tY\t\n"
 "Y\t循環Y\t田中\t未着手\tX\t\n"
 "Z\t循環後続\t田中\t未着手\tX\t\n"
 "U\t不明前提\t田中\t未着手\tMISSING\t\n"
 "Q\t後続不明\t田中\t未着手\tU\t\n"
 "dup\t重複1\t田中\t完了\tなし\t\n"
 "dup\t重複2\t田中\t未着手\tなし\t\n"
 "R\t重複参照\t田中\t未着手\tdup\t\n"
 "V\t前提不明\t田中\t未着手\t\t\n"
 "W\t状態不明\t田中\t確認中\t001\t\n"
 "WW\t記録不明後続\t田中\t未着手\tW\t\n"
 "S\t自己循環\t田中\t未着手\tS\t\n"
 "\t未記入ID\t田中\t未着手\tなし\t\n"
 "K\t前提二重指定\t田中\t未着手\t001,001\t\n"
 "N\t前提不正\t田中\t未着手\t001,=9\t\n"
 "O\t担当未記入\t\t未着手\tなし\t\n"
 "T\t状態未記入\t田中\t\tなし\t\n"
 "T2\t未記入後続\t田中\t未着手\tT\t\n"
 "M\t\t田中\t未着手\t001\t");
 const auto r=Suggestions("task-dependencies",input);ASSERT_EQ(r.size(),7);
 EXPECT_TRUE(r[0].contains("作業前提の入力記録：28行\n前提条件充足 3行\n進行中記載 1行\n完了記載 1行\n前提待ち 2行\n保留記載 1行\n構造保留 13行\n記録保留 6行\n記録矛盾 1行"));
 EXPECT_TRUE(r[0].contains("循環の構成行 3行 / 担当未記入 1行"));
 EXPECT_TRUE(r[0].contains("依存段階の最大 4"));
 EXPECT_EQ(r[1].count(QChar('\n')),28);EXPECT_EQ(r[2].count(QChar('\n')),3);
 EXPECT_EQ(r[3].count(QChar('\n')),23);EXPECT_EQ(r[5].count(QChar('\n')),15);
 EXPECT_TRUE(r[1].contains("4\t前提待ち\t2\t2\t2\t未完了前提元行 2\tC"));
 EXPECT_TRUE(r[1].contains("5\t前提待ち\t3\t1\t2,4\t未完了前提元行 2,4\tD"));
 EXPECT_TRUE(r[1].contains("6\t記録矛盾\t3\t1\t2,4"));
 EXPECT_TRUE(r[1].contains("7\t記録保留\t4\t1\t2,4\t記録矛盾の前提元行 6"));
 EXPECT_TRUE(r[1].contains("12\t構造保留\t\t1"));
 EXPECT_TRUE(r[1].contains("14\t構造保留\t\t1"));
 EXPECT_TRUE(r[2].contains("\t01\t作業別"));EXPECT_TRUE(r[2].contains("\tB\t確認"));
 EXPECT_TRUE(r[2].contains("\tO\t担当未記入\t\t未着手\tなし"));
 EXPECT_FALSE(r[2].contains("\tC\t照合"));
 EXPECT_TRUE(r[4].contains("17\tR\t1\tdup\t前提ID重複\t15,16"));
 EXPECT_TRUE(r[4].contains("23\tK\t2\t001\t前提ID重複指定"));
 EXPECT_TRUE(r[4].contains("24\tN\t2\t\t前提ID形式不正"));
 EXPECT_FALSE(r[4].contains("\t=9\t"));
 EXPECT_TRUE(r[6].contains("1\t001\t完了記載\t7\t3,4,8,19,23,24,28\t11\t3,4,5,6,7,8,19,20,23,24,28"));
 EXPECT_TRUE(r[6].contains("10\tX\t構造保留\t2\t11,12\t2\t11,12"));
 EXPECT_TRUE(IsLocalRule("task-dependencies"));
 EXPECT_TRUE(AssistantTaskMatches("task-dependencies","作業","依存関係 循環",6));
 auto tpl=structured_notes::StructuredMemoTemplate("task-dependencies");ASSERT_TRUE(tpl);
 EXPECT_EQ(*tpl,"ID\t作業\t担当\t状態\t前提ID\n");
}
TEST(DraftTest, TaskDependenciesPreserveColumnOrderAndRefuseUnsafeOrUnclearShape) {
 const auto input=QStringLiteral("作業\t前提ID\tID\t状態\t担当\n確認\t001\tA\t未着手\t佐藤\n準備\tなし\t001\t完了\t田中");
 const auto r=Suggestions("task-dependencies",input);ASSERT_EQ(r.size(),7);
 EXPECT_TRUE(r[2].contains("1\t前提条件充足\t2\t1\t\t\t確認\t001\tA\t未着手\t佐藤"));
 EXPECT_TRUE(r[5].indexOf("2\t完了記載")<r[5].indexOf("1\t前提条件充足"));
 EXPECT_TRUE(r[4].contains("1\tA\t1\t001\t一意照合\t2\t完了\t完了記載"));
 for(const auto& bad:{QString(input).replace("前提ID","前提"),
    QString(input).replace("作業\t前提ID","ID\t前提ID"),
    QString(input).replace("確認\t","＝1\t"),
    QString(input).replace("確認\t","\"確認\t"),
    QString(input).replace("佐藤","password"),
    QString(input).replace("佐藤","https://example.invalid"),
    QString(input).replace("佐藤\n","\n不足\n"),
    QString(input).replace("担当\n","元データ行\n"),
    QString(input).replace("確認\t001\t","確認\t001,002,003,004,005,006,007,008,009,010,011,012,013\t"),
    QString("ID\t作業\t担当\t状態\t前提ID\n")})
  EXPECT_TRUE(Suggestions("task-dependencies",bad).isEmpty())<<bad.toStdString();
 const auto only=Suggestions("task-dependencies",QStringLiteral("ID\t作業\t担当\t状態\t前提ID\n1\t確認\t担当\t完了\tなし"));
 ASSERT_EQ(only.size(),7);EXPECT_EQ(only[2].count(QChar('\n')),0);
 EXPECT_EQ(only[4].count(QChar('\n')),0);
}
TEST(DraftTest, EvidenceValueComparisonMapsDifferentColumnsAndPreservesBlanks) {
 const auto input=QStringLiteral("【対象表】\nキー列：ID\nID\t期待OS\t期待状態\n001\t22\t有効\n01\t22\t有効\n002\t\t無効\n003\t22\t無効\n003\t21\t無効\n\t22\t有効\n004\t23\t有効\n005\t\t\n【資料：台帳】\nキー列：端末\n比較列：期待OS\tOS\nOS\t端末\n22\t001\n21\t01\n22\t002\n22\t003\n23\t004\n24\t004\n\t005\n20\t999\n22\t\n【資料：設定】\nキー列:Name\n比較列:期待状態\tState\nName\tState\n001\t有効\n01\t有効\n002\t\n003\t無効\n004\t無効\n005\t");
 const auto r=Suggestions("table-evidence-values",input);ASSERT_EQ(r.size(),6);
 EXPECT_TRUE(r[0].contains("対象 8行 / 資料 2件 / 比較指定 2項目"));
 EXPECT_TRUE(r[0].contains("全項目一致 1行 / 不一致のみ 1行 / 保留のみ 5行 / 不一致と保留 1行"));
 EXPECT_TRUE(r[0].contains("比較件数（対象行×比較指定） 16件\n一致 3件\n不一致 2件\n期待値空欄 1件\n実績値空欄 1件\n双方空欄 2件\n対象キー保留 6件\n資料なし 0件\n資料キー重複保留 1件"));
 EXPECT_TRUE(r[1].contains("1\t台帳\t1\t期待OS\tOS\t22\t22\t一致\t001"));
 EXPECT_TRUE(r[1].contains("2\t台帳\t2\t期待OS\tOS\t22\t21\t不一致\t01"));
 EXPECT_TRUE(r[1].contains("3\t台帳\t3\t期待OS\tOS\t\t22\t期待値空欄\t002"));
 EXPECT_TRUE(r[1].contains("3\t設定\t3\t期待状態\tState\t無効\t\t実績値空欄\t002"));
 EXPECT_TRUE(r[1].contains("7\t台帳\t5,6\t期待OS\tOS\t23\t\t資料キー重複保留\t004"));
 EXPECT_TRUE(r[1].contains("8\t設定\t6\t期待状態\tState\t\t\t双方空欄\t005"));
 EXPECT_EQ(r[1].count(QChar('\n')),16);EXPECT_EQ(r[2].count(QChar('\n')),13);
 EXPECT_TRUE(r[4].contains("7\t一意\t不一致・保留あり\t2\t0\t1\t1\t004"));
 EXPECT_TRUE(r[3].contains("台帳\t期待OS\tOS\t8\t1\t1\t1\t0\t1\t3\t0\t1"));
 EXPECT_TRUE(r[3].contains("設定\t期待状態\tState\t8\t2\t1\t0\t1\t1\t3\t0\t0"));
 EXPECT_TRUE(r[5].contains("台帳\t8\t一意\t対象なし\t\t999"));
 EXPECT_TRUE(r[5].contains("台帳\t9\t空欄\t判定保留\t\t"));
 EXPECT_TRUE(r[5].contains("台帳\t4\t一意\t対象重複保留\t4,5\t003"));
 EXPECT_TRUE(IsLocalRule("table-evidence-values"));
 EXPECT_TRUE(AssistantTaskMatches("table-evidence-values","複数資料の照合","期待値 実績値",1));
 auto tpl=structured_notes::StructuredMemoTemplate("table-evidence-values");ASSERT_TRUE(tpl);
 EXPECT_EQ(*tpl,"【対象表】\nキー列：\n【資料：】\nキー列：\n比較列：\t\n【資料：】\nキー列：\n比較列：\t\n");
}
TEST(DraftTest, EvidenceValueComparisonRequiresExplicitMappingsAndExactValues) {
 const auto input=QStringLiteral("【対象表】\nキー列：ID\nID\t版\t状態\n001\t01\tOK\n【資料：A】\nキー列：PC\n比較列：版\tVersion\n比較列：状態\tState\nPC\tState\tVersion\n001\tOK\t1\n【資料：B】\nキー列：No\n比較列：状態\t値\nNo\t値");
 const auto r=Suggestions("table-evidence-values",input);ASSERT_EQ(r.size(),6);
 EXPECT_TRUE(r[1].contains("版\tVersion\t01\t1\t不一致\t001"));
 EXPECT_TRUE(r[1].contains("1\tB\t\t状態\t値\tOK\t\t資料なし\t001"));
 EXPECT_TRUE(r[4].contains("1\t一意\t不一致・保留あり\t3\t1\t1\t1\t001"));
 for(const auto& bad:{QString(input).replace("比較列：状態\t値\n",""),
    QString(input).replace("比較列：版\tVersion","比較列：不明\tVersion"),
    QString(input).replace("比較列：版\tVersion","比較列：版\tMissing"),
    QString(input).replace("比較列：版\tVersion","比較列：ID\tVersion"),
    QString(input).replace("比較列：版\tVersion","比較列：版\tPC"),
    QString(input).replace("比較列：版\tVersion","比較列：版\tVersion\n比較列：版\tVersion"),
    QString(input).replace("比較列：版\tVersion","比較列：版\tVersion\t余分"),
    QString(input).replace("001\tOK\t1","001\tOK\t＝1+1"),
    QString(input).replace("【資料：B】","【資料：﹦1+1】"),
    QString(input).replace("001\tOK\t1","001\tOK\t\"1\"")})
  EXPECT_TRUE(Suggestions("table-evidence-values",bad).isEmpty())<<bad.toStdString();
}
TEST(DraftTest, EvidenceCoverageDifferentSchemasAndExactKeyTuples) {
 const auto input=QStringLiteral("【対象表】\nキー列：ID\t拠点\nID\t拠点\t担当\n001\tA\t甲\n01\tA\t乙\n002\tA\t丙\n003\tA\t重複1\n003\tA\t重複2\n\tB\t空欄\n004\tB\t丁\n【資料：端末台帳】\nキー列：端末番号\t場所\n場所\t端末番号\tOS\nA\t001\t22\nA\t01\t21\nA\t002\t22\nA\t002\t23\nA\t003\t22\nB\t999\t20\nB\t\t22\n【資料：更新台帳】\nキー列:Computer\tSite\n結果\tComputer\tSite\nOK\t001\tA\nNG\t002\tA\nOK\t004\tB");
 const auto r=Suggestions("table-evidence-coverage",input);
 ASSERT_EQ(r.size(),6);
 EXPECT_TRUE(r[0].contains("対象 7行 / 一意 4行 / 対象キー空欄 1行 / 対象キー重複保留 2行"));
 EXPECT_TRUE(r[0].contains("全資料一致 1行 / 一意だが未一致あり 3行 / 資料 2件"));
 EXPECT_TRUE(r[1].contains("1\t一意\t全資料一致\t001\tA\t甲\t一致\t1\t一致\t1"));
 EXPECT_TRUE(r[1].contains("2\t一意\t未一致あり\t01\tA\t乙\t一致\t2\t資料なし\t"));
 EXPECT_TRUE(r[1].contains("3\t一意\t未一致あり\t002\tA\t丙\t資料重複保留\t3,4\t一致\t2"));
 EXPECT_TRUE(r[1].contains("4\t重複保留\t対象保留\t003\tA\t重複1\t対象保留\t\t対象保留\t"));
 EXPECT_TRUE(r[1].contains("6\t空欄\t対象保留\t\tB\t空欄"));
 EXPECT_TRUE(r[1].contains("7\t一意\t未一致あり\t004\tB\t丁\t資料なし\t\t一致\t3"));
 EXPECT_EQ(r[1].count(QChar('\n')),7);EXPECT_EQ(r[2].count(QChar('\n')),6);
 EXPECT_TRUE(r[3].contains("端末台帳\t7\t4\t2\t1\t1\t1\t2\t1\t1"));
 EXPECT_TRUE(r[3].contains("更新台帳\t3\t4\t3\t1\t0\t0\t0\t0\t0"));
 EXPECT_EQ(r[4].count(QChar('\n')),10);EXPECT_EQ(r[5].count(QChar('\n')),5);
 EXPECT_TRUE(r[5].contains("端末台帳\t5\t一意\t対象重複保留\t4,5\t003\tA"));
 EXPECT_TRUE(r[5].contains("端末台帳\t6\t一意\t対象なし\t\t999\tB"));
 EXPECT_TRUE(r[5].contains("端末台帳\t7\t空欄\t判定保留\t\t\tB"));
 EXPECT_TRUE(IsLocalRule("table-evidence-coverage"));
 EXPECT_TRUE(AssistantTaskMatches("table-evidence-coverage","資料の照合","複数資料 証跡",1));
 auto tpl=structured_notes::StructuredMemoTemplate("table-evidence-coverage");ASSERT_TRUE(tpl);
 EXPECT_EQ(*tpl,"【対象表】\nキー列：\n【資料：】\nキー列：\n【資料：】\nキー列：\n");
}
TEST(DraftTest, EvidenceCoverageEmptySourcesSafetyAndDifferentKeyCounts) {
 const auto input=QStringLiteral("【対象表】\nキー列：ID\nID\n001\n【資料：A】\nキー列：PC\nPC\n【資料：B】\nキー列：No\nNo\n01");
 const auto r=Suggestions("table-evidence-coverage",input);ASSERT_EQ(r.size(),6);
 EXPECT_TRUE(r[1].contains("001\t資料なし\t\t資料なし\t"));
 EXPECT_TRUE(r[3].contains("A\t0\t1\t0\t1\t0\t0\t0\t0\t0"));
 EXPECT_TRUE(r[5].contains("B\t1\t一意\t対象なし\t\t01"));
 auto empty=Suggestions("table-evidence-coverage",QString(input).replace("\n001\n","\n"));
 ASSERT_EQ(empty.size(),6);EXPECT_TRUE(empty[0].contains("対象 0行"));
 for(const auto& bad:{QString(input).replace("【資料：B】","【資料：A】"),
    QString(input).replace("【資料：B】","【資料：】"),
    QString(input).replace("【資料：B】","【資料：﹦1+1】"),
    QString(input).replace("【資料：B】","【資料：名\t称】"),
    QString(input).replace("【資料：B】","【資料：対象表】"),
    QString(input).replace("キー列：PC","キー列：不明"),
    QString(input).replace("キー列：PC","キー列：PC\tPC"),
    QString(input).replace("キー列：PC\nPC","キー列：PC\tSite\nPC\tSite"),
    QString(input).replace("\n01","\n＝1+1"),
    QString(input).replace("\n01","\npassword"),
    QString(input).replace("\n01","\n\"01\""),
    QString(input).replace("\n01","\n01\t余分"),
    QString(input).section("\n【資料：B】",0,0),
    QString(input).replace("【対象表】","【資料：対象表】"),
    QString(input).replace("\nID\n001","\nID\tID\n001\t001")})
  EXPECT_TRUE(Suggestions("table-evidence-coverage",bad).isEmpty())<<bad.toStdString();
 // Up to four independent exports; a fifth is rejected.
 auto four=input+QStringLiteral("\n【資料：C】\nキー列：N\nN\n001\n【資料：D】\nキー列：Host\nHost\n001");
 auto four_result=Suggestions("table-evidence-coverage",four);ASSERT_EQ(four_result.size(),6);
 EXPECT_TRUE(four_result[0].contains("資料 4件"));
 EXPECT_TRUE(Suggestions("table-evidence-coverage",four+QStringLiteral("\n【資料：E】\nキー列：N\nN")).isEmpty());
}
TEST(DraftTest, MultiSnapshotTraceThreePointsWithDuplicatesAndMissing) {
 const auto input=QStringLiteral("キー列：ID\t拠点\n追跡列：状態\t版\n【時点：朝】\nID\t拠点\t状態\t版\t備考\n001\tA\t未対応\t01\tx\n01\tA\t\t2\ty\n002\tA\tNG\t1\tz\n003\tA\tOK\t1\ta\n003\tA\tNG\t1\tb\n\tA\tOK\t1\t保留\n【時点：昼】\nID\t拠点\t状態\t版\t備考\n001\tA\t完了\t01\t変更\n01\tA\t\t2\ty\n002\tB\tNG\t1\tx\n003\tA\tOK\t1\t一意\n【時点：晩】\nID\t拠点\t状態\t版\t備考\n001\tA\t完了\t01\t備考だけ違う\n002\tA\tNG\t1\t再記録\n003\tA\tOK\t1\tx\n003\tA\tOK\t1\tx\n004\tB\t\t3\t新しい行");
 const auto r=Suggestions("table-snapshot-history",input);ASSERT_EQ(r.size(),7);
 EXPECT_TRUE(r[0].contains("時点 3件 / 元行 15行 / 一意参照できる元行 10行 / 保留元行 5行 / 全時点の異なる非空キー 6件"));
 EXPECT_TRUE(r[0].contains("時点×キーの未収録 6件 / 重複保留 2件"));
 EXPECT_TRUE(r[1].contains("001\tA\t一意\t未対応\t01\t一意\t完了\t01\t一意\t完了\t01"));
 EXPECT_TRUE(r[1].contains("01\tA\t一意\t\t2\t一意\t\t2\t未収録\t\t"));
 EXPECT_TRUE(r[1].contains("003\tA\t重複保留\t\t\t一意\tOK\t1\t重複保留\t\t"));
 EXPECT_TRUE(r[2].contains("001\tA\t朝\t昼\t追跡値変化\t未対応\t完了\t01\t01"));
 EXPECT_TRUE(r[3].contains("001\tA\t昼\t晩\t追跡値一致\t完了\t完了\t01\t01"));
 EXPECT_TRUE(r[3].contains("002\tA\t昼\t晩\t今回収録\t\tNG\t\t1"));
 EXPECT_TRUE(r[3].contains("01\tA\t昼\t晩\t今回未収録\t\t\t2\t"));
 EXPECT_TRUE(r[3].contains("003\tA\t昼\t晩\t判定保留\tOK\t\t1\t"));
 EXPECT_EQ(r[4].count(QChar('\n')),15);EXPECT_EQ(r[5].count(QChar('\n')),5);
 EXPECT_TRUE(r[5].contains("朝\t6\tキー空欄\t\tA\tOK\t1\t保留"));
 EXPECT_TRUE(r[6].contains("朝\t6\t3\t2\t1\t3\n昼\t4\t4\t0\t0\t4\n晩\t5\t3\t2\t0\t3"));
 EXPECT_TRUE(IsLocalRule("table-snapshot-history"));
 EXPECT_TRUE(AssistantTaskMatches("table-snapshot-history","台帳履歴","複数時点 経過",1));
 auto tpl=structured_notes::StructuredMemoTemplate("table-snapshot-history");ASSERT_TRUE(tpl);
 EXPECT_EQ(*tpl,"キー列：\n追跡列：\n【時点：】\n【時点：】\n【時点：】\n");
}
TEST(DraftTest, MultiSnapshotHandlesExplicitEmptyAndRejectsAmbiguity) {
 const auto input=QStringLiteral("キー列:ID\n追跡列:状態\n【時点：A】\nID\t状態\n001\t\n【時点：B】\nID\t状態\n【時点：C】\nID\t状態\n01\tOK");
 const auto r=Suggestions("table-snapshot-history",input);ASSERT_EQ(r.size(),7);
 EXPECT_TRUE(r[1].contains("001\t一意\t\t未収録\t\t未収録\t"));
 EXPECT_TRUE(r[1].contains("01\t未収録\t\t未収録\t\t一意\tOK"));
 EXPECT_TRUE(r[6].contains("B\t0\t0\t0\t0\t0"));
 const auto all_empty=Suggestions("table-snapshot-history",QStringLiteral("キー列：ID\n追跡列：状態\n【時点：A】\nID\t状態\n【時点：B】\nID\t状態\n【時点：C】\nID\t状態"));
 ASSERT_EQ(all_empty.size(),7);EXPECT_TRUE(all_empty[0].contains("元行 0行"));
 for(const auto& bad:{QString(input).replace("【時点：C】","【時点：A】"),QString(input).replace("キー列:ID","キー列:不明"),
    QString(input).replace("追跡列:状態","追跡列:ID"),QString(input).replace("追跡列:状態","追跡列:状態\t状態"),
    QString(input).replace("ID\t状態\n01\tOK","状態\tID\nOK\t01"),QString(input).replace("01\tOK","01\t＝1+1"),
    QString(input).replace("01\tOK","01\tpassword"),QString(input).replace("01\tOK","01\t\"OK\""),
    QString(input).replace("【時点：B】\nID\t状態\n",""),QString(input).replace("【時点：B】","【時点：】"),QString(input).replace("【時点：B】","【時点：﹦1+1】")})
   EXPECT_TRUE(Suggestions("table-snapshot-history",bad).isEmpty())<<bad.toStdString();
}
TEST(DraftTest, TableIpv4RangesPreserveExactRowsAndAllOverlaps) {
  const auto input=QStringLiteral("IP列：IP\n範囲：本社\t192.0.2.0/24\n範囲：一部\t192.0.2.128/25\n範囲：個別\t198.51.100.5/32\n【表】\nID\tIP\n001\t192.0.2.0\n002\t192.0.2.127\n003\t192.0.2.128\n004\t192.0.2.255\n005\t198.51.100.5\n006\t198.51.100.6\n007\t\n008\t192.0.02.1\n009\t256.0.0.1\n003\t192.0.2.128");
  const auto r=Suggestions("table-ipv4-ranges",input);ASSERT_EQ(r.size(),7);
  EXPECT_TRUE(r[0].contains("入力 10行 / 単一範囲 3行 / 複数範囲 3行 / 範囲外 1行 / 判定保留 3行"));
  EXPECT_EQ(r[1],QStringLiteral("ID\tIP\n001\t192.0.2.0\n002\t192.0.2.127\n005\t198.51.100.5"));
  EXPECT_EQ(r[2],QStringLiteral("ID\tIP\n003\t192.0.2.128\n004\t192.0.2.255\n003\t192.0.2.128"));
  EXPECT_EQ(r[3],QStringLiteral("ID\tIP\n006\t198.51.100.6"));
  EXPECT_EQ(r[4],QStringLiteral("ID\tIP\n007\t\n008\t192.0.02.1\n009\t256.0.0.1"));
  EXPECT_TRUE(r[5].contains("3\t192.0.2.128\t複数\t1\t本社\t192.0.2.0/24\n3\t192.0.2.128\t複数\t2\t一部\t192.0.2.128/25"));
  EXPECT_TRUE(r[5].contains("7\t\t空欄\t\t\t"));
  EXPECT_EQ(r[6],QStringLiteral("範囲番号\t範囲名\tCIDR\t一致行数\n1\t本社\t192.0.2.0/24\t5\n2\t一部\t192.0.2.128/25\t3\n3\t個別\t198.51.100.5/32\t1"));
  EXPECT_TRUE(IsLocalRule("table-ipv4-ranges"));
  EXPECT_TRUE(AssistantTaskMatches("table-ipv4-ranges","IPv4台帳","CIDR セグメント",1));
  auto tpl=structured_notes::StructuredMemoTemplate("table-ipv4-ranges");ASSERT_TRUE(tpl);
  EXPECT_EQ(*tpl,"IP列：\n範囲：\t\n【表】\n");
}
TEST(DraftTest, TableIpv4BoundaryAndRejectsAmbiguousRanges) {
  const auto input=QStringLiteral("IP列:IP\n範囲:全範囲\t0.0.0.0/0\n範囲:終端\t255.255.255.255/32\n範囲:小範囲\t198.51.100.0/31\n【表】\nID\tIP\n01\t0.0.0.0\n02\t255.255.255.255\n03\t198.51.100.0\n04\t198.51.100.1\n05\t198.51.100.2\n06\t192.0.2.1:80\n07\t2001:db8::1\n08\t192.0.2.1/32\n09\t１９２.0.2.1");
  const auto r=Suggestions("table-ipv4-ranges",input);ASSERT_EQ(r.size(),7);
  EXPECT_TRUE(r[0].contains("単一範囲 2行 / 複数範囲 3行 / 範囲外 0行 / 判定保留 4行"));
  EXPECT_TRUE(r[2].contains("03\t198.51.100.0\n04\t198.51.100.1"));
  EXPECT_TRUE(r[6].contains("1\t全範囲\t0.0.0.0/0\t5"));
  for(const auto& bad:{QString(input).replace("0.0.0.0/0","0.0.0.1/0"),QString(input).replace("198.51.100.0/31","198.51.100.1/31"),
    QString(input).replace("0.0.0.0/0","0.0.0.0/33"),QString(input).replace("0.0.0.0/0","0.0.0.0/00"),
    QString(input).replace("0.0.0.0/0","0.0.0.0/0/1"),QString(input).replace("0.0.0.0/0","0.00.0.0/0"),
    QString(input).replace("IP列:IP","IP列:不明"),QString(input).replace("範囲:終端","範囲:全範囲"),
    QString(input).replace("ID\tIP","IP\tIP"),QString(input).replace("01\t0.0.0.0","＝1+1\t0.0.0.0"),
    QString(input).replace("01\t0.0.0.0","01\tpassword")})
    EXPECT_TRUE(Suggestions("table-ipv4-ranges",bad).isEmpty())<<bad.toStdString();
}
TEST(DraftTest, TableSortSelectStableMultiKeyAndOriginalRowMapping) {
  const auto input=QStringLiteral("出力列：ID\t備考\t容量\n並べ替え：日時\t日時\t昇順\n並べ替え：容量\t数値\t降順\n並べ替え：ID\t文字\t昇順\n【表】\n日時\tID\t容量\t備考\n2026-12-21 10:00\t001\t1.25\tA\n2026-12-21 10:00:00\t01\t2.0\tB\n2026/12/21 10:00\t001\t2.000\tC\n2026/12/21 10:00\t001\t2.000\tD\n2026-12-20 23:59:59\t0001\t0\tE\n2026-02-29 00:00\t001\t5\tF\n2026-12-21 10:01\t001\t\tG\n\t001\t1GB\tH\n2026-12-21 10:02:00\t001\t1\t");
  const auto r=Suggestions("table-sort-select",input);ASSERT_EQ(r.size(),6);
  EXPECT_TRUE(r[0].contains("入力 9行 / 並べ替え 6行 / 保留 3行 / 出力 3列"));
  EXPECT_TRUE(r[0].contains("日時分精度を含む有効行 3行"));
  EXPECT_EQ(r[1],QStringLiteral("ID\t備考\t容量\n0001\tE\t0\n001\tC\t2.000\n001\tD\t2.000\n01\tB\t2.0\n001\tA\t1.25\n001\t\t1"));
  EXPECT_TRUE(r[2].contains("2026/12/21 10:00\t001\t2.000\tC\n2026/12/21 10:00\t001\t2.000\tD"));
  EXPECT_EQ(r[4],QStringLiteral("出力データ行\t元データ行\n1\t5\n2\t3\n3\t4\n4\t2\n5\t1\n6\t9"));
  EXPECT_EQ(r[3].count(QChar('\n')),3);EXPECT_EQ(r[5].count(QChar('\n')),4);
  EXPECT_TRUE(r[5].contains("6\t1\t日時\t日時形式対象外"));
  EXPECT_TRUE(r[5].contains("7\t2\t容量\t空欄"));
  EXPECT_TRUE(r[5].contains("8\t1\t日時\t空欄\n8\t2\t容量\t数値形式対象外"));
  EXPECT_TRUE(IsLocalRule("table-sort-select"));EXPECT_TRUE(AssistantTaskMatches("table-sort-select","列選択","Excel ソート 日時",1));
  auto tpl=structured_notes::StructuredMemoTemplate("table-sort-select");ASSERT_TRUE(tpl);
  EXPECT_EQ(*tpl,"出力列：\n並べ替え：\t文字\t昇順\n【表】\n");
}
TEST(DraftTest, TableSortSelectTextExactAndUnsafeScopesRejected) {
  const auto input=QStringLiteral("出力列:ID\n並べ替え:ID\t文字\t昇順\n【表】\nID\t備考\n01\tA\n1\tB\n０１\tC\n01 \tD\nA01\tE\na01\tF\n\tG\n01\tH");
  const auto r=Suggestions("table-sort-select",input);ASSERT_EQ(r.size(),6);
  EXPECT_EQ(r[1],QStringLiteral("ID\n01\n01\n01 \n1\nA01\na01\n０１"));
  EXPECT_EQ(r[4],QStringLiteral("出力データ行\t元データ行\n1\t1\n2\t8\n3\t4\n4\t2\n5\t5\n6\t6\n7\t3"));
  EXPECT_TRUE(r[5].contains("7\t1\tID\t空欄"));
  for(const auto& bad:{QString(input).replace("出力列:ID","出力列:ID\tID"),QString(input).replace("出力列:ID","出力列:欠損"),
    QString(input).replace("文字","不明"),QString(input).replace("昇順","不明"),QString(input).replace("【表】","【別表】"),
    QString(input).replace("ID\t備考","ID\tID"),QString(input).replace("01\tA","＝1+1\tA"),
    QString(input).replace("01\tA","01\tpassword"),QString(input).replace("01\tA","01\t\"A\""),
    QString(input).replace("並べ替え:ID\t文字\t昇順","並べ替え:ID\t文字\t昇順\n並べ替え:ID\t数値\t降順")})
    EXPECT_TRUE(Suggestions("table-sort-select",bad).isEmpty())<<bad.toStdString();
  const auto all_held=Suggestions("table-sort-select",QStringLiteral("出力列：ID\n並べ替え：日時\t日時\t降順\n【表】\nID\t日時\n001\t不明"));
  ASSERT_EQ(all_held.size(),6);EXPECT_EQ(all_held[1],QStringLiteral("ID"));EXPECT_TRUE(all_held[5].contains("日時形式対象外"));
}
TEST(DraftTest, TableFilterThreeValuedAndPreservesOriginalRows) {
  const auto input=QStringLiteral("条件結合：すべて\n条件：拠点\t一致\t本社\n条件：状態\t含む\t完了\n条件：容量\t数値以上\t1.25\n【表】\nID\t拠点\t状態\t容量\n001\t本社\t完了\t1.250\n001\t本社\t未対応\t1.25\n01\t本社\t完了\t\n０１\t本社\t完了\t1GB\n1\t辰巳\t完了\t1.25\n002\t本社\t完了\t0\n003\t本社\t不明\t2\n001\t本社\t完了\t1.250");
  const auto result=Suggestions("table-filter",input);
  ASSERT_EQ(result.size(),6);
  EXPECT_TRUE(result[0].contains("入力 8行 / 該当 2行 / 非該当 4行 / 判定保留 2行"));
  EXPECT_EQ(result[1],QStringLiteral("ID\t拠点\t状態\t容量\n001\t本社\t完了\t1.250\n001\t本社\t完了\t1.250"));
  EXPECT_EQ(result[2],QStringLiteral("ID\t拠点\t状態\t容量\n001\t本社\t未対応\t1.25\n1\t辰巳\t完了\t1.25\n002\t本社\t完了\t0\n003\t本社\t不明\t2"));
  EXPECT_EQ(result[3],QStringLiteral("ID\t拠点\t状態\t容量\n01\t本社\t完了\t\n０１\t本社\t完了\t1GB"));
  EXPECT_TRUE(result[4].contains("3\t判定保留\t一致\t一致\t判定保留"));
  EXPECT_TRUE(result[4].contains("5\t不一致\t不一致\t一致\t一致"));
  EXPECT_TRUE(result[5].contains("3\t容量\t数値以上\t1.25\t5\t1\t2"));
  EXPECT_EQ(result[4].count(QChar('\n')),8);
  EXPECT_EQ(result[5].count(QChar('\n')),3);
  EXPECT_TRUE(IsLocalRule("table-filter"));
  EXPECT_TRUE(AssistantTaskMatches("table-filter","行を抽出","Excel フィルター 空欄",1));
  EXPECT_FALSE(AssistantTaskMatches("table-filter","行を抽出","Excel",3));
  auto tpl=structured_notes::StructuredMemoTemplate("table-filter");ASSERT_TRUE(tpl);
  EXPECT_EQ(*tpl,"条件結合：すべて\n条件：\t一致\t\n【表】\n");
}
TEST(DraftTest, TableFilterOrShortCircuitPreservesUnknownAndExactStrings) {
  const auto input=QStringLiteral("条件結合:いずれか\n条件:ID\t一致\t01\n条件:量\t数値未満\t1\n【表】\nID\t量\n01\t\n1\t0\n０１\t1.000\nA01\t1GB\n01 \t\n01\t2\n1\t1");
  const auto result=Suggestions("table-filter",input);
  ASSERT_EQ(result.size(),6);
  EXPECT_TRUE(result[0].contains("入力 7行 / 該当 3行 / 非該当 2行 / 判定保留 2行"));
  EXPECT_EQ(result[1],QStringLiteral("ID\t量\n01\t\n1\t0\n01\t2"));
  EXPECT_EQ(result[2],QStringLiteral("ID\t量\n０１\t1.000\n1\t1"));
  EXPECT_EQ(result[3],QStringLiteral("ID\t量\nA01\t1GB\n01 \t"));
  auto and_input=input;and_input.replace("いずれか","すべて");
  auto and_result=Suggestions("table-filter",and_input);ASSERT_EQ(and_result.size(),6);
  EXPECT_TRUE(and_result[0].contains("入力 7行 / 該当 0行 / 非該当 6行 / 判定保留 1行"));
  const QString text=QStringLiteral("条件結合：すべて\n条件：状態\t入力あり\n条件：状態\t含まない\tNG\n条件：ID\t先頭\tPC-\n条件：ID\t末尾\t01\n条件：状態\t不一致\tok\n【表】\nID\t状態\nPC-01\tOK\nPC-01\tok\nPC-01\tNG\nPC-001\tOK\nPC-01\t\npc-01\tOK");
  const auto r=Suggestions("table-filter",text);ASSERT_EQ(r.size(),6);
  EXPECT_EQ(r[1],QStringLiteral("ID\t状態\nPC-01\tOK\nPC-001\tOK"));
  const auto empty=Suggestions("table-filter",QStringLiteral("条件結合：すべて\n条件：状態\t空欄\n【表】\nID\t状態\n001\t\n002\tOK"));
  ASSERT_EQ(empty.size(),6);EXPECT_EQ(empty[1],QStringLiteral("ID\t状態\n001\t"));
  const auto eq=Suggestions("table-filter",QStringLiteral("条件結合：すべて\n条件：量\t数値一致\t0\n【表】\nID\t量\n001\t0.000\n002\t\n003\t1e0"));
  ASSERT_EQ(eq.size(),6);EXPECT_TRUE(eq[0].contains("該当 1行 / 非該当 0行 / 判定保留 2行"));
}
TEST(DraftTest, TableFilterRejectsAmbiguousScopeAndUnsafeInput) {
  const auto input=QStringLiteral("条件結合：すべて\n条件：ID\t一致\t001\n【表】\nID\t状態\n001\t完了");
  ASSERT_EQ(Suggestions("table-filter",input).size(),6);
  for(const auto& bad: {QString(input).replace("すべて","任意"),QString(input).replace("条件：ID","条件：存在なし"),
    QString(input).replace("一致","正規表現"),QString(input).replace("一致\t001","空欄\t001"),
    QString(input).replace("一致\t001","数値以上\t1,000"),QString(input).replace("【表】","【別表】"),
    QString(input).replace("ID\t状態","ID\tID"),QString(input).replace("完了","＝1+1"),
    QString(input).replace("完了","password"),QString(input).replace("完了","\"quoted\""),
    QString(input).replace("001\t完了","001\textra\t完了"),
    QString(input).replace("条件：ID\t一致\t001","条件：ID\t一致\t001\n条件：ID\t一致\t001")})
    EXPECT_TRUE(Suggestions("table-filter",bad).isEmpty())<<bad.toStdString();
}
TEST(DraftTest, TableDurationUnionPreservesRowsAndReportsOverlap) {
  const auto source=QStringLiteral("分類列：拠点\tID\n開始列：開始\n終了列：終了\n拠点\tID\t開始\t終了\n本社\t001\t2026-12-21 09:57:00\t2026-12-21 10:59:00\n本社\t001\t2026/12/21 10:30\t2026/12/21 11:30\n本社\t001\t2026-12-21 11:30:00\t2026-12-21 12:00:00\n辰巳\t001\t2026-12-21T10:00:00\t2026-12-21T10:15:00\n本社\t01\t2024-02-29 23:50:00\t2024-03-01 00:10:00\n本社\t001\t2026-12-21 12:00:00\t2026-12-21 12:00:00\n本社\t001\t2026-12-21 10:30\t2026-12-21 11:30\n\t001\t2026-12-21 09:00\t2026-12-21 10:00\n本社\t001\t\t2026-12-21 10:00\n本社\t001\t2026-02-29 10:00\t2026-03-01 10:00\n本社\t001\t2026-12-21 17:00\t2026-12-21 16:00");
  const auto result=Suggestions("table-duration",source);
  ASSERT_EQ(result.size(),5);
  EXPECT_TRUE(result[0].contains("入力 11行 / 集計 7行"));
  EXPECT_TRUE(result[0].contains("行別合計 04:07:00 / 全分類の重複除外区間長 02:23:00 / 重複分 01:44:00"));
  EXPECT_TRUE(result[0].contains("分類列空欄 1行 / 開始・終了空欄 1行 / 日時形式対象外 1行 / 終了が開始より前 1行 / 分精度あり 2行"));
  EXPECT_TRUE(result[1].contains("本社\t001\t5\t12720\t03:32:00\t7380\t02:03:00\t5340\t0\t3720\t2\t1,2,3,6,7"));
  EXPECT_TRUE(result[1].contains("本社\t01\t1\t1200\t00:20:00"));
  EXPECT_TRUE(result[2].contains("1\t3720\t01:02:00\t秒まで\t本社\t001"));
  EXPECT_TRUE(result[2].contains("2\t3600\t01:00:00\t分までを含む\t本社\t001"));
  EXPECT_TRUE(result[2].contains("6\t0\t00:00:00\t秒まで\t本社\t001"));
  EXPECT_TRUE(result[3].contains("本社\t001\t2026-12-21 09:57:00\t2026-12-21 12:00:00\t7380\t02:03:00\t1,2,3,7"));
  EXPECT_EQ(result[3].count(QChar('\n')),3);
  EXPECT_EQ(result[4].count(QChar('\n')),4);
  for(auto label:{"分類列空欄","開始・終了空欄","日時形式対象外","終了が開始より前"})
    EXPECT_TRUE(result[4].contains(QString::fromUtf8(label)));
  EXPECT_TRUE(IsLocalRule("table-duration"));
  EXPECT_TRUE(AssistantTaskMatches("table-duration","所要時間","ログ バックアップ 重複",1));
  EXPECT_FALSE(AssistantTaskMatches("table-duration","所要時間","重複",3));
  auto tpl=structured_notes::StructuredMemoTemplate("table-duration");ASSERT_TRUE(tpl);
  EXPECT_EQ(*tpl,"分類列：\n開始列：\n終了列：\n");
}
TEST(DraftTest, TableDurationDateBoundariesAndInputSafety) {
  using structured_notes::ParseTableClock;
  for(auto value:{"2024-02-29 23:59:59","2000/02/29T00:00","2026-12-31 23:59","0001-01-01 00:00:00","9999-12-31 23:59:59"})EXPECT_TRUE(ParseTableClock(value))<<value;
  for(auto value:{"1900-02-29 00:00","2026-02-29 00:00","2026-04-31 00:00","2026-12-21 24:00","2026-12-21 23:60","2026-12-21 23:00:60","2026-12-21 1:00","2026-1-01 01:00","2026/12-21 01:00","2026-12-21 01:00Z","2026-12-21 01:00:00+09:00","2026-12-21 01:00:00.1","0000-01-01 00:00","12/21 01:00"})EXPECT_FALSE(ParseTableClock(value))<<value;
  const auto input=QStringLiteral("分類列：ID\n開始列：A\n終了列：B\nID\tA\tB\n01\t2026-12-31 23:59:59\t2027-01-01 00:00:01\n1\t2026-12-31 23:59:59\t2027-01-01 00:00:01");
  auto result=Suggestions("table-duration",input);ASSERT_EQ(result.size(),5);
  EXPECT_TRUE(result[0].contains("行別合計 00:00:04 / 全分類の重複除外区間長 00:00:02"));
  EXPECT_TRUE(result[1].contains("01\t1\t2\t00:00:02"));
  EXPECT_TRUE(result[1].contains("\n1\t1\t2\t00:00:02"));
  for(auto invalid:{QString(input).replace("終了列：B","終了列：A"),QString(input).replace("ID\tA\tB","ID\tA\tA"),QString(input).replace("01\t","＝1+1\t"),QString(input).replace("01\t","password\t"),QString(input).replace("01\t","\"01\"\t"),QString(input).replace("01\t","01\textra\t")})
    EXPECT_TRUE(Suggestions("table-duration",invalid).isEmpty());
  const auto held=Suggestions("table-duration",QStringLiteral("分類列：ID\n開始列：A\n終了列：B\nID\tA\tB\n001\t2026-12-21 24:00\t2026-12-22 01:00"));
  ASSERT_EQ(held.size(),5);EXPECT_TRUE(held[0].contains("対象なし"));EXPECT_TRUE(held[4].contains("日時形式対象外"));
  EXPECT_EQ(held[2].count(QChar('\n')),0);EXPECT_EQ(held[3].count(QChar('\n')),0);
}
TEST(DraftTest, NumericChangePreservesPairsAndDoesNotAssumeMissingZero) {
  const auto source=QStringLiteral("分類列：拠点\tID\n前回列：旧GB\n今回列：新GB\n拠点\tID\t旧GB\t新GB\n本社\t001\t0.1\t0.3\n本社\t001\t5\t4.875\n辰巳\t001\t2.5\t2.5\n本社\t01\t\t1\n本社\t01\t1\t\n本社\t01\t\t\n\t001\t1\t9\n本社\t001\t0.1GB\t1\n本社\t001\t0\t0.005");
  auto out=Suggestions("table-numeric-change",source);
  ASSERT_EQ(out.size(),6);
  EXPECT_TRUE(out[0].contains("入力 9行 / 両方有効 4行"));
  EXPECT_TRUE(out[0].contains("前回合計 7.6 / 今回合計 7.68 / 増減 0.08"));
  EXPECT_TRUE(out[1].contains("本社\t001\t3\t5.1\t5.18\t0.08\t2\t1\t0\t1,2,9"));
  EXPECT_TRUE(out[2].contains("2\t-0.125\t減少\t本社\t001"));
  EXPECT_EQ(out[3].count(QChar('\n')),2);
  EXPECT_EQ(out[4].count(QChar('\n')),1);
  EXPECT_EQ(out[5].count(QChar('\n')),5);
  for(auto label:{"前回空欄","今回空欄","両方空欄","分類列空欄","数値形式対象外"})EXPECT_TRUE(out[5].contains(QString::fromUtf8(label)));
  auto unsafe=source;unsafe.replace("0.3","＝2+2");EXPECT_TRUE(Suggestions("table-numeric-change",unsafe).isEmpty());
  auto invalid=source;invalid.replace("今回列：新GB","今回列：旧GB");EXPECT_TRUE(Suggestions("table-numeric-change",invalid).isEmpty());
  EXPECT_TRUE(AssistantTaskMatches("table-numeric-change","数値増減","容量 前回 今回 差分",1));
  auto tpl=structured_notes::StructuredMemoTemplate("table-numeric-change");ASSERT_TRUE(tpl.has_value());
  EXPECT_EQ(*tpl,"分類列：\n前回列：\n今回列：\n");
}
TEST(DraftTest, NumericRollupUsesExactDecimalAndPreservesEveryInputRow) {
  const auto source=QStringLiteral("分類列：拠点\tID\n数値列：容量GB\n拠点\tID\t容量GB\n本社\t001\t0.1\n本社\t001\t0.2\n辰巳\t001\t1.250\n本社\t01\t2\n本社\t001\t\n\t001\t9\n本社\t001\t1GB\n本社\t001\t0.0001\n本社\t001\t0");
  auto out=Suggestions("table-numeric-rollup",source);
  ASSERT_EQ(out.size(),4);
  EXPECT_TRUE(out[0].contains(QStringLiteral("入力 9行 / 集計 5行 / 合計 3.55")));
  EXPECT_TRUE(out[1].contains(QStringLiteral("本社\t001\t3\t0.3\t0\t0.2\t1,2,9")));
  EXPECT_TRUE(out[1].contains(QStringLiteral("辰巳\t001\t1\t1.25\t1.25\t1.25\t3")));
  EXPECT_TRUE(out[1].contains(QStringLiteral("本社\t01\t1\t2\t2\t2\t4")));
  EXPECT_TRUE(out[2].contains(QStringLiteral("9\t本社\t001\t0")));
  EXPECT_TRUE(out[3].contains(QStringLiteral("5\t数値列空欄")));
  EXPECT_TRUE(out[3].contains(QStringLiteral("6\t分類列空欄")));
  EXPECT_TRUE(out[3].contains(QStringLiteral("7\t数値形式対象外")));
  EXPECT_TRUE(out[3].contains(QStringLiteral("8\t数値形式対象外")));
  EXPECT_EQ(out[2].count(QChar('\n')),5);
  EXPECT_EQ(out[3].count(QChar('\n')),4);
  const auto big=Suggestions("table-numeric-rollup",QStringLiteral("分類列：ID\n数値列：容量\nID\t容量\n001\t999999999999.999\n001\t999999999999.999"));ASSERT_EQ(big.size(),4);EXPECT_TRUE(big[0].contains("1999999999999.998"));
  const auto held=Suggestions("table-numeric-rollup",QStringLiteral("分類列：ID\n数値列：容量\nID\t容量\n001\t1e2"));ASSERT_EQ(held.size(),4);EXPECT_TRUE(held[0].contains("対象なし"));
  auto unsafe=source;unsafe.replace("0.1","＝1+1");EXPECT_TRUE(Suggestions("table-numeric-rollup",unsafe).isEmpty());
  auto invalid=source;invalid.replace("数値列：容量GB","数値列：ID");EXPECT_TRUE(Suggestions("table-numeric-rollup",invalid).isEmpty());
  EXPECT_TRUE(AssistantTaskMatches("table-numeric-rollup","分類別数値","Excel 容量 合計",1));
  auto tpl=structured_notes::StructuredMemoTemplate("table-numeric-rollup");
  ASSERT_TRUE(tpl.has_value());EXPECT_EQ(*tpl,"分類列：\n数値列：\n");
}
TEST(DraftTest, ChangeWorkPlanCopiesActualFieldsAndLeavesVerificationUnperformed) {
  const auto source=QStringLiteral("作業名：設定変更\n予定日時：1/12 22:00\n対象範囲：本社\n担当：甲\n影響：接続が一時中断\n実施条件：連絡済み\n中止条件：疎通確認NG\n連絡方法：内線\n\n変更項目：接続設定\n対象：PC-001\n変更前：001\n変更後：002\n実施手順：設定画面で変更\n確認方法：対象画面を確認\n期待結果：接続可能\n切戻し手順：元設定に戻す\n切戻し確認：変更前と一致\n備考：記録\n\n変更項目：別の確認\n対象：PC-002\n変更前：\n変更後：010\n確認方法：結果の記録\n期待結果：\n切戻し手順：");
  const auto result=Suggestions("change-work-plan",source);
  ASSERT_EQ(result.size(),6);
  EXPECT_TRUE(result[0].contains("作業計画（案）"));
  EXPECT_TRUE(result[0].contains("変更項目 2件"));
  EXPECT_TRUE(result[0].contains("共通欄の未記入 0件 / 変更項目の未記入 5件"));
  EXPECT_TRUE(result[0].contains("接続設定（元行 10）"));
  EXPECT_TRUE(result[0].contains("別の確認（元行 21）"));
  EXPECT_TRUE(result[1].contains("□ 実施手順：設定画面で変更"));
  EXPECT_TRUE(result[1].contains("□ 変更前：001"));
  EXPECT_TRUE(result[1].contains("□ 変更後：010"));
  EXPECT_TRUE(result[4].contains("□ 切戻し手順：元設定に戻す"));
  EXPECT_TRUE(result[4].contains("□ 切戻し確認：未記入"));
  EXPECT_TRUE(result[5].contains("・変更前 未記入"));
  EXPECT_TRUE(result[5].contains("・期待結果 未記入"));
  EXPECT_TRUE(result[5].contains("・切戻し手順 未記入"));
  const auto memo=result[2].toUtf8();
  const auto reg=structured_notes::BuildVerificationRegister(std::string_view(memo.constData(),memo.size()));
  ASSERT_TRUE(reg);
  ASSERT_EQ(reg->rows.size(),2);
  EXPECT_EQ(reg->counts[5],2);
  EXPECT_EQ(reg->rows[0][1],"PC-001");EXPECT_EQ(reg->rows[1][1],"PC-002");
  EXPECT_EQ(reg->rows[0][3],"接続可能");EXPECT_TRUE(reg->rows[1][3].empty());
  for(const auto& row:reg->rows){EXPECT_TRUE(row[4].empty());EXPECT_TRUE(row[5].empty());EXPECT_TRUE(row[6].empty());}
  EXPECT_EQ(result[3],QString::fromUtf8(reg->tsv.data(),reg->tsv.size()));
  EXPECT_TRUE(IsLocalRule("change-work-plan"));
  EXPECT_TRUE(AssistantTaskMatches("change-work-plan","設定変更","切戻し 作業計画",5));
  EXPECT_FALSE(AssistantTaskMatches("change-work-plan","設定変更","切戻し",3));
  EXPECT_TRUE(structured_notes::StructuredMemoTemplate("change-work-plan"));
  EXPECT_TRUE(structured_notes::CanAppendMemoRecord(source.toUtf8().toStdString(),"change-work-plan"));
}
TEST(DraftTest, ChangeWorkPlanRefusesUnknownDuplicateAndDangerousFields) {
  const auto minimum=QStringLiteral("作業名：設定変更\n変更項目：確認");
  ASSERT_EQ(Suggestions("change-work-plan",minimum).size(),6);
  EXPECT_TRUE(Suggestions("change-work-plan",minimum)[5].contains("共通欄の未記入 7件 / 変更項目の未記入 8件"));
  for(const auto& extra:QStringList{
      "変更前：001\n変更前：002","変更前：\n変更前：","予定日時：1/12",
      "不明な欄：値","未分類の内容","変更前：=SUM(A1)","変更前：＝SUM(A1)",
      "変更前：⁺1","変更前：\tABC","変更前：\"abc\"",
      "変更後：パスワード","変更後：https://example.com","変更項目：",
      "変更前：　","変更後：A\u2028B","変更後：Ａ\u2029Ｂ"}){
    const auto bad=minimum+QStringLiteral("\n")+extra;
    EXPECT_TRUE(Suggestions("change-work-plan",bad).isEmpty());
  }
  EXPECT_TRUE(Suggestions("change-work-plan","変更項目：確認").isEmpty());
  EXPECT_TRUE(Suggestions("change-work-plan","作業名：設定変更").isEmpty());
  const auto repeated=Suggestions("change-work-plan",QStringLiteral("作業名：設定変更\n変更項目：確認\n対象：A\n変更項目：確認\n対象：B"));
  ASSERT_EQ(repeated.size(),6);
  EXPECT_TRUE(repeated[3].contains("1\t確認\tA"));
  EXPECT_TRUE(repeated[3].contains("2\t確認\tB"));
  EXPECT_FALSE(structured_notes::CanAppendMemoRecord("作業名：A\n変更項目：","change-work-plan"));
}
TEST(DraftTest, AssistantTaskSearchUsesOnlyActionMetadata) {
  EXPECT_TRUE(AssistantTaskMatches("verification-register","ラベル付き検証記録→チェックシート・報告","検証　合否",1));
  EXPECT_TRUE(AssistantTaskMatches("quick-reply","ラベル付きメモ→業務チャット返信","ＱＵＩＣＫ　ＲＥＰＬＹ",0));
  EXPECT_FALSE(AssistantTaskMatches("quick-reply","業務チャット返信","quick reply",3));
  EXPECT_TRUE(AssistantTaskMatches("ollama-en","Ollama / 翻訳 English","英語 ollama",3));
  EXPECT_FALSE(AssistantTaskMatches("ollama-en","Ollama / 翻訳 English","英語 ollama",1));
  EXPECT_TRUE(AssistantTaskMatches("proof","AI / 誤字・脱字","誤字",2));
  EXPECT_FALSE(AssistantTaskMatches("proof","AI / 誤字・脱字","無関係",0));
  EXPECT_FALSE(AssistantTaskMatches("proof","AI / 誤字・脱字",QString(81,'x'),0));
  EXPECT_FALSE(AssistantTaskMatches("","","",0));
}

TEST(DraftTest, AssistantPurposeFiltersRealTasksAndBusinessTerms) {
  EXPECT_TRUE(AssistantTaskMatches("fix","表記・誤字の確認","",4));
  EXPECT_TRUE(AssistantTaskMatches("ollama-protected","業務文校正","英数字",4));
  EXPECT_TRUE(AssistantTaskMatches("quick-reply","業務チャット返信","",5));
  EXPECT_TRUE(AssistantTaskMatches("ollama-protected-mail","業務メール","ID",5));
  EXPECT_TRUE(AssistantTaskMatches("task-progress","課題管理表","次回　保管",6));
  EXPECT_FALSE(AssistantTaskMatches("verification-handoff","検証→課題引継ぎ","",6));
  EXPECT_TRUE(AssistantTaskMatches("verification-compare","検証表","再確認 追跡",7));
  EXPECT_FALSE(AssistantTaskMatches("task-progress","課題管理表","",7));
  EXPECT_TRUE(AssistantTaskMatches("ollama-protected-from-en-tw","英文業務翻訳","台湾 ID",8));
  EXPECT_TRUE(AssistantTaskMatches("en","翻訳 / English","英語",8));
  EXPECT_FALSE(AssistantTaskMatches("ollama-summary","要約","",8));
  EXPECT_TRUE(AssistantTaskMatches("ollama-protected-mail","業務メール","識別子",9));
  EXPECT_FALSE(AssistantTaskMatches("ollama-mail","業務メール","",9));
  EXPECT_FALSE(AssistantTaskMatches("invented-task","検証","",7));
  EXPECT_FALSE(AssistantTaskMatches("fix","誤字","",10));
  for(const auto& task:kOllamaTasks){
    const auto id=QString::fromUtf8(task.id.data(),static_cast<qsizetype>(task.id.size()));
    const auto label=QString::fromUtf8(task.label.data(),static_cast<qsizetype>(task.label.size()));
    EXPECT_EQ(AssistantTaskMatches(id,label,"",9),task.protect_values);
    EXPECT_EQ(AssistantTaskMatches(id,label,"",8),label.contains("翻訳"));
  }
}

TEST(DraftTest, ExactColumnAuditPreservesRowsAndSeparatesBlanks) {
  const QString source=QStringLiteral("集計列：端末ID\n端末ID\t担当\n001\tA\n1\tB\n001\tC\n\tD\n001 \tE\n\tF\n００１\tG");
  const auto choices=Suggestions("table-value-audit",source);
  ASSERT_EQ(choices.size(),4);
  EXPECT_TRUE(choices[0].contains(QStringLiteral("入力 7行 / 記入 5行 / 空欄 2行")));
  EXPECT_TRUE(choices[0].contains(QStringLiteral("異なる記入値 4種類")));
  EXPECT_TRUE(choices[0].contains(QStringLiteral("重複値 1種類（2行）")));
  EXPECT_EQ(choices[1],QStringLiteral("値\t入力状態\t件数\t元データ行\n001\t記入\t2\t1,3\n1\t記入\t1\t2\n\t空欄\t2\t4,6\n001 \t記入\t1\t5\n００１\t記入\t1\t7"));
  EXPECT_EQ(choices[2],QStringLiteral("元データ行\t端末ID\t担当\n1\t001\tA\n3\t001\tC"));
  EXPECT_EQ(choices[3],QStringLiteral("元データ行\t端末ID\t担当\n4\t\tD\n6\t\tF"));
  EXPECT_TRUE(IsLocalRule("table-value-audit"));
  EXPECT_TRUE(AssistantTaskMatches("table-value-audit","列の値別件数","Excel 重複 空欄",4));
  EXPECT_FALSE(AssistantTaskMatches("table-value-audit","列の値別件数","",7));
  for(const auto& invalid:QStringList{
       "集計列：他\nID\t担当\n001\tA","集計列：ID\nID\tID\n001\tA",
       "集計列：ID\nID\t担当\n001", "集計列：ID\nID\t元データ行\n001\tA",
       "集計列：ID\nID\t担当\n001\t＝１", "集計列：ID\nID\t担当\n001\t ＋１",
       "集計列：ID\nID\t担当\n001\t\"A\"", "集計列：ID\nID\t担当\n001\tパスワード",
       "集計列：ID\nID\t担当\n001\t　","集計列：ID\nID\t担当"}){
    EXPECT_TRUE(Suggestions("table-value-audit",invalid).isEmpty());
  }
  const auto single=Suggestions("table-value-audit",QStringLiteral("集計列:ID\nID\t担当\n01\tA"));
  ASSERT_EQ(single.size(),4);
  EXPECT_EQ(single[2],QStringLiteral("元データ行\tID\t担当"));
  EXPECT_EQ(single[3],single[2]);
}

TEST(DraftTest, GenericTableComparisonUsesExactKeysAndOriginalCells) {
  const QString source=QStringLiteral("照合列：ID\n【前回】\nID\t状態\t担当\n001\t稼働\tA\n002\t停止\tB\nDUP\t稼働\tC\nDUP\t停止\tD\n\t未確認\tE\n1\t稼働\tF\n【今回】\n担当\tID\t状態\nA\t001\t停止\nG\t003\t稼働\nC\tDUP\t稼働\nH\t\t未確認\nF\t1\t稼働");
  const auto results=Suggestions("table-compare",source);
  ASSERT_EQ(results.size(),5);
  EXPECT_TRUE(results[0].contains(QStringLiteral("双方一意で一致 2行（変更なし 1 / 変更あり 1）")));
  EXPECT_TRUE(results[0].contains(QStringLiteral("前回のみ 1行 / 今回のみ 1行")));
  EXPECT_TRUE(results[0].contains(QStringLiteral("照合保留 前回 3行 / 今回 2行")));
  EXPECT_EQ(results[1],QStringLiteral("照合値\t前回元行\t今回元行\t変更列\t前回値\t今回値\n001\t1\t1\t状態\t稼働\t停止"));
  EXPECT_EQ(results[2],QStringLiteral("元データ行\tID\t状態\t担当\n2\t002\t停止\tB"));
  EXPECT_EQ(results[3],QStringLiteral("元データ行\tID\t状態\t担当\n2\t003\t稼働\tG"));
  EXPECT_EQ(results[4],QStringLiteral("照合側\t保留理由\t元データ行\tID\t状態\t担当\n前回\t重複する照合値\t3\tDUP\t稼働\tC\n前回\t重複する照合値\t4\tDUP\t停止\tD\n前回\t照合値空欄\t5\t\t未確認\tE\n今回\t重複する照合値\t3\tDUP\t稼働\tC\n今回\t照合値空欄\t4\t\t未確認\tH"));
  EXPECT_TRUE(AssistantTaskMatches("table-compare","Excel表を照合","Excel 前回 差分",4));
  for(const auto& invalid:QStringList{
    "照合列：ID\n【前回】\nID\t状態\n001\tA\n【今回】\nID\t備考\n001\tA",
    "照合列：ID\n【前回】\nID\t状態\n001\tA\n【今回】\nID\tID\n001\tA",
    "照合列：ID\n【前回】\nID\t状態\n001\tA\n【今回】\nID\t状態\n001",
    "照合列：ID\n【前回】\nID\t状態\n001\tA\n【今回】\nID\t状態\n001\t＝１",
    "照合列：ID\n【前回】\nID\t状態\n001\tA\n【今回】\nID\t状態\n001\tパスワード"}){
    EXPECT_TRUE(Suggestions("table-compare",invalid).isEmpty());
  }
  const auto one=Suggestions("table-compare",QStringLiteral("照合列:ID\n【前回】\nID\t担当\n【今回】\n担当\tID\nA\t001"));
  ASSERT_EQ(one.size(),5);
  EXPECT_EQ(one[3],QStringLiteral("元データ行\tID\t担当\n1\t001\tA"));
}

TEST(DraftTest, MeetingFollowupKeepsOnlyExplicitDecisionsActionsAndLineNumbers) {
  const auto source=QStringLiteral(
    "日時：2026/12/29\n議題：定例会\n"
    "【決定事項】\n・本社から開始\n・1/12に実施\n"
    "■ 対応事項\n・設定の確認\n  担当：高橋\n  期限：1/12\n  状態：未着手\n  補足：現行設定\n"
    "・資料の共有\n  期限：\n"
    "・復元の検証\n  担当：A\n  担当：B\n"
    "■ 補足\n次回共有\n担当：C");
  const auto out=Suggestions("meeting-followup",source);
  ASSERT_EQ(out.size(),5);
  EXPECT_TRUE(out[0].contains(QStringLiteral("決定事項 2件 / 転記できる対応事項 2件 / 保留対応事項 1件")));
  EXPECT_TRUE(out[0].contains(QStringLiteral("担当 1件 / 期限 1件 / 状態 1件")));
  EXPECT_EQ(out[1],QStringLiteral("元の行番号\t決定事項\n4\t本社から開始\n5\t1/12に実施"));
  EXPECT_EQ(out[2],QStringLiteral("元の行番号\t課題\t担当\t期限\t状態\t対応\t補足\n7\t設定の確認\t高橋\t1/12\t未着手\t\t現行設定\n12\t資料の共有\t\t\t\t\t"));
  EXPECT_EQ(out[3],QStringLiteral("課題：設定の確認\n担当：高橋\n期限：1/12\n状態：未着手\n補足：現行設定\n\n課題：資料の共有"));
  EXPECT_TRUE(out[4].contains(QStringLiteral("確認保留の原文行：4行")));
  EXPECT_TRUE(out[4].contains(QStringLiteral("行 14：同一対応事項に項目重複\n原文：・復元の検証")));
  EXPECT_TRUE(out[4].contains(QStringLiteral("行 19：対応事項との紐付けが不明\n原文：担当：C")));
  const auto task=structured_notes::BuildTaskRegister(out[3].toUtf8().toStdString());
  ASSERT_TRUE(task);EXPECT_EQ(task->rows.size(),2);
  EXPECT_EQ(task->rows[0][2],"1/12");EXPECT_TRUE(task->rows[1][2].empty());
  EXPECT_TRUE(IsLocalRule("meeting-followup"));
  EXPECT_TRUE(AssistantTaskMatches("meeting-followup","議事録・決定事項と対応事項を抽出","議事録 宿題",5));
  EXPECT_FALSE(AssistantTaskMatches("meeting-followup","議事録・決定事項と対応事項を抽出","",7));
}
TEST(DraftTest, MeetingFollowupDoesNotInferFromNarrativeOrUnsafeFields) {
  const auto inline_notes=Suggestions("meeting-followup",QStringLiteral(
    "決定事項：夜間に実施\n対応事項：端末の確認\n担当：A\n期限：\n"
    "\n担当：B\n補足：会議全体の補足\n対応事項：資料の作成\n\t補足：仕様書を参考に作成"));
  ASSERT_EQ(inline_notes.size(),5);
  EXPECT_EQ(inline_notes[1],QStringLiteral("元の行番号\t決定事項\n1\t夜間に実施"));
  EXPECT_TRUE(inline_notes[2].contains(QStringLiteral("2\t端末の確認\tA\t\t\t\t")));
  EXPECT_TRUE(inline_notes[2].contains(QStringLiteral("8\t資料の作成\t\t\t\t\t仕様書を参考に作成")));
  EXPECT_TRUE(inline_notes[4].contains(QStringLiteral("行 6：対応事項との紐付けが不明")));
  EXPECT_FALSE(inline_notes[3].contains(QStringLiteral("会議全体の補足")));
  const auto held=Suggestions("meeting-followup",QStringLiteral(
    "【対応事項】\n・端末の確認\n\t補足：未確認\n\t不明欄：追記\n担当者：C\n・＝1\n"
    "【決定事項】\n・=1"));
  ASSERT_EQ(held.size(),5);
  EXPECT_EQ(held[1],QStringLiteral("元の行番号\t決定事項"));
  EXPECT_EQ(held[2],QStringLiteral("元の行番号\t課題\t担当\t期限\t状態\t対応\t補足"));
  EXPECT_TRUE(held[4].contains(QStringLiteral("原文：［TAB］不明欄：追記")));
  EXPECT_TRUE(held[4].contains(QStringLiteral("原文：・=1")));
  EXPECT_TRUE(held[4].contains(QStringLiteral("未対応の項目名")));
  EXPECT_TRUE(Suggestions("meeting-followup",QStringLiteral("次回までに田中さんが確認する。")).isEmpty());
  EXPECT_TRUE(Suggestions("meeting-followup",QStringLiteral("対応事項：パスワードの確認")).isEmpty());
  EXPECT_TRUE(Suggestions("meeting-followup",QStringLiteral("対応事項：全角＂引用＂")).isEmpty());
  const auto spaces=Suggestions("meeting-followup",QStringLiteral("対応事項：  端末確認\n担当：  A"));
  ASSERT_EQ(spaces.size(),5);
  const auto roundtrip=structured_notes::BuildTaskRegister(spaces[3].toUtf8().toStdString());
  ASSERT_TRUE(roundtrip);
  EXPECT_EQ(roundtrip->rows[0][0]," 端末確認");
  EXPECT_EQ(roundtrip->rows[0][1]," A");
  const auto t=structured_notes::StructuredMemoTemplate("meeting-followup");ASSERT_TRUE(t);
  EXPECT_TRUE(Suggestions("meeting-followup",QString::fromUtf8(t->data(),t->size())).isEmpty());
}

TEST(DraftTest, CrossCountPreservesExactGroupsTotalsAndOriginalRows) {
  const QString source=QStringLiteral("行集計列：拠点\n列集計列：状態\n拠点\t状態\tID\n本社\t稼働\t001\n本社\t停止\t002\n本社\t稼働\t003\n生麦\t稼働\t004\n\t停止\t005\n生麦\t\t006\n\t\t007\n本社\t空欄\t008");
  const auto out=Suggestions("table-cross-count",source);
  ASSERT_EQ(out.size(),4);
  EXPECT_TRUE(out[0].contains(QStringLiteral("入力 8行 / 実在の組み合わせ 7種類")));
  EXPECT_TRUE(out[0].contains(QStringLiteral("行集計列空欄 2行 / 列集計列空欄 2行 / 両方空欄 1行")));
  EXPECT_EQ(out[1],QStringLiteral("行値\t行値の状態\t列値：稼働\t列値：停止\t列空欄\t列値：空欄\t合計\n本社\t記入\t2\t1\t0\t1\t4\n生麦\t記入\t1\t0\t1\t0\t2\n\t空欄\t0\t1\t1\t0\t2\n\t合計\t3\t2\t2\t1\t8"));
  EXPECT_EQ(out[2],QStringLiteral("行値\t行値の状態\t列値\t列値の状態\t件数\t元データ行\n本社\t記入\t稼働\t記入\t2\t1,3\n本社\t記入\t停止\t記入\t1\t2\n本社\t記入\t空欄\t記入\t1\t8\n生麦\t記入\t稼働\t記入\t1\t4\n生麦\t記入\t\t空欄\t1\t6\n\t空欄\t停止\t記入\t1\t5\n\t空欄\t\t空欄\t1\t7"));
  EXPECT_EQ(out[3],QStringLiteral("元データ行\t拠点\t状態\tID\n5\t\t停止\t005\n6\t生麦\t\t006\n7\t\t\t007"));
  EXPECT_TRUE(IsLocalRule("table-cross-count"));
  EXPECT_TRUE(AssistantTaskMatches("table-cross-count","2列のクロス集計","Excel ピボット",4));
  EXPECT_TRUE(structured_notes::StructuredMemoTemplate("table-cross-count"));
  for(const auto& invalid:QStringList{
    "行集計列：ID\n列集計列：ID\nID\t状態\n001\tA",
    "行集計列：X\n列集計列：状態\nID\t状態\n001\tA",
    "行集計列：ID\n列集計列：状態\nID\tID\n001\tA",
    "行集計列：ID\n列集計列：状態\nID\t状態\n001",
    "行集計列：ID\n列集計列：状態\nID\t状態\n001\t＝１",
    "行集計列：ID\n列集計列：状態\nID\t状態\n001\tパスワード",
    "行集計列：ID\n列集計列：状態\nID\t状態"}) {
    EXPECT_TRUE(Suggestions("table-cross-count",invalid).isEmpty());
  }
  const auto distinct=Suggestions("table-cross-count",QStringLiteral("行集計列:ID\n列集計列:状態\nID\t状態\n01\tA\n1\tA\n０１\tA\n01 \tA"));
  ASSERT_EQ(distinct.size(),4);
  EXPECT_TRUE(distinct[1].contains(QStringLiteral("01\t記入\t1\t1\n1\t記入\t1\t1\n０１\t記入\t1\t1\n01 \t記入\t1\t1")));
}

TEST(DraftTest, ReferenceTableJoinKeepsEveryBaseRowAndRejectsAmbiguity) {
  const QString source=QStringLiteral("照合列：ID\n【元表】\nID\t端末\n001\tPC-A\n001\tPC-B\n002\tPC-C\n003\tPC-D\n\tPC-E\n1\tPC-F\n【参照表】\n拠点\tID\t担当\n東京\t001\tA\n大阪\t002\tB\n京都\t002\tC\n新潟\t1\t\n札幌\t004\tD\n静岡\t\tE");
  const auto out=Suggestions("reference-table-join",source);
  ASSERT_EQ(out.size(),5);
  EXPECT_TRUE(out[0].contains(QStringLiteral("一致 3行 / 参照なし 1行")));
  EXPECT_TRUE(out[0].contains(QStringLiteral("元表キー空欄 1行 / 参照キー重複で未照合 1行")));
  EXPECT_EQ(out[1],QStringLiteral("元データ行\t照合状態\t参照元行\tID\t端末\t参照：拠点\t参照：担当\n1\t一致\t1\t001\tPC-A\t東京\tA\n2\t一致\t1\t001\tPC-B\t東京\tA\n3\t参照キー重複\t\t002\tPC-C\t\t\n4\t参照なし\t\t003\tPC-D\t\t\n5\t元表キー空欄\t\t\tPC-E\t\t\n6\t一致\t4\t1\tPC-F\t新潟\t"));
  EXPECT_EQ(out[2],QStringLiteral("元データ行\t照合状態\tID\t端末\n3\t参照キー重複\t002\tPC-C\n4\t参照なし\t003\tPC-D\n5\t元表キー空欄\t\tPC-E"));
  EXPECT_EQ(out[3],QStringLiteral("参照元行\t拠点\tID\t担当\n5\t札幌\t004\tD"));
  EXPECT_EQ(out[4],QStringLiteral("参照元行\t照合状態\t拠点\tID\t担当\n2\t参照キー重複\t大阪\t002\tB\n3\t参照キー重複\t京都\t002\tC\n6\t参照キー空欄\t静岡\t\tE"));
  EXPECT_TRUE(IsLocalRule("reference-table-join"));
  EXPECT_TRUE(AssistantTaskMatches("reference-table-join","参照表から列を追加","Excel XLOOKUP",4));
  for(const auto& invalid:QStringList{
    "照合列：ID\n【元表】\nID\t端末\n001\tA\n【参照表】\nX\t担当\n001\tB",
    "照合列：ID\n【元表】\nID\t端末\n001\tA\n【参照表】\nID\tID\n001\tB",
    "照合列：ID\n【元表】\nID\t端末\n001\tA\n【参照表】\nID\t担当\n001\t＝１",
    "照合列：ID\n【元表】\nID\t参照：担当\n001\tA\n【参照表】\nID\t担当\n001\tB",
    "照合列：ID\n【元表】\nID\t端末\n001\tA\n【参照表】\nID\t担当\n001\tパスワード"}){
    EXPECT_TRUE(Suggestions("reference-table-join",invalid).isEmpty());
  }
  const auto empty=Suggestions("reference-table-join",QStringLiteral("照合列：ID\n【元表】\nID\t端末\n001\tA\n【参照表】\nID\t担当"));
  ASSERT_EQ(empty.size(),5);
  EXPECT_TRUE(empty[1].endsWith(QStringLiteral("1\t参照なし\t\t001\tA\t")));
}

TEST(DraftTest, ChangePlanUsesCompositeKeysSelectedColumnsAndExactPriorCurrentRows) {
  const auto source=QStringLiteral("照合列：拠点\tID\n比較列：状態\t版\n【前回】\nID\t拠点\t版\t状態\t備考\n001\t本社\t001\t旧\t記録A\n001\t辰巳\t2\t同じ\t記録B\n002\t本社\t1\t一致\t記録C\n002\t本社\t1\t一致\t記録D\n003\t本社\t0\t旧\t記録E\n004\t\t0\t旧\t記録F\n1\t本社\t0\t旧\t記録G\n【今回】\n備考\t状態\t拠点\tID\t版\n別の記録\t同じ\t辰巳\t001\t2\n変更\t新\t本社\t001\t010\n変更\t一致\t本社\t002\t2\n変更\t新\t生麦\t006\t3\n変更\t\t本社\t1\t0");
  const auto out=Suggestions("table-change-plan",source);ASSERT_EQ(out.size(),7);
  EXPECT_TRUE(out[0].contains("双方一意で一致 3行（変更なし 1 / 変更あり 2）"));
  EXPECT_TRUE(out[0].contains("変更セル 3件"));
  EXPECT_TRUE(out[0].contains("比較対象列：状態 / 版"));
  EXPECT_EQ(out[1],QStringLiteral("照合：拠点\t照合：ID\t前回元行\t今回元行\t変更列\t前回値\t今回値\n本社\t001\t1\t2\t状態\t旧\t新\n本社\t001\t1\t2\t版\t001\t010\n本社\t1\t7\t5\t状態\t旧\t"));
  EXPECT_EQ(out[5],QStringLiteral("前回元行\t今回元行\t照合：拠点\t照合：ID\t値：状態\t値：版\n1\t2\t本社\t001\t新\t010\n7\t5\t本社\t1\t\t0"));
  EXPECT_EQ(out[6],QStringLiteral("前回元行\t今回元行\t照合：拠点\t照合：ID\t値：状態\t値：版\n1\t2\t本社\t001\t旧\t001\n7\t5\t本社\t1\t旧\t0"));
  EXPECT_TRUE(out[2].contains("5\t003\t本社"));
  EXPECT_TRUE(out[3].contains("4\t006\t生麦"));
  EXPECT_TRUE(out[4].contains("前回\t重複する照合値\t3"));
  EXPECT_TRUE(out[4].contains("今回\t重複する照合値\t3"));
  EXPECT_TRUE(out[4].contains("前回\t照合値空欄\t6"));
  const auto legacy=Suggestions("table-compare",source);ASSERT_EQ(legacy.size(),5);
  for(int i=1;i<5;++i)EXPECT_EQ(out[i],legacy[i]);
  EXPECT_TRUE(IsLocalRule("table-change-plan"));
  EXPECT_TRUE(AssistantTaskMatches("table-change-plan","変更行","複合キー 今回値",4));
  EXPECT_TRUE(structured_notes::StructuredMemoTemplate("table-change-plan"));
  for(const auto& bad:QStringList{"照合列：ID\tID","照合列：ID\t不明","照合列：ID\t","照合列：ID\t拠点\t状態\t版\t備考"}){
    auto invalid=source;invalid.replace("照合列：拠点\tID",bad);EXPECT_TRUE(Suggestions("table-change-plan",invalid).isEmpty());
  }
  for(const auto& bad:QStringList{"比較列：状態\t状態","比較列：ID","比較列：不明","比較列：","比較列：状態\t＝１"}){
    auto invalid=source;invalid.replace("比較列：状態\t版",bad);EXPECT_TRUE(Suggestions("table-change-plan",invalid).isEmpty());
  }
  const auto tuples=Suggestions("table-change-plan",QStringLiteral("照合列：A\tB\n【前回】\nA\tB\t値\nab\tc\t1\na\tbc\t02\n【今回】\nB\tA\t値\nc\tab\t10\nbc\ta\t02"));
  ASSERT_EQ(tuples.size(),7);EXPECT_TRUE(tuples[5].endsWith("1\t1\tab\tc\t10"));
  EXPECT_FALSE(tuples[5].contains("\n2\t"));
  const auto none=Suggestions("table-change-plan",QStringLiteral("照合列：ID\n【前回】\nID\t値\n001\tX\n【今回】\nID\t値\n001\tX"));
  ASSERT_EQ(none.size(),7);EXPECT_FALSE(none[5].contains(QChar('\n')));EXPECT_EQ(none[5],none[6]);
}

TEST(DraftTest, ReferenceTableJoinMultipleKeysAndSelectedColumns) {
  const auto source=QStringLiteral("照合列：拠点\tID\n追加列：担当\t部署\n【元表】\nID\t拠点\t端末\n001\t本社\tA\n001\t辰巳\tB\n001\t本社\tC\n002\t本社\tD\n001\t\tE\n001\t生麦\tF\n1\t本社\tG\n【参照表】\n部署\t担当\t拠点\tID\t備考\n情シス\t甲\t本社\t001\t対象外\n運用\t乙\t辰巳\t001\t別\n総務\t丙\t本社\t002\t\n総務\t丁\t本社\t002\t\n\t戊\t\t001\t\n管理\t己\t本社\t1\t\n空き\t庚\t本社\t003\t");
  const auto out=Suggestions("reference-table-join",source);ASSERT_EQ(out.size(),5);
  EXPECT_TRUE(out[0].contains("一致 4行 / 参照なし 1行"));
  EXPECT_TRUE(out[0].contains("複合キー：2列"));
  EXPECT_TRUE(out[0].contains("指定した追加列：担当 / 部署"));
  EXPECT_EQ(out[1],QStringLiteral("元データ行\t照合状態\t参照元行\tID\t拠点\t端末\t参照：担当\t参照：部署\n1\t一致\t1\t001\t本社\tA\t甲\t情シス\n2\t一致\t2\t001\t辰巳\tB\t乙\t運用\n3\t一致\t1\t001\t本社\tC\t甲\t情シス\n4\t参照キー重複\t\t002\t本社\tD\t\t\n5\t元表キー空欄\t\t001\t\tE\t\t\n6\t参照なし\t\t001\t生麦\tF\t\t\n7\t一致\t6\t1\t本社\tG\t己\t管理"));
  EXPECT_TRUE(out[3].contains("7\t空き\t庚\t本社\t003"));
  EXPECT_TRUE(out[4].contains("5\t参照キー空欄"));
  auto all=source;all.replace("追加列：担当\t部署\n","");
  const auto result=Suggestions("reference-table-join",all);ASSERT_EQ(result.size(),5);
  EXPECT_TRUE(result[1].contains("参照：部署\t参照：担当\t参照：備考"));
  for(const auto& directive:QStringList{"照合列：ID\tID","照合列：ID\t不明","照合列：ID\t","照合列：ID\t拠点\tX\tY\tZ"}){
    auto invalid=source;invalid.replace("照合列：拠点\tID",directive);
    EXPECT_TRUE(Suggestions("reference-table-join",invalid).isEmpty());
  }
  for(const auto& directive:QStringList{"追加列：担当\t担当","追加列：ID","追加列：不明","追加列：","追加列：担当\t＝１"}){
    auto invalid=source;invalid.replace("追加列：担当\t部署",directive);
    EXPECT_TRUE(Suggestions("reference-table-join",invalid).isEmpty());
  }
  const auto tuples=Suggestions("reference-table-join",QStringLiteral("照合列：A\tB\n【元表】\nA\tB\t値\nab\tc\t1\na\tbc\t2\n【参照表】\nB\tA\t結果\nc\tab\tX\nbc\ta\tY"));
  ASSERT_EQ(tuples.size(),5);EXPECT_TRUE(tuples[1].endsWith("2\t一致\t2\ta\tbc\t2\tY"));
}

TEST(DraftTest, WorkInputTemplatesContainOnlyExplicitBlankFieldsAndSectionMarkers) {
  using structured_notes::StructuredMemoTemplate;
  EXPECT_EQ(*StructuredMemoTemplate("table-value-audit"),"集計列：\n");
  EXPECT_EQ(*StructuredMemoTemplate("table-compare"),"照合列：\n【前回】\n\n【今回】\n");
  EXPECT_EQ(*StructuredMemoTemplate("reference-table-join"),"照合列：\n【元表】\n\n【参照表】\n");
  for(const auto task:{"task-compare","verification-compare"})
    EXPECT_EQ(*StructuredMemoTemplate(task),"【前回】\n\n【今回】\n");
  EXPECT_TRUE(StructuredMemoTemplate("task-scope")->starts_with("抽出担当：\n課題："));
  EXPECT_EQ(StructuredMemoTemplate("task-progress"),StructuredMemoTemplate("task-register"));
  for(const auto task:{"task-reference-date","task-deadline-extract"})
    EXPECT_TRUE(StructuredMemoTemplate(task)->starts_with("基準日：\n課題："));
  EXPECT_TRUE(StructuredMemoTemplate("verification-extract")->starts_with("抽出対象：\n検証項目："));
  for(const auto task:{"verification-target","verification-handoff"})
    EXPECT_EQ(StructuredMemoTemplate(task),StructuredMemoTemplate("verification-register"));
  for(const auto task:{"table-value-audit","table-compare","reference-table-join","task-compare","task-scope","task-progress","task-reference-date","task-deadline-extract","verification-compare","verification-extract","verification-target","verification-handoff"}){
    const auto value=StructuredMemoTemplate(task);
    ASSERT_TRUE(value);
    EXPECT_TRUE(Suggestions(task,QString::fromUtf8(value->data(),value->size())).isEmpty());
  }
  EXPECT_FALSE(StructuredMemoTemplate("proof"));
  EXPECT_FALSE(StructuredMemoTemplate("ollama-summary"));
}

TEST(DraftTest, ExplicitRequestVariants) {
  const auto options = Suggestions("request", "確認お願いします。");
  ASSERT_EQ(options.size(), 3);
  EXPECT_EQ(options.at(0), QStringLiteral("ご確認をお願いいたします。"));
  EXPECT_EQ(options.at(1),
            QStringLiteral("お手数ですが、ご確認いただけますと幸いです。"));
  EXPECT_EQ(options.at(2),
            QStringLiteral("ご確認のほど、よろしくお願いいたします。"));
  EXPECT_TRUE(Suggestions("request", "確認お願いします。追記あり").isEmpty());
  EXPECT_TRUE(Suggestions("request", "山田確認お願いします。").isEmpty());
}

TEST(DraftTest, ContextualRequestKeepsProseAndTechnicalValues) {
  const QString draft=QStringLiteral(
      "お疲れ様です。\n\nFW 7.6.9の確認をお願いします。\n"
      "2026/12/23までに結果を共有してください。\nよろしくお願いします。");
  EXPECT_FALSE(SafeRuleSelection("proof",draft));
  EXPECT_TRUE(SafeRuleSelection("request",draft));
  const auto alternatives=Suggestions("request",draft);
  ASSERT_EQ(alternatives.size(),3);
  EXPECT_EQ(alternatives[0],QStringLiteral("お疲れ様です。\n\nFW 7.6.9のご確認をお願いいたします。\n2026/12/23までに結果を共有してください。\nよろしくお願いいたします。"));
  EXPECT_EQ(alternatives[1],QStringLiteral("お疲れ様です。\n\nFW 7.6.9のご確認をお願いできれば幸いです。\n2026/12/23までに結果を共有していただけますと幸いです。\nどうぞよろしくお願いいたします。"));
  EXPECT_EQ(alternatives[2],QStringLiteral("お疲れ様です。\n\nFW 7.6.9のご確認のほど、よろしくお願いいたします。\n2026/12/23までに結果を共有してくださいますようお願いいたします。\n何卒よろしくお願い申し上げます。"));
  EXPECT_TRUE(Suggestions("request",QStringLiteral("パスワード 1234を確認してください。")).isEmpty());
  EXPECT_TRUE(Suggestions("request",QStringLiteral("https://example.invalidを確認してください。")).isEmpty());
  EXPECT_TRUE(Suggestions("request",QStringLiteral("「資料の確認をお願いします。」")).isEmpty());
  EXPECT_TRUE(Suggestions("request",QStringLiteral("確認しないでください。")).isEmpty());
  const auto neg=Suggestions("request",QStringLiteral("再起動しないでください。\n設定を更新してください。"));
  ASSERT_FALSE(neg.isEmpty());
  for(const auto& result:neg) EXPECT_TRUE(result.startsWith(QStringLiteral("再起動しないでください。\n")));
  const auto object=Suggestions("request",QStringLiteral("FW 7.6.9を再起動してください。"));
  ASSERT_EQ(object.size(),2);  // unchanged standard variant is not duplicated
  EXPECT_EQ(object[0],QStringLiteral("FW 7.6.9を再起動していただけますと幸いです。"));
  EXPECT_EQ(object[1],QStringLiteral("FW 7.6.9を再起動してくださいますようお願いいたします。"));
}

TEST(DraftTest, ConservativeRefusal) {
  for (auto text :
       {"", "  ", "電話１２３", "abc123", "192.0.2.1",
        "https://example.invalid", "a@example.invalid", "C:\\Users", "$env",
        "powershell dir", "secret", "パスワード", "ＡＰＩキー", "<|im_start|>",
        "abcdefghijklmnoq", "ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰ", "end\x07"}) {
    EXPECT_FALSE(SafeSelection(text));
  }
  EXPECT_FALSE(SafeSelection(QString(1400, QChar(0x3042))));
  EXPECT_TRUE(SafeSelection(QStringLiteral("The meeting is tomorrow.")));
  EXPECT_TRUE(SafeSelection(QStringLiteral("明日、よろしくお願いします。")));
}

TEST(DraftTest, LocalNoChangeAndNoFabricatedModelTasks) {
  EXPECT_TRUE(Suggestions("fix", "ありがとうございます。").isEmpty());
  EXPECT_TRUE(Suggestions("ko", "ありがとうございます。").isEmpty());
  EXPECT_TRUE(Suggestions("continue", "ご相談があります。").isEmpty());
  EXPECT_TRUE(Suggestions("fix", "秘密鍵です。ありがとうござます").isEmpty());
  EXPECT_EQ(Suggestions("fix", "いつもありがとうござます。"),
            QStringList{QStringLiteral("いつもありがとうございます。")});
  EXPECT_EQ(Suggestions("compact", "まず最初に確認します。"),
            QStringList{QStringLiteral("最初に確認します。")});
}

TEST(DraftTest, MultilineExtractAndList) {
  const QString data =
      "会議があります。\n会場が変更になりました。確認をお願いします。";
  EXPECT_EQ(Suggestions("extract", data),
            QStringList{QStringLiteral(
                "会場が変更になりました。\n確認をお願いします。")});
  EXPECT_EQ(Suggestions("list", data),
            QStringList{QStringLiteral("・会議があります。\n・会場が変更になり"
                                       "ました。\n・確認をお願いします。")});
  EXPECT_TRUE(Suggestions("extract", "休みです。明日も休みです。").isEmpty());
}

TEST(DraftTest, ExplicitLineFormattingPreservesTechnicalValues) {
  const QString draft = QStringLiteral("FW 7.6.9\n192.0.2.1:443\nFW 7.6.9");
  EXPECT_FALSE(SafeSelection(draft));
  EXPECT_FALSE(SafeRuleSelection("proof", draft));
  EXPECT_TRUE(SafeRuleSelection("numbered", draft));
  EXPECT_TRUE(IsLocalRule("checklist"));
  EXPECT_FALSE(IsLocalRule("proof"));
  EXPECT_EQ(Suggestions("numbered", draft),
            QStringList{QStringLiteral("1. FW 7.6.9\n2. 192.0.2.1:443\n3. FW 7.6.9")});
  EXPECT_EQ(Suggestions("checklist", draft),
            QStringList{QStringLiteral("□ FW 7.6.9\n□ 192.0.2.1:443\n□ FW 7.6.9")});
  EXPECT_EQ(Suggestions("unique-lines", draft),
            QStringList{QStringLiteral("FW 7.6.9\n192.0.2.1:443")});
  EXPECT_EQ(Suggestions("tidy-lines", QStringLiteral("\n  接続確認  \n\n\nSW01\tGi1/0/1　\n")),
            QStringList{QStringLiteral("  接続確認\n\nSW01\tGi1/0/1")});
  EXPECT_TRUE(Suggestions("unique-lines", "FW 7.6.9\nFW 7.6.8").isEmpty());
  EXPECT_FALSE(SafeRuleSelection("tidy-lines", "パスワード：1234"));
  EXPECT_FALSE(SafeRuleSelection("numbered", QString(12001, QChar('a'))));
  EXPECT_FALSE(SafeRuleSelection("numbered", QStringLiteral("a\u202eb")));
}

TEST(DraftTest, LocalBusinessProseKeepsExactIdentifiersAndNumbers) {
  const auto input=QStringLiteral("FW 7.6.9 の確認をまず最初に行います。\n2026/12/23、30TBを確認しました。");
  EXPECT_FALSE(SafeRuleSelection("proof",input));
  EXPECT_TRUE(SafeRuleSelection("compact",input));
  EXPECT_EQ(Suggestions("compact",input),QStringList{QStringLiteral("FW 7.6.9 の確認を最初に行います。\n2026/12/23、30TBを確認しました。")});
  EXPECT_EQ(Suggestions("list",input),QStringList{QStringLiteral("・FW 7.6.9 の確認をまず最初に行います。\n・2026/12/23、30TBを確認しました。")});
  EXPECT_EQ(Suggestions("fix",QStringLiteral("192.0.2.1/24 を確認しました。ありがとうござます。")),
    QStringList{QStringLiteral("192.0.2.1/24 を確認しました。ありがとうございます。")});
  EXPECT_TRUE(Suggestions("compact",QStringLiteral("パスワード 1234 をまず最初に確認します。")).isEmpty());
  EXPECT_TRUE(Suggestions("fix",QStringLiteral("https://example.invalid を確認しました。ありがとうござます。")).isEmpty());
  EXPECT_TRUE(Suggestions("fix",QStringLiteral("C:\\test を確認しました。ありがとうござます。")).isEmpty());
}

TEST(DraftTest, StructuredBusinessNotesKeepOriginalContent) {
  const QString lines=QStringLiteral("結果：30TBを確認\n対象: FW 7.6.9\n作業内容：設定確認\n・192.0.2.1:443\n次回対応：12/29に再確認\n結果：差分なし");
  EXPECT_TRUE(IsLocalRule("work-report"));
  EXPECT_TRUE(SafeRuleSelection("work-report",lines));
  EXPECT_EQ(Suggestions("work-report",lines),QStringList{QStringLiteral("■ 対象\nFW 7.6.9\n\n■ 実施内容\n設定確認\n・192.0.2.1:443\n\n■ 結果\n30TBを確認\n差分なし\n\n■ 次の対応\n12/29に再確認")});
  const QString minutes=QStringLiteral("【決定事項】A案で進める\n出席者: 山田\n議題：検証\nTODO：12/29に再確認");
  EXPECT_EQ(Suggestions("meeting-notes",minutes),QStringList{QStringLiteral("■ 参加者\n山田\n\n■ 議題\n検証\n\n■ 決定事項\nA案で進める\n\n■ 対応事項\n12/29に再確認")});
  EXPECT_TRUE(Suggestions("work-report",QStringLiteral("作業内容：確認\n未分類の内容")).isEmpty());
  EXPECT_TRUE(Suggestions("work-report",QStringLiteral("作業内容：確認\n結果：パスワード 1234")).isEmpty());
  EXPECT_TRUE(Suggestions("meeting-notes",QStringLiteral("確認しました。決定しました。")).isEmpty());
}

TEST(DraftTest, ReadOnlyAuditReportsPositionsWithoutChangingInput) {
  const QString source=QStringLiteral("（設定を確認。\n作業済みです。\n作業済みです。\nＰC001を確認。。");
  ASSERT_TRUE(IsLocalRule("draft-audit"));
  ASSERT_TRUE(SafeRuleSelection("draft-audit",source));
  const auto reports=Suggestions("draft-audit",source);
  ASSERT_EQ(reports.size(),1);
  EXPECT_TRUE(reports.front().contains(QStringLiteral("4件")));
  EXPECT_TRUE(reports.front().contains(QStringLiteral("1行 1文字目：閉じ括弧")));
  EXPECT_TRUE(reports.front().contains(QStringLiteral("3行 1文字目：連続する同一行")));
  EXPECT_TRUE(reports.front().contains(QStringLiteral("4行 1文字目：英数字の全角・半角混在")));
  EXPECT_TRUE(reports.front().contains(QStringLiteral("4行 10文字目：句読点の重複")));
  EXPECT_FALSE(reports.front().contains(QStringLiteral("ＰC001")));
  EXPECT_TRUE(Suggestions("draft-audit",QStringLiteral("FW 7.6.9（確認済み）")).front().contains(QStringLiteral("0件")));
  EXPECT_TRUE(Suggestions("draft-audit",QStringLiteral("認証コード：1234")).isEmpty());
}

TEST(DraftTest, CompareDraftsIsExactAndBounded) {
  const auto diff=CompareDrafts("確認してくたさい。","確認してください。");
  ASSERT_TRUE(diff);
  EXPECT_EQ(diff->removed,1);
  EXPECT_EQ(diff->inserted,1);
  std::string old_text,new_text;
  for(const auto& c:diff->chunks){
    if(c.change!=DraftChange::kInserted)old_text+=c.text;
    if(c.change!=DraftChange::kRemoved)new_text+=c.text;
  }
  EXPECT_EQ(old_text,"確認してくたさい。");
  EXPECT_EQ(new_text,"確認してください。");
  const auto wide=CompareDrafts(std::string(1500,'a'),std::string(1500,'b'));
  ASSERT_TRUE(wide);
  EXPECT_TRUE(wide->coarse);
  EXPECT_FALSE(CompareDrafts("\xff","valid"));
}

TEST(DraftTest, SelectiveReviewPreservesUnselectedTextExactly) {
  const std::string source="FW 7.6.9を確認してくたさい。\n192.0.2.1を確認しました。\nありがとうござます。";
  const std::string revised="FW 7.6.9を確認してください。\n192.0.2.1を確認しました。\nありがとうございます。";
  const auto plan=SelectableDraftChanges(source,revised);
  ASSERT_TRUE(plan);
  ASSERT_EQ(plan->edits.size(),2);
  EXPECT_EQ(plan->edits[0].original_line,1);
  EXPECT_EQ(plan->edits[1].original_line,3);
  EXPECT_EQ(ComposeSelectedDraft(*plan,source,revised,{true,false}),
      "FW 7.6.9を確認してください。\n192.0.2.1を確認しました。\nありがとうござます。");
  EXPECT_EQ(ComposeSelectedDraft(*plan,source,revised,{false,true}),
      "FW 7.6.9を確認してくたさい。\n192.0.2.1を確認しました。\nありがとうございます。");
  EXPECT_EQ(ComposeSelectedDraft(*plan,source,revised,{true,true}),revised);
  EXPECT_EQ(ComposeSelectedDraft(*plan,source,revised,{false,false}),source);
  EXPECT_FALSE(ComposeSelectedDraft(*plan,source+"追記",revised,{true,true}));
  EXPECT_FALSE(ComposeSelectedDraft(*plan,source,revised+"追記",{true,true}));
  EXPECT_FALSE(ComposeSelectedDraft(*plan,source,revised,{true}));
  auto damaged=*plan;
  damaged.edits.front().offset=source.size()+1;
  EXPECT_FALSE(ComposeSelectedDraft(damaged,source,revised,{true,true}));
  EXPECT_FALSE(SelectableDraftChanges(std::string(1500,'a'),std::string(1500,'b')));
  EXPECT_FALSE(SelectableDraftChanges("\xff","a"));
}

TEST(DraftTest, SelectiveReviewGroupsSpellingAndExplicitLineChanges) {
  auto plan=SelectableDraftChanges("aXあYb\n間の行\n消す\n末尾",
                                   "aMあNb\n間の行\n末尾");
  ASSERT_TRUE(plan);
  ASSERT_EQ(plan->edits.size(),2);
  EXPECT_EQ(ComposeSelectedDraft(*plan,plan->original,plan->revised,{true,false}),
            "aMあNb\n間の行\n消す\n末尾");
  EXPECT_EQ(ComposeSelectedDraft(*plan,plan->original,plan->revised,{false,true}),
            "aXあYb\n間の行\n末尾");
  std::string source,revised;
  for(int i=0;i<129;++i){source+="x12345";revised+="y12345";}
  EXPECT_FALSE(SelectableDraftChanges(source,revised));
}

TEST(DraftTest, SelectiveReviewWarnsAboutBundledValueChanges) {
  const auto plan=SelectableDraftChanges("対象は12台にで確定します","対象は34台で確定します");
  ASSERT_TRUE(plan);
  ASSERT_EQ(plan->edits.size(),1);
  EXPECT_TRUE(DraftReviewValueChanged(plan->edits.front()));
  EXPECT_FALSE(DraftReviewValueChanged(DraftEditGroup{0,1,1,"確認してくたさい","確認してください"}));
  EXPECT_TRUE(DraftReviewValueChanged(DraftEditGroup{0,1,1,"FW 7.6.9","FW 7.6.8"}));
}
TEST(DraftTest, ExplicitGlossaryReplacementDoesNotCascadeOrTouchIdentifiers) {
  ASSERT_TRUE(IsLocalRule("glossary"));
  EXPECT_TRUE(SafeRuleSelection("glossary",QStringLiteral("NAS\tNetwork Storage\nFW\tFirewall")));
  EXPECT_TRUE(SafeRuleSelection("glossary",QStringLiteral("FW 7.6.9を確認しました。NASの状態。")));
  EXPECT_FALSE(SafeRuleSelection("glossary",QStringLiteral("パスワード：1234")));
  EXPECT_FALSE(SafeRuleSelection("glossary",QStringLiteral("https://example.invalidを確認")));
  const auto rules=ParseDraftGlossary("ファイルサーバー\tファイルサーバ\r\nNAS\tNetwork Storage\nNAS製品\tNAS\nNetwork Storage\tNS");
  ASSERT_TRUE(rules);
  const auto result=ReplaceDraftGlossary("ファイルサーバーとNAS製品、NAS。NAS-01、myNAS、NAS_2、ＮＡＳ、Network Storage",*rules);
  ASSERT_TRUE(result);
  EXPECT_EQ(result->text,"ファイルサーバとNAS、Network Storage。NAS-01、myNAS、NAS_2、ＮＡＳ、NS");
  EXPECT_EQ(result->counts,(std::vector<size_t>{1,1,1,1}));
  EXPECT_EQ(result->total,4);
  EXPECT_FALSE(ParseDraftGlossary("A\tB\nA\tC"));
  EXPECT_FALSE(ParseDraftGlossary("A\t"));
  EXPECT_FALSE(ParseDraftGlossary("　\tB"));
  EXPECT_FALSE(ParseDraftGlossary("A\tB\tC"));
  EXPECT_FALSE(ParseDraftGlossary("A\tA"));
  EXPECT_FALSE(ParseDraftGlossary("A\t\xff"));
  EXPECT_FALSE(ReplaceDraftGlossary(std::string(32769,'a'),*rules));
}

TEST(DraftTest, ExplicitGlossaryCanHoldOverlapsInSelectedDraft) {
  const auto rules=ParseDraftGlossary("NAS\tNetwork Storage\nNAS製品\tNAS\nバックアップ\tBackup");
  ASSERT_TRUE(rules);
  const auto source="NAS製品とNAS、NAS-01、バックアップ";
  const auto ordinary=ReplaceDraftGlossary(source,*rules);
  ASSERT_TRUE(ordinary);
  EXPECT_EQ(ordinary->text,"NASとNetwork Storage、NAS-01、Backup");
  const auto strict=ReplaceDraftGlossary(source,*rules,true);
  ASSERT_TRUE(strict);
  EXPECT_EQ(strict->text,"NAS製品とNetwork Storage、NAS-01、Backup");
  EXPECT_EQ(strict->total,2);
  EXPECT_EQ(strict->held,2);
  EXPECT_EQ(strict->conflict_groups,1);
  EXPECT_EQ(strict->held_counts,(std::vector<size_t>{1,1,0}));
  const auto literal=ParseDraftGlossary("AA\tB");
  ASSERT_TRUE(literal);
  const auto hold=ReplaceDraftGlossary("AAA",*literal,true);
  ASSERT_TRUE(hold);EXPECT_EQ(hold->text,"AAA");  // identifier boundary means no matches
}

TEST(DraftTest, OllamaLocalOnlyGateRejectsCloudRemoteAndMalformedModels) {
  const std::string digest(64,'a');
  auto allow=[&](bool local,std::string_view name,std::string_view model,
                 std::string_view remote="",std::string_view host="",std::string_view format="gguf",
                 double size=1048576,std::string_view hash=""){
    return ValidLocalModelRecord(local,name,model,remote,host,format,hash.empty()?digest:hash,size);
  };
  EXPECT_TRUE(allow(true,"qwen3.5:0.8b","qwen3.5:0.8b"));
  EXPECT_TRUE(allow(true,"library/llm:Q4_K_M","library/llm:Q4_K_M"));
  EXPECT_FALSE(allow(false,"qwen3:1b","qwen3:1b"));
  EXPECT_FALSE(allow(true,"qwen3:cloud","qwen3:cloud"));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:1b","remote"));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:1b","","remote"));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:latest"));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:1b","","","safetensors"));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:1b","","","gguf",1));
  EXPECT_FALSE(allow(true,"qwen3:1b","qwen3:1b","","","gguf",1048576,"wrong"));
  EXPECT_TRUE(SafeRuleSelection("ollama-proof",QStringLiteral("確認してくたさい。")));
  EXPECT_FALSE(SafeRuleSelection("ollama-proof",QStringLiteral("認証コードは１２３４です。")));
  EXPECT_FALSE(SafePreview("ollama-proof","English output"));
  EXPECT_TRUE(SafePreview("ollama-proof",QStringLiteral("確認してください。")));
}
TEST(DraftTest, OllamaRuntimePresetsAndMeasuredSpeed) {
  const auto* standard=FindOllamaRuntimePreset("standard");
  const auto* light=FindOllamaRuntimePreset("light");
  const auto* longer=FindOllamaRuntimePreset("long");
  ASSERT_TRUE(standard&&light&&longer);
  EXPECT_EQ(standard->context,4096); EXPECT_EQ(standard->predict,512);
  EXPECT_EQ(standard->timeout_ms,90000);
  EXPECT_EQ(light->context,2048); EXPECT_EQ(light->predict,256);
  EXPECT_EQ(light->timeout_ms,180000);
  EXPECT_EQ(longer->context,8192); EXPECT_EQ(longer->predict,1024);
  EXPECT_FALSE(FindOllamaRuntimePreset("arbitrary"));
  for(const auto& preset:kOllamaRuntimePresets){
    EXPECT_FALSE(ValidOllamaInputSize(preset,0));
    EXPECT_TRUE(ValidOllamaInputSize(preset,preset.input_bytes));
    EXPECT_FALSE(ValidOllamaInputSize(preset,preset.input_bytes+1));
    EXPECT_EQ(OllamaMeasuredTokensPerSecond(preset,120,30000000000.0),4.0);
    EXPECT_FALSE(OllamaMeasuredTokensPerSecond(preset,preset.predict+1,1e9));
    EXPECT_FALSE(OllamaMeasuredTokensPerSecond(preset,1.5,1e9));
    EXPECT_FALSE(OllamaMeasuredTokensPerSecond(preset,10,0));
    EXPECT_FALSE(OllamaMeasuredTokensPerSecond(preset,10,1e15));
  }
}
TEST(DraftTest, OllamaExplicitCatalogTranslationAndBusinessModes) {
  EXPECT_EQ(kOllamaTasks.size(),21);
  for(const auto& task:kOllamaTasks){
    EXPECT_EQ(FindOllamaTask(task.id),&task);
    EXPECT_TRUE(OllamaInstruction(task.id).starts_with(task.instruction));
    const auto id=QString::fromUtf8(task.id.data());
    const auto japanese=QStringLiteral("明日の会議について。");
    if(OllamaTaskEnglishSource(task.id)){
      EXPECT_FALSE(SafeRuleSelection(id,japanese));
      EXPECT_TRUE(SafeRuleSelection(id,"Please review NAS-01 at 08:15."));
      EXPECT_FALSE(SafeRuleSelection(id,"Please review the report."));
      EXPECT_FALSE(SafeRuleSelection(id,"Please review the password for NAS-01."));
      EXPECT_FALSE(SafeRuleSelection(id,"Please review NAS-01. 明日の会議。"));
    }else{
      EXPECT_TRUE(SafeRuleSelection(id,japanese));
    }
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(task.id.data()),QStringLiteral("認証コードは１２３４です。")));
  }
  EXPECT_FALSE(FindOllamaTask("ollama-custom"));
  EXPECT_FALSE(SafeRuleSelection("ollama-custom","plain"));
  EXPECT_FALSE(SafePreview("ollama-custom",QStringLiteral("明日です。")));
  EXPECT_TRUE(SafePreview("ollama-en","Please confirm tomorrow."));
  EXPECT_TRUE(SafePreview("ollama-tw",QStringLiteral("請確認明天的會議。")));
  EXPECT_TRUE(SafePreview("ollama-ko",QStringLiteral("내일 회의를 확인해 주세요.")));
  EXPECT_TRUE(SafePreview("ollama-ja",QStringLiteral("明日の会議をご確認ください。")));
  EXPECT_FALSE(SafePreview("ollama-en",QStringLiteral("明日の会議をご確認ください。")));
  EXPECT_FALSE(SafePreview("ollama-tw",QStringLiteral("明日の会議をご確認ください。")));
  EXPECT_FALSE(SafePreview("ollama-ko","Please confirm tomorrow."));
  for(auto id:{"ollama-mail","ollama-summary","ollama-bullets","ollama-ja","ollama-en","ollama-tw","ollama-ko"}){
    ASSERT_TRUE(FindOllamaTask(id));EXPECT_FALSE(FindOllamaTask(id)->reviewable);
  }
  EXPECT_TRUE(FindOllamaTask("ollama-proof")->reviewable);
}
TEST(DraftTest, ProtectedOllamaBusinessTextPreservesOrderedValues) {
  const auto plan=MaskOllamaValues("FW 7.6.9、2026/12/25にNAS-01を確認してくたさい。１２台、30TB、192.0.2.1。");
  ASSERT_TRUE(plan);
  EXPECT_EQ(plan->values,(std::vector<std::string>{"FW","7.6.9","2026/12/25","NAS-01","１２","30TB","192.0.2.1"}));
  EXPECT_EQ(plan->masked,"【REKEYAA】 【REKEYAB】、【REKEYAC】に【REKEYAD】を確認してくたさい。【REKEYAE】台、【REKEYAF】、【REKEYAG】。");
  auto corrected=plan->masked;
  corrected.replace(corrected.find("くたさい"),std::string("くたさい").size(),"ください");
  EXPECT_EQ(RestoreOllamaValues(*plan,corrected),"FW 7.6.9、2026/12/25にNAS-01を確認してください。１２台、30TB、192.0.2.1。");
  EXPECT_FALSE(RestoreOllamaValues(*plan,corrected+"99"));
  EXPECT_FALSE(RestoreOllamaValues(*plan,corrected+"【REKEYAA】"));
  EXPECT_FALSE(RestoreOllamaValues(*plan,"確認してください。"));
  EXPECT_FALSE(SafeRuleSelection("ollama-proof",QStringLiteral("FW 7.6.9を確認してください。")));
  EXPECT_TRUE(SafeRuleSelection("ollama-protected",QStringLiteral("FW 7.6.9を確認してください。")));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected",QStringLiteral("パスワードは1234です。")));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected",QStringLiteral("netshで確認します。")));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected",QStringLiteral("https://example.invalidを確認します。")));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected",QStringLiteral("管理番号【REKEYAA】を確認します。")));
}
TEST(DraftTest, ProtectedBusinessSummaryMailAndBullets) {
  const QString source=QStringLiteral("検証環境のバックアップは08:15に完了。対象は120件。うち2件は権限確認が必要。結果は担当者が確認後に共有予定。");
  const auto bytes=source.toUtf8();
  const auto plan=MaskOllamaValues(std::string_view(bytes.constData(),bytes.size()));
  ASSERT_TRUE(plan);
  EXPECT_EQ(plan->values,(std::vector<std::string>{"08:15","120","2"}));
  for(auto id:{"ollama-protected","ollama-protected-summary","ollama-protected-mail","ollama-protected-bullets"}){
    ASSERT_TRUE(OllamaTaskProtectsValues(id));
    EXPECT_FALSE(FindOllamaTask(id)->reviewable);
    EXPECT_TRUE(OllamaInstruction(id).find("Copy every marker verbatim")!=std::string::npos);
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),source));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("パスワードは1234です。")));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("netshで確認します。")));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("https://example.invalidを確認します。")));
    EXPECT_FALSE(RestoreOllamaValues(*plan,"完了しました。"));
    EXPECT_FALSE(RestoreOllamaValues(*plan,"【REKEYAB】と【REKEYAA】、【REKEYAC】。"));
    EXPECT_FALSE(RestoreOllamaValues(*plan,plan->masked+"【REKEYAA】"));
    EXPECT_FALSE(RestoreOllamaValues(*plan,plan->masked+"99"));
  }
  EXPECT_EQ(RestoreOllamaValues(*plan,"バックアップは【REKEYAA】に完了、【REKEYAB】件中【REKEYAC】件は権限確認が必要です。担当者の確認後に共有予定です。"),
      "バックアップは08:15に完了、120件中2件は権限確認が必要です。担当者の確認後に共有予定です。");
  for(auto id:{"ollama-summary","ollama-mail","ollama-bullets","ollama-protected-custom"}){
    EXPECT_FALSE(OllamaTaskProtectsValues(id));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),source));
  }
}
TEST(DraftTest, ProtectedCjkTranslationsRestoreOrderedTerms) {
  const auto source=QStringLiteral("NAS-01は08:15に完了しました。120件中2件は未確認です。");
  const auto bytes=source.toUtf8();
  const auto plan=MaskOllamaValues(std::string_view(bytes.constData(),bytes.size()));
  ASSERT_TRUE(plan);
  EXPECT_EQ(plan->values,(std::vector<std::string>{"NAS-01","08:15","120","2"}));
  for (auto id:{"ollama-protected-translate-ja","ollama-protected-translate-en",
               "ollama-protected-translate-tw","ollama-protected-translate-ko"}) {
    ASSERT_TRUE(OllamaTaskIsProtectedTranslation(id));EXPECT_TRUE(OllamaTaskProtectsValues(id));
    EXPECT_FALSE(FindOllamaTask(id)->reviewable);
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),source));
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("備份已於08:15完成。")));
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("백업은 08:15에 완료되었습니다.")));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),"Backup completed at 08:15."));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("パスワードは1234です。")));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("https://example.invalidを確認した。")));
  }
  const std::string en="For 【REKEYAA】, the backup completed at 【REKEYAB】, and of 【REKEYAC】 items, 【REKEYAD】 remain unverified.";
  EXPECT_TRUE(SafeSelection(QString::fromStdString(en)));
  const auto en_ok=RestoreOllamaEnglishValues(*plan,en);
  ASSERT_TRUE(en_ok);
  EXPECT_EQ(*en_ok,"For NAS-01, the backup completed at 08:15, and of 120 items, 2 remain unverified.");
  EXPECT_TRUE(SafePreview("ollama-protected-translate-en",QString::fromStdString(*en_ok)));
  EXPECT_TRUE(OllamaProtectedAllowsEnglish("ollama-protected-translate-en"));
  EXPECT_FALSE(OllamaProtectedAllowsEnglish("ollama-protected-translate-tw"));
  EXPECT_FALSE(RestoreOllamaValues(*plan,en));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,en+" 99"));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,en+" １２"));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,en+" 【REKEYAA】"));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,"For 【REKEYAB】 and 【REKEYAA】, 【REKEYAC】 items, 【REKEYAD】 unverified."));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,"For 【REKEYAA】suffix, at 【REKEYAB】, 【REKEYAC】 items, 【REKEYAD】 unverified."));
  EXPECT_FALSE(RestoreOllamaEnglishValues(*plan,"For 【REKEYAA】【REKEYAB】, 【REKEYAC】 items, 【REKEYAD】 unverified."));
  EXPECT_EQ(RestoreOllamaValues(*plan,"【REKEYAA】於【REKEYAB】完成，總計【REKEYAC】件，其中【REKEYAD】件尚未確認。"),
      "NAS-01於08:15完成，總計120件，其中2件尚未確認。");
  EXPECT_EQ(RestoreOllamaValues(*plan,"【REKEYAA】은 【REKEYAB】에 완료했습니다. 【REKEYAC】건 중 【REKEYAD】건은 미확인입니다."),
      "NAS-01은 08:15에 완료했습니다. 120건 중 2건은 미확인입니다.");
}

TEST(DraftTest, ProtectedEnglishSourceTranslationMasksIdentifiers) {
  const std::string source="Please review NAS-01 at 08:15. There are 120 items.";
  for(auto id:{"ollama-protected-from-en-ja","ollama-protected-from-en-tw","ollama-protected-from-en-ko"}){
    EXPECT_TRUE(OllamaTaskEnglishSource(id));
    EXPECT_TRUE(OllamaTaskProtectsValues(id));
    EXPECT_FALSE(FindOllamaTask(id)->reviewable);
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),QString::fromStdString(source)));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),"Please review the password for NAS-01."));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),"Please check https://example.invalid and NAS-01."));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),"Please review the report."));
    auto plan=MaskOllamaTaskValues(id,source);ASSERT_TRUE(plan);
    EXPECT_EQ(plan->values,(std::vector<std::string>{"NAS-01","08:15","120"}));
    EXPECT_EQ(plan->masked,"Please review 【REKEYAA】 at 【REKEYAB】. There are 【REKEYAC】 items.");
    EXPECT_EQ(RestoreOllamaValues(*plan,"【REKEYAA】を【REKEYAB】に確認してください。全【REKEYAC】件です。"),
      "NAS-01を08:15に確認してください。全120件です。");
    EXPECT_FALSE(RestoreOllamaValues(*plan,"【REKEYAA】を【REKEYAB】に確認してください。全【REKEYAC】件です。99"));
    EXPECT_FALSE(RestoreOllamaValues(*plan,"【REKEYAB】と【REKEYAA】、【REKEYAC】件。"));
  }
}
TEST(DraftTest, ProtectedJapaneseBusinessExplicitCjkTerms) {
  const std::string source="東日本拠点の山田太郎さんがNAS検証を120件確認。東日本拠点へ報告する。";
  const std::string terms="東日本拠点\n山田太郎\nNAS検証";
  for(const auto id:{"ollama-protected","ollama-protected-summary","ollama-protected-mail","ollama-protected-bullets"}){
    EXPECT_TRUE(OllamaTaskAcceptsLiteralTerms(id));
    const auto plan=MaskOllamaTaskValues(id,source,terms);ASSERT_TRUE(plan);
    EXPECT_EQ(plan->values,(std::vector<std::string>{"東日本拠点","山田太郎","NAS検証","120","東日本拠点"}));
    EXPECT_EQ(plan->masked,"【REKEYAA】の【REKEYAB】さんが【REKEYAC】を【REKEYAD】件確認。【REKEYAE】へ報告する。");
    EXPECT_EQ(RestoreOllamaValues(*plan,plan->masked),source);
    const std::string revised="【REKEYAA】の【REKEYAB】さんは、【REKEYAC】を【REKEYAD】件確認しました。【REKEYAE】へ報告します。";
    EXPECT_EQ(RestoreOllamaValues(*plan,revised),"東日本拠点の山田太郎さんは、NAS検証を120件確認しました。東日本拠点へ報告します。");
    EXPECT_FALSE(RestoreOllamaValues(*plan,revised+"東日本拠点"));
    EXPECT_FALSE(RestoreOllamaValues(*plan,revised+" 99"));
    EXPECT_FALSE(MaskOllamaTaskValues(id,source,"東日本\n東日本拠点"));
    EXPECT_FALSE(MaskOllamaTaskValues(id,source,"山田太郎\n山田太郎"));
    EXPECT_FALSE(MaskOllamaTaskValues(id,source,"未登録名称"));
    EXPECT_TRUE(SafeRuleSelection(QString::fromUtf8(id),QString::fromStdString(source),QString::fromStdString(terms)));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("パスワードは1234です。"),QStringLiteral("パスワード")));
    EXPECT_FALSE(SafeRuleSelection(QString::fromUtf8(id),QStringLiteral("https://example.invalidを確認。"),QStringLiteral("確認")));
  }
  EXPECT_FALSE(MaskOllamaTaskValues("ollama-protected","XNAS検証を行った。","NAS検証"));
  EXPECT_TRUE(SafeRuleSelection("ollama-protected-translate-en",QString::fromStdString(source),QString::fromStdString(terms)));
  EXPECT_FALSE(SafeRuleSelection("ollama-proof",QString::fromStdString(source),QString::fromStdString(terms)));
}

TEST(DraftTest, ProtectedBusinessManualEditsRetainEveryOrderedValue) {
  const QString source=QStringLiteral("東日本拠点の機器 DEV-0017 を3台確認。西日本拠点には未連絡。");
  const QString names=QStringLiteral("東日本拠点\n西日本拠点");
  const QString result=QStringLiteral("東日本拠点の機器 DEV-0017 を3台確認しました。西日本拠点にはまだ連絡していません。");
  for(const auto* id:{"ollama-protected","ollama-protected-summary","ollama-protected-mail","ollama-protected-bullets"}) {
    ASSERT_TRUE(SafeRuleSelection(id,source,names));
    EXPECT_TRUE(SafeResultPreview(id,result,source,names));
    for(const auto& [from,to]:std::array<std::pair<QString,QString>,5>{{
      {"DEV-0017","DEV-0018"},{"3台","4台"},{"東日本拠点","東本拠点"},
      {"西日本拠点","東日本拠点"},{"3台","３台"}}}){
      auto changed=result;changed.replace(from,to);
      EXPECT_FALSE(SafeResultPreview(id,changed,source,names));
    }
    EXPECT_FALSE(SafeResultPreview(id,result+QStringLiteral(" 2台を追加します。"),source,names));
    EXPECT_FALSE(SafeResultPreview(id,result+QStringLiteral(" ٢台を追加します。"),source,names));
    EXPECT_FALSE(SafeResultPreview(id,result+QStringLiteral("西日本拠点"),source,names));
    EXPECT_TRUE(SafeResultPreview(id,result,source,{}));
    auto changed=result;changed.replace("3台","4台");
    EXPECT_FALSE(SafeResultPreview(id,changed,source,{}));
  }
}

TEST(DraftTest, ProtectedCjkLiteralTranslationPreview) {
  const QString source=QStringLiteral("サーバー運用部の山田太郎さんがNAS検証を120件確認。サーバー運用部に報告する。");
  const QString terms=QStringLiteral("サーバー運用部\n山田太郎\nNAS検証");
  const QString en=QStringLiteral("The サーバー運用部 team member 山田太郎 verified NAS検証 for 120 items. Report to サーバー運用部 next.");
  const QString tw=QStringLiteral("サーバー運用部的山田太郎已確認NAS検証共120件，接著向サーバー運用部報告。");
  const QString ko=QStringLiteral("サーバー運用部의 山田太郎님이 NAS検証을 120건 확인했습니다. サーバー運用部에 보고합니다.");
  const QString ja=QStringLiteral("サーバー運用部の山田太郎さんがNAS検証を120件確認しました。サーバー運用部に報告します。");
  for(const auto& [id,output]:std::array<std::pair<QString,QString>,4>{{
      {"ollama-protected-translate-en",en},{"ollama-protected-translate-tw",tw},
      {"ollama-protected-translate-ko",ko},{"ollama-protected-translate-ja",ja}}}){
    EXPECT_TRUE(SafeRuleSelection(id,source,terms));
    EXPECT_TRUE(SafeResultPreview(id,output,source,terms));
    EXPECT_FALSE(SafeResultPreview(id,output+QStringLiteral("山田太郎"),source,terms));
    auto changed=output;changed.replace(QStringLiteral("山田太郎"),QStringLiteral("山田次郎"));
    EXPECT_FALSE(SafeResultPreview(id,changed,source,terms));
    EXPECT_FALSE(SafeResultPreview(id,QStringLiteral("サーバー運用部 山田太郎 NAS検証 120 サーバー運用部"),source,terms));
    EXPECT_FALSE(SafeRuleSelection(id,QStringLiteral("山田太郎120"),QStringLiteral("山田太郎")));
  }
  EXPECT_FALSE(SafeResultPreview("ollama-protected-translate-en",en+QStringLiteral("未確認"),source,terms));
  EXPECT_FALSE(SafePreview("ollama-protected-translate-en",en));
  EXPECT_FALSE(SafeResultPreview("ollama-protected-translate-en",en,source,{}));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected-translate-en",QStringLiteral("https://example.invalidを山田太郎が確認。"),QStringLiteral("山田太郎")));
}
TEST(DraftTest, ProtectedEnglishSourceExplicitNames) {
  const std::string source="Please send the report to Acme Corp and Alice at 08:15. Contact Acme Corp.";
  const auto plan=MaskOllamaEnglishSource(source,"Acme Corp\nAlice");
  ASSERT_TRUE(plan);EXPECT_EQ(plan->values,(std::vector<std::string>{"Acme Corp","Alice","08:15","Acme Corp"}));
  EXPECT_EQ(plan->masked,"Please send the report to 【REKEYAA】 and 【REKEYAB】 at 【REKEYAC】. Contact 【REKEYAD】.");
  EXPECT_EQ(RestoreOllamaValues(*plan,"【REKEYAA】と【REKEYAB】に【REKEYAC】に送ってください。【REKEYAD】に連絡します。"),
    "Acme CorpとAliceに08:15に送ってください。Acme Corpに連絡します。");
  EXPECT_FALSE(MaskOllamaEnglishSource(source,"Acme\nAcme Corp"));
  EXPECT_FALSE(MaskOllamaEnglishSource(source,"acme Corp"));
  EXPECT_FALSE(MaskOllamaEnglishSource(source,"Acme Corp\nAcme Corp"));
  EXPECT_FALSE(RestoreOllamaValues(*plan,"【REKEYAA】【REKEYAB】に【REKEYAC】に送ってください。【REKEYAD】に連絡します。"));
  EXPECT_TRUE(SafeRuleSelection("ollama-protected-from-en-ja",QString::fromStdString(source),"Acme Corp\nAlice"));
  EXPECT_FALSE(SafeRuleSelection("ollama-protected-from-en-ja","Please review the password for Acme Corp.","Acme Corp"));
}
TEST(DraftTest, ExplicitProtectedLiteralPickerDoesNotGuessOrOverwrite) {
  const auto source=QStringLiteral("「東日本拠点」の機器 DEV-0017 を3台確認し、『西日本拠点』に報告します。");
  const QStringList expected={QStringLiteral("東日本拠点"),QStringLiteral("西日本拠点")};
  EXPECT_EQ(QuotedProtectedLiterals("ollama-protected",source,{}),expected);
  auto result=AddProtectedLiterals("ollama-protected",source,{},expected);
  ASSERT_TRUE(result.valid);EXPECT_EQ(result.added,2);
  EXPECT_EQ(result.terms,expected.join('\n'));
  EXPECT_TRUE(SafeRuleSelection("ollama-protected",source,result.terms));
  auto duplicate=AddProtectedLiterals("ollama-protected",source,result.terms,expected);
  EXPECT_TRUE(duplicate.valid);EXPECT_EQ(duplicate.added,0);EXPECT_EQ(duplicate.terms,result.terms);
  EXPECT_FALSE(AddProtectedLiterals("ollama-protected",source,result.terms,{QStringLiteral("東日本")}).valid);
  EXPECT_FALSE(AddProtectedLiterals("ollama-protected",source,result.terms,{QStringLiteral("不存在")}).valid);
  EXPECT_FALSE(AddProtectedLiterals("ollama-protected",source,{}, {QStringLiteral("東日本拠点\n西日本拠点")}).valid);
  EXPECT_FALSE(AddProtectedLiterals("ollama-proof",source,{},expected).valid);
  EXPECT_TRUE(QuotedProtectedLiterals("ollama-protected",QStringLiteral("東日本拠点を確認します。"),{}).isEmpty());
  EXPECT_TRUE(QuotedProtectedLiterals("ollama-protected",source+QStringLiteral("パスワード"),{}).isEmpty());
  const auto english=QStringLiteral("Please send the report to \"Acme Corp\" and \"Alice\" at 08:15.");
  const QStringList names={"Acme Corp","Alice"};
  EXPECT_EQ(QuotedProtectedLiterals("ollama-protected-from-en-ja",english,{}),names);
  EXPECT_TRUE(AddProtectedLiterals("ollama-protected-from-en-ja",english,{},names).valid);
}
TEST(DraftTest, StructuredQuickReplyPreservesExplicitScheduleAndValues) {
  const auto r=Suggestions("quick-reply",QStringLiteral("種類：日程\n第一希望：7日\n調整可能：8日\n同席：田中さん"));
  ASSERT_EQ(r.size(),3);
  EXPECT_EQ(r.first(),QStringLiteral("ご連絡ありがとうございます。\n第一希望は7日です。\n8日でも調整可能です。\n田中さんも同席させていただけますでしょうか。\nよろしくお願いいたします。"));
  for(const auto& item:r){EXPECT_EQ(item.count(QStringLiteral("7日")),1);EXPECT_EQ(item.count(QStringLiteral("8日")),1);EXPECT_EQ(item.count(QStringLiteral("田中さん")),1);}
  EXPECT_FALSE(Suggestions("quick-reply",QStringLiteral("種類：受領\n受領物：資料")).isEmpty());
  EXPECT_FALSE(Suggestions("quick-reply",QStringLiteral("種類：確認\n確認対象：SW-01\n確認結果：異常なし")).isEmpty());
  EXPECT_FALSE(Suggestions("quick-reply",QStringLiteral("種類：依頼\n依頼事項：資料をご確認ください。\n期限：12/28")).isEmpty());
  EXPECT_TRUE(Suggestions("quick-reply",QStringLiteral("種類：日程\n第一希望：7日\n第一希望：8日")).isEmpty());
  EXPECT_TRUE(Suggestions("quick-reply",QStringLiteral("種類：日程\n第一希望：7日\n期限：8日")).isEmpty());
  EXPECT_TRUE(Suggestions("quick-reply",QStringLiteral("種類：受領\n受領物：パスワード")).isEmpty());
}
TEST(DraftTest, StructuredMemoTemplatesAndExplicitEmptyOptionalCleanup) {
  using namespace structured_notes;
  ASSERT_TRUE(StructuredMemoTemplate("work-report"));ASSERT_TRUE(StructuredMemoTemplate("meeting-notes"));
  ASSERT_TRUE(StructuredMemoTemplate("task-register"));ASSERT_TRUE(StructuredMemoTemplate("verification-register"));
  EXPECT_FALSE(StructuredMemoTemplate("proof"));
  const auto task=RemoveEmptyMemoOptionalFields("課題：PC-001\r\n担当：\r\n期限：0017\r\n状態：\r\n対応：確認","task-register");
  ASSERT_TRUE(task);EXPECT_EQ(task->removed,2);EXPECT_EQ(task->text,"課題：PC-001\r\n期限：0017\r\n対応：確認");
  EXPECT_TRUE(CanAppendMemoRecord(task->text,"task-register"));
  EXPECT_FALSE(RemoveEmptyMemoOptionalFields("課題：確認\n状態：\n状態：未着手","task-register"));
  EXPECT_FALSE(RemoveEmptyMemoOptionalFields("課題：\n担当：","task-register"));
  EXPECT_FALSE(RemoveEmptyMemoOptionalFields("課題：確認\n期限：=1+2\n状態：","task-register"));
  EXPECT_FALSE(RemoveEmptyMemoOptionalFields("課題：確認\n担当：　","task-register"));
  const auto check=RemoveEmptyMemoOptionalFields("検証項目：端末\n対象：PC-001\n判定：\n根拠：","verification-register");
  ASSERT_TRUE(check);const auto result=BuildVerificationRegister(check->text);ASSERT_TRUE(result);
  EXPECT_EQ(result->counts[5],1);EXPECT_EQ(result->judged_without_evidence,0);
  EXPECT_FALSE(Suggestions("task-register",QStringLiteral("課題：確認\n状態：")).size());
}
TEST(DraftTest, RegisterTableImportPreservesExplicitCellsAndRejectsUnknownColumns) {
  using namespace structured_notes;
  const auto task=RegisterTableToMemo("期限\t課題\t状態\t補足\r\n0017\tPC-001\t\t  原文\r\n\tPC-002\t完了\t","task-register");
  ASSERT_TRUE(task);EXPECT_EQ(task->rows,2);
  const auto out=BuildTaskRegister(task->text);ASSERT_TRUE(out);
  EXPECT_EQ(out->rows[0][0],"PC-001");EXPECT_EQ(out->rows[0][2],"0017");
  EXPECT_EQ(out->rows[0][5],"  原文");EXPECT_EQ(out->rows[1][3],"完了");
  EXPECT_EQ(out->rows[1][2],"");
  const auto check=RegisterTableToMemo("No.\t根拠\t判定\t検証項目\n1\t0001\tNG\t端末\n2\t\t\t端末","verification-register");
  ASSERT_TRUE(check);const auto result=BuildVerificationRegister(check->text);ASSERT_TRUE(result);
  EXPECT_EQ(result->counts[1],1);EXPECT_EQ(result->counts[5],1);
  EXPECT_EQ(result->rows[0][6],"0001");
  for(const auto bad:{"課題\t課題\nA\tB","不明\t課題\nA\tB","課題\t期限\n\t0001","課題\t期限\nA\t=1+2","課題\t期限\nA","課題\t期限\nA\tB\n\n"})
    EXPECT_FALSE(RegisterTableToMemo(bad,"task-register"));
  EXPECT_FALSE(RegisterTableToMemo("No.\t検証項目\n7\t端末","verification-register"));
  EXPECT_FALSE(RegisterTableToMemo("検証項目\t判定\n端末\tたぶん成功","verification-register"));
}
TEST(DraftTest, TaskRegisterProducesFourReadOnlyExportFormats) {
  const auto source=QStringLiteral("課題：FW-01設定確認\n期限：2026/12/29\n担当：田中\n状態：未着手\n課題：NAS-002\n対応：設定の確認");
  const auto r=Suggestions("task-register",source);
  ASSERT_EQ(r.size(),4);
  EXPECT_EQ(r.at(0),QStringLiteral("課題\t担当\t期限\t状態\t対応\t補足\nFW-01設定確認\t田中\t2026/12/29\t未着手\t\t\nNAS-002\t\t\t\t設定の確認\t"));
  EXPECT_EQ(r.at(1),QStringLiteral("■ FW-01設定確認\n担当：田中\n期限：2026/12/29\n状態：未着手\n\n■ NAS-002\n対応：設定の確認"));
  EXPECT_TRUE(r[2].contains(QStringLiteral("引継ぎ対象：2件 / 全2件")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("【担当：田中】 1件")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("【担当未記入】 1件")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("No.2 NAS-002")));
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：設定\n担当：田中\n担当：佐藤")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("担当：田中\n課題：確認")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：確認\n期限：＝1＋2")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：確認\n補足：\u00a0=1+2")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：確認\n補足：左\u2028右")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：確認\n状態：")).isEmpty());
  EXPECT_TRUE(Suggestions("task-register",QStringLiteral("課題：パスワード")).isEmpty());
}
TEST(DraftTest, TaskHandoffKeepsExactOwnersAndAmbiguousStates) {
  using namespace structured_notes;
  const auto source=BuildTaskRegister("課題：確認\n担当：A\n状態：完了\n課題：確認\n担当：A\n期限：0017\n状態：保留\n課題：別件\n担当：B\n状態：中止\n課題：追加\n担当：A\n状態：完了予定\n課題：なし\n担当：未記入\n状態：対応済み\n課題：未割当");
  ASSERT_TRUE(source);const auto report=TaskHandoffReport(*source);ASSERT_TRUE(report);
  EXPECT_EQ(report->pending,4);EXPECT_EQ(report->completed,2);
  EXPECT_EQ(report->missing_owner,1);EXPECT_EQ(report->missing_due,3);EXPECT_EQ(report->missing_status,1);
  EXPECT_TRUE(report->text.find("【担当：A】 2件")!=std::string::npos);
  EXPECT_TRUE(report->text.find("期限：0017")!=std::string::npos);
  EXPECT_TRUE(report->text.find("No.4 追加")!=std::string::npos);
  EXPECT_TRUE(report->text.find("No.1 確認")==std::string::npos);
  EXPECT_TRUE(report->text.find("状態：中止")!=std::string::npos);
  EXPECT_TRUE(report->text.find("状態：完了予定")!=std::string::npos);
  EXPECT_TRUE(report->text.find("【担当未記入】")!=std::string::npos);
}
TEST(DraftTest, TaskDeadlineUsesExactFullCalendarDatesOnly) {
  using namespace structured_notes;
  EXPECT_EQ(ExplicitTaskDate("2028年2月29日"),20280229);
  EXPECT_EQ(ExplicitTaskDate("2026-12-09"),20261209);
  EXPECT_EQ(ExplicitTaskDate("2026/12/9"),20261209);
  for(const auto bad:{"2027/2/29","1900/2/29","12/9","2026/12-9","来週","2026年12月","2026/0/1","2026/12/9 午前"})
    EXPECT_FALSE(ExplicitTaskDate(bad));
  const auto original=QStringLiteral("課題：後\n期限：2026年12月20日\n状態：保留\n課題：前\n期限：2026-12-09\n担当：田中\n課題：同日\n期限：2026/12/9\n課題：不可\n期限：2027/2/29\n課題：相対\n期限：明日\n課題：空欄\n課題：終\n期限：2026/12/1\n状態：完了");
  const auto all=Suggestions("task-register",original);
  ASSERT_EQ(all.size(),4);
  EXPECT_TRUE(all[3].contains(QStringLiteral("年月日確定：3件 / 日付未確定：2件 / 期限空欄：1件")));
  EXPECT_LT(all[3].indexOf("No.2 前"),all[3].indexOf("No.3 同日"));
  EXPECT_LT(all[3].indexOf("No.3 同日"),all[3].indexOf("No.1 後"));
  EXPECT_TRUE(all[3].contains("期限：2027/2/29"));
  EXPECT_TRUE(all[3].contains("期限：明日"));
  EXPECT_FALSE(all[3].contains("No.7 終"));
}

TEST(DraftTest, VerificationRegisterDoesNotInferVerdictsOrOverwriteSource) {
  const auto source=QStringLiteral("検証項目：VPN接続\n対象：PC-001\n検証条件：社内\n期待結果：接続可能\n実際の結果：接続できた\n判定：OK\n根拠：記録0001\n検証項目：VPN接続\n対象：PC-002\n判定：NG\n検証項目：復元\n判定：未実施\n検証項目：別環境\n判定：要確認\n検証項目：保留案件\n判定：保留\n検証項目：追加項目\n実際の結果：動作した");
  const auto r=Suggestions("verification-register",source);
  ASSERT_EQ(r.size(),3);
  EXPECT_TRUE(r[0].startsWith(QStringLiteral("No.\t検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\t次の対応\t備考")));
  EXPECT_TRUE(r[0].contains(QStringLiteral("1\tVPN接続\tPC-001\t社内\t接続可能\t接続できた\tOK\t記録0001\t\t")));
  EXPECT_TRUE(r[0].contains(QStringLiteral("2\tVPN接続\tPC-002\t\t\t\tNG\t\t\t")));
  EXPECT_TRUE(r[1].contains(QStringLiteral("対象：6件 / 合格・OK 1件 / 不合格・NG 1件 / 未実施 1件 / 要確認 1件 / 保留 1件 / 判定未記入 1件")));
  EXPECT_TRUE(r[1].contains(QStringLiteral("実際の結果未記入 1件")));
  EXPECT_TRUE(r[1].contains(QStringLiteral("根拠未記入 1件")));
  EXPECT_TRUE(r[1].contains(QStringLiteral("実際の結果：動作した\n判定：未記入")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("再確認候補：5件 / 全6件")));
  EXPECT_FALSE(r[2].contains(QStringLiteral("No.1 VPN接続")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("No.2 VPN接続")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("入力判定：NG")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("判定未記入")));
  EXPECT_TRUE(r[2].contains(QStringLiteral("根拠未記入")));
  for(const auto& bad:{
      QStringLiteral("対象：PC-001\n検証項目：VPN"),
      QStringLiteral("検証項目：確認\n判定：成功だと思う"),
      QStringLiteral("検証項目：確認\n判定：合格\n判定：NG"),
      QStringLiteral("検証項目：確認\n期待結果："),
      QStringLiteral("検証項目：確認\n補足：未知"),
      QStringLiteral("検証項目：確認\n根拠：＝1＋2"),
      QStringLiteral("検証項目：確認\n根拠：\u00a0=1+2"),
      QStringLiteral("検証項目：確認\n根拠：改行\u2028危険"),
      QStringLiteral("検証項目：パスワード")
    })EXPECT_TRUE(Suggestions("verification-register",bad).isEmpty());
}
TEST(DraftTest, RejectMalformedAndWrongScripts) {
  EXPECT_FALSE(SafePreview("ja", "Not Japanese."));
  EXPECT_FALSE(SafePreview("en", "会議 is tomorrow."));
  EXPECT_FALSE(SafePreview("ko", "明日の회의は午後三時からです。"));
  EXPECT_FALSE(SafePreview("tw", "日本語です。"));
  EXPECT_TRUE(SafePreview("ja", "明日です。"));
  EXPECT_TRUE(SafePreview("ko", "안녕하세요."));
  EXPECT_TRUE(SafePreview("tw", "臺灣華語"));
  EXPECT_FALSE(SafePreview("proof", "<think>private"));
  EXPECT_FALSE(SafePreview("proof", QStringLiteral("foo\u202ebar")));
  EXPECT_FALSE(SafePreview("proof", QStringLiteral("a\0b")));
}
TEST(DraftTest, VerificationHandoffTransfersOnlyExplicitActions) {
  const auto input=QStringLiteral("検証項目\t対象\t検証条件\t判定\t次の対応\n接続\tPC-001\t社内\tNG\t\n接続\tPC-002\t社外\tOK\t 001を確認");
  ASSERT_TRUE(IsLocalRule("verification-handoff"));
  EXPECT_TRUE(AssistantTaskMatches("verification-handoff","検証記録→対応課題の引継ぎ","課題",1));
  const auto out=Suggestions("verification-handoff",input);ASSERT_EQ(out.size(),3);
  EXPECT_TRUE(out[0].contains("明記された対応 1件 / 次の対応未記入 1件"));
  EXPECT_TRUE(out[1].contains("対応：  001を確認"));
  EXPECT_FALSE(out[1].contains("PC-001"));
  EXPECT_TRUE(out[2].contains("接続\t\t\t\t 001を確認\t元検証No.2"));
  const auto register_result=Suggestions("task-register",out[1]);ASSERT_EQ(register_result.size(),4);
  EXPECT_EQ(register_result[0],out[2]);
  const auto zero=Suggestions("verification-handoff",QStringLiteral("検証項目：設定\n判定：NG"));
  ASSERT_EQ(zero.size(),1);EXPECT_TRUE(zero[0].contains("明記された対応 0件"));
  EXPECT_TRUE(Suggestions("verification-handoff",QStringLiteral("検証項目：端末\n次の対応：＝1")).isEmpty());
  EXPECT_TRUE(Suggestions("verification-handoff",QStringLiteral("検証項目：端末\n次の対応：パスワード")).isEmpty());
}

TEST(DraftTest, VerificationRunComparisonIsExactAndReadOnlyData) {
  const auto input=QStringLiteral("【前回】\n検証項目\t対象\t判定\t根拠\n接続\tPC-001\tNG\t001\n重複\t\tOK\t\n重複\t\tNG\t\n【今回】\n検証項目：接続\n対象：PC-001\n判定：OK\n根拠：002\n検証項目：重複\n判定：OK");
  ASSERT_TRUE(IsLocalRule("verification-compare"));
  EXPECT_TRUE(AssistantTaskMatches("verification-compare","検証表の前回・今回比較","差分",1));
  const auto out=Suggestions("verification-compare",input);
  ASSERT_EQ(out.size(),32);
  EXPECT_TRUE(out[0].contains("変更あり 1件"));
  EXPECT_TRUE(out[0].contains("比較保留 3行"));
  EXPECT_TRUE(out[0].contains("判定：前回「NG」 → 今回「OK」"));
  EXPECT_TRUE(out[1].contains("\t001\t002\t"));
  EXPECT_FALSE(out[2].contains("\n"));
  EXPECT_TRUE(out[3].contains("変更あり\t1\t1\t接続\tPC-001"));
  EXPECT_FALSE(out[3].contains("重複"));
  EXPECT_FALSE(out[4].contains("\n"));EXPECT_FALSE(out[5].contains("\n"));
  EXPECT_EQ(out[6].count(QChar('\n')),3);
  EXPECT_TRUE(out[6].contains("重複キー・比較保留\t2\t\t重複"));
  EXPECT_TRUE(out[6].contains("重複キー・比較保留\t\t2\t重複"));
  auto missing_cell=input;
  missing_cell.replace(QStringLiteral("重複\t\tOK\t\n"),QStringLiteral("重複\t\tOK\n"));
  EXPECT_TRUE(Suggestions("verification-compare",missing_cell).isEmpty());

  EXPECT_TRUE(Suggestions("verification-compare",input+"\n備考：＝1").isEmpty());
  EXPECT_TRUE(Suggestions("verification-compare",input+"\n備考：パスワード").isEmpty());
  EXPECT_TRUE(Suggestions("verification-compare","【前回】\n検証項目：端末").isEmpty());
}

TEST(DraftTest, VerificationComparisonExtractsEveryExactCategory) {
  const auto input=QStringLiteral("【前回】\n検証項目\t対象\t判定\t根拠\n一致\t001\tOK\t007\n変更\t001\tNG\t008\n前回のみ\t002\t保留\t\n重複\t001\tOK\t\n重複\t001\tNG\t\n【今回】\n検証項目\t対象\t判定\t根拠\n変更\t001\tOK\t009\n今回のみ\t003\t未実施\t\n重複\t001\tOK\t\n一致\t001\tOK\t007");
  const auto out=Suggestions("verification-compare",input);ASSERT_EQ(out.size(),32);
  EXPECT_TRUE(out[2].contains("一致\t1\t4\t一致\t001"));
  EXPECT_TRUE(out[3].contains("変更あり\t2\t1\t変更\t001"));
  EXPECT_TRUE(out[4].contains("前回のみ\t3\t\t前回のみ\t002"));
  EXPECT_TRUE(out[5].contains("今回のみ\t\t2\t今回のみ\t003"));
  EXPECT_EQ(out[6].count(QChar('\n')),3);
  for(int i=2;i<6;++i)EXPECT_EQ(out[i].count(QChar('\n')),1);
}

TEST(DraftTest, VerificationComparisonClassifiesExplicitVerdictTransitions) {
  const auto input=QStringLiteral("【前回】\n検証項目\t判定\nA\t合格\nB\tNG\nC\t未実施\nD\t\nE\tOK\nF\t保留\nG\tOK\n不変\tNG\n重複\tNG\n重複\tOK\n【今回】\n検証項目\t判定\nA\tNG\nB\t合格\nC\tOK\nD\t不合格\nE\t要確認\nF\t未実施\nG\t合格\n不変\tNG\n重複\t合格");
  const auto out=Suggestions("verification-compare",input);ASSERT_EQ(out.size(),32);
  for(int i=7;i<14;++i){
    EXPECT_EQ(out[i].count(QChar('\n')),1);
    EXPECT_TRUE(out[i].contains(QStringLiteral("変更あり\t%1\t%1\t%2").arg(i-6).arg(QChar(static_cast<char>('A'+i-7)))));
    EXPECT_FALSE(out[i].contains("重複"));
  }
  EXPECT_TRUE(out[0].contains("合格表記から不合格表記 1件"));
  EXPECT_TRUE(out[0].contains("不合格表記から合格表記 1件"));
  EXPECT_TRUE(out[0].contains("同じ合否区分の表記変更 1件"));
  EXPECT_EQ(out[3].count(QChar('\n')),7);
}

TEST(DraftTest, VerificationComparisonExtractsNewEvidenceGapsAndFilledCells) {
  const auto input=QStringLiteral("【前回】\n検証項目\t対象\t期待結果\t実際の結果\t判定\t根拠\t次の対応\t備考\n消えた\t001\t可\t可\tOK\t007\t確認\t旧\n初めての判定\t002\t可\t\t未実施\t\t\t\n記入\t003\t可\t\tNG\t\t\t\n保留\t004\t可\t\tOK\t\t\t\n重複\t005\t可\t可\tOK\t007\t\t\n重複\t005\t可\t可\tOK\t007\t\t\n【今回】\n検証項目\t対象\t期待結果\t実際の結果\t判定\t根拠\t次の対応\t備考\n初めての判定\t002\t可\t\tNG\t\t\t\n消えた\t001\t接続可\t\tOK\t\t再確認\t新\n記入\t003\t可\t不可\tNG\t009\t\t\n保留\t004\t可\t\t保留\t\t\t\n重複\t005\t可\t\tOK\t\t\t");
  const auto out=Suggestions("verification-compare",input);ASSERT_EQ(out.size(),32);
  EXPECT_TRUE(out[0].contains("合否表記あり・結果空欄が新規発生 2件"));
  EXPECT_TRUE(out[0].contains("合否表記あり・根拠空欄が新規発生 2件"));
  EXPECT_EQ(out[14].count(QChar('\n')),1);
  EXPECT_EQ(out[15].count(QChar('\n')),2);
  EXPECT_EQ(out[16].count(QChar('\n')),2);
  for(int i=17;i<=20;++i) {
    EXPECT_EQ(out[i].count(QChar('\n')),1);
    EXPECT_TRUE(out[i].contains("変更あり\t1\t2\t消えた\t001"));
  }
  for(int i=21;i<=22;++i) {
    EXPECT_EQ(out[i].count(QChar('\n')),1);
    EXPECT_TRUE(out[i].contains("変更あり\t3\t3\t記入\t003"));
  }
  for(int i=23;i<=24;++i) {
    EXPECT_EQ(out[i].count(QChar('\n')),2);
    EXPECT_TRUE(out[i].contains("変更あり\t2\t1\t初めての判定\t002"));
    EXPECT_TRUE(out[i].contains("変更あり\t1\t2\t消えた\t001"));
    EXPECT_FALSE(out[i].contains("重複"));EXPECT_FALSE(out[i].contains("保留\t004"));
  }
}

TEST(DraftTest, VerificationComparisonRollupRetainsExactGroupIdentityAndRows) {
  const auto input=QStringLiteral("【前回】\n検証項目\t対象\t検証条件\t実際の結果\t判定\t根拠\n接続\t001\t社内\t可\tOK\t007\n接続\t001\t社外\t\tNG\t\n重複\t001\t社内\t可\tOK\t007\n重複\t001\t社内\t可\tOK\t007\n空欄\t\t\t\t\t\n文字\t（空欄）\t\t\t要確認\t\n【今回】\n検証項目\t対象\t検証条件\t実際の結果\t判定\t根拠\n接続\t001\t社内\t不可\tNG\t\n接続\t001\t社外\t可\tOK\t009\n重複\t001\t社内\t可\tOK\t007\n新規\t002\t社外\t\t未実施\t\n空欄\t\t\t\t\t\n文字\t（空欄）\t\t\t要確認\t");
  const auto out=Suggestions("verification-compare",input);ASSERT_EQ(out.size(),32);
  EXPECT_TRUE(out[25].startsWith("対象\tキー状態\t前回入力行数"));
  EXPECT_TRUE(out[26].startsWith("検証条件\tキー状態\t前回入力行数"));
  EXPECT_TRUE(out[25].contains("\n001\t記入\t4\t3\t1\t0\t0\t1\t1\t3\t2\t1\t0\t0\t0\t1\t0\t2\t0\t0\t3\t1\t1\t0\t1"));
  EXPECT_TRUE(out[25].contains("\n\t空欄\t1"));EXPECT_TRUE(out[25].contains("\n（空欄）\t記入\t1"));
  EXPECT_TRUE(out[25].contains("\n002\t記入\t0"));EXPECT_EQ(out[25].count(QChar('\n')),4);
  EXPECT_EQ(out[26].count(QChar('\n')),3);
}


TEST(DraftTest, VerificationFollowupTrackingRespectsEvidenceAndAmbiguousKeys) {
  const auto input=QStringLiteral("【前回】\n検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\n解消表記\t001\t社内\t可\t不可\tNG\t007\n基準変更\t001\t社内\t旧\t\t要確認\t\n継続\t001\t社内\t可\t不可\tNG\t008\n欠落\t002\t社内\t可\t\t未実施\t\n重複\t003\t社内\t可\t不可\tNG\t007\n重複\t003\t社内\t可\t不可\tNG\t008\n新規候補\t004\t社内\t可\t可\tOK\t009\n【今回】\n検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\n継続\t001\t社内\t可\t可\tOK\t\n解消表記\t001\t社内\t可\t可\tOK\t009\n基準変更\t001\t社内\t新\t可\tOK\t009\n重複\t003\t社内\t可\t不可\tNG\t009\n新規候補\t004\t社内\t可\t不可\tNG\t009\n今回のみ\t005\t社外\t可\t\t未実施\t");
  const auto out=Suggestions("verification-compare",input);ASSERT_EQ(out.size(),32);
  EXPECT_TRUE(out[27].contains("前回再確認・今回合格記録あり\t1\t2\t期待結果一致"));
  EXPECT_FALSE(out[27].contains("基準変更"));EXPECT_FALSE(out[27].contains("継続"));
  EXPECT_TRUE(out[28].contains("前回再確認・継続確認候補\t2\t3\t期待結果変更"));
  EXPECT_TRUE(out[28].contains("前回再確認・継続確認候補\t3\t1\t今回も記録上の再確認候補"));
  EXPECT_TRUE(out[28].contains("根拠未記入"));
  EXPECT_TRUE(out[29].contains("前回再確認・対応保留\t4\t\t今回に一致行なし"));
  EXPECT_TRUE(out[29].contains("前回再確認・対応保留\t5\t\t重複キー"));
  EXPECT_TRUE(out[29].contains("前回再確認・対応保留\t6\t\t重複キー"));
  EXPECT_TRUE(out[30].contains("今回のみ再確認候補\t7\t5\t前回は記録上の再確認対象外"));
  EXPECT_TRUE(out[30].contains("今回のみ再確認候補\t\t6\t前回に一致行なし"));
  EXPECT_TRUE(out[31].contains("今回再確認・対応保留\t\t4\t重複キー"));
  EXPECT_TRUE(out[27].contains("\t007\t")&&out[27].contains("\t009\t"));
}

TEST(DraftTest, TaskRegisterComparisonPreservesExactValuesAndAmbiguity) {
  const auto input=QStringLiteral("【前回】\n課題\t担当\t期限\t状態\n端末確認\t001\t2026/12/29\t未着手\n重複\t001\t\t完了\n重複\t002\t\t未着手\n【今回】\n課題：端末確認\n担当：003\n期限：2027/1/4\n状態：完了\n課題：重複\n状態：完了");
  ASSERT_TRUE(IsLocalRule("task-compare"));
  EXPECT_TRUE(AssistantTaskMatches("task-compare","課題管理表の前回・今回比較","差分",1));
  const auto out=Suggestions("task-compare",input);ASSERT_EQ(out.size(),20);
  EXPECT_TRUE(out[0].contains("変更あり 1件"));
  EXPECT_TRUE(out[0].contains("重複課題・比較保留 3行"));
  EXPECT_TRUE(out[0].contains("完了表記に変更 1件"));
  EXPECT_TRUE(out[0].contains("担当：「001」 → 「003」"));
  EXPECT_TRUE(out[1].contains("変更あり\t1\t1\t端末確認\t完了表記あり\t担当 / 期限 / 状態\t001\t003\t2026/12/29\t2027/1/4\t未着手\t完了"));
  EXPECT_EQ(out[6].count(QChar('\n')),3);
  EXPECT_EQ(out[3],out[7]);EXPECT_FALSE(out[8].contains("\n"));
  EXPECT_TRUE(Suggestions("task-compare",input+"\n補足：＝1").isEmpty());
  EXPECT_TRUE(Suggestions("task-compare",input+"\n補足：パスワード").isEmpty());
  EXPECT_TRUE(Suggestions("task-compare","【前回】\n課題：端末").isEmpty());
}

TEST(DraftTest, TaskComparisonExtractsCompletionTransitionsAndOriginalRows) {
  const auto input=QStringLiteral("【前回】\n課題\t担当\t期限\t状態\n確認\t001\t2026/12/29\t未着手\n再確認\t002\t\t完了\n同じ\t007\t\t保留\n前回のみ\t001\t\t\n重複\t001\t\t完了\n重複\t002\t\t未着手\n【今回】\n課題\t担当\t期限\t状態\n再確認\t002\t\t未着手\n確認\t001\t2026/12/29\t対応済み\n同じ\t007\t\t保留\n今回のみ\t003\t\t完了\n重複\t001\t\t完了");
  const auto out=Suggestions("task-compare",input);ASSERT_EQ(out.size(),20);
  EXPECT_TRUE(out[2].contains("一致\t3\t3\t同じ"));
  EXPECT_TRUE(out[4].contains("前回のみ\t4\t\t前回のみ"));
  EXPECT_TRUE(out[5].contains("今回のみ\t\t4\t今回のみ"));
  EXPECT_EQ(out[6].count(QChar('\n')),3);
  EXPECT_TRUE(out[7].contains("変更あり\t1\t2\t確認\t完了表記あり"));
  EXPECT_TRUE(out[8].contains("変更あり\t2\t1\t再確認\t完了表記なし"));
  EXPECT_EQ(out[7].count(QChar('\n')),1);EXPECT_EQ(out[8].count(QChar('\n')),1);
}

TEST(DraftTest, TaskComparisonExtractsFieldAndBlankChanges) {
  const auto input=QStringLiteral("【前回】\n課題\t担当\t期限\t状態\t対応\t補足\n端末\t001\t2026/12/29\t保留\t確認\t007\n追加記入\t\t\t未着手\t\t\n重複\t001\t\t\t\t\n重複\t002\t\t\t\t\n【今回】\n課題\t担当\t期限\t状態\t対応\t補足\n追加記入\t003\t2027/1/4\t未着手\t\t\n端末\t\t\t完了\t共有\t008\n重複\t003\t\t\t\t");
  const auto out=Suggestions("task-compare",input);ASSERT_EQ(out.size(),20);
  EXPECT_TRUE(out[0].contains("担当変更 2件"));
  EXPECT_TRUE(out[0].contains("期限が空欄になった 1件"));
  for(int i=9;i<=10;++i)EXPECT_EQ(out[i].count(QChar('\n')),2);
  for(int i=11;i<=15;++i) {
    EXPECT_EQ(out[i].count(QChar('\n')),1);
    EXPECT_TRUE(out[i].contains("変更あり\t1\t2\t端末"));
    EXPECT_FALSE(out[i].contains("重複"));
  }
  for(int i=16;i<=17;++i) {
    EXPECT_EQ(out[i].count(QChar('\n')),1);
    EXPECT_TRUE(out[i].contains("変更あり\t2\t1\t追加記入"));
  }
  EXPECT_TRUE(out[14].contains("001\t\t2026/12/29\t\t保留\t完了"));
}

TEST(DraftTest, TaskComparisonGroupsMutableFieldsByEachSideWithoutGuessing) {
  const auto in=QStringLiteral("【前回】\n課題\t担当\t期限\t状態\n移動\t001\t2026/12/29\t未着手\n空欄移動\t\t\t完了\n重複\t001\t\t\n重複\t002\t\t\n文字\t（空欄）\t未確定\t保留\n【今回】\n課題\t担当\t期限\t状態\n空欄移動\t002\t2026/12/30\t未着手\n移動\t\t\t完了\n重複\t003\t\t\n文字\t（空欄）\t未確定\t保留");
  const auto out=Suggestions("task-compare",in);ASSERT_EQ(out.size(),20);
  EXPECT_TRUE(out[18].startsWith("担当\tキー状態"));
  EXPECT_TRUE(out[19].startsWith("期限\tキー状態"));
  EXPECT_TRUE(out[18].contains("\n001\t記入\t2\t0\t1\t0\t1\t0\t1\t0\t1\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t1\t0\t0"));
  EXPECT_TRUE(out[18].contains("\n\t空欄\t1\t1\t0\t1\t1\t0\t1\t0\t0\t1\t1\t0\t1\t1\t0\t1\t0\t0\t1\t1\t1\t0"));
  EXPECT_TRUE(out[18].contains("\n（空欄）\t記入\t1"));
  EXPECT_TRUE(out[19].contains("\n2026/12/30\t記入\t0"));
  EXPECT_TRUE(out[0].contains("日付の解釈はしません"));
  EXPECT_TRUE(Suggestions("task-compare",in+"\n補足：＝1").isEmpty());
}

TEST(DraftTest, VerificationExtractPreservesEverySelectedSourceCellAndIdentity) {
  const auto input=QStringLiteral("検証項目\t対象\t期待結果\t実際の結果\t判定\t根拠\t次の対応\n確認\t001\t可\t\tOK\t\t再確認\n確認\t001\t可\t不可\tNG\t証跡\t\n確認\t002\t\t\t未実施\t\t\n確認\t\t\t\t\t\t");
  ASSERT_TRUE(IsLocalRule("verification-extract"));
  const auto out=Suggestions("verification-extract",input);ASSERT_EQ(out.size(),9);
  EXPECT_TRUE(out[0].contains("\n2\t確認\t001\t\t可\t不可\tNG\t証跡\t\t"));
  EXPECT_TRUE(out[1].contains("\n3\t確認\t002"));
  EXPECT_FALSE(out[2].contains("\n"));EXPECT_FALSE(out[3].contains("\n"));
  EXPECT_TRUE(out[4].contains("\n4\t確認\t"));
  EXPECT_TRUE(out[5].contains("\n3\t確認\t002"));EXPECT_TRUE(out[5].contains("\n4\t確認\t"));
  EXPECT_TRUE(out[6].contains("\n1\t確認\t001"));EXPECT_TRUE(out[7].contains("\n1\t確認\t001"));
  EXPECT_TRUE(out[8].contains("\n1\t確認\t001"));EXPECT_FALSE(out[8].contains("\n2\t"));
  EXPECT_TRUE(Suggestions("verification-extract","検証項目：確認\n判定：多分OK").isEmpty());
}

TEST(DraftTest, VerificationExtractExactScopeKeepsOriginalNoAndBlankDistinction) {
  const auto table=QStringLiteral("検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\t次の対応\t備考\n確認\t001\t社内\t接続\t失敗\tNG\t\t再確認\t007\n確認\t002\t社内\t接続\t失敗\tNG\t\t再確認\t\n確認\t001\t社外\t接続\t\t未実施\t\t\t\n確認\t\t社内\t\t\t要確認\t\t\t\n確認\t（空欄）\t社内\t\t\t要確認\t\t\t");
  auto out=Suggestions("verification-extract",QStringLiteral("抽出対象：001\n抽出検証条件：社内\n")+table);
  ASSERT_EQ(out.size(),9);EXPECT_TRUE(out[0].contains("\n1\t確認\t001\t社内\t接続\t失敗\tNG\t\t再確認\t007"));
  EXPECT_FALSE(out[0].contains("\n2\t"));EXPECT_FALSE(out[1].contains("\n"));
  EXPECT_TRUE(out[7].contains("\n1\t"));EXPECT_TRUE(out[8].contains("\n1\t"));
  out=Suggestions("verification-extract",QStringLiteral("抽出対象：\n")+table);
  ASSERT_EQ(out.size(),9);EXPECT_TRUE(out[2].contains("\n4\t確認\t\t社内"));EXPECT_FALSE(out[2].contains("\n5\t"));
  out=Suggestions("verification-extract",QStringLiteral("抽出対象：（空欄）\n")+table);
  ASSERT_EQ(out.size(),9);EXPECT_TRUE(out[2].contains("\n5\t"));EXPECT_FALSE(out[2].contains("\n4\t"));
  out=Suggestions("verification-extract",QStringLiteral("抽出検証項目：別\n")+table);
  ASSERT_EQ(out.size(),9);for(const auto& part:out)EXPECT_FALSE(part.contains("\n"));
  EXPECT_TRUE(Suggestions("verification-extract",QStringLiteral("抽出対象：001\n抽出対象：002\n")+table).isEmpty());
  EXPECT_TRUE(Suggestions("verification-extract",QStringLiteral("抽出対象：＝1\n")+table).isEmpty());
  EXPECT_TRUE(Suggestions("verification-extract",QStringLiteral("抽出対象001\n")+table).isEmpty());
}

TEST(DraftTest, VerificationTargetMatrixCountsExactInputRowsAndMissingEvidence) {
  const auto input=QStringLiteral("検証項目\t対象\t期待結果\t実際の結果\t判定\t根拠\t次の対応\n確認\t001\t可\t\tOK\t\t再確認\n確認\t001\t可\t不可\tNG\t証跡\t\n確認\t001\t\t\t未実施\t\t\n確認\t\t\t\t\t\t\n確認\t（空欄）\t可\t\t保留\t\t確認");
  ASSERT_TRUE(IsLocalRule("verification-target"));
  EXPECT_TRUE(AssistantTaskMatches("verification-target","検証表・対象別の判定と記録漏れ集計","根拠",1));
  EXPECT_TRUE(AssistantTaskMatches("verification-target","検証表・判定集計／次回検証シート","次回検証",1));
  const auto out=Suggestions("verification-target",input);ASSERT_EQ(out.size(),8);
  EXPECT_TRUE(out[0].contains("入力 5行 / 対象の分類 3組"));
  EXPECT_TRUE(out[1].contains("001\t3\t1\t1\t1\t0\t0\t0\t1\t1\t1\t1\t1,2,3"));
  EXPECT_TRUE(out[1].contains("\n\t1\t0\t0\t0\t0\t0\t1\t1\t0\t0\t0\t4"));
  EXPECT_TRUE(out[1].contains("（空欄）\t1\t0\t0\t0\t0\t1\t0\t0\t0\t0\t1\t5"));
  const auto memo=Suggestions("verification-target",QStringLiteral("検証項目：確認\n対象：002\n判定：合格"));
  ASSERT_EQ(memo.size(),8);EXPECT_TRUE(memo[1].contains("002\t1\t1\t0\t0\t0\t0\t0\t1\t1\t1\t0\t1"));
  EXPECT_TRUE(Suggestions("verification-target","検証項目：確認\n判定：多分OK").isEmpty());
  EXPECT_TRUE(Suggestions("verification-target","検証項目：確認\n備考：＝1").isEmpty());
}

TEST(DraftTest, VerificationConditionMatricesPreserveExactObservedCombinations) {
  const auto input=QStringLiteral("検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\t次の対応\n接続\t001\t社内\t可\t\tOK\t\t再確認\n復元\t001\t社内\t可\t不可\tNG\t007\t\n接続\t001\t社外\t\t\t未実施\t\t\n接続\t\t\t\t\t\t\t\n接続\t（空欄）\t（空欄）\t可\t\t保留\t\t確認\n接続\t002\t社内\t可\t可\t合格\t009\t");
  const auto out=Suggestions("verification-target",input);ASSERT_EQ(out.size(),8);
  EXPECT_TRUE(out[2].contains("\n社内\t記入\t3\t2\t1\t0\t0\t0\t0\t0\t1\t1\t1\t1,2,6"));
  EXPECT_TRUE(out[3].contains("\n001\t記入\t社内\t記入\t2\t1\t1\t0\t0\t0\t0\t0\t1\t1\t1\t1,2"));
  EXPECT_TRUE(out[4].contains("\n接続\t記入\t社内\t記入\t2\t2\t0\t0\t0\t0\t0\t0\t1\t1\t1\t1,6"));
  EXPECT_TRUE(out[3].contains("\n\t空欄\t\t空欄\t1"));
  EXPECT_TRUE(out[3].contains("\n（空欄）\t記入\t（空欄）\t記入\t1"));
  EXPECT_FALSE(out[3].contains("\n002\t記入\t社外"));
  EXPECT_EQ(out[3].count(QChar('\n')),5);
}

TEST(DraftTest, VerificationRetestSheetsNeverCarryPreviousOutcome) {
  const auto input=QStringLiteral("検証項目\t対象\t検証条件\t期待結果\t実際の結果\t判定\t根拠\t次の対応\t備考\n合格済\t001\t社内\t復元可\t可\tOK\t007\t旧対応\t旧備考\n再確認\t001\t社外\t接続可\t不可\tNG\t008\t再試行\t旧備考\n根拠不足\t002\t社内\t接続可\t可\t合格\t\t\t\n未判定\t\t\t\t\t\t\t\t");
  const auto out=Suggestions("verification-target",input);ASSERT_EQ(out.size(),8);
  EXPECT_EQ(out[5].count(QChar('\n')),4);EXPECT_EQ(out[6].count(QChar('\n')),3);
  EXPECT_TRUE(out[5].contains("\n1\t合格済\t001\t社内\t復元可\t\t\t\t\t"));
  EXPECT_TRUE(out[6].contains("\n1\t再確認\t001\t社外\t接続可\t\t\t\t\t"));
  EXPECT_TRUE(out[6].contains("\n2\t根拠不足\t002\t社内\t接続可\t\t\t\t\t"));
  EXPECT_FALSE(out[6].contains("合格済"));EXPECT_FALSE(out[5].contains("旧対応"));
  EXPECT_TRUE(out[7].contains("\n1\t2\t入力判定：NG\t再確認\t001\t社外\t接続可\t不可\tNG\t008\t再試行\t旧備考"));
  EXPECT_TRUE(out[7].contains("\n2\t3\t根拠未記入"));
  EXPECT_TRUE(out[7].contains("\n3\t4\t判定未記入 / 期待結果未記入"));
  const auto empty=Suggestions("verification-target",QStringLiteral("検証項目：接続\n期待結果：可\n実際の結果：可\n判定：OK\n根拠：証跡"));
  ASSERT_EQ(empty.size(),8);EXPECT_EQ(empty[6].count(QChar('\n')),0);EXPECT_EQ(empty[7].count(QChar('\n')),0);
}

TEST(DraftTest, TaskDeadlineExtractionUsesExplicitDateAndRetainsSourceFields) {
  const auto input=QStringLiteral("基準日：2028/02/28\n課題\t担当\t期限\t状態\t対応\t補足\n確認\t001\t2028/02/27\t未着手\t再確認\t007\n確認\t001\t2028/02/28\t保留\t\t\n確認\t002\t2028/02/29\t未定\t\t\n確認\t\t2028/03/07\t未着手\t\t\n確認\t001\t3/01\t未着手\t\t\n確認\t001\t\t未着手\t\t\n確認\t001\t2028/02/25\t完了\t\t");
  ASSERT_TRUE(IsLocalRule("task-deadline-extract"));
  const auto out=Suggestions("task-deadline-extract",input);ASSERT_EQ(out.size(),7);
  EXPECT_TRUE(out[0].contains("1日前\t1\t確認\t001\t2028/02/27\t未着手\t再確認\t007"));
  EXPECT_TRUE(out[1].contains("同日\t2\t確認"));EXPECT_TRUE(out[2].contains("1日後\t3\t確認"));
  EXPECT_TRUE(out[3].contains("8日後\t4\t確認"));EXPECT_TRUE(out[4].contains("\t\t5\t確認"));
  EXPECT_TRUE(out[5].contains("\t\t6\t確認"));EXPECT_TRUE(out[6].contains("\t\t7\t確認"));
  EXPECT_FALSE(out[0].contains("\t7\t確認"));
  const auto empty=Suggestions("task-deadline-extract","基準日：2028/02/28\n課題：確認\n期限：2028/02/28");
  ASSERT_EQ(empty.size(),7);EXPECT_FALSE(empty[0].contains("\n"));EXPECT_TRUE(empty[1].contains("同日"));
  EXPECT_TRUE(Suggestions("task-deadline-extract","基準日：2027/02/29\n課題：確認").isEmpty());
}

TEST(DraftTest, ScopedDeadlineRetainsOriginalRowsAndExactConditions) {
  const auto header=QStringLiteral("課題\t担当\t期限\t状態\t対応\t補足\n確認\t001\t2028/02/27\t未着手\t再確認\t007\n確認\t002\t2028/02/27\t未着手\t\t\n確認\t001\t2028/02/29\t完了\t\t\n確認\t001\t2028/02/29\t未着手\t\t\n確認\t\t2028/02/28\t未着手\t\t");
  const auto base=QStringLiteral("基準日：2028/02/28\n");
  auto out=Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当：001\n抽出状態：未着手\n")+header);
  ASSERT_EQ(out.size(),7);
  EXPECT_TRUE(out[0].contains("1日前\t1\t確認\t001"));
  EXPECT_FALSE(out[0].contains("\t2\t確認"));
  EXPECT_TRUE(out[2].contains("1日後\t4\t確認\t001"));
  EXPECT_FALSE(out[6].contains("\n"));
  out=Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当：\n")+header);
  ASSERT_EQ(out.size(),7);EXPECT_TRUE(out[1].contains("同日\t5\t確認\t\t"));
  out=Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当：999\n")+header);
  ASSERT_EQ(out.size(),7);for(const auto& part:out)EXPECT_FALSE(part.contains("\n"));
  EXPECT_TRUE(Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当：001\n抽出担当：002\n")+header).isEmpty());
  EXPECT_TRUE(Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当：＝1\n")+header).isEmpty());
  EXPECT_TRUE(Suggestions("task-deadline-extract",base+QStringLiteral("抽出担当001\n")+header).isEmpty());
}

TEST(DraftTest, TaskScopePreservesExactRowsAndBlankDistinction) {
  const auto table=QStringLiteral("課題\t担当\t期限\t状態\t対応\t補足\n確認\t001\t12/29\t未着手\t再確認\t007\n確認\t001\t12/29\t完了\t\t\n確認\t\t\t未着手\t\t\n確認\t（空欄）\t12/30\t未着手\t\t");
  ASSERT_TRUE(IsLocalRule("task-scope"));EXPECT_TRUE(AssistantTaskMatches("task-scope","課題管理表・担当／状態／期限で抽出","絞り込み",1));
  auto out=Suggestions("task-scope",QStringLiteral("抽出担当：001\n抽出状態：未着手\n")+table);
  ASSERT_EQ(out.size(),2);EXPECT_TRUE(out[0].contains("1行 / 全4行"));
  EXPECT_TRUE(out[1].contains("\n1\t確認\t001\t12/29\t未着手\t再確認\t007"));
  EXPECT_FALSE(out[1].contains("\n2\t"));EXPECT_FALSE(out[1].contains("\n3\t"));
  out=Suggestions("task-scope",QStringLiteral("抽出担当：\n")+table);
  ASSERT_EQ(out.size(),2);EXPECT_TRUE(out[1].contains("\n3\t確認\t\t\t未着手\t\t"));EXPECT_FALSE(out[1].contains("\n4\t"));
  out=Suggestions("task-scope",QStringLiteral("抽出担当：（空欄）\n")+table);
  ASSERT_EQ(out.size(),2);EXPECT_TRUE(out[1].contains("\n4\t確認\t（空欄）"));
  out=Suggestions("task-scope",QStringLiteral("抽出状態：該当なし\n")+table);
  ASSERT_EQ(out.size(),2);EXPECT_FALSE(out[1].contains("\n"));EXPECT_TRUE(out[0].contains("該当行なし"));
  EXPECT_TRUE(Suggestions("task-scope",table).isEmpty());
  EXPECT_TRUE(Suggestions("task-scope",QStringLiteral("抽出担当：001\n抽出担当：002\n")+table).isEmpty());
  EXPECT_TRUE(Suggestions("task-scope",QStringLiteral("抽出担当：＝1\n")+table).isEmpty());
}

TEST(DraftTest, TaskProgressCountsExactOwnerAndStateWithoutInference) {
  const auto input=QStringLiteral("課題\t担当\t期限\t状態\n確認\t001\t\t完了\n確認\t001\t12/29\t完了\n別件\t001\t\t完了予定\n確認\t\t\t\n確認\t（空欄）\t\t取消\n確認\t001\t\t対応済み");
  ASSERT_TRUE(IsLocalRule("task-progress"));
  EXPECT_TRUE(AssistantTaskMatches("task-progress","課題管理表・担当と状態の件数集計","担当",1));
  const auto out=Suggestions("task-progress",input);ASSERT_EQ(out.size(),5);
  EXPECT_TRUE(out[0].contains("入力 6行 / 完了・対応済み表記 3行 / その他 3行"));
  EXPECT_TRUE(out[0].contains("担当 1行 / 期限 5行 / 状態 1行"));
  EXPECT_TRUE(out[0].contains("状態 「完了」：2行（No.1,2）"));
  EXPECT_TRUE(out[1].contains("001\t完了\t2\tあり\t1,2"));
  EXPECT_TRUE(out[1].contains("001\t完了予定\t1\tなし\t3"));
  EXPECT_TRUE(out[1].contains("\n\t\t1\tなし\t4"));
  EXPECT_TRUE(out[1].contains("（空欄）\t取消\t1\tなし\t5"));
  const auto memo=Suggestions("task-progress",QStringLiteral("課題：確認\n担当：001\n状態：完了"));
  ASSERT_EQ(memo.size(),5);EXPECT_TRUE(memo[1].contains("001\t完了\t1\tあり\t1"));
  EXPECT_TRUE(out[2].contains("\n別件\t001\t\t完了予定\t\t"));
  EXPECT_TRUE(out[2].contains("\n確認\t\t\t\t\t"));
  EXPECT_TRUE(out[2].contains("\n確認\t（空欄）\t\t取消\t\t"));
  EXPECT_FALSE(out[2].contains("\t対応済み\t"));
  EXPECT_TRUE(out[3].contains("\n確認\t001\t12/29\t完了\t\t"));
  EXPECT_TRUE(out[3].contains("\n確認\t001\t\t対応済み\t\t"));
  EXPECT_TRUE(out[4].contains("\n完了表記なし\t1\t3\t別件"));
  EXPECT_TRUE(out[4].contains("\n完了表記あり\t3\t6\t確認"));
  EXPECT_FALSE(memo[2].contains(QChar('\n')));
  const auto again=Suggestions("task-progress",out[2]);
  ASSERT_EQ(again.size(),5);EXPECT_EQ(again[2],out[2]);EXPECT_FALSE(again[3].contains(QChar('\n')));
  EXPECT_TRUE(Suggestions("task-progress","課題\t担当\t状態\n確認\t001").isEmpty());
  EXPECT_TRUE(Suggestions("task-progress","課題：確認\n補足：＝1").isEmpty());
}

TEST(DraftTest, TaskReferenceDateUsesOnlyExplicitCalendarAndKeepsEveryRow) {
  const auto input=QStringLiteral("基準日：2026/12/28\n課題\t担当\t期限\t状態\n一\t001\t2026/12/27\t未着手\n二\t002\t2026-12-28\t\n三\t003\t2027年1月4日\t取消\n四\t004\t2027/1/5\t\n五\t005\t来週\t\n六\t006\t\t\n七\t007\t2026/12/27\t完了");
  ASSERT_TRUE(IsLocalRule("task-reference-date"));
  EXPECT_TRUE(AssistantTaskMatches("task-reference-date","課題管理表・基準日で期限を確認","基準日",1));
  const auto out=Suggestions("task-reference-date",input);ASSERT_EQ(out.size(),4);
  for(const auto* label:{"期限が基準日より前 1件","基準日が期限 1件","翌日～7日以内 1件","8日以降 1件",
      "日付未確定 1件","期限空欄 1件","完了・対応済み表記あり 1件"})
    EXPECT_TRUE(out[0].contains(QString::fromUtf8(label)));
  EXPECT_TRUE(out[1].contains("2026/12/28\t翌日～7日以内\t7日後\t3\t三\t003\t2027年1月4日\t取消\t\t"));
  EXPECT_TRUE(out[1].contains("2026/12/28\t完了・対応済み表記あり\t\t7\t七\t007\t2026/12/27\t完了\t\t"));
  const auto leap=Suggestions("task-reference-date",QStringLiteral("基準日：2024/2/28\n課題：確認\n期限：2024/3/1"));
  ASSERT_EQ(leap.size(),4);EXPECT_TRUE(leap[0].contains("2日後"));
  EXPECT_TRUE(Suggestions("task-reference-date","基準日：2026/2/30\n課題：確認").isEmpty());
  EXPECT_TRUE(Suggestions("task-reference-date","基準日：今日\n課題：確認").isEmpty());
  EXPECT_TRUE(Suggestions("task-reference-date","基準日：2026/12/28\n課題：確認\n補足：＝1").isEmpty());
}

TEST(DraftTest, TaskReferenceOwnerPriorityPreservesExactDateAndSourceRows) {
  const auto input=QStringLiteral("基準日：2024/2/28\n課題\t担当\t期限\t状態\n七日\t001\t2024/3/6\t\n別担当\t002\t2024/2/27\t未着手\n完了\t001\t2024/2/28\t完了\n優先\t001\t2024/2/27\t未着手\n未記入\t\t2024/2/28\t\n文字\t（空欄）\t2024/2/28\t保留\n八日\t001\t2024/3/7\t保留\n未定\t001\t\t");
  const auto out=Suggestions("task-reference-date",input);ASSERT_EQ(out.size(),4);
  EXPECT_TRUE(out[2].contains("\n2024/02/28\t001\t記入\t5\t2\t1\t0\t1\t1\t0\t1\t1\t2"));
  EXPECT_TRUE(out[2].contains("\n2024/02/28\t\t空欄\t1"));
  EXPECT_TRUE(out[2].contains("\n2024/02/28\t（空欄）\t記入\t1"));
  EXPECT_EQ(out[3].count(QChar('\n')),5);
  EXPECT_TRUE(out[3].indexOf("\t4\t優先")<out[3].indexOf("\t1\t七日"));
  EXPECT_TRUE(out[3].contains("\t1\t七日\t001\t2024/3/6\t\t\t"));
  EXPECT_FALSE(out[3].contains("\t3\t完了"));
  EXPECT_FALSE(out[3].contains("\t7\t八日"));
  EXPECT_FALSE(out[3].contains("\t8\t未定"));
}


TEST(DraftTest, MembershipSnapshotsSeparateObservedChangesFromUnknownCoverage) {
 const auto input=QStringLiteral("【前回】\n範囲\tグループ\tメンバー\t収録状態\n"
  "D1\tG\t001\t全件\nD1\tG\t002\t全件\nD1\tG\t002\t全件\nD1\tH\t003\t全件\nD1\tI\t004\t一部\n"
  "D1\tJ\t\t空集合\nD1\tK\t006\t全件\nD1\tM\t007\t全件\nD1\tM\t\t空集合\nD2\tG\t001\t全件\n"
  "D1\tZ\t\t一部\n\tG\t009\t全件\n【今回】\n範囲\tグループ\tメンバー\t収録状態\n"
  "D1\tG\t001\t全件\nD1\tG\t005\t全件\nD1\tH\t009\t一部\nD1\tI\t008\t全件\nD1\tJ\t010\t全件\n"
  "D1\tK\t\t空集合\nD1\tM\t007\t全件\nD2\tG\t001\t全件\nD1\tN\t011\t全件\nD1\tZ\t012\t全件\nD1\tU\t\t空集合");
 ASSERT_TRUE(IsLocalRule("table-membership-review"));
 EXPECT_TRUE(AssistantTaskMatches("table-membership-review","AD・アクセス管理台帳","所属",1));
 const auto out=Suggestions("table-membership-review",input);ASSERT_EQ(out.size(),7);
 EXPECT_TRUE(out[0].contains("前回 12行 / 今回 11行 / グループ 10組 / 両側全件または空集合 4組"));
 EXPECT_TRUE(out[0].contains("前回のみ（今回全件確認） 3組 / 今回のみ（前回全件確認） 3組 / 両時点で確認 3組 / 片側のみ・相手不明 4組"));
 EXPECT_TRUE(out[0].contains("保留明細 8行")&&out[0].contains("反復 1組"));
 EXPECT_TRUE(out[1].contains("D1\tM\t状態不整合・保留\t全件\t1\t1\t8,9\t7"));
 EXPECT_TRUE(out[1].contains("D1\tJ\t明示空集合\t全件\t0\t1"));
 EXPECT_TRUE(out[1].contains("D1\tU\t未収録\t明示空集合\t0\t0"));
 EXPECT_TRUE(out[2].contains("D1\tG\t002\t2,3\t\t今回の全件"));
 EXPECT_TRUE(out[2].contains("D1\tK\t006\t7\t\t今回の全件"));
 EXPECT_TRUE(out[2].contains("D1\tI\t004\t5\t\t今回の全件"));
 EXPECT_FALSE(out[2].contains("D1\tH\t003"));
 EXPECT_TRUE(out[3].contains("D1\tJ\t010\t\t5\t前回の全件"));
 EXPECT_TRUE(out[3].contains("D1\tH\t009\t\t3\t前回の全件"));
 EXPECT_FALSE(out[3].contains("D1\tI\t008"));
 EXPECT_TRUE(out[4].contains("D2\tG\t001\t10\t8\t両時点"));
 EXPECT_TRUE(out[5].contains("前回\t4\tD1\tH\t003\t全件\t今回の収録状態：一部"));
 EXPECT_TRUE(out[5].contains("今回\t9\tD1\tN\t011\t全件\t前回の収録状態：未収録"));
 EXPECT_TRUE(out[5].contains("前回\t11\tD1\tZ\t\t一部\t収録状態またはメンバー欄不整合"));
 EXPECT_TRUE(out[6].contains("前回\tD1\tG\t002\t2,3\t2"));
}

TEST(DraftTest, MembershipSnapshotsRequireExplicitEmptyAndPreserveExactText) {
 const auto prefix=QStringLiteral("【前回】\n範囲\tグループ\tメンバー\t収録状態\n");
 const auto next=QStringLiteral("\n【今回】\n範囲\tグループ\tメンバー\t収録状態\n");
 auto out=Suggestions("table-membership-review",prefix+"A\tG\t001\t全件\nA\tG\tPC01\t全件"+next+"A\tG\t1\t全件\nA\tG\tpc01\t全件");
 ASSERT_EQ(out.size(),7);EXPECT_TRUE(out[0].contains("前回のみ（今回全件確認） 2組 / 今回のみ（前回全件確認） 2組 / 両時点で確認 0組"));
 EXPECT_TRUE(out[2].contains("A\tG\t001"));EXPECT_TRUE(out[3].contains("A\tG\t1"));
 out=Suggestions("table-membership-review",prefix+"A\tG\t001\t全件"+next);
 ASSERT_EQ(out.size(),7);EXPECT_EQ(out[2].count(QChar('\n')),0);EXPECT_TRUE(out[5].contains("今回の収録状態：未収録"));
 out=Suggestions("table-membership-review",prefix+"A\tG\t001\t全件"+next+"A\tG\t\t空集合");
 ASSERT_EQ(out.size(),7);EXPECT_EQ(out[2].count(QChar('\n')),1);
 const auto mixed=Suggestions("table-membership-review",prefix+"A\tG\t001\t全件"+next+"A\tG\t002\t全件\nA\tG\t003\t一部");
 ASSERT_EQ(mixed.size(),7);EXPECT_EQ(mixed[2].count(QChar('\n')),0);EXPECT_TRUE(mixed[5].contains("状態不整合・保留"));
 EXPECT_TRUE(Suggestions("table-membership-review",prefix+"A\tG\t001\t全件").isEmpty());
 EXPECT_TRUE(Suggestions("table-membership-review",prefix+"A\tG\t＝1\t全件"+next).isEmpty());
 EXPECT_TRUE(Suggestions("table-membership-review",prefix+"A\tG\t\"001\"\t全件"+next).isEmpty());
 EXPECT_TRUE(Suggestions("table-membership-review",prefix+"A\tG\t001"+next).isEmpty());
}
TEST(DraftTest, DeploymentCoverageDistinguishesAllStatusesAndMissingEvidence) {
 const auto input=QStringLiteral("【対象】\n範囲\t端末\t更新ID\n"
  "本社\t001\tKB1\n本社\t001\tKB1\n本社\t002\tKB1\n本社\t003\tKB1\n本社\t004\tKB1\n"
  "本社\t005\tKB1\n本社\t006\tKB1\n本社\t007\tKB1\n本社\t008\tKB1\n本社\t009\tKB1\n"
  "支店\t001\tKB1\n本社\t001\tKB2\n\t001\tKB1\n【実績】\n範囲\t端末\t更新ID\t状態\n"
  "本社\t001\tKB1\t成功\n本社\t001\tKB1\t成功\n本社\t002\tKB1\t失敗\n本社\t003\tKB1\t処理中\n"
  "本社\t004\tKB1\t未適用\n本社\t005\tKB1\t対象外\n本社\t006\tKB1\t不明\n"
  "本社\t008\tKB1\t成功\n本社\t008\tKB1\t失敗\n本社\t009\tKB1\t未定義\n"
  "支店\t001\tKB1\t成功\n本社\t001\tKB2\t失敗\n本社\t010\tKB1\t成功\n本社\t\tKB1\t成功");
 ASSERT_TRUE(IsLocalRule("table-deployment-review"));
 EXPECT_TRUE(AssistantTaskMatches("table-deployment-review","更新配布","WSUS",1));
 const auto out=Suggestions("table-deployment-review",input);ASSERT_EQ(out.size(),7);
 EXPECT_TRUE(out[0].contains("対象入力 13行 / 実績入力 14行 / 有効な対象 11組 / 成功率（全対象） 18.2%"));
 EXPECT_TRUE(out[1].contains("本社\tKB1\t9\t1\t1\t1\t1\t1\t1\t1\t2\t11.1%"));
 EXPECT_TRUE(out[1].contains("本社\tKB2\t1\t0\t1")&&out[1].contains("支店\tKB1\t1\t1\t0"));
 EXPECT_TRUE(out[2].contains("本社\t001\tKB1\t成功\t1,2\t1,2"));
 EXPECT_TRUE(out[3].contains("本社\t002\tKB1\t失敗")&&out[3].contains("本社\t005\tKB1\t対象外"));
 EXPECT_FALSE(out[3].contains("本社\t007\tKB1"));
 EXPECT_TRUE(out[4].contains("本社\t007\tKB1\t未収録")&&out[4].contains("本社\t008\tKB1\t不整合・保留")&&out[4].contains("本社\t006\tKB1\t不明"));
 EXPECT_TRUE(out[5].contains("本社\t010\tKB1\t成功")&&!out[2].contains("本社\t010\tKB1"));
 EXPECT_TRUE(out[6].contains("対象\t13\t\t001\tKB1\t\t照合キー空欄"));
 EXPECT_TRUE(out[6].contains("実績\t10\t本社\t009\tKB1\t未定義\t状態不明または未定義"));
}
TEST(DraftTest, DeploymentCoverageExactIdentityAndInputSafety) {
 const auto a=QStringLiteral("【対象】\n範囲\t端末\t更新ID\n");
 const auto b=QStringLiteral("\n【実績】\n範囲\t端末\t更新ID\t状態\n");
 auto out=Suggestions("table-deployment-review",a+"A\t001\tKB1\nA\tPC1\tKB1"+b+"A\t1\tKB1\t成功\nA\tpc1\tKB1\t成功");
 ASSERT_EQ(out.size(),7);EXPECT_TRUE(out[0].contains("有効な対象 2組 / 成功率（全対象） 0.0%")&&out[0].contains("未収録 2組")&&out[0].contains("予定外の実績 2組"));
 out=Suggestions("table-deployment-review",a+"A\t001\tKB1"+b);
 ASSERT_EQ(out.size(),7);EXPECT_TRUE(out[4].contains("A\t001\tKB1\t未収録\t1\t")&&out[3].count(QChar('\n'))==0);
 EXPECT_TRUE(Suggestions("table-deployment-review",a+"A\t001\tKB1").isEmpty());
 EXPECT_TRUE(Suggestions("table-deployment-review",a+"A\t＝1\tKB1"+b).isEmpty());
 EXPECT_TRUE(Suggestions("table-deployment-review",a+"A\t\"001\"\tKB1"+b).isEmpty());
 EXPECT_TRUE(Suggestions("table-deployment-review",a+"A\t001"+b).isEmpty());
 EXPECT_TRUE(Suggestions("table-deployment-review",a+"A\t001\tKB1"+b+"A\t001\tKB1\t成功\nA\t001\tKB1\t失敗").at(4).contains("不整合"));
}
TEST(DraftTest, PairedTableDraftSupportsExactKeyAndOptionalColumnSelection) {
 const QString first="ID\t部署\t状態\r\n001\t本社\t旧\r\n";
 const QString second="状態\tID\t部署\n新\t001\t本社\n";
 const auto out=ComposePairedTableDraft("table-compare",first,second,"ID\n部署\n","状態\n");
 ASSERT_EQ(out,QStringLiteral("照合列：ID\t部署\n比較列：状態\n【前回】\nID\t部署\t状態\n001\t本社\t旧\n【今回】\n状態\tID\t部署\n新\t001\t本社"));
 EXPECT_EQ(Suggestions("table-compare",out).size(),5);
 EXPECT_EQ(Suggestions("table-change-plan",ComposePairedTableDraft("table-change-plan",first,second,"ID\n部署","状態")).size(),7);
 const auto join=ComposePairedTableDraft("reference-table-join","ID\t部署\n001\t本社","ID\t状態\n001\t新","ID","状態");
 EXPECT_EQ(join,QStringLiteral("照合列：ID\n追加列：状態\n【元表】\nID\t部署\n001\t本社\n【参照表】\nID\t状態\n001\t新"));
 EXPECT_TRUE(Suggestions("reference-table-join",join)[1].contains("001\t本社\t新"));
 EXPECT_TRUE(ComposePairedTableDraft("table-compare",first,second,"ID\nID","状態").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft("table-compare",first,second,"不明","状態").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft("table-compare",first,second,"ID","ID").isEmpty());
}
TEST(DraftTest, PairedTableDraftSupportsFixedSchemasAndHeaderOnlyEvidence) {
 const QString a="範囲\t端末\t更新ID\nA\t001\tKB1";
 const QString b="範囲\t端末\t更新ID\t状態";
 const auto out=ComposePairedTableDraft("table-deployment-review",a,b,"","");
 ASSERT_FALSE(out.isEmpty());EXPECT_TRUE(Suggestions("table-deployment-review",out)[4].contains("A\t001\tKB1\t未収録"));
 const QString h=QStringLiteral("範囲\tグループ\tメンバー\t収録状態\n");
 const auto m=ComposePairedTableDraft("table-membership-review",h+"A\tG\t001\t全件",h+"A\tG\t\t空集合\n","","");
 ASSERT_FALSE(m.isEmpty());EXPECT_TRUE(Suggestions("table-membership-review",m)[2].contains("A\tG\t001"));
 EXPECT_TRUE(ComposePairedTableDraft("table-deployment-review",a,b,"ID","").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft("table-deployment-review",a+"\n【実績】",b,"","").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft("table-deployment-review",a,b+"\nA\t＝1\tKB1\t成功","","").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft("fix",a,b,"","").isEmpty());
 EXPECT_FALSE(SupportsPairedTableInput("proof"));
}
TEST(DraftTest, TableMessageDraftsPreserveExactTemplateAndIndividualRows) {
 const auto input=QStringLiteral("【テンプレート】\n［担当］さん\n端末［端末］の対応期限は［期限］です。\n［端末］を確認してください。\n【データ】\n"
   "端末\t担当\t期限\t補足\n001\t山田\t2027/01/12\t\n002\t佐藤\t2027/01/19\t対象\n003\t\t2027/01/26\t\n"
   "004\t鈴木\t2027/02/02\t\n004\t鈴木\t2027/02/02\t\n01\t［元の担当］\t2027/02/09\t");
 ASSERT_TRUE(IsLocalRule("table-message-drafts"));
 EXPECT_TRUE(AssistantTaskMatches("table-message-drafts","個別下書き","差し込み Excel",1));
 EXPECT_TRUE(AssistantTaskMatches("table-message-drafts","個別下書き","チャット",5));
 EXPECT_FALSE(AssistantTaskMatches("table-message-drafts","個別下書き","",3));
 ASSERT_TRUE(structured_notes::StructuredMemoTemplate("table-message-drafts").has_value());
 const auto out=Suggestions("table-message-drafts",input);ASSERT_EQ(out.size(),9);
 EXPECT_TRUE(out[0].contains("入力 6行 / 作成済み 3行 / 保留 3行"));
 EXPECT_TRUE(out[0].contains("空欄 1行 / 同一入力の反復 2行"));
 EXPECT_EQ(out[3],QStringLiteral("山田さん\n端末001の対応期限は2027/01/12です。\n001を確認してください。"));
 EXPECT_EQ(out[4],QStringLiteral("佐藤さん\n端末002の対応期限は2027/01/19です。\n002を確認してください。"));
 EXPECT_EQ(out[8],QStringLiteral("［元の担当］さん\n端末01の対応期限は2027/02/09です。\n01を確認してください。"));
 EXPECT_TRUE(out[1].contains("■ データ行 1\n"+out[3])&&out[1].contains("■ データ行 6\n"+out[8]));
 EXPECT_FALSE(out[1].contains("■ データ行 3"));EXPECT_FALSE(out[1].contains("■ データ行 4"));
 EXPECT_TRUE(out[2].contains("3\t保留\t空欄：担当\t003\t\t2027/01/26\t"));
 EXPECT_TRUE(out[2].contains("4\t保留\t入力行が完全に反復\t004\t鈴木")&&out[2].contains("5\t保留"));
 EXPECT_EQ(out[5],QStringLiteral("作成保留（データ行 3）\n空欄：担当"));
 EXPECT_TRUE(out[6].contains("作成保留")&&out[7].contains("作成保留"));
}
TEST(DraftTest, TableMessageDraftsRejectAmbiguityAndUnsafeTableValues) {
 const QString task="table-message-drafts";
 const QString marker=QStringLiteral("【テンプレート】\n");
 const QString section=QStringLiteral("\n【データ】\n");
 auto input=[&](const QString& format,const QString& rows){return marker+format+section+rows;};
 for(const auto& bad:QStringList{"［ID", "ID］", "［［ID］］", "［id］", "［ない列］", "［］","ただの文字"})
  EXPECT_TRUE(Suggestions(task,input(bad,"ID\n001")).isEmpty())<<bad.toStdString();
 for(const auto& bad:QStringList{"ID\tID\n001\t002","ID\t担当\n001","ID\n＝1","ID\n+1","ID\n\"001\"","ID\n001\n\n002","ID\n001\n【データ】","ID\n＜a＞"})
  EXPECT_TRUE(Suggestions(task,input("［ID］",bad)).isEmpty())<<bad.toStdString();
 EXPECT_TRUE(Suggestions(task,input("［ID］","ID\n001")+"\n【データ】").isEmpty());
 auto out=Suggestions(task,input("ID：［ID］\n- 確認",QStringLiteral("ID\t備考\n001\t\n　\t未記入")));
 ASSERT_EQ(out.size(),5);EXPECT_TRUE(out[0].contains("作成済み 1行 / 保留 1行"));
 EXPECT_EQ(out[3],QStringLiteral("ID：001\n- 確認"));EXPECT_TRUE(out[4].contains("空欄：ID"));
 out=Suggestions(task,input("［ID］",QStringLiteral("ID\t備考\n\t空欄\n　\t空欄2")));
 ASSERT_EQ(out.size(),5);EXPECT_TRUE(out[1].contains("作成できた文面はありません"));
 QString many="ID";for(int i=0;i<41;++i)many+="\n"+QString::number(i);
 EXPECT_TRUE(Suggestions(task,input("［ID］",many)).isEmpty());
 EXPECT_TRUE(SupportsPairedTableInput(task));
 const auto paired=ComposePairedTableDraft(task,"［ID］を確認\r\n","ID\r\n001\r\n","","");
 EXPECT_EQ(paired,QStringLiteral("【テンプレート】\n［ID］を確認\n\n【データ】\nID\n001"));
 EXPECT_EQ(Suggestions(task,paired)[3],QStringLiteral("001を確認\n"));
 EXPECT_TRUE(ComposePairedTableDraft(task,"［id］","ID\n001","","").isEmpty());
 EXPECT_TRUE(ComposePairedTableDraft(task,"［ID］","ID\n001","ID","").isEmpty());
}


TEST(DraftTest, BackupFreshnessUsesActualPrecisionAndExplicitThreshold) {
 const QString task="table-backup-freshness";
 const auto input=QStringLiteral("基準時刻：2027/01/01 00:00:30\n範囲\t対象\t最終成功時刻\t許容間隔分\n"
  "NAS-A\t001\t2026/12/31 23:00:30\t60\n"
  "NAS-A\t002\t2026/12/31 23:00:29\t60\n"
  "NAS-A\t003\t2026/12/31 23:00\t60\n"
  "NAS-A\t004\t2026/12/31 22:59\t60\n"
  "NAS-B\t005\t2026/12/31 23:01\t60\n"
  "NAS-B\t006\t2027/01/01 00:00\t60\n"
  "NAS-B\t007\t2027/01/01 00:00:31\t60\n"
  "NAS-B\t008\t未記録\t60\n"
  "NAS-B\t009\t\t60\n"
  "NAS-B\t010\t2026/02/29 00:00:00\t60\n"
  "NAS-B\t011\t2026/12/31 23:00:00\t0\n"
  "NAS-B\t012\t2026/12/31 23:00:00\t60\n"
  "NAS-B\t012\t2026/12/31 22:00:00\t60\n"
  "NAS-C\t012\t2026/12/31 23:00:30\t60\n"
  "\t013\t2026/12/31 23:00:30\t60");
 ASSERT_TRUE(IsLocalRule(task));EXPECT_TRUE(AssistantTaskMatches(task,"記録確認","NAS 許容間隔",1));
 ASSERT_TRUE(structured_notes::StructuredMemoTemplate("table-backup-freshness"));
 const auto out=Suggestions(task,input);ASSERT_EQ(out.size(),5);
 EXPECT_TRUE(out[0].contains("入力 15行 / 許容以内 3行 / 期限超過 2行 / 保留 9行 / 未記録 1行"))<<out[0].toStdString();
 EXPECT_TRUE(out[1].contains("1\t許容以内\t記録上の経過が許容以内\t3600\t3600\tNAS-A\t001"));
 EXPECT_TRUE(out[1].contains("2\t期限超過\t記録上の経過が許容超過\t3601\t3601\tNAS-A\t002"));
 EXPECT_TRUE(out[1].contains("3\t保留\t分精度のため境界を判定不能\t3571\t3630\tNAS-A\t003"));
 EXPECT_TRUE(out[1].contains("4\t期限超過\t記録上の経過が許容超過\t3631\t3690\tNAS-A\t004"));
 EXPECT_TRUE(out[2].contains("NAS-A\t4\t1\t2\t1\t0"));
 EXPECT_TRUE(out[3].contains("NAS-A\t002")&&out[3].contains("NAS-A\t004")&&!out[3].contains("NAS-A\t003"));
 EXPECT_TRUE(out[4].contains("分精度のため未来か未確定")&&out[4].contains("基準より未来")&&out[4].contains("最終成功記録なし")&&out[4].contains("最終成功時刻空欄")&&out[4].contains("対象キー重複"));
 EXPECT_FALSE(out[4].contains("NAS-C\t012"));
}
TEST(DraftTest, BackupFreshnessRejectsUnsafeOrAmbiguousInputs) {
 const QString task="table-backup-freshness";
 const QString prefix=QStringLiteral("基準時刻：2027-01-01 00:00:30\n範囲\t対象\t最終成功時刻\t許容間隔分\n");
 auto valid=prefix+"NAS\t0001\t2026-12-31T23:00:30\t0060";
 auto out=Suggestions(task,valid);ASSERT_EQ(out.size(),5);
 EXPECT_TRUE(out[1].contains("NAS\t0001\t2026-12-31T23:00:30\t0060"));
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("00:00:30\n","00:00\n")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("2027-01-01","2027-02-29")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("許容間隔分","分")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("0001","＝1")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("0001","\"001\"")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(valid)+"\nNAS\t002").isEmpty());
 EXPECT_TRUE(Suggestions(task,prefix).isEmpty());
 auto bad=Suggestions(task,prefix+"NAS\t001\t2026-12-31 23:00:30\t60.5");ASSERT_EQ(bad.size(),5);
 EXPECT_TRUE(bad[4].contains("許容間隔不明・形式対象外"));
 QString many=prefix;for(int i=0;i<101;++i)many+="NAS\t"+QString::number(i)+"\t未記録\t60\n";
 EXPECT_TRUE(Suggestions(task,many).isEmpty());
}


TEST(DraftTest, ChangeVerificationPreservesExactBeforePlanObservedAndEmpty) {
 const QString task="table-change-verification";
 const auto input=QStringLiteral("範囲\t項目\t変更前\t予定値\t実績値\n"
  "NAS-A\t001\tOFF\tON\tON\n"
  "NAS-A\t002\tOFF\tON\tOFF\n"
  "NAS-A\t003\tOFF\tON\t保留値\n"
  "NAS-A\t004\tON\tON\tON\n"
  "NAS-B\t005\tON\tON\tOFF\n"
  "NAS-B\t006\t【空値】\t001\t001\n"
  "NAS-B\t007\t001\t【空値】\t【空値】\n"
  "NAS-B\t008\t001\t002\t\n"
  "NAS-B\t009\t\t002\t002\n"
  "NAS-B\t010\t001\t\t001\n"
  "NAS-B\t011\t001\t002\t002\n"
  "NAS-B\t011\t001\t003\t003\n"
  "NAS-C\t011\t001\t002\t002\n"
  "NAS-C\t012\t001\t01\t1\n"
  "\t013\t同じ\t同じ\t同じ");
 ASSERT_TRUE(IsLocalRule(task));EXPECT_TRUE(AssistantTaskMatches(task,"設定変更","FortiGate 予定 実績",1));
 ASSERT_TRUE(structured_notes::StructuredMemoTemplate("table-change-verification"));
 const auto out=Suggestions(task,input);ASSERT_EQ(out.size(),7);
 EXPECT_TRUE(out[0].contains("入力 15行 / 予定値一致 4行 / 変更なし予定一致 1行 / 旧値一致 1行 / 予定外の値 3行 / 保留 6行"))<<out[0].toStdString();
 EXPECT_TRUE(out[1].contains("4\t変更なし予定一致\t変更前・予定値・実績値の一致\tNAS-A\t004\tON\tON\tON"));
 EXPECT_TRUE(out[1].contains("7\t予定値一致\t変更前と異なる予定値に実績値が一致\tNAS-B\t007\t001\t【空値】\t【空値】"));
 EXPECT_TRUE(out[2].contains("NAS-A\t4\t1\t1\t1\t1\t0"));
 EXPECT_TRUE(out[3].contains("NAS-A\t001")&&out[3].contains("NAS-B\t006")&&out[3].contains("NAS-B\t007")&&out[3].contains("NAS-C\t011"));
 EXPECT_FALSE(out[3].contains("NAS-B\t011"));
 EXPECT_TRUE(out[4].contains("NAS-A\t002")&&!out[4].contains("NAS-A\t001"));
 EXPECT_TRUE(out[5].contains("変更なし予定と異なる実績値")&&out[5].contains("NAS-C\t012\t001\t01\t1"));
 EXPECT_TRUE(out[6].contains("未記入：実績値")&&out[6].contains("未記入：変更前")&&out[6].contains("未記入：予定値")&&out[6].contains("同一範囲・項目が重複"));
 EXPECT_FALSE(SupportsPairedTableInput(task));
}
TEST(DraftTest, ChangeVerificationRejectsUnsafeMalformedAndOverLimit) {
 const QString task="table-change-verification";
 const QString prefix=QStringLiteral("範囲\t項目\t変更前\t予定値\t実績値\n");
 auto valid=prefix+"A\t0001\tABC\tabc\tabc";
 auto out=Suggestions(task,valid);ASSERT_EQ(out.size(),7);EXPECT_TRUE(out[1].contains("A\t0001\tABC\tabc\tabc"));
 for(const auto& bad:QStringList{"A\t001\t＝1\t2\t2","A\t001\t1\t2\t\"2\"","A\t001\t1\t2","A\t001\t1\t2\t3\t4","A\t【空値】\t1\t2\t2","A\t001\t1\t2\t@name"})
  EXPECT_TRUE(Suggestions(task,prefix+bad).isEmpty())<<bad.toStdString();
 EXPECT_TRUE(Suggestions(task,QString(valid).replace("実績値","実績")).isEmpty());
 EXPECT_TRUE(Suggestions(task,prefix).isEmpty());
 QString many=prefix;for(int i=0;i<101;++i)many+="A\t"+QString::number(i)+"\t1\t2\t2\n";
 EXPECT_TRUE(Suggestions(task,many).isEmpty());
 auto blank=Suggestions(task,prefix+"A\t001\t\t\t");ASSERT_EQ(blank.size(),7);
 EXPECT_TRUE(blank[6].contains("未記入：変更前、予定値、実績値"));
 auto exact=Suggestions(task,prefix+"A\t001\t【空値】\t【空値】\t【空値】");ASSERT_EQ(exact.size(),7);
 EXPECT_TRUE(exact[0].contains("変更なし予定一致 1行"));
}

TEST(DraftTest, ComposeSelectedReportSections){
 const QString task="table-change-verification";
 const QString original="範囲\t項目\t変更前\t予定値\t実績値\nA\t001\tOFF\tON\tON\nA\t002\t001\t01\t1";
 const QStringList outputs=Suggestions(task,original);
 ASSERT_EQ(outputs.size(),7);
 QStringList labels;for(int i=0;i<outputs.size();++i)labels<<QString("確認%1").arg(i);
 const auto combined=ComposeReportBundle(task,original,labels,outputs,{5,0,3});
 EXPECT_EQ(combined,QString("■ 確認0\n")+outputs[0]+"\n\n■ 確認3\n"+outputs[3]+"\n\n■ 確認5\n"+outputs[5]);
 EXPECT_TRUE(combined.contains("A\t002\t001\t01\t1"));
 EXPECT_TRUE(ComposeReportBundle(task,original,labels,outputs,{}).isEmpty());
 EXPECT_TRUE(ComposeReportBundle(task,original,labels,outputs,{0,0}).isEmpty());
 EXPECT_TRUE(ComposeReportBundle(task,original,labels,outputs,{-1}).isEmpty());
 EXPECT_TRUE(ComposeReportBundle(task,original,labels,outputs,{7}).isEmpty());
 EXPECT_TRUE(ComposeReportBundle("table-message-drafts",original,labels,outputs,{0}).isEmpty());
 EXPECT_TRUE(ComposeReportBundle(task,"password secret",labels,outputs,{0}).isEmpty());
 auto bad=labels;bad[0]="a\nb";EXPECT_TRUE(ComposeReportBundle(task,original,bad,outputs,{0}).isEmpty());
 auto large=outputs;large[0]=QString(12000,QChar(0x3042));EXPECT_TRUE(ComposeReportBundle(task,original,labels,large,{0}).isEmpty());
 auto malformed=outputs;malformed[0]="<think>xx";EXPECT_TRUE(ComposeReportBundle(task,original,labels,malformed,{0}).isEmpty());
 EXPECT_EQ(ComposeReportBundle(task,original,labels,malformed,{5}),QString("■ 確認5\n")+outputs[5]);
}

TEST(DraftTest, IncidentReportPreservesRecordsAndTimingUncertainty){
 const QString task="incident-report";
 const QString input=QStringLiteral(
   "件名：共有接続障害\n時刻系：JST\n発生時刻：2026/12/29 09:10\n"
   "検知時刻：2026/12/29 09:12:30\n対象範囲：拠点A\n影響：PC-001の接続不可\n"
   "現在の状態：調査中\n原因：未確認\n復旧時刻：2026/12/29 10:02\n"
   "復旧確認：未確認\n【時系列】\n時刻\t種別\t記録\n"
   "2026/12/29 10:02\t観測\t接続試行\n"
   "2026/12/29 09:12:30\t検知\t問い合わせ001\n"
   "2026/12/29 09:12\t確認\t記録002\n"
   "未確認\t記録\t時刻不明\n"
   "\t観測\t記録003\n"
   "2026/02/30 01:00\t確認\t日付不明\n"
   "2026/12/29 09:12:30\t\t種別なし");
 ASSERT_TRUE(IsLocalRule(task));EXPECT_TRUE(AssistantTaskMatches(task,"障害連絡","インシデント",1));
 const auto out=Suggestions(task,input);ASSERT_EQ(out.size(),5);
 EXPECT_TRUE(out[0].contains("現在の状態：調査中"));EXPECT_TRUE(out[0].contains("原因：未確認"));
 EXPECT_TRUE(out[0].contains("検知まで（入力時刻の差）：00:01:31～00:02:30"));
 EXPECT_TRUE(out[0].contains("復旧時刻まで（入力時刻の差）：00:51:01～00:52:59"));
 EXPECT_TRUE(out[0].contains("実停止時間を自動判定していません"));
 EXPECT_LT(out[1].indexOf("記録002"),out[1].indexOf("問い合わせ001"));
 EXPECT_LT(out[1].indexOf("問い合わせ001"),out[1].indexOf("接続試行"));
 EXPECT_TRUE(out[2].contains("時刻未確認の記載"));EXPECT_TRUE(out[2].contains("時刻空欄"));
 EXPECT_TRUE(out[2].contains("時刻形式対象外"));EXPECT_TRUE(out[2].contains("種別または記録空欄"));
 EXPECT_TRUE(out[3].contains("秒精度 1行 / 分精度 2行 / 保留 4行"));
 EXPECT_TRUE(out[3].contains("分精度は同分内順序未確定"));
 EXPECT_LT(out[4].indexOf("接続試行"),out[4].indexOf("問い合わせ001"));
 const auto no_zone=Suggestions(task,QString(input).replace("時刻系：JST","時刻系：混在"));
 ASSERT_EQ(no_zone.size(),5);EXPECT_FALSE(no_zone[0].contains("入力時刻の差"));
 EXPECT_TRUE(no_zone[2].contains("時刻系未確定"));
 const auto reverse=Suggestions(task,QString(input).replace("2026/12/29 10:02\n","2026/12/29 09:00\n"));
 ASSERT_EQ(reverse.size(),5);EXPECT_TRUE(reverse[3].contains("時刻の前後関係が確定しません"));
}
TEST(DraftTest, IncidentReportRefusesMalformedAndDoesNotInventCompletion){
 const QString task="incident-report";
 const QString head="件名：共有障害\n現在の状態：確認中\n【時系列】\n時刻\t種別\t記録\n";
 const auto empty=Suggestions(task,head);ASSERT_EQ(empty.size(),5);
 EXPECT_TRUE(empty[0].contains("確認中"));EXPECT_FALSE(empty[0].contains("復旧確認："));
 EXPECT_TRUE(empty[3].contains("復旧確認：未記入"));
 EXPECT_TRUE(empty[3].contains("入力 0行"));
 EXPECT_TRUE(Suggestions(task,"件名：共有障害\n【時系列】\n時刻\t種別\t記録").isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(head).replace("件名：共有障害","件名：共有障害\n件名：重複")).isEmpty());
 EXPECT_TRUE(Suggestions(task,QString(head).replace("種別\t記録","種別\t内容")).isEmpty());
 EXPECT_TRUE(Suggestions(task,head+"2026/12/29 09:00\t確認\t＝1").isEmpty());
 EXPECT_TRUE(Suggestions(task,head+"2026/12/29 09:00\t確認\tpassword").isEmpty());
 EXPECT_TRUE(Suggestions(task,head+"2026/12/29 09:00\t確認").isEmpty());
 QString many=head;for(int i=0;i<101;++i)many+="2026/12/29 09:00\t確認\t記録\n";
 EXPECT_TRUE(Suggestions(task,many).isEmpty());
}

TEST(DraftTest, TripleChangeExactUnionAndUnknown){
 const QString a=QStringLiteral("範囲\t項目\t変更前\r\nA\t001\tOFF\r\nA\t002\t001\r\nA\t003\t【空値】\r\nA\t006\t【空値】\r\n");
 const QString b=QStringLiteral("範囲\t項目\t値\nA\t002\t01\nA\t001\tON\nA\t004\t0\nA\t006\t【空値】");
 const QString c=QStringLiteral("範囲\t項目\t実績値\nA\t005\t1\nA\t001\tON\nA\t002\t001\nA\t003\t【空値】\nA\t006\t【空値】");
 const auto merged=ComposeTripleChangeDraft(a,b,c);
 EXPECT_EQ(merged,QStringLiteral("範囲\t項目\t変更前\t予定値\t実績値\nA\t001\tOFF\tON\tON\nA\t002\t001\t01\t001\nA\t003\t【空値】\t\t【空値】\nA\t006\t【空値】\t【空値】\t【空値】\nA\t004\t\t0\t\nA\t005\t\t\t1"));
 const auto out=Suggestions("table-change-verification",merged);ASSERT_EQ(out.size(),7);
 EXPECT_TRUE(out[0].contains("予定値一致 1行 / 変更なし予定一致 1行 / 旧値一致 1行 / 予定外の値 0行 / 保留 3行"));
 EXPECT_TRUE(out[6].contains("未記入：予定値\tA\t003\t【空値】\t\t【空値】"));
 const auto h=QStringLiteral("範囲\t項目\t値");
 EXPECT_EQ(ComposeTripleChangeDraft(h,h,h+"\nA\t0001\t01"),QStringLiteral("範囲\t項目\t変更前\t予定値\t実績値\nA\t0001\t\t\t01"));
 const auto distinct=Suggestions("table-change-verification",ComposeTripleChangeDraft(h+"\nA\t001\t1",h+"\nA\t01\t2",h+"\nA\t1\t3"));ASSERT_EQ(distinct.size(),7);EXPECT_TRUE(distinct[0].contains("保留 3行"));
}
TEST(DraftTest, TripleChangeRejectsConflictingAndUnsafeInputs){
 const QString h=QStringLiteral("範囲\t項目\t値"),v=h+"\nA\t001\tON";
 EXPECT_FALSE(SupportsPairedTableInput("table-change-verification"));
 EXPECT_TRUE(ComposePairedTableDraft("table-change-verification",v,v,"","").isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,v,v+"\nA\t001\tOFF").isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,h+"\nA\t\tON",v).isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,h+"\n【空値】\t001\tON",v).isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,v,h+"\nA\t001\t＝1").isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,v,h+"\nA\t001\tpassword").isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,v,QString(v).replace("値","予定値")).isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(v,v,v+"\nA\t002").isEmpty());
 EXPECT_TRUE(ComposeTripleChangeDraft(h,h,h).isEmpty());
 QString a=h,b=h;for(int i=0;i<60;++i){a+="\nA\t"+QString::number(i)+"\t1";b+="\nB\t"+QString::number(i)+"\t1";}
 EXPECT_TRUE(ComposeTripleChangeDraft(a,b,h).isEmpty());
}

TEST(DraftTest, ExactDocumentVersionComparisonPreservesWhitespaceAndLineOrder){
 const QString task="draft-version-compare";
 const QString a=QStringLiteral("同じ\nPC001 \n\n終わり\n");
 const QString b=QStringLiteral("同じ\nPC01\n\n終わり\n追記\n");
 const auto input=ComposeDraftVersionPair(a,b);
 EXPECT_EQ(input,QStringLiteral("【変更前の文】\n")+a+QStringLiteral("\n【変更後の文】\n")+b);
 const auto out=Suggestions(task,input);ASSERT_EQ(out.size(),4);
 EXPECT_TRUE(out[0].contains("旧 5行 / 新 6行"));
 EXPECT_TRUE(out[0].contains("一致 4行 / 削除 1行 / 追加 2行 / 変更群 2"));
 EXPECT_TRUE(out[0].contains("旧の末尾改行：あり / 新の末尾改行：あり"));
 EXPECT_TRUE(out[1].contains("削除  旧:2 新:—  長さ:6\n│PC001 "));
 EXPECT_TRUE(out[1].contains("追加  旧:— 新:2  長さ:4\n│PC01"));
 EXPECT_TRUE(out[1].contains("追加  旧:— 新:5  長さ:2\n│追記"));
 EXPECT_TRUE(out[2].contains("一致  旧:3 新:3  長さ:0\n│"));
 EXPECT_TRUE(out[2].contains("一致  旧:5 新:6  長さ:0\n│"));
 EXPECT_TRUE(out[3].contains("文字差分"));
 const QStringList labels={"概要","変更箇所","全行の対応","文字差分"};
 const auto bundle=ComposeReportBundle(task,input,labels,out,{0,1});
 EXPECT_EQ(bundle,QStringLiteral("■ 概要\n")+out[0]+QStringLiteral("\n\n■ 変更箇所\n")+out[1]);
 EXPECT_TRUE(AssistantTaskMatches(task,"文章比較","前回 差分",1));
 EXPECT_FALSE(SupportsPairedTableInput(task));
 const auto same=Suggestions(task,ComposeDraftVersionPair(a,a));ASSERT_EQ(same.size(),4);
 EXPECT_TRUE(same[0].contains("一致 5行 / 削除 0行 / 追加 0行 / 変更群 0"));
 EXPECT_TRUE(same[1].endsWith("差分なし"));EXPECT_TRUE(same[3].endsWith("差分なし"));
 const auto empty=Suggestions(task,ComposeDraftVersionPair("",b));ASSERT_EQ(empty.size(),4);
 EXPECT_TRUE(empty[0].contains("旧 0行 / 新 6行"));
 EXPECT_TRUE(empty[0].contains("一致 0行 / 削除 0行 / 追加 6行"));
 const auto removed=Suggestions(task,ComposeDraftVersionPair(a,""));ASSERT_EQ(removed.size(),4);
 EXPECT_TRUE(removed[0].contains("旧 5行 / 新 0行"));
 const auto final_lf=Suggestions(task,ComposeDraftVersionPair("A","A\n"));ASSERT_EQ(final_lf.size(),4);
 EXPECT_TRUE(final_lf[0].contains("旧の末尾改行：なし / 新の末尾改行：あり"));
}
TEST(DraftTest, DocumentVersionBoundsAndNoInferredChange){
 const QString task="draft-version-compare";
 const auto cases=Suggestions(task,ComposeDraftVersionPair("Ａ1\nX","A1\nx"));ASSERT_EQ(cases.size(),4);
 EXPECT_TRUE(cases[0].contains("一致 0行 / 削除 2行 / 追加 2行"));
 EXPECT_TRUE(cases[1].contains("│Ａ1"));EXPECT_TRUE(cases[1].contains("│A1"));
 const auto coarse=Suggestions(task,ComposeDraftVersionPair(QString(1200,'a'),QString(1200,'b')));
 ASSERT_EQ(coarse.size(),4);EXPECT_TRUE(coarse[0].contains("大きい差分は一括表示"));
 EXPECT_TRUE(coarse[3].contains("細かな対応は未算出"));
 for(const QString bad:{QStringLiteral("password"),QStringLiteral("https://example.com"),QStringLiteral("A\r\nB"),
   QStringLiteral("【変更後の文】"),QStringLiteral("【変更前の文】"),QString(QChar(0x2028)),QString(8001,'A'),QString(100,'\n')})
   EXPECT_TRUE(ComposeDraftVersionPair(bad,"通常文").isEmpty())<<bad.toStdString();
 EXPECT_TRUE(ComposeDraftVersionPair("","").isEmpty());
 EXPECT_TRUE(Suggestions(task,"見出しなし").isEmpty());
 EXPECT_TRUE(Suggestions(task,QStringLiteral("【変更前の文】\nA\n【変更後の文】\nB\n【変更後の文】\nC")).isEmpty());
}
}  // namespace
}  // namespace mozc::gui::assist
