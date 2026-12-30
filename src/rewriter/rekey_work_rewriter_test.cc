// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#include "rewriter/rekey_work_rewriter.h"

#include <chrono>
#include <set>
#include <memory>
#include <string>
#include <string_view>

#include "composer/composer.h"
#include "composer/table.h"
#include "converter/attribute.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "request/conversion_request.h"
#include "rewriter/rekey_work_suggestions.h"
#include "rewriter/rekey_tools.h"
#include "testing/gunit.h"

namespace mozc {
namespace {
using rekey_work::Settings;
using rekey_work::Suggest;
constexpr rekey_work::Clock kDec{std::chrono::year(2026) / 12 / 29, 15, 30, 45};

TEST(RekeyWorkTest, YearLabelsAreNotSubmitted) {
  for (const auto* text : {"1がつ12", "１がつ１２にち", "1月12日", "1/12", "０１／１２"}) {
    const auto result = Suggest(text, kDec, {});
    ASSERT_GE(result.items.size(), 2) << text;
    EXPECT_EQ(result.items[0].value, "1月12日(火)");
    EXPECT_EQ(result.items[0].description, "2027年・来年");
    EXPECT_EQ(result.items[1].value, "1月12日(月)");
    EXPECT_EQ(result.items[1].description, "2026年・今年");
    EXPECT_LE(result.items.size(), 3);
  }
  const auto given = Suggest("2026ねん1がつ12", kDec, {});
  ASSERT_FALSE(given.items.empty());
  for (const auto& item : given.items) EXPECT_TRUE(item.value.starts_with("2026"));
  const auto leap = Suggest("2028/2/29", kDec, {});
  ASSERT_FALSE(leap.items.empty());
  EXPECT_EQ(leap.items[0].value, "2028年2月29日(火)");
  const auto jan = Suggest("12月31", {std::chrono::year(2027)/1/1}, {});
  ASSERT_GE(jan.items.size(), 2);
  EXPECT_EQ(jan.items[0].description, "2026年・昨年");
  EXPECT_EQ(jan.items[1].description, "2027年・今年");
}

TEST(RekeyWorkTest, CorrectionIsExplicitAndYearSpecific) {
  const auto mismatch = Suggest("2027ねん1がつ12にち（げつ）", kDec, {});
  EXPECT_TRUE(mismatch.warning.starts_with("曜日不一致"));
  ASSERT_EQ(mismatch.items.size(), 1);
  EXPECT_EQ(mismatch.items[0].value, "2027年1月12日(火)");
  EXPECT_TRUE(Suggest("2027年1月12日(火)", kDec, {}).warning.empty());
  EXPECT_TRUE(Suggest("1月12日(月)", kDec, {}).warning.empty());
  EXPECT_TRUE(Suggest("1月12日(金)", kDec, {}).warning.empty());
  EXPECT_TRUE(Suggest("2026/02/29(月)", kDec, {}).items.empty());
  const auto sentence = rekey_work::CheckWeekday(
      "2027ねん1がつ12にち(げつ)にさぎょうします", "2027年01月12日（月）に作業します");
  ASSERT_EQ(sentence.items.size(), 1);
  EXPECT_EQ(sentence.items[0].value, "2027年01月12日（火）に作業します");
  EXPECT_TRUE(rekey_work::CheckWeekday("2027/1/12(月)", "2027/1/12(火)").items.empty());
}

TEST(RekeyWorkTest, PlanningAndLocalDateFormats) {
  struct Case { const char* key; const char* value; };
  for (const auto& c : {
      Case{"らいしゅうきん","1月8日(金)"}, Case{"さらいしゅうか","1月12日(火)"},
      Case{"らいげつまつ","1月31日(日)"}, Case{"らいげつだい2か","1月12日(火)"},
      Case{"らいげつさいしゅうきん","1月29日(金)"}, Case{"2しゅうかんご","1月12日(火)"},
      Case{"ねんどまつ","2027年3月31日(水)"}, Case{"らいねんど","2027年4月1日(木)"},
      Case{"1がつ12から15","1月12日(火)～15日(金)"},
      Case{"1がつ12と19と26","1月12日(火)、1月19日(火)、1月26日(火)"},
      Case{"きょうふぁいる","20261229"}, Case{"いまふぁいる","20261229_153045"},
      Case{"こんげつぶん","2026年12月分"}, Case{"せんげつぶん","2026年11月分"},
      Case{"ていれいふぁいる","20261229_定例会議事録"}}) {
    const auto result = Suggest(c.key, kDec, {});
    ASSERT_FALSE(result.items.empty()) << c.key;
    EXPECT_EQ(result.items[0].value, c.value) << c.key;
  }
  EXPECT_TRUE(Suggest("よくしゅう", kDec, {}).items.empty());
  EXPECT_TRUE(Suggest("よくしゅう", kDec, {}, "文中1月12日(火)").items.empty());
  const auto next = Suggest("よくしゅう", kDec, {}, "1月12日(火)");
  ASSERT_EQ(next.items.size(), 1);
  EXPECT_EQ(next.items[0].value, "1月19日(火)");
  Settings prefs;
  prefs.fiscal_month = 1;
  prefs.holidays = "2027/01/01,2027/01/04";
  const auto end = Suggest("ねんどまつ", kDec, prefs);
  ASSERT_FALSE(end.items.empty());
  EXPECT_EQ(end.items[0].value, "2026年12月31日(木)");
  const auto business = Suggest("3えいぎょうびご", kDec, prefs);
  ASSERT_EQ(business.items.size(), 1);
  EXPECT_EQ(business.items[0].value, "1月5日(火)");
  prefs.holidays = "2027/02/29";
  EXPECT_TRUE(Suggest("3営業日後", kDec, prefs).items.empty());
}

TEST(RekeyWorkTest, HoursProgressAndTechnicalUnits) {
  struct Case { const char* key; const char* value; const char* note; };
  for (const auto& c : {
      Case{"14じから90ぷん","14:00～15:30","1時間30分"},
      Case{"22じから3じかん","22:00～翌1:00","3時間"},
      Case{"９：５７～１０：５９","9:57～10:59","1時間2分"},
      Case{"9じから18じきゅうけい1","9:00～18:00","実働8時間"},
      Case{"1.5じかん","1時間30分","90分"}, Case{"いまから30ぷん","16:00","30分後"},
      Case{"120だいちゅう93だい","120台中93台","77.5%・残り27台"},
      Case{"５０件中４８件","50件中48件","96%・残り2件"},
      Case{"32にんちゅう28にん","32人中28人","87.5%・残り4人"},
      Case{"93/120だい","93台／120台","77.5%・残り27台"},
      Case{"3件中2件","3件中2件","66.7%・残り1件"},
      Case{"10台中0台","10台中0台","0%・残り10台"},
      Case{"100から125","100→125（25%増）","+25"},
      Case{"4000えん×8にん","32,000円","8人分"},
      Case{"11.39TBから12.20TB","0.81TB増加（約7.1%）","容量差"},
      Case{"1536MiB","1.5GiB","容量換算"}, Case{"100Mbps","12.5MB/s","理論値"},
      Case{"192.168.1.0/26","255.255.255.192","サブネットマスク"},
      Case{"2026/12/31 20:00 UTC","2027/01/01 05:00 JST","+9時間"}}) {
    const auto result = Suggest(c.key, kDec, {});
    ASSERT_FALSE(result.items.empty()) << c.key;
    EXPECT_EQ(result.items[0].value, c.value) << c.key;
    EXPECT_EQ(result.items[0].description, c.note) << c.key;
  }
}

TEST(RekeyWorkTest, CombinedDatesClocksAndRangeRespectBothSettings) {
  for (auto* key : {"1がつ12にち9じ30から10じ", "1月12日9時30分～10時",
                    "１月１２日　９時３０分から１０時", "1がつ12 9じ30から10じ",
                    "1月12日の9時30から10時まで"}) {
    const auto r = Suggest(key, kDec, {});
    ASSERT_EQ(r.items.size(), 3) << key;
    EXPECT_EQ(r.items[0].value, "1月12日(火) 9:30～10:00");
    EXPECT_EQ(r.items[0].description, "2027年・来年・所要30分");
    EXPECT_EQ(r.items[1].value, "1月12日(月) 9:30～10:00");
    EXPECT_EQ(r.items[2].value, "2027年1月12日(火) 9:30～10:00");
  }
  const auto explicit_day = Suggest("2027年1月12日午後3時半", kDec, {});
  ASSERT_FALSE(explicit_day.items.empty());
  EXPECT_EQ(explicit_day.items[0].value, "2027年1月12日(火) 15:30");
  for (auto* key : {"1月12日9時から8時", "1月12日  9時", "1がつ129じ30",
                    "1月12日午後12時", "1月12日9時に集合", "2026年2月29日9時"})
    EXPECT_TRUE(Suggest(key, kDec, {}).items.empty()) << key;
  Settings prefs;
  prefs.times = false;
  EXPECT_TRUE(Suggest("1月12日9時", kDec, prefs).items.empty());
  prefs.times = true; prefs.dates = false;
  EXPECT_TRUE(Suggest("1月12日9時", kDec, prefs).items.empty());
  auto minute = Suggest("9じ30", kDec, {});
  ASSERT_FALSE(minute.items.empty());
  EXPECT_EQ(minute.items[0].value, "9:30");
  auto pm = Suggest("ごご3じ30", kDec, {});
  ASSERT_FALSE(pm.items.empty());
  EXPECT_EQ(pm.items[0].value, "15:30");
  EXPECT_TRUE(Suggest("午前12時", kDec, {}).items.empty());
}

TEST(RekeyWorkTest, CompleteMinuteAndGregorianRangeGrid) {
  using namespace std::chrono;
  const auto two=[](unsigned n){return (n<10?"0":std::string())+std::to_string(n);};
  for(unsigned h=0;h<24;++h)for(unsigned m=0;m<60;++m){
    const auto key=std::to_string(h)+"じ"+std::to_string(m);
    const auto result=Suggest(key,kDec,{});
    ASSERT_FALSE(result.items.empty())<<key;
    EXPECT_EQ(result.items[0].value,std::to_string(h)+":"+two(m));
  }
  const std::string_view day_names[]={"日","月","火","水","木","金","土"};
  for(unsigned m=1;m<=12;++m)for(unsigned d=1;d<=31;++d){
    const auto date=year(2028)/month(m)/day(d);
    const auto label="2028年"+std::to_string(m)+"月"+std::to_string(d)+"日";
    const auto result=Suggest(label+"9時15分から10時45分",kDec,{});
    if(!date.ok()){EXPECT_TRUE(result.items.empty())<<label;continue;}
    ASSERT_FALSE(result.items.empty())<<label;
    EXPECT_EQ(result.items[0].value,label+"("+std::string(day_names[weekday(sys_days(date)).c_encoding()])+") 9:15～10:45");
    EXPECT_EQ(result.items[0].description,"2028年・所要1時間30分");
  }
}

TEST(RekeyWorkTest, FullDateRangesAndMultiDayMaintenance) {
  struct Case { const char* key; const char* first; const char* label; };
  for (const auto& c : {
      Case{"1がつ29から2がつ2", "1月29日(金)～2月2日(火)", "2027年・来年・5日間"},
      Case{"2026/12/30～2027/1/4", "2026年12月30日(水)～2027年1月4日(月)", "2026年→2027年・6日間"},
      Case{"12月30日から1月4日まで", "2026年12月30日(水)～2027年1月4日(月)", "2026年→2027年・6日間"},
      Case{"2027年3月31日から翌年4月1日", "2027年3月31日(水)～2028年4月1日(土)", "2027年→2028年・368日間"},
      Case{"2028/2/28から3/1", "2028年2月28日(月)～3月1日(水)", "2028年・3日間"},
      Case{"12月31日22時から1月1日4時", "2026年12月31日(木) 22:00～2027年1月1日(金) 4:00", "2026年→2027年・所要6時間"},
      Case{"2027年1月12日9時から1月13日10時30分", "2027年1月12日(火) 9:00～1月13日(水) 10:30", "2027年・来年・所要1日1時間30分"},
      Case{"2027/1/12 09:00～2027/1/13 09:00", "2027年1月12日(火) 9:00～2027年1月13日(水) 9:00", "2027年・来年・所要1日"},
      Case{"2027年1月12日9時から1月12日10時", "2027年1月12日(火) 9:00～1月12日(火) 10:00", "2027年・来年・所要1時間"}}) {
    const auto result = Suggest(c.key, kDec, {});
    ASSERT_FALSE(result.items.empty()) << c.key;
    EXPECT_EQ(result.items[0].value, c.first) << c.key;
    EXPECT_EQ(result.items[0].description, c.label) << c.key;
  }
  const auto range = Suggest("1月29日から2月2日", kDec, {});
  ASSERT_EQ(range.items.size(), 2);
  EXPECT_EQ(range.items[1].value, "1月29日(木)～2月2日(月)");
  EXPECT_EQ(range.items[1].description, "2026年・今年・5日間");
  for (auto* key : {"2027年3月1日から2月28日", "1月4日から1月3日", "2027年2月28日から2月29日",
      "2027年1月12日10時から1月12日9時", "12月31日22時から1月1日", "1月1日から2027年1月2日",
      "2027年1月1日から翌年2028年1月1日", "2027年1月1日から2040年1月1日", "12月31日22時から1月1日4時に終了",
      "2027/1/12 09:00から2027/1/13", "1月1日から2月1日から3月1日"}) {
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty()) << key;
  }
  Settings prefs; prefs.times = false;
  EXPECT_TRUE(Suggest("12月31日22時から1月1日4時",kDec,prefs).items.empty());
  EXPECT_FALSE(Suggest("12月31日から1月1日",kDec,prefs).items.empty());
  prefs.times = true; prefs.dates = false;
  EXPECT_TRUE(Suggest("12月31日から1月1日",kDec,prefs).items.empty());
}

TEST(RekeyWorkTest, DateRangeCalendarAndDurationGrid) {
  using namespace std::chrono;
  const auto format=[](sys_days v){const year_month_day d(v);return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+std::to_string(unsigned(d.day()))+"日";};
  const std::string_view names[]={"日","月","火","水","木","金","土"};
  const auto full=[&](sys_days v){return format(v)+"("+std::string(names[weekday(v).c_encoding()])+")";};
  for (auto start=sys_days(year(2027)/12/1);start<sys_days(year(2029)/1/1);start+=days(1)) {
    for (unsigned delta : {0u,1u,2u,7u,30u,365u}) {
      const auto end=start+days(delta);
      const auto a=Suggest(format(start)+"から"+format(end),kDec,{});
      const int y=int(year_month_day(start).year()),ey=int(year_month_day(end).year());
      ASSERT_EQ(a.items.size(),1) << format(start) << format(end);
      EXPECT_EQ(a.items[0].value,full(start)+"～"+full(end));
      EXPECT_TRUE(a.items[0].description.ends_with(std::to_string(delta+1)+"日間"));
      const auto b=Suggest(format(start)+"9時から"+format(end)+"10時30分",kDec,{});
      ASSERT_EQ(b.items.size(),1);
      EXPECT_EQ(b.items[0].value,full(start)+" 9:00～"+full(end)+" 10:30");
      EXPECT_TRUE(b.items[0].description.ends_with("所要"+(delta?std::to_string(delta)+"日":"")+"1時間30分"));
    }
  }
}

TEST(RekeyWorkTest, AnchoredBusinessDeadlineAndRepeatedSchedule) {
  Settings prefs;
  prefs.holidays="2027/01/01,2027/01/04,2027/01/13";
  struct Case {const char* key;const char* value;const char* note;};
  for(const auto& c : {
      Case{"1がつ12にちから3えいぎょうびご","1月18日(月)","2027年1月12日(火)の3営業日後・土日と指定休日除外"},
      Case{"2026/12/29から3営業日後","2027年1月5日(火)","2026年12月29日(火)の3営業日後・土日と指定休日除外"},
      Case{"2027年1月5日の3営業日前","2026年12月29日(火)","2027年1月5日(火)の3営業日前・土日と指定休日除外"},
      Case{"2027年1月12日の2週間前","2026年12月29日(火)","2027年1月12日(火)の2週間前"},
      Case{"2028年2月28日から1日後","2028年2月29日(火)","2028年2月28日(月)の1日後"},
      Case{"1がつ12からまいしゅう3かい","1月12日(火)、1月19日(火)、1月26日(火)","2027年・来年・毎週3回"},
      Case{"2027年1月12日から隔週3回","2027年1月12日(火)、2027年1月26日(火)、2027年2月9日(火)","2027年・来年・隔週3回"},
      Case{"12月30日から2週間ごと3回","2026年12月30日(水)、2027年1月13日(水)、2027年1月27日(水)","2026年→2027年・隔週3回"},
      Case{"2027/1/12から3しゅうかんごと2かい","2027年1月12日(火)、2027年2月2日(火)","2027年・来年・3週間ごと2回"}}) {
    auto r=Suggest(c.key,kDec,prefs);ASSERT_FALSE(r.items.empty())<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;EXPECT_EQ(r.items[0].description,c.note)<<c.key;
  }
  auto r=Suggest("1月12日から毎週3回",kDec,prefs);
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[1].value,"1月12日(月)、1月19日(月)、1月26日(月)");
  for(auto* key:{"2027年2月29日から3営業日後","1月12日から0営業日後","1月12日から3661営業日後",
      "1月12日から3営業日","1月12日から3営業日後に", "1月12日から毎週", "1月12日から毎週1回",
      "1月12日から毎週9回", "1月12日から53週間ごと2回", "1月12日から毎週3回の会議",
      "1月12日の毎週3回", "9999年12月31日から1日後", "9999年12月31日から毎週2回"})
    EXPECT_TRUE(Suggest(key,kDec,prefs).items.empty())<<key;
  prefs.holidays="2027/02/29";
  EXPECT_TRUE(Suggest("1月12日から1営業日後",kDec,prefs).items.empty());
  EXPECT_FALSE(Suggest("1月12日から毎週3回",kDec,prefs).items.empty());
  prefs.dates=false;
  EXPECT_TRUE(Suggest("1月12日から3日後",kDec,prefs).items.empty());
  EXPECT_TRUE(Suggest("1月12日から毎週3回",kDec,prefs).items.empty());
}

