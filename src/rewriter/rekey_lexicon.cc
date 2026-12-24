// Copyright 2026 Rekey contributors. See LICENSE.
#include "rewriter/rekey_lexicon.h"

#include <algorithm>
#include <charconv>

namespace mozc::rekey {
namespace {

// Original, hand-authored readings and surfaces (see docs/rekey-lexicon.ja.md).
// Keep sorted by UTF-8 reading. Preserve IDs when inserting new entries.
constexpr Term kTerms[] = {
    {1102, kIT, "あいでぃーいー", "IDE"},
    {1074, kIT, "あいぴーあどれす", "IPアドレス"},
    {1032, kIT, "あいぴーせく", "IPsec"},
    {1031, kIT, "あいぴーせっく", "IPsec"},
    {1050, kIT, "あうとるっく", "Outlook"},
    {1001, kIT, "あくてぃぶでぃれくとり", "Active Directory"},
    {1002, kIT, "あくてぃぶでぃれくとりー", "Active Directory"},
    {1045, kIT, "あじゅーる", "Azure"},
    {1044, kIT, "あずーる", "Azure"},
    {4003, kNames, "あっぷる", "Apple"},
    {6019, kSports, "あでぃしょなるたいむ", "アディショナルタイム"},
    {3012, kChat, "あとでみます", "あとで見ます"},
    {1200, kIT, "あどれすおぶじぇくと", "アドレスオブジェクト"},
    {7002, kGeneral, "あぽいんとめんと", "アポイントメント"},
    {4004, kNames, "あまぞん", "Amazon"},
    {3007, kChat, "ありがとう", "ありがとう！"},
    {3008, kChat, "ありがとうございます", "ありがとうございます！"},
    {1201, kIT, "いけーぶいつー", "IKEv2"},
    {4016, kNames, "いちろー", "イチロー"},
    {2004, kBusiness, "いつもおせわになっております", "いつもお世話になっております"},
    {1118, kIT, "いべんとびゅーあー", "イベント ビューアー"},
    {1019, kIT, "いんちゅーん", "Intune"},
    {1020, kIT, "いんてゅーん", "Intune"},
    {1117, kIT, "うぃんどうずあっぷでーと", "Windows Update"},
    {1202, kIT, "うぃんどうずあっぷでーとふぉーびじねす", "Windows Update for Business"},
    {1010, kIT, "うぃんどうずさーば", "Windows Server"},
    {1009, kIT, "うぃんどうずさーばー", "Windows Server"},
    {1023, kIT, "うぃんどうずらぷす", "Windows LAPS"},
    {1011, kIT, "ういんどうずさーばー", "Windows Server"},
    {2024, kBusiness, "えいきょうはんい", "影響範囲"},
    {1076, kIT, "えすえすあいでぃー", "SSID"},
    {1057, kIT, "えすえすえる", "SSL"},
    {1203, kIT, "えすえすえるぶいぴーえぬ", "SSL-VPN"},
    {1055, kIT, "えすえすおー", "SSO"},
    {1029, kIT, "えすえぬえむぴー", "SNMP"},
    {1204, kIT, "えすえむびー", "SMB"},
    {1103, kIT, "えすきゅーえる", "SQL"},
    {1036, kIT, "えぬえーえす", "NAS"},
    {1053, kIT, "えむえふえー", "MFA"},
    {1004, kIT, "えむさんろくご", "Microsoft 365"},
    {1022, kIT, "えるえーぴーえす", "LAPS"},
    {1069, kIT, "えるすりーすいっち", "L3スイッチ"},
    {1068, kIT, "えるつーすいっち", "L2スイッチ"},
    {1046, kIT, "えんとらあいでぃー", "Entra ID"},
    {1113, kIT, "えーぴーあい", "API"},
    {4006, kNames, "おおさかふ", "大阪府"},
    {4015, kNames, "おおたにしょうへい", "大谷翔平"},
    {5010, kWeb, "おしかつ", "推し活"},
    {2015, kBusiness, "おしらせいたします", "お知らせいたします"},
    {2003, kBusiness, "おせわになっております", "お世話になっております"},
    {2006, kBusiness, "おそれいりますが", "恐れ入りますが"},
    {3002, kChat, "おつかれさまです", "お疲れさまです"},
    {3003, kChat, "おつかれさまです", "お疲れ様です"},
    {2005, kBusiness, "おてすうをおかけします", "お手数をおかけします"},
    {3006, kChat, "おはようございます", "おはようございます！"},
    {6017, kSports, "おふさいど", "オフサイド"},
    {2016, kBusiness, "おわびもうしあげます", "お詫び申し上げます"},
    {1056, kIT, "おーおーす", "OAuth"},
    {1205, kIT, "かいふくきー", "回復キー"},
    {3004, kChat, "かくにんします", "確認します！"},
    {6027, kSports, "かちてん", "勝ち点"},
    {1206, kIT, "かんさろぐ", "監査ログ"},
    {1088, kIT, "かんりしゃけんげん", "管理者権限"},
    {5007, kWeb, "がぞうせいせい", "画像生成"},
    {7005, kGeneral, "がばなんす", "ガバナンス"},
    {1208, kIT, "きほんいめーじ", "基本イメージ"},
    {1090, kIT, "きょうゆうふぉるだ", "共有フォルダ"},
    {1089, kIT, "きょうゆうふぉるだー", "共有フォルダー"},
    {1082, kIT, "きりわけ", "切り分け"},
    {1207, kIT, "きーろーてーしょん", "キーローテーション"},
    {2027, kBusiness, "ぎじろく", "議事録"},
    {1026, kIT, "ぎっとはっぶ", "GitHub"},
    {1025, kIT, "ぎっとはぶ", "GitHub"},
    {1027, kIT, "ぎっとはぶあくしょんず", "GitHub Actions"},
    {6002, kSports, "ぎゃくてんまんるいほんるいだ", "逆転満塁本塁打"},
    {1040, kIT, "ぐるーぷぽりしー", "グループポリシー"},
    {4002, kNames, "ぐーぐる", "Google"},
    {1006, kIT, "ぐーぐるわーくすぺーす", "Google Workspace"},
    {2025, kBusiness, "けんしゅうしょ", "検収書"},
    {6004, kSports, "げっつー", "ゲッツー"},
    {6009, kSports, "げんえきどらふと", "現役ドラフト"},
    {1061, kIT, "こうかいかぎ", "公開鍵"},
    {6008, kSports, "こうしきせん", "公式戦"},
    {1209, kIT, "こうしんぷろぐらむ", "更新プログラム"},
    {5012, kWeb, "こすぱ", "コスパ"},
    {1101, kIT, "こまんどぷろんぷと", "コマンドプロンプト"},
    {5009, kWeb, "こんてんつ", "コンテンツ"},
    {7004, kGeneral, "こんぷらいあんす", "コンプライアンス"},
    {1098, kIT, "こーどれびゅー", "コードレビュー"},
    {6021, kSports, "こーなーきっく", "コーナーキック"},
    {6007, kSports, "こーるどげーむ", "コールドゲーム"},
    {2008, kBusiness, "ごかくにんおねがいいたします", "ご確認お願いいたします"},
    {2007, kBusiness, "ごかくにんください", "ご確認ください"},
    {2009, kBusiness, "ごかくにんのほど", "ご確認のほど"},
    {2014, kBusiness, "ごきょうゆうありがとうございます", "ご共有ありがとうございます"},
    {2019, kBusiness, "ごしょうちおきください", "ご承知おきください"},
    {2013, kBusiness, "ごたいおうありがとうございます", "ご対応ありがとうございます"},
    {6023, kSports, "ごーるきたいち", "ゴール期待値"},
    {6022, kSports, "ごーるきーぱー", "ゴールキーパー"},
    {2023, kBusiness, "さぎょうきろく", "作業記録"},
    {4011, kNames, "さっぽろし", "札幌市"},
    {1093, kIT, "さぶすくりぷしょん", "サブスクリプション"},
    {1071, kIT, "さぶねっとますく", "サブネットマスク"},
    {6001, kSports, "さよならほんるいだ", "サヨナラ本塁打"},
    {1059, kIT, "さーばーしょうめいしょ", "サーバー証明書"},
    {1047, kIT, "しぇあぽいんと", "SharePoint"},
    {1081, kIT, "しかつかんし", "死活監視"},
    {1037, kIT, "しのろじー", "Synology"},
    {1039, kIT, "しのろじーはいぱーばっくあっぷ", "Synology Hyper Backup"},
    {6005, kSports, "しゅいだしゃ", "首位打者"},
    {2020, kBusiness, "しゅうちいらい", "周知依頼"},
    {1073, kIT, "しゅうようすいっち", "収容スイッチ"},
    {6012, kSports, "しゅつるいりつ", "出塁率"},
    {6025, kSports, "しょうかくぷれーおふ", "昇格プレーオフ"},
    {1083, kIT, "しょうがいきりわけ", "障害切り分け"},
    {1084, kIT, "しょうがいふっきゅう", "障害復旧"},
    {2021, kBusiness, "しょうがいほうこく", "障害報告"},
    {2001, kBusiness, "しょうちいたしました", "承知いたしました"},
    {2002, kBusiness, "しょうちしました", "承知しました"},
    {5003, kWeb, "しょーとどうが", "ショート動画"},
    {2029, kBusiness, "しようかくにん", "仕様確認"},
    {1054, kIT, "しんぐるさいんおん", "シングルサインオン"},
    {1111, kIT, "しーしゃーぷ", "C#"},
    {1112, kIT, "しーぷらすぷらす", "C++"},
    {6014, kSports, "じぇいりーぐ", "Jリーグ"},
    {5005, kWeb, "じぇねれーてぃぶえーあい", "ジェネレーティブAI"},
    {6015, kSports, "じぇーりーぐ", "Jリーグ"},
    {6026, kSports, "じどうしょうかく", "自動昇格"},
    {1108, kIT, "じゃばすくりぷと", "JavaScript"},
    {1087, kIT, "じょうしす", "情シス"},
    {1086, kIT, "じょうほうしすてむぶ", "情報システム部"},
    {1210, kIT, "じーぴーえむしー", "GPMC"},
    {1043, kIT, "じーぴーおー", "GPO"},
    {7001, kGeneral, "すけじゅーる", "スケジュール"},
    {1211, kIT, "すてーじんぐ", "ステージング"},
    {5008, kWeb, "すとりーみんぐ", "ストリーミング"},
    {1092, kIT, "すなっぷしょっと", "スナップショット"},
    {5006, kWeb, "せいせいえーあい", "生成AI"},
    {7006, kGeneral, "せきゅりてぃー", "セキュリティー"},
    {7007, kGeneral, "せきゅりてぃー", "セキュリティ"},
    {1079, kIT, "せつぞくもと", "接続元"},
    {4010, kNames, "せんだいし", "仙台市"},
    {6006, kSports, "せーぶおう", "セーブ王"},
    {1096, kIT, "ぜいじゃくせい", "脆弱性"},
    {2031, kBusiness, "そうふさき", "送付先"},
    {2022, kBusiness, "たいおうかんりょう", "対応完了"},
    {4014, kNames, "たいちゅうし", "臺中市"},
    {5011, kWeb, "たいぱ", "タイパ"},
    {1107, kIT, "たいぷすくりぷと", "TypeScript"},
    {4013, kNames, "たいぺいし", "臺北市"},
    {7008, kGeneral, "たいむらいん", "タイムライン"},
    {3009, kChat, "たすかります", "助かります！"},
    {1052, kIT, "たようそにんしょう", "多要素認証"},
    {6003, kSports, "だてんおう", "打点王"},
    {1018, kIT, "だぶりゅーえすゆーえす", "WSUS"},
    {1016, kIT, "だぶりゅーさす", "WSUS"},
    {1017, kIT, "だぶるさす", "WSUS"},
    {1028, kIT, "ちゃっとじーぴーてぃー", "ChatGPT"},
    {7010, kGeneral, "ちーむびるでぃんぐ", "チームビルディング"},
    {1058, kIT, "てぃーえるえす", "TLS"},
    {1085, kIT, "ていきめんてなんす", "定期メンテナンス"},
    {1034, kIT, "でぃーえいちしーぴー", "DHCP"},
    {1033, kIT, "でぃーえぬえす", "DNS"},
    {1212, kIT, "でぃーぴーえーぴーあい", "DPAPI"},
    {1070, kIT, "でふぉるとげーとうぇい", "デフォルトゲートウェイ"},
    {1063, kIT, "でんししょうめいしょ", "電子証明書"},
    {1104, kIT, "でーたべーす", "データベース"},
    {4005, kNames, "とうきょうと", "東京都"},
    {2030, kBusiness, "とうしゃひ", "当社比"},
    {6011, kSports, "とくてんけんだりつ", "得点圏打率"},
    {1110, kIT, "どっとねっと", ".NET"},
    {1042, kIT, "どめいんこんとろーら", "ドメインコントローラ"},
    {1041, kIT, "どめいんこんとろーらー", "ドメインコントローラー"},
    {1213, kIT, "どめいんさいんいん", "ドメインサインイン"},
    {4007, kNames, "なごやし", "名古屋市"},
    {1035, kIT, "なす", "NAS"},
    {4009, kNames, "にいがたし", "新潟市"},
    {2028, kBusiness, "にっていちょうせい", "日程調整"},
    {6010, kSports, "にとうりゅう", "二刀流"},
    {1062, kIT, "にんしょうきょく", "認証局"},
    {1038, kIT, "はいぱーばっくあっぷ", "Hyper Backup"},
    {1214, kIT, "はいぱーばっくあっぷぼーると", "Hyper Backup Vault"},
    {1013, kIT, "はいぱーぶぃ", "Hyper-V"},
    {1012, kIT, "はいぱーぶい", "Hyper-V"},
    {5002, kWeb, "はっしゅたぐ", "ハッシュタグ"},
    {6016, kSports, "はっととりっく", "ハットトリック"},
    {1091, kIT, "ばっくあっぷ", "バックアップ"},
    {1100, kIT, "ばーじょんかんり", "バージョン管理"},
    {1109, kIT, "ぱいそん", "Python"},
    {1097, kIT, "ぱっちてきよう", "パッチ適用"},
    {1024, kIT, "ぱわーしぇる", "PowerShell"},
    {1060, kIT, "ひみつかぎ", "秘密鍵"},
    {1106, kIT, "びじゅあるすたじおこーど", "Visual Studio Code"},
    {1215, kIT, "びっとろっかー", "BitLocker"},
    {1064, kIT, "ふぁいあうぉーる", "ファイアウォール"},
    {1065, kIT, "ふぁいあうおーる", "ファイアウォール"},
    {1095, kIT, "ふぁーむうぇあ", "ファームウェア"},
    {1217, kIT, "ふぉるてぃおーえす", "FortiOS"},
    {1216, kIT, "ふぉーてぃおーえす", "FortiOS"},
    {1007, kIT, "ふぉーてぃげーと", "FortiGate"},
    {1008, kIT, "ふぉーてぃねっと", "Fortinet"},
    {4012, kNames, "ふくおかし", "福岡市"},
    {1218, kIT, "ふくげんぽいんと", "復元ポイント"},
    {1105, kIT, "ぶいえすこーど", "VS Code"},
    {1014, kIT, "ぶいえむうぇあ", "VMware"},
    {1015, kIT, "ぶいえむうえあ", "VMware"},
    {1067, kIT, "ぶいでぃーあい", "VDI"},
    {1066, kIT, "ぶいぴーえぬ", "VPN"},
    {1030, kIT, "ぶいらん", "VLAN"},
    {1099, kIT, "ぷるりくえすと", "プルリクエスト"},
    {6013, kSports, "ぷろやきゅう", "プロ野球"},
    {6020, kSports, "ぺなるてぃーきっく", "ペナルティーキック"},
    {1072, kIT, "ぽーとばんごう", "ポート番号"},
    {4001, kNames, "まいくろそふと", "Microsoft"},
    {1003, kIT, "まいくろそふとさんろくご", "Microsoft 365"},
    {1005, kIT, "まいくろそふとすりーしっくすふぁいぶ", "Microsoft 365"},
    {1049, kIT, "まいくろそふとちーむず", "Microsoft Teams"},
    {7009, kGeneral, "まいるすとーん", "マイルストーン"},
    {3011, kChat, "またあした", "また明日"},
    {3010, kChat, "またあとで", "また後で"},
    {1075, kIT, "まっくあどれす", "MACアドレス"},
    {2026, kBusiness, "みつもりいらい", "見積依頼"},
    {4017, kNames, "みとまかおる", "三笘薫"},
    {1077, kIT, "むせんらん", "無線LAN"},
    {2018, kBusiness, "もうしあげます", "申し上げます"},
    {2017, kBusiness, "もうしわけございません", "申し訳ございません"},
    {1051, kIT, "もだんにんしょう", "モダン認証"},
    {1078, kIT, "ゆうせんらん", "有線LAN"},
    {1114, kIT, "ゆーてぃーえふえいと", "UTF-8"},
    {1115, kIT, "ゆーてぃーえふはち", "UTF-8"},
    {4008, kNames, "よこはまし", "横浜市"},
    {2010, kBusiness, "よろしくおねがいいたします", "よろしくお願いいたします"},
    {2011, kBusiness, "よろしくおねがいします", "よろしくお願いします"},
    {3001, kChat, "よろしくおねがいします", "よろしくお願いします！"},
    {1094, kIT, "らいせんすかんり", "ライセンス管理"},
    {5004, kWeb, "らいぶはいしん", "ライブ配信"},
    {1021, kIT, "らぷす", "LAPS"},
    {7003, kGeneral, "りすけじゅーる", "リスケジュール"},
    {5001, kWeb, "りぽすと", "リポスト"},
    {1219, kIT, "りもーとあくせすぶいぴーえぬ", "リモートアクセスVPN"},
    {3005, kChat, "りょうかいです", "了解です！"},
    {1220, kIT, "るーとかしょうめいしょ", "ルートCA証明書"},
    {6018, kSports, "ろすたいむ", "ロスタイム"},
    {1116, kIT, "わいふぁい", "Wi-Fi"},
    {1048, kIT, "わんどらいぶ", "OneDrive"},
    {1119, kIT, "わーくぐるーぷ", "ワークグループ"},
};

constexpr std::string_view kHeader = "REKEY-LEXICON-1\n";

template <typename T>
bool ReadNumber(std::string_view* data, T* value, char delimiter) {
  const auto end = data->data() + data->size();
  const auto parsed = std::from_chars(data->data(), end, *value);
  if (parsed.ec != std::errc() || parsed.ptr == end ||
      *parsed.ptr != delimiter) return false;
  data->remove_prefix(parsed.ptr - data->data() + 1);
  return true;
}

// Integrity check for accidental truncation, not authentication.
uint32_t Checksum(std::string_view body) {
  uint32_t h = 2166136261u;
  for (const unsigned char b : body) h = (h ^ b) * 16777619u;
  return h;
}

}  // namespace

std::span<const Term> Lexicon() { return kTerms; }

std::string_view FindRawTechnicalSpelling(std::string_view raw) {
  if (raw.size() < 4 || raw.size() > 32 ||
      raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") !=
          std::string_view::npos) return {};
  const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c; };
  const auto same = [&](std::string_view word) {
    return word.size() == raw.size() &&
           std::equal(raw.begin(), raw.end(), word.begin(),
                      [&](char a, char b) { return lower(a) == lower(b); });
  };
  std::string_view found;
  const auto offer = [&](std::string_view word) {
    if (!same(word)) return true;
    if (!found.empty() && found != word) return false;
    found = word;
    return true;
  };
  for (const auto& term : Lexicon()) {
    if (term.domain == kIT &&
        term.text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") ==
            std::string_view::npos &&
        !offer(term.text)) return {};
  }
  // Existing Japanese IT spellings in the catalog also have standard
  // plain English forms. Keep these exact; do not infer a new spelling.
  for (std::string_view word : {"snapshot", "backup", "firewall", "firmware", "subnet"}) {
    if (!offer(word)) return {};
  }
  return found;
}


