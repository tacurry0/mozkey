// Copyright 2026 Rekey contributors. See LICENSE.
// C++20, no platform or third-party dependencies. Run with assertions on.
#ifdef NDEBUG
#error "Build this smoke test with assertions enabled."
#endif
#include <cassert>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <string_view>

#include "rewriter/rekey_lexicon.h"

int main() {
  using namespace mozc::rekey;
  std::set<uint16_t> ids;
  size_t hits = 0;
  for (const auto& entry : Lexicon()) {
    assert(ids.emplace(entry.id).second && FindTerm(entry.id) == &entry);
    const auto group = FindTerms(entry.key);
    assert(!group.empty() && group.size() <= 4);
    for (const auto& matched : group) {
      assert(matched.key == entry.key);
      if (matched.id == entry.id) ++hits;
    }
    assert(InsertionRank(entry, 0, 255) >= 1);
  }
  assert(hits == Lexicon().size() && hits >= 225);
  for (auto key : {"", "あ", "なすび", "なす!", "変換", "192.0.2.8",
                   "a@example.invalid", "https://example.invalid", "SQL",
                   "ぎっとはぶの", "こしょうしました", "２０２６年"})
    assert(FindTerms(key).empty());
  for (auto name : {"", ".exe", "TEST", "foo.exe /a", "a..b.exe", "a*.exe",
                    "c:\\a.exe", "/tmp/foo.exe", "name.exe ", "偽装.exe"})
    assert(AppScope(name) == 0);
  assert(AppScope(std::string(100, 'a') + ".exe") == 0);
  assert(AppScope(std::string_view("a\0b.exe", 7)) == 0);
  assert(AppScope("Code.EXE") && AppScope("code.exe") == AppScope("CODE.exe"));
  assert(AppScope("outlook.exe") != AppScope("ms-teams.exe"));
  assert(InsertionRank(*FindTerm(1001), 0, 0) == 2);
  assert(InsertionRank(*FindTerm(1001), 4, 0) == 1);
  assert(InsertionRank(*FindTerm(1001), 0, 3) == 1);
  assert(InsertionRank(*FindTerm(1035), 4, 0) == 5);
  assert(InsertionRank(*FindTerm(4009), 1, 250) == 6);
  assert(InsertionRank(*FindTerm(3001), 2, 0) == 1);
  assert(InsertionRank(*FindTerm(2011), 1, 0) == 1);

  // New infrastructure readings match the whole input and never ask for
  // rank zero, even under the terminal profile.
  for (const auto& [reading, surface] :
       {std::pair{"えすえすえるぶいぴーえぬ", "SSL-VPN"},
        std::pair{"はいぱーばっくあっぷぼーると", "Hyper Backup Vault"},
        std::pair{"ふぉーてぃおーえす", "FortiOS"},
        std::pair{"ふぉるてぃおーえす", "FortiOS"},
        std::pair{"びっとろっかー", "BitLocker"}}) {
    auto terms = FindTerms(reading);
    assert(terms.size() == 1 && terms.front().text == surface);
    assert(InsertionRank(terms.front(), 0, 0) == 2);
    assert(InsertionRank(terms.front(), 5, 0) == 1);
    assert(FindTerms(std::string(reading) + "の").empty());
  }

  for (const auto& [reading, surface] :
       {std::pair{"あくてぃぶ", "Active Directory"},
        std::pair{"すなっぷ", "スナップショット"},
        std::pair{"すなっぷしょっと", "Snapshot Replication"},
        std::pair{"ふぉーてぃ", "FortiGate"},
        std::pair{"はいぱーばっく", "Hyper Backup Vault"}}) {
    bool found = false;
    for (const auto& term : FindTermPrefixes(reading)) {
      assert(term.key.starts_with(reading) && term.key != reading);
      found |= term.text == surface;
    }
    assert(found);
  }
  for (const auto& key : {"", "あく", "192.0.2.8", "SQL", "すなっぷしょっとを"})
    assert(FindTermPrefixes(key).empty());
  assert(FindTerms("すなっぷしょっと").front().text=="スナップショット");
  // Raw token matches are exact and whole; Japanese text/URLs/typos abstain.
  const std::pair<std::string_view,std::string_view> raw_cases[] = {
      { "ipsec", "IPsec" },
      { "outlook", "Outlook" },
      { "azure", "Azure" },
      { "intune", "Intune" },
      { "ssid", "SSID" },
      { "snmp", "SNMP" },
      { "laps", "LAPS" },
      { "oauth", "OAuth" },
      { "github", "GitHub" },
      { "sharepoint", "SharePoint" },
      { "synology", "Synology" },
      { "javascript", "JavaScript" },
      { "gpmc", "GPMC" },
      { "typescript", "TypeScript" },
      { "wsus", "WSUS" },
      { "chatgpt", "ChatGPT" },
      { "dhcp", "DHCP" },
      { "dpapi", "DPAPI" },
      { "python", "Python" },
      { "powershell", "PowerShell" },
      { "bitlocker", "BitLocker" },
      { "fortios", "FortiOS" },
      { "fortigate", "FortiGate" },
      { "fortinet", "Fortinet" },
      { "vmware", "VMware" },
      { "vlan", "VLAN" },
      { "onedrive", "OneDrive" },
      { "applocker", "AppLocker" },
      { "skysea", "SKYSEA" },
      { "hennge", "HENNGE" },
      { "nutanix", "Nutanix" },
      { "forticlient", "FortiClient" },
      { "robocopy", "Robocopy" },
      { "wireshark", "Wireshark" },
      { "snapshot", "snapshot" },
      { "SNAPSHOT", "snapshot" },
      { "backup", "backup" },
      { "firewall", "firewall" },
      { "firmware", "firmware" },
      { "subnet", "subnet" },
      { "snapsho", "" },
      { "snapshotno", "" },
      { "mysnapshot", "" },
      { "snapshot2", "" },
      { "snap-shot", "" },
      { " snapshot", "" },
      { "ＳＮＡＰＳＨＯＴ", "" },
      { "ｓなｐしょｔ", "" },
      { "NAS", "" },
      { "github.com", "" },
      { "FortiGate", "FortiGate" },
      { "powershell", "PowerShell" },
      { "intune", "Intune" },
      { "yroshiku", "" },
  };
  for (const auto& [typed, expected] : raw_cases) {
    assert(FindRawTechnicalSpelling(typed) == expected);
  }
  std::cout << "PASS: " << std::size(raw_cases) << " exact raw IT spelling tests\n";
  // Exact new stable catalog readings; no top candidate or new learning.
  constexpr std::pair<std::string_view,std::string_view> new_terms[]={
      {"あっぷろっかー","AppLocker"},
      {"あくてぃぶばっくあっぷふぉーびじねす","Active Backup for Business"},
      {"あーるえーあいでぃー","RAID"},
      {"らでぃうす","RADIUS"},
      {"あーるでぃーぴー","RDP"},
      {"あーるぴーおー","RPO"},
      {"あーるてぃーおー","RTO"},
      {"あいぴーぶいふぉー","IPv4"},
      {"あいぴーぶいしっくす","IPv6"},
      {"あいえすしーえすあい","iSCSI"},
      {"いーえすえっくすあい","ESXi"},
      {"いんでっくすさーびす","インデックスサービス"},
      {"うぃんどうずおーとぱいろっと","Windows Autopilot"},
      {"うぃんどうずでぃふぇんだーふぁいあうぉーる","Windows Defender Firewall"},
      {"うぃんどうずあっぷでーとえーじぇんと","Windows Update Agent"},
      {"うぃんどうずいんすとーらー","Windows Installer"},
      {"うぃんどうずたすくすけじゅーらー","Windows タスク スケジューラ"},
      {"えーでぃーでぃーえす","AD DS"},
      {"えーでぃーしーえす","AD CS"},
      {"えすえすえいち","SSH"},
      {"えすえふてぃーぴー","SFTP"},
      {"えすえむびーすりー","SMB3"},
      {"えすきゅーえるさーばー","SQL Server"},
      {"えすきゅーえるさーばーまねじめんとすたじお","SQL Server Management Studio"},
      {"えぬてぃーえふえす","NTFS"},
      {"えぬえふえす","NFS"},
      {"えぬてぃーぴー","NTP"},
      {"えむえすあい","MSI"},
      {"えるだっぷ","LDAP"},
      {"えるだっぷえす","LDAPS"},
      {"おーぷんえすえすえる","OpenSSL"},
      {"おーぷんえーあい","OpenAI"},
      {"おらま","Ollama"},
      {"かーべろす","Kerberos"},
      {"ぎがびっといーさねっと","ギガビットイーサネット"},
      {"ぐるーぷぽりしーかんり","グループポリシーの管理"},
      {"しーあいでぃーあーる","CIDR"},
      {"しすろぐ","Syslog"},
      {"しのろじーどらいぶ","Synology Drive"},
      {"しのろじーどらいぶさーばー","Synology Drive Server"},
      {"しゅうふくいんすとーる","修復インストール"},
      {"じーじーゆーえふ","GGUF"},
      {"じぇいそん","JSON"},
      {"すかいしー","SKYSEA"},
      {"すかいしーくらいあんとびゅー","SKYSEA Client View"},
      {"すなっぷしょっとれぷりけーしょん","Snapshot Replication"},
      {"せくたーさいず","セクターサイズ"},
      {"せいごうせいちぇっく","整合性チェック"},
      {"そふとうぇあはいふ","ソフトウェア配布"},
      {"たすくすけじゅーらー","タスク スケジューラ"},
      {"ちゅうかんしょうめいしょ","中間証明書"},
      {"てぃーしーぴー","TCP"},
      {"でぃーえすえむ","DSM"},
      {"でぃーえぬえすまねーじゃー","DNS Manager"},
      {"でぃすくぱーと","DiskPart"},
      {"にゅーたにくす","Nutanix"},
      {"にゅーたにくすえーえいちぶい","Nutanix AHV"},
      {"にゅーたにくすぷりずむ","Nutanix Prism"},
      {"はいぱーぶいまねーじゃー","Hyper-V Manager"},
      {"ばっくあっぷりぽじとり","バックアップリポジトリ"},
      {"びーとりーえふえす","Btrfs"},
      {"ふぁいるすてーしょん","File Station"},
      {"ふぉーてぃくらいあんと","FortiClient"},
      {"ふぉーてぃまねーじゃー","FortiManager"},
      {"ふぉーてぃあならいざー","FortiAnalyzer"},
      {"ふぉーてぃすいっち","FortiSwitch"},
      {"ふぉーてぃえーぴー","FortiAP"},
      {"ふぉーてぃがーど","FortiGuard"},
      {"ふぉーてぃとーくん","FortiToken"},
      {"ぶいえむうぇあぶいすふぃあ","VMware vSphere"},
      {"へんげ","HENNGE"},
      {"へんげわん","HENNGE One"},
      {"まいくろそふとあっぷでーとかたろぐ","Microsoft Update Catalog"},
      {"まいくろそふとえんとらあいでぃー","Microsoft Entra ID"},
      {"まいくろそふとえんとらこねくと","Microsoft Entra Connect"},
      {"まいくろそふとすとあ","Microsoft Store"},
      {"まいくろそふとでぃふぇんだー","Microsoft Defender"},
      {"まいくろそふといんちゅーん","Microsoft Intune"},
      {"ゆーでぃーぴー","UDP"},
      {"れふす","ReFS"},
      {"ろぼこぴー","Robocopy"},
      {"わいやーしゃーく","Wireshark"},
      {"えーしーえる","ACL"},
      {"あいしーえむぴー","ICMP"},
      {"えいちてぃーてぃーぴー","HTTP"},
      {"えいちてぃーてぃーぴーえす","HTTPS"},
      {"さむる","SAML"},
      {"にゅーたにっくす","Nutanix"},
      {"しのろじーすなっぷしょっとれぷりけーしょん","Synology Snapshot Replication"},
      {"ふぉるてぃくらいあんと","FortiClient"},
      {"すかいしーくらいあんとびゅう","SKYSEA Client View"},
      {"おんえぬえぬえっくすらんたいむ","ONNX Runtime"},
      {"れいどこうせい","RAID構成"},
      {"あいすかじー","iSCSI"},
      {"ばたーえふえす","Btrfs"},
      {"りーふす","ReFS"},
      {"らでぃあす","RADIUS"},
      {"おーらま","Ollama"},
  };
  uint16_t next_id=1221;
  for(const auto& [key,value]:new_terms){
    const auto terms=FindTerms(key);assert(terms.size()==1&&terms[0].text==value&&terms[0].id==next_id++);
    assert(InsertionRank(terms[0],0,0)>=1);assert(FindTerms(std::string(key)+"を").empty());
  }
  std::cout<<"PASS "<<std::size(new_terms)<<" added catalog readings and preserved stable IDs\n";
  // The physical-token typo path is a separate opt-in suggestion. The raw
  // exact path above must not turn a prefix or a typo into an exact match.
  constexpr std::pair<std::string_view, std::string_view> typo_cases[] = {
    {"snaphsot","snapshot"},{"snappshot","snapshot"},{"snpshot","snapshot"},
    {"bakcup","backup"},{"bacckup","backup"},{"firewll","firewall"},
    {"firweall","firewall"},{"firewwall","firewall"},{"fimrware","firmware"},
    {"firmmware","firmware"},{"firmwre","firmware"},{"fortigtae","FortiGate"},
    {"fortiigate","FortiGate"},{"fortigte","FortiGate"},{"outllook","Outlook"},
    {"outolok","Outlook"},{"outlok","Outlook"},{"direcotry","Directory"},
    {"widnows","Windows"},{"mcirosoft","Microsoft"},
    {"snapsjot","snapshot"},{"fortifate","FortiGate"},{"microsift","Microsoft"},
    {"poweeshell","PowerShell"},{"sharepoimt","SharePoint"},{"windoes","Windows"},
    {"snapmhot",""},{"SNAPSJOT",""},{"snapsjot2",""},{"snapsjot.example",""},
    {"snapsjotx",""},{"znapsjot",""},{"snapshoy",""},
    {"snapsho",""},{"snapshotno",""},{"snapshot",""},{"SNAPHSOT",""},
    {"snapsh0t",""},{"snap-shot",""},{"snapshot.example",""},{"snaps hot",""},
    {"ssnapshot",""},{"napshot",""},{"snaphsotx",""},{"Outlook",""},
    {"firewall",""},{"firewaly",""},{"passwrod",""},{"directory",""},
    {"windows",""},{"microsof",""},{"こんにちは",""},{"snap",""},
    {"firmwar",""},{"backupp",""}
  };
  for (const auto& [typed, expected] : typo_cases) {
    assert(FindRawTechnicalTypo(typed) == expected);
  }
  std::cout << "PASS: " << std::size(typo_cases) << " explicit raw IT typo tests\n";
  SelectionHistory history;
  const Selection key{AppScope("explorer.exe"), 1001};
  assert(!history.Learn({0, 0}, 1));
  assert(!history.Learn({0, 4001}, 1));
  assert(!history.Learn(key, 0));
  assert(history.Learn(key, 7) && !history.Learn(key, 7));
  assert(history.Count({0, 1001}) == 0);
  assert(history.FinishUndo(7, true));
  assert(history.Count(key) == 0 && history.counts().empty());
  assert(history.Learn(key, 8) && !history.FinishUndo(8, false));
  assert(!history.FinishUndo(8, true) && history.Count(key) == 1);
  for (int i = 1; i < 255; ++i) assert(history.Learn(key, i + 10));
  assert(!history.Learn(key, 9000) && history.Count(key) == 255);
  assert(!history.FinishUndo(11, true));
  history.Reset({});
  for (size_t i = 0; i < kMaxSelections; ++i)
    assert(history.Learn({UINT64_MAX - i, 1001}, i + 1));
  assert(!history.Learn({0, 1001}, 1000));
  auto data = history.counts();
  for (auto& [entry, count] : data) count = 255;
  auto bytes = EncodeCounts(data);
  assert(bytes.size() <= kMaxSnapshotBytes && DecodeCounts(bytes) == data);
  assert(bytes.find("explorer.exe") == std::string::npos);
  assert(bytes.find("Active Directory") == std::string::npos);
  for (size_t n = 0; n < bytes.size(); n += 61)
    assert(!DecodeCounts(std::string_view(bytes).substr(0, n)));
  assert(!DecodeCounts(bytes + "suffix"));
  bytes[bytes.size() - 3] ^= 1;
  assert(!DecodeCounts(bytes));
  data[{1, 1001}] = 2;
  assert(!DecodeCounts(EncodeCounts(data)));
  assert(!DecodeCounts(EncodeCounts({{{0, 4001}, 1}})));
  assert(!DecodeCounts(EncodeCounts({{{0, 9999}, 1}})));
  assert(!DecodeCounts(EncodeCounts({{{0, 1001}, 0}})));
  assert(DecodeCounts(EncodeCounts({}))->empty());
  std::cout << "PASS: " << hits
            << " exact lookups, profiles, ranks, opt-in count bounds, undo, "
               "numeric-only backup and malformed inputs\n";
  // Unfinished technical terms may share a single corrected prefix.
  const auto snap=FindTechnicalPrefixTypo("すなっっぷしょ","スナッップショ");
  assert(snap.size()==2&&snap[0]->text=="スナップショット"&&snap[1]->text=="Snapshot Replication");
  const auto swapped=FindTechnicalPrefixTypo("ふぉてーぃげ","ふぉてーぃげ");
  assert(swapped.size()==1&&swapped[0]->text=="FortiGate");
  assert(FindTechnicalPrefixTypo("ふぉーててぃげ","フォーテティゲ").size()==1);
  assert(FindTechnicalPrefixTypo("ふぉーててぃげ","別の意味").empty());
  assert(FindTechnicalPrefixTypo("すなっぷしょ","すなっぷしょ").empty());
  assert(FindTechnicalPrefixTypo("ふぉーててぃげーと","ふぉーててぃげーと").empty());
  const EmbeddedITUnit typo_units[]={
      {"せっていを","設定を","せってい","設定",true},
      {"ふぉーててぃげ","フォーテティゲ","ふぉーててぃげ","フォーテティゲ",true}};
  const auto rescue=FindEmbeddedITTypoPredictions(typo_units);
  assert(rescue.size()==1&&rescue[0].reading=="せっていをふぉーててぃげ"&&
      rescue[0].value=="設定をFortiGate");
  for(const auto& [raw,want]:{std::pair{"kb5143579","KB5143579"},
      {"cve-2026-00123","CVE-2026-00123"},{"ipv6","IPv6"},{"sha-256","SHA-256"},
      {"192.0.2.8/24","192.0.2.8/24"},{"2001:db8::1/64","2001:db8::1/64"},
      {"::1","::1"},{"::ffff:192.0.2.8","::ffff:192.0.2.8"},
      {"00:1a:2b:3c:4d:5e","00:1a:2b:3c:4d:5e"},
      {"00-1a-2b-3c-4d-5e","00-1a-2b-3c-4d-5e"},{"v07.6.09","v07.6.09"}})
    assert(FindRawStructuredTechnicalToken(raw)==want);
  for(auto raw:{"kb123","cve-2026-123","192.00.2.8","192.0.2.999","192.0.2.8/33",
      "2001::db8::1","2001:db8::1/129","2001:db8::1%eth0","01:23:45-67:89:ab",
      "http://192.0.2.8","192.0.2.8:80","7.6.9","2026.12.28","v7.6","KB5143579;","kb５１４３５７９"})
    assert(FindRawStructuredTechnicalToken(raw).empty());
}