TEST(RekeyWorkTest, AnchoredBusinessCalendarGrid) {
  using namespace std::chrono;
  const std::string_view names[]={"日","月","火","水","木","金","土"};
  const auto full=[&](sys_days v){const year_month_day d(v);return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+std::to_string(unsigned(d.day()))+"日";};
  const auto display=[&](sys_days d){return full(d)+"("+std::string(names[weekday(d).c_encoding()])+")";};
  Settings prefs;prefs.holidays="2027/01/01,2027/01/04,2027/02/11,2027/12/31,2028/01/03,2028/02/29";
  const std::set<sys_days> holidays={sys_days(year(2027)/1/1),sys_days(year(2027)/1/4),sys_days(year(2027)/2/11),sys_days(year(2027)/12/31),sys_days(year(2028)/1/3),sys_days(year(2028)/2/29)};
  for(auto start=sys_days(year(2026)/12/1);start<sys_days(year(2028)/3/1);start+=days(1)) {
    for(int n:{-14,-5,-1,1,5,14}){
      auto d=start;int left=std::abs(n);while(left){d+=days(n<0?-1:1);if(weekday(d).iso_encoding()<6&&!holidays.contains(d))--left;}
      const auto r=Suggest(full(start)+"から"+std::to_string(std::abs(n))+"営業日"+(n<0?"前":"後"),kDec,prefs);
      ASSERT_EQ(r.items.size(),1)<<full(start)<<n;EXPECT_EQ(r.items[0].value,display(d));
    }
    for(unsigned interval:{1u,2u,3u,5u}){
      for(unsigned n:{2u,4u,8u}){
        const auto r=Suggest(full(start)+"から"+std::to_string(interval)+"週間ごと"+std::to_string(n)+"回",kDec,prefs);
        ASSERT_EQ(r.items.size(),1)<<full(start)<<interval<<n;std::string want;
        for(unsigned i=0;i<n;++i){if(i)want+="、";want+=display(start+days(7*interval*i));}
        EXPECT_EQ(r.items[0].value,want);
      }
    }
  }
}

TEST(RekeyWorkTest, TransferRateAndDurationFromExplicitInputs) {
  struct Case {const char* key;const char* value;const char* note;};
  for(const auto& c:{
      Case{"500GBを2じかんで","平均約69.4444MB/s","入力容量÷経過時間"},
      Case{"31TBを6.5日で","平均約55.1994MB/s","入力容量÷経過時間"},
      Case{"1TBを1日2時間で","平均約10.6838MB/s","入力容量÷経過時間"},
      Case{"3600MBを1:00:00で","平均約1MB/s","入力容量÷経過時間"},
      Case{"1024MiBを16秒で","平均約67.1089MB/s","入力容量÷経過時間"},
      Case{"500GBを100Mbpsで","約11時間6分40秒","転送時間・理論値（転送ロス除外）"},
      Case{"30TBを100MB/sで転送","約3日11時間20分","転送時間・理論値（転送ロス除外）"},
      Case{"1GiBを128MiB/sで","約8秒","転送時間・理論値（転送ロス除外）"},
      Case{"1GBを1Gbpsでコピー","約8秒","転送時間・理論値（転送ロス除外）"},
      Case{"１ＧＢを１００ＭＢ／ｓで","約10秒","転送時間・理論値（転送ロス除外）"},
      Case{"1MBを3MB/sで","1秒未満","転送時間・理論値（転送ロス除外）"}}) {
    auto r=Suggest(c.key,kDec,{});ASSERT_FALSE(r.items.empty())<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;EXPECT_EQ(r.items[0].description,c.note)<<c.key;
  }
  auto r=Suggest("500GBを2時間で",kDec,{});ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[1].value,"平均約555.556Mbps");
  for(auto* key:{"500GBを2時間", "500GBを0時間で", "0GBを2時間で", "500GBを0Mbpsで", "500GBを100で", "500GBを100mb/sで", "500GBを2時間で完了しました", "500GBを1:60で", "500GBを0.000000000001日で", "500GBを1.5日2時間で", "1GBを1日24時間で", "100000TBを1bpsで", "1TiBを-1MB/sで"})
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  Settings prefs;prefs.technical=false;
  EXPECT_TRUE(Suggest("500GBを2時間で",kDec,prefs).items.empty());
  EXPECT_TRUE(Suggest("500GBを100Mbpsで",kDec,prefs).items.empty());
  prefs.technical=true;
  EXPECT_FALSE(Suggest("11.39TBから12.20TB",kDec,prefs).items.empty());
}

TEST(RekeyWorkTest, TransferDurationExactGrid) {
  const auto duration=[](uint64_t s){
    std::string v;for(auto [n,label]:std::initializer_list<std::pair<uint64_t,const char*>>{
       {86400,"日"},{3600,"時間"},{60,"分"},{1,"秒"}}){if(s>=n){v+=std::to_string(s/n)+label;s%=n;}}
    return v;
  };
  for(unsigned size=1;size<=40;++size)for(unsigned rate=1;rate<=80;rate+=3){
    const auto bytes=uint64_t(size)*1'000'000'000;
    const auto speed=uint64_t(rate)*1'000'000;
    const auto key=std::to_string(size)+"GBを"+std::to_string(rate)+"MB/sで";
    const auto r=Suggest(key,kDec,{});ASSERT_EQ(r.items.size(),1)<<key;
    EXPECT_EQ(r.items[0].value,"約"+duration((bytes+speed-1)/speed))<<key;
    const auto bps=uint64_t(rate)*1'000'000/8;
    const auto bitkey=std::to_string(size)+"GBを"+std::to_string(rate)+"Mbpsで";
    const auto bit=Suggest(bitkey,kDec,{});ASSERT_EQ(bit.items.size(),1)<<bitkey;
    EXPECT_EQ(bit.items[0].value,"約"+duration((bytes+bps-1)/bps))<<bitkey;
  }
}

TEST(RekeyWorkTest, WorkloadTimeProgressAndPerItemEstimates) {
  struct Case{const char* key;const char* value;const char* note;};
  for(const auto& c:{
      Case{"90だいを1だい5ふんで","約7時間30分","90台・1台あたり5分・連続作業の目安"},
      Case{"120台中93台を2時間で","120台中93台（77.5%）","残り27台・残り時間約34分51秒"},
      Case{"93だいを2じかんでかんりょう","平均約46.5台/時間","入力済み実績から算出"},
      Case{"５０件中５０件を９０分で","50件中50件（100%）","残り0件・完了"},
      Case{"3人を1人30分で","約1時間30分","3人・1人あたり30分・連続作業の目安"},
      Case{"30社中10社を1:00:00で","30社中10社（33.3%）","残り20社・残り時間約2時間"},
      Case{"200個を1秒で","平均約720000個/時間","入力済み実績から算出"}}){
    auto r=Suggest(c.key,kDec,{});ASSERT_FALSE(r.items.empty())<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;EXPECT_EQ(r.items[0].description,c.note)<<c.key;
  }
  auto r=Suggest("120台中93台を2時間で",kDec,{});ASSERT_EQ(r.items.size(),3);
  EXPECT_EQ(r.items[1].value,"残り27台・約34分51秒");
  EXPECT_EQ(r.items[1].description,"同じペースが続くと仮定した目安");
  EXPECT_EQ(r.items[2].value,"平均約46.5台/時間");
  r=Suggest("200個を1秒で",kDec,{});ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[1].value,"1個あたり1秒未満");
  for(auto* key:{"90台を1件5分で","90台を0台5分で","90台を2台5分で","90台中0台を2時間で",
    "90台中91台を2時間で","90台中10件を2時間で","90台中10台を0時間で","090台を1台5分で",
    "90台を1台5分で作業します","90台を1台5分","999999台を1台9999日で","90台を1台で"})
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  Settings prefs;prefs.counts=false;EXPECT_TRUE(Suggest("90台を1台5分で",kDec,prefs).items.empty());
  prefs.counts=true;prefs.times=false;EXPECT_TRUE(Suggest("120台中93台を2時間で",kDec,prefs).items.empty());
  EXPECT_FALSE(Suggest("120台中93台",kDec,prefs).items.empty());
}

TEST(RekeyWorkTest, WorkloadEstimateIntegerGrid) {
  const auto duration=[](uint64_t s){std::string v;for(auto [n,label]:std::initializer_list<std::pair<uint64_t,const char*>>{
      {86400,"日"},{3600,"時間"},{60,"分"},{1,"秒"}}){if(s>=n){v+=std::to_string(s/n)+label;s%=n;}}return v;};
  for(unsigned total=1;total<=80;++total){
    for(unsigned done=1;done<=total;++done){
      const unsigned seconds=120+done*7;
      const auto key=std::to_string(total)+"台中"+std::to_string(done)+"台を"+std::to_string(seconds)+"秒で";
      auto r=Suggest(key,kDec,{});ASSERT_EQ(r.items.size(),3)<<key;
      const uint64_t left=total-done,numerator=left*seconds,remaining=(numerator+done-1)/done;
      EXPECT_EQ(r.items[1].value,"残り"+std::to_string(left)+"台"+(left?"・約"+duration(remaining):""));
    }
    for(unsigned time:{1u,5u,60u,133u,3600u}){
      auto r=Suggest(std::to_string(total)+"台を1台"+std::to_string(time)+"秒で",kDec,{});
      ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"約"+duration(uint64_t(total)*time));
    }
  }
}

TEST(RekeyWorkTest, RejectInvalidPartialAndUnrelatedExpressions) {
  for (const auto* key : {"", "1がつ", "13がつ1", "4月31", "2/30", "1がつ12から9",
                          "2027/2/29", "1/12/3", "1/12=", "1/12日報", "1.2.3",
                          "192.168.1.0", "10.1.2.3/33", "v1.0", "PC-1430",
                          "https://example.com/1/12", "12:60～13:00", "24時から3時間",
                          "9時から10時休憩2", "0台中0台", "10台中11台", "2台中1件",
                          "120だいちゅう93だいです", "1000000000件中1件", "2/3="}) {
    EXPECT_TRUE(Suggest(key, kDec, {}).items.empty()) << key;
  }
  EXPECT_TRUE(Suggest(std::string(145, '1'), kDec, {}).items.empty());
  Settings none;
  none.dates = none.times = none.counts = none.technical = false;
  for (auto* key : {"1/12", "120台中93台", "90ぷん", "1536MiB"})
    EXPECT_TRUE(Suggest(key, kDec, none).items.empty()) << key;
}

Segment* AddWorkSegment(Segments& segments, const std::string& key) {
  auto* segment = segments.push_back_segment();
  segment->set_key(key);
  auto* c = segment->add_candidate();
  c->key = c->content_key = c->value = c->content_value = key;
  return segment;
}

TEST(RekeyWorkRewriterTest, PhysicalRomajiBeforeTypingNichi) {
  config::Config cfg;
  cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_auto_switch_composition_mode(false);
  cfg.set_rekey_correction_level(0);
  commands::Request style;
  const auto table = std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style, cfg));
  composer::Composer composer(table, style, cfg);
  for (char ch : std::string_view("1gatsu12")) {
    commands::KeyEvent event;
    event.set_key_code(ch);
    ASSERT_TRUE(composer.InsertCharacterKeyEvent(event));
  }
  const auto req = ConversionRequestBuilder().SetComposer(composer)
      .SetConfig(cfg).SetRequest(style).SetRequestType(ConversionRequest::SUGGESTION).Build();
  ASSERT_EQ(req.key(), "1がつ12");
  Segments segments;
  auto* segment = AddWorkSegment(segments, "1がつ12");
  RekeyWorkRewriter rewriter;
  ASSERT_TRUE(rewriter.capability(req) & RewriterInterface::SUGGESTION);
  ASSERT_TRUE(rewriter.Rewrite(req, &segments));
  ASSERT_GE(segment->candidates_size(), 3);
  EXPECT_EQ(segment->candidate(0).value, "1がつ12");
  for (int i : {1, 2}) {
    const auto& c = segment->candidate(i);
    EXPECT_TRUE(c.value.starts_with("1月12日("));
    EXPECT_EQ(c.value, c.content_value);
    EXPECT_TRUE(c.description.find("年") != std::string::npos);
    EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
    EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  }
  EXPECT_NE(segment->candidate(1).description, segment->candidate(2).description);
  EXPECT_FALSE(rewriter.Rewrite(req, &segments));
  composer.SetInputFieldType(commands::Context::PASSWORD);
  EXPECT_EQ(rewriter.capability(ConversionRequestBuilder().SetComposer(composer)
      .SetConfig(cfg).SetKey("1がつ12").SetRequestType(ConversionRequest::SUGGESTION).Build()),
      RewriterInterface::NOT_AVAILABLE);
}