namespace {
bool InteriorRawTechnicalTypo(std::string_view raw,std::string_view target) {
  if(raw.size()<6||raw.size()>32||
     raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")!=std::string_view::npos)
    return false;
  const auto lower=[](char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;};
  const auto same=[&](std::string_view a,std::string_view b){
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
      [&](char x,char y){return lower(x)==lower(y);});
  };
    if (target.size() < 6 || target.size() > 32 ||
        target.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") !=
            std::string_view::npos ||
        lower(raw.front()) != lower(target.front()) ||
        lower(raw.back()) != lower(target.back())) return false;
    if (raw.size() == target.size()) {
      for (size_t i = 1; i + 2 < raw.size(); ++i) {
        if (lower(raw[i]) != lower(raw[i+1]) &&
            lower(raw[i]) == lower(target[i+1]) &&
            lower(raw[i+1]) == lower(target[i]) &&
            same(raw.substr(0,i), target.substr(0,i)) &&
            same(raw.substr(i+2), target.substr(i+2))) return true;
      }
    } else if (raw.size() == target.size() + 1) {
      for (size_t i = 1; i + 1 < raw.size(); ++i) {
        if (((i >= 2 && lower(raw[i]) == lower(raw[i-1])) ||
             (i + 2 < raw.size() && lower(raw[i]) == lower(raw[i+1]))) &&
            same(raw.substr(0,i), target.substr(0,i)) &&
            same(raw.substr(i+1), target.substr(i))) return true;
      }
    } else if (raw.size() + 1 == target.size()) {
      for (size_t i = 1; i + 1 < target.size(); ++i) {
        if (same(raw.substr(0,i), target.substr(0,i)) &&
            same(raw.substr(i), target.substr(i+1))) return true;
      }
    }
    return false;
}
bool RawCaseEqual(std::string_view a,std::string_view b) {
  auto lower=[](char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;};
  return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
    [&](char x,char y){return lower(x)==lower(y);});
}
bool ExistingCatalogWord(std::string_view raw) {
  if(!FindRawTechnicalSpelling(raw).empty())return true;
  for(const auto& term:Lexicon()){
    if(RawCaseEqual(raw,term.text))return true;
    if(term.domain!=kIT)continue;
    std::string_view remaining=term.text;
    while(!remaining.empty()){
      const auto space=remaining.find(' ');
      if(RawCaseEqual(raw,remaining.substr(0,space)))return true;
      if(space==std::string_view::npos)break;
      remaining.remove_prefix(space+1);
    }
  }
  return false;
}
}  // namespace

