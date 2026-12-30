// Copyright 2026 Rekey contributors. See LICENSE.
#include "rewriter/rekey_lexicon.h"

#include <algorithm>
#include <charconv>
#include <set>

namespace mozc::rekey {
namespace {

// Original, hand-authored readings and surfaces (see docs/rekey-lexicon.ja.md).
// Keep sorted by UTF-8 reading. Preserve IDs when inserting new entries.
constexpr Term kTerms[] = {
    {1230, kIT, "あいえすしーえすあい", "iSCSI"},
    {1304, kIT, "あいしーえむぴー", "ICMP"},
    {1314, kIT, "あいすかじー", "iSCSI"},
    {1102, kIT, "あいでぃーいー", "IDE"},
    {1074, kIT, "あいぴーあどれす", "IPアドレス"},
    {1032, kIT, "あいぴーせく", "IPsec"},
    {1031, kIT, "あいぴーせっく", "IPsec"},
    {1229, kIT, "あいぴーぶいしっくす", "IPv6"},
    {1228, kIT, "あいぴーぶいふぉー", "IPv4"},
    {1050, kIT, "あうとるっく", "Outlook"},
    {1001, kIT, "あくてぃぶでぃれくとり", "Active Directory"},
    {1002, kIT, "あくてぃぶでぃれくとりー", "Active Directory"},
    {1222, kIT, "あくてぃぶばっくあっぷふぉーびじねす", "Active Backup for Business"},
    {1045, kIT, "あじゅーる", "Azure"},
    {1044, kIT, "あずーる", "Azure"},
    {4003, kNames, "あっぷる", "Apple"},
    {1221, kIT, "あっぷろっかー", "AppLocker"},
    {6019, kSports, "あでぃしょなるたいむ", "アディショナルタイム"},
    {3012, kChat, "あとでみます", "あとで見ます"},
    {1200, kIT, "あどれすおぶじぇくと", "アドレスオブジェクト"},
    {7002, kGeneral, "あぽいんとめんと", "アポイントメント"},
    {4004, kNames, "あまぞん", "Amazon"},
    {3007, kChat, "ありがとう", "ありがとう！"},
    {3008, kChat, "ありがとうございます", "ありがとうございます！"},
    {1223, kIT, "あーるえーあいでぃー", "RAID"},
    {1227, kIT, "あーるてぃーおー", "RTO"},
    {1225, kIT, "あーるでぃーぴー", "RDP"},
    {1226, kIT, "あーるぴーおー", "RPO"},
    {1201, kIT, "いけーぶいつー", "IKEv2"},
    {4016, kNames, "いちろー", "イチロー"},
    {2004, kBusiness, "いつもおせわになっております", "いつもお世話になっております"},
    {1118, kIT, "いべんとびゅーあー", "イベント ビューアー"},
    {1019, kIT, "いんちゅーん", "Intune"},
    {1020, kIT, "いんてゅーん", "Intune"},
    {1232, kIT, "いんでっくすさーびす", "インデックスサービス"},
    {1231, kIT, "いーえすえっくすあい", "ESXi"},
    {1117, kIT, "うぃんどうずあっぷでーと", "Windows Update"},
    {1235, kIT, "うぃんどうずあっぷでーとえーじぇんと", "Windows Update Agent"},
    {1202, kIT, "うぃんどうずあっぷでーとふぉーびじねす", "Windows Update for Business"},
    {1236, kIT, "うぃんどうずいんすとーらー", "Windows Installer"},
    {1233, kIT, "うぃんどうずおーとぱいろっと", "Windows Autopilot"},
    {1010, kIT, "うぃんどうずさーば", "Windows Server"},
    {1009, kIT, "うぃんどうずさーばー", "Windows Server"},
    {1237, kIT, "うぃんどうずたすくすけじゅーらー", "Windows タスク スケジューラ"},
    {1234, kIT, "うぃんどうずでぃふぇんだーふぁいあうぉーる", "Windows Defender Firewall"},
    {1023, kIT, "うぃんどうずらぷす", "Windows LAPS"},
    {1011, kIT, "ういんどうずさーばー", "Windows Server"},
    {2024, kBusiness, "えいきょうはんい", "影響範囲"},
    {1305, kIT, "えいちてぃーてぃーぴー", "HTTP"},
    {1306, kIT, "えいちてぃーてぃーぴーえす", "HTTPS"},
    {1076, kIT, "えすえすあいでぃー", "SSID"},
    {1240, kIT, "えすえすえいち", "SSH"},
    {1057, kIT, "えすえすえる", "SSL"},
    {1203, kIT, "えすえすえるぶいぴーえぬ", "SSL-VPN"},
    {1055, kIT, "えすえすおー", "SSO"},
    {1029, kIT, "えすえぬえむぴー", "SNMP"},
    {1241, kIT, "えすえふてぃーぴー", "SFTP"},
    {1204, kIT, "えすえむびー", "SMB"},
    {1242, kIT, "えすえむびーすりー", "SMB3"},
    {1103, kIT, "えすきゅーえる", "SQL"},
    {1243, kIT, "えすきゅーえるさーばー", "SQL Server"},
    {1244, kIT, "えすきゅーえるさーばーまねじめんとすたじお", "SQL Server Management Studio"},
    {1246, kIT, "えぬえふえす", "NFS"},
    {1036, kIT, "えぬえーえす", "NAS"},
    {1245, kIT, "えぬてぃーえふえす", "NTFS"},
    {1247, kIT, "えぬてぃーぴー", "NTP"},
    {1248, kIT, "えむえすあい", "MSI"},
    {1053, kIT, "えむえふえー", "MFA"},
    {1004, kIT, "えむさんろくご", "Microsoft 365"},
    {1022, kIT, "えるえーぴーえす", "LAPS"},
    {1069, kIT, "えるすりーすいっち", "L3スイッチ"},
    {1249, kIT, "えるだっぷ", "LDAP"},
    {1250, kIT, "えるだっぷえす", "LDAPS"},
    {1068, kIT, "えるつーすいっち", "L2スイッチ"},
    {1046, kIT, "えんとらあいでぃー", "Entra ID"},
    {1303, kIT, "えーしーえる", "ACL"},
    {1239, kIT, "えーでぃーしーえす", "AD CS"},
    {1238, kIT, "えーでぃーでぃーえす", "AD DS"},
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
    {1253, kIT, "おらま", "Ollama"},
    {2016, kBusiness, "おわびもうしあげます", "お詫び申し上げます"},
    {1312, kIT, "おんえぬえぬえっくすらんたいむ", "ONNX Runtime"},
    {1056, kIT, "おーおーす", "OAuth"},
    {1251, kIT, "おーぷんえすえすえる", "OpenSSL"},
    {1252, kIT, "おーぷんえーあい", "OpenAI"},
    {1318, kIT, "おーらま", "Ollama"},
    {1205, kIT, "かいふくきー", "回復キー"},
    {3004, kChat, "かくにんします", "確認します！"},
    {6027, kSports, "かちてん", "勝ち点"},
    {1206, kIT, "かんさろぐ", "監査ログ"},
    {1088, kIT, "かんりしゃけんげん", "管理者権限"},
    {1254, kIT, "かーべろす", "Kerberos"},
    {5007, kWeb, "がぞうせいせい", "画像生成"},
    {7005, kGeneral, "がばなんす", "ガバナンス"},
    {1208, kIT, "きほんいめーじ", "基本イメージ"},
    {1090, kIT, "きょうゆうふぉるだ", "共有フォルダ"},
    {1089, kIT, "きょうゆうふぉるだー", "共有フォルダー"},
    {1082, kIT, "きりわけ", "切り分け"},
    {1207, kIT, "きーろーてーしょん", "キーローテーション"},
    {1255, kIT, "ぎがびっといーさねっと", "ギガビットイーサネット"},
    {2027, kBusiness, "ぎじろく", "議事録"},
    {1026, kIT, "ぎっとはっぶ", "GitHub"},
    {1025, kIT, "ぎっとはぶ", "GitHub"},
    {1027, kIT, "ぎっとはぶあくしょんず", "GitHub Actions"},
    {6002, kSports, "ぎゃくてんまんるいほんるいだ", "逆転満塁本塁打"},
    {1040, kIT, "ぐるーぷぽりしー", "グループポリシー"},
    {1256, kIT, "ぐるーぷぽりしーかんり", "グループポリシーの管理"},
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
    {1307, kIT, "さむる", "SAML"},
    {6001, kSports, "さよならほんるいだ", "サヨナラ本塁打"},
    {1059, kIT, "さーばーしょうめいしょ", "サーバー証明書"},
    {1047, kIT, "しぇあぽいんと", "SharePoint"},
    {1081, kIT, "しかつかんし", "死活監視"},
    {1258, kIT, "しすろぐ", "Syslog"},
    {1037, kIT, "しのろじー", "Synology"},
    {1309, kIT, "しのろじーすなっぷしょっとれぷりけーしょん", "Synology Snapshot Replication"},
    {1259, kIT, "しのろじーどらいぶ", "Synology Drive"},
    {1260, kIT, "しのろじーどらいぶさーばー", "Synology Drive Server"},
    {1039, kIT, "しのろじーはいぱーばっくあっぷ", "Synology Hyper Backup"},
    {6005, kSports, "しゅいだしゃ", "首位打者"},
    {2020, kBusiness, "しゅうちいらい", "周知依頼"},
    {1261, kIT, "しゅうふくいんすとーる", "修復インストール"},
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
    {1257, kIT, "しーあいでぃーあーる", "CIDR"},
    {1111, kIT, "しーしゃーぷ", "C#"},
    {1112, kIT, "しーぷらすぷらす", "C++"},
    {1263, kIT, "じぇいそん", "JSON"},
    {6014, kSports, "じぇいりーぐ", "Jリーグ"},
    {5005, kWeb, "じぇねれーてぃぶえーあい", "ジェネレーティブAI"},
    {6015, kSports, "じぇーりーぐ", "Jリーグ"},
    {6026, kSports, "じどうしょうかく", "自動昇格"},
    {1108, kIT, "じゃばすくりぷと", "JavaScript"},
    {1087, kIT, "じょうしす", "情シス"},
    {1086, kIT, "じょうほうしすてむぶ", "情報システム部"},
    {1262, kIT, "じーじーゆーえふ", "GGUF"},
    {1210, kIT, "じーぴーえむしー", "GPMC"},
    {1043, kIT, "じーぴーおー", "GPO"},
    {1264, kIT, "すかいしー", "SKYSEA"},
    {1311, kIT, "すかいしーくらいあんとびゅう", "SKYSEA Client View"},
    {1265, kIT, "すかいしーくらいあんとびゅー", "SKYSEA Client View"},
    {7001, kGeneral, "すけじゅーる", "スケジュール"},
    {1211, kIT, "すてーじんぐ", "ステージング"},
    {5008, kWeb, "すとりーみんぐ", "ストリーミング"},
    {1092, kIT, "すなっぷしょっと", "スナップショット"},
    {1266, kIT, "すなっぷしょっとれぷりけーしょん", "Snapshot Replication"},
    {1268, kIT, "せいごうせいちぇっく", "整合性チェック"},
    {5006, kWeb, "せいせいえーあい", "生成AI"},
    {7006, kGeneral, "せきゅりてぃー", "セキュリティー"},
    {7007, kGeneral, "せきゅりてぃー", "セキュリティ"},
    {1267, kIT, "せくたーさいず", "セクターサイズ"},
    {1079, kIT, "せつぞくもと", "接続元"},
    {4010, kNames, "せんだいし", "仙台市"},
    {6006, kSports, "せーぶおう", "セーブ王"},
    {1096, kIT, "ぜいじゃくせい", "脆弱性"},
    {2031, kBusiness, "そうふさき", "送付先"},
    {1269, kIT, "そふとうぇあはいふ", "ソフトウェア配布"},
    {2022, kBusiness, "たいおうかんりょう", "対応完了"},
    {4014, kNames, "たいちゅうし", "臺中市"},
    {5011, kWeb, "たいぱ", "タイパ"},
    {1107, kIT, "たいぷすくりぷと", "TypeScript"},
    {4013, kNames, "たいぺいし", "臺北市"},
    {7008, kGeneral, "たいむらいん", "タイムライン"},
    {3009, kChat, "たすかります", "助かります！"},
    {1270, kIT, "たすくすけじゅーらー", "タスク スケジューラ"},
    {1052, kIT, "たようそにんしょう", "多要素認証"},
    {6003, kSports, "だてんおう", "打点王"},
    {1018, kIT, "だぶりゅーえすゆーえす", "WSUS"},
    {1016, kIT, "だぶりゅーさす", "WSUS"},
    {1017, kIT, "だぶるさす", "WSUS"},
    {1028, kIT, "ちゃっとじーぴーてぃー", "ChatGPT"},
    {1271, kIT, "ちゅうかんしょうめいしょ", "中間証明書"},
    {7010, kGeneral, "ちーむびるでぃんぐ", "チームビルディング"},
    {1058, kIT, "てぃーえるえす", "TLS"},
    {1272, kIT, "てぃーしーぴー", "TCP"},
    {1085, kIT, "ていきめんてなんす", "定期メンテナンス"},
    {1275, kIT, "でぃすくぱーと", "DiskPart"},
    {1034, kIT, "でぃーえいちしーぴー", "DHCP"},
    {1273, kIT, "でぃーえすえむ", "DSM"},
    {1033, kIT, "でぃーえぬえす", "DNS"},
    {1274, kIT, "でぃーえぬえすまねーじゃー", "DNS Manager"},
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
    {1276, kIT, "にゅーたにくす", "Nutanix"},
    {1277, kIT, "にゅーたにくすえーえいちぶい", "Nutanix AHV"},
    {1278, kIT, "にゅーたにくすぷりずむ", "Nutanix Prism"},
    {1308, kIT, "にゅーたにっくす", "Nutanix"},
    {1062, kIT, "にんしょうきょく", "認証局"},
    {1038, kIT, "はいぱーばっくあっぷ", "Hyper Backup"},
    {1214, kIT, "はいぱーばっくあっぷぼーると", "Hyper Backup Vault"},
    {1013, kIT, "はいぱーぶぃ", "Hyper-V"},
    {1012, kIT, "はいぱーぶい", "Hyper-V"},
    {1279, kIT, "はいぱーぶいまねーじゃー", "Hyper-V Manager"},
    {5002, kWeb, "はっしゅたぐ", "ハッシュタグ"},
    {6016, kSports, "はっととりっく", "ハットトリック"},
    {1315, kIT, "ばたーえふえす", "Btrfs"},
    {1091, kIT, "ばっくあっぷ", "バックアップ"},
    {1280, kIT, "ばっくあっぷりぽじとり", "バックアップリポジトリ"},
    {1100, kIT, "ばーじょんかんり", "バージョン管理"},
    {1109, kIT, "ぱいそん", "Python"},
    {1097, kIT, "ぱっちてきよう", "パッチ適用"},
    {1024, kIT, "ぱわーしぇる", "PowerShell"},
    {1060, kIT, "ひみつかぎ", "秘密鍵"},
    {1106, kIT, "びじゅあるすたじおこーど", "Visual Studio Code"},
    {1215, kIT, "びっとろっかー", "BitLocker"},
    {1281, kIT, "びーとりーえふえす", "Btrfs"},
    {1064, kIT, "ふぁいあうぉーる", "ファイアウォール"},
    {1065, kIT, "ふぁいあうおーる", "ファイアウォール"},
    {1282, kIT, "ふぁいるすてーしょん", "File Station"},
    {1095, kIT, "ふぁーむうぇあ", "ファームウェア"},
    {1217, kIT, "ふぉるてぃおーえす", "FortiOS"},
    {1310, kIT, "ふぉるてぃくらいあんと", "FortiClient"},
    {1285, kIT, "ふぉーてぃあならいざー", "FortiAnalyzer"},
    {1287, kIT, "ふぉーてぃえーぴー", "FortiAP"},
    {1216, kIT, "ふぉーてぃおーえす", "FortiOS"},
    {1288, kIT, "ふぉーてぃがーど", "FortiGuard"},
    {1283, kIT, "ふぉーてぃくらいあんと", "FortiClient"},
    {1007, kIT, "ふぉーてぃげーと", "FortiGate"},
    {1286, kIT, "ふぉーてぃすいっち", "FortiSwitch"},
    {1289, kIT, "ふぉーてぃとーくん", "FortiToken"},
    {1008, kIT, "ふぉーてぃねっと", "Fortinet"},
    {1284, kIT, "ふぉーてぃまねーじゃー", "FortiManager"},
    {4012, kNames, "ふくおかし", "福岡市"},
    {1218, kIT, "ふくげんぽいんと", "復元ポイント"},
    {1105, kIT, "ぶいえすこーど", "VS Code"},
    {1014, kIT, "ぶいえむうぇあ", "VMware"},
    {1290, kIT, "ぶいえむうぇあぶいすふぃあ", "VMware vSphere"},
    {1015, kIT, "ぶいえむうえあ", "VMware"},
    {1067, kIT, "ぶいでぃーあい", "VDI"},
    {1066, kIT, "ぶいぴーえぬ", "VPN"},
    {1030, kIT, "ぶいらん", "VLAN"},
    {1099, kIT, "ぷるりくえすと", "プルリクエスト"},
    {6013, kSports, "ぷろやきゅう", "プロ野球"},
    {1291, kIT, "へんげ", "HENNGE"},
    {1292, kIT, "へんげわん", "HENNGE One"},
    {6020, kSports, "ぺなるてぃーきっく", "ペナルティーキック"},
    {1072, kIT, "ぽーとばんごう", "ポート番号"},
    {4001, kNames, "まいくろそふと", "Microsoft"},
    {1293, kIT, "まいくろそふとあっぷでーとかたろぐ", "Microsoft Update Catalog"},
    {1298, kIT, "まいくろそふといんちゅーん", "Microsoft Intune"},
    {1294, kIT, "まいくろそふとえんとらあいでぃー", "Microsoft Entra ID"},
    {1295, kIT, "まいくろそふとえんとらこねくと", "Microsoft Entra Connect"},
    {1003, kIT, "まいくろそふとさんろくご", "Microsoft 365"},
    {1296, kIT, "まいくろそふとすとあ", "Microsoft Store"},
    {1005, kIT, "まいくろそふとすりーしっくすふぁいぶ", "Microsoft 365"},
    {1049, kIT, "まいくろそふとちーむず", "Microsoft Teams"},
    {1297, kIT, "まいくろそふとでぃふぇんだー", "Microsoft Defender"},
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
    {1299, kIT, "ゆーでぃーぴー", "UDP"},
    {4008, kNames, "よこはまし", "横浜市"},
    {2010, kBusiness, "よろしくおねがいいたします", "よろしくお願いいたします"},
    {2011, kBusiness, "よろしくおねがいします", "よろしくお願いします"},
    {3001, kChat, "よろしくおねがいします", "よろしくお願いします！"},
    {1094, kIT, "らいせんすかんり", "ライセンス管理"},
    {5004, kWeb, "らいぶはいしん", "ライブ配信"},
    {1317, kIT, "らでぃあす", "RADIUS"},
    {1224, kIT, "らでぃうす", "RADIUS"},
    {1021, kIT, "らぷす", "LAPS"},
    {7003, kGeneral, "りすけじゅーる", "リスケジュール"},
    {5001, kWeb, "りぽすと", "リポスト"},
    {1219, kIT, "りもーとあくせすぶいぴーえぬ", "リモートアクセスVPN"},
    {3005, kChat, "りょうかいです", "了解です！"},
    {1316, kIT, "りーふす", "ReFS"},
    {1220, kIT, "るーとかしょうめいしょ", "ルートCA証明書"},
    {1313, kIT, "れいどこうせい", "RAID構成"},
    {1300, kIT, "れふす", "ReFS"},
    {6018, kSports, "ろすたいむ", "ロスタイム"},
    {1301, kIT, "ろぼこぴー", "Robocopy"},
    {1116, kIT, "わいふぁい", "Wi-Fi"},
    {1302, kIT, "わいやーしゃーく", "Wireshark"},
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

std::string_view FindRawTechnicalCompound(std::string_view raw) {
  if(raw.size()<6||raw.size()>32||
     raw.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")!=raw.npos||
     !FindRawTechnicalSpelling(raw).empty())return {};
  const auto lower=[](char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;};
  std::string_view found;
  for(const auto& term:Lexicon()){
    const auto label=term.text;
    // An already complete spelling in any catalog domain has precedence.
    if(label.size()==raw.size()&&std::equal(label.begin(),label.end(),raw.begin(),
       [&](char a,char b){return lower(a)==lower(b);}))return {};
    if(label.find(' ')==label.npos||label.size()>40||
       label.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz ")!=label.npos)continue;
    size_t at=0,words=1,letters=0,longest=0;bool equal=true;
    for(char ch:label){
      if(ch==' '){
        // Only conventional multi-word labels. No empty words or one-letter
        // fragments, and never infer punctuation, digits or an abbreviation.
        if(letters<2){equal=false;break;}
        longest=std::max(longest,letters);letters=0;++words;continue;
      }
      if(at>=raw.size()||lower(ch)!=lower(raw[at++])){equal=false;break;}
      ++letters;
    }
    if(!equal||at!=raw.size()||letters<2||words<2||std::max(longest,letters)<4)continue;
    if(term.domain!=kIT||(!found.empty()&&found!=label))return {};
    found=label;
  }
  return found;
}


namespace {
// The three physical QWERTY letter rows, in quarter-key units. Only
// neighboring letters are accepted (not arbitrary substitutions); accents,
// punctuation, digits and modifiers never enter this path.
bool AdjacentLatinKey(char a,char b) {
  if(a==b)return false;
  constexpr std::string_view rows[]={"qwertyuiop","asdfghjkl","zxcvbnm"};
  constexpr int offsets[]={0,1,3};
  int ar=-1,br=-1,ax=0,bx=0;
  for(int row=0;row<3;++row){
    auto i=rows[row].find(a);if(i!=rows[row].npos){ar=row;ax=4*static_cast<int>(i)+offsets[row];}
    auto j=rows[row].find(b);if(j!=rows[row].npos){br=row;bx=4*static_cast<int>(j)+offsets[row];}
  }
  if(ar<0||br<0)return false;
  const int dy=ar>br?ar-br:br-ar,dx=ax>bx?ax-bx:bx-ax;
  return dy==0?dx==4:dy==1&&dx<=4;
}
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
      // One accidental adjacent physical key, interior only and at
      // least seven letters. Keep both endpoints and every other letter.
      if(raw.size()>=7){
        size_t i=1;while(i+1<raw.size()&&lower(raw[i])==lower(target[i]))++i;
        if(i+1<raw.size()&&AdjacentLatinKey(lower(raw[i]),lower(target[i]))&&
           same(raw.substr(i+1),target.substr(i+1)))return true;
      }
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
  if(!FindRawTechnicalSpelling(raw).empty()||!FindRawTechnicalCompound(raw).empty())return true;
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
      (!FindRawTechnicalSpelling(raw).empty()||!FindRawTechnicalCompound(raw).empty())) return {};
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

namespace {
bool AllDigits(std::string_view s,size_t lo,size_t hi) {
  return s.size()>=lo&&s.size()<=hi&&
      std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';});
}
bool DecimalBound(std::string_view s,unsigned max) {
  if(!AllDigits(s,1,3)||(s.size()>1&&s.front()=='0'))return false;
  unsigned value=0;
  const auto r=std::from_chars(s.data(),s.data()+s.size(),value);
  return r.ec==std::errc()&&r.ptr==s.data()+s.size()&&value<=max;
}
// A whole, explicitly typed decimal capacity or transfer-rate notation.
// The suffix determines recognition only: preserve its actual case because
// B/b and decimal/binary prefixes are value-bearing, never infer a unit.
bool ExactTechnicalQuantity(std::string_view raw,std::string_view lower) {
  const auto at=raw.find_first_not_of("0123456789.");
  if(at==raw.npos||at==0)return false;
  const auto number=raw.substr(0,at);
  const auto dot=number.find('.');
  if(dot==number.npos){
    if(!AllDigits(number,1,16))return false;
  }else if(!AllDigits(number.substr(0,dot),1,16)||
           !AllDigits(number.substr(dot+1),1,8))return false;
  auto unit=lower.substr(at);
  bool rate=false;
  if(unit.ends_with("/s")){unit.remove_suffix(2);rate=true;}
  else if(unit.ends_with("ps")){unit.remove_suffix(2);rate=true;}
  // Single-letter b is too ambiguous in ordinary text, except explicitly
  // marked per-second units. Recognize decimal/binary storage prefixes
  // without normalizing them or assigning a conversion factor.
  if(unit=="b")return rate;
  constexpr std::string_view prefixes[]={"kb","mb","gb","tb","pb","eb",
      "kib","mib","gib","tib","pib","eib"};
  return std::find(std::begin(prefixes),std::end(prefixes),unit)!=std::end(prefixes);
}
bool ExactIPv4(std::string_view s) {
  for(int i=0;i<4;++i){
    const auto dot=s.find('.');
    if((i==3)!=(dot==s.npos)||!DecimalBound(s.substr(0,dot),255))return false;
    if(dot!=s.npos)s.remove_prefix(dot+1);
  }
  return true;
}
bool HexChars(std::string_view s,size_t lo,size_t hi) {
  return s.size()>=lo&&s.size()<=hi&&std::all_of(s.begin(),s.end(),[](char c){
    return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');});
}
// Windows identifiers and hexadecimal codes are exact physical spellings,
 // not inferred or canonicalized. Do not interpret their meaning.
bool ExactGuid(std::string_view s) {
  if(s.size()!=36)return false;
  for(const auto pos:{8u,13u,18u,23u})if(s[pos]!='-')return false;
  return HexChars(s.substr(0,8),8,8)&&HexChars(s.substr(9,4),4,4)&&
      HexChars(s.substr(14,4),4,4)&&HexChars(s.substr(19,4),4,4)&&
      HexChars(s.substr(24),12,12);
}
bool ExactUnsignedDecimal(std::string_view s,uint64_t bound) {
  if(!AllDigits(s,1,15))return false;
  uint64_t value=0;
  const auto result=std::from_chars(s.data(),s.data()+s.size(),value);
  return result.ec==std::errc()&&result.ptr==s.data()+s.size()&&value<=bound;
}
bool ExactWindowsSid(std::string_view raw,std::string_view lower) {
  if(!lower.starts_with("s-1-"))return false;
  auto fields=raw.substr(4);
  auto dash=fields.find('-');
  if(dash==fields.npos||!ExactUnsignedDecimal(fields.substr(0,dash),0xffffffffffffULL))return false;
  fields.remove_prefix(dash+1);
  size_t count=0;
  while(true){
    dash=fields.find('-');
    if(++count>15||!ExactUnsignedDecimal(fields.substr(0,dash),0xffffffffULL))return false;
    if(dash==fields.npos)return true;
    fields.remove_prefix(dash+1);
  }
}
// Entire log timestamp with explicit time-zone witness. No normalization,
 // calendar inference, local-zone assumption or separator repair.
bool ExactLogTimestamp(std::string_view raw) {
  if(raw.size()<20||raw[4]!='-'||raw[7]!='-'||
      (raw[10]!='T'&&raw[10]!='t')||raw[13]!=':'||raw[16]!=':')return false;
  auto part=[](std::string_view text,size_t n)->int{
    if(!AllDigits(text,n,n))return -1;
    int value=0;
    const auto r=std::from_chars(text.data(),text.data()+text.size(),value);
    return r.ec==std::errc()&&r.ptr==text.data()+text.size()?value:-1;
  };
  const int year=part(raw.substr(0,4),4),month=part(raw.substr(5,2),2),day=part(raw.substr(8,2),2);
  const int hour=part(raw.substr(11,2),2),minute=part(raw.substr(14,2),2),second=part(raw.substr(17,2),2);
  if(year<1||month<1||month>12||day<1||hour<0||hour>23||minute<0||minute>59||second<0||second>59)return false;
  constexpr int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
  const bool leap=year%4==0&&(year%100!=0||year%400==0);
  if(day>days[month-1]+(month==2&&leap?1:0))return false;
  size_t at=19;
  if(raw[at]=='.'){
    const size_t first=++at;
    while(at<raw.size()&&raw[at]>='0'&&raw[at]<='9')++at;
    if(at-first<1||at-first>9)return false;
  }
  if(at>=raw.size())return false;
  const auto zone=raw.substr(at);
  if(zone=="Z"||zone=="z")return true;
  if(zone.size()!=6||(zone[0]!='+'&&zone[0]!='-')||zone[3]!=':')return false;
  const int zh=part(zone.substr(1,2),2),zm=part(zone.substr(4,2),2);
  return zh>=0&&zh<=14&&zm>=0&&zm<=59&&(zh<14||zm==0);
}
bool ExactMAC(std::string_view s) {
  if(s.size()!=17||(s[2]!=':'&&s[2]!='-'))return false;
  for(size_t i=0;i<6;++i){
    if(!HexChars(s.substr(3*i,2),2,2))return false;
    if(i<5&&s[3*i+2]!=s[2])return false;
  }
  return true;
}
// Count explicit IPv6 groups; embedded IPv4 consumes two final groups.
std::optional<unsigned> IPv6GroupCount(std::string_view s,bool allow_v4) {
  if(s.empty())return 0;
  unsigned count=0;
  while(true){
    const auto colon=s.find(':');const auto part=s.substr(0,colon);
    if(part.find('.')!=part.npos){
      if(!allow_v4||colon!=s.npos||!ExactIPv4(part))return std::nullopt;
      count+=2;
    }else{
      if(!HexChars(part,1,4))return std::nullopt;
      ++count;
    }
    if(count>8)return std::nullopt;
    if(colon==s.npos)break;
    s.remove_prefix(colon+1);if(s.empty())return std::nullopt;
  }
  return count;
}
bool ExactIPv6(std::string_view s) {
  if(s.find(':')==s.npos)return false;
  const auto at=s.find("::");
  if(at==s.npos){auto n=IPv6GroupCount(s,true);return n&&*n==8;}
  if(s.find("::",at+2)!=s.npos)return false;
  const auto left=IPv6GroupCount(s.substr(0,at),false),right=IPv6GroupCount(s.substr(at+2),true);
  return left&&right&&*left+*right<8;
}
// A numeric endpoint is distinct from an IP address. For IPv6, require
// explicit brackets before a port; never invent an endpoint from a bare
// IPv6 address. Retain physical case, brackets, digits and zero padding.
std::optional<unsigned> ExactPort(std::string_view s) {
  if(!AllDigits(s,1,5))return {};
  unsigned port=0;
  const auto r=std::from_chars(s.data(),s.data()+s.size(),port);
  if(r.ec!=std::errc()||r.ptr!=s.data()+s.size()||port==0||port>65535)return {};
  return port;
}
bool ExactEndpoint(std::string_view s) {
  if(s.starts_with('[')){
    const auto close=s.find(']');
    if(close==s.npos||close<2||close+2>=s.size()||s[close+1]!=':')return false;
    return ExactIPv6(s.substr(1,close-1))&&ExactPort(s.substr(close+2)).has_value();
  }
  const auto colon=s.find(':');
  return colon!=s.npos&&s.find(':',colon+1)==s.npos&&
         ExactIPv4(s.substr(0,colon))&&ExactPort(s.substr(colon+1)).has_value();
}
// Restore only explicitly typed, complete ASCII Windows paths; this is
// a literal spelling candidate, never a filesystem or registry operation.
// Reject ambiguous relative paths, special device namespaces, traversal,
// shell syntax, credentials, and unfinished separators.
bool ExactWindowsPath(std::string_view s) {
  const auto ascii=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');};
  const auto host=[&](std::string_view v){
    if(v.empty()||v.size()>63)return false;
    if(v.find('.')!=v.npos&&v.find_first_not_of("0123456789.")==v.npos)return ExactIPv4(v);
    while(!v.empty()){
      const auto dot=v.find('.');
      const auto label=v.substr(0,dot);
      if(label.empty()||!ascii(label.front())||!ascii(label.back())||
          !std::all_of(label.begin(),label.end(),[&](char c){return ascii(c)||c=='-';}))return false;
      if(dot==v.npos)return true;
      v.remove_prefix(dot+1);
      if(v.empty())return false;
    }
    return false;
  };
  const auto part=[&](std::string_view v,bool share,bool registry){
    if(v.empty()||v.size()>64||v=="."||v==".."||v.front()=='.'||v.back()=='.')return false;
    if(share&&v.ends_with('$'))v.remove_suffix(1);
    if(v.empty()||!std::all_of(v.begin(),v.end(),[&](char c){return ascii(c)||c=='_'||c=='-'||c=='.';}))return false;
    if(registry)return true;
    const auto stem=v.substr(0,v.find('.'));
    for(const auto* reserved:{"CON","PRN","AUX","NUL","CLOCK$","COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9",
        "LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9"})
      if(RawCaseEqual(stem,reserved))return false;
    return true;
  };
  bool unc=false,registry=false;
  if(s.starts_with(R"(\\)")){
    s.remove_prefix(2);
    const auto slash=s.find('\\');
    if(slash==s.npos||!host(s.substr(0,slash)))return false;
    s.remove_prefix(slash+1);unc=true;
  }else if(s.size()>=3&&((s[0]>='A'&&s[0]<='Z')||(s[0]>='a'&&s[0]<='z'))&&s[1]==':'&&s[2]=='\\'){
    s.remove_prefix(3);
  }else{
    const auto slash=s.find('\\');
    if(slash==s.npos)return false;
    const auto root=s.substr(0,slash);
    for(const auto* name:{"HKLM","HKCU","HKCR","HKU","HKCC","HKEY_LOCAL_MACHINE","HKEY_CURRENT_USER","HKEY_CLASSES_ROOT","HKEY_USERS","HKEY_CURRENT_CONFIG"})
      if(RawCaseEqual(root,name)){registry=true;break;}
    if(!registry)return false;
    s.remove_prefix(slash+1);
  }
  bool first=true;
  while(!s.empty()){
    const auto slash=s.find('\\');
    if(!part(s.substr(0,slash),unc&&first,registry))return false;
    if(slash==s.npos)return true;
    first=false;s.remove_prefix(slash+1);
  }
  return false;
}
bool ExactProtocolPorts(std::string_view s) {
  const auto slash=s.find('/');
  if(slash==s.npos||s.find('/',slash+1)!=s.npos)return false;
  auto left=s.substr(0,slash),right=s.substr(slash+1);
  const auto protocol=[](std::string_view v){return v=="tcp"||v=="udp";};
  const auto range=protocol(left)?right:protocol(right)?left:std::string_view{};
  if(range.empty())return false;
  const auto dash=range.find('-');
  if(dash==range.npos)return ExactPort(range).has_value();
  if(range.find('-',dash+1)!=range.npos)return false;
  const auto first=ExactPort(range.substr(0,dash)),last=ExactPort(range.substr(dash+1));
  return first&&last&&*first<=*last;
}
}
std::string FindRawStructuredTechnicalToken(std::string_view raw) {
  if(raw.size()<3||raw.size()>64)return {};
  if(ExactLogTimestamp(raw))return std::string(raw);
  if(ExactEndpoint(raw))return std::string(raw);
  if(ExactWindowsPath(raw))return std::string(raw);
  // Plus is accepted only by the complete explicit timestamp above.
  if(raw.find_first_not_of(
     "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.-/")!=raw.npos)return {};
  std::string lower(raw);
  for(char& c:lower)if(c>='A'&&c<='Z')c+=('a'-'A');
  if(ExactProtocolPorts(lower))return std::string(raw);
  for(const auto word:{"IPv4","IPv6","SHA256","SHA512","SHA-256","SHA-512",
    "TLS1.2","TLS1.3","HTTP/2","HTTP/3","HTTP/1.1","SMB2","SMB3","802.1X"}){
    if(RawCaseEqual(raw,word))return word;
  }
  if(lower.starts_with("kb")&&AllDigits(raw.substr(2),6,8))
    return "KB"+std::string(raw.substr(2));
  if(lower.starts_with("cve-")&&raw.size()>=13&&raw[8]=='-'&&
     AllDigits(raw.substr(4,4),4,4)&&raw[4]!='0'&&AllDigits(raw.substr(9),4,8))
    return "CVE-"+std::string(raw.substr(4));
  if((lower.starts_with("0x")&&HexChars(raw.substr(2),1,16))||
      ExactGuid(raw)||ExactWindowsSid(raw,lower))return std::string(raw);
  if(ExactMAC(raw))return std::string(raw);
  if(ExactTechnicalQuantity(raw,lower))return std::string(raw);

  const auto slash=raw.find('/');
  if(slash!=raw.npos&&raw.find('/',slash+1)!=raw.npos)return {};
  const auto ip=raw.substr(0,slash);
  // Short informal colon tokens such as "::" and "a::" are ambiguous
  // in ordinary typing. Require a meaningful explicit address witness.
  const bool v4=ExactIPv4(ip),v6=(ip.size()>=4||ip=="::1")&&ExactIPv6(ip);
  if(v4||v6){
    if(slash!=raw.npos&&!DecimalBound(raw.substr(slash+1),v4?32:128))return {};
    return std::string(raw); // no IP compression, subnet masking or numeric changes
  }
  // Explicit v-prefixed three/four component version, never infer from
  // arbitrary dotted numbers or dates. Leading zeros remain byte-exact.
  if(lower.front()=='v'){
    auto parts=raw.substr(1);int count=0;
    while(true){
      const auto dot=parts.find('.');
      if(!AllDigits(parts.substr(0,dot),1,8))return {};
      ++count;
      if(dot==parts.npos)break;
      if(count==4)return {};
      parts.remove_prefix(dot+1);
    }
    if(count>=3)return std::string(raw);
  }
  return {};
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


namespace {
// Match UTF-8 hiragana/kana exactly; fold Katakana only for an actual
// native phonetic witness. A kanji, digit, ASCII or arbitrary symbol is
// deliberately not a witness for guessing a technical reading.
std::optional<std::string> KanaFold(std::string_view text,bool allow_katakana) {
  if(text.empty()||text.size()%3||text.size()>96)return std::nullopt;
  std::string out;
  for(size_t i=0;i<text.size();i+=3){
    const auto a=static_cast<unsigned char>(text[i]);
    const auto b=static_cast<unsigned char>(text[i+1]);
    const auto c=static_cast<unsigned char>(text[i+2]);
    if(a!=0xe3||(b&0xc0)!=0x80||(c&0xc0)!=0x80)return std::nullopt;
    unsigned cp=((a&15)<<12)|((b&63)<<6)|(c&63);
    if(allow_katakana&&cp>=0x30a1&&cp<=0x30f6)cp-=0x60;
    if(!(cp>=0x3041&&cp<=0x3096)&&!(i>0&&cp==0x30fc))return std::nullopt;
    out.push_back(char(0xe0|(cp>>12)));
    out.push_back(char(0x80|((cp>>6)&63)));
    out.push_back(char(0x80|(cp&63)));
  }
  return out;
}
// The kana keyboard/roman conversion may leave a single ordinary-size
// kana or omit dakuten/handakuten. Permit only explicit paired phonetic
// families, never an arbitrary character substitution.
bool KanaModifierPair(std::string_view a,std::string_view b) {
  if(a==b||a.size()!=3||b.size()!=3)return false;
  constexpr std::string_view families[]={
    "あぁ","いぃ","うぅ","うゔ","えぇ","おぉ","つっ",
    "やゃ","ゆゅ","よょ","わゎ","かが","きぎ","くぐ","けげ","こご",
    "さざ","しじ","すず","せぜ","そぞ","ただ","ちぢ","つづ","てで","とど",
    "はばぱ","ひびぴ","ふぶぷ","へべぺ","ほぼぽ"};
  // Separate families deliberately exclude cross-row or combined
  // changes such as っ/づ, ぅ/ゔ, じ/ぢ and ず/づ.
  for(auto f:families)
    if(f.find(a)!=f.npos&&f.find(b)!=f.npos)return true;
  return false;
}
bool OneInteriorReadingSlip(std::string_view typed,std::string_view target) {
  constexpr size_t k=3;
  if(typed==target||typed.size()<5*k||target.size()<5*k||
      typed.size()+k<target.size()||target.size()+k<typed.size()||
      typed.substr(0,k)!=target.substr(0,k)||
      typed.substr(typed.size()-k)!=target.substr(target.size()-k)||
      target.starts_with(typed))return false;
  size_t i=0;while(i<std::min(typed.size(),target.size())&&
      typed.substr(i,k)==target.substr(i,k))i+=k;
  if(i==0||i>=std::min(typed.size(),target.size()))return false;
  if(target.size()==typed.size()+k)
    return i+k<target.size()&&typed.substr(i)==target.substr(i+k);
  if(typed.size()==target.size()+k)
    return i+k<typed.size()&&typed.substr(i-k,k)==typed.substr(i,k)&&
        typed.substr(i+k)==target.substr(i);
  if(i+k<typed.size()&&KanaModifierPair(typed.substr(i,k),target.substr(i,k))&&
      typed.substr(i+k)==target.substr(i+k))return true;
  return i+2*k<typed.size()&&typed.substr(i,k)==target.substr(i+k,k)&&
      typed.substr(i+k,k)==target.substr(i,k)&&typed.substr(i+2*k)==target.substr(i+2*k);
}
} // namespace

const Term* FindTechnicalReadingTypo(std::string_view key) {
  if(key.size()<15||key.size()>72||!KanaFold(key,false)||!FindTerms(key).empty()||
     !FindTermPrefixes(key).empty())return nullptr;
  const Term* found=nullptr;
  for(const auto& term:Lexicon()){
    if(!OneInteriorReadingSlip(key,term.key)||!KanaFold(term.key,false))continue;
    if(term.domain!=kIT||term.text.find_first_of(
       "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")==std::string_view::npos)return nullptr;
    // Multiple catalog aliases are acceptable only for the same surface.
    if(found&&found->text!=term.text)return nullptr;
    found=&term;
  }
  return found;
}

std::vector<EmbeddedITMatch> FindEmbeddedIT(
    std::span<const EmbeddedITUnit> units,bool allow_typo) {
  if (units.empty() || units.size() > 16) return {};
  size_t total_bytes = 0;
  for (const auto& u : units) {
    if (u.key.empty() || u.key.size() > 96 || u.value.empty() ||
        u.value.size() > 256) return {};
    total_bytes += u.key.size();
    if (total_bytes > 384) return {};
  }
  std::vector<EmbeddedITMatch> proposals;
  auto find = [](std::string_view key) -> const Term* {
    // Very short readings such as なす are deliberately not embedded.
    // Restrict to catalog-derived IT spellings with actual Latin letters.
    if (key.size() < 12 || key.size() > 96) return nullptr;
    const auto terms = FindTerms(key);
    if (terms.empty()) return nullptr;
    const Term* chosen = nullptr;
    for (const auto& t : terms) {
      if (t.domain != kIT ||
          t.text.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") ==
              std::string_view::npos) return nullptr;
      if (chosen && chosen->text != t.text) return nullptr;
      chosen = &t;
    }
    return chosen;
  };
  auto native_suffix = [](const EmbeddedITUnit& u) -> std::string_view {
    if (u.content_key.empty() || u.content_value.empty() ||
        !u.key.starts_with(u.content_key) || !u.value.starts_with(u.content_value))
      return {};
    const auto key_suffix = u.key.substr(u.content_key.size());
    const auto value_suffix = u.value.substr(u.content_value.size());
    if (key_suffix != value_suffix) return {};
    for (std::string_view particle :
         {"を","に","が","で","へ","の","は","も","と","から","まで","では","には","にも"}) {
      if (key_suffix == particle) return key_suffix;
    }
    return {};
  };
  for (size_t first = 0; first < units.size(); ++first) {
    std::string key, native;
    std::optional<EmbeddedITMatch> best;
    bool phonetic=allow_typo;
    for (size_t end = first; end < units.size() && end < first + 4; ++end) {
      const auto& u = units[end];
      if (!u.eligible) break;
      key += u.key; native += u.value;
      if(phonetic){
        const auto folded=KanaFold(u.value,true);
        phonetic=u.typo_eligible&&folded&&*folded==u.key;
      }
      if (key.size() > 96 || native.size() > 256) break;
      const size_t count = end - first + 1;
      auto offer = [&](std::string_view bare, std::string_view suffix) {
        const Term* term = find(bare);
        bool typo=false;
        if(!term&&phonetic){
          term=FindTechnicalReadingTypo(bare);typo=term!=nullptr;
        }
        if (!term) return;
        // Exact whole composition remains on the established exact path;
        // a uniquely witnessed explicit reading typo may also cover it.
        if (!typo&&first == 0 && count == units.size() && suffix.empty()) return;
        std::string value(term->text); value += suffix;
        EmbeddedITMatch match{first, count, key, value,
                              std::string(bare), std::string(term->text),typo};
        // Even an already-correct longer term reserves its span; never
        // offer a smaller overlapping term underneath the correct surface.
        if (!best || (best->typo&&!typo) || (best->typo==typo&&
            (count > best->count ||
             (count == best->count && bare.size() > best->content_key.size()))))
          best = std::move(match);
      };
      offer(key, {});
      const auto suffix = native_suffix(u);
      if (!suffix.empty()) offer(std::string_view(key).substr(0,key.size()-suffix.size()),suffix);
    }
    if (best) proposals.push_back(std::move(*best));
  }
  // Resolve overlaps by retaining the longest complete term. An overlap
  // between equal spans beginning at different boundaries is ambiguous.
  std::vector<EmbeddedITMatch> answer;
  for (size_t i = 0; i < proposals.size(); ++i) {
    const auto& a = proposals[i];
    bool keep = true;
    for (size_t j = 0; j < proposals.size(); ++j) {
      if (i == j) continue;
      const auto& b = proposals[j];
      if (a.first >= b.first + b.count || b.first >= a.first + a.count) continue;
      if (a.typo&&!b.typo) { keep=false;break; }
      if (!a.typo&&b.typo) continue;
      if (a.typo||b.content_key.size() >= a.content_key.size()) { keep = false; break; }
    }
    if (!keep) continue;
    std::string native;
    for (size_t k = a.first; k < a.first + a.count; ++k) native += units[k].value;
    if (a.value == native) continue;
    if (answer.size() == 3) break;
    answer.push_back(a);
  }
  return answer;
}


std::vector<EmbeddedITMatch> FindEmbeddedRawIT(
    std::span<const EmbeddedRawITUnit> units,
    std::span<const std::string_view> reserved,bool allow_typo,bool allow_fused_object,
    std::span<const PersonalRawTechnicalRule> personal,
    bool allow_personal_typo,bool allow_personal_exact){
  if(units.empty()||units.size()>16||reserved.size()>8192||personal.size()>4096)return {};
  auto particle=[](std::string_view key){
    for(std::string_view p:{"を","に","が","で","へ","の","は","も","と","から","まで","では","には","にも"})
      if(key==p)return true;
    return false;
  };
  auto suffix=[&](const EmbeddedRawITUnit& u)->std::string_view{
    const auto& n=u.native;
    if(!u.content_split_verified||u.raw_content.empty()||u.raw_content.size()>=u.raw.size()||
       !u.raw.starts_with(u.raw_content)||n.content_key.empty()||n.content_value.empty()||
       !n.key.starts_with(n.content_key)||!n.value.starts_with(n.content_value))return {};
    const auto k=n.key.substr(n.content_key.size());
    return particle(k)&&n.value.substr(n.content_value.size())==k?k:std::string_view{};
  };
  auto standalone=[&](const EmbeddedRawITUnit& u){
    return u.native.eligible&&u.native.key==u.native.value&&particle(u.native.key);
  };
  auto before=[&](size_t i){
    if(i==0)return true;
    const auto& prev=units[i-1];
    if(!prev.native.eligible)return false;
    return standalone(prev)||!suffix(prev).empty()||
      (prev.native.eligible&&prev.native.key==prev.native.value&&
       (prev.native.key=="、"||prev.native.key=="。"));
  };
  auto lower=[](char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;};
  auto held=[&](std::string_view word){
    for(auto v:reserved)if(v.size()==word.size()&&
       std::equal(v.begin(),v.end(),word.begin(),[&](char a,char b){return lower(a)==lower(b);}))return true;
    return false;
  };
  auto ascii=[](std::string_view word){
    return !word.empty()&&word.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")==word.npos;
  };
  auto exact_personal=[&](std::string_view raw)->std::string_view{
    if(!allow_personal_exact||raw.size()<4||raw.size()>32||
       raw.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=raw.npos)return {};
    const PersonalRawTechnicalRule* owner=nullptr;
    for(const auto& rule:personal){
      if(!RawCaseEqual(raw,rule.input)&&!RawCaseEqual(raw,rule.preferred))continue;
      // Only a uniquely owned CANDIDATE_ONLY spelling. A deliberate
      // ASCII technical notation (C++, .NET, GPT-6, model/asset IDs) is
      // allowed for the exact trigger, never for a fuzzy guess.
      const bool casing=ascii(rule.preferred)&&RawCaseEqual(raw,rule.preferred);
      const bool notation=!rule.preferred.empty()&&rule.preferred.size()<=64&&
          rule.preferred.find_first_of("0123456789.+#_-")!=rule.preferred.npos&&
          rule.preferred.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.+#_-")==rule.preferred.npos&&
          rule.preferred.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")!=rule.preferred.npos;
      if(owner||!rule.enabled||rule.managed||!rule.candidate_only||
         rule.input!=raw||(!casing&&!notation))return {};
      owner=&rule;
    }
    if(!owner)return {};
    for(const auto& rule:personal){
      if(&rule==owner)continue;
      if(RawCaseEqual(rule.input,owner->preferred)||RawCaseEqual(rule.preferred,owner->preferred))return {};
    }
    size_t reservations=0,target_reservations=0;
    for(auto v:reserved){
      if(RawCaseEqual(v,raw))++reservations;
      if(RawCaseEqual(v,owner->preferred))++target_reservations;
    }
    if(reservations>2||target_reservations>2)return {};
    return owner->preferred;
  };
  auto leftover=[](std::string_view key){
    for(size_t j=0;j<key.size();++j){
      const unsigned char a=key[j];
      if((a>='A'&&a<='Z')||(a>='a'&&a<='z'))return true;
      if(j+2<key.size()&&a==0xef){
        const auto b=static_cast<unsigned char>(key[j+1]),c=static_cast<unsigned char>(key[j+2]);
        if((b==0xbc&&c>=0xa1&&c<=0xba)||(b==0xbd&&c>=0x81&&c<=0x9a))return true;
      }
    }
    return false;
  };
  // A strong explicit conversion may recover a direct object marker when
  // the default Roman table consumes the last consonant and wo together.
  // Require the precise physical spelling, exact fused kana witness and
  // a following completed independently converted Japanese predicate.
  auto fused_kana=[](char c)->std::string_view{
    switch(c) {
      case 't':return "とぉ"; case 'd':return "どぉ"; case 'h':return "ふぉ";
      case 'k':return "くぉ"; case 'g':return "ぐぉ"; case 's':return "すぉ";
      case 'z':return "ずぉ"; default:return {};
    }
  };
  auto kana=[](std::string_view text){
    if(text.empty()||text.size()%3)return false;
    for(size_t i=0;i<text.size();i+=3){
      const unsigned char a=text[i],b=text[i+1],c=text[i+2];
      if(a!=0xe3||!((b==0x81&&c>=0x81&&c<=0xbf)||(b==0x82&&c>=0x80&&c<=0x96)))return false;
    }
    return true;
  };
  auto japanese_lexical=[&](std::string_view text){
    // Only Japanese script with a genuine kanji witness; not a Latin
    // token, numeral, punctuation or a guessed conversion of another word.
    bool kanji=false;
    if(text.empty()||text.size()%3)return false;
    for(size_t i=0;i<text.size();i+=3){
      const unsigned char a=text[i],b=text[i+1],c=text[i+2];
      if(a<0xe0||a>0xef||(b&0xc0)!=0x80||(c&0xc0)!=0x80)return false;
      const unsigned cp=((a&15)<<12)|((b&63)<<6)|(c&63);
      if((cp>=0x3400&&cp<=0x9fff)){kanji=true;continue;}
      if((cp>=0x3041&&cp<=0x3096)||(cp>=0x30a1&&cp<=0x30fc))continue;
      return false;
    }
    return kanji;
  };
  auto predicate=[&](size_t first){
    std::string key,value;
    for(size_t i=first;i<units.size()&&i<first+4;++i){
      const auto& n=units[i].native;
      if(!n.eligible||!n.typo_eligible||!kana(n.key))return false;
      key+=n.key;value+=n.value;
      if(key.size()>96||value.size()>128)return false;
      bool end=i+1==units.size();
      if(!end){
        const auto& mark=units[i+1].native;
        end=mark.eligible&&mark.key==mark.value&&(mark.key=="。"||mark.key=="、");
      }
      if(!end)continue;
      for(std::string_view suffix:{"してください","しないでください","していただけますか","しています","しておりません","します","しました","しませんでした","いたします","いたしました","ます","ました","ません","ませんでした","ください"}){
        if(key.size()>=suffix.size()+6&&key.ends_with(suffix)&&value.size()>suffix.size()&&value.ends_with(suffix)&&
           japanese_lexical(std::string_view(value).substr(0,value.size()-suffix.size())))return true;
      }
      return false;
    }
    return false;
  };
  size_t bytes=0;for(const auto& u:units){
    if(u.native.key.empty()||u.native.value.empty()||u.raw.empty()||
       u.raw.size()>96||u.native.key.size()>96||u.native.value.size()>256)return {};
    bytes+=u.raw.size();if(bytes>384)return {};
  }
  std::vector<EmbeddedITMatch> proposals;
  for(size_t first=0;first<units.size();++first){
    if(!before(first))continue;
    std::string raw,key,native;
    bool typo_permitted=allow_typo;
    for(size_t end=first;end<units.size()&&end<first+4;++end){
      const auto& u=units[end];if(!u.native.eligible)break;
      const auto particle_suffix=suffix(u);const size_t count=end-first+1;
      typo_permitted&=u.native.typo_eligible;
      auto offer=[&](std::string physical,std::string bare,std::string suffix_text){
        if(!ascii(physical)||physical.size()<4||physical.size()>32)return;
        const bool reserved_token=held(physical);
        std::string_view spelling=reserved_token?exact_personal(physical):std::string_view{};
        bool typo=false,owned=!spelling.empty();
        if(!owned){
          if(reserved_token)return;
          spelling=FindRawTechnicalSpelling(physical);
          if(spelling.empty()&&typo_permitted)spelling=FindRawTechnicalCompound(physical);
        }
        if(spelling.empty()&&typo_permitted&&leftover(bare)){
          const auto fixed=FindRawTechnicalTypo(physical);
          const auto custom=allow_personal_typo?FindPersonalRawTechnicalTypo(physical,personal):PersonalRawTechnicalMatch{};
          if(custom.blocked)return;
          if(!custom.spelling.empty()){
            // Same rule as standalone recovery: a different built-in word
            // is an ambiguity. The registered casing wins only when the
            // exact target agrees. Do not bypass any other user's reserved
            // reading or alias; only the unique input/preferred owner.
            if(!fixed.empty()&&!RawCaseEqual(fixed,custom.spelling))return;
            size_t owners=0;
            for(const auto& rule:personal){
              if(!RawCaseEqual(rule.input,custom.spelling)&&
                 !RawCaseEqual(rule.preferred,custom.spelling))continue;
              if(!rule.enabled||rule.managed||
                 !RawCaseEqual(rule.input,custom.spelling)||
                 rule.preferred!=custom.spelling)return;
              ++owners;
            }
            size_t held_count=0;
            for(auto v:reserved)if(RawCaseEqual(v,custom.spelling))++held_count;
            if(owners!=1||held_count>2)return;
            spelling=custom.spelling;owned=true;
          }else spelling=fixed;
          typo=!spelling.empty();
        }
        if(spelling.empty()||(!owned&&held(spelling)))return;
        const std::string value=std::string(spelling)+suffix_text;
        const std::string original=native+std::string(u.native.value);
        if(value==original)return;
        proposals.push_back({first,count,bare+suffix_text,value,std::move(bare),std::string(spelling),typo,false,owned});
      };
      if(allow_fused_object&&allow_typo&&typo_permitted&&end+1<units.size()){
        const std::string physical=raw+std::string(u.raw);
        const std::string observed=key+std::string(u.native.key);
        const std::string observed_value=native+std::string(u.native.value);
        if(physical.size()>=8&&physical.size()<=34&&ascii(physical)&&physical.ends_with("wo")){
          const std::string_view term=std::string_view(physical).substr(0,physical.size()-2);
          const auto fused=fused_kana(lower(term.back()));
          const auto spelling=FindRawTechnicalSpelling(term);
          if(!fused.empty()&&observed.ends_with(fused)&&observed_value.ends_with(fused)&&
             leftover(observed.substr(0,observed.size()-fused.size()))&&
             !spelling.empty()&&!held(term)&&!held(spelling)&&!held(physical)&&predicate(end+1)){
            // The final two kana are one composer transition, so content
            // key/value must cover the full span rather than inventing を
            // as an independent reading boundary.
            const std::string value=std::string(spelling)+"を";
            if(value!=observed_value)
              proposals.push_back({first,count,observed,value,observed,value,false,true});
          }
        }
      }
      if(!particle_suffix.empty()){
        offer(raw+std::string(u.raw_content),key+std::string(u.native.content_key),
              std::string(particle_suffix));
        break;
      }
      if(end+1<units.size()&&standalone(units[end+1]))
        offer(raw+std::string(u.raw),key+std::string(u.native.key),"");
      raw+=u.raw;key+=u.native.key;native+=u.native.value;
      if(raw.size()>32||!ascii(raw)||key.size()>96)break;
    }
  }
  std::vector<EmbeddedITMatch> answer;
  for(size_t i=0;i<proposals.size();++i){
    const auto& a=proposals[i];bool conflict=false;
    for(size_t j=0;j<proposals.size();++j){
      if(j==i)continue;const auto& b=proposals[j];
      if(a.first<b.first+b.count&&b.first<a.first+a.count){conflict=true;break;}
    }
    if(!conflict){answer.push_back(a);if(answer.size()==3)break;}
  }
  return answer;
}

std::vector<EmbeddedITMatch> FindEmbeddedStructuredTechnical(
    std::span<const EmbeddedRawITUnit> units,
    std::span<const std::string_view> reserved) {
  if (units.size()<2 || units.size()>16 || reserved.size()>8192) return {};
  auto particle=[](std::string_view x){
    for(std::string_view p:{"を","に","が","で","へ","の","は","も","と","から","まで","では","には","にも"})
      if(x==p)return true;
    return false;
  };
  // Commas delimit actual IT incident lists without modifying the native
  // punctuation. An ASCII dot may belong to an address or version, so
  // only a physically explicit ideographic full stop is a sentence boundary.
  auto punctuation=[](std::string_view native,std::string_view raw){
    // The actual Composer::GetQueryForConversion normalizes Japanese
    // numeric-list punctuation to ASCII comma. Width normalization can
    // also leave a fullwidth comma in a native segment. Require the same
    // explicit physical comma class and preserve the exact native suffix.
    const auto comma=[](std::string_view s){return s==","||s=="、"||s=="，";};
    return (comma(native)&&comma(raw))||(native=="。"&&raw=="。");
  };
  auto separate=[&](const EmbeddedRawITUnit& u){
    return u.native.eligible&&u.native.key==u.native.value&&
           (particle(u.native.key)||punctuation(u.native.key,u.raw));
  };
  auto attached=[&](const EmbeddedRawITUnit& u)->std::string_view{
    const auto& n=u.native;
    if(!n.eligible||!u.content_split_verified||u.raw_content.empty()||
       u.raw_content.size()>=u.raw.size()||!u.raw.starts_with(u.raw_content)||
       n.content_key.empty()||n.content_value.empty()||!n.key.starts_with(n.content_key)||
       !n.value.starts_with(n.content_value))return {};
    const auto tail=n.key.substr(n.content_key.size());
    if(n.value.substr(n.content_value.size())!=tail)return {};
    return particle(tail)||punctuation(tail,u.raw.substr(u.raw_content.size()))?tail:std::string_view{};
  };
  auto left_boundary=[&](size_t i){
    if(i==0)return true;
    const auto& u=units[i-1];
    return separate(u)||!attached(u).empty();
  };
  auto valid_chars=[](std::string_view x){
    return !x.empty()&&x.size()<=64&&
        x.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:.-/+[]")==x.npos;
  };
  auto held=[&](std::string_view raw,std::string_view canonical){
    for(auto h:reserved)if(RawCaseEqual(h,raw)||RawCaseEqual(h,canonical))return true;
    return false;
  };
  // Terminal 'z' and physical 'wo' share one Roman-table chunk (ずぉ).
  // Only recover the literal timestamp + を if an independent completed
  // native predicate proves that this is a Japanese direct object.
  auto completed_predicate=[&](size_t first){
    std::string key,value;
    for(size_t i=first;i<units.size()&&i<first+4;++i){
      const auto& n=units[i].native;
      if(!n.eligible||!n.typo_eligible||!KanaFold(n.key,false))return false;
      key+=n.key;value+=n.value;
      if(key.size()>96||value.size()>128)return false;
      bool end=i+1==units.size();
      if(!end){const auto& mark=units[i+1].native;
        end=mark.eligible&&mark.key==mark.value&&(mark.key=="。"||mark.key=="、");}
      if(!end)continue;
      for(std::string_view suffix:{"してください","しないでください","していただけますか","しています","しておりません","します","しました","しませんでした","いたします","いたしました","ます","ました","ません","ませんでした","ください"}){
        if(key.size()<suffix.size()+6||!key.ends_with(suffix)||value.size()<=suffix.size()||!value.ends_with(suffix))continue;
        const auto lexical=std::string_view(value).substr(0,value.size()-suffix.size());
        if(lexical.empty()||lexical.size()%3)return false;
        bool kanji=false;
        for(size_t j=0;j<lexical.size();j+=3){
          const unsigned char a=lexical[j],b=lexical[j+1],c=lexical[j+2];
          if(a<0xe0||a>0xef||(b&0xc0)!=0x80||(c&0xc0)!=0x80)return false;
          const unsigned cp=((a&15)<<12)|((b&63)<<6)|(c&63);
          if(cp>=0x3400&&cp<=0x9fff){kanji=true;continue;}
          if((cp>=0x3041&&cp<=0x3096)||(cp>=0x30a1&&cp<=0x30fc))continue;
          return false;
        }
        if(kanji)return true;
      }
      return false;
    }
    return false;
  };
  size_t bytes=0;
  for(const auto& u:units){
    if(u.raw.empty()||u.native.key.empty()||u.native.value.empty()||
       u.raw.size()>96||u.native.key.size()>96||u.native.value.size()>256)return {};
    bytes+=u.raw.size();if(bytes>384)return {};
  }
  std::vector<EmbeddedITMatch> proposals;
  for(size_t first=0;first<units.size();++first){
    if(!left_boundary(first))continue;
    std::string physical,reading,original;
    for(size_t i=first;i<units.size()&&i<first+8;++i){
      const auto& u=units[i];const auto& n=u.native;
      if(!n.eligible)break;
      const auto suffix=attached(u);
      auto offer=[&](std::string raw,std::string key,std::string end){
        if(!valid_chars(raw))return;
        // Only the same validator as the standalone exact-token feature.
        // A near-match, malformed address, date or URL never passes.
        // Numeric endpoints require the same complete standalone witness.
        auto value=FindRawStructuredTechnicalToken(raw);
        if(value.empty()||held(raw,value)||value+end==original+std::string(n.value))return;
        proposals.push_back({first,i-first+1,key+end,value+end,key,value,false,false});
      };
      if(i+1<units.size()){
        const std::string fused_raw=physical+std::string(u.raw);
        const std::string observed=reading+std::string(n.key);
        const std::string observed_value=original+std::string(n.value);
        if(valid_chars(fused_raw)&&(fused_raw.ends_with("zwo")||fused_raw.ends_with("Zwo"))&&
           observed.ends_with("ずぉ")&&observed_value.ends_with("ずぉ")){
          const auto stamp=std::string_view(fused_raw).substr(0,fused_raw.size()-2);
          if(ExactLogTimestamp(stamp)&&!held(stamp,stamp)&&!held(fused_raw,stamp)&&completed_predicate(i+1)){
            // Consume the entire observed fused chunk. No invented content
            // boundary or change to the following native predicate.
            const std::string value=std::string(stamp)+"を";
            if(value!=observed_value)
              proposals.push_back({first,i-first+1,observed,value,observed,value,false,true});
          }
        }
      }
      if(!suffix.empty()){
        offer(physical+std::string(u.raw_content),reading+std::string(n.content_key),std::string(suffix));
        break;
      }
      if(i+1<units.size()&&separate(units[i+1]))
        offer(physical+std::string(u.raw),reading+std::string(n.key),"");
      physical+=u.raw;reading+=n.key;original+=n.value;
      if(!valid_chars(physical)||reading.size()>192)break;
    }
  }
  std::vector<EmbeddedITMatch> answer;
  for(size_t i=0;i<proposals.size();++i){
    const auto& a=proposals[i];bool conflict=false;
    for(size_t j=0;j<proposals.size();++j){
      if(j==i)continue;const auto& b=proposals[j];
      if(a.first<b.first+b.count&&b.first<a.first+a.count){conflict=true;break;}
    }
    if(!conflict){answer.push_back(a);if(answer.size()==3)break;}
  }
  return answer;
}

void AppendDisjointStructuredTechnical(
    std::vector<EmbeddedITMatch>& established,
    std::span<const EmbeddedITMatch> candidates) {
  // Preserve established native/physical IT suggestions. Selecting one
  // candidate must never consume a segment of another. Keep the old cap.
  for(const auto& match:candidates){
    if(established.size()>=3)break;
    if(match.count==0||match.first>=16||match.count>16-match.first)continue;
    if(std::none_of(established.begin(),established.end(),[&](const auto& old){
         return match.first<old.first+old.count&&old.first<match.first+match.count;
       }))established.push_back(match);
  }
}

std::vector<const Term*> FindITPrefixCandidates(std::string_view suffix) {
  std::vector<const Term*> out;
  for(const auto& term:FindTermPrefixes(suffix)) {
    if(term.domain!=kIT||term.text.find_first_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")==std::string_view::npos)continue;
    bool ambiguous=false;
    for(const auto& exact:FindTerms(term.key))
      if(exact.domain!=kIT||exact.text!=term.text)ambiguous=true;
    if(ambiguous)continue;
    out.push_back(&term);
  }
  std::stable_sort(out.begin(),out.end(),[](auto a,auto b){
    return a->key.size()<b->key.size();
  });
  std::vector<const Term*> result;
  for(auto* t:out){
    if(std::any_of(result.begin(),result.end(),[&](auto* v){return v->text==t->text;}))continue;
    result.push_back(t);
    if(result.size()==3)break;
  }
  return result;
}

std::vector<const Term*> FindTechnicalPrefixTypo(
    std::string_view typed,std::string_view native,bool latin_only) {
  constexpr size_t k=3;
  if(typed.size()<6*k||typed.size()>72||!KanaFold(typed,false)||
     !FindTerms(typed).empty()||!FindTermPrefixes(typed).empty())return {};
  const auto witness=KanaFold(native,true);
  if(!witness||*witness!=typed)return {};
  // A fully entered reading with a known typo is a different feature.
  // Never treat a complete word as an unfinished term to lengthen it.
  for(const auto& term:Lexicon())
    if(OneInteriorReadingSlip(typed,term.key))return {};
  std::set<std::string> alternatives;
  for(size_t i=2*k;i+2*k<typed.size();i+=k){
    if(i>=3*k&&typed.substr(i,k)==typed.substr(i-k,k))
      alternatives.insert(std::string(typed.substr(0,i))+std::string(typed.substr(i+k)));
    if(i+4*k<=typed.size()&&typed.substr(i,k)!=typed.substr(i+k,k)){
      std::string corrected(typed);
      for(size_t j=0;j<k;++j)std::swap(corrected[i+j],corrected[i+k+j]);
      alternatives.insert(std::move(corrected));
    }
  }
  std::vector<const Term*> result;std::string selected;
  for(const auto& prefix:alternatives){
    if(!FindTerms(prefix).empty())return {};
    auto range=FindTermPrefixes(prefix);
    if(range.empty())continue;
    // A valid one-more-kana completion is not evidence of an unfinished
    // two-kana continuation. Likewise don't guess across domains.
    for(const auto& t:range){
      if(t.key.size()<prefix.size()+2*k||t.domain!=kIT)return {};
      for(const auto& alias:FindTerms(t.key))
        if(alias.domain!=kIT||alias.text!=t.text)return {};
    }
    if(!selected.empty()&&selected!=prefix)return {};
    selected=prefix;
    for(const auto& t:range){
      if(latin_only&&t.text.find_first_of(
         "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")==t.text.npos)continue;
      result.push_back(&t);
    }
  }
  std::stable_sort(result.begin(),result.end(),[](auto* a,auto* b){return a->key.size()<b->key.size();});
  std::vector<const Term*> unique;
  for(auto* t:result){
    if(std::none_of(unique.begin(),unique.end(),[&](auto* u){return u->text==t->text;}))unique.push_back(t);
    if(unique.size()==3)break;
  }
  return unique;
}

std::vector<EmbeddedITPrediction> FindEmbeddedITPredictions(
    std::span<const EmbeddedITUnit> units) {
  if(units.size()<2||units.size()>8)return {};
  std::string key,value;
  std::vector<size_t> keys,values;
  for(const auto& u:units){
    if(!u.eligible||u.key.empty()||u.value.empty())return {};
    keys.push_back(key.size());values.push_back(value.size());
    key+=u.key;value+=u.value;
    if(key.size()>192||value.size()>240)return {};
  }
  auto boundary=[](const EmbeddedITUnit& u) {
    for(std::string_view p:{"を","に","が","で","へ","の","は","も","と"}){
      if(u.key==p&&u.value==p)return true;
      if(!u.content_key.empty()&&!u.content_value.empty()&&
         u.key.starts_with(u.content_key)&&u.value.starts_with(u.content_value)&&
         u.key.substr(u.content_key.size())==p&&u.value.substr(u.content_value.size())==p)
        return true;
    }
    return false;
  };
  // Choose the longest strictly matching final suffix whose start follows
  // an actual native case-particle boundary, never a guessed kana position.
  for(size_t i=1;i<units.size();++i){
    if(units.size()-i>3||!boundary(units[i-1]))continue;
    auto terms=FindITPrefixCandidates(std::string_view(key).substr(keys[i]));
    if(terms.empty())continue;
    std::vector<EmbeddedITPrediction> out;
    for(const auto* t:terms){
      std::string reading=key.substr(0,keys[i]);reading+=t->key;
      std::string surface=value.substr(0,values[i]);surface+=t->text;
      if(reading.size()<=240&&surface.size()<=240)
        out.push_back({std::move(reading),std::move(surface)});
    }
    return out;
  }
  return {};
}

std::vector<EmbeddedITPrediction> FindEmbeddedITTypoPredictions(
    std::span<const EmbeddedITUnit> units) {
  if(units.size()<2||units.size()>8)return {};
  std::string key,value;
  std::vector<size_t> keys,values;
  for(const auto& u:units){
    if(!u.eligible||u.key.empty()||u.value.empty())return {};
    keys.push_back(key.size());values.push_back(value.size());
    key+=u.key;value+=u.value;
    if(key.size()>192||value.size()>240)return {};
  }
  auto boundary=[](const EmbeddedITUnit& u) {
    for(std::string_view p:{"を","に","が","で","へ","の","は","も","と"}){
      if(u.key==p&&u.value==p)return true;
      if(!u.content_key.empty()&&!u.content_value.empty()&&
         u.key.starts_with(u.content_key)&&u.value.starts_with(u.content_value)&&
         u.key.substr(u.content_key.size())==p&&u.value.substr(u.content_value.size())==p)
        return true;
    }
    return false;
  };
  // Preserve the exact native prefix; only rescue a phonetic suffix after
  // an actual case-particle boundary, never a guessed kana position.
  std::vector<EmbeddedITPrediction> result;
  for(size_t i=1;i<units.size();++i){
    if(units.size()-i>3||!boundary(units[i-1]))continue;
    const auto typed=std::string_view(key).substr(keys[i]);
    const auto native=std::string_view(value).substr(values[i]);
    auto terms=FindTechnicalPrefixTypo(typed,native,true);
    if(terms.empty())continue;
    if(!result.empty())return {};
    std::vector<EmbeddedITPrediction> out;
    for(const auto* t:terms){
      std::string reading=key;
      std::string surface=value.substr(0,values[i]);surface+=t->text;
      if(reading.size()<=240&&surface.size()<=240)
        out.push_back({std::move(reading),std::move(surface)});
    }
    result=std::move(out);
  }
  return result;
}

std::optional<EmbeddedClauseBoundary> FindEmbeddedClauseBoundary(
    std::span<const EmbeddedITUnit> units) {
  if(units.size()<2||units.size()>8)return std::nullopt;
  std::string key,value;
  std::vector<size_t> keys,values;
  for(const auto& unit:units){
    if(!unit.eligible||unit.key.empty()||unit.value.empty())return std::nullopt;
    keys.push_back(key.size());values.push_back(value.size());
    key+=unit.key;value+=unit.value;
    if(key.size()>192||value.size()>240)return std::nullopt;
  }
  // No bare が/と/に, ambiguous nominal ため, or invented punctuation.
  // Both reading and surface must witness exactly the same connector.
  constexpr std::string_view connectors[]={
    "ので","のですが","ですが","ますが","ましたが","けれど","けれども",
    "ならば","したら","でしたら","ましたら"};
  for(size_t i=units.size()-1;i>0;--i){
    if(units.size()-i>3)continue;
    const auto& unit=units[i-1];
    bool boundary=false;
    for(const auto connector:connectors){
      if(unit.key==connector&&unit.value==connector&&i>1&&keys[i-1]>=6){
        boundary=true;break;
      }
      if(unit.content_key.size()>=6&&!unit.content_value.empty()&&
         unit.key.starts_with(unit.content_key)&&unit.value.starts_with(unit.content_value)&&
         unit.key.substr(unit.content_key.size())==connector&&
         unit.value.substr(unit.content_value.size())==connector){
        boundary=true;break;
      }
    }
    if(!boundary)continue;
    const auto suffix=std::string_view(key).substr(keys[i]);
    // Strict hiragana suffix, 4+ resolved kana, no partial Roman input.
    if(suffix.size()<12||suffix.size()>192||suffix.size()%3)continue;
    bool kana=true;
    for(size_t b=0;b<suffix.size();b+=3){
      const auto c0=static_cast<unsigned char>(suffix[b]);
      const auto c1=static_cast<unsigned char>(suffix[b+1]);
      const auto c2=static_cast<unsigned char>(suffix[b+2]);
      if(b!=0&&c0==0xe3&&c1==0x83&&c2==0xbc)continue;
      if(c0!=0xe3||!((c1==0x81&&c2>=0x81&&c2<=0xbf)||
                     (c1==0x82&&c2>=0x80&&c2<=0x96))){kana=false;break;}
    }
    if(!kana)continue;
    return EmbeddedClauseBoundary{key.substr(0,keys[i]),
        value.substr(0,values[i]),std::string(suffix)};
  }
  return std::nullopt;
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