TEST(RekeyWorkRewriterTest, NoNativePredictionAndNoDuplicateOrTopReplacement) {
  RekeyWorkRewriter rewriter;
  Segments segments;
  auto* part = segments.push_back_segment();
  part->set_key("2027ねん1がつ12");
  const auto req = ConversionRequestBuilder().SetRequestType(ConversionRequest::SUGGESTION)
      .SetKey("2027ねん1がつ12").Build();
  ASSERT_TRUE(rewriter.Rewrite(req, &segments));
  ASSERT_GE(part->candidates_size(), 2);
  EXPECT_EQ(part->candidate(0).value, "2027ねん1がつ12");
  EXPECT_EQ(part->candidate(1).value, "2027年1月12日(火)");
  EXPECT_FALSE(rewriter.Rewrite(req, &segments));
  Segments counts;
  auto* c = AddWorkSegment(counts, "120だいちゅう93だい");
  c->mutable_candidate(0)->value = "120台中93台";
  const auto count_req = ConversionRequestBuilder().SetRequestType(ConversionRequest::PREDICTION)
      .SetKey("120だいちゅう93だい").Build();
  ASSERT_TRUE(rewriter.Rewrite(count_req, &counts));
  ASSERT_EQ(c->candidates_size(), 3);
  EXPECT_EQ(c->candidate(0).value, "120台中93台");
  EXPECT_EQ(c->candidate(0).description, "77.5%・残り27台");
  EXPECT_EQ(c->candidate(1).value, "120台中93台（77.5%）");
  EXPECT_FALSE(rewriter.Rewrite(count_req, &counts));
}

TEST(RekeyWorkRewriterTest, ExplicitSpanAndWarningKeepNativeText) {
  RekeyWorkRewriter rewriter;
  Segments s;
  auto* first = AddWorkSegment(s, "2027ねん");
  AddWorkSegment(s, "1がつ");
  AddWorkSegment(s, "12");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetKey("2027ねん1がつ12").Build(), &s));
  ASSERT_GE(first->candidates_size(), 2);
  EXPECT_EQ(s.conversion_segments_size(), 3);
  EXPECT_EQ(first->candidate(0).value, "2027ねん");
  EXPECT_EQ(first->candidate(1).value, "2027年1月12日(火)");
  EXPECT_EQ(first->candidate(1).effective_converted_segment_count(), 3);
  Segments warning;
  auto* wrong = AddWorkSegment(warning, "2027年1月12日(月)");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetKey("2027年1月12日(月)").Build(), &warning));
  ASSERT_EQ(wrong->candidates_size(), 2);
  EXPECT_EQ(wrong->candidate(0).value, "2027年1月12日(月)");
  EXPECT_TRUE(wrong->candidate(0).description.starts_with("曜日不一致"));
  EXPECT_EQ(wrong->candidate(1).value, "2027年1月12日(火)");
}

TEST(RekeyWorkRewriterTest, MultiDayRangeSpansNativeSegmentsWithoutCommit) {
  RekeyWorkRewriter rewriter;
  Segments segments;
  auto* start = AddWorkSegment(segments, "2026年12月31日22時");
  AddWorkSegment(segments, "から");
  AddWorkSegment(segments, "2027年1月1日4時");
  const auto req = ConversionRequestBuilder().SetKey(
      "2026年12月31日22時から2027年1月1日4時").Build();
  ASSERT_TRUE(rewriter.Rewrite(req,&segments));
  ASSERT_EQ(segments.conversion_segments_size(),3);
  ASSERT_GE(start->candidates_size(),2);
  EXPECT_EQ(start->candidate(0).value,"2026年12月31日22時");
  const auto& c=start->candidate(1);
  EXPECT_EQ(c.value,"2026年12月31日(木) 22:00～2027年1月1日(金) 4:00");
  EXPECT_EQ(c.content_value,c.value);
  EXPECT_EQ(c.description,"2026年→2027年・所要6時間");
  EXPECT_EQ(c.effective_converted_segment_count(),3);
  EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(req,&segments));
}

TEST(RekeyWorkRewriterTest, AnchoredScheduleCandidatePreservesNativeInput) {
  RekeyWorkRewriter rewriter;
  config::Config cfg;
  cfg.set_rekey_work_holidays("2027/01/13");
  const std::string reading="2027年1月12日から3営業日後";
  Segments parts;
  auto* first=AddWorkSegment(parts,"2027年1月12日");
  AddWorkSegment(parts,"から3営業日後");
  const auto req=ConversionRequestBuilder().SetConfig(cfg).SetKey(reading).Build();
  ASSERT_TRUE(rewriter.Rewrite(req,&parts));
  EXPECT_EQ(parts.conversion_segments_size(),2);
  EXPECT_EQ(first->candidate(0).value,"2027年1月12日");
  const auto& c=first->candidate(1);
  EXPECT_EQ(c.value,"2027年1月18日(月)");
  EXPECT_EQ(c.content_value,c.value);
  EXPECT_EQ(c.description,"2027年1月12日(火)の3営業日後・土日と指定休日除外");
  EXPECT_EQ(c.effective_converted_segment_count(),2);
  EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(req,&parts));
  Segments schedule;
  auto* literal=AddWorkSegment(schedule,"2027年1月12日から毎週3回");
  ASSERT_TRUE(rewriter.Rewrite(ConversionRequestBuilder().SetConfig(cfg).SetKey(
      literal->key()).SetRequestType(ConversionRequest::SUGGESTION).Build(),&schedule));
  EXPECT_EQ(literal->candidate(0).value,"2027年1月12日から毎週3回");
  EXPECT_EQ(literal->candidate(1).value,"2027年1月12日(火)、2027年1月19日(火)、2027年1月26日(火)");
}

TEST(RekeyWorkRewriterTest, TransferCandidateDoesNotReplaceTheTypedMeasurement) {
  RekeyWorkRewriter rewriter;
  Segments parts;
  auto* first=AddWorkSegment(parts,"500GB");
  AddWorkSegment(parts,"を2時間で");
  const auto req=ConversionRequestBuilder().SetKey("500GBを2時間で").Build();
  ASSERT_TRUE(rewriter.Rewrite(req,&parts));
  ASSERT_EQ(parts.conversion_segments_size(),2);
  ASSERT_GE(first->candidates_size(),3);
  EXPECT_EQ(first->candidate(0).value,"500GB");
  const auto& c=first->candidate(1);
  EXPECT_EQ(c.value,"平均約69.4444MB/s");
  EXPECT_EQ(c.content_value,c.value);
  EXPECT_EQ(c.description,"入力容量÷経過時間");
  EXPECT_EQ(c.effective_converted_segment_count(),2);
  EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(req,&parts));
  EXPECT_EQ(first->candidate(2).value,"平均約555.556Mbps");
}

TEST(RekeyWorkRewriterTest, WorkloadEstimateNeedsExplicitSelection) {
  RekeyWorkRewriter rewriter;
  Segments parts;
  auto* first=AddWorkSegment(parts,"120台中93台");
  AddWorkSegment(parts,"を2時間で");
  const auto req=ConversionRequestBuilder().SetKey("120台中93台を2時間で").Build();
  ASSERT_TRUE(rewriter.Rewrite(req,&parts));
  EXPECT_EQ(parts.conversion_segments_size(),2);
  EXPECT_EQ(first->candidate(0).value,"120台中93台");
  ASSERT_GE(first->candidates_size(),4);
  const auto& c=first->candidate(1);
  EXPECT_EQ(c.value,"120台中93台（77.5%）");
  EXPECT_EQ(c.content_value,c.value);
  EXPECT_EQ(c.description,"残り27台・残り時間約34分51秒");
  EXPECT_EQ(c.effective_converted_segment_count(),2);
  EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(req,&parts));
}

TEST(RekeyWorkTest, ExplicitZoneConversionAndEpochUnits) {
  struct Case {const char* key;const char* value;};
  for(const auto& c:{
      Case{"2026ねん12がつ29にち16じをせかいじからにほんじかん","2026年12月30日(水) 01:00 JST"},
      Case{"2027年1月1日0時をにほんじかんからせかいじ","2026年12月31日(木) 15:00 UTC"},
      Case{"2026年12月29日16時30分01秒をせかいじからにほんじかん","2026年12月30日(水) 01:30:01 JST"},
      Case{"2026/12/29 16:00:01をUTCからJST","2026年12月30日(水) 01:00:01 JST"},
      Case{"2026-12-29T16:00:00Z→JST","2026-12-30T01:00:00+09:00"},
      Case{"2026-12-29t16:00:00.123456789z→JST","2026-12-30T01:00:00.123456789+09:00"},
      Case{"2027-01-01T00:00:00+09:00→UTC","2026-12-31T15:00:00Z"},
      Case{"2027-01-01T00:00:01+05:30→UTC","2026-12-31T18:30:01Z"},
      Case{"2028-02-29T23:59:59-11:00を日本時間","2028-03-01T19:59:59+09:00"},
      Case{"1798560000えぽっくびょう","2026-12-30T01:00:00+09:00"},
      Case{"1798560000123えぽっくみりびょう","2026-12-30T01:00:00.123+09:00"},
      Case{"１７９８５６００００UNIX秒","2026-12-30T01:00:00+09:00"}}){
    const auto r=Suggest(c.key,kDec,{});
    ASSERT_FALSE(r.items.empty())<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;
    EXPECT_LE(r.items.size(),3);
    EXPECT_FALSE(r.items[0].description.empty());
  }
  auto r=Suggest("1798560000えぽっくびょう",{},{}); // no PC clock required
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[1].value,"2026-12-29T16:00:00Z");
  EXPECT_EQ(Suggest("2026ねん12がつ29にち16じをせかいじからにほんじかん",{},{}).items.size(),1);
  for(const auto* key:{"12月29日16時をせかいじからにほんじかん",
      "2026年2月29日16時をせかいじからにほんじかん",
      "2026年12月29日24時をせかいじからにほんじかん",
      "2026年12月29日16時30秒をせかいじからにほんじかん",
      "2026年12月29日16時60分をせかいじからにほんじかん",
      "2026-12-29T16:00:00→JST","2026-12-29T16:00:00-00:00→UTC",
      "2026-12-29T16:00:00+14:01→UTC","2026-12-29T16:00:00.1234567890Z→JST",
      "2026-12-29T16:00:60Z→UTC","2026-12-29T16:00:00Z→JSTです",
      "1798560000","01798560000えぽっくびょう","1798560000.5えぽっくびょう",
      "9999999999999999えぽっくみりびょう","1899-12-31T23:59:59Z→JST"}){
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  }
  for(int i=0;i<3;++i){
    Settings settings; if(i==0)settings.dates=false;if(i==1)settings.times=false;if(i==2)settings.technical=false;
    EXPECT_TRUE(Suggest("2026-12-29T16:00:00Z→JST",kDec,settings).items.empty());
    EXPECT_TRUE(Suggest("1798560000えぽっくびょう",kDec,settings).items.empty());
  }
}

TEST(RekeyWorkTest, ZoneConversionCalendarRolloverGrid) {
  using namespace std::chrono;
  auto two=[](int n){return (n<10?"0":"")+std::to_string(n);};
  auto format=[&](sys_seconds t){
    const auto d=floor<days>(t);const year_month_day date(d);const hh_mm_ss tod(t-d);
    return std::to_string(int(date.year()))+"-"+two(unsigned(date.month()))+"-"+two(unsigned(date.day()))+"T"+
        two(tod.hours().count())+":"+two(tod.minutes().count())+":"+two(tod.seconds().count());
  };
  int tested=0;
  for(int y:{1999,2000,2026,2027,2028})for(unsigned m=1;m<=12;++m)
    for(int h:{0,5,16,23})for(int zone:{-840,-660,-330,0,330,540,840}){
      const auto last=year_month_day_last{year{y},month_day_last{month{m}}};
      const auto local=sys_days(last)+hours(h)+minutes(59)+seconds(58);
      const int abs_zone=zone<0?-zone:zone;
      const auto z=std::string(zone<0?"-":"+")+two(abs_zone/60)+":"+two(abs_zone%60);
      for(int dest:{0,540}){
        const auto query=format(local)+z+(dest?"→JST":"→UTC");
        const auto r=Suggest(query,kDec,{});
        ASSERT_FALSE(r.items.empty())<<query;
        EXPECT_EQ(r.items[0].value,format(local+minutes(dest-zone))+(dest?"+09:00":"Z"))<<query;
        ++tested;
      }
    }
  EXPECT_EQ(tested,3360);
}