std::string_view FindRawTechnicalTypo(std::string_view raw) {
  if (raw.size() < 6 || raw.size() > 32 ||
      raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") !=
          std::string_view::npos ||
      raw.find_first_of("abcdefghijklmnopqrstuvwxyz") == std::string_view::npos ||
      !FindRawTechnicalSpelling(raw).empty()) return {};
  const auto lower = [](char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
  };
  const auto same = [&](std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
        [&](char x, char y) { return lower(x) == lower(y); });
  };
  // Never change a complete known catalog spelling, even outside IT.
  for (const auto& term : Lexicon()) {
    if (same(raw, term.text)) return {};
  }
  const auto matches = [&](std::string_view target) { return InteriorRawTechnicalTypo(raw,target); };
  std::string_view found;
  const auto offer = [&](std::string_view target) {
    if (!matches(target)) return true;
    if (!found.empty() && found != target) {
      if (!same(found, target)) return false;
      // Canonical standalone catalog spelling wins over a case-only
      // difference from a compound label (e.g. Hyper Backup / backup).
      const auto canonical = FindRawTechnicalSpelling(target);
      if (canonical.empty()) return false;
      found = canonical;
    } else {
      found = target;
    }
    return true;
  };
  // A single alphabetic word in an existing multi-word IT catalog label
  // (e.g. Microsoft / Directory) is also a witnessed spelling. Do not
  // split hyphenated identifiers, numbers, punctuation or code tokens.
  for (const auto& term : Lexicon()) {
    if (term.domain != kIT) continue;
    std::string_view remaining = term.text;
    while (!remaining.empty()) {
      const auto space = remaining.find(' ');
      const auto word = remaining.substr(0, space);
      if (same(raw, word)) return {};
      if (!offer(word)) return {};
      if (space == std::string_view::npos) break;
      remaining.remove_prefix(space + 1);
    }
  }
  for (std::string_view word :
       {"snapshot", "backup", "firewall", "firmware", "subnet"}) {
    if (!offer(word)) return {};
  }
  return found;
}

