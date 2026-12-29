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
  EXPECT_TRUE(run("2026-12-29T16:00:00Z→JST"));
  EXPECT_TRUE(run("2026年12月31日22時から2027年1月1日4時"));
  cfg.set_rekey_suggest_dates(false);
  EXPECT_FALSE(run("1がつ12"));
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
}  // namespace
}  // namespace mozc