TEST(RekeyWorkRewriterTest, ExplicitZoneCandidateAndRealRomanInput) {
  RekeyWorkRewriter rewriter;
  Segments parts;
  auto* first=AddWorkSegment(parts,"2026-12-29T16:00:00Z");
  AddWorkSegment(parts,"→JST");
  const auto req=ConversionRequestBuilder().SetKey("2026-12-29T16:00:00Z→JST").Build();
  ASSERT_TRUE(rewriter.Rewrite(req,&parts));
  ASSERT_EQ(parts.conversion_segments_size(),2);
  ASSERT_GE(first->candidates_size(),2);
  EXPECT_EQ(first->candidate(0).value,"2026-12-29T16:00:00Z");
  const auto& c=first->candidate(1);
  EXPECT_EQ(c.value,"2026-12-30T01:00:00+09:00");
  EXPECT_EQ(c.content_value,c.value);
  EXPECT_EQ(c.effective_converted_segment_count(),2);
  EXPECT_TRUE(c.ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_TRUE(c.attributes & converter::Attribute::NO_LEARNING);
  EXPECT_FALSE(rewriter.Rewrite(req,&parts));
  config::Config cfg;cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_auto_switch_composition_mode(false);cfg.set_rekey_correction_level(0);
  commands::Request style;const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style,cfg));
  composer::Composer composer(table,style,cfg);
  for(char ch:std::string_view("2026nen12gatu29niti16jiwosekaijikaranihonnjikann")){
    commands::KeyEvent event;event.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(event));
  }
  const auto physical=ConversionRequestBuilder().SetComposer(composer).SetConfig(cfg).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).Build();
  ASSERT_EQ(physical.key(),"2026ねん12がつ29にち16じをせかいじからにほんじかん");
  Segments typed;auto* original=AddWorkSegment(typed,std::string(physical.key().data(),physical.key().size()));
  ASSERT_TRUE(rewriter.Rewrite(physical,&typed));
  ASSERT_GE(original->candidates_size(),2);
  EXPECT_EQ(original->candidate(0).value,physical.key());
  EXPECT_EQ(original->candidate(1).value,"2026年12月30日(水) 01:00 JST");
  EXPECT_TRUE(original->candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(original->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
}

TEST(RekeyWorkTest, RelativeWeekdayRangesListsAndClocks) {
  struct Case{const char* key;const char* value;};
  for(const auto& c:{
      Case{"らいしゅうげつからきん","1月4日(月)～1月8日(金)"},
      Case{"今週の金曜から来週月曜","1月1日(金)～1月4日(月)"},
      Case{"こんしゅうげつからきん","2026年12月28日(月)～2027年1月1日(金)"},
      Case{"らいしゅうかようびときんようび","1月5日(火)、1月8日(金)"},
      Case{"今週木曜と来週月曜","2026年12月31日(木)、2027年1月4日(月)"},
      Case{"らいしゅうかようび9じ30から10じ","1月5日(火) 9:30～10:00"},
      Case{"明日14時","12月30日(水) 14:00"},
      Case{"あさって9じはん","12月31日(木) 9:30"},
      Case{"きのう","12月28日(月)"},
      Case{"あした","12月30日(水)"},
      Case{"らいしゅうのげつようび","1月4日(月)"},
      Case{"さらいしゅうか","1月12日(火)"}}){
    const auto r=Suggest(c.key,kDec,{});
    ASSERT_FALSE(r.items.empty())<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;
    EXPECT_LE(r.items.size(),3);
  }
  const auto times=Suggest("らいしゅうかようび9じ30から10じ",kDec,{});
  ASSERT_EQ(times.items.size(),2);EXPECT_EQ(times.items[1].value,"2027年1月5日(火) 9:30～10:00");
  EXPECT_EQ(times.items[0].description,"2027年・来週・所要30分");
  for(auto* key:{"らいしゅうきんからげつ","来週火曜と火曜","今週金曜と木曜",
                  "明日から火曜","来週火曜18時から9時","来週火曜25時","来週の",
                  "らいしゅうかようび9じにかいぎします","来週火曜から",
                  "来週火曜9時から", "来週火曜と"})EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  Settings s;s.times=false;
  EXPECT_TRUE(Suggest("来週火曜9時から10時",kDec,s).items.empty());
  EXPECT_FALSE(Suggest("来週火曜から金曜",kDec,s).items.empty());
  s.dates=false;
  EXPECT_TRUE(Suggest("来週火曜から金曜",kDec,s).items.empty());
}

TEST(RekeyWorkTest, RelativeWeekRangesCalendarGrid) {
  using namespace std::chrono;
  const std::string names[]={"月","火","水","木","金","土","日"};
  auto fmt=[&](sys_days day,bool year){
    const auto date=year_month_day(day);
    return (year?std::to_string(int(date.year()))+"年":"")+std::to_string(unsigned(date.month()))+"月"+
        std::to_string(unsigned(date.day()))+"日("+names[(weekday(day).c_encoding()+6)%7]+")";
  };
  int count=0;
  for(int y:{2026,2027,2028})for(unsigned m=1;m<=12;++m)for(unsigned d:{1u,15u,28u}){
    const year_month_day date=year{y}/m/d;const sys_days today(date);
    const auto monday=today-days((weekday(today).c_encoding()+6)%7)+days(7);
    for(int first=0;first<7;++first)for(int last=first;last<7;++last){
      const auto start=monday+days(first),end=monday+days(last);
      const bool cross=year_month_day(start).year()!=year_month_day(end).year();
      const auto key="来週"+names[first]+"曜から"+names[last]+"曜";
      const auto r=Suggest(key,{date},{});
      ASSERT_EQ(r.items.size(),1)<<key;
      EXPECT_EQ(r.items[0].value,fmt(start,cross)+"～"+fmt(end,cross));
      EXPECT_TRUE(r.items[0].description.ends_with(std::to_string(last-first+1)+"日間"));
      ++count;
    }
  }
  EXPECT_EQ(count,3024);
}

TEST(RekeyWorkTest, ExplicitMonthOrdinalAndRecurringSchedules) {
  const auto first=Suggest("1がつだい2かようび",kDec,{});
  ASSERT_EQ(first.items.size(),2);
  EXPECT_EQ(first.items[0].value,"1月12日(火)");
  EXPECT_EQ(first.items[0].description,"2027年・来年・第2火曜日");
  EXPECT_EQ(first.items[1].value,"1月13日(火)");
  struct Case{const char* key;const char* value;};
  for(const auto& c:{
      Case{"2027ねん1がつだい2かようび9じ30から10じ","2027年1月12日(火) 9:30～10:00"},
      Case{"２０２７年１月最終金曜日","2027年1月29日(金)"},
      Case{"2027年1月第2火曜から毎月3回","2027年1月12日(火)、2027年2月9日(火)、2027年3月9日(火)"},
      Case{"2026年12月最終木曜から毎月3回","2026年12月31日(木)、2027年1月28日(木)、2027年2月25日(木)"},
      Case{"2028年2月第5火曜","2028年2月29日(火)"},
      Case{"2027年1月第2火曜日の午後3時","2027年1月12日(火) 15:00"}}){
    const auto r=Suggest(c.key,kDec,{});
    ASSERT_EQ(r.items.size(),1)<<c.key;
    EXPECT_EQ(r.items[0].value,c.value)<<c.key;
  }
  for(const auto* key:{"2027年2月第5火曜","2028年2月第5火曜から毎月2回",
      "2027年1月第0火曜","2027年1月第6火曜","2027年1月第2火曜から3回",
      "2027年1月第2火曜から毎月1回","2027年1月第2火曜から毎月13回",
      "2027年1月第2火曜17時から9時","2027年1月第2火曜25時",
      "2027年1月第2火曜の","2027年1月第2火曜から毎月",
      "2027年1月第2火曜9時かいぎ","9999年12月第2火曜から毎月2回"})
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  Settings s;s.times=false;
  EXPECT_TRUE(Suggest("2027年1月第2火曜9時",kDec,s).items.empty());
  EXPECT_FALSE(Suggest("2027年1月第2火曜から毎月3回",kDec,s).items.empty());
  s.dates=false;
  EXPECT_TRUE(Suggest("2027年1月第2火曜",kDec,s).items.empty());
}
TEST(RekeyWorkTest, MonthlyOrdinalCalendarGrid) {
  using namespace std::chrono;
  const std::string names[]={"日","月","火","水","木","金","土"};
  const auto fmt=[&](sys_days date){
    const year_month_day d(date);
    return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+
      std::to_string(unsigned(d.day()))+"日("+names[weekday(date).c_encoding()]+")";
  };
  int cases=0;
  for(int y=2025;y<=2029;++y)for(unsigned m=1;m<=12;++m)for(unsigned w=0;w<7;++w){
    const auto ym=year(y)/month(m);
    const auto start=sys_days(ym/1),finish=sys_days(ym/std::chrono::last);
    std::vector<sys_days> matches;
    for(auto d=start;d<=finish;d+=days(1))if(weekday(d).c_encoding()==w)matches.push_back(d);
    for(unsigned n=0;n<=5;++n){
      const auto key=std::to_string(y)+"年"+std::to_string(m)+"月"+
        (n?"第"+std::to_string(n):"最終")+names[w]+"曜日";
      const auto r=Suggest(key,kDec,{});
      if(n>matches.size())EXPECT_TRUE(r.items.empty())<<key;
      else {ASSERT_EQ(r.items.size(),1)<<key;EXPECT_EQ(r.items[0].value,fmt(n?matches[n-1]:matches.back()))<<key;}
      ++cases;
    }
  }
  EXPECT_EQ(cases,2520);
}

TEST(RekeyWorkTest, ExplicitInclusiveIntervalCounts) {
  Settings prefs;prefs.holidays="2027/01/13,2027/01/16,2027/01/13";
  struct Case{const char* key;const char* value;};
  for(const auto& c:{
    Case{"2027年1月12日から1月18日までの営業日数","4営業日"},
    Case{"2027年1月12日から1月18日までの平日数","5日"},
    Case{"2027年1月12日から1月18日までの日数","7日"},
    Case{"2027年1月12日から1月18日までの土日数","2日"},
    Case{"2027ねん1がつ12にちから1がつ12にちまでのえいぎょうびすう","1営業日"},
    Case{"2027年1月13日から1月13日までの営業日","0営業日"},
    Case{"2026年12月31日から1月4日までの暦日数","5日"},
    Case{"きょうから2027年1月12日までのにっすう","15日"},
    Case{"２０２８年２月２８日から３月１日までの暦日数","3日"}}){
    const auto r=Suggest(c.key,kDec,prefs);
    ASSERT_EQ(r.items.size(),1)<<c.key;EXPECT_EQ(r.items[0].value,c.value)<<c.key;
    EXPECT_TRUE(r.items[0].description.find("両端含む")!=std::string::npos);
  }
  const auto business=Suggest("2027年1月12日から1月18日までの営業日数",kDec,prefs);
  EXPECT_TRUE(business.items[0].description.ends_with("土日・指定休日1日除外"));
  for(const auto* key:{"2027年1月18日から1月12日までの営業日数","2027年2月29日から3月2日までの日数",
       "2027年1月12日から2026年1月18日までの日数","1月12日から2027年1月18日までの日数",
       "2027年1月12日から1月18日までの営業日数は","2027年1月12日から1月18日までの",
       "2027年1月12日から1月18日までの営業日数を数える","2027年1月12日から2038年1月18日までの日数"})
    EXPECT_TRUE(Suggest(key,kDec,prefs).items.empty())<<key;
  prefs.holidays="2027/02/29";
  EXPECT_TRUE(Suggest("2027年1月12日から1月18日までの営業日数",kDec,prefs).items.empty());
  EXPECT_FALSE(Suggest("2027年1月12日から1月18日までの平日数",kDec,prefs).items.empty());
  prefs.counts=false;
  EXPECT_TRUE(Suggest("2027年1月12日から1月18日までの日数",kDec,prefs).items.empty());
  prefs.counts=true;prefs.dates=false;
  EXPECT_TRUE(Suggest("2027年1月12日から1月18日までの日数",kDec,prefs).items.empty());
}
TEST(RekeyWorkTest, InclusiveBusinessCalendarGrid) {
  using namespace std::chrono;
  Settings prefs;prefs.holidays="2027/01/01,2027/01/04,2027/01/09,2028/02/29";
  const std::set<sys_days> holidays={sys_days(year(2027)/1/1),sys_days(year(2027)/1/4),sys_days(year(2027)/1/9),sys_days(year(2028)/2/29)};
  const auto fmt=[](sys_days x){const year_month_day d(x);return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+std::to_string(unsigned(d.day()))+"日";};
  int cases=0;
  for(int y=2026;y<=2028;++y)for(unsigned m=1;m<=12;++m)for(unsigned d:{1u,14u,28u}){
    const auto start=sys_days(year(y)/m/d);
    for(int span:{0,1,2,6,7,13,27,62,180,365}){
      const auto end=start+days(span);int business=0,weekdays=0,weekends=0;
      for(auto x=start;x<=end;x+=days(1)){if(weekday(x).iso_encoding()<=5){++weekdays;if(!holidays.contains(x))++business;}else ++weekends;}
      const auto prefix=fmt(start)+"から"+fmt(end)+"までの";
      for(const auto& pair:{std::pair<std::string,std::string>{"営業日数",std::to_string(business)+"営業日"},
          {"平日数",std::to_string(weekdays)+"日"},{"暦日数",std::to_string(span+1)+"日"},{"土日数",std::to_string(weekends)+"日"}}){
        const auto r=Suggest(prefix+pair.first,kDec,prefs);ASSERT_EQ(r.items.size(),1)<<prefix+pair.first;
        EXPECT_EQ(r.items[0].value,pair.second);++cases;
      }
    }
  }
  EXPECT_EQ(cases,4320);
}

TEST(RekeyWorkRewriterTest, InclusiveIntervalPhysicalRomajiExplicitSelection) {
  config::Config cfg;cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_auto_switch_composition_mode(false);cfg.set_rekey_correction_level(0);
  commands::Request style;const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style,cfg));
  composer::Composer composer(table,style,cfg);
  for(char ch:std::string_view("2027nen1gatsu12nichikara1gatsu18nichimadenoheijitsusuu")){
    commands::KeyEvent event;event.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(event));
  }
  const auto request=ConversionRequestBuilder().SetComposer(composer).SetConfig(cfg).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).Build();
  ASSERT_EQ(request.key(),"2027ねん1がつ12にちから1がつ18にちまでのへいじつすう");
  Segments typed;auto* original=AddWorkSegment(typed,std::string(request.key().data(),request.key().size()));
  RekeyWorkRewriter rewriter;
  ASSERT_TRUE(rewriter.Rewrite(request,&typed));
  ASSERT_GE(original->candidates_size(),2);
  EXPECT_EQ(original->candidate(0).value,request.key());
  EXPECT_EQ(original->candidate(1).value,"5日");
  EXPECT_TRUE(original->candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(original->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(rewriter.Rewrite(request,&typed));
}

TEST(RekeyWorkRewriterTest, MonthlyOrdinalPhysicalRomajiExplicitSelection) {
  config::Config cfg;cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_auto_switch_composition_mode(false);cfg.set_rekey_correction_level(0);
  commands::Request style;const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style,cfg));
  composer::Composer composer(table,style,cfg);
  for(char ch:std::string_view("2027nen1gatsudai2kayoubi")){
    commands::KeyEvent event;event.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(event));
  }
  const auto request=ConversionRequestBuilder().SetComposer(composer).SetConfig(cfg).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).Build();
  ASSERT_EQ(request.key(),"2027ねん1がつだい2かようび");
  Segments typed;auto* original=AddWorkSegment(typed,std::string(request.key().data(),request.key().size()));
  RekeyWorkRewriter rewriter;
  ASSERT_TRUE(rewriter.Rewrite(request,&typed));
  ASSERT_GE(original->candidates_size(),2);
  EXPECT_EQ(original->candidate(0).value,request.key());
  EXPECT_EQ(original->candidate(1).value,"2027年1月12日(火)");
  EXPECT_TRUE(original->candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(original->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(rewriter.Rewrite(request,&typed));
}

TEST(RekeyWorkRewriterTest, RelativeSchedulePhysicalRomajiAndExplicitSelection) {
  config::Config cfg;cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_auto_switch_composition_mode(false);cfg.set_rekey_correction_level(0);
  commands::Request style;const auto table=std::make_shared<composer::Table>();
  ASSERT_TRUE(table->InitializeWithRequestAndConfig(style,cfg));
  composer::Composer composer(table,style,cfg);
  for(char ch:std::string_view("raishuukayoubi9ji30kara10ji")){
    commands::KeyEvent event;event.set_key_code(ch);ASSERT_TRUE(composer.InsertCharacterKeyEvent(event));
  }
  const auto request=ConversionRequestBuilder().SetComposer(composer).SetConfig(cfg).SetRequest(style)
      .SetRequestType(ConversionRequest::SUGGESTION).Build();
  ASSERT_EQ(request.key(),"らいしゅうかようび9じ30から10じ");
  const auto expected=Suggest("らいしゅうかようび9じ30から10じ",rekey_work::LocalClock(),{});
  ASSERT_EQ(expected.items.size(),2);
  Segments typed;auto* original=AddWorkSegment(typed,std::string(request.key().data(),request.key().size()));
  RekeyWorkRewriter rewriter;
  ASSERT_TRUE(rewriter.Rewrite(request,&typed));
  ASSERT_GE(original->candidates_size(),3);
  EXPECT_EQ(original->candidate(0).value,request.key());
  EXPECT_EQ(original->candidate(1).value,expected.items[0].value);
  EXPECT_TRUE(original->candidate(1).attributes & converter::Attribute::NO_LEARNING);
  EXPECT_TRUE(original->candidate(1).ranking_constraints & converter::RankingConstraint::NO_TOP);
  EXPECT_FALSE(rewriter.Rewrite(request,&typed));
}

TEST(RekeyWorkRewriterTest, PrivacyAndIndividualSwitches) {
  config::Config cfg;
  commands::Context context;
  commands::Request app;
  RekeyWorkRewriter rewriter;
  const auto run = [&](const std::string& key) {
    Segments segments;
    AddWorkSegment(segments, key);
    const auto request = ConversionRequestBuilder().SetRequest(app).SetContext(context)
        .SetConfig(cfg).SetKey(key).SetRequestType(ConversionRequest::SUGGESTION).Build();
    return rewriter.Rewrite(request, &segments);
  };
  EXPECT_TRUE(run("1がつ12"));
  EXPECT_TRUE(run("2026年度第3四半期"));
  EXPECT_TRUE(run("120台中93台で90%まで"));
  EXPECT_TRUE(run("れいわ9ねん1がつ12"));
  EXPECT_TRUE(run("2027年1月12日を和暦"));
  EXPECT_TRUE(run("2026-12-29T16:00:00Z→JST"));
  EXPECT_TRUE(run("2026年12月31日22時から2027年1月1日4時"));
  cfg.set_rekey_suggest_dates(false);
  EXPECT_FALSE(run("1がつ12"));
  EXPECT_FALSE(run("2026年度第3四半期"));
  EXPECT_FALSE(run("れいわ9ねん1がつ12"));
  EXPECT_FALSE(run("2027年1月12日を和暦"));
  EXPECT_FALSE(run("2026-12-29T16:00:00Z→JST"));
  EXPECT_FALSE(run("2027年1月12日から毎週3回"));
  EXPECT_FALSE(run("2027年1月12日から3営業日後"));
  EXPECT_TRUE(run("14じはん"));
  cfg.set_rekey_suggest_times(false);
  EXPECT_FALSE(run("14じはん"));
  EXPECT_FALSE(run("90台を1台5分で"));
  EXPECT_FALSE(run("2026年12月31日22時から2027年1月1日4時"));
  cfg.set_rekey_suggest_counts(false);
  EXPECT_FALSE(run("2件中1件"));
  EXPECT_FALSE(run("120台中93台で90%まで"));
  EXPECT_FALSE(run("120台中93台を2時間で"));
  cfg.set_rekey_suggest_technical(false);
  EXPECT_FALSE(run("1GiB"));
  EXPECT_FALSE(run("500GBを2時間で"));
  EXPECT_FALSE(run("500GBを100Mbpsで"));
  cfg.Clear();
  cfg.set_use_date_conversion(false);
  EXPECT_FALSE(run("1/12"));
  cfg.set_use_calculator(false);
  EXPECT_FALSE(run("2件中1件"));
  EXPECT_FALSE(run("120台中93台で90%まで"));
  cfg.Clear();
  cfg.set_incognito_mode(true);
  EXPECT_FALSE(run("1/12"));
  cfg.Clear();
  cfg.set_presentation_mode(true);
  EXPECT_FALSE(run("1/12"));
  cfg.Clear();
  cfg.set_use_dictionary_suggest(false);
  EXPECT_FALSE(run("1/12"));
  cfg.Clear();
  context.set_is_private_input(true);
  EXPECT_FALSE(run("1/12"));
  context.Clear();
  context.set_input_field_type(commands::Context::PASSWORD);
  EXPECT_FALSE(run("1/12"));
  context.Clear();
  app.set_rekey_app_style(4);
  EXPECT_FALSE(run("1/12"));
}

TEST(RekeyWorkTest, FiscalAndCalendarReportingPeriods) {
  auto check = [](std::string_view input, std::string_view expected, Settings prefs = {}) {
    const auto r = Suggest(input, kDec, prefs);
    ASSERT_FALSE(r.items.empty()) << input;
    EXPECT_EQ(r.items[0].value, expected) << input;
  };
  check("2026ねんどだい3しはんき", "2026年10月1日(木)～2026年12月31日(木)");
  check("２０２６年度第4四半期", "2027年1月1日(金)～2027年3月31日(水)");
  check("今年度上期", "2026年4月1日(水)～2026年9月30日(水)");
  check("らいねんどしもき", "2027年10月1日(金)～2028年3月31日(金)");
  check("2027年第1四半期末日", "2027年3月31日(水)");
  check("2026年度期間", "2026年4月1日(水)～2027年3月31日(水)");
  check("2026年度第2四半期開始日", "2026年7月1日(水)");
  check("2028年第1四半期", "2028年1月1日(土)～2028年3月31日(金)");
  check("前年度下期", "2025年10月1日(水)～2026年3月31日(火)");
  Settings prefs;
  prefs.fiscal_month = 10;
  check("2026年度第2四半期", "2027年1月1日(金)～2027年3月31日(水)", prefs);
  check("2027年第1四半期", "2027年1月1日(金)～2027年3月31日(水)", prefs);
  const auto r = Suggest("2026年度第4四半期", kDec, {});
  ASSERT_EQ(r.items.size(), 2);
  EXPECT_EQ(r.items[1].value, "2027-01-01～2027-03-31");
  EXPECT_EQ(r.items[0].description, "2026年度第4四半期・4月始まり");
  const auto early = Suggest("今年度期間", {std::chrono::year(2027)/1/1}, {});
  ASSERT_EQ(early.items.size(), 2);
  EXPECT_EQ(early.items[0].value, "2026年4月1日(水)～2027年3月31日(水)");
  for (const auto* bad : {"第3四半期","2026年度第0四半期","2026年度第5四半期",
      "2026年度第3","2026年度第3四半期X","2026年度期間期間",
      "9999年度第4四半期","2026年度第3四半期=","2026年度第3四半期に"}) {
    EXPECT_TRUE(Suggest(bad, kDec, {}).items.empty()) << bad;
  }
  prefs.fiscal_month = 0;
  EXPECT_TRUE(Suggest("今年度下期", kDec, prefs).items.empty());
  check("2027年第1四半期", "2027年1月1日(金)～2027年3月31日(水)", prefs);
  prefs.dates=false;
  EXPECT_TRUE(Suggest("2027年第1四半期",kDec,prefs).items.empty());
}

TEST(RekeyWorkTest, ReportingPeriodCalendarGrid) {
  using namespace std::chrono;
  auto iso=[](sys_days d){
    const year_month_day date(d);
    const auto two=[](unsigned n){return (n<10?"0":"")+std::to_string(n);};
    return std::to_string(int(date.year()))+"-"+two(unsigned(date.month()))+"-"+two(unsigned(date.day()));
  };
  for(int y=2020;y<=2035;++y)for(unsigned m=1;m<=12;++m)
    for(unsigned q=1;q<=4;++q){
      Settings p;p.fiscal_month=m;
      const unsigned start=m-1+(q-1)*3;
      const unsigned finish=start+2;
      const auto first=sys_days(year(y+int(start/12))/(start%12+1)/1);
      const auto end=sys_days(year(y+int(finish/12))/(finish%12+1)/last);
      const auto s=std::to_string(y)+"年度第"+std::to_string(q)+"四半期";
      const auto result=Suggest(s,kDec,p);
      ASSERT_EQ(result.items.size(),2)<<s;
      EXPECT_EQ(result.items[1].value,iso(first)+"～"+iso(end));
      EXPECT_EQ(Suggest(s+"開始日",kDec,p).items.size(),1);
      EXPECT_EQ(Suggest(s+"末日",kDec,p).items.size(),1);
    }
}


TEST(RekeyWorkTest, ModernEraDatesRespectExactTransitionDay) {
  auto check=[](std::string_view input,std::string_view value){
    const auto r=Suggest(input,kDec,{});
    ASSERT_FALSE(r.items.empty())<<input;
    EXPECT_EQ(r.items[0].value,value)<<input;
  };
  check("れいわ9ねん1がつ12", "2027年1月12日(火)");
  check("令和元年5月1日", "2019年5月1日(水)");
  check("平成31年4月30日", "2019年4月30日(火)");
  check("平成元年1月8日", "1989年1月8日(日)");
  check("昭和64年1月7日", "1989年1月7日(土)");
  check("昭和元年12月25日", "1926年12月25日(土)");
  check("大正15年12月24日", "1926年12月24日(金)");
  check("大正元年7月30日", "1912年7月30日(火)");
  check("明治45年7月29日", "1912年7月29日(月)");
  check("明治6年1月1日", "1873年1月1日(水)");
  check("れいわ８ねん２がつ２８にち", "2026年2月28日(土)");
  check("へいせい24ねん2がつ29", "2012年2月29日(水)");
  check("2027年1月12日を和暦", "令和9年1月12日(火)");
  check("2019/4/30をわれきに", "平成31年4月30日(火)");
  check("2019/5/1をわれき", "令和元年5月1日(水)");
  const auto r=Suggest("れいわ9ねん1がつ12をせいれきに",kDec,{});
  ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[1].value,"2027-01-12");
  EXPECT_EQ(r.items[0].description,"令和9年1月12日(火)");
  for(const auto* bad:{"令和元年4月30日","平成31年5月1日","昭和64年1月8日",
      "平成元年1月7日","大正15年12月25日","明治45年7月30日","明治5年12月31日",
      "令和0年1月1日","令和8年2月29日","令和9年1月","昭和元年12月25日X",
      "令和9年1月12日=","1872年12月31日を和暦","2019年2月29日を和暦",
      "1月12日を和暦","令和9999年1月1日","昭和100年1月1日"}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings p;p.dates=false;
  EXPECT_TRUE(Suggest("令和9年1月12日",kDec,p).items.empty());
  EXPECT_TRUE(Suggest("2027年1月12日を和暦",kDec,p).items.empty());
}

TEST(RekeyWorkTest, ModernEraRoundTripCalendarGrid) {
  using namespace std::chrono;
  // Every month boundary across the five modern Gregorian eras plus every
  // day in each transition month. Independent transition-day thresholds.
  struct Transition { sys_days begin; const char* label; int y; };
  const Transition eras[]={{sys_days(year(2019)/5/1),"令和",2019},
      {sys_days(year(1989)/1/8),"平成",1989},
      {sys_days(year(1926)/12/25),"昭和",1926},
      {sys_days(year(1912)/7/30),"大正",1912},
      {sys_days(year(1873)/1/1),"明治",1868}};
  auto check=[&](year_month_day date){
    const sys_days day(date);
    const Transition* current=nullptr;
    for(const auto& e:eras)if(day>=e.begin){current=&e;break;}
    ASSERT_NE(current,nullptr);
    const int y=int(date.year()),n=y-current->y+1;
    const auto suffix=std::to_string(unsigned(date.month()))+"月"+std::to_string(unsigned(date.day()))+"日";
    const auto era=std::string(current->label)+(n==1?"元":std::to_string(n))+"年"+suffix;
    const auto ad=std::to_string(y)+"年"+suffix;
    const auto forward=Suggest(era,kDec,{});
    const auto reverse=Suggest(ad+"を和暦",kDec,{});
    ASSERT_GE(forward.items.size(),2)<<era;
    ASSERT_EQ(reverse.items.size(),1)<<ad;
    EXPECT_TRUE(forward.items[0].value.starts_with(ad))<<era;
    EXPECT_TRUE(reverse.items[0].value.starts_with(era))<<ad;
    EXPECT_EQ(forward.items[0].value.substr(ad.size()),reverse.items[0].value.substr(era.size()));
  };
  for(int y=1873;y<=2035;++y)for(unsigned m=1;m<=12;++m){
    check(year(y)/m/1);
    check(year_month_day(sys_days(year(y)/m/last)));
  }
  for(const auto& e:eras){
    const year_month_day date(e.begin);
    for(auto d=sys_days(date.year()/date.month()/1);d<=sys_days(date.year()/date.month()/last);d+=days(1))
      check(year_month_day(d));
  }
}


TEST(RekeyWorkTest, ExplicitProgressTargetsAndCounterChanges) {
  auto r=Suggest("120台中93台で90%まで",kDec,{});
  ASSERT_EQ(r.items.size(),3);
  EXPECT_EQ(r.items[0].value,"あと15台");
  EXPECT_EQ(r.items[0].description,"90%以上・最低108台");
  EXPECT_EQ(r.items[1].value,"108台以上（90%目標）");
  EXPECT_EQ(r.items[2].value,"93台／120台（77.5%）");
  r=Suggest("73けんの95ぱーせんといじょう",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"70件以上");
  r=Suggest("１２０だいちゅう９３だいで７７．５０％まで",kDec,{});
  ASSERT_EQ(r.items.size(),3);EXPECT_EQ(r.items[0].value,"目標達成済み");
  EXPECT_EQ(r.items[0].description,"77.5%以上・最低93台");
  r=Suggest("3人の33.34%以上",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"2人以上");
  r=Suggest("3人中0人で0.01%まで",kDec,{});
  ASSERT_EQ(r.items.size(),3);EXPECT_EQ(r.items[0].value,"あと1人");
  r=Suggest("120台から98台",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"120台→98台");
  EXPECT_EQ(r.items[1].value,"22台減少（18.3%）");
  r=Suggest("100件から100件",kDec,{});
  ASSERT_EQ(r.items.size(),1);EXPECT_EQ(r.items[0].description,"変化なし");
  r=Suggest("1件から999999999件",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[1].value,"999999998件増加（99999999800%）");
  for(const auto* bad:{"0台の90%以上","0台中0台で100%まで","120台中121台で90%まで",
      "120台中93件で90%まで","120台の100.01%以上","120台の90.001%以上",
      "120台の90%","120台中93で90%まで","120台の90%以上です","120台から98件",
      "120台の90.%以上","120台の90%以上=","00120台の90%以上"}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings p;p.counts=false;
  EXPECT_TRUE(Suggest("120台中93台で90%まで",kDec,p).items.empty());
}

TEST(RekeyWorkTest, ExplicitProgressTargetCeilingGrid) {
  for(unsigned total=1;total<=120;++total)
    for(unsigned ratio:{0u,1u,33u,100u,3333u,3334u,5000u,7775u,9500u,9999u,10000u})
      for(unsigned done:{0u,total/2,total}){
        const auto ratio_text=std::to_string(ratio/100)+"."+std::to_string(100+ratio%100).substr(1);
        const auto text=std::to_string(total)+"台中"+std::to_string(done)+"台で"+ratio_text+"%まで";
        const auto r=Suggest(text,kDec,{});
        ASSERT_EQ(r.items.size(),3)<<text;
        unsigned required=0;
        while(required*10000<total*ratio)++required;
        EXPECT_EQ(r.items[0].value,required>done?"あと"+std::to_string(required-done)+"台":"目標達成済み")<<text;
      }
}


TEST(RekeyWorkTest, MultiMonthCandidateDatesAndSharedClock) {
  auto r=Suggest("1月12日、19日、2月2日各15時から16時まで",kDec,{});
  ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[0].value,"1月12日(火)、1月19日(火)、2月2日(火) 各15:00～16:00");
  EXPECT_EQ(r.items[0].description,"2027年・来年・3候補・各1時間");
  EXPECT_EQ(r.items[1].value,"1月12日(月)、1月19日(月)、2月2日(月) 各15:00～16:00");
  r=Suggest("２０２６年１２月２９日・１月５日・１２日かくごご３じはん",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"2026年12月29日(火)、2027年1月5日(火)、2027年1月12日(火) 各15:30");
  EXPECT_EQ(r.items[0].description,"2026年→2027年・3候補");
  r=Suggest("2026/10/15と翌年4月1日",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"2026年10月15日(木)、2027年4月1日(木)");
  r=Suggest("2028年2月29日、3月1日いずれも9:15",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"2028年2月29日(火)、2028年3月1日(水) 各9:15");
  for(const auto* bad:{"2月30日・3月1日","2027年2月29日・3月1日","1月12日・12日",
      "1月12日・1月11日","2月1日・1月1日","1月12日・","1月12日・・19日",
      "1月12日・2028年1月19日","2026年12月31日・翌年2027年1月1日",
      "1月12日・19日各25時","1月12日・19日各15時から14時",
      "1月12日・19日各15時に作業","1月12日・19日15時",
      "1月12日・13日・14日・15日・16日・17日・18日"}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings p;p.times=false;
  EXPECT_TRUE(Suggest("1月12日・2月2日各15時",kDec,p).items.empty());
  EXPECT_FALSE(Suggest("1月12日・2月2日",kDec,p).items.empty());
  p.dates=false;
  EXPECT_TRUE(Suggest("1月12日・2月2日",kDec,p).items.empty());
  r=Suggest("1がつ12と19と26",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"1月12日(火)、1月19日(火)、1月26日(火)");
}

TEST(RekeyWorkTest, CandidateDatesGregorianMonthBoundaryGrid) {
  using namespace std::chrono;
  const std::string weekdays[]={"日","月","火","水","木","金","土"};
  for(int y=1999;y<=2032;++y)for(unsigned m=1;m<=12;++m){
    const year_month_day a(sys_days(year(y)/m/last));
    const year_month_day b(sys_days(a)+days(1));
    auto fmt=[](year_month_day d){
      return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+
        std::to_string(unsigned(d.day()))+"日";
    };
    auto label=[&](year_month_day d){
      return fmt(d)+"("+weekdays[weekday(sys_days(d)).c_encoding()]+")";
    };
    const auto key=fmt(a)+"・"+std::to_string(unsigned(b.month()))+"月1日各10時";
    const auto r=Suggest(key,kDec,{});
    ASSERT_EQ(r.items.size(),1)<<key;
    EXPECT_EQ(r.items[0].value,label(a)+"、"+label(b)+" 各10:00")<<key;
  }
}


TEST(RekeyWorkTest, StorageUsageThresholdAndGrowthEstimates) {
  auto r=Suggest("40TB中31TB使用",kDec,{});
  ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[0].value,"31TB／40TB（77.5%）");
  EXPECT_EQ(r.items[0].description,"空き9TB・入力値から算出");
  EXPECT_EQ(r.items[1].value,"空き9TB");
  r=Suggest("40TB中31TB使用で90%まで",kDec,{});
  ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[0].value,"90%まであと5TB");
  EXPECT_EQ(r.items[0].description,"しきい値36TB・現在77.5%");
  r=Suggest("４０ＴＢちゅう３１ＴＢしよう、１にち２００ＧＢぞうか、９０％まで",kDec,{});
  ASSERT_EQ(r.items.size(),3);
  EXPECT_EQ(r.items[0].value,"約25日");
  EXPECT_EQ(r.items[0].description,"1日200GB増加が続くと仮定・90%まで");
  EXPECT_EQ(r.items[1].value,"90%まであと5TB");
  EXPECT_EQ(r.items[2].value,"31TB／40TB（77.5%）");
  r=Suggest("40TB中31TB使用で毎日200GB増加",kDec,{});
  ASSERT_EQ(r.items.size(),3);
  EXPECT_EQ(r.items[0].value,"約45日");
  EXPECT_EQ(r.items[1].value,"容量上限まであと9TB");
  r=Suggest("1TiB中512GiB使用、1日64GiB増加、75%まで",kDec,{});
  ASSERT_EQ(r.items.size(),3);
  EXPECT_EQ(r.items[0].value,"約4日");
  EXPECT_EQ(r.items[1].value,"75%まであと256GiB");
  EXPECT_EQ(r.items[2].value,"512GiB／1TiB（50%）");
  r=Suggest("10GB中9GB使用、1日2GB増加",kDec,{});
  ASSERT_EQ(r.items.size(),3);EXPECT_EQ(r.items[0].value,"約12時間");
  r=Suggest("10GB中9GB使用で80%まで",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"80%到達済み");
  r=Suggest("1TB中0B使用",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"0B／1TB（0%）");
  r=Suggest("1TB中1TB使用、毎日1GB増加",kDec,{});
  ASSERT_EQ(r.items.size(),2);EXPECT_EQ(r.items[0].value,"容量上限到達済み");
  for(const auto* bad:{"0B中0B使用","1GB中2GB使用","1GB中-1GB使用","1GB中1使用",
      "1Gbps中0B使用","1GB中1Mb使用","1GB中0B使用で","1GB中0B使用で毎日0B増加",
      "1GB中0B使用で毎日10MB増加、","1GB中0B使用で毎日10MB増加、110%まで",
      "1GB中0B使用で90.001%まで","1GB中0B使用で90%","1GB中0B使用で90%までです",
      "1GB中0B使用、1日10MB減少","1GB中0B使用="}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings p;p.technical=false;
  EXPECT_TRUE(Suggest("40TB中31TB使用",kDec,p).items.empty());
}

TEST(RekeyWorkTest, StorageHeadroomArithmeticGrid) {
  for(unsigned total=1;total<=20;++total)
    for(unsigned used=0;used<=total;++used)
      for(unsigned threshold:{25u,50u,75u,100u}){
        const auto key=std::to_string(total*4)+"GB中"+std::to_string(used*4)+
          "GB使用で"+std::to_string(threshold)+"%まで";
        const auto r=Suggest(key,kDec,{});
        ASSERT_EQ(r.items.size(),2)<<key;
        const int target=total*threshold/25;
        const int remaining=target-int(used*4);
        const auto want=std::to_string(threshold)+"%"+(remaining>0?"まであと"+std::to_string(remaining)+"GB":"到達済み");
        EXPECT_EQ(r.items[0].value,want)<<key;
      }
}


TEST(RekeyWorkTest, ExplicitIPv4RangeMembershipAndOverlap) {
  auto r=Suggest("192.168.1.10から192.168.1.30をCIDR",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"192.168.1.10/31, 192.168.1.12/30, 192.168.1.16/29, 192.168.1.24/30, 192.168.1.28/31, 192.168.1.30/32");
  EXPECT_EQ(r.items[0].description,"6 CIDR・21アドレス・両端含む");
  r=Suggest("０．０．０．０〜２５５．２５５．２５５．２５５をＣＩＤＲ",kDec,{});
  ASSERT_EQ(r.items.size(),1);
  EXPECT_EQ(r.items[0].value,"0.0.0.0/0");
  EXPECT_EQ(r.items[0].description,"1 CIDR・4294967296アドレス・両端含む");
  r=Suggest("255.255.255.255から255.255.255.255をcidr",kDec,{});
  ASSERT_EQ(r.items.size(),1);EXPECT_EQ(r.items[0].value,"255.255.255.255/32");
  struct C {const char* key;const char* value;};
  for(const auto& c:{
    C{"192.168.1.25が192.168.1.17/24に含まれるか","範囲内：192.168.1.0/24"},
    C{"192.168.2.1が192.168.1.0/24の範囲内か","範囲外：192.168.1.0/24"},
    C{"192.168.1.0が192.168.1.0/24にふくまれるか","範囲内（ネットワークアドレス）：192.168.1.0/24"},
    C{"192.168.1.255が192.168.1.0/24に含まれるか","範囲内（ブロードキャスト）：192.168.1.0/24"},
    C{"192.168.1.255が192.168.1.254/31に含まれるか","範囲内：192.168.1.254/31"},
    C{"255.255.255.255が255.255.255.255/32に含まれるか","範囲内：255.255.255.255/32"},
    C{"192.168.1.0/24と192.168.1.129/25の重複","重複あり：192.168.1.128/25"},
    C{"192.168.1.0/25と192.168.1.128/25のちょうふく","重複なし"},
    C{"192.168.1.129/25と192.168.1.0/24の重複","重複あり：192.168.1.128/25"},
    C{"0.0.0.0/0と255.255.255.255/32の重複","重複あり：255.255.255.255/32"},
    C{"10.0.0.0/24と10.0.0.0/24の重複","重複あり：10.0.0.0/24"}}){
      const auto result=Suggest(c.key,kDec,{});
      ASSERT_EQ(result.items.size(),1)<<c.key;
      EXPECT_EQ(result.items[0].value,c.value)<<c.key;
  }
  for(const auto* bad:{"192.168.1.30から192.168.1.10をCIDR","192.168.1.010から192.168.1.30をCIDR",
    "192.168.1.256から192.168.2.1をCIDR","192.168.1.10から30をCIDR","192.168.1.10から192.168.1.30",
    "192.168.1.10から192.168.1.30をCIDR=","192.168.1.10が192.168.1.0/33に含まれるか",
    "192.168.1.10が192.168.1.0/024に含まれるか","192.168.1.1:80が192.168.1.0/24に含まれるか",
    "192.168.1.0/24と192.168.2.0/24の重複です","192.168.1.0/24と192.168.2.0の重複"}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings p;p.technical=false;
  EXPECT_TRUE(Suggest("192.168.1.10から192.168.1.30をCIDR",kDec,p).items.empty());
}

TEST(RekeyWorkTest, IPv4MinimalBlockCoverGrid) {
  using namespace mozc::rekey_tools;
  const uint64_t bases[]={0,0x0A000000,0xC0A8FF00,0xFFFFFF00};
  for(uint64_t base:bases)for(uint64_t start=0;start<256;start+=3)
    for(uint64_t count:{1ull,2ull,3ull,7ull,16ull,31ull,127ull,256ull}){
      const uint64_t lo=base+start,hi=std::min<uint64_t>(0xFFFFFFFFull,lo+count-1);
      const std::string key=IPv4Text(static_cast<uint32_t>(lo))+"から"+
        IPv4Text(static_cast<uint32_t>(hi))+"をCIDR";
      const auto result=Suggest(key,kDec,{});
      ASSERT_EQ(result.items.size(),1)<<key;
      std::string_view list=result.items[0].value;
      uint64_t cursor=lo,previous_start=0,previous_length=0;
      while(!list.empty()){
        const auto separator=list.find(", ");
        const auto block=list.substr(0,separator);
        const auto slash=block.find('/');
        ASSERT_NE(slash,block.npos);
        const auto first=ParseIPv4(block.substr(0,slash));
        const auto p=UnsignedDecimal(block.substr(slash+1),32);
        ASSERT_TRUE(first&&p);
        const uint64_t length=uint64_t{1}<<(32-*p);
        EXPECT_EQ(uint64_t(*first),cursor)<<key;
        EXPECT_EQ(uint64_t(*first)%length,0u)<<key;
        EXPECT_LE(cursor+length-1,hi)<<key;
        // Two aligned adjacent siblings would be mergeable, hence not minimal.
        if(previous_length==length)EXPECT_NE(previous_start%(2*length),0u)<<key;
        previous_start=cursor;previous_length=length;cursor+=length;
        if(separator==list.npos)break;
        list.remove_prefix(separator+2);
      }
      EXPECT_EQ(cursor,hi+1)<<key;
    }
}

TEST(RekeyWorkTest, ExplicitDailyAndBusinessCadenceWithSharedClock) {
  struct Row {const char* key;const char* want;};
  Settings p;p.holidays="2027-01-15,2027-01-21";
  for(const auto& x:{
    Row{"2027年1月12日から3営業日ごと4回各15時",
        "2027年1月12日(火)、2027年1月18日(月)、2027年1月22日(金)、2027年1月27日(水) 各15:00"},
    Row{"2027年1月14日から毎営業日4回",
        "2027年1月14日(木)、2027年1月18日(月)、2027年1月19日(火)、2027年1月20日(水)"},
    Row{"2028年2月28日から毎日3回",
        "2028年2月28日(月)、2028年2月29日(火)、2028年3月1日(水)"},
    Row{"2026年12月30日から2日ごと3回各午前9時半",
        "2026年12月30日(水)、2027年1月1日(金)、2027年1月3日(日) 各9:30"},
    Row{"2027年1月12日から隔週3回、各15:30",
        "2027年1月12日(火)、2027年1月26日(火)、2027年2月9日(火) 各15:30"},
    Row{"２０２７ねん１がつ１２にちから２にちごと３かいかく１５じ",
        "2027年1月12日(火)、2027年1月14日(木)、2027年1月16日(土) 各15:00"}}) {
    const auto r=Suggest(x.key,kDec,p);
    ASSERT_EQ(r.items.size(),1)<<x.key;
    EXPECT_EQ(r.items.front().value,x.want)<<x.key;
  }
  const auto r=Suggest("1月12日から3営業日ごと4回各15時",kDec,p);
  ASSERT_EQ(r.items.size(),2);
  EXPECT_EQ(r.items[0].description,"2027年・来年・3営業日ごと4回・土日と指定休日除外");
  EXPECT_EQ(r.items[1].description,"2026年・今年・3営業日ごと4回・土日と指定休日除外");
  for(const auto* bad:{"2027年1月15日から毎営業日3回",
    "2027年1月16日から毎営業日3回","2027年1月12日から毎日1回",
    "2027年1月12日から毎日9回","2027年1月12日から0日ごと3回",
    "2027年1月12日から367日ごと3回","2027年1月12日から毎日3回各25時",
    "2027年1月12日から毎日3回15時","2027年1月12日から毎日3回各",
    "9999年12月30日から毎日3回","2027年2月29日から毎日3回",
    "2027年1月12日から毎日3回各15時です"}) {
    EXPECT_TRUE(Suggest(bad,kDec,p).items.empty())<<bad;
  }
  Settings off=p;off.times=false;
  EXPECT_TRUE(Suggest("2027年1月12日から毎日3回各15時",kDec,off).items.empty());
  EXPECT_FALSE(Suggest("2027年1月12日から毎日3回",kDec,off).items.empty());
  off=p;off.dates=false;
  EXPECT_TRUE(Suggest("2027年1月12日から毎日3回",kDec,off).items.empty());
  p.holidays="not-a-date";
  EXPECT_TRUE(Suggest("2027年1月12日から毎営業日3回",kDec,p).items.empty());
  EXPECT_FALSE(Suggest("2027年1月12日から毎日3回",kDec,p).items.empty());
}

TEST(RekeyWorkTest, RepeatedCalendarAndBusinessIntervalsGrid) {
  using namespace std::chrono;
  Settings p;p.holidays="2027-01-15,2027-01-21";
  for(unsigned d=1;d<=31;++d)for(unsigned step=1;step<=9;++step)
    for(unsigned count=2;count<=8;++count)for(bool business:{false,true}){
      auto date=sys_days(year(2027)/1/d);
      const auto work=[](sys_days day){
        return weekday(day).iso_encoding()<=5&&day!=sys_days(year(2027)/1/15)&&
          day!=sys_days(year(2027)/1/21);
      };
      const std::string key="2027年1月"+std::to_string(d)+"日から"+std::to_string(step)+
        (business?"営業日ごと":"日ごと")+std::to_string(count)+"回";
      const auto result=Suggest(key,kDec,p);
      if(business&&!work(date)){EXPECT_TRUE(result.items.empty())<<key;continue;}
      ASSERT_EQ(result.items.size(),1)<<key;
      std::string want;
      for(unsigned i=0;i<count;++i){
        if(i){
          want+="、";
          unsigned left=step;
          while(left){date+=days(1);if(!business||work(date))--left;}
        }
        const auto ymd=year_month_day(date);
        const char* jp[]={"日","月","火","水","木","金","土"};
        want+=std::to_string(int(ymd.year()))+"年"+std::to_string(unsigned(ymd.month()))+
          "月"+std::to_string(unsigned(ymd.day()))+"日("+jp[weekday(date).c_encoding()]+")";
      }
      EXPECT_EQ(result.items[0].value,want)<<key;
    }
}

TEST(RekeyWorkTest, ExplicitIntegerAllocationAndCapacityGap) {
  struct Row {const char* key;const char* first;const char* second;};
  for(const auto& x:{
    Row{"83台を3日に均等配分","28台×2日、27台×1日","27台～28台/日"},
    Row{"90だいを3えいぎょうびにきんとうはいぶん","30台×3営業日","30台/営業日"},
    Row{"83台を20台ずつに分割","5回（20台×4回、3台×1回）","5回"},
    Row{"10件を20件ずつ分割","1回（10件×1回）","1回"},
    Row{"８３台を３日で２０台ずつ","最大60台（23台不足）","最低5日"},
    Row{"83台を5日で各20台ずつ","最大100台（17台余裕）",nullptr},
    Row{"90台を3日で30台ずつ","最大90台（過不足なし）",nullptr},
    Row{"2件を5班に均等配分","1件×2班、0件×3班","0件～1件/班"},
    Row{"12個を3拠点に均等分割","4個×3拠点","4個/拠点"},
    Row{"999999999件を999999999日で999999999件ずつ","最大999,999,998,000,000,001件（999,999,997,000,000,002件余裕）",nullptr}
  }){
    const auto r=Suggest(x.key,kDec,{});
    ASSERT_EQ(r.items.size(),x.second?2u:1u)<<x.key;
    EXPECT_EQ(r.items[0].value,x.first)<<x.key;
    if(x.second)EXPECT_EQ(r.items[1].value,x.second)<<x.key;
  }
  for(auto bad:{"0台を3日に均等配分","83台を0日に均等配分",
    "083台を3日に均等配分","83台を03日に均等配分","83台を3日に均等",
    "83台を20件ずつ分割","83台を20台ずつ","83台を3日で0台ずつ",
    "83台を3日で20件ずつ","83台を3日で20台ずつ予定","83台を3日に均等配分="}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings off;off.counts=false;
  EXPECT_TRUE(Suggest("83台を3日に均等配分",kDec,off).items.empty());
  EXPECT_TRUE(Suggest("83台を20台ずつに分割",kDec,off).items.empty());
  EXPECT_TRUE(Suggest("83台を3日で20台ずつ",kDec,off).items.empty());
}
TEST(RekeyWorkTest, IntegerAllocationAndBatchGrid) {
  for(unsigned total=1;total<=100;++total)for(unsigned n=1;n<=12;++n){
    const std::string head=std::to_string(total)+"台を"+std::to_string(n);
    const auto balance=Suggest(head+"日に均等配分",kDec,{});
    const unsigned q=total/n,r=total%n;
    const std::string want=(r?std::to_string(q+1)+"台×"+std::to_string(r)+"日、":"")+
      std::to_string(q)+"台×"+std::to_string(n-r)+"日";
    ASSERT_EQ(balance.items.size(),2u)<<head;
    EXPECT_EQ(balance.items[0].value,want)<<head;
    const auto batches=Suggest(head+"台ずつ分割",kDec,{});
    ASSERT_EQ(batches.items.size(),2u)<<head;
    EXPECT_EQ(batches.items[1].value,std::to_string(q+(r!=0))+"回")<<head;
    for(unsigned per=1;per<=4;++per){
      const auto capacity=Suggest(head+"日で"+std::to_string(per)+"台ずつ",kDec,{});
      const unsigned max=n*per;
      ASSERT_EQ(capacity.items.size(),max<total?2u:1u)<<head;
      const std::string desc=max<total?std::to_string(total-max)+"台不足":
          max>total?std::to_string(max-total)+"台余裕":"過不足なし";
      EXPECT_EQ(capacity.items[0].value,"最大"+std::to_string(max)+"台（"+desc+"）")<<head;
      if(max<total)EXPECT_EQ(capacity.items[1].value,"最低"+std::to_string((total+per-1)/per)+"日")<<head;
    }
  }
}

TEST(RekeyWorkTest, ExplicitMonthlyDeadlineAndBusinessBoundaries) {
  Settings p;p.holidays="2027-01-29,2027-02-01,2027-03-31";
  struct Row {const char* key;const char* value;};
  for(const auto& x:{
    Row{"2027年1月から毎月最終営業日3回各15時",
        "2027年1月28日(木)、2027年2月26日(金)、2027年3月30日(火) 各15:00"},
    Row{"2027年1月から毎月第1営業日3回","2027年1月1日(金)、2027年2月2日(火)、2027年3月1日(月)"},
    Row{"2027年1月から毎月末3回","2027年1月31日(日)、2027年2月28日(日)、2027年3月31日(水)"},
    Row{"2028年1月から毎月末3回","2028年1月31日(月)、2028年2月29日(火)、2028年3月31日(金)"},
    Row{"2026年12月から毎月25日3回各9時半","2026年12月25日(金)、2027年1月25日(月)、2027年2月25日(木) 各9:30"},
    Row{"２０２７ねん１がつからまいつき１５にち２かい","2027年1月15日(金)、2027年2月15日(月)"}}){
    const auto got=Suggest(x.key,kDec,p);
    ASSERT_EQ(got.items.size(),1u)<<x.key;
    EXPECT_EQ(got.items[0].value,x.value)<<x.key;
  }
  const auto result=Suggest("1月から毎月末3回",kDec,{});
  ASSERT_EQ(result.items.size(),2u);
  EXPECT_EQ(result.items[0].description,"2027年・来年・毎月末3回");
  EXPECT_EQ(result.items[1].description,"2026年・今年・毎月末3回");
  for(auto bad:{"2027年1月から毎月31日3回","2027年1月から毎月30日2回",
    "2027年1月から毎月末1回","2027年1月から毎月末13回",
    "2027年13月から毎月末2回","9999年12月から毎月末2回",
    "2027年1月から毎月末3回15時","2027年1月から毎月末3回各25時",
    "2027年1月から毎月末3回各15時です","2027年1月から毎月末"}){
    EXPECT_TRUE(Suggest(bad,kDec,p).items.empty())<<bad;
  }
  Settings off=p;off.times=false;
  EXPECT_TRUE(Suggest("2027年1月から毎月末3回各15時",kDec,off).items.empty());
  EXPECT_FALSE(Suggest("2027年1月から毎月末3回",kDec,off).items.empty());
  off=p;off.dates=false;
  EXPECT_TRUE(Suggest("2027年1月から毎月末3回",kDec,off).items.empty());
  p.holidays="bad";
  EXPECT_TRUE(Suggest("2027年1月から毎月最終営業日3回",kDec,p).items.empty());
  EXPECT_FALSE(Suggest("2027年1月から毎月末3回",kDec,p).items.empty());
}
TEST(RekeyWorkTest, MonthlyDeadlineGregorianGrid) {
  using namespace std::chrono;
  const char* jp[]={"日","月","火","水","木","金","土"};
  for(int y:{2024,2026,2027,2028,2099,2100})for(unsigned m=1;m<=12;++m)
    for(unsigned n:{2u,3u,6u,12u})for(unsigned mode=0;mode<4;++mode){
      const char* names[]={"末","最終営業日","第1営業日","25日"};
      const auto key=std::to_string(y)+"年"+std::to_string(m)+"月から毎月"+names[mode]+std::to_string(n)+"回";
      const auto got=Suggest(key,kDec,{});
      ASSERT_EQ(got.items.size(),1u)<<key;
      std::string want;
      for(unsigned i=0;i<n;++i){
        const auto ym=year(y)/month(m)+months(i);
        sys_days d=mode==2?sys_days(ym/1):mode==3?sys_days(ym/25):sys_days(ym/last);
        if(mode==1||mode==2)while(weekday(d).iso_encoding()>5)d+=days(mode==1?-1:1);
        const year_month_day md(d);
        if(i)want+="、";
        want+=std::to_string(int(md.year()))+"年"+std::to_string(unsigned(md.month()))+
          "月"+std::to_string(unsigned(md.day()))+"日("+jp[weekday(d).c_encoding()]+")";
      }
      EXPECT_EQ(got.items[0].value,want)<<key;
    }
}

TEST(RekeyWorkTest, WeightedProgressAndPercentagePointDifferences) {
  struct Row{const char* key;const char* want;};
  for(const auto& x:{
    Row{"50/60台と30/40台の合計","80台／100台（80%）"},
    Row{"60台中50台と40台中30台の比較","-8.3ポイント"},
    Row{"0/10件と10/10件の差","+100ポイント"},
    Row{"10/10件から0/10件の比較","-100ポイント"},
    Row{"0/20台、3/4台、2/3台の合計","5台／27台（18.5%）"},
    Row{"10台中0台と10台中10台の合計","10台／20台（50%）"},
    Row{"1/3台と2/6台の比較","差なし"},
    Row{"1/999999998件と1/999999999件の差","-0.1ポイント未満"},
    Row{"999999999/999999999件と999999999/999999999件の合計","1999999998件／1999999998件（100%）"},
    Row{"５０／６０だいと３０／４０だいのごうけい","80台／100台（80%）"}}){
    const auto got=Suggest(x.key,kDec,{});
    ASSERT_EQ(got.items.size(),2u)<<x.key;
    EXPECT_EQ(got.items[0].value,x.want)<<x.key;
  }
  for(auto bad:{"1/0台と2/3台の合計","2/1台と2/3台の合計",
    "1/3台と2/3件の合計","01/3台と2/3台の合計","1/03台と2/3台の合計",
    "3台中01台と3台中2台の合計","1/3台と2/3台","1/3台の合計",
    "1/3台と2/3台と1/3台の比較","1/3台と2/3台の比較です","1/3台と2/3台の合計="}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings off;off.counts=false;
  EXPECT_TRUE(Suggest("50/60台と30/40台の合計",kDec,off).items.empty());
}
TEST(RekeyWorkTest, WeightedProgressDifferenceGrid) {
  for(unsigned at=1;at<=12;++at)for(unsigned bt=1;bt<=12;++bt)
    for(unsigned a=0;a<=at;++a)for(unsigned b=0;b<=bt;++b){
      const std::string key=std::to_string(a)+"/"+std::to_string(at)+"台と"+std::to_string(b)+"/"+std::to_string(bt)+"台";
      const auto sum=Suggest(key+"の合計",kDec,{});
      ASSERT_EQ(sum.items.size(),2u)<<key;
      EXPECT_FALSE(sum.items[0].value.empty());
      EXPECT_EQ(sum.items[1].value,"残り"+std::to_string(at+bt-a-b)+"台")<<key;
      const auto cmp=Suggest(key+"の比較",kDec,{});
      ASSERT_EQ(cmp.items.size(),2u)<<key;
      const int diff=int(b*at)-int(a*bt);
      const unsigned d=at*bt,n=unsigned(std::abs(diff));
      const unsigned tenths=(n*1000+d/2)/d;
      const std::string label=diff==0?"差なし":(diff>0?"+":"-")+
        (tenths?std::to_string(tenths/10)+(tenths%10?"."+std::to_string(tenths%10):"")+"ポイント":"0.1ポイント未満");
      EXPECT_EQ(cmp.items[0].value,label)<<key;
    }
}


TEST(RekeyWorkTest, MultiIntervalWorkTime) {
  struct Row {const char* key; const char* want; const char* minutes; const char* detail;};
  for(const auto& r:{
    Row{"9:00～10:15と13:00～15:30の合計","3時間45分","225分","9:00～15:30（実働3時間45分、空き2時間45分）"},
    Row{"9じから10じまでと13じから15じはんまでのじつどう","3時間30分","210分","9:00～15:30（実働3時間30分、空き3時間）"},
    Row{"１３：００～１５：３０、９：００～１０：１５のごうけい","3時間45分","225分","9:00～15:30（実働3時間45分、空き2時間45分）"},
    Row{"9:00~11:00と10:00~12:00の重複除外","3時間","180分","9:00～12:00（実働3時間、空き0分）"},
    Row{"9:00~11:00と9:30~10:00のじゅうふくじょがい","2時間","120分","9:00～11:00（実働2時間、空き0分）"},
    Row{"9:00~10:00と10:00~11:00の合計","2時間","120分","9:00～11:00（実働2時間、空き0分）"},
    Row{"9:00~10:00と13:00~15:00の空き時間","3時間","180分","9:00～15:00（実働3時間、空き3時間）"},
    Row{"9:00~9:15と9:30~9:45,10:00~10:15の合計","45分","45分","9:00～10:15（実働45分、空き30分）"},
    Row{"午前9時～10時と午後1時～午後2時の合計","2時間","120分","9:00～14:00（実働2時間、空き3時間）"},
    Row{"0:00~0:01と23:58~23:59の合計","2分","2分","0:00～23:59（実働2分、空き23時間57分）"}}){
    const auto result=Suggest(r.key,kDec,{});
    ASSERT_EQ(result.items.size(),std::string(r.want)==r.minutes?2u:3u)<<r.key;
    EXPECT_EQ(result.items[0].value,r.want)<<r.key;
    if(std::string(r.want)!=r.minutes)EXPECT_EQ(result.items[1].value,r.minutes)<<r.key;
    EXPECT_EQ(result.items.back().value,r.detail)<<r.key;
  }
  for(const auto* bad:{"9:00~11:00と10:00~12:00の合計","9:00~11:00と10:00~12:00の空き時間",
    "9:00~10:00と9:00~10:00の合計","23:00~1:00と3:00~4:00の合計",
    "9:00~9:00と10:00~11:00の合計","9:00~10:00の合計","9:00~10:00と13:00の合計",
    "9:00~10:00と13:00~15:00の合計です","9:00~10:00と13:00~15:00の合計=",
    "9:00~10:00と24:00~25:00の合計","9:00~10:00と13:00~15:00と の合計",
    "9:00~10:00と13:00~15:00までの重複除外です"}){
    EXPECT_TRUE(Suggest(bad,kDec,{}).items.empty())<<bad;
  }
  Settings off;off.times=false;
  EXPECT_TRUE(Suggest("9:00~10:00と13:00~15:00の合計",kDec,off).items.empty());
}
TEST(RekeyWorkTest, MultiIntervalUnionGrid) {
  for(unsigned a=0;a<10;++a)for(unsigned b=a+1;b<=10;++b)
    for(unsigned c=0;c<10;++c)for(unsigned d=c+1;d<=10;++d){
      const auto clock=[](unsigned n){return "9:"+(n<10?std::string("0"):std::string())+std::to_string(n);};
      const std::string key=clock(a)+"~"+clock(b)+"と"+clock(c)+"~"+clock(d);
      unsigned n=0;for(unsigned m=0;m<10;++m)n+=((a<=m&&m<b)||(c<=m&&m<d));
      const auto result=Suggest(key+"の重複除外",kDec,{});
      ASSERT_EQ(result.items.size(),2u)<<key;
      EXPECT_EQ(result.items[0].value,std::to_string(n)+"分")<<key;
      const auto combined=Suggest(key+"の合計",kDec,{});
      if(a<d&&c<b){EXPECT_TRUE(combined.items.empty())<<key;}
      else{ASSERT_EQ(combined.items.size(),2u)<<key;EXPECT_EQ(combined.items[0].value,std::to_string(n)+"分")<<key;}
    }
}


TEST(RekeyWorkTest, ExplicitStaffHourCapacityAndDivision) {
  struct R{const char* key;const char* want;const char* second;};
  for(const auto& r:{
    R{"3人で2日間1日6時間の工数","36人時","6人日（1日6時間）"},
    R{"4人×3日×7時間30分の工数","90人時","12人日（1日7時間30分）"},
    R{"３にんで２にちかん１にち６じかんのこうすう","36人時","6人日（1日6時間）"},
    R{"1人×1日×1分の工数","1人・分","1人日（1日1分）"},
    R{"2人×1日×30分の工数","1人時","2人日（1日30分）"},
    R{"36人時を3人で配分","1人あたり12時間","総工数36人時"},
    R{"37.5人時を3人で2日間に配分","1人あたり1日6時間15分","総工数37.5人時"},
    R{"1人時を7人で配分","1人あたり9分","総工数1人時"},
    R{"1人時を7人で2日間に配分","1人あたり1日5分","総工数1人時"},
    R{"1人時を1人で1日間に配分","1人あたり1日1時間","総工数1人時"}}){
    const auto v=Suggest(r.key,kDec,{});
    ASSERT_GE(v.items.size(),2u)<<r.key;
    EXPECT_EQ(v.items[0].value,r.want)<<r.key;
    EXPECT_EQ(v.items[1].value,r.second)<<r.key;
  }
  const auto rounded=Suggest("1人時を7人で配分",kDec,{});
  ASSERT_EQ(rounded.items.size(),2u);
  EXPECT_NE(rounded.items[0].description.find("切り上げ"),std::string::npos);
  for(auto key:{"0人×1日×1時間の工数","01人×1日×1時間の工数","3人×0日×6時間の工数",
    "3人×2日×25時間の工数","3人×2日×6時間","3人×2日×6時間の工数です",
    "3人×2日×6時間の工数=","3人で2日間1日0時間の工数","0人時を3人で配分",
    "1人時を0人で配分","1人時を3人で0日間に配分","1.01人時を3人で配分",
    "1人月を3人で配分","100人時を1人で1日間に配分"}){
    EXPECT_TRUE(Suggest(key,kDec,{}).items.empty())<<key;
  }
  Settings off;off.times=false;EXPECT_TRUE(Suggest("3人×2日×6時間の工数",kDec,off).items.empty());
  off={};off.counts=false;EXPECT_TRUE(Suggest("36人時を3人で配分",kDec,off).items.empty());
}
TEST(RekeyWorkTest, StaffHourGrid) {
  for(unsigned n=1;n<=12;++n)for(unsigned d=1;d<=8;++d)for(unsigned h=1;h<=12;++h){
    const auto key=std::to_string(n)+"人×"+std::to_string(d)+"日×"+std::to_string(h)+"時間の工数";
    const auto r=Suggest(key,kDec,{});
    ASSERT_EQ(r.items.size(),2u)<<key;
    EXPECT_EQ(r.items[0].value,std::to_string(n*d*h)+"人時")<<key;
    EXPECT_EQ(r.items[1].value,std::to_string(n*d)+"人日（1日"+std::to_string(h)+"時間）")<<key;
    const auto rev=Suggest(std::to_string(n*d*h)+"人時を"+std::to_string(n)+"人で"+std::to_string(d)+"日間に配分",kDec,{});
    ASSERT_EQ(rev.items.size(),2u)<<key;
    EXPECT_EQ(rev.items[0].value,"1人あたり1日"+std::to_string(h)+"時間")<<key;
  }
}


TEST(RekeyWorkTest, DatedWorkplanCompletionAndMinimumRate) {
  Settings p;
  p.holidays="2027/01/15";
  const auto business=Suggest("2027年1月12日から83台を毎営業日20台ずつ",kDec,p);
  ASSERT_EQ(business.items.size(),2u);
  EXPECT_EQ(business.items[0].value,"2027年1月19日(火)");
  EXPECT_EQ(business.items[1].value,"1月12日(火)20台、1月13日(水)20台、1月14日(木)20台、1月18日(月)20台、1月19日(火)3台");
  EXPECT_NE(business.items[0].description.find("5営業日"),std::string::npos);
  const auto reverse=Suggest("2027年1月12日から1月19日までに83台を営業日で均等配分",kDec,p);
  ASSERT_EQ(reverse.items.size(),2u);
  EXPECT_EQ(reverse.items[0].value,"最低17台/営業日");
  EXPECT_EQ(reverse.items[1].value,"17台×3営業日、16台×2営業日");
  const auto no_holidays=Suggest("2027年1月12日から83台を毎営業日20台ずつ",kDec,{});
  ASSERT_EQ(no_holidays.items.size(),2u);EXPECT_EQ(no_holidays.items[0].value,"2027年1月18日(月)");
  const auto daily=Suggest("2026年12月30日から5件を毎日2件ずつ",kDec,p);
  ASSERT_EQ(daily.items.size(),2u);
  EXPECT_EQ(daily.items[0].value,"2027年1月1日(金)");
  EXPECT_EQ(daily.items[1].value,"2026年12月30日(水)2件、2026年12月31日(木)2件、2027年1月1日(金)1件");
  const auto reading=Suggest("２０２７ねん１がつ１２にちから８３だいをまいえいぎょうび２０だいずつ",kDec,p);
  ASSERT_EQ(reading.items.size(),2u);EXPECT_EQ(reading.items[0].value,business.items[0].value);
  const auto one=Suggest("2027年1月12日から2件を毎日3件ずつ",kDec,{});
  ASSERT_EQ(one.items.size(),2u);EXPECT_EQ(one.items[0].value,"2027年1月12日(火)");EXPECT_EQ(one.items[1].value,"1月12日(火)2件");
  const auto long_plan=Suggest("2027年1月12日から30件を毎日2件ずつ",kDec,{});
  ASSERT_EQ(long_plan.items.size(),1u);EXPECT_EQ(long_plan.items[0].value,"2027年1月26日(火)");
  for(auto key:{"2027年1月15日から83台を毎営業日20台ずつ","2027年1月16日から83台を毎営業日20台ずつ",
    "2027年1月12日から0台を毎営業日20台ずつ","2027年1月12日から83台を毎営業日0台ずつ",
    "2027年1月12日から83台を毎営業日20件ずつ","2027年1月12日から83台を毎営業日20台",
    "2027年1月12日から83台を毎営業日20台ずつです","2027年1月12日から83台を毎営業日20台ずつ=",
    "2027年1月19日から1月12日までに83台を営業日で均等配分",
    "2027年1月16日から1月17日までに83台を営業日で均等配分",
    "1月12日から1月19日までに83台を営業日で均等配分",
    "2027年1月12日から1月19日までに83台を営業日で均等配分です"}){
    EXPECT_TRUE(Suggest(key,kDec,p).items.empty())<<key;
  }
  Settings off=p;off.counts=false;
  EXPECT_TRUE(Suggest("2027年1月12日から83台を毎営業日20台ずつ",kDec,off).items.empty());
  off=p;off.dates=false;
  EXPECT_TRUE(Suggest("2027年1月12日から83台を毎営業日20台ずつ",kDec,off).items.empty());
  p.holidays="bad";EXPECT_TRUE(Suggest("2027年1月12日から83台を毎営業日20台ずつ",kDec,p).items.empty());
  EXPECT_FALSE(Suggest("2027年1月12日から83台を毎日20台ずつ",kDec,p).items.empty());
}
TEST(RekeyWorkTest, DatedWorkplanCalendarGrid) {
  using namespace std::chrono;
  const char* jp[]={"日","月","火","水","木","金","土"};
  for(unsigned first=1;first<=14;++first)for(unsigned total=1;total<=12;++total)
    for(unsigned cap=1;cap<=6;++cap)for(bool business:{false,true}){
      auto date=sys_days(year(2027)/1/first);
      const auto key="2027年1月"+std::to_string(first)+"日から"+std::to_string(total)+"台を"+
        (business?"毎営業日":"毎日")+std::to_string(cap)+"台ずつ";
      const auto r=Suggest(key,kDec,{});
      if(business&&weekday(date).iso_encoding()>5){EXPECT_TRUE(r.items.empty())<<key;continue;}
      unsigned count=(total+cap-1)/cap;
      while(--count){do{date+=days(1);}while(business&&weekday(date).iso_encoding()>5);}
      const year_month_day d(date);
      ASSERT_FALSE(r.items.empty())<<key;
      EXPECT_EQ(r.items[0].value,std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+
        std::to_string(unsigned(d.day()))+"日("+jp[weekday(date).c_encoding()]+")")<<key;
    }
}


TEST(RekeyWorkTest, FixedRetentionWindowAndInverse) {
  struct Row {const char* key;const char* first;const char* second;};
  for (const auto& r:std::vector<Row>{
      {"1時間ごとに168世代保持","最古まで6日23時間","168世代（1時間間隔）"},
      {"30分間隔で48世代保持","最古まで23時間30分","48世代（30分間隔）"},
      {"1日ごとに14世代保管","最古まで13日","14世代（1日間隔）"},
      {"１じかんごとに１６８せだいほじ","最古まで6日23時間","168世代（1時間間隔）"},
      {"15分間隔で1世代保持","最古まで0秒","1世代（15分間隔）"},
      {"7日間を1時間間隔で保持","最低169世代","最古まで7日"},
      {"7にちかんを1じかんかんかくでほじ","最低169世代","最古まで7日"},
      {"24時間を30分間隔で保持","最低49世代","最古まで1日"},
      {"90分間を60分間隔で保持","最低3世代","最古まで2時間"},
      {"1日を2日間隔で保持","最低2世代","最古まで2日"},
      {"30秒間隔で4世代保持","最古まで1分30秒","4世代（30秒間隔）"}}) {
    const auto x=Suggest(r.key,kDec,{});
    ASSERT_EQ(x.items.size(),2u)<<r.key;
    EXPECT_EQ(x.items[0].value,r.first)<<r.key;
    EXPECT_EQ(x.items[1].value,r.second)<<r.key;
    EXPECT_FALSE(x.items[0].description.empty());
  }
  for(auto k:{"1時間ごとに168世代","1時間ごとに168世代保持です","1時間ごとに168世代保持=",
      "0時間ごとに168世代保持","1時間ごとに0世代保持","1時間ごとに0168世代保持",
      "01時間ごとに168世代保持","1時間ごとに1000000世代保持","00:30間隔で48世代保持",
      "7日間を0時間間隔で保持","0日間を1時間間隔で保持","7日間を1時間間隔で保持です",
      "7日間を1時間間隔","9999日間を1秒間隔で保持","9999日ごとに3世代保持",
      "1時間間を30分間隔で保持","1月12日を1時間間隔で保持"}) {
    EXPECT_TRUE(Suggest(k,kDec,{}).items.empty())<<k;
  }
  Settings off;off.times=false;
  EXPECT_TRUE(Suggest("1時間ごとに168世代保持",kDec,off).items.empty());
  off={};off.counts=false;
  EXPECT_TRUE(Suggest("7日間を1時間間隔で保持",kDec,off).items.empty());
}
TEST(RekeyWorkTest, RetentionWindowIntegerGrid) {
  for(unsigned period=1;period<=24;++period)for(unsigned target=1;target<=36;++target){
    const unsigned n=(target+period-1)/period+1;
    const auto a=Suggest(std::to_string(target)+"分間を"+std::to_string(period)+"分間隔で保持",kDec,{});
    ASSERT_EQ(a.items.size(),2u);
    EXPECT_EQ(a.items[0].value,"最低"+std::to_string(n)+"世代");
    const auto b=Suggest(std::to_string(period)+"分ごとに"+std::to_string(n)+"世代保持",kDec,{});
    ASSERT_EQ(b.items.size(),2u);
    EXPECT_EQ(a.items[1].value,b.items[0].value);
    EXPECT_GE((n-1)*period,target);
    EXPECT_LT((n-2)*period,target);
  }
}

TEST(RekeyWorkTest, RetentionWindowExplicitNewestTimestamp) {
  for(const auto& [key,expected]:std::vector<std::pair<std::string,std::string>>{
    {"2027年1月12日9時30分を最新として1時間ごとに168世代保持","2027年1月5日(火) 10:30"},
    {"2027年1月1日0時30分を最新として1時間間隔で2世代保持","2026年12月31日(木) 23:30"},
    {"2028年3月1日0時0分を最新として1日ごとに2世代保持","2028年2月29日(火) 0:00"},
    {"2027ねん1がつ12にち9じ30ふんをさいしんとして30びょうかんかくで2せだいほじ","2027年1月12日(火) 9:29:30"},
    {"2027/01/12 09:30を最新として30分間隔で1世代保持","2027年1月12日(火) 9:30"}}){
    const auto r=Suggest(key,kDec,{});
    ASSERT_EQ(r.items.size(),3u)<<key;
    EXPECT_EQ(r.items[0].value,expected)<<key;
    EXPECT_NE(r.items[0].description.find("実績ではない"),std::string::npos);
  }
  for(auto k:{"1月12日9時30分を最新として1時間ごとに168世代保持",
      "2027年2月29日9時30分を最新として1時間ごとに2世代保持",
      "2027年1月12日を最新として1時間ごとに168世代保持",
      "2027年1月12日9時30分を最新として7日間を1時間間隔で保持"})
    EXPECT_TRUE(Suggest(k,kDec,{}).items.empty())<<k;
  Settings off;off.dates=false;
  EXPECT_TRUE(Suggest("2027年1月12日9時30分を最新として1時間ごとに168世代保持",kDec,off).items.empty());
  EXPECT_FALSE(Suggest("1時間ごとに168世代保持",kDec,off).items.empty());
}

}  // namespace
}  // namespace mozc