PersonalRawTechnicalMatch FindPersonalRawTechnicalTypo(
    std::string_view raw,std::span<const PersonalRawTechnicalRule> rules) {
  if(rules.empty()||rules.size()>4096||raw.size()<6||raw.size()>32||
     raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")!=std::string_view::npos||
     raw.find_first_of("abcdefghijklmnopqrstuvwxyz")==std::string_view::npos||
     ExistingCatalogWord(raw))return {};
  const PersonalRawTechnicalRule* selected=nullptr;
  for(const auto& rule:rules) {
    if(RawCaseEqual(raw,rule.input))return {{},true};
    if(rule.managed||!InteriorRawTechnicalTypo(raw,rule.input))continue;
    // Do not infer a typo of arbitrary aliases, identifiers or code-like
    // preferred forms. Existing exact exception behavior remains untouched.
    if(!rule.enabled||rule.input.size()<6||rule.input.size()>32||
       rule.input.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string_view::npos||
       !RawCaseEqual(rule.input,rule.preferred)||
       rule.preferred.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")!=std::string_view::npos||
       selected)return {{},true};
    selected=&rule;
  }
  if(!selected)return {};
  size_t owners=0;
  for(const auto& rule:rules)
    if(RawCaseEqual(rule.input,selected->input))++owners;
  if(owners!=1)return {{},true};
  return {selected->preferred,false};
}

std::span<const Term> FindTerms(std::string_view reading) {
  if (reading.empty() || reading.size() > 96) return {};
  auto terms = Lexicon();
  const auto first = std::lower_bound(
      terms.begin(), terms.end(), reading,
      [](const Term& entry, std::string_view key) { return entry.key < key; });
  auto last = first;
  while (last != terms.end() && last->key == reading) ++last;
  return {first, last};
}

std::span<const Term> FindTermPrefixes(std::string_view reading) {
  if (reading.size() < 12 || reading.size() > 96 || reading.size() % 3) return {};
  auto terms = Lexicon();
  const auto first = std::upper_bound(
      terms.begin(), terms.end(), reading,
      [](std::string_view key, const Term& entry) { return key < entry.key; });
  auto last = first;
  while (last != terms.end() && last->key.starts_with(reading)) ++last;
  return {first, last};
}

const Term* FindTerm(uint16_t id) {
  for (const auto& term : kTerms) {
    if (id == term.id) return &term;
  }
  return nullptr;
}

std::string_view TermLabel(Domain domain) {
  switch (domain) {
    case kIT: return "Rekey IT";
    case kBusiness: return "Rekey ビジネス";
    case kChat: return "Rekey 会話";
    case kNames: return "Rekey 固有名詞";
    case kWeb: return "Rekey ネット";
    case kSports: return "Rekey スポーツ";
    case kGeneral: return "Rekey 表記";
  }
  return {};
}

size_t InsertionRank(const Term& term, uint32_t style, int count) {
  if (term.domain == kNames) return 6;
  const bool preferred =
      ((style == 4 || style == 5) && term.domain == kIT) ||
      ((style == 1 || style == 3) && term.domain == kBusiness) ||
      (style == 2 && (term.domain == kChat || term.domain == kWeb));
  // Short ambiguous readings ("なす" / NAS) are particularly easy to
  // over-promote. Prefer explicit confirmation over domain inference.
  const bool ambiguous = term.key.size() <= 9;
  if (count >= 3) return 1;
  if (preferred && !ambiguous) return 1;
  if (count > 0) return 2;
  if (ambiguous || term.domain == kChat) return 5;
  return term.domain == kIT ? 2 : 3;
}

std::string EncodeCounts(const Counts& counts) {
  std::string result(kHeader);
  for (const auto& [key, count] : counts) {
    result += std::to_string(key.first) + "\t" + std::to_string(key.second) +
              "\t" + std::to_string(count) + "\n";
  }
  return result + "#" + std::to_string(Checksum(result)) + "\n";
}

std::optional<Counts> DecodeCounts(std::string_view bytes) {
  if (bytes.size() > kMaxSnapshotBytes || !bytes.starts_with(kHeader))
    return std::nullopt;
  auto rest = bytes.substr(kHeader.size());
  Counts result;
  while (!rest.empty() && rest.front() != '#') {
    uint64_t scope;
    uint16_t id;
    uint16_t count;
    if (result.size() >= kMaxSelections ||
        !ReadNumber(&rest, &scope, '\t') || !ReadNumber(&rest, &id, '\t') ||
        !ReadNumber(&rest, &count, '\n') || count == 0 || count > 255)
      return std::nullopt;
    const auto* term = FindTerm(id);
    if (!term || !term->learnable() ||
        !result.emplace(Selection{scope, id}, count).second)
      return std::nullopt;
  }
  // Reject duplicates, truncation, non-canonical order and trailing data.
  if (EncodeCounts(result) != bytes) return std::nullopt;
  return result;
}

int SelectionHistory::Count(Selection key) const {
  const auto it = counts_.find(key);
  return it == counts_.end() ? 0 : it->second;
}

bool SelectionHistory::Learn(Selection key, uint64_t undo_id) {
  const auto* term = FindTerm(key.second);
  if (!term || !term->learnable() || !undo_id || Count(key) >= 255 ||
      (counts_.size() == kMaxSelections && !counts_.contains(key)))
    return false;
  // Do not silently evict another term or unboundedly retain undo metadata.
  for (const auto& undo : undo_) {
    if (undo.first == undo_id) return false;
  }
  if (undo_.size() >= 64) undo_.pop_front();
  undo_.emplace_back(undo_id, key);
  ++counts_[key];
  return true;
}

bool SelectionHistory::FinishUndo(uint64_t undo_id, bool undo) {
  for (auto i = undo_.begin(); i != undo_.end(); ++i) {
    if (i->first != undo_id) continue;
    const Selection key = i->second;
    undo_.erase(i);
    if (!undo) return false;
    auto row = counts_.find(key);
    if (row == counts_.end()) return false;
    if (--row->second == 0) counts_.erase(row);
    return true;
  }
  return false;
}

void SelectionHistory::Reset(Counts counts) {
  counts_ = std::move(counts);
  undo_.clear();
}

}  // namespace mozc::rekey
