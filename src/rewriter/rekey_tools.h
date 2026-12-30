// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_REWRITER_REKEY_TOOLS_H_
#define MOZC_REWRITER_REKEY_TOOLS_H_

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <map>
#include <iterator>
#include <set>
#include <tuple>
#include <utility>
#include <string>
#include <string_view>
#include <span>
#include <vector>

namespace mozc::rekey_tools {
// Stable tool indices are shared with the existing shortcuts and dialog
// pages. Search is local metadata only, with no implicit page activation.
struct ToolNavigationEntry { int group; const char* terms; };
inline constexpr ToolNavigationEntry kToolNavigation[] = {
  {0,"定型文 文章 挨拶 フレーズ テンプレート template"},
  {0,"絵文字 顔文字 記号 emoji"},
  {1,"クリップボード 履歴 コピー clipboard"},
  {1,"入力統計 入力数 学習 stats"},
  {2,"計算 変換 電卓 日付 容量 時間 calculator"},
  {3,"表データ csv tsv 転置 重複 変換 markdown マークダウン 項目別テキスト 報告 共有 table"},
  {3,"リスト照合 一覧 突合 差分 list"},
  {3,"台帳差分 比較 差分 資産 複合キー セル変更 列別集計 行別集計 diff"},
  {0,"補正ルール 誤字 辞書 キー 読み typo"},
  {4,"アドレス抽出 ip ipv4 ipv6 mac アドレス extract"},
  {4,"cidr照合 ip ipv4 ipv6 ネットワーク subnet 判定"},
  {2,"ログ時刻 時刻 日付 タイムゾーン utc jst timestamp"},
  {4,"cidr集約 ip ipv4 ipv6 ネットワーク まとめ union"},
  {4,"cidr差分 ip ipv4 ipv6 ネットワーク 比較 diff"},
  {3,"表の抽出 csv tsv フィルター 絞り込み 複数条件 and or 並べ替え query"},
  {3,"表の集計 csv tsv グループ 分類 件数 合計 group"},
  {3,"台帳の照合 csv tsv 参照 ルックアップ vlookup xlookup join 両方向 差分 reconciliation 表記ゆれ 候補 全角 半角 正規化"},
  {4,"cidr分割 ip ipv4 ipv6 ネットワーク サブネット subnet split"},
  {3,"クロス集計 csv tsv ピボット pivot 部署 状態 集計"},
  {2,"期間集計 作業時間 開始 終了 ログ 所要時間 バックアップ 重複 空白 同時実行 coverage gap duration interval"},
  {2,"ログ分類 エラー 警告 重大 メッセージ 分類 集計 log severity error warn"},
  {2,"ログ時系列 時間差 複数 統合 突合 timeline merge utc jst log"},
  {3,"列加工 csv tsv 文字連結 分割 置換 区切り文字 表記統一 全角 半角 大文字 小文字 空白 正規化 空欄補完 上の値 結合セル fill down columns transform concatenate normalize"},
  {3,"縦持ち変換 逆ピボット csv tsv 横持ち 集計 unpivot melt normalize"},
  {3,"表の縦結合 csv tsv 追記 列名 統合 複数表 一括 append stack union"},
  {4,"ログ伏字 アドレス伏字 ip ipv4 ipv6 mac ホスト名 文字列 匿名化 マスク redact mask"},
  {2,"営業日 期日 一括期日 台帳日付 平日 日付 休日 振替出勤 business days deadline calendar"},
  {3,"パス一覧 ファイル フォルダ 共有 unc 拡張子 相対パス 容量 集計 バイト windows path files directory capacity"},
  {3,"json 表変換 api レスポンス 配列 オブジェクト tsv json table records"},
  {3,"相対パス照合 復元 サンプル 共有 名称 差分 容量 バイト sha256 hash bytes path compare restore relative"},
  {3,"最新行抽出 端末 台帳 最終更新 最終接続 重複 最新 日時 最大 変更履歴 時系列 観測値 latest dedup history"},
  {3,"日付点検 台帳 最終接続 更新日 未更新 経過日数 期限 超過 期日 date age expiry overdue stale"},
  {3,"台帳検査 列間検査 列間比較 必須 空欄 重複 複合キー 形式 ip mac 日付 sha256 許可値 選択肢 表記ゆれ csv tsv validation audit"},
  {2,"開始終了照合 開始 終了 ログ イベント 時刻 所要時間 バックアップ ジョブ 対応 event pairing start end duration"},
  {2,"時系列件数集計 時間帯 日別 月別 時刻 ログ 件数 発生 傾向 time bucket histogram hourly daily monthly"},
  {2,"予定実績照合 定期処理 バックアップ ジョブ 実行 予定 実績 遅延 記録 時刻 照合 schedule audit planned actual timing"},
  {2,"バックアップ計測一覧 容量比 削減率 転送速度 件数 所要時間 backup metrics throughput capacity batch"},
  {4,"ip台帳分類 cidr ip ipv4 ipv6 ネットワーク 台帳 所属分類 最長一致 inventory subnet classify"},
  {3,"複数値の行展開 csv tsv セル分割 一覧 複数値 行展開 正規化 件数 explode split rows"},
  {3,"更新プログラム記録点検 wsus kb パッチ 端末 適用記録 状態別 端末別 対応候補 update inventory matrix"},
  {2,"定期記録の欠落点検 スナップショット バックアップ 間隔 予定枠 時刻 観測 snapshot cadence gap"},
  {3,"台帳の列伏字 csv tsv 個人情報 ホスト名 氏名 列削除 pseudonym column redact mask"},
  {0,"文章差分 テキスト差分 設定比較 行番号 順序 入れ替え diff text line"},
  {3,"数値許容差 基準値 実測値 増減 数値差 numeric tolerance measurement variance"},
  {4,"ポート範囲点検 tcp udp ポート番号 重複 port range overlap"},
  {3,"所属・権限の差分 グループ メンバー アクセス リスト AD ACL 権限 所属 membership relation permissions"},
  {2,"WindowsイベントXML イベントビューアー XML ログ イベント ID システム EventData Provider windows event xml"},
  {3,"表の標準化 列対応 列名 変換 提出形式 スキーマ 別名 ひな形 schema mapping normalize export alias template"},
  {3,"差し込み文 一括 下書き 案内 通知 台帳 定型文 文章 csv tsv mail merge batch draft"},
  {2,"復元時刻の照合 復元候補 スナップショット バックアップ 時点 世代 RPO restore point snapshot recovery"},
  {0,"文書の用語統一 表記ゆれ 一括置換 略称 説明文 校正 用語 glossary terminology replace document"},
  {3,"表の列プロファイル 列点検 分布 欠損 空白 重複 一意キー 候補 先頭ゼロ 型 csv tsv profiling column profile quality"},
  {2,"保存先容量推移 容量増減 日次 増加率 容量上限 到達目安 storage growth runway trend"},
  {4,"dns正逆引き照合 dns a aaaa ptr 正引き 逆引き 名前解決 fqdn ホスト名 ip 台帳 reverse forward audit"},
  {4,"ipv4プール記録点検 dhcp スコープ cidr 利用率 除外 台帳 未記録 アドレス 範囲 pool scope utilization inventory"},
  {3,"検証対象抽出 復元テスト 検証端末 台帳 サンプル抽出 部署 共有 フォルダ 分類 抽出 inspection sample stratified selection"},
  {3,"検証結果照合 検証結果 復元確認 実施記録 成否 未実施 記録なし inspection outcomes reconciliation"},
  {0,"文章の折り返し整形 PDF コピー 改行 文書 文章 結合 段落 line wrap reflow"},
  {3,"項目別ログ抽出 key value format-list 複数項目 見出し レコード キー値 抽出 record fields kv"},
  {3,"ソフトウェア版点検 バージョン 製品版 最低版 基準版 インベントリ version inventory audit"},
  {3,"容量単位一括換算 容量 バイト bytes TB TiB GB GiB 単位 正規化 capacity normalization"},
  {0,"見えない文字 点検 不可視文字 ゼロ幅 BOM 全角 半角 空白 NBSP Unicode 文字コード 文字化け bidi whitespace invisible audit"},
  {3,"多段見出し 平坦化 結合セル 表 台帳 Excel 複数行 ヘッダー 階層 空欄 列名 multirow header flatten merged cells"},
};
// Explicit pin preferences only. The page ids are stable; appending
// a tool never changes the meaning of existing pins. No use/visit history.
inline constexpr size_t kMaxToolPins=12;
inline std::vector<int> NormalizeToolPins(std::span<const int> source) {
  std::vector<int> out;
  for(int id:source){
    if(id<0||static_cast<size_t>(id)>=std::size(kToolNavigation)||
       std::find(out.begin(),out.end(),id)!=out.end())continue;
    out.push_back(id);if(out.size()>=kMaxToolPins)break;
  }
  return out;
}
inline bool ToggleToolPin(int id,std::vector<int>* pins) {
  if(!pins||id<0||static_cast<size_t>(id)>=std::size(kToolNavigation))return false;
  *pins=NormalizeToolPins(*pins);
  const auto it=std::find(pins->begin(),pins->end(),id);
  if(it!=pins->end()){pins->erase(it);return true;}
  if(pins->size()>=kMaxToolPins)return false;
  pins->push_back(id);return true;
}
inline std::string NavigationFold(std::string_view text) {
  std::string result;
  for(size_t i=0;i<text.size();++i){
    if(text.substr(i,3)=="\xe3\x80\x80"){result+=' ';i+=2;continue;}
    char c=text[i];
    // Japanese IME often leaves ASCII search terms at full width. Only
    // those exact characters are folded; kana/kanji/other Unicode stay.
    if(i+2<text.size()&&static_cast<unsigned char>(c)==0xef){
      const auto b=static_cast<unsigned char>(text[i+1]),x=static_cast<unsigned char>(text[i+2]);
      int ascii=-1;
      if(b==0xbc&&x>=0x81&&x<=0xbf)ascii=0x20+x-0x80;
      else if(b==0xbd&&x>=0x80&&x<=0x9e)ascii=0x60+x-0x80;
      if(ascii>=0){c=static_cast<char>(ascii);i+=2;}
    }
    if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    if(c=='\t'||c=='\n'||c=='\r')c=' ';
    result+=c;
  }
  return result;
}
inline std::vector<int> FindToolNavigation(int group,std::string_view query) {
  std::vector<int> result;
  if(group < -1 || group>4 || query.size()>512)return result;
  const std::string folded=NavigationFold(query);
  std::vector<std::string_view> tokens;
  std::string_view rest=folded;
  while(!rest.empty()){
    if(rest.front()==' '){rest.remove_prefix(1);continue;}
    const auto end=rest.find(' ');tokens.push_back(rest.substr(0,end));
    if(end==std::string_view::npos)break;
    rest.remove_prefix(end+1);
  }
  for(size_t i=0;i<std::size(kToolNavigation);++i){
    const auto& entry=kToolNavigation[i];
    if(group!=-1&&entry.group!=group)continue;
    const std::string_view terms=entry.terms;
    if(std::all_of(tokens.begin(),tokens.end(),[&](std::string_view t){
      return terms.find(t)!=std::string_view::npos;
    }))result.push_back(static_cast<int>(i));
  }
  return result;
}
// Only stable page IDs visited in this open dialog, not searches,
// field text, timestamps, counts, file or clipboard contents.
inline constexpr size_t kMaxRecentTools=8;
inline std::vector<int> NormalizeRecentTools(std::span<const int> source){
  std::vector<int> out;
  for(int id:source){
    if(id<0||static_cast<size_t>(id)>=std::size(kToolNavigation)||
       std::find(out.begin(),out.end(),id)!=out.end())continue;
    out.push_back(id);if(out.size()>=kMaxRecentTools)break;
  }
  return out;
}
inline bool RememberRecentTool(int id,std::vector<int>* recent){
  if(!recent||id<0||static_cast<size_t>(id)>=std::size(kToolNavigation))return false;
  auto next=NormalizeRecentTools(*recent);
  next.erase(std::remove(next.begin(),next.end(),id),next.end());
  next.insert(next.begin(),id);
  if(next.size()>kMaxRecentTools)next.resize(kMaxRecentTools);
  *recent=std::move(next);return true;
}
inline std::vector<int> FindRecentToolNavigation(std::span<const int> recent,std::string_view query){
  const auto matching=FindToolNavigation(-1,query);
  auto rows=NormalizeRecentTools(recent);
  rows.erase(std::remove_if(rows.begin(),rows.end(),[&](int id){
    return std::find(matching.begin(),matching.end(),id)==matching.end();}),rows.end());
  return rows;
}
inline std::vector<int> FindPinnedToolNavigation(std::span<const int> pins,std::string_view query) {
  const auto matching=FindToolNavigation(-1,query);
  auto out=NormalizeToolPins(pins);
  out.erase(std::remove_if(out.begin(),out.end(),[&](int id){
    return std::find(matching.begin(),matching.end(),id)==matching.end();}),out.end());
  return out;
}


struct Phrase {
  const char* key;
  const char* value;
  const char* category;
};
inline constexpr Phrase kTemplates[] = {
    {"ていけい", "お世話になっております。", "挨拶"},
    {"ていけい", "ご確認のほどよろしくお願いいたします。", "確認"},
    {"ていけい", "ありがとうございます。", "お礼"},
    {"ていけいおつかれ", "お疲れ様です。", "挨拶"},
    {"ていけいおせわ", "いつもお世話になっております。", "挨拶"},
    {"ていけいかくにん", "ご確認のほどよろしくお願いいたします。", "確認"},
    {"ていけいおれい", "ご対応いただきありがとうございます。", "お礼"},
    {"ていけいかんりょう", "対応が完了いたしました。", "対応完了"},
    {"ていけいしょうち", "承知いたしました。", "確認"},
    {"ていけいへんしん", "ご返信ありがとうございます。", "お礼"},
    {"ていけいいらい", "お手数ですが、ご対応をお願いいたします。", "依頼"},
    {"ていけいおわび", "ご不便をおかけし、申し訳ございません。", "お詫び"},
    {"ていけいしょうがい", "現在、障害の原因と影響範囲を調査しております。", "障害報告"},
    {"ていけいにってい", "ご都合のよい日時をいくつかお知らせいただけますか。", "日程調整"},
};

// Natural-reading seeds; personal entries use exactly the same dynamic
// prefix path. These are completions, not spelling corrections.
inline constexpr Phrase kInlinePhrases[] = {
    {"おつかれさまです", "お疲れ様です。", "挨拶"},
    {"いつもおせわになっております", "いつもお世話になっております。", "挨拶"},
    {"おせわになっております", "お世話になっております。", "挨拶"},
    {"ごかくにんのほどよろしくおねがいいたします", "ご確認のほどよろしくお願いいたします。", "確認"},
    {"ごかくにんいただきありがとうございます", "ご確認いただきありがとうございます。", "確認"},
    {"しょうしょうおまちください", "少々お待ちください。", "確認"},
    {"ごたいおういただきありがとうございます", "ご対応いただきありがとうございます。", "お礼"},
    {"おてすうですがごかくにんをおねがいいたします", "お手数ですが、ご確認をお願いいたします。", "依頼"},
    {"おてすうですがごたいおうをおねがいいたします", "お手数ですが、ご対応をお願いいたします。", "依頼"},
    {"しゅうせいがかんりょうしました", "修正が完了しました。", "完了"},
    {"どうさかくにんがかんりょうしました", "動作確認が完了しました。", "完了"},
    {"かくにんしたところもんだいありませんでした", "確認したところ、問題ありませんでした。", "結果"},
    {"げんざいげんいんをちょうさしています", "現在、原因を調査しています。", "障害"},
    {"げんざいえいきょうはんいをかくにんしています", "現在、影響範囲を確認しています。", "障害"},
    {"かくにんできしだいごれんらくいたします", "確認でき次第、ご連絡いたします。", "連絡"},
    {"おりかえしごれんらくいたします", "折り返しご連絡いたします。", "連絡"},
    {"ごつごうのよいにちじをおしえてください", "ご都合のよい日時を教えてください。", "日程"},
    {"ごふべんをおかけしもうしわけございません", "ご不便をおかけし、申し訳ございません。", "お詫び"},
    {"ひきつづきよろしくおねがいいたします", "引き続きよろしくお願いいたします。", "結び"},
    {"よろしくおねがいいたします", "よろしくお願いいたします。", "結び"},
};

inline bool InlineKanaReading(std::string_view key,size_t min_bytes) {
  // Restrict to ordinary UTF-8 hiragana and internal prolonged sound marks,
  // not partial romaji, code, URLs,
  // digits, katakana or arbitrary text. Every valid hiragana is 3 bytes.
  if (key.size() < min_bytes || key.size() > 192 || key.size() % 3) return false;
  for (size_t i = 0; i < key.size(); i += 3) {
    const auto c0 = static_cast<unsigned char>(key[i]);
    const auto c1 = static_cast<unsigned char>(key[i + 1]);
    const auto c2 = static_cast<unsigned char>(key[i + 2]);
    if (i != 0 && c0 == 0xe3 && c1 == 0x83 && c2 == 0xbc) continue;
    if (c0 != 0xe3 ||
        !((c1 == 0x81 && c2 >= 0x81 && c2 <= 0xbf) ||
          (c1 == 0x82 && c2 >= 0x80 && c2 <= 0x96))) return false;
  }
  return true;
}

inline bool InlineReading(std::string_view key) {
  return InlineKanaReading(key,12);
}
inline bool InlineClauseMark(std::string_view c){
  return c=="、"||c=="。"||c=="？"||c=="！"||
         c==","||c=="，"||c=="."||c=="．"||c=="?"||c=="!";
}
// Recognize only exact supported punctuation bytes, never reinterpret
// decimal, ASCII word, URL, or code input as an ordinary clause.
inline size_t InlineClauseMarkLength(std::string_view s,size_t at){
  if(at>=s.size())return 0;
  if(InlineClauseMark(s.substr(at,1)))return 1;
  if(at+3<=s.size()&&InlineClauseMark(s.substr(at,3)))return 3;
  return 0;
}
// An uncommitted, fully resolved composition only. Every non-mark chunk
// must remain ordinary hiragana. ASCII punctuation is a delimiter only
// between such chunks; mixed technical identifiers are excluded.
inline std::optional<size_t> PunctuatedInlineStart(std::string_view key,size_t key_limit=192){
  if(key.size()>key_limit)return std::nullopt;
  size_t start=0;
  for(size_t i=0;i<key.size();){
    const auto n=InlineClauseMarkLength(key,i);
    if(!n){++i;continue;}
    if(!InlineKanaReading(key.substr(start,i-start),3))return std::nullopt;
    start=i+n;i+=n;
  }
  if(start==0||!InlineReading(key.substr(start)))return std::nullopt;
  return start;
}
// Caller additionally verifies native UTF-8 and scripts. Match every mark
// in sequence with its EXACT width and require nonempty text on both sides.
// The copied native prefix is never normalized or reconstructed.
inline std::optional<size_t> PunctuatedNativeStart(std::string_view typed,
    std::string_view native,size_t key_limit=192,size_t value_limit=216){
  if(!PunctuatedInlineStart(typed,key_limit)||native.empty()||native.size()>value_limit)
    return std::nullopt;
  std::vector<std::string_view> marks;
  for(size_t i=0;i<typed.size();){
    const auto n=InlineClauseMarkLength(typed,i);
    if(n){marks.push_back(typed.substr(i,n));i+=n;}else ++i;
  }
  size_t count=0,start=0;
  for(size_t i=0;i<native.size();){
    const auto n=InlineClauseMarkLength(native,i);
    if(!n){++i;continue;}
    if(i==start||count>=marks.size()||native.substr(i,n)!=marks[count++])return std::nullopt;
    start=i+n;i+=n;
  }
  if(count!=marks.size()||start>=native.size())return std::nullopt;
  return start;
}

// A long *punctuated* uncommitted composition may use the ordinary final
// clause predictor, but only at maximum mode and with a bounded, exact
// native unit witness. No history, unsegmented guess or mid-unit rewrite.
inline constexpr size_t kLongInlineKeyBytes=432;
inline constexpr size_t kLongInlineValueBytes=576;
inline constexpr size_t kLongInlineUnits=24;
struct InlineNativeUnit {
  std::string_view key,value,content_key={},content_value={};
};
inline bool ExactPunctuatedUnitWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units) {
  if(typed.size()>kLongInlineKeyBytes||
     native.size()>kLongInlineValueBytes||units.size()<2||units.size()>kLongInlineUnits)
    return false;
  const auto key_suffix=PunctuatedInlineStart(typed,kLongInlineKeyBytes);
  const auto value_suffix=PunctuatedNativeStart(typed,native,kLongInlineKeyBytes,kLongInlineValueBytes);
  if(!key_suffix||!value_suffix)return false;
  size_t ka=0,va=0;
  bool final_boundary=false;
  for(const auto& u:units){
    if(u.key.empty()||u.value.empty()||ka>typed.size()||va>native.size()||
       u.key.size()>typed.size()-ka||u.value.size()>native.size()-va||
       typed.substr(ka,u.key.size())!=u.key||native.substr(va,u.value.size())!=u.value)
      return false;
    if(ka==*key_suffix&&va==*value_suffix)final_boundary=true;
    // Each punctuation must be witnessed by an actual native unit ending
    // at that mark (a standalone mark also qualifies). It is not enough
    // that the total strings happen to contain matching punctuation.
    auto terminal_mark=[](std::string_view s)->std::optional<std::string_view>{
      std::string_view result;
      for(size_t i=0;i<s.size();){
        const auto n=InlineClauseMarkLength(s,i);
        if(!n){++i;continue;}
        if(i+n!=s.size()||!result.empty())return std::nullopt;
        result=s.substr(i,n);i+=n;
      }
      return result;
    };
    const auto km=terminal_mark(u.key),vm=terminal_mark(u.value);
    if(!km||!vm||*km!=*vm)return false;
    auto lexical=u.key.substr(0,u.key.size()-km->size());
    if(!lexical.empty()&&!InlineKanaReading(lexical,3))return false;
    if(lexical.empty()&&km->empty())return false;
    ka+=u.key.size();va+=u.value.size();
  }
  return final_boundary&&ka==typed.size()&&va==native.size();
}

inline bool LongPunctuatedWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units){
  return typed.size()>192&&ExactPunctuatedUnitWitness(typed,native,units);
}
// Arabic digits in an already converted native prefix (e.g. 12月5日) are
// copied, never inferred from a raw numeric/technical key. Require exact
// fully authored kana reading and complete witness for every native unit.
inline bool InlineNativeHasDigits(std::string_view s){
  for(size_t i=0;i<s.size();++i){
    const auto c=static_cast<unsigned char>(s[i]);
    if(c>='0'&&c<='9')return true;
    if(i+3<=s.size()&&c==0xef&&static_cast<unsigned char>(s[i+1])==0xbc&&
       static_cast<unsigned char>(s[i+2])>=0x90&&static_cast<unsigned char>(s[i+2])<=0x99)return true;
  }
  return false;
}
inline bool NumericPunctuatedPrefixWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units){
  const auto suffix=PunctuatedNativeStart(typed,native,kLongInlineKeyBytes,kLongInlineValueBytes);
  if(!suffix||!InlineNativeHasDigits(native.substr(0,*suffix))||
     InlineNativeHasDigits(native.substr(*suffix))||
     !ExactPunctuatedUnitWitness(typed,native,units))return false;
  size_t va=0;
  for(const auto& u:units){
    if(InlineNativeHasDigits(u.value)&&(va>=*suffix||u.value.size()>*suffix-va))return false;
    va+=u.value.size();
  }
  return true;
}

// An already-converted, explicitly authored IT term in an earlier native
// clause may be retained. Only exact catalog reading/surface pairs qualify;
// arbitrary Latin text, identifiers, case changes or inferred boundaries
// are not allowed. Spaces are permitted only inside a witnessed term.
inline bool InlineNativeHasTechnicalAscii(std::string_view s) {
  for(unsigned char c:s)if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||c==' ')return true;
  return false;
}
// An exact ordinary native unit, not a name inferred from adjacent text.
template<class ExactLookup>
inline bool KnownTechnicalNativeUnit(const InlineNativeUnit& unit,ExactLookup exact_lookup) {
  constexpr std::string_view particles[]={"","を","が","は","で","に","の","と","へ","から","まで","について","では","にて"};
  auto without_mark=[](std::string_view s){
    for(size_t len:{3u,1u})if(s.size()>=len&&InlineClauseMark(s.substr(s.size()-len)))return s.substr(0,s.size()-len);
    return s;
  };
  const auto key=without_mark(unit.key),value=without_mark(unit.value);
  if(exact_lookup(key,value))return true;
  if(unit.content_key.empty()||unit.content_value.empty()||
     !key.starts_with(unit.content_key)||!value.starts_with(unit.content_value)||
     !exact_lookup(unit.content_key,unit.content_value))return false;
  const auto rest=key.substr(unit.content_key.size());
  return rest==value.substr(unit.content_value.size())&&
     std::find(std::begin(particles),std::end(particles),rest)!=std::end(particles);
}
// Same explicit IT witness without punctuation. Require the final native
// unit to be ordinary Japanese, all bytes accounted for, and the exact
// authored hiragana reading. Never guess a term boundary or raw Latin text.
inline bool ExactUnpunctuatedUnits(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units) {
  if(!InlineReading(typed)||native.empty()||native.size()>216||
     units.size()<2||units.size()>8)return false;
  size_t ka=0,va=0;
  for(const auto& unit:units){
    if(unit.key.empty()||unit.value.empty()||!InlineKanaReading(unit.key,3)||
       unit.content_key.empty()||unit.content_value.empty()||
       !unit.key.starts_with(unit.content_key)||!unit.value.starts_with(unit.content_value)||
       unit.key.size()>typed.size()-ka||unit.value.size()>native.size()-va||
       typed.substr(ka,unit.key.size())!=unit.key||native.substr(va,unit.value.size())!=unit.value)return false;
    ka+=unit.key.size();va+=unit.value.size();
  }
  return ka==typed.size()&&va==native.size();
}
template<class ExactLookup>
inline bool UnpunctuatedTechnicalWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units,ExactLookup exact_lookup) {
  if(!ExactUnpunctuatedUnits(typed,native,units)||InlineNativeHasTechnicalAscii(units.back().value))return false;
  bool known=false;
  for(const auto& unit:units){
    if(InlineNativeHasTechnicalAscii(unit.value)){
      if(!KnownTechnicalNativeUnit(unit,exact_lookup))return false;
      known=true;
    }
  }
  return known;
}
// Dates, counts and quantities already converted by the native dictionary
// can remain in previous units without a comma. The final unit must be
// separately witnessed and entirely nonnumeric. Never infer a raw number.
inline bool UnpunctuatedNumericWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units) {
  return ExactUnpunctuatedUnits(typed,native,units)&&
      InlineNativeHasDigits(native)&&!InlineNativeHasDigits(units.back().value)&&
      !InlineNativeHasTechnicalAscii(units.back().value);
}

// A mixed native prefix is already fully authored and exactly witnessed.
// Identify the first independent ordinary unit after the last mixed one;
// a dictionary-proven predicate may be extended in that suffix only.
template<class ExactLookup>
inline std::optional<std::pair<size_t,size_t>> UnpunctuatedMixedSuffix(
    std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units,ExactLookup exact_lookup,bool technical_enabled) {
  const bool technical=InlineNativeHasTechnicalAscii(native);
  const bool numeric=InlineNativeHasDigits(native);
  if((!technical&&!numeric)||(technical&&!technical_enabled)||
     (technical&&!UnpunctuatedTechnicalWitness(typed,native,units,exact_lookup))||
     (numeric&&!UnpunctuatedNumericWitness(typed,native,units)))return std::nullopt;
  size_t ka=0,va=0,last_key=0,last_value=0;
  for(const auto& unit:units){
    ka+=unit.key.size();va+=unit.value.size();
    if(InlineNativeHasTechnicalAscii(unit.value)||InlineNativeHasDigits(unit.value)){
      last_key=ka;last_value=va;
    }
  }
  if(!last_key||!last_value||last_key>=typed.size()||last_value>=native.size()||
     !InlineReading(typed.substr(last_key)))return std::nullopt;
  return std::pair{last_key,last_value};
}
// A collapsed native grammatical repair can preserve an earlier mixed
// date/IT prefix only when the independently converted final stem starts
// after every mixed unit, followed by at least one wholly raw kana unit.
template<class ExactLookup>
inline std::optional<std::pair<size_t,size_t>> MixedCollapsedGrammarWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units,ExactLookup exact_lookup,bool technical_enabled) {
  const auto mixed=UnpunctuatedMixedSuffix(typed,native,units,exact_lookup,technical_enabled);
  if(!mixed)return std::nullopt;
  size_t end=units.size();
  while(end>0&&units[end-1].key==units[end-1].value&&
        InlineKanaReading(units[end-1].key,3))--end;
  if(end==0||end==units.size())return std::nullopt;
  const auto& stem=units[end-1];
  if(stem.content_key.size()<6||stem.content_key==stem.content_value||
     !InlineKanaReading(stem.content_key,3)||InlineNativeHasTechnicalAscii(stem.value)||
     InlineNativeHasDigits(stem.value))return std::nullopt;
  size_t ka=0,va=0;
  for(size_t i=0;i+1<end;++i){ka+=units[i].key.size();va+=units[i].value.size();}
  return ka>=mixed->first&&va>=mixed->second?mixed:std::nullopt;
}
template<class ExactLookup>
inline bool TechnicalPunctuatedPrefixWitness(std::string_view typed,std::string_view native,
    std::span<const InlineNativeUnit> units,ExactLookup exact_lookup) {
  const auto suffix=PunctuatedNativeStart(typed,native,kLongInlineKeyBytes,kLongInlineValueBytes);
  if(!suffix||!InlineNativeHasTechnicalAscii(native.substr(0,*suffix))||
     InlineNativeHasTechnicalAscii(native.substr(*suffix))||
     !ExactPunctuatedUnitWitness(typed,native,units))return false;
  size_t offset=0;bool seen=false;
  for(const auto& unit:units){
    if(InlineNativeHasTechnicalAscii(unit.value)){
      if(offset>=*suffix||unit.value.size()>*suffix-offset)return false;
      if(!KnownTechnicalNativeUnit(unit,exact_lookup))return false;
      seen=true;
    }
    offset+=unit.value.size();
  }
  return seen;
}

class InlinePhraseCollector {
 public:
  explicit InlinePhraseCollector(std::string_view typed) : typed_(typed) {}
  void Offer(std::string_view reading, std::string_view value) {
    if (values_.size() >= 3 || !InlineReading(typed_) ||
        !InlineReading(reading) || reading.size() <= typed_.size() ||
        !reading.starts_with(typed_) || value.empty() || value.size() > 240 ||
        value.find("{{") != value.npos) return;
    for (unsigned char byte : value) {
      if (byte < 0x20 || byte == 0x7f) return;
    }
    if (std::find(values_.begin(), values_.end(), value) == values_.end()) {
      values_.emplace_back(value);
      readings_.emplace_back(reading);
    }
  }
  const std::vector<std::string>& values() const { return values_; }
  const std::vector<std::string>& readings() const { return readings_; }
 private:
  std::string typed_;
  std::vector<std::string> values_;
  std::vector<std::string> readings_;
};

// Explicitly registered static personal phrases only. A physical internal
// repeat or adjacent swap may repair a still-unfinished kana prefix. A
// uniquely anchored single missing kana is a fallback for longer reads.
// A final fallback accepts one explicit voicing/small-kana pair only, with
// three witnessed kana on both sides; never a general substitution or
// complete reading. Existing exact and native
// converted surfaces take priority in the caller.
struct PersonalPhrasePrefix {
  std::string_view reading,value;
  bool favorite=false;
};
// A partially authored registered phrase after an exactly witnessed
// native mixed prefix. Native boundaries and an actual attached connector
// are required; earlier text is copied unchanged. Shared by exact prediction
// and the separate explicit user-phrase typo fallback.
inline std::vector<std::pair<size_t,size_t>> MixedRegisteredSuffixBoundaries(
    std::string_view typed,std::string_view native,std::span<const InlineNativeUnit> units,
    std::pair<size_t,size_t> mixed_end) {
  if(!ExactUnpunctuatedUnits(typed,native,units))return {};
  std::vector<std::pair<size_t,size_t>> boundaries;
  constexpr std::string_view connectors[]={"ので","のですが","ですが","ますが","ましたが","けれど","けれども",
    "ならば","したら","でしたら","ましたら","までに","について","にて","から","まで","の","を","に","で","へ","は","が","と"};
  size_t ka=0,va=0;
  std::pair<size_t,size_t> actual_mixed_end{};
  for(const auto& unit:units){
    ka+=unit.key.size();va+=unit.value.size();
    if(InlineNativeHasDigits(unit.value)||InlineNativeHasTechnicalAscii(unit.value))actual_mixed_end={ka,va};
  }
  if(actual_mixed_end!=mixed_end||!mixed_end.first||!mixed_end.second)return {};
  ka=0;va=0;
  for(size_t i=0;i+1<units.size();++i){
    const auto& unit=units[i];ka+=unit.key.size();va+=unit.value.size();
    if(ka<mixed_end.first||va<mixed_end.second)continue;
    // A real functional suffix after the independent content, not a
    // guessed connector based on the last character of a lexical noun.
    const auto k=unit.key.substr(unit.content_key.size());
    const auto v=unit.value.substr(unit.content_value.size());
    const bool explicit_connector=std::find(std::begin(connectors),std::end(connectors),k)!=std::end(connectors)&&k==v;
    const bool separate_connector=unit.key==unit.value&&
      std::find(std::begin(connectors),std::end(connectors),unit.key)!=std::end(connectors);
    if(!explicit_connector&&!separate_connector)continue;
    const auto tail=typed.substr(ka),surface=native.substr(va);
    if(!InlineReading(tail)||surface.empty()||InlineNativeHasDigits(surface)||
       InlineNativeHasTechnicalAscii(surface))continue;
    boundaries.emplace_back(ka,va);
  }
  return boundaries;
}
inline void OfferRegisteredAfterMixedPrefix(std::string_view typed,
    std::string_view native,std::span<const InlineNativeUnit> units,
    std::pair<size_t,size_t> mixed_end,std::span<const PersonalPhrasePrefix> entries,
    InlinePhraseCollector* collector) {
  if(!collector||entries.empty()||entries.size()>500)return;
  for(const auto& [ka,va]:MixedRegisteredSuffixBoundaries(typed,native,units,mixed_end)){
    const auto tail=typed.substr(ka),surface=native.substr(va);
    InlinePhraseCollector suffix(tail);
    for(bool favorite:{true,false})for(const auto& entry:entries){
      if(entry.favorite!=favorite||entry.value.empty()||
         (surface!=tail&&!entry.value.starts_with(surface)))continue;
      if(ka+entry.reading.size()>192||va+entry.value.size()>240)continue;
      suffix.Offer(entry.reading,entry.value);
    }
    const auto count=collector->values().size();
    for(size_t j=0;j<suffix.values().size();++j)
      collector->Offer(std::string(typed.substr(0,ka))+suffix.readings()[j],
          std::string(native.substr(0,va))+suffix.values()[j]);
    // Prefer the longest exact witnessed phrase reading, then favorites.
    if(collector->values().size()!=count)return;
  }
}

inline std::vector<std::string> PersonalTypoPhrasePredictions(
    std::string_view typed,std::string_view native,
    std::span<const PersonalPhrasePrefix> entries) {
  constexpr size_t k=3;
  if(typed!=native||!InlineReading(typed)||typed.size()<6*k||typed.size()>96||
     entries.empty()||entries.size()>500)return {};
  for(const auto& seed:kInlinePhrases)
    if(std::string_view(seed.key).starts_with(typed))return {};
  for(const auto& seed:kTemplates)
    if(std::string_view(seed.key).starts_with(typed))return {};
  for(const auto& e:entries)
    if(InlineReading(e.reading)&&e.reading.starts_with(typed))return {};
  std::set<std::string> corrected;
  for(size_t i=2*k;i+2*k<typed.size();i+=k){
    if(i>=3*k&&typed.substr(i,k)==typed.substr(i-k,k))
      corrected.emplace(std::string(typed.substr(0,i))+std::string(typed.substr(i+k)));
    if(i+4*k<=typed.size()&&typed.substr(i,k)!=typed.substr(i+k,k)){
      std::string swap(typed);
      for(size_t j=0;j<k;++j)std::swap(swap[i+j],swap[i+k+j]);
      corrected.insert(std::move(swap));
    }
  }
  std::string prefix;
  for(const auto& c:corrected)for(const auto& e:entries){
    if(!InlineReading(e.reading)||!e.reading.starts_with(c))continue;
    // Exact or one-kana-short reading after repair is not an unfinished
    // two-kana completion; don't offer anything under that ambiguity.
    if(e.reading.size()<c.size()+2*k)return {};
    if(!prefix.empty()&&prefix!=c)return {};
    prefix=c;
  }
  // Preserve the repeat/swap candidate and ambiguity behavior above.
  // Only if no such prefix exists, match one omitted kana directly against
  // the user's registered readings; do not enumerate or infer vocabulary.
  if(prefix.empty()&&typed.size()>=9*k&&typed.size()+k<=96){
    for(const auto& e:entries){
      if(!InlineReading(e.reading)||e.reading.size()<typed.size()+k)continue;
      const auto repaired=e.reading.substr(0,typed.size()+k);
      bool hit=false;
      for(size_t i=3*k;i+3*k<=typed.size();i+=k){
        if(repaired.substr(0,i)==typed.substr(0,i)&&repaired.substr(i+k)==typed.substr(i)){
          hit=true;break;
        }
      }
      if(!hit)continue;
      // A complete or only one-kana-short registration is ambiguous; it
      // can be a real reading, not a safe unfinished completion.
      if(e.reading.size()<repaired.size()+2*k)return {};
      if(!prefix.empty()&&prefix!=repaired)return {};
      prefix.assign(repaired);
    }
  }
  // After repeat/swap and omission have had their original priority,
  // accept another user-owned unfinished reading only when one witnessed
  // kana differs by a standard modifier (dakuten, handakuten, small kana).
  // The word itself is never inferred, and a complete/one-short reading
  // or competing repaired prefix blocks every alternative.
  if(prefix.empty()&&typed.size()>=8*k){
    const auto modifier=[](std::string_view a,std::string_view b){
      if(a==b||a.size()!=k||b.size()!=k)return false;
      for(std::string_view group:{"かが","きぎ","くぐ","けげ","こご",
          "さざ","しじ","すず","せぜ","そぞ","ただ","ちぢ","つづ","てで","とど",
          "はばぱ","ひびぴ","ふぶぷ","へべぺ","ほぼぽ",
          "あぁ","いぃ","うぅ","えぇ","おぉ","やゃ","ゆゅ","よょ","つっ","わゎ","うゔ"}){
        bool has_a=false,has_b=false;
        for(size_t i=0;i<group.size();i+=k){
          has_a|=group.substr(i,k)==a;has_b|=group.substr(i,k)==b;
        }
        if(has_a&&has_b)return true;
      }
      return false;
    };
    for(const auto& e:entries){
      if(!InlineReading(e.reading)||e.reading.size()<typed.size())continue;
      const auto repaired=e.reading.substr(0,typed.size());
      if(repaired==typed)continue; // already blocked by exact-reading check
      size_t i=0;
      while(i<typed.size()&&typed.substr(i,k)==repaired.substr(i,k))i+=k;
      if(i<3*k||i+4*k>typed.size()||
         !modifier(typed.substr(i,k),repaired.substr(i,k))||
         typed.substr(i+k)!=repaired.substr(i+k))continue;
      if(e.reading.size()<repaired.size()+2*k)return {};
      if(!prefix.empty()&&prefix!=repaired)return {};
      prefix.assign(repaired);
    }
  }
  if(prefix.empty())return {};
  InlinePhraseCollector picks(prefix);
  for(bool favorite:{true,false})for(const auto& e:entries)
    if(e.favorite==favorite)picks.Offer(e.reading,e.value);
  return picks.values();
}

// A complete, explicitly registered static phrase may also be offered as
// an optional correction when its entire unresolved reading differs by
// exactly one witnessed internal edit. Keep this separate from prefix
// completion: a one-kana-short or longer alternative is an ambiguity,
// not permission to complete untyped text.
inline bool PersonalFullPhraseEdit(std::string_view typed,std::string_view target) {
  constexpr size_t k=3,anchor=3*k;
  if(!InlineReading(typed)||!InlineReading(target)||
     typed.size()<8*k||target.size()<8*k||typed.size()>96||target.size()>96||typed==target)return false;
  if(typed.size()==target.size()+k){
    for(size_t i=anchor;i+k+anchor<=typed.size();i+=k)
      if((typed.substr(i,k)==typed.substr(i-k,k)||typed.substr(i,k)==typed.substr(i+k,k))&&
         typed.substr(0,i)==target.substr(0,i)&&typed.substr(i+k)==target.substr(i))return true;
    return false;
  }
  if(target.size()==typed.size()+k){
    for(size_t i=anchor;i+anchor<=typed.size();i+=k)
      if(target.substr(0,i)==typed.substr(0,i)&&target.substr(i+k)==typed.substr(i))return true;
    return false;
  }
  if(typed.size()!=target.size())return false;
  size_t i=0;
  while(i<typed.size()&&typed.substr(i,k)==target.substr(i,k))i+=k;
  if(i<anchor||i+k+anchor>typed.size())return false;
  if(i+2*k+anchor<=typed.size()&&typed.substr(i,k)==target.substr(i+k,k)&&
     typed.substr(i+k,k)==target.substr(i,k)&&typed.substr(i+2*k)==target.substr(i+2*k))return true;
  if(typed.substr(i+k)!=target.substr(i+k))return false;
  for(std::string_view group:{"かが","きぎ","くぐ","けげ","こご",
        "さざ","しじ","すず","せぜ","そぞ","ただ","ちぢ","つづ","てで","とど",
        "はばぱ","ひびぴ","ふぶぷ","へべぺ","ほぼぽ",
        "あぁ","いぃ","うぅ","えぇ","おぉ","やゃ","ゆゅ","よょ","つっ","わゎ","うゔ"}){
    bool x=false,y=false;
    for(size_t b=0;b<group.size();b+=k){
      x|=group.substr(b,k)==typed.substr(i,k);y|=group.substr(b,k)==target.substr(i,k);
    }
    if(x&&y)return true;
  }
  return false;
}
inline std::vector<std::string> PersonalCompletePhraseCorrection(
    std::string_view typed,std::string_view native,
    std::span<const PersonalPhrasePrefix> entries) {
  constexpr size_t k=3;
  if(typed!=native||!InlineReading(typed)||typed.size()<8*k||typed.size()>96||
     entries.empty()||entries.size()>500)return {};
  for(const auto& seed:kInlinePhrases)
    if(std::string_view(seed.key).starts_with(typed))return {};
  for(const auto& seed:kTemplates)
    if(std::string_view(seed.key).starts_with(typed))return {};
  for(const auto& e:entries)
    if(InlineReading(e.reading)&&e.reading.starts_with(typed))return {};
  std::string_view reading,value;
  for(const auto& e:entries){
    if(!InlineReading(e.reading))continue;
    for(size_t n:{typed.size()-k,typed.size(),typed.size()+k}){
      if(n>e.reading.size()||n>96||!PersonalFullPhraseEdit(typed,e.reading.substr(0,n)))continue;
      // Any competing unfinished registration or picker-only body is
      // evidence of ambiguity, even if its value cannot be predicted.
      if(n!=e.reading.size()||e.value.empty()||e.value.size()>240||
         e.value.find("{{")!=e.value.npos)return {};
      for(unsigned char c:e.value)if(c<0x20||c==0x7f)return {};
      if(!reading.empty()&&(reading!=e.reading||value!=e.value))return {};
      reading=e.reading;value=e.value;
    }
  }
  return reading.empty()?std::vector<std::string>{}:std::vector<std::string>{std::string(value)};
}

// After a separately witnessed, fully typed native clause boundary, the
// same explicit registered-phrase rescue can preserve the entire native
// prefix and amend only an unresolved final suffix. No inferred offsets.
inline std::vector<std::string> PersonalPhraseCorrectionsWithNativePrefix(
    std::string_view typed,std::string_view native,std::string_view prefix,
    std::span<const PersonalPhrasePrefix> entries) {
  if(prefix.size()>native.size()||!native.starts_with(prefix)||
     native.substr(prefix.size())!=typed||prefix.size()>240)return {};
  auto out=PersonalTypoPhrasePredictions(typed,typed,entries);
  if(out.empty())out=PersonalCompletePhraseCorrection(typed,typed,entries);
  std::vector<std::string> result;
  for(auto& value:out)
    if(prefix.size()+value.size()<=240)result.push_back(std::string(prefix)+value);
  return result;
}

// A real mixed prefix plus connector may retain exact native text while
// repairing ONLY the still-raw registered suffix. Exact/native predictions
// already took priority in the caller. Require one unambiguous boundary;
// if two disjoint suffixes could be repaired, keep the native top alone.
template<class CanRepair>
inline std::vector<std::string> PersonalCorrectionAfterMixedPrefix(
    std::string_view typed,std::string_view native,std::span<const InlineNativeUnit> units,
    std::pair<size_t,size_t> mixed_end,std::span<const PersonalPhrasePrefix> entries,
    CanRepair can_repair) {
  if(entries.empty()||entries.size()>500)return {};
  std::vector<std::string> result;
  const auto boundaries=MixedRegisteredSuffixBoundaries(typed,native,units,mixed_end);
  // An explicit exact registration (including a picker-only body) or
  // catalog reading at any jointly eligible raw boundary wins over rescue.
  for(const auto& [ka,va]:boundaries){
    const auto tail=typed.substr(ka);
    if(native.substr(va)!=tail||tail.size()<18||tail.size()>96)continue;
    if(!can_repair(tail))return {};
    for(const auto& e:entries)
      if(InlineReading(e.reading)&&e.reading.starts_with(tail))return {};
    for(const auto& e:kInlinePhrases)
      if(std::string_view(e.key).starts_with(tail))return {};
    for(const auto& e:kTemplates)
      if(std::string_view(e.key).starts_with(tail))return {};
  }
  for(const auto& [ka,va]:boundaries){
    const auto tail=typed.substr(ka);
    if(native.substr(va)!=tail||tail.size()<18||tail.size()>96)continue;
    const auto fixes=PersonalPhraseCorrectionsWithNativePrefix(tail,native,native.substr(0,va),entries);
    if(fixes.empty())continue;
    if(!result.empty())return {};
    result=fixes;
  }
  return result;
}

// Productive continuation of unfinished grammatical endings. Unlike fixed
// catalog phrases, this works with an arbitrary already-converted subject or
// verb. Match both the authored reading and the native candidate surface,
// then append only the missing suffix. No rewriting of the typed clause.
struct SentenceContinuation {
  std::string_view reading_tail;
  std::string_view surface_tail;
  std::string_view append_reading;
  std::string_view append_surface;
};
inline constexpr SentenceContinuation kSentenceContinuations[] = {
    {"していま", "していま", "す", "す。"},
    {"していま", "していま", "した", "した。"},
    {"しておりま", "しておりま", "す", "す。"},
    {"しておりま", "しておりま", "した", "した。"},
    {"いたしま", "いたしま", "す", "す。"},
    {"いたしま", "いたしま", "した", "した。"},
    {"となりま", "となりま", "す", "す。"},
    {"でございま", "でございま", "す", "す。"},
    {"いただけま", "いただけま", "すか", "すか。"},
    {"してくださ", "してくださ", "い", "い。"},
    {"していただ", "していただ", "けますか", "けますか。"},
    {"していただ", "していただ", "きありがとうございます", "きありがとうございます。"},
    {"をごかくにん", "をご確認", "ください", "ください。"},
    {"をごかくにん", "をご確認", "いただけますか", "いただけますか。"},
    {"をおねがい", "をお願い", "します", "します。"},
    {"をおねがい", "をお願い", "いたします", "いたします。"},
    {"かもしれま", "かもしれま", "せん", "せん。"},
    {"とおもいま", "と思いま", "す", "す。"},
    {"ていま", "ていま", "す", "す。"},
    {"ていま", "ていま", "した", "した。"},
    {"ておりま", "ておりま", "す", "す。"},
    // Productive polite, negative and request endings. Each preserves the
    // exact typed and converted prefix, rather than inventing its subject,
    // verb, past/negative meaning or a result of an operation.
    {"していただけま", "していただけま", "すか", "すか。"},
    {"していただけま", "していただけま", "せんか", "せんか。"},
    {"ていただけま", "ていただけま", "すか", "すか。"},
    {"ていただけま", "ていただけま", "せんか", "せんか。"},
    {"いただけま", "いただけま", "せんか", "せんか。"},
    {"いただけませ", "いただけませ", "んか", "んか。"},
    {"いただけないでしょ", "いただけないでしょ", "うか", "うか。"},
    {"いただけますでしょ", "いただけますでしょ", "うか", "うか。"},
    {"いただければ", "いただければ", "さいわいです", "幸いです。"},
    {"いただけると", "いただけると", "たすかります", "助かります。"},
    {"いただきありがと", "いただきありがと", "うございます", "うございます。"},
    {"いただきありがとうございま", "いただきありがとうございま", "す", "す。"},
    {"くださりありがと", "くださりありがと", "うございます", "うございます。"},
    {"くださいますよう", "くださいますよう", "おねがいいたします", "お願いいたします。"},
    {"ておいてくださ", "ておいてくださ", "い", "い。"},
    {"をおしらせくださ", "をお知らせくださ", "い", "い。"},
    {"をおおくりくださ", "をお送りくださ", "い", "い。"},
    {"をおつたえくださ", "をお伝えくださ", "い", "い。"},
    {"できませ", "できませ", "ん", "ん。"},
    {"できませ", "できませ", "んでした", "んでした。"},
    {"できませんで", "できませんで", "した", "した。"},
    {"していませ", "していませ", "ん", "ん。"},
    {"していませ", "していませ", "んでした", "んでした。"},
    {"していませんで", "していませんで", "した", "した。"},
    {"しておりませ", "しておりませ", "ん", "ん。"},
    {"ていませ", "ていませ", "ん", "ん。"},
    {"ていませ", "ていませ", "んでした", "んでした。"},
    {"ていませんで", "ていませんで", "した", "した。"},
    {"ておりませ", "ておりませ", "ん", "ん。"},
    {"させていただきま", "させていただきま", "す", "す。"},
    {"させていただきま", "させていただきま", "した", "した。"},
    {"とぞんじま", "と存じま", "す", "す。"},
    {"とおもっておりま", "と思っておりま", "す", "す。"},
    {"となっておりま", "となっておりま", "す", "す。"},
    {"がかんりょうしま", "が完了しま", "した", "した。"},
    {"がかんりょうしま", "が完了しま", "す", "す。"},
    {"をさくせいしま", "を作成しま", "した", "した。"},
    {"をさくせいしま", "を作成しま", "す", "す。"},
    {"をしゅうせいしま", "を修正しま", "した", "した。"},
    {"をしゅうせいしま", "を修正しま", "す", "す。"},
    {"をこうしんしま", "を更新しま", "した", "した。"},
    {"をこうしんしま", "を更新しま", "す", "す。"},
    {"をへんこうしま", "を変更しま", "した", "した。"},
    {"をへんこうしま", "を変更しま", "す", "す。"},
};
inline void OfferSentenceContinuations(std::string_view typed,
                                       std::string_view native,
                                       InlinePhraseCollector* collector) {
  if (!collector || !InlineReading(typed) || native.empty() ||
      native.size() >= 216) return;
  const auto matches = [&](const SentenceContinuation& c) {
    return typed.size() > c.reading_tail.size() + 3 &&
           typed.ends_with(c.reading_tail) &&
           native.size() > c.surface_tail.size() &&
           native.ends_with(c.surface_tail) && !c.append_reading.empty();
  };
  // Overlapping generic and specific endings must not compete for the
  // three visible slots. Use the longest exact reading + native-surface
  // witness; retain table order among alternative completions of that tail.
  size_t longest = 0;
  for (const auto& c : kSentenceContinuations) {
    if (matches(c)) longest = std::max(longest,c.reading_tail.size());
  }
  for (const auto& c : kSentenceContinuations) {
    if (c.reading_tail.size()!=longest || !matches(c)) continue;
    std::string key(typed);
    key += c.append_reading;
    std::string value(native);
    value += c.append_surface;
    collector->Offer(key, value);
  }
}

// After a fully typed polite head (plain/past/negative or nominal copula),
// predict a partly typed dependent connective, with a comma to continue the
// next clause. Do not change the already converted lexical prefix or head.
// A complete or ambiguous marker such as か (question) is not expanded.
inline void OfferDependentPoliteConnector(
    std::string_view typed,std::string_view native,std::string_view tail,
    std::span<const std::string_view> heads,InlinePhraseCollector* collector) {
  if(!collector)return;
  std::string_view head;
  for(auto h:heads)if(tail.starts_with(h)&&h.size()>head.size())head=h;
  if(head.empty())return;
  const auto partial=tail.substr(head.size());
  if(partial.empty())return;
  constexpr std::string_view suffixes[]={"ので","から","けれど","けれども","けど","けども","が","し"};
  constexpr std::string_view protected_tails[]={"か","ね","よ","よね","でしょう","でしょうか","でしょうね"};
  for(auto complete:suffixes)if(partial==complete)return;
  for(auto protected_tail:protected_tails)
    if(partial==protected_tail||protected_tail.starts_with(partial))return;
  for(auto suffix:suffixes){
    if(!suffix.starts_with(partial)||partial.size()>=suffix.size())continue;
    const auto missing=suffix.substr(partial.size());
    std::string key(typed);key+=missing;
    std::string value(native);value+=missing;value+="、";
    collector->Offer(key,value);
  }
}

// Productive business/report clause endings, not fixed whole-sentence
// templates. Keep the exact native lexical surface and any proven conjugation;
// convert only the explicitly typed raw hiragana of a recognized grammatical
// construction. No guessed subject, object, decision, completion or outcome.
enum class FormalClauseKind : unsigned { kVerb=1,kAdjective=2,kPast=4,kNegative=8,kNegativePast=16 };
inline bool OfferFormalClauseNoun(std::string_view typed,std::string_view lexical_surface,
    std::string_view conjugation,std::string_view partial,FormalClauseKind kind,
    InlinePhraseCollector* collector){
  if(!collector||partial.size()<6||!typed.ends_with(partial)||lexical_surface.empty())return false;
  // Only distinguishing partials of these exact constructions. A completed
  // phrase is not extended with an invented object or proposition.
  constexpr unsigned all=31,verb=1,plan=1|8,past=4;
  struct Construction{unsigned mask;std::string_view prefix,reading,surface;bool lexical_sequence=false;};
  constexpr Construction endings[]={
    {all,"ばあ","ばあい","場合、"},
    {all,"ばあい","ばあいは","場合は、"},
    {all,"ばあい","ばあいには","場合には、"},
    {all,"ばあいに","ばあいには","場合には、"},
    // Explicitly started operational prerequisites and exceptions. The
    // user supplies the predicate and the distinguishing condition phrase;
    // never invent the condition's consequence or invert its scope.
    {all,"ばあいにか","ばあいにかぎり","場合に限り、"},
    {all,"ばあいにかぎ","ばあいにかぎり","場合に限り、"},
    {all,"ばあいにの","ばあいにのみ","場合にのみ"},
    {all,"ばあいをの","ばあいをのぞき","場合を除き、"},
    {all,"ばあいをの","ばあいをのぞいて","場合を除いて、"},
    {all,"ばあいをのぞ","ばあいをのぞき","場合を除き、"},
    {all,"ばあいをのぞ","ばあいをのぞいて","場合を除いて、"},
    {all,"ことをぜんて","ことをぜんてい","ことを前提"},
    {all,"ことをぜんていと","ことをぜんていとして","ことを前提として、"},
    {all,"ことをぜんていとし","ことをぜんていとして","ことを前提として、"},
    {all,"ことをじょうけ","ことをじょうけん","ことを条件"},
    {all,"ことをじょうけんと","ことをじょうけんとして","ことを条件として、"},
    {all,"ことをじょうけんとし","ことをじょうけんとして","ことを条件として、"},
    {all,"かのうせ","かのうせいがあります","可能性があります。"},
    {all,"かのうせ","かのうせいがありますか","可能性がありますか。"},
    {all,"かのうせいが","かのうせいがあります","可能性があります。"},
    {all,"かのうせいが","かのうせいがありますか","可能性がありますか。"},
    {all,"かのうせいがあ","かのうせいがあります","可能性があります。"},
    {all,"かのうせいがあ","かのうせいがありますか","可能性がありますか。"},
    {all,"おそれが","おそれがあります","恐れがあります。"},
    {all,"おそれが","おそれがありますか","恐れがありますか。"},
    {all,"おそれがあ","おそれがあります","恐れがあります。"},
    {verb,"ひつよ","ひつようがあります","必要があります。"},
    {verb,"ひつよ","ひつようがありますか","必要がありますか。"},
    {verb,"ひつようが","ひつようがあります","必要があります。"},
    {verb,"ひつようが","ひつようがありますか","必要がありますか。"},
    {verb,"ひつようがあ","ひつようがあります","必要があります。"},
    {verb,"ことがひつ","ことがひつようです","ことが必要です。"},
    {verb,"ことがひつよ","ことがひつようです","ことが必要です。"},
    {plan,"よて","よていです","予定です。"},
    {plan,"よて","よていでした","予定でした。"},
    {plan,"よていで","よていです","予定です。"},
    {plan,"よていで","よていでした","予定でした。"},
    {plan,"みこ","みこみです","見込みです。"},
    {plan,"みこみで","みこみです","見込みです。"},
    {plan,"みこみで","みこみでした","見込みでした。"},
    {past,"けっ","けっか","結果、"},
    {past,"けっかをふ","けっかをふまえ","結果を踏まえ、"},
    {past,"けっかをふま","けっかをふまえ","結果を踏まえ、"},
    // Explicitly typed observation/report and timing constructions.
    {all,"さいに","さいには","際には、"},
    {all,"じてん","じてんで","時点で、"},
    {all,"ことをかくに","ことをかくにん","ことを確認"},
    {all,"ことをかくにんし","ことをかくにんします","ことを確認します。"},
    {all,"ことをかくにんし","ことをかくにんしました","ことを確認しました。"},
    {all,"ことをかくにんし","ことをかくにんしてください","ことを確認してください。"},
    {all,"ことをかくにんしま","ことをかくにんします","ことを確認します。"},
    {all,"ことをかくにんしま","ことをかくにんしました","ことを確認しました。"},
    {all,"ことをかくにんしてくださ","ことをかくにんしてください","ことを確認してください。"},
    {all,"ことをほうこ","ことをほうこく","ことを報告"},
    {all,"ことをほうこくし","ことをほうこくします","ことを報告します。"},
    {all,"ことをほうこくし","ことをほうこくしました","ことを報告しました。"},
    {all,"ことをほうこくし","ことをほうこくしてください","ことを報告してください。"},
    {all,"ことをほうこくしま","ことをほうこくします","ことを報告します。"},
    {all,"ことをほうこくしま","ことをほうこくしました","ことを報告しました。"},
    {all,"ことをきょうゆ","ことをきょうゆう","ことを共有"},
    {all,"ことをきょうゆうし","ことをきょうゆうします","ことを共有します。"},
    {all,"ことをきょうゆうし","ことをきょうゆうしました","ことを共有しました。"},
    {all,"ことをきょうゆうし","ことをきょうゆうしてください","ことを共有してください。"},
    {all,"ことをきょうゆうしま","ことをきょうゆうします","ことを共有します。"},
    {all,"ことをきょうゆうしま","ことをきょうゆうしました","ことを共有しました。"},
    {all,"ことをせつめ","ことをせつめい","ことを説明"},
    {all,"ことをせつめいし","ことをせつめいします","ことを説明します。"},
    {all,"ことをせつめいし","ことをせつめいしました","ことを説明しました。"},
    {all,"ことをせつめいし","ことをせつめいしてください","ことを説明してください。"},
    // Preserve explicitly typed indirect questions and report actions.
    {all,"かどうかをかくに","かどうかをかくにん","かどうかを確認"},
    {all,"かどうかをかくにんし","かどうかをかくにんします","かどうかを確認します。"},
    {all,"かどうかをかくにんし","かどうかをかくにんしました","かどうかを確認しました。"},
    {all,"かどうかをかくにんし","かどうかをかくにんしてください","かどうかを確認してください。"},
    {all,"かどうかをかくにんしま","かどうかをかくにんします","かどうかを確認します。"},
    {all,"かどうかをかくにんしま","かどうかをかくにんしました","かどうかを確認しました。"},
    {all,"かどうかをかくにんしてくださ","かどうかをかくにんしてください","かどうかを確認してください。"},
    {all,"かどうかをかくにんしませ","かどうかをかくにんしません","かどうかを確認しません。"},
    {all,"かどうかをかくにんしたいで","かどうかをかくにんしたいです","かどうかを確認したいです。"},
    {all,"かどうかをちょう","かどうかをちょうさ","かどうかを調査"},
    {all,"かどうかをちょうさし","かどうかをちょうさします","かどうかを調査します。"},
    {all,"かどうかをちょうさし","かどうかをちょうさしました","かどうかを調査しました。"},
    {all,"かどうかをちょうさし","かどうかをちょうさしてください","かどうかを調査してください。"},
    {all,"かどうかをちょうさしま","かどうかをちょうさします","かどうかを調査します。"},
    {all,"かどうかをちょうさしま","かどうかをちょうさしました","かどうかを調査しました。"},
    {all,"かどうかをちょうさしてくださ","かどうかをちょうさしてください","かどうかを調査してください。"},
    {all,"かどうかをちょうさしませ","かどうかをちょうさしません","かどうかを調査しません。"},
    {all,"かどうかをちょうさしたいで","かどうかをちょうさしたいです","かどうかを調査したいです。"},
    {all,"かどうかをはんだ","かどうかをはんだん","かどうかを判断"},
    {all,"かどうかをはんだんし","かどうかをはんだんします","かどうかを判断します。"},
    {all,"かどうかをはんだんし","かどうかをはんだんしました","かどうかを判断しました。"},
    {all,"かどうかをはんだんし","かどうかをはんだんしてください","かどうかを判断してください。"},
    {all,"かどうかをはんだんしま","かどうかをはんだんします","かどうかを判断します。"},
    {all,"かどうかをはんだんしま","かどうかをはんだんしました","かどうかを判断しました。"},
    {all,"かどうかをはんだんしてくださ","かどうかをはんだんしてください","かどうかを判断してください。"},
    {all,"かどうかをはんだんしませ","かどうかをはんだんしません","かどうかを判断しません。"},
    {all,"かどうかをはんだんしたいで","かどうかをはんだんしたいです","かどうかを判断したいです。"},
    {all,"かどうかをけんしょ","かどうかをけんしょう","かどうかを検証"},
    {all,"かどうかをけんしょうし","かどうかをけんしょうします","かどうかを検証します。"},
    {all,"かどうかをけんしょうし","かどうかをけんしょうしました","かどうかを検証しました。"},
    {all,"かどうかをけんしょうし","かどうかをけんしょうしてください","かどうかを検証してください。"},
    {all,"かどうかをけんしょうしま","かどうかをけんしょうします","かどうかを検証します。"},
    {all,"かどうかをけんしょうしま","かどうかをけんしょうしました","かどうかを検証しました。"},
    {all,"かどうかをけんしょうしてくださ","かどうかをけんしょうしてください","かどうかを検証してください。"},
    {all,"かどうかをけんしょうしませ","かどうかをけんしょうしません","かどうかを検証しません。"},
    {all,"かどうかをけんしょうしたいで","かどうかをけんしょうしたいです","かどうかを検証したいです。"},
    // Explicitly typed qualified conclusions, without changing the claim.
    {all,"とはかぎりま","とはかぎりません","とは限りません。"},
    {all,"とはかぎりませ","とはかぎりません","とは限りません。"},
    {all,"わけではありま","わけではありません","わけではありません。"},
    {all,"わけではありませ","わけではありません","わけではありません。"},
    {all,"とだんていできませ","とだんていできません","と断定できません。"},
    {all,"とだんていすることはできませ","とだんていすることはできません","と断定することはできません。"},
    {all,"とはいいきれませ","とはいいきれません","とは言い切れません。"},
    {all,"とはいえませ","とはいえません","とは言えません。"},
    {all,"とすいそくされま","とすいそくされます","と推測されます。"},
    {all,"とすいそくされま","とすいそくされました","と推測されました。"},
    {all,"とかんがえられま","とかんがえられます","と考えられます。"},
    {all,"とかんがえられま","とかんがえられました","と考えられました。"},
    {all,"とみられま","とみられます","と見られます。"},
    {all,"とみられま","とみられました","と見られました。"},
    {all,"とはんだんすることはできませ","とはんだんすることはできません","と判断することはできません。"},
    // Causal, procedural and comparison relations: only finish the
    // explicitly entered grammatical construction. Do not infer causality,
    // approval, a subsequent action or a recommendation from a bare verb.
    {all,"ことによ","ことにより","ことにより、"},
    {all,"ことによ","ことによって","ことによって、"},
    {all,"ことによっ","ことによって","ことによって、"},
    {all,"ことにともな","ことにともない","ことに伴い、"},
    {all,"ことにともな","ことにともなって","ことに伴って、"},
    {all,"ことにともなっ","ことにともなって","ことに伴って、"},
    {all,"ことがげんい","ことがげんいん","ことが原因"},
    {all,"ことがげんいんで","ことがげんいんです","ことが原因です。"},
    {all,"ことがげんいんで","ことがげんいんである","ことが原因である"},
    {all,"ことがげんいんと","ことがげんいんとみられます","ことが原因と見られます。"},
    {all,"ことがげんいんとみられま","ことがげんいんとみられます","ことが原因と見られます。"},
    {all,"ことがえいきょ","ことがえいきょう","ことが影響"},
    {all,"ことがえいきょうしてい","ことがえいきょうしています","ことが影響しています。"},
    {all,"ことがえいきょうしてい","ことがえいきょうしていました","ことが影響していました。"},
    {verb,"ことがのぞまし","ことがのぞましいです","ことが望ましいです。"},
    {verb,"ことがのぞまし","ことがのぞましいとおもいます","ことが望ましいと思います。"},
    {verb,"ことをもっ","ことをもって","ことをもって、"},
    {past,"ことをもっ","ことをもって","ことをもって、"},
    {verb,"にあたっ","にあたって","に当たって、",true},
    {verb,"にあたり","にあたりまして","に当たりまして、",true},
    {verb,"まえま","まえまでに","前までに、",true},
    {verb,"まえまで","まえまでに","前までに、",true},
    {verb,"たびご","たびごとに","たびごとに、",true},
    {verb,"ごと","ごとに","ごとに、",true},
    {past,"のとくらべ","のとくらべて","のと比べて、",true},
    {verb,"のとくらべ","のとくらべて","のと比べて、",true},
    // Formal meeting/decision and policy wording. The user has typed the
    // distinguishing action or policy prefix; the exact lexical predicate
    // and its negative polarity are retained. This is text, not approval.
    {plan,"ほうし","ほうしんです","方針です。"},
    {plan,"ほうしんで","ほうしんです","方針です。"},
    {plan,"ほうしんで","ほうしんでした","方針でした。"},
    {plan,"ほうしんと","ほうしんとしています","方針としています。"},
    {plan,"ほうしんとしてい","ほうしんとしています","方針としています。"},
    {plan,"こととし","こととします","こととします。"},
    {plan,"こととし","こととしました","こととしました。"},
    {plan,"こととし","こととしております","こととしております。"},
    {plan,"こととしま","こととします","こととします。"},
    {plan,"こととしま","こととしました","こととしました。"},
    {plan,"こととしてお","こととしております","こととしております。"},
    {plan,"ことをけって","ことをけってい","ことを決定"},
    {plan,"ことをけっていし","ことをけっていします","ことを決定します。"},
    {plan,"ことをけっていし","ことをけっていしました","ことを決定しました。"},
    {plan,"ことをけっていしま","ことをけっていします","ことを決定します。"},
    {plan,"ことをけっていしま","ことをけっていしました","ことを決定しました。"},
    {plan,"ことにごう","ことにごうい","ことに合意"},
    {plan,"ことにごういし","ことにごういします","ことに合意します。"},
    {plan,"ことにごういし","ことにごういしました","ことに合意しました。"},
    {plan,"ことにごういしま","ことにごういします","ことに合意します。"},
    {plan,"ことにごういしま","ことにごういしました","ことに合意しました。"},
    {plan,"ことをしょうに","ことをしょうにん","ことを承認"},
    {plan,"ことをしょうにんし","ことをしょうにんします","ことを承認します。"},
    {plan,"ことをしょうにんし","ことをしょうにんしました","ことを承認しました。"},
    {plan,"ことをしょうにんしま","ことをしょうにんします","ことを承認します。"},
    {plan,"ことをしょうにんしま","ことをしょうにんしました","ことを承認しました。"},
    {verb,"ことをみおく","ことをみおくる","ことを見送る"},
    {verb,"ことをみおく","ことをみおくり","ことを見送り、"},
    {verb,"ことをみおくりま","ことをみおくります","ことを見送ります。"},
    {verb,"ことをみおくりま","ことをみおくりました","ことを見送りました。"},
    {verb,"ことをほりゅ","ことをほりゅう","ことを保留"},
    {verb,"ことをほりゅうし","ことをほりゅうします","ことを保留します。"},
    {verb,"ことをほりゅうし","ことをほりゅうしました","ことを保留しました。"},
    {all,"ことがはんめ","ことがはんめい","ことが判明"},
    {all,"ことがはんめいし","ことがはんめいしました","ことが判明しました。"},
    {all,"ことがはんめいし","ことがはんめいしています","ことが判明しています。"},
    {all,"ことがはんめいしま","ことがはんめいしました","ことが判明しました。"},
    {all,"ことがはんめいしてい","ことがはんめいしています","ことが判明しています。"},
    // Operational feasibility and constraints: only the user's exact
    // distinguishing phrase. Preserve its proposition and polarity.
    {plan,"ことができま","ことができます","ことができます。"},
    {plan,"ことができま","ことができません","ことができません。"},
    {plan,"ことができま","ことができました","ことができました。"},
    {plan,"ことができませ","ことができません","ことができません。"},
    {plan,"ことができませんで","ことができませんでした","ことができませんでした。"},
    {plan,"ことができるかど","ことができるかどうか","ことができるかどうか"},
    {plan,"ことができるでしょ","ことができるでしょうか","ことができるでしょうか。"},
    {plan,"ことがかのうで","ことがかのうです","ことが可能です。"},
    {plan,"ことがかのうで","ことがかのうでした","ことが可能でした。"},
    {plan,"ことがかのうでしょ","ことがかのうでしょうか","ことが可能でしょうか。"},
    {plan,"ことはかのうで","ことはかのうです","ことは可能です。"},
    {plan,"ことはかのうでしょ","ことはかのうでしょうか","ことは可能でしょうか。"},
    {plan,"ことがこんなんで","ことがこんなんです","ことが困難です。"},
    {plan,"ことがこんなんで","ことがこんなんでした","ことが困難でした。"},
    {plan,"ことはこんなんで","ことはこんなんです","ことは困難です。"},
    {verb,"ひつようはありませ","ひつようはありません","必要はありません。"},
    {verb,"ひつようがなくなりま","ひつようがなくなります","必要がなくなります。"},
    {verb,"ひつようがなくなりま","ひつようがなくなりました","必要がなくなりました。"},
    {plan,"ことをすいしょ","ことをすいしょう","ことを推奨"},
    {plan,"ことをすいしょうしま","ことをすいしょうします","ことを推奨します。"},
    {plan,"ことをすいしょうしま","ことをすいしょうしました","ことを推奨しました。"},
    {verb,"ことをきんししま","ことをきんしします","ことを禁止します。"},
    {verb,"ことをきんししま","ことをきんししました","ことを禁止しました。"},
    {verb,"ことはきんしされてい","ことはきんしされています","ことは禁止されています。"},
    {verb,"ことはみとめられてい","ことはみとめられています","ことは認められています。"},
    {verb,"ことはみとめられてい","ことはみとめられていません","ことは認められていません。"},
    {verb,"ことはみとめられていませ","ことはみとめられていません","ことは認められていません。"},
    // Evidence and verification status are completed only after the
    // distinct typed phrase; do not infer success, failure or a finding.
    {all,"ことがかくにんできま","ことがかくにんできます","ことが確認できます。"},
    {all,"ことがかくにんできま","ことがかくにんできません","ことが確認できません。"},
    {all,"ことがかくにんできま","ことがかくにんできました","ことが確認できました。"},
    {all,"ことがかくにんできませ","ことがかくにんできません","ことが確認できません。"},
    {all,"ことがかくにんできませんで","ことがかくにんできませんでした","ことが確認できませんでした。"},
    {all,"ことがかくにんできていま","ことがかくにんできています","ことが確認できています。"},
    {all,"ことがかくにんできていま","ことがかくにんできていません","ことが確認できていません。"},
    {all,"ことがかくにんできていま","ことがかくにんできていました","ことが確認できていました。"},
    {all,"ことがかくにんできていませ","ことがかくにんできていません","ことが確認できていません。"},
    {all,"ことはまだかくにんできていませ","ことはまだかくにんできていません","ことはまだ確認できていません。"},
    {all,"ことがかくにんされま","ことがかくにんされます","ことが確認されます。"},
    {all,"ことがかくにんされま","ことがかくにんされました","ことが確認されました。"},
    {all,"ことがかくにんされていま","ことがかくにんされています","ことが確認されています。"},
    {all,"ことがかくにんされていま","ことがかくにんされていません","ことが確認されていません。"},
    {all,"ことがわかりま","ことがわかります","ことが分かります。"},
    {all,"ことがわかりま","ことがわかりました","ことが分かりました。"},
    {all,"かどうかはふめいで","かどうかはふめいです","かどうかは不明です。"},
    {all,"かどうかはふめいで","かどうかはふめいでした","かどうかは不明でした。"},
    {all,"かどうかはげんじてんでふめいで","かどうかはげんじてんでふめいです","かどうかは現時点で不明です。"},
    {all,"かどうかはかくにんできていま","かどうかはかくにんできています","かどうかは確認できています。"},
    {all,"かどうかはかくにんできていま","かどうかはかくにんできていません","かどうかは確認できていません。"},
    {all,"かどうかはかくにんできていませ","かどうかはかくにんできていません","かどうかは確認できていません。"},
    {all,"かどうかはけんしょうちゅうで","かどうかはけんしょうちゅうです","かどうかは検証中です。"},
    {all,"かどうかはけんしょうちゅうで","かどうかはけんしょうちゅうでした","かどうかは検証中でした。"},
    {all,"ことをかくにんしたけっ","ことをかくにんしたけっか","ことを確認した結果、"},
    {all,"ことをけんしょうしたけっ","ことをけんしょうしたけっか","ことを検証した結果、"},
    {all,"かどうかをかくにんしたう","かどうかをかくにんしたうえで","かどうかを確認した上で、"},
    {all,"ことをかくにんしたう","ことをかくにんしたうえで","ことを確認した上で、"},
    // Temporal relations after the exact independent lexical predicate.
    {verb,"ちょくぜ","ちょくぜん","直前",true},
    {verb,"ちょくぜん","ちょくぜんに","直前に、",true},
    {verb,"ちょくぜん","ちょくぜんまで","直前まで",true},
    {verb,"ちょくぜんま","ちょくぜんまで","直前まで",true},
    {verb,"ぜんえいぎょ","ぜんえいぎょうび","前営業日",true},
    {verb,"ぜんえいぎょう","ぜんえいぎょうび","前営業日",true},
    {verb,"までのあい","までのあいだ","までの間",true},
    {verb,"までのあいだ","までのあいだに","までの間に、",true},
    {verb,"たび","たびに","たびに、",true},
    {past,"ちょくご","ちょくごに","直後に、",true},
    {past,"ちょくご","ちょくごから","直後から",true},
    {past,"ちょくごか","ちょくごから","直後から",true},
    {past,"よくえいぎょ","よくえいぎょうび","翌営業日",true},
    {past,"よくえいぎょう","よくえいぎょうび","翌営業日",true},
    {verb|past,"とどうじ","とどうじに","と同時に、",true},
    {2|4|8|16,"ままのじょうた","ままのじょうたい","ままの状態",false},
    {2|4|8|16,"ままのじょうたい","ままのじょうたいで","ままの状態で、",false},
    {2|4|8|16,"じょうたいがつづい","じょうたいがつづいています","状態が続いています。",false},
    {2|4|8|16,"じょうたいがつづい","じょうたいがつづいていました","状態が続いていました。",false},
    {2|4|8|16,"じょうたいがつづいてい","じょうたいがつづいています","状態が続いています。",false},
    {2|4|8|16,"じょうたいがつづいてい","じょうたいがつづいていました","状態が続いていました。",false},
    {verb,"まえ","まえに","前に、"},{verb,"まえに","まえには","前には、"},
    {past,"うえ","うえで","上で、"},
  };
  const auto count=collector->values().size();
  const bool independent_sequence=(kind==FormalClauseKind::kVerb&&conjugation.empty())||
      (kind==FormalClauseKind::kPast&&(conjugation=="た"||conjugation=="だ"));
  for(const auto& e:endings){
    if((e.lexical_sequence&&!independent_sequence)||!(e.mask&static_cast<unsigned>(kind))||partial!=e.prefix||
       !e.reading.starts_with(partial)||e.reading.size()<=partial.size())continue;
    std::string reading(typed);reading+=e.reading.substr(partial.size());
    std::string value(lexical_surface);value+=conjugation;value+=e.surface;
    collector->Offer(reading,value);
  }
  return collector->values().size()!=count;
}

// General native predicate completion. Unlike a substring catalog, require
// the actual candidate's independent lexical content and exact unconverted
// partial grammatical tail, plus the caller's native POS evidence.
inline void OfferPredicateContinuations(std::string_view typed,
    std::string_view native,std::string_view content_key,std::string_view content_value,
    bool polite_stem,bool negative_stem,InlinePhraseCollector* collector) {
  if(!collector||!InlineReading(typed)||native.empty()||native.size()>=216||
     content_key.size()<6||content_value.empty()||!typed.starts_with(content_key)||
     !native.starts_with(content_value))return;
  const auto tail=typed.substr(content_key.size());
  if(tail.empty()||native.substr(content_value.size())!=tail)return;
  if(polite_stem){
    constexpr std::string_view heads[]={"ます","ました","ません","ませんでした"};
    const size_t before=collector->values().size();
    OfferDependentPoliteConnector(typed,native,tail,heads,collector);
    if(collector->values().size()>before)return;
  }
  // Intent/desire follows a dictionary-witnessed independent verb
  // continuative stem. Require the user to have typed the distinguishing
  // たい/たく/たかっ, never guess intent from ambiguous bare た.
  if(polite_stem){
    struct Intention{std::string_view typed,reading,display;};
    constexpr Intention intentions[]={
      {"たい","です","です。"},{"たい","とおもいます","と思います。"},
      {"たい","のですが","のですが、"},
      {"たいと","おもいます","思います。"},{"たいと","かんがえています","考えています。"},
      {"たいの","ですが","ですが、"},{"たいの","で","で、"},
      {"たいので","すが","すが、"},
      {"たいで","す","す。"},{"たいで","すか","すか。"},
      {"たいとおもいま","す","す。"},
      {"たく","ないです","ないです。"},{"たく","ありません","ありません。"},
      {"たくな","いです","いです。"},{"たくな","かったです","かったです。"},
      {"たくない","です","です。"},{"たくない","ので","ので、"},
      {"たくないの","で","で、"},
      {"たくなかっ","たです","たです。"},{"たくなかっ","たのですが","たのですが、"},
      {"たかっ","たです","たです。"},{"たかっ","たのですが","たのですが、"},
      {"たかった","です","です。"},{"たかった","のですが","のですが、"},
      {"たかったの","ですが","ですが、"},{"たかったの","で","で、"},
    };
    for(const auto& i:intentions){
      if(tail!=i.typed)continue;
      std::string key(typed);key+=i.reading;
      std::string value(native);value+=i.display;
      collector->Offer(key,value);
    }
  }
  // Negative dependency, permission and obligation are different meanings.
  // Require an independent dictionary irrealis verb and a distinguishing
  // typed grammatical prefix; never decide the user's intention from
  // a bare stem or change an already typed negative into an affirmative.
  if(negative_stem){
    constexpr std::string_view negative_heads[]={"ない","なかった"};
    OfferDependentPoliteConnector(typed,native,tail,negative_heads,collector);
    for(auto head:{std::string_view("なかった"),std::string_view("ない")}){
      if(tail.starts_with(head)&&OfferFormalClauseNoun(typed,content_value,head,
           tail.substr(head.size()),head=="ない"?FormalClauseKind::kNegative:
             FormalClauseKind::kNegativePast,collector))return;
    }
    struct NegativeContinuation{std::string_view typed,reading,display;};
    constexpr NegativeContinuation negative_continuations[]={
      {"ないの","ですが","ですが、"},
      {"ないので","すが","すが、"},
      {"ないのです","が","が、"},
      {"なかったの","ですが","ですが、"},
      {"なかったので","すが","すが、"},
      {"なかったのです","が","が、"},
      {"ないた","め","め、"},{"なかったた","め","め、"},
      {"ないばあ","い","い、"},{"なかったばあ","い","い、"},
      {"ないほうが","よいです","よいです。"},
      {"ないほうが","よいでしょうか","よいでしょうか。"},
      {"ないほうがよ","いです","いです。"},
      {"ないほうがよ","いでしょうか","いでしょうか。"},
      {"なければな","りません","りません。"},
      {"なければなり","ません","ません。"},
      {"なければなりま","せん","せん。"},
      {"なくてはいけ","ません","ません。"},
      {"なくても","よいです","よいです。"},
      {"なくても","かまいません","かまいません。"},
      {"なくてもよ","いです","いです。"},
      {"なくてもよ","いでしょうか","いでしょうか。"},
      {"なくてもかま","いません","いません。"},
      {"ないようにし","ます","ます。"},
      {"ないようにし","てください","てください。"},
      {"ないようにし","ています","ています。"},
      {"ないようにしてい","ます","ます。"},
      {"ないようにしてい","ました","ました。"},
      {"ないようにしていま","す","す。"},
      {"ないようにおねがい","します","します。"},
      {"ないでおい","てください","てください。"},
      {"ないでおい","ていただけますか","ていただけますか。"},
      {"ないままに","しておきます","しておきます。"},
      {"ないままに","しないでください","しないでください。"}
    };
    for(const auto& e:negative_continuations){
      if(tail!=e.typed)continue;
      std::string key(typed);key+=e.reading;
      std::string value(native);value+=e.display;
      collector->Offer(key,value);
    }
  }
  struct Ending {std::string_view typed,suffix;bool negative;};
  constexpr Ending endings[]={
    {"ま","す",false},{"ま","した",false},{"ま","せん",false},
    {"ませ","ん",false},{"ませ","んでした",false},{"ませ","んか",false},
    {"まし","た",false},{"まし","ょうか",false},
    {"ましょ","う",false},{"ましょ","うか",false},
    {"ませんで","した",false},
    {"な","いです",true},{"な","かったです",true},{"な","いでください",true},
    {"なかっ","たです",true},{"なかっ","たでしょうか",true},
    {"ないでくださ","い",true},{"なけれ","ばなりません",true},
    {"なくてはいけま","せん",true},{"ないようにしてくださ","い",true},
  };
  for(const auto& e:endings){
    if(tail!=e.typed||!(e.negative?negative_stem:polite_stem))continue;
    // A predicted continuation adds only what has not been typed.
    std::string key(typed);key+=e.suffix;
    std::string value(native);value+=e.suffix;value+="。";
    collector->Offer(key,value);
  }
}

// Report connectors following a witnessed ordinary content noun. Require
// an explicitly started distinguishing particle+reading; a bare noun or
// particle cannot invent the relationship. Convert just the unfinished
// grammatical tail, leaving the lexical native candidate byte-identical.
inline void OfferConvertedNounConnector(std::string_view typed,
    std::string_view native,std::string_view prefix_key,std::string_view prefix_value,
    bool noun_witness,InlinePhraseCollector* collector);
inline void OfferNounReportConnectors(std::string_view typed,
    std::string_view native,std::string_view content_key,std::string_view content_value,
    bool content_noun,InlinePhraseCollector* collector){
  if(!collector||!content_noun||!InlineReading(typed)||native.empty()||
     native.size()>=216||content_key.size()<6||content_value.empty()||
     !typed.starts_with(content_key)||!native.starts_with(content_value))return;
  const auto partial=typed.substr(content_key.size());
  if(partial.size()<6)return;
  if(native.substr(content_value.size())!=partial){
    OfferConvertedNounConnector(typed,native,content_key,content_value,content_noun,collector);
    return;
  }
  struct Item{std::string_view prefix,reading,value;};
  constexpr Item rows[]={
    {"によ","により","により、"},{"によ","によって","によって、"},
    {"によっ","によって","によって、"},
    {"におい","において","において、"},
    {"につい","について","について、"},
    {"にかん","にかんして","に関して、"},{"にかんし","にかんして","に関して、"},
    {"にたい","にたいして","に対して、"},{"にたいし","にたいして","に対して、"},
    {"にとも","にともない","に伴い、"},{"にともな","にともない","に伴い、"},
    {"にもと","にもとづき","に基づき、"},{"にもとづ","にもとづき","に基づき、"},
    {"にした","にしたがい","に従い、"},{"にしたが","にしたがい","に従い、"},
    {"におう","におうじて","に応じて、"},{"におうじ","におうじて","に応じて、"},
    {"にあわ","にあわせて","に合わせて、"},{"にあわせ","にあわせて","に合わせて、"},
    {"のた","のため","のため、"},
    {"のとお","のとおり","のとおり、"},
    {"をふま","をふまえ","を踏まえ、"},
    {"をつう","をつうじて","を通じて、"},{"をつうじ","をつうじて","を通じて、"},
    {"をふく","をふくめて","を含めて、"},{"をふくめ","をふくめて","を含めて、"},
    {"をのぞ","をのぞいて","を除いて、"},{"をのぞい","をのぞいて","を除いて、"},
    {"をたいしょうと","をたいしょうとして","を対象として、"},
    {"のいっかんと","のいっかんとして","の一環として、"},
    {"のかんてんか","のかんてんから","の観点から、"},
    {"のはんいない","のはんいないで","の範囲内で、"},
    {"のじょうきょうにおう","のじょうきょうにおうじて","の状況に応じて、"},
    {"にさきだ","にさきだち","に先立ち、"},
    {"にくわ","にくわえて","に加えて、"},{"にくわえ","にくわえて","に加えて、"},
    {"とくら","とくらべて","と比べて、"},{"とくらべ","とくらべて","と比べて、"},
    {"とのひ","とのひかく","との比較、"},{"とのひか","とのひかく","との比較、"},
    {"につきまし","につきましては","につきましては、"},
    // Distinguish connective and attributive forms: the user has typed
    // the actual unique grammatical opening. No invented conclusion.
    {"にかんす","にかんする","に関する"},
    {"にたいす","にたいする","に対する"},
    {"におけ","における","における"},
    {"にもとづい","にもとづいて","に基づいて、"},
    {"にともなっ","にともなって","に伴って、"},
    {"にしたがっ","にしたがって","に従って、"},
    {"にむけ","にむけて","に向けて、"},
    {"にきいんし","にきいんして","に起因して、"},
    {"にきいんす","にきいんする","に起因する"},
    {"をりゆうとし","をりゆうとして","を理由として、"},
    {"をもとにし","をもとにして","を元にして、"},
    {"のゆうむにかかわ","のゆうむにかかわらず","の有無にかかわらず、"},
    {"にかかわら","にかかわらず","にかかわらず、"},
    {"にかぎっ","にかぎって","に限って、"},
    {"にかぎら","にかぎらず","に限らず、"},
    {"だけではな","だけではなく","だけではなく、"},
    {"をちゅうしんとし","をちゅうしんとして","を中心として、"},
    {"をこうりょし","をこうりょして","を考慮して、"},
    {"とへいこうし","とへいこうして","と並行して、"},
    {"のけっかをう","のけっかをうけて","の結果を受けて、"},
    {"にあたっ","にあたって","にあたって、"},
    {"にさいし","にさいして","に際して、"},
    {"をきてんとし","をきてんとして","を起点として、"},
    {"をぜんていとし","をぜんていとして","を前提として、"},
    {"をじょうけんとし","をじょうけんとして","を条件として、"},
  };
  for(const auto& row:rows){
    if(partial!=row.prefix||!row.reading.starts_with(partial)||row.reading.size()<=partial.size())continue;
    std::string key(typed);key+=row.reading.substr(partial.size());
    std::string value(content_value);value+=row.value;
    collector->Offer(key,value);
  }
}

// A native candidate may already render the partly typed grammar in
// kanji, e.g. 設定に関し. Complete only exact, reviewed partial surfaces;
// no re-conversion of the already typed lexical prefix or functional
// surface. This is distinct from the raw-kana connector path above.
struct ConvertedConnector {
  std::string_view partial_key,partial_value,full_key,full_value;
};
inline constexpr ConvertedConnector kConvertedNounConnectors[]={
  {"にかんし","に関し","にかんして","に関して、"},
  {"にかんす","に関す","にかんする","に関する"},
  {"にたいし","に対し","にたいして","に対して、"},
  {"にたいす","に対す","にたいする","に対する"},
  {"にもとづ","に基づ","にもとづき","に基づき、"},
  {"にもとづい","に基づい","にもとづいて","に基づいて、"},
  {"にともなっ","に伴っ","にともなって","に伴って、"},
  {"にしたがっ","に従っ","にしたがって","に従って、"},
  {"におうじ","に応じ","におうじて","に応じて、"},
  {"にあわせ","に合わせ","にあわせて","に合わせて、"},
  {"をふま","を踏ま","をふまえ","を踏まえ、"},
  {"をつうじ","を通じ","をつうじて","を通じて、"},
  {"をふくめ","を含め","をふくめて","を含めて、"},
  {"をのぞい","を除い","をのぞいて","を除いて、"},
  {"をたいしょうと","を対象と","をたいしょうとして","を対象として、"},
  {"のいっかんと","の一環と","のいっかんとして","の一環として、"},
  {"のかんてんか","の観点か","のかんてんから","の観点から、"},
  {"のはんいない","の範囲内","のはんいないで","の範囲内で、"},
  {"のじょうきょうにおう","の状況に応","のじょうきょうにおうじて","の状況に応じて、"},
  {"にさきだ","に先立","にさきだち","に先立ち、"},
  {"にくわえ","に加え","にくわえて","に加えて、"},
  {"とくらべ","と比べ","とくらべて","と比べて、"},
  {"とのひか","との比","とのひかく","との比較、"},
  {"にむけ","に向け","にむけて","に向けて、"},
  {"にきいんし","に起因し","にきいんして","に起因して、"},
  {"にきいんす","に起因す","にきいんする","に起因する"},
  {"をりゆうとし","を理由とし","をりゆうとして","を理由として、"},
  {"をもとにし","を元にし","をもとにして","を元にして、"},
  {"のゆうむにかかわ","の有無にかかわ","のゆうむにかかわらず","の有無にかかわらず、"},
  {"にかぎっ","に限っ","にかぎって","に限って、"},
  {"にかぎら","に限ら","にかぎらず","に限らず、"},
  {"をちゅうしんとし","を中心とし","をちゅうしんとして","を中心として、"},
  {"をこうりょし","を考慮し","をこうりょして","を考慮して、"},
  {"とへいこうし","と並行し","とへいこうして","と並行して、"},
  {"のけっかをう","の結果を受","のけっかをうけて","の結果を受けて、"},
  {"にさいし","に際し","にさいして","に際して、"},
  {"をきてんとし","を起点とし","をきてんとして","を起点として、"},
  {"をぜんていとし","を前提とし","をぜんていとして","を前提として、"},
  {"をじょうけんとし","を条件とし","をじょうけんとして","を条件として、"},
};
inline const ConvertedConnector* FindConvertedNounConnector(
    std::string_view key,std::string_view value){
  if(key==value)return nullptr;
  for(const auto& row:kConvertedNounConnectors){
    if(key==row.partial_key&&value==row.partial_value&&
       row.full_key.starts_with(key)&&row.full_key.size()>key.size()&&
       row.full_value.starts_with(value)&&row.full_value.size()>value.size())return &row;
  }
  return nullptr;
}
inline void OfferConvertedNounConnector(std::string_view typed,
    std::string_view native,std::string_view prefix_key,std::string_view prefix_value,
    bool noun_witness,InlinePhraseCollector* collector){
  if(!collector||!noun_witness||!InlineReading(typed)||native.empty()||
     native.size()>=216||prefix_key.size()<6||prefix_value.empty()||
     !typed.starts_with(prefix_key)||!native.starts_with(prefix_value))return;
  const auto* row=FindConvertedNounConnector(typed.substr(prefix_key.size()),
      native.substr(prefix_value.size()));
  if(!row)return;
  std::string reading(typed);reading+=row->full_key.substr(row->partial_key.size());
  std::string value(native);value+=row->full_value.substr(row->partial_value.size());
  collector->Offer(reading,value);
}

// Independent nominal and i-adjective polite endings from exact native
// content boundaries. A nominal predicate can take "でした" and
// "ではありません"; an i-adjective cannot take those as a suffix to
// its dictionary form. Never replace the already-typed lexical surface.
inline void OfferCopulaContinuations(std::string_view typed,
    std::string_view native,std::string_view content_key,std::string_view content_value,
    bool nominal,bool adjective,InlinePhraseCollector* collector) {
  if(!collector||!InlineReading(typed)||native.empty()||native.size()>=216||
     content_key.size()<6||content_value.empty()||nominal==adjective||
     !typed.starts_with(content_key)||!native.starts_with(content_value))return;
  if(adjective&&(!content_key.ends_with("い")||!content_value.ends_with("い")))return;
  const auto tail=typed.substr(content_key.size());
  if(tail.empty()||native.substr(content_value.size())!=tail)return;
  constexpr std::string_view nominal_heads[]={"です","でした","でございます",
    "でございました","ではありません","ではありませんでした","じゃありません",
    "じゃありませんでした","ではないです","ではなかったです","じゃないです","じゃなかったです",
    "である","であった","ではない","ではなかった","でない","でなかった"};
  constexpr std::string_view adjective_heads[]={"です"};
  const size_t before=collector->values().size();
  OfferDependentPoliteConnector(typed,native,tail,
      nominal?std::span<const std::string_view>(nominal_heads):std::span<const std::string_view>(adjective_heads),collector);
  if(collector->values().size()>before)return;
  // The user has started a distinguishable formal nominal construction.
  // Do not append a reason, fact, subject or polarity to a bare noun,
  // bare で, completed predicate or an i-adjective. Preserve the native
  // lexical content and all already typed grammar.
  if(nominal){
    struct Formal{std::string_view prefix,reading,display;};
    constexpr Formal formal[]={
      {"であ","る","る。"},{"であ","り","り、"},{"であ","った","った。"},
      {"であっ","た","た。"},{"であっ","て","て、"},{"であっ","ても","ても、"},
      {"であれ","ば","ば、"},{"であろ","う","う。"},{"であろ","うか","うか。"},
      {"であるた","め","め、"},{"であるためで","す","す。"},
      {"であったた","め","め、"},{"であることか","ら","ら、"},
      {"であったことか","ら","ら、"},{"であるかど","うか","うか"},
      {"であるかどう","か","か"},{"であったかど","うか","うか"},
      {"であるな","ら","ら、"},{"であるなら","ば","ば、"},
      {"ではなかっ","た","た。"},{"ではなかっ","たため","たため、"},
      {"ではないた","め","め、"},{"ではなかったた","め","め、"},
      {"ではないことか","ら","ら、"},{"ではなかったことか","ら","ら、"},
      {"でなかっ","た","た。"},{"でなかっ","たため","たため、"},
      {"でないた","め","め、"},{"でなかったた","め","め、"},
      {"でないことか","ら","ら、"},{"でなくて","も","も、"},
    };
    const size_t count=collector->values().size();
    for(const auto& item:formal){
      if(tail!=item.prefix)continue;
      std::string key(typed);key+=item.reading;
      std::string value(native);value+=item.display;
      collector->Offer(key,value);
    }
    if(collector->values().size()>count)return;
  }
  struct Ending{std::string_view typed,suffix;bool nominal_only;};
  constexpr Ending endings[]={
    {"で","す",false},{"で","しょうか",false},{"で","した",true},
    {"でし","ょうか",false},{"でし","ょう",false},{"でし","た",true},
    {"です","か",false},{"です","ね",false},
    {"でしょ","うか",false},{"でしょ","う",false},
    {"でしょう","か",false},{"でしょう","ね",false},
    {"ではあ","りません",true},{"ではあ","りませんか",true},
    {"ではあり","ません",true},{"ではあり","ませんでした",true},
    {"ではありま","せん",true},{"ではありま","せんでした",true},
    {"ではありませ","ん",true},{"ではありませ","んでした",true},
    {"ではありませんで","した",true},
    {"じゃな","いです",true},{"じゃな","かったです",true},
    {"ではな","いです",true},{"ではな","かったです",true},
    {"でございま","す",true},{"でございま","した",true},
  };
  for(const auto& e:endings){
    if(tail!=e.typed||(e.nominal_only&&!nominal))continue;
    std::string key(typed);key+=e.suffix;
    std::string value(native);value+=e.suffix;value+="。";
    collector->Offer(key,value);
  }
}

// Actual independent dictionary i-adjective -ku continuative. Only
// explicitly started negative/transition/te conjunction forms; do not
// offer an arbitrary judgement, alter the lexical head or invent facts.
inline void OfferAdjectiveKuContinuations(std::string_view typed,std::string_view native,
    std::string_view content_key,std::string_view content_value,bool adjective_ku,
    InlinePhraseCollector* collector){
  if(!collector||!adjective_ku||!InlineReading(typed)||native.empty()||native.size()>=216||
     content_key.size()<6||content_value.empty()||!content_key.ends_with("く")||
     !content_value.ends_with("く")||!typed.starts_with(content_key)||!native.starts_with(content_value))return;
  const auto tail=typed.substr(content_key.size());
  if(tail.empty()||native.substr(content_value.size())!=tail)return;
  constexpr std::string_view heads[]={"ない","なかった","ありません","ありませんでした",
     "なります","なりました","なりません","なりませんでした"};
  const auto before=collector->values().size();
  OfferDependentPoliteConnector(typed,native,tail,heads,collector);
  if(collector->values().size()>before)return;
  // The native -ku adjective can carry an explicitly typed negation or
  // transition before the same formal clauses as a witnessed predicate.
  // Do not infer ない/なる from a bare な, or erase tense or polarity.
  struct AdjectiveHead{std::string_view reading;FormalClauseKind kind;};
  constexpr AdjectiveHead adjective_heads[]={
    {"なかった",FormalClauseKind::kNegativePast}, {"ない",FormalClauseKind::kNegative},
    {"なった",FormalClauseKind::kPast}, {"なる",FormalClauseKind::kVerb},
  };
  for(const auto& h:adjective_heads){
    if(!tail.starts_with(h.reading))continue;
    const auto partial=tail.substr(h.reading.size());
    if(OfferFormalClauseNoun(typed,content_value,h.reading,partial,h.kind,collector))return;
  }
  struct Ending{std::string_view typed,add,display;};
  constexpr Ending forms[]={
    {"ないた","め","め、"},{"なかったた","め","め、"},
    {"なるた","め","め、"},{"なったた","め","め、"},
    {"なくてもよ","いです","いです。"},{"なくてもよ","いでしょうか","いでしょうか。"},
    {"なくてもかま","いません","いません。"},
    {"なくなったの","で","で、"},{"なくなったの","ですが","ですが、"},
    {"ならないほうがよ","いです","いです。"},{"ならないほうがよ","いでしょうか","いでしょうか。"},
    {"なか","ったです","ったです。"},{"なか","ったでしょうか","ったでしょうか。"},
    {"なかっ","たです","たです。"},{"なかっ","たでしょうか","たでしょうか。"},
    {"ないで","す","す。"},{"ないで","しょうか","しょうか。"},
    {"なかったで","す","す。"},{"なかったで","しょうか","しょうか。"},
    {"ありま","せん","せん。"},{"ありま","せんでした","せんでした。"},
    {"ありませ","ん","ん。"},{"ありませ","んでした","んでした。"},
    {"ありませ","んか","んか。"},{"ありませんで","した","した。"},
    {"なりま","す","す。"},{"なりま","した","した。"},{"なりま","せん","せん。"},
    {"なりまし","た","た。"},{"なりませ","ん","ん。"},{"なりませ","んでした","んでした。"},
    {"なりませんで","した","した。"},{"なりそ","うです","うです。"},
    {"なっていま","す","す。"},{"なっていま","した","した。"},{"なっていま","せん","せん。"},
    {"なっていませ","ん","ん。"},{"なっていませ","んでした","んでした。"},
    {"なくなりま","す","す。"},{"なくなりま","した","した。"},{"なくなりま","せん","せん。"},
    {"てこま","ります","ります。"},{"てこま","りました","りました。"},
    {"てすみま","せん","せん。"},{"てもうしわけありませ","ん","ん。"},
  };
  for(const auto& f:forms){
    if(tail!=f.typed)continue;
    std::string key(typed);key+=f.add;
    std::string value(native);value+=f.display;
    collector->Offer(key,value);
  }
}

// The shared godan -い stem does not identify its -く/-ぐ terminal
// form. Only dictionary-proven unambiguous terminal evidence permits it.
enum class IStemVoicing { kUnknown, kUnvoiced, kVoiced };
inline std::optional<bool> StemConnectorVoicing(
    std::string_view reading, bool generic_ta_stem,
    IStemVoicing evidence=IStemVoicing::kUnknown) {
  if(generic_ta_stem&&reading.ends_with("い")){
    if(evidence==IStemVoicing::kUnknown)return std::nullopt;
    return evidence==IStemVoicing::kVoiced;
  }
  const bool voiced=generic_ta_stem&&reading.ends_with("ん");
  if(!voiced&&reading.ends_with("ん"))return std::nullopt;
  return voiced;
}

// Productive completions of auxiliary chains after the independently
// witnessed te/de connector. This composes grammar, not dictionary words:
// the user has already typed the auxiliary stem and a partial ending.
// Keep the already converted lexical prefix and the exact auxiliary in
// kana; these are alternate suggestions, never auto-correction.
inline void OfferTeAuxiliaryChains(std::string_view typed,std::string_view native,
    std::string_view ending,InlinePhraseCollector* collector) {
  if(!collector)return;
  const auto add=[&](std::string_view suffix,std::string_view punctuation){
    std::string reading(typed);reading+=suffix;
    std::string value(native);value+=suffix;value+=punctuation;
    collector->Offer(reading,value);
  };
  struct Aux {std::string_view polite,negative;};
  constexpr Aux auxiliaries[]={
    {"い","い"},{"おり","おら"},{"あり","あら"},{"おき","おか"},
    {"み","み"},{"しまい","しまわ"},{"いただき","いただか"},
    {"もらい","もらわ"},{"くださり","くださら"},{"いき","いか"},{"き","こ"}
  };
  constexpr std::string_view polite_heads[]={"ます","ました","ません","ませんでした"};
  constexpr std::string_view negative_heads[]={"ない","なかった"};
  struct Ending {std::string_view typed,suffix;};
  constexpr Ending polite_endings[]={
    {"ま","す"},{"ま","した"},{"ま","せん"},{"まし","た"},{"まし","ょうか"},
    {"ませ","ん"},{"ませ","んでした"},{"ませ","んか"},{"ませんで","した"}
  };
  constexpr Ending negative_endings[]={
    {"な","いです"},{"な","かったです"},{"なかっ","たです"},
    {"なかっ","たでしょうか"},{"ないでくださ","い"},
    {"なければなりま","せん"},{"なくてはいけま","せん"}
  };
  for(const auto& aux:auxiliaries){
    if(ending.starts_with(aux.polite)){
      const auto tail=ending.substr(aux.polite.size());
      const size_t before=collector->values().size();
      OfferDependentPoliteConnector(typed,native,tail,polite_heads,collector);
      if(collector->values().size()>before)return;
      for(const auto& e:polite_endings)if(tail==e.typed)add(e.suffix,"。");
      if(collector->values().size()>before)return;
    }
    if(ending.starts_with(aux.negative)){
      const auto tail=ending.substr(aux.negative.size());
      const size_t before=collector->values().size();
      OfferDependentPoliteConnector(typed,native,tail,negative_heads,collector);
      if(collector->values().size()>before)return;
      for(const auto& e:negative_endings)if(tail==e.typed)add(e.suffix,"。");
      if(collector->values().size()>before)return;
    }
  }
  // Explicit aspect predicates after the witnessed te/de boundary.
  // Keep the typed いる/いた/いない/いなかった/ある/あった: temporal
  // and report clauses do not infer completion, negate or change tense.
  struct AspectHead{std::string_view reading;FormalClauseKind kind;};
  constexpr AspectHead aspect_heads[]={
    {"いなかった",FormalClauseKind::kNegativePast},{"いない",FormalClauseKind::kNegative},
    {"いる",FormalClauseKind::kVerb},{"いた",FormalClauseKind::kPast},
    {"ある",FormalClauseKind::kVerb},{"あった",FormalClauseKind::kPast},
  };
  for(const auto& h:aspect_heads){
    if(!ending.starts_with(h.reading))continue;
    if(OfferFormalClauseNoun(typed,native.substr(0,native.size()-ending.size()),h.reading,
       ending.substr(h.reading.size()),h.kind,collector))return;
  }
  struct Temporal{std::string_view typed,reading,display;};
  constexpr Temporal temporal[]={
    {"いるあい","だ","いる間"},{"いるあいだ","に","いる間に、"},
    {"いたあい","だ","いた間"},{"いたあいだ","に","いた間に、"},
    {"いないあい","だ","いない間"},{"いないあいだ","に","いない間に、"},
    {"いるとちゅ","うで","いる途中で、"},{"いたとちゅ","うで","いた途中で、"},
    {"いるうち","に","いるうちに、"},{"いないうち","に","いないうちに、"},
    {"いるかど","うか","いるかどうか"},{"いないかど","うか","いないかどうか"},
    {"からしばら","く","からしばらく"},{"からもういち","ど","からもう一度"},
    {"はじめ","て","はじめて"},
  };
  for(const auto& e:temporal){
    if(ending!=e.typed)continue;
    std::string key(typed);key+=e.reading;
    std::string value(native.substr(0,native.size()-ending.size()));value+=e.display;
    collector->Offer(key,value);
  }
  // Distinguishing prefixes of permission, prohibition, attempt and
  // request. Completed questions/commands do not get another suggestion.
  constexpr Ending explicit_ends[]={
    {"もよ","いです"},{"もよ","いでしょうか"},{"もかま","いません"},
    {"はいけ","ません"},{"はいけま","せん"},
    {"よろ","しいでしょうか"},{"よろし","いでしょうか"},
    {"みてくださ","い"},{"みていただけま","すか"},{"みていただけま","せんか"},
    {"しま","います"},{"しま","いました"},{"しまわないようにし","ます"},
    {"いただい","てありがとうございます"},{"いただい","てもよいでしょうか"},
    {"いただいてありがと","うございます"},
    {"おいたほうがよ","いです"},{"おいたほうがよ","いでしょうか"}
  };
  for(const auto& e:explicit_ends)if(ending==e.typed)add(e.suffix,"。");
}

// Productive te-form requests/continuations using actual independent verb
// POS and the fully preserved typed connector. Never turn a noun/adjective
// into a verb, fix the typed connector or invent a result, person or object.
inline void OfferTeContinuations(std::string_view typed,
    std::string_view native,std::string_view content_key,std::string_view content_value,
    bool te_stem,bool generic_ta_stem,InlinePhraseCollector* collector,
    IStemVoicing evidence=IStemVoicing::kUnknown) {
  if(!collector||!te_stem||!InlineReading(typed)||native.empty()||native.size()>=216||
     content_key.size()<6||content_value.empty()||!typed.starts_with(content_key)||
     !native.starts_with(content_value))return;
  const auto tail=typed.substr(content_key.size());
  if(tail.empty()||native.substr(content_value.size())!=tail)return;
  const bool voiced=tail.starts_with("で");
  if(!voiced&&!tail.starts_with("て"))return;
  // The native stem and the exact typed te/de connector constrain
  // sound changes; never create the other connector.
  const auto expected=StemConnectorVoicing(content_key,generic_ta_stem,evidence);
  if(!expected||voiced!=*expected)return;
  const auto ending=tail.substr(3);
  struct Ending {std::string_view typed,suffix;};
  constexpr Ending endings[]={
    {"","ください"},{"","いただけますか"},{"","おきます"},
    {"くださ","い"},{"いただ","けますか"},{"いただ","きありがとうございます"},
    {"いただけ","ますか"},{"いただけ","ませんか"},
    {"いただけま","すか"},{"いただけま","せんか"},
    {"いただき","ありがとうございます"},{"いただき","たいです"},
    {"おい","てください"},{"おき","ます"},{"おき","ました"},
    {"い","ます"},{"い","ました"},{"い","ません"},
    {"いま","す"},{"いま","した"},{"いま","せん"},
    {"おりま","す"},{"おりま","した"},
    {"もらえ","ますか"},{"もらえ","ませんか"},
    {"ほし","いです"},
  };
  const size_t before=collector->values().size();
  for(const auto& e:endings){
    if(e.typed!=ending)continue;
    std::string key(typed);key+=e.suffix;
    std::string value(native);value+=e.suffix;value+="。";
    collector->Offer(key,value);
  }
  // Keep the stable ordering and results of all existing exact endings.
  if(collector->values().size()==before)OfferTeAuxiliaryChains(typed,native,ending,collector);
}

// Continue witnessed terminal, past and hypothetical clauses. A completed
// clause may end in a comma or remain open for the next input. The selected
// candidate never changes the typed/converted prefix or completes an
// unstated object or factual result.
inline void OfferClauseContinuations(std::string_view typed,
    std::string_view native,std::string_view content_key,std::string_view content_value,
    bool terminal_verb,bool terminal_adjective,bool compatible_past,
    bool generic_ta_stem,bool conditional_stem,InlinePhraseCollector* collector,
    IStemVoicing evidence=IStemVoicing::kUnknown) {
  if(!collector||!InlineReading(typed)||native.empty()||native.size()>=216||
     content_key.size()<6||content_value.empty()||!typed.starts_with(content_key)||
     !native.starts_with(content_value))return;
  auto tail=typed.substr(content_key.size());
  if(tail.empty()||native.substr(content_value.size())!=tail)return;
  enum class Family {kTerminal,kVerbOnly,kPast,kConditional};
  Family family=Family::kTerminal;
  if(compatible_past&&(tail.starts_with("た")||tail.starts_with("だ"))){
    const auto voiced=StemConnectorVoicing(content_key,generic_ta_stem,evidence);
    if(!voiced||tail.starts_with("だ")!=*voiced)return;
    family=Family::kPast;tail.remove_prefix(3);
  }else if(conditional_stem&&tail.starts_with("ば")){
    family=Family::kConditional;tail.remove_prefix(3);
  }else if(terminal_verb||terminal_adjective){
    family=Family::kTerminal;
  }else return;
  if(family==Family::kTerminal||family==Family::kPast){
    const auto kind=family==Family::kPast?FormalClauseKind::kPast:
        terminal_verb?FormalClauseKind::kVerb:FormalClauseKind::kAdjective;
    const auto head=family==Family::kPast?typed.substr(content_key.size(),3):std::string_view{};
    if(OfferFormalClauseNoun(typed,content_value,head,tail,kind,collector))return;
  }
  struct Ending {Family family;std::string_view typed,add,display;};
  constexpr Ending endings[]={
    {Family::kTerminal,"の","で","で、"},
    {Family::kTerminal,"の","ですが","ですが、"},
    {Family::kTerminal,"の","かどうか","かどうか"},
    {Family::kTerminal,"ので","すが","すが、"},
    {Family::kTerminal,"のです","が","が、"},
    {Family::kTerminal,"かどう","か","か"},
    {Family::kTerminal,"かもしれ","ません","ません。"},
    {Family::kTerminal,"とはかぎ","りません","りません。"},
    {Family::kTerminal,"ことがあ","ります","ります。"},
    {Family::kVerbOnly,"ことがで","きます","きます。"},
    {Family::kVerbOnly,"ようにしてくださ","い","い。"},
    {Family::kVerbOnly,"ようにおねがい","します","します。"},
    // Explicitly started planning/decision constructions with a full
    // independent terminal verb. Do not offer them after nouns/adjectives,
    // or a bare terminal verb: the plan belongs to the user.
    {Family::kVerbOnly,"つも","りです","りです。"},
    {Family::kVerbOnly,"つも","りでした","りでした。"},
    {Family::kVerbOnly,"つもり","です","です。"},
    {Family::kVerbOnly,"つもり","でした","でした。"},
    {Family::kVerbOnly,"つもりで","す","す。"},
    {Family::kVerbOnly,"つもりで","した","した。"},
    {Family::kVerbOnly,"ことにし","ます","ます。"},
    {Family::kVerbOnly,"ことにし","ました","ました。"},
    {Family::kVerbOnly,"ことにしま","す","す。"},
    {Family::kVerbOnly,"ことにしま","した","した。"},
    {Family::kVerbOnly,"ことにな","りました","りました。"},
    {Family::kVerbOnly,"ことにな","ります","ります。"},
    {Family::kVerbOnly,"ことになりま","した","した。"},
    {Family::kVerbOnly,"ことになりま","す","す。"},
    {Family::kVerbOnly,"ようにしてい","ます","ます。"},
    {Family::kVerbOnly,"ようにしてい","ました","ました。"},
    {Family::kVerbOnly,"ようにしてい","ません","ません。"},
    {Family::kVerbOnly,"ようにしていま","す","す。"},
    {Family::kVerbOnly,"ようにしていま","した","した。"},
    {Family::kVerbOnly,"ようにしておりま","す","す。"},
    {Family::kPast,"の","で","で、"},
    {Family::kPast,"の","ですが","ですが、"},
    {Family::kPast,"の","かどうか","かどうか"},
    {Family::kPast,"のです","が","が、"},
    {Family::kPast,"あと","で","で、"},
    {Family::kPast,"あと","に","に、"},
    {Family::kPast,"ほ","うがよいです","うがよいです。"},
    {Family::kPast,"ほ","うがよいでしょうか","うがよいでしょうか。"},
    {Family::kPast,"ほうがよ","いです","いです。"},
    {Family::kPast,"ほうがよ","いでしょうか","いでしょうか。"},
    {Family::kPast,"らよ","いでしょうか","いでしょうか。"},
    {Family::kPast,"らいい","ですか","ですか。"},
    {Family::kPast,"かどう","か","か"},
    {Family::kPast,"かもしれ","ません","ません。"},
    {Family::kPast,"ことがあ","ります","ります。"},
    {Family::kConditional,"よ","いです","いです。"},
    {Family::kConditional,"よ","いでしょうか","いでしょうか。"},
    {Family::kConditional,"よろ","しいでしょうか","しいでしょうか。"},
    {Family::kConditional,"い","いですか","いですか。"},
    {Family::kConditional,"いいで","すか","すか。"},
  };
  for(const auto& e:endings){
    const bool family_matches=e.family==family||
        (e.family==Family::kVerbOnly&&family==Family::kTerminal&&terminal_verb);
    if(!family_matches||tail!=e.typed)continue;
    std::string reading(typed);reading+=e.add;
    std::string value(native);value+=e.display;
    collector->Offer(reading,value);
  }
}

// A lexical predicate at the end of an independently validated native
// inner segment. The caller supplies only exact dictionary-proven POS.
struct PredicateProfile {
  bool polite=false,negative=false,nominal=false,adjective=false;
  bool te=false,generic=false,terminal=false,past=false,conditional=false;
  bool noun_connector=false,adjective_ku=false;
  bool operator==(const PredicateProfile&)const=default;
  bool Any()const{return polite||negative||nominal||adjective||te||
                         terminal||past||conditional||noun_connector||adjective_ku;}
};
inline void OfferWitnessedInnerPredicate(
    std::string_view typed,std::string_view native,
    std::string_view prefix_key,std::string_view prefix_value,
    std::string_view lexical_key,std::string_view lexical_value,
    std::string_view last_tail,const PredicateProfile& profile,
    IStemVoicing evidence,InlinePhraseCollector* collector,bool allow_empty_prefix=false){
  if(!collector||!profile.Any()||prefix_key.empty()!=prefix_value.empty()||
     (!allow_empty_prefix&&prefix_key.empty())||
     lexical_key.size()<6||lexical_value.empty()||last_tail.empty())return;
  std::string content_key(prefix_key);content_key+=lexical_key;
  std::string content_value(prefix_value);content_value+=lexical_value;
  // Every byte of the original native clause, including its lexical
  // surfaces and already typed grammar, must be copied without edits.
  if(!typed.starts_with(content_key)||!native.starts_with(content_value)||
     typed.substr(content_key.size())!=last_tail||
     native.substr(content_value.size())!=last_tail)return;
  const size_t before=collector->values().size();
  OfferPredicateContinuations(typed,native,content_key,content_value,
      profile.polite,profile.negative,collector);
  if(collector->values().size()==before)
    OfferAdjectiveKuContinuations(typed,native,content_key,content_value,profile.adjective_ku,collector);
  if(collector->values().size()==before)
    OfferNounReportConnectors(typed,native,content_key,content_value,profile.noun_connector,collector);
  if(collector->values().size()==before)
    OfferCopulaContinuations(typed,native,content_key,content_value,
        profile.nominal,profile.adjective,collector);
  if(collector->values().size()==before)
    OfferTeContinuations(typed,native,content_key,content_value,
        profile.te,profile.generic,collector,evidence);
  if(collector->values().size()==before)
    OfferClauseContinuations(typed,native,content_key,content_value,
        profile.terminal,profile.adjective,profile.past,profile.generic,
        profile.conditional,collector,evidence);
}

// Existing productive grammar already knows the canonical written forms.
// If the native predictor has converted part of the grammatical tail,
// allow a continuation only when that canonical output begins with the
// entire original native candidate, byte for byte. The temporary raw-tail
// probe is never displayed; it yields exact longer reading+surface pairs.
inline void OfferPreservedConvertedPredicate(
    std::string_view typed,std::string_view native,
    std::string_view prefix_key,std::string_view prefix_value,
    std::string_view lexical_key,std::string_view lexical_value,
    PredicateProfile profile,IStemVoicing evidence,InlinePhraseCollector* collector){
  if(!collector||!InlineReading(typed)||native.empty()||native.size()>=216||
     prefix_key.empty()!=prefix_value.empty()||
     lexical_key.size()<6||lexical_value.empty()||lexical_key==lexical_value)return;
  profile.noun_connector=false;profile.nominal=false;
  if(!profile.Any())return;
  const std::string content_key=std::string(prefix_key)+std::string(lexical_key);
  const std::string content_value=std::string(prefix_value)+std::string(lexical_value);
  if(!typed.starts_with(content_key)||!native.starts_with(content_value))return;
  const auto tail=typed.substr(content_key.size());
  const auto converted_tail=native.substr(content_value.size());
  if(!InlineKanaReading(tail,6)||converted_tail.empty()||converted_tail==tail)return;
  const std::string raw=content_value+std::string(tail);
  InlinePhraseCollector probe(typed);
  OfferWitnessedInnerPredicate(typed,raw,prefix_key,prefix_value,lexical_key,
      lexical_value,tail,profile,evidence,&probe,true);
  for(size_t i=0;i<probe.values().size();++i){
    const auto& value=probe.values()[i];
    if(value.size()>native.size()&&value.starts_with(native))
      collector->Offer(probe.readings()[i],value);
  }
}

// Native real-time prediction can split a converted independent predicate
// from one or more still-raw functional units, e.g. 送り | たい | と.
// Recover the exact lexical/content boundary without borrowing a leading
// POS, guessing a grammar token, or rewriting any preceding native surface.
struct RawTailUnit {
  std::string_view key,value,content_key,content_value;
};
struct RawTailBoundary {
  size_t key_at,value_at,content_key_size,content_value_size;
};
inline std::optional<RawTailBoundary> FindSplitRawTail(
    std::string_view key,std::string_view value,std::span<const RawTailUnit> units,
    size_t suffix_key_at=0,size_t suffix_value_at=0){
  if(units.size()<2||units.size()>kLongInlineUnits||
     suffix_key_at>=key.size()||suffix_value_at>=value.size()||
     !InlineReading(key.substr(suffix_key_at)))return std::nullopt;
  size_t ka=0,va=0;bool suffix_boundary=false;
  std::vector<RawTailBoundary> boundaries;
  for(const auto& unit:units){
    if(unit.key.empty()||unit.value.empty()||
       unit.key.size()>key.size()-ka||unit.value.size()>value.size()-va||
       key.substr(ka,unit.key.size())!=unit.key||
       value.substr(va,unit.value.size())!=unit.value||
       !unit.key.starts_with(unit.content_key)||!unit.value.starts_with(unit.content_value)||
       unit.content_key.empty()!=unit.content_value.empty()||
       (unit.content_key.empty()&&unit.key!=unit.value))return std::nullopt;
    if(ka==suffix_key_at&&va==suffix_value_at)suffix_boundary=true;
    boundaries.push_back({ka,va,unit.content_key.size(),unit.content_value.size()});
    ka+=unit.key.size();va+=unit.value.size();
  }
  if(ka!=key.size()||va!=value.size()||!suffix_boundary)return std::nullopt;
  size_t end=units.size();
  while(end>0){
    const auto& u=units[end-1];
    const auto& b=boundaries[end-1];
    if(b.key_at<suffix_key_at||b.value_at<suffix_value_at||u.key!=u.value||
       !InlineKanaReading(u.key,3)||
       !(u.content_key.empty()||(u.content_key==u.key&&u.content_value==u.value)))break;
    --end;
  }
  if(end==0||end==units.size())return std::nullopt;
  const auto& u=units[end-1];const auto& b=boundaries[end-1];
  // The nearest independently converted unit must itself carry a lexical
  // surface. Never skip a conflicting converted unit to guess an older word.
  if(b.key_at<suffix_key_at||b.value_at<suffix_value_at||
     u.content_key==u.content_value||u.content_key.size()<6||
     !InlineKanaReading(u.content_key,6))return std::nullopt;
  const auto tail=key.substr(b.key_at+b.content_key_size);
  if(!InlineKanaReading(tail,3)||value.substr(b.value_at+b.content_value_size)!=tail)
    return std::nullopt;
  return b;
}

// Original compact picker catalog. Does not replace the full Mozc rewriters.
// Only literal whole readings can trigger an opt-in contextual candidate.
struct Symbol {
  const char* glyph;
  const char* group;
  const char* terms;
  const char* reading;
};
inline constexpr Symbol kSymbols[] = {
    {"😊", "表情", "えがお 笑顔 うれしい", "うれしい"},
    {"😄", "表情", "にこにこ 楽しい", "たのしい"},
    {"😂", "表情", "わらう 笑う 涙", "おもしろい"},
    {"😅", "表情", "あせ 汗 困る", ""},
    {"😭", "表情", "なく 泣く 悲しい", "かなしい"},
    {"😴", "表情", "ねる 寝る 眠い", "おやすみ"},
    {"😲", "表情", "びっくり 驚く", "びっくり"},
    {"🙏", "気持ち", "おねがい お願い 感謝 ありがとう", "ありがとう"},
    {"👍", "気持ち", "いいね 了解 りょうかい", "いいね"},
    {"👏", "気持ち", "はくしゅ 拍手 すごい", "すごい"},
    {"🙌", "気持ち", "ばんざい 万歳", "やった"},
    {"❤", "気持ち", "はーと ハート 愛", ""},
    {"🎉", "気持ち", "お祝い おいわい 誕生日", "おめでとう"},
    {"✨", "気持ち", "きらきら 星", ""},
    {"🌸", "自然", "さくら 桜 春", "さくら"},
    {"🌞", "自然", "はれ 晴れ 太陽", "おはよう"},
    {"🌙", "自然", "つき 月 夜", "こんばんは"},
    {"☔", "自然", "あめ 雨 傘", ""},
    {"🐈", "自然", "ねこ 猫", ""},
    {"🐕", "自然", "いぬ 犬", ""},
    {"⚾", "暮らし", "やきゅう 野球", "やきゅう"},
    {"⚽", "暮らし", "さっかー サッカー", "さっかー"},
    {"☕", "暮らし", "こーひー コーヒー 休憩", "おつかれさま"},
    {"🍙", "暮らし", "おにぎり ご飯", ""},
    {"📧", "暮らし", "めーる メール 連絡", ""},
    {"✅", "暮らし", "ちぇっく 確認 済み", ""},
    {"(^^)", "顔文字", "にこ 笑顔 えがお", ""},
    {"(≧▽≦)", "顔文字", "嬉しい うれしい", ""},
    {"(T_T)", "顔文字", "かなしい 涙 泣く", ""},
    {"m(_ _)m", "顔文字", "おじぎ お願い お詫び ごめん", "ごめんなさい"},
    {"(・ω・)ノ", "顔文字", "あいさつ 挨拶", "こんにちは"},
    {"(｀・ω・´)ゞ", "顔文字", "了解 りょうかい", "りょうかい"},
    {"(´・ω・｀)", "顔文字", "しょんぼり 悲しい", ""},
    {"( ˘ω˘ )", "顔文字", "おやすみ 眠い", ""},
};

inline const Symbol* ContextSymbol(std::string_view key) {
  if (key.empty() || key.size() > 36) return nullptr;
  for (const Symbol& symbol : kSymbols) {
    if (key == symbol.reading) return &symbol;
  }
  return nullptr;
}

inline std::chrono::year_month_day Today() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  if (localtime_s(&local, &now) != 0) return {};
#else
  if (localtime_r(&now, &local) == nullptr) return {};
#endif
  return std::chrono::year{local.tm_year + 1900} /
         (local.tm_mon + 1) / local.tm_mday;
}

inline std::string Normalize(std::string_view key) {
  // Only convert full-width ASCII. Never partially parse other characters.
  std::string s;
  s.reserve(key.size());
  for (size_t i = 0; i < key.size(); ++i) {
    if (i + 2 < key.size() && static_cast<unsigned char>(key[i]) == 0xef) {
      const auto b = static_cast<unsigned char>(key[i + 1]);
      const auto c = static_cast<unsigned char>(key[i + 2]);
      if ((b == 0xbc && c >= 0x81 && c <= 0xbf) ||
          (b == 0xbd && c >= 0x80 && c <= 0x9e)) {
        s += static_cast<char>(b == 0xbc ? c - 0x60 : c - 0x20);
        i += 2;
        continue;
      }
    }
    s += key[i];
  }
  return s;
}

inline std::optional<double> Number(std::string_view s) {
  if (s.empty() || s.size() > 15 ||
      s.find_first_not_of("0123456789.-") != s.npos) return std::nullopt;
  double value = 0.0;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), value,
                                 std::chars_format::fixed);
  if (r.ec != std::errc() || r.ptr != s.data() + s.size() ||
      !std::isfinite(value)) return std::nullopt;
  return value;
}

inline std::string Format(double value) {
  char out[48];
  const auto r = std::to_chars(out, out + sizeof(out), value,
                               std::chars_format::general, 12);
  return r.ec == std::errc() ? std::string(out, r.ptr) : std::string();
}

// Bounded, locale-independent arithmetic for explicit trailing '=' conversion
// commands. No eval, functions, variables, filesystem or process access.
class Arithmetic {
 public:
  explicit Arithmetic(std::string_view expression) : remaining_(expression) {}
  std::optional<double> Parse() {
    if (remaining_.empty() || remaining_.size() > 80) return std::nullopt;
    auto n = Sum(0);
    if (!n || !remaining_.empty() || !std::isfinite(*n)) return std::nullopt;
    return n;
  }
 private:
  bool Take(char c) {
    if (remaining_.empty() || remaining_.front() != c) return false;
    remaining_.remove_prefix(1);
    return true;
  }
  std::optional<double> Atom(size_t depth) {
    if (depth >= 8 || remaining_.empty()) return std::nullopt;
    if (Take('+')) return Atom(depth + 1);
    if (Take('-')) {
      auto n = Atom(depth + 1);
      return n ? std::optional<double>(-*n) : std::nullopt;
    }
    if (Take('(')) {
      auto n = Sum(depth + 1);
      return n && Take(')') ? n : std::nullopt;
    }
    const size_t length = remaining_.find_first_not_of("0123456789.");
    const auto input = remaining_.substr(0, length);
    auto n = Number(input);
    if (n) remaining_.remove_prefix(input.size());
    return n;
  }
  std::optional<double> Product(size_t depth) {
    auto n = Atom(depth);
    while (n && !remaining_.empty()) {
      const char op = remaining_.front();
      if (op != '*' && op != '/') break;
      remaining_.remove_prefix(1);
      auto right = Atom(depth);
      if (!right || (op == '/' && *right == 0.0)) return std::nullopt;
      *n = op == '*' ? *n * *right : *n / *right;
      if (!std::isfinite(*n)) return std::nullopt;
    }
    return n;
  }
  std::optional<double> Sum(size_t depth) {
    auto n = Product(depth);
    while (n && !remaining_.empty()) {
      const char op = remaining_.front();
      if (op != '+' && op != '-') break;
      remaining_.remove_prefix(1);
      auto right = Product(depth);
      if (!right) return std::nullopt;
      *n = op == '+' ? *n + *right : *n - *right;
      if (!std::isfinite(*n)) return std::nullopt;
    }
    return n;
  }
  std::string_view remaining_;
};

// Explicit, offline IPv4 subnet utilities. Parse every character; no DNS,
// interface inspection, network access, or persistence. A /31 has two usable
// endpoints for point-to-point links; a /32 represents a single host.
inline std::optional<unsigned> UnsignedDecimal(std::string_view text,
                                               unsigned max) {
  unsigned value = 0;
  if (text.empty()) return std::nullopt;
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
  if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size() ||
      value > max) return std::nullopt;
  return value;
}

inline std::string IPv4Text(uint32_t address) {
  return std::to_string(address >> 24) + "." +
         std::to_string((address >> 16) & 255u) + "." +
         std::to_string((address >> 8) & 255u) + "." +
         std::to_string(address & 255u);
}

inline std::optional<uint32_t> ParseIPv4(std::string_view ip) {
  uint32_t address = 0;
  for (int i = 0; i < 4; ++i) {
    const size_t dot = ip.find('.');
    if ((i < 3) != (dot != ip.npos)) return std::nullopt;
    const auto octet = ip.substr(0, dot);
    if (octet.size() > 3) return std::nullopt;
    const auto value = UnsignedDecimal(octet, 255);
    if (!value) return std::nullopt;
    address = (address << 8) | *value;
    if (i < 3) ip.remove_prefix(dot + 1);
  }
  return address;
}

inline std::string Subnet(std::string_view expr) {
  const size_t colon = expr.find(':');
  std::string_view command;
  std::optional<uint32_t> probe;
  if (colon != expr.npos) {
    command = expr.substr(0, colon);
    expr.remove_prefix(colon + 1);
    if (command == "in") {
      const size_t comma = expr.find(',');
      if (comma == expr.npos) return {};
      probe = ParseIPv4(expr.substr(0, comma));
      if (!probe) return {};
      expr.remove_prefix(comma + 1);
    } else if (command != "net" && command != "mask" && command != "range" &&
               command != "hosts" && command != "broadcast" && command != "cidr") {
      return {};
    }
  } else {
    command = "net";
  }
  const size_t slash = expr.find('/');
  if (slash == expr.npos) return {};
  const auto prefix = UnsignedDecimal(expr.substr(slash + 1), 32);
  const auto address = ParseIPv4(expr.substr(0, slash));
  if (!prefix || !address) return {};
  const uint32_t mask = *prefix == 0 ? 0u : (~uint32_t{0}) << (32 - *prefix);
  const uint32_t network = *address & mask;
  const uint32_t last = network | ~mask;
  const uint64_t total = uint64_t{1} << (32 - *prefix);
  const uint64_t usable = *prefix >= 31 ? total : total - 2;
  const uint32_t first_host = *prefix >= 31 ? network : network + 1;
  const uint32_t last_host = *prefix >= 31 ? last : last - 1;
  const std::string cidr = IPv4Text(network) + "/" + std::to_string(*prefix);
  if (command == "in") {
    if ((*probe & mask) != network) return "範囲外：" + cidr;
    if (*prefix < 31 && *probe == network) return "範囲内（ネットワークアドレス）：" + cidr;
    if (*prefix < 31 && *probe == last) return "範囲内（ブロードキャスト）：" + cidr;
    return "範囲内：" + cidr;
  }
  if (command == "net") return cidr;
  if (command == "mask") return IPv4Text(mask);
  if (command == "broadcast") return *prefix >= 31 ? "該当なし" : IPv4Text(last);
  if (command == "range") return IPv4Text(first_host) + " ～ " + IPv4Text(last_host);
  if (command == "hosts") return std::to_string(usable);
  return cidr + " / マスク " + IPv4Text(mask) + " / 使用可能 " + std::to_string(usable) + " IP";
}

// Explicit elapsed clock times with a single '~' separator and 24h clocks.
// End earlier than start means the following day; equal means zero.
inline std::optional<unsigned> TimeMinutes(std::string_view text,
                                           unsigned max_hours) {
  const size_t colon = text.find(':');
  if (colon == text.npos || colon < 1 || colon > (max_hours < 100 ? 2u : 4u) ||
      text.size() != colon + 3)
    return std::nullopt;
  const auto h = UnsignedDecimal(text.substr(0, colon), max_hours);
  const auto m = UnsignedDecimal(text.substr(colon + 1), 59);
  if (!h || !m) return std::nullopt;
  return *h * 60 + *m;
}

inline std::string DurationText(unsigned minutes) {
  return std::to_string(minutes / 60) + "時間" + std::to_string(minutes % 60) + "分";
}

inline std::optional<unsigned> ElapsedMinutes(std::string_view expr) {
  const size_t sep = expr.find('~');
  if (sep == expr.npos) return std::nullopt;
  const auto start = TimeMinutes(expr.substr(0, sep), 23);
  const auto end = TimeMinutes(expr.substr(sep + 1), 23);
  if (!start || !end) return std::nullopt;
  return (*end + 1440 - *start) % 1440;
}

inline std::string ElapsedTime(std::string_view expr) {
  // Explicit work-time calculation: clock interval minus actual break.
  if (expr.starts_with("work:")) {
    expr.remove_prefix(5);
    const size_t minus = expr.find('-');
    if (minus == expr.npos) return {};
    const auto elapsed = ElapsedMinutes(expr.substr(0, minus));
    const auto rest = TimeMinutes(expr.substr(minus + 1), 23);
    if (!elapsed || !rest || *rest > *elapsed) return {};
    return DurationText(*elapsed - *rest);
  }
  // Explicit duration arithmetic: sum or subtract durations, not wall
  // clock times. A duration can exceed 24 hours.
  if (expr.starts_with("sum:")) {
    expr.remove_prefix(4);
    const auto first_sep = expr.find_first_of("+-");
    const auto first = TimeMinutes(expr.substr(0, first_sep), 9999);
    if (!first || first_sep == expr.npos) return {};
    int64_t total = *first;
    expr.remove_prefix(first_sep);
    unsigned count = 1;
    while (!expr.empty() && ++count <= 12) {
      const char op = expr.front();
      expr.remove_prefix(1);
      const size_t sep = expr.find_first_of("+-");
      const auto part = TimeMinutes(expr.substr(0, sep), 9999);
      if (!part) return {};
      total += op == '+' ? int64_t(*part) : -int64_t(*part);
      if (sep == expr.npos) { expr = {}; break; }
      expr.remove_prefix(sep);
    }
    if (!expr.empty() || total < 0 || total > 9999 * 60 + 59) return {};
    return DurationText(static_cast<unsigned>(total));
  }
  const auto elapsed = ElapsedMinutes(expr);
  return elapsed ? DurationText(*elapsed) : std::string();
}

// Theoretical transfer time from explicit data size / link speed. Decimal
// units (GB, Gbps) and binary units (GiB, MiB/s) are not interchangeable.
inline std::string TransferTime(std::string_view expr) {
  const size_t slash = expr.find('/');
  if (slash == expr.npos) return {};
  struct Unit { std::string_view suffix; double multiplier; };
  constexpr Unit sizes[] = {{"TiB",1099511627776.0}, {"GiB",1073741824.0},
      {"MiB",1048576}, {"KiB",1024}, {"TB",1e12}, {"GB",1e9},
      {"MB",1e6}, {"kB",1e3}, {"B",1}};
  constexpr Unit rates[] = {{"Tbps",1e12/8}, {"Gbps",1e9/8},
      {"Mbps",1e6/8}, {"kbps",1e3/8}, {"bps",1.0/8},
      {"TiB/s",1099511627776.0}, {"GiB/s",1073741824.0},
      {"MiB/s",1048576}, {"KiB/s",1024}, {"TB/s",1e12},
      {"GB/s",1e9}, {"MB/s",1e6}, {"kB/s",1e3}, {"B/s",1}};
  auto measure = [](std::string_view text, const auto& units) -> std::optional<double> {
    for (const auto& u : units) {
      if (!text.ends_with(u.suffix)) continue;
      auto value = Number(text.substr(0, text.size() - u.suffix.size()));
      if (value && *value > 0) return *value * u.multiplier;
    }
    return std::nullopt;
  };
  const auto bytes = measure(expr.substr(0, slash), sizes);
  const auto rate = measure(expr.substr(slash + 1), rates);
  if (!bytes || !rate) return {};
  const double seconds = *bytes / *rate;
  if (!std::isfinite(seconds) || seconds > 315576000000.0) return {};
  if (seconds < 1) return "理論値：1秒未満";
  const auto rounded = static_cast<uint64_t>(std::llround(seconds));
  return "理論値：約" + (rounded >= 86400 ? std::to_string(rounded / 86400) + "日" : "") +
      std::to_string(rounded / 3600 % 24) + "時間" +
      std::to_string(rounded / 60 % 60) + "分" +
      std::to_string(rounded % 60) + "秒";
}

// Explicit measurements for backup/transfer reports. Byte units stay
// distinct from link bit rates. These are calculations from supplied
// measurements, not network probes, disk inspection or compression tests.
inline std::optional<double> BackupBytes(std::string_view text) {
  struct Unit { std::string_view suffix; double factor; };
  constexpr Unit units[]={{"TiB",1099511627776.0},{"GiB",1073741824.0},
      {"MiB",1048576.0},{"KiB",1024.0},{"TB",1e12},{"GB",1e9},{"MB",1e6},
      {"kB",1e3},{"KB",1e3},{"B",1.0}};
  for(const auto& u:units) {
    if(!text.ends_with(u.suffix))continue;
    const auto digits=text.substr(0,text.size()-u.suffix.size());
    const auto value=Number(digits);
    if(!value||digits.starts_with('-')||*value<0)return std::nullopt;
    const double bytes=*value*u.factor;
    if(bytes>1e18||(bytes>0&&bytes<1))return std::nullopt;
    return bytes;
  }
  return std::nullopt;
}
inline std::optional<uint64_t> BackupDuration(std::string_view text) {
  const auto colon=text.find(':');
  if(colon==text.npos||colon<1||colon>4)return std::nullopt;
  const auto hour=UnsignedDecimal(text.substr(0,colon),9999);
  const auto tail=text.substr(colon+1);
  if(!hour||(tail.size()!=2&&tail.size()!=5))return std::nullopt;
  const auto minute=UnsignedDecimal(tail.substr(0,2),59);
  if(!minute)return std::nullopt;
  unsigned seconds=0;
  if(tail.size()==5) {
    if(tail[2]!=':')return std::nullopt;
    const auto part=UnsignedDecimal(tail.substr(3),59);
    if(!part)return std::nullopt;
    seconds=*part;
  }
  const uint64_t total=uint64_t(*hour)*3600+uint64_t(*minute)*60+seconds;
  return total?std::optional<uint64_t>(total):std::nullopt;
}
inline std::string BackupFormat(double value) {
  // Six significant digits are enough for reported measurements; retain
  // scientific notation for a genuinely tiny nonzero throughput.
  char buf[48];
  const auto r=std::to_chars(buf,buf+sizeof(buf),value,std::chars_format::general,6);
  return r.ec==std::errc()?std::string(buf,r.ptr):std::string();
}
inline std::string BackupSizeText(double bytes,bool binary) {
  constexpr std::array<std::string_view,5> decimal={"B","kB","MB","GB","TB"};
  constexpr std::array<std::string_view,5> iec={"B","KiB","MiB","GiB","TiB"};
  const double base=binary?1024.0:1000.0;
  bytes=std::abs(bytes);
  size_t i=0;
  while(i<4&&bytes>=base){bytes/=base;++i;}
  return BackupFormat(bytes)+std::string((binary?iec:decimal)[i]);
}
inline std::string BackupMetrics(std::string_view expr) {
  const auto colon=expr.find(':');
  if(colon==expr.npos)return {};
  const auto kind=expr.substr(0,colon);
  expr.remove_prefix(colon+1);
  const auto comma=expr.find(',');
  if(comma==expr.npos||expr.find(',',comma+1)!=expr.npos)return {};
  const auto a=expr.substr(0,comma),b=expr.substr(comma+1);
  if(kind=="rate") {
    const auto bytes=BackupBytes(a);
    const auto duration=BackupDuration(b);
    if(!bytes||!duration)return {};
    const double rate=*bytes/double(*duration);
    return "平均：約"+BackupFormat(rate/1e6)+"MB/s / "+
           BackupFormat(rate/1048576.0)+"MiB/s / "+BackupFormat(rate*8.0/1e6)+"Mbps";
  }
  if(kind=="files") {
    if(a.empty()||a.size()>13||a.find_first_not_of("0123456789")!=a.npos)return {};
    uint64_t count=0;
    const auto read=std::from_chars(a.data(),a.data()+a.size(),count);
    const auto duration=BackupDuration(b);
    if(read.ec!=std::errc()||read.ptr!=a.data()+a.size()||count>1000000000000ULL||!duration)return {};
    const double rate=double(count)/double(*duration);
    return "平均：約"+BackupFormat(rate)+"件/秒 / "+BackupFormat(rate*60)+"件/分 / "+BackupFormat(rate*3600)+"件/時間";
  }
  if(kind!="sizechange"&&kind!="compression")return {};
  const auto before=BackupBytes(a),after=BackupBytes(b);
  if(!before||!after||(kind=="compression"&&*before==0))return {};
  const double delta=*after-*before;
  const std::string sign=delta>0?"+":(delta<0?"-":"");
  const std::string size=sign+BackupSizeText(delta,false)+" ("+sign+BackupSizeText(delta,true)+")";
  const std::string percent=*before>0?BackupFormat(std::abs(delta)/ *before*100.0)+"%":"—";
  const std::string relation=delta>0?"増加":(delta<0?"削減":"増減");
  if(kind=="compression")
    return "保存容量比：約"+BackupFormat(*after/ *before*100.0)+"% / "+relation+"率："+percent+" / 容量差："+size;
  return "容量差："+size+" / "+relation+"率："+percent;
}

constexpr uint64_t kWorkTimeCap=3155760000ULL;
inline std::optional<uint64_t> WorkUnsigned(std::string_view text,uint64_t cap) {
  if(text.empty()||text.size()>19||text.find_first_not_of("0123456789")!=text.npos)return std::nullopt;
  uint64_t n=0;auto r=std::from_chars(text.data(),text.data()+text.size(),n);
  if(r.ec!=std::errc{}||r.ptr!=text.data()+text.size()||n>cap)return std::nullopt;
  return n;
}
struct WorkQuantity {uint64_t value;bool files;};
inline std::optional<WorkQuantity> ParseWorkQuantity(std::string_view text) {
  constexpr uint64_t cap=1000000000000000000ULL;
  for(auto suffix:{std::string_view("件"),std::string_view("f")})
    if(text.ends_with(suffix)){
      const auto n=WorkUnsigned(text.substr(0,text.size()-suffix.size()),1000000000000ULL);
      if(!n)return std::nullopt;return WorkQuantity{*n,true};
    }
  struct Unit{std::string_view suffix;uint64_t mult;};
  constexpr Unit units[]={{"TiB",1099511627776ULL},{"GiB",1073741824ULL},{"MiB",1048576ULL},{"KiB",1024ULL},{"TB",1000000000000ULL},{"GB",1000000000ULL},{"MB",1000000ULL},{"kB",1000ULL},{"B",1ULL}};
  for(const auto& u:units)if(text.ends_with(u.suffix)){
    auto n=text.substr(0,text.size()-u.suffix.size());size_t dot=n.find('.');
    auto whole=WorkUnsigned(n.substr(0,dot),cap/u.mult);if(!whole)return std::nullopt;
    uint64_t amount=*whole*u.mult;
    if(dot!=n.npos){
      auto frac=n.substr(dot+1);if(frac.empty()||frac.size()>6)return std::nullopt;
      auto f=WorkUnsigned(frac,999999);if(!f)return std::nullopt;
      uint64_t divisor=1;for(size_t i=0;i<frac.size();++i)divisor*=10;
      uint64_t product=*f*u.mult,rounded=product/divisor+(product%divisor>=divisor/2);
      if(rounded>cap-amount)return std::nullopt;amount+=rounded;
    }
    return WorkQuantity{amount,false};
  }
  return std::nullopt;
}
// Quotient/remainder doubling avoids even transient product overflow.
inline std::optional<uint64_t> WorkCeilProduct(uint64_t a,uint64_t b,uint64_t divisor,uint64_t cap=kWorkTimeCap) {
  if(divisor==0)return std::nullopt;
  if(a==0||b==0)return uint64_t{0};
  uint64_t q=a/divisor,r=a%divisor,oq=0,orr=0;
  while(b){
    if(b&1){
      const bool carry=orr>=divisor-r;
      orr=carry?orr-(divisor-r):orr+r;
      if(q>cap-oq)return std::nullopt;oq+=q;
      if(carry){if(oq==cap)return std::nullopt;++oq;}
    }
    b>>=1;if(!b)break;
    const bool carry=r>=divisor-r;
    r=carry?r-(divisor-r):r+r;
    if(q>cap/2)return std::nullopt;q*=2;
    if(carry){if(q==cap)return std::nullopt;++q;}
  }
  if(orr){if(oq==cap)return std::nullopt;++oq;}
  return oq;
}
inline std::string WorkTimeText(uint64_t sec) {
  return (sec>=86400?std::to_string(sec/86400)+"日":"")+
      std::to_string(sec/3600%24)+"時間"+std::to_string(sec/60%60)+"分"+
      std::to_string(sec%60)+"秒";
}
inline std::string WorkEstimate(std::string_view expr) {
  const bool cycle=expr.starts_with("cycle:");
  if(!cycle&&!expr.starts_with("eta:"))return {};
  expr.remove_prefix(cycle?6:4);
  std::array<std::string_view,4> args{};
  const size_t need=cycle?4:3;
  for(size_t i=0;i<need;++i){
    auto pos=expr.find(',');
    if((i+1<need&&pos==expr.npos)||(i+1==need&&pos!=expr.npos))return {};
    args[i]=expr.substr(0,pos);
    if(pos!=expr.npos)expr.remove_prefix(pos+1);
  }
  const auto total=ParseWorkQuantity(args[0]),done=ParseWorkQuantity(args[1]);
  const auto duration=BackupDuration(args[need-1]);
  if(!total||!done||!duration||!total->value||!done->value||total->files!=done->files)return {};
  if(!cycle){
    if(done->value>total->value)return {};
    auto left=WorkCeilProduct(total->value-done->value,*duration,done->value);
    if(!left||*duration>kWorkTimeCap-*left)return {};
    return "進捗：約"+BackupFormat(double(done->value)*100.0/double(total->value))+"% / 残り時間：約"+
      WorkTimeText(*left)+" / 合計：約"+WorkTimeText(*left+*duration);
  }
  if(!args[2].ends_with("d"))return {};
  auto days=WorkUnsigned(args[2].substr(0,args[2].size()-1),36525);
  if(!days||!*days||*duration>*days*86400)return {};
  const uint64_t n=total->value/done->value+(total->value%done->value!=0);
  const uint64_t interval=*days*86400;
  if(n-1>kWorkTimeCap/interval)return {};
  const uint64_t last_start=(n-1)*interval;
  const uint64_t last_quantity=total->value%done->value?total->value%done->value:done->value;
  auto last=WorkCeilProduct(last_quantity,*duration,done->value);
  if(!last||*last>kWorkTimeCap-last_start||(n-1)> (kWorkTimeCap-*last)/ *duration)return {};
  return "必要回数："+std::to_string(n)+"回 / 最終開始："+WorkTimeText(last_start)+
      "後 / 完了：約"+WorkTimeText(last_start+*last)+"後 / 実作業：約"+WorkTimeText((n-1)* *duration+*last);
}

// Explicit, unsigned 64-bit IT conversions. Never executes a command.
inline std::optional<uint64_t> ParseTechInteger(std::string_view text) {
  int base = 10;
  if (text.starts_with("0x") || text.starts_with("0X")) base = 16;
  else if (text.starts_with("0b") || text.starts_with("0B")) base = 2;
  else if (text.starts_with("0o") || text.starts_with("0O")) base = 8;
  if (base != 10) text.remove_prefix(2);
  if (text.empty() || text.size() > 64 ||
      text.find_first_not_of("0123456789abcdefABCDEF") != text.npos)
    return std::nullopt;
  uint64_t number = 0;
  const auto r = std::from_chars(text.data(), text.data()+text.size(), number, base);
  if (r.ec != std::errc() || r.ptr != text.data()+text.size()) return std::nullopt;
  return number;
}
inline std::string FormatTechInteger(uint64_t number, int base) {
  char buf[64];
  const auto r = std::to_chars(buf, buf+sizeof(buf), number, base);
  if (r.ec != std::errc()) return {};
  std::string out(buf,r.ptr);
  for (char& c : out) if (c >= 'a' && c <= 'f') c -= 'a'-'A';
  return std::string(base == 16 ? "0x" : base == 2 ? "0b" : base == 8 ? "0o" : "")+out;
}
inline std::string TechNumber(std::string_view expr) {
  if (expr.size() > 95) return {};
  const size_t colon = expr.find(':');
  if (colon == expr.npos) return {};
  const auto name = expr.substr(0,colon);
  const auto args = expr.substr(colon+1);
  // POSIX ordinary rwx permissions. Special mode bits deliberately unsupported.
  if (name == "perm") {
    if (args.size()!=3 || args.find_first_not_of("01234567")!=args.npos) return {};
    std::string text;
    for(char c:args) {
      const unsigned n = c-'0';
      text += (n&4) ? 'r' : '-';
      text += (n&2) ? 'w' : '-';
      text += (n&1) ? 'x' : '-';
    }
    return text;
  }
  if (name == "mode") {
    if(args.size()!=9) return {};
    std::string text;
    for(size_t i=0;i<9;i+=3) {
      unsigned n=0;
      for(size_t j=0;j<3;++j) {
        if(args[i+j]=="rwx"[j]) n |= 4u>>j;
        else if(args[i+j]!='-') return {};
      }
      text+=static_cast<char>('0'+n);
    }
    return text;
  }
  const int base = name=="hex"?16:name=="bin"?2:name=="oct"?8:name=="dec"?10:0;
  if(base) {
    const auto v=ParseTechInteger(args);
    return v?FormatTechInteger(*v,base):std::string();
  }
  if(name!="and" && name!="or" && name!="xor" && name!="shl" && name!="shr") return {};
  const auto comma=args.find(',');
  if(comma==args.npos || args.find(',',comma+1)!=args.npos) return {};
  const auto a=ParseTechInteger(args.substr(0,comma));
  const auto b=ParseTechInteger(args.substr(comma+1));
  if(!a || !b) return {};
  uint64_t v=0;
  if(name=="and") v=*a & *b;
  else if(name=="or") v=*a | *b;
  else if(name=="xor") v=*a ^ *b;
  else {
    if(*b>=64) return {};
    if(name=="shl") {
      if(*a>(~uint64_t{0} >> *b)) return {};
      v=*a << *b;
    } else v=*a >> *b;
  }
  return FormatTechInteger(v,16);
}

// Explicit log time conversion. Only fixed offsets are accepted; neither
// the computer's timezone nor daylight saving is inferred. Use integer nanoseconds
// internally, including negative UNIX times; both endpoints and their
// full span fit int64_t within the 1900–2100 civil-time range.
inline std::optional<int64_t> TimestampNanos(std::string_view expr) {
  using namespace std::chrono;
  using Nanos=nanoseconds;
  sys_time<Nanos> utc;
  if(expr.starts_with("unixms:") || expr.starts_with("unix:")) {
    const bool ms=expr.starts_with("unixms:");
    expr.remove_prefix(ms?7:5);
    if(expr.empty() || expr.size()>15 || expr.front()=='+')return {};
    int64_t n=0;
    const auto parsed=std::from_chars(expr.data(),expr.data()+expr.size(),n);
    if(parsed.ec!=std::errc() || parsed.ptr!=expr.data()+expr.size())return {};
    // Bound before multiplying; actual civil-time range below is narrower.
    const int64_t limit=ms?5000000000000LL:5000000000LL;
    if(n < -limit || n > limit)return {};
    utc=sys_time<Nanos>(duration_cast<Nanos>(milliseconds(ms?n:n*1000)));
  } else if(expr.starts_with("ts:")) {
    expr.remove_prefix(3);
    // YYYY-MM-DD[T or space]HH:MM:SS[.1-9 digits](Z|+hh:mm|-hh:mm)
    if(expr.size()<20 || expr.size()>35 || expr[4]!='-' || expr[7]!='-' ||
       (expr[10]!='T' && expr[10]!=' ') || expr[13]!=':' || expr[16]!=':')return {};
    const auto y=UnsignedDecimal(expr.substr(0,4),2100);
    const auto m=UnsignedDecimal(expr.substr(5,2),12);
    const auto d=UnsignedDecimal(expr.substr(8,2),31);
    const auto h=UnsignedDecimal(expr.substr(11,2),23);
    const auto min=UnsignedDecimal(expr.substr(14,2),59);
    const auto sec=UnsignedDecimal(expr.substr(17,2),59);
    if(!y||!m||!d||!h||!min||!sec||*y<1900)return {};
    const year_month_day date=year(static_cast<int>(*y)) / *m / *d;
    if(!date.ok())return {};
    auto tail=expr.substr(19);
    int64_t frac=0;
    if(tail.starts_with('.')) {
      tail.remove_prefix(1);
      const size_t end=tail.find_first_not_of("0123456789");
      if(end==tail.npos||end==0||end>9)return {};
      const auto v=UnsignedDecimal(tail.substr(0,end),999999999u);
      if(!v)return {};
      frac=static_cast<int64_t>(*v);
      for(size_t i=end;i<9;++i)frac*=10;
      tail.remove_prefix(end);
    }
    int offset=0;
    if(tail!="Z") {
      if(tail.size()!=6 || (tail[0]!='+' && tail[0]!='-') || tail[3]!=':')return {};
      const auto th=UnsignedDecimal(tail.substr(1,2),14);
      const auto tm=UnsignedDecimal(tail.substr(4,2),59);
      if(!th||!tm||(*th==14&&*tm)||tail=="-00:00")return {};
      offset=static_cast<int>(*th*60+*tm)*(tail[0]=='-'?-1:1);
    }
    utc=sys_days(date)+hours(*h)+minutes(*min)+seconds(*sec)+Nanos(frac)-minutes(offset);
  } else return {};
  const auto jst=utc+hours(9);
  const auto lower=sys_days(year{1900}/1/1);
  const auto upper=sys_days(year{2101}/1/1);
  if(utc<lower||utc>=upper||jst<lower||jst>=upper)return {};
  return utc.time_since_epoch().count();
}

struct TimestampFields {
  std::string utc;
  std::string jst;
  int64_t epoch=0;  // Display-only Unix milliseconds, floored.
};
inline TimestampFields FormatTimestamp(int64_t epoch) {
  using namespace std::chrono;
  using Nanos=nanoseconds;
  const sys_time<Nanos> utc{Nanos(epoch)};
  const auto jst=utc+hours(9);
  auto pad=[](int n,int count) {
    std::string str=std::to_string(n);
    if(str.size()<static_cast<size_t>(count))str.insert(0,count-str.size(),'0');
    return str;
  };
  auto format=[&](sys_time<Nanos> t) {
    const auto day=floor<days>(t);
    const year_month_day date(day);
    const hh_mm_ss<Nanos> tod(t-day);
    auto value=pad(int(date.year()),4)+"-"+pad(unsigned(date.month()),2)+"-"+
      pad(unsigned(date.day()),2)+" "+pad(tod.hours().count(),2)+":"+
      pad(tod.minutes().count(),2)+":"+pad(tod.seconds().count(),2);
    const auto ns=tod.subseconds().count();
    // Preserve the full numerical precision; millisecond-aligned values
    // retain the established 3-digit display and zero remains omitted.
    if(ns%1000000!=0)value+="."+pad(static_cast<int>(ns),9);
    else if(ns!=0)value+="."+pad(static_cast<int>(ns/1000000),3);
    return value;
  };
  return {format(utc)+"Z",format(jst)+"+09:00",floor<milliseconds>(utc).time_since_epoch().count()};
}

inline std::string TimestampTime(std::string_view expr) {
  const auto epoch=TimestampNanos(expr);
  if(!epoch)return {};
  const auto fields=FormatTimestamp(*epoch);
  return "UTC "+fields.utc+" / JST "+fields.jst+" / UNIX(ms) "+std::to_string(fields.epoch);
}

// Batch log timestamps with optional tab-separated descriptions. Invalid rows
// stay visible by original line number. Never assume a timezone, infer the
// unit of a bare number, or bridge an invalid row in input-order mode.
struct TimestampBatchRow {
  size_t line=0;
  std::string label;
  std::optional<int64_t> epoch;  // Exact nanoseconds since Unix epoch.
  std::optional<int64_t> gap;    // Exact signed nanoseconds.
  bool label_escaped=false;
};
struct TimestampBatchResult {
  bool too_large=false;
  size_t valid=0,invalid=0,escaped=0;
  std::optional<int64_t> span;  // Exact nanoseconds between extrema.
  std::vector<TimestampBatchRow> rows;
};
inline TimestampBatchResult TimestampBatch(std::string_view text,bool sorted) {
  constexpr size_t kMaxBytes=256*1024,kMaxRows=1000;
  TimestampBatchResult result;
  if(text.size()>kMaxBytes){result.too_large=true;return result;}
  size_t line=0;
  auto trim=[](std::string_view v){
    while(!v.empty()&&(v.front()==' '||v.front()=='\r'))v.remove_prefix(1);
    while(!v.empty()&&(v.back()==' '||v.back()=='\r'))v.remove_suffix(1);
    return v;
  };
  while(!text.empty()) {
    const auto end=text.find('\n');
    auto row=text.substr(0,end);
    ++line;
    if(line>kMaxRows){result={};result.too_large=true;return result;}
    if(end==text.npos)text={};else text.remove_prefix(end+1);
    if(trim(row).empty())continue;
    const auto tab=row.find('\t');
    auto value=trim(row.substr(0,tab));
    auto label=tab!=row.npos?trim(row.substr(tab+1)):std::string_view();
    TimestampBatchRow item;
    item.line=line;
    bool label_ok=label.size()<=256;
    for(unsigned char c:label) if(c<32||c==127)label_ok=false;
    if(label_ok) {
      item.label=std::string(label);
      // TSV copied into a spreadsheet must not treat a log label as a
      // formula. Prefix a literal apostrophe and report the escape count.
      if(!item.label.empty()&&std::string_view("=+-@").find(item.label.front())!=std::string_view::npos) {
        item.label.insert(item.label.begin(),'\'');
        item.label_escaped=true;
        ++result.escaped;
      }
    }
    if(label_ok&&!value.empty()&&value.size()<=95) {
      std::string expr=Normalize(value);
      if(!expr.starts_with("ts:")&&!expr.starts_with("unix:")&&!expr.starts_with("unixms:"))
        expr="ts:"+expr;
      item.epoch=TimestampNanos(expr);
    }
    if(item.epoch)++result.valid;else ++result.invalid;
    result.rows.push_back(std::move(item));
  }
  if(sorted) {
    std::stable_sort(result.rows.begin(),result.rows.end(),[](const auto& a,const auto& b){
      if(!a.epoch)return false;
      if(!b.epoch)return true;
      return *a.epoch<*b.epoch;
    });
  }
  std::optional<int64_t> last,earliest,latest;
  for(auto& row:result.rows) {
    if(!row.epoch){last.reset();continue;}
    if(last)row.gap=*row.epoch-*last;
    last=row.epoch;
    if(!earliest||*row.epoch<*earliest)earliest=row.epoch;
    if(!latest||*row.epoch>*latest)latest=row.epoch;
  }
  if(earliest&&latest)result.span=*latest-*earliest;
  return result;
}
// Exact signed millisecond rendering, with up to six fractional digits.
// Do not round through floating point or use truncated UNIX milliseconds
// for ordering, differences, or elapsed span.
inline std::string TimestampDeltaMillis(int64_t nanos) {
  const bool negative=nanos<0;
  const uint64_t magnitude=negative?uint64_t{0}-static_cast<uint64_t>(nanos)
                                    :static_cast<uint64_t>(nanos);
  std::string text=(negative?"-":"")+std::to_string(magnitude/1000000u);
  const auto remainder=magnitude%1000000u;
  if(remainder!=0) {
    auto fraction=std::to_string(remainder);
    fraction.insert(0,6-fraction.size(),'0');
    while(fraction.back()=='0')fraction.pop_back();
    text+="."+fraction;
  }
  return text;
}

inline std::string TimestampBatchTSV(const TimestampBatchResult& result) {
  if(result.too_large||result.rows.empty())return {};
  std::string output="入力行\t状態\tUTC\tJST（+09:00）\tUNIX(ms・切り下げ)\t直前有効行との差(ms)\tラベル";
  for(const auto& row:result.rows) {
    output+="\n"+std::to_string(row.line)+"\t";
    if(row.epoch) {
      const auto t=FormatTimestamp(*row.epoch);
      output+="有効\t"+t.utc+"\t"+t.jst+"\t"+std::to_string(t.epoch)+"\t";
      if(row.gap)output+=TimestampDeltaMillis(*row.gap);
      output+="\t"+row.label;
    }else output+="不正\t\t\t\t\t"+row.label;
  }
  return output;
}

inline std::string Compute(std::string_view expr) {
  if(expr.starts_with("eta:")||expr.starts_with("cycle:"))return WorkEstimate(expr);
  if(expr.starts_with("rate:")||expr.starts_with("files:")||
      expr.starts_with("sizechange:")||expr.starts_with("compression:"))
    return BackupMetrics(expr);
  if (expr.starts_with("ts:") || expr.starts_with("unix:") || expr.starts_with("unixms:"))
    return TimestampTime(expr);
  if (const auto tech = TechNumber(expr); !tech.empty()) return tech;
  if (const auto subnet = Subnet(expr); !subnet.empty()) return subnet;
  if (const auto elapsed = ElapsedTime(expr); !elapsed.empty()) return elapsed;
  if (const auto transfer = TransferTime(expr); !transfer.empty()) return transfer;

  if (expr.ends_with('%')) {
    expr.remove_suffix(1);
    const size_t op = expr.find_first_of("*+-", 1);
    const auto lhs = Number(expr.substr(0, op));
    if (!lhs) return {};
    if (op == expr.npos) return Format(*lhs / 100);
    const auto pct = Number(expr.substr(op + 1));
    if (!pct || *pct < 0) return {};
    const double ratio = *pct / 100;
    return Format(*lhs * (expr[op] == '+' ? 1 + ratio :
                          expr[op] == '-' ? 1 - ratio : ratio));
  }
  struct Unit {
    std::string_view source;
    std::string_view target;
    double factor;
    double offset = 0;
  };
  constexpr Unit units[] = {
      {"km", "m", 1000}, {"cm", "m", 0.01}, {"mm", "cm", 0.1},
      {"kg", "g", 1000}, {"mg", "g", 0.001}, {"ml", "L", 0.001},
      {"in", "cm", 2.54}, {"ft", "m", 0.3048}, {"mi", "km", 1.609344},
      {"lb", "kg", 0.45359237}, {"g", "kg", 0.001}, {"m", "cm", 100},
      {"TiB", "GiB", 1024}, {"GiB", "MiB", 1024}, {"MiB", "KiB", 1024},
      {"KiB", "B", 1024}, {"TB", "GB", 1000}, {"GB", "MB", 1000},
      {"MB", "kB", 1000}, {"kB", "B", 1000},
      {"℃", "℉", 1.8, 32}, {"℉", "℃", 5.0 / 9, -160.0 / 9},
  };
  for (const auto& unit : units) {
    if (!expr.ends_with(unit.source)) continue;
    const auto n = Number(expr.substr(0, expr.size() - unit.source.size()));
    if (n) return Format(*n * unit.factor + unit.offset) + std::string(unit.target);
  }
  // Do not return a redundant candidate for a plain number.
  if (expr.find_first_of("+-*/()") != expr.npos) {
    if (auto value = Arithmetic(expr).Parse()) return Format(*value);
  }
  return {};
}

// Explicit YYYY/MM/DD~YYYY/MM/DD calculates the elapsed calendar days,
// not both inclusive endpoints. Reject invalid or reversed date intervals.
inline std::string DateInterval(std::string_view expr) {
  using namespace std::chrono;
  const bool weekdays_only = expr.starts_with("weekdays:");
  if (weekdays_only) expr.remove_prefix(9);
  auto parse = [](std::string_view text) -> std::optional<sys_days> {
    if (text.size() != 10 || text[4] != '/' || text[7] != '/') return std::nullopt;
    const auto y = UnsignedDecimal(text.substr(0,4),9999);
    const auto m = UnsignedDecimal(text.substr(5,2),12);
    const auto d = UnsignedDecimal(text.substr(8,2),31);
    if (!y || !m || !d || !*y) return std::nullopt;
    const year_month_day date = year(static_cast<int>(*y)) / *m / *d;
    if (!date.ok()) return std::nullopt;
    return sys_days(date);
  };
  if (expr.size() != 21 || expr[10] != '~') return {};
  const auto start = parse(expr.substr(0,10));
  const auto end = parse(expr.substr(11));
  if (!start || !end || *end < *start) return {};
  const auto elapsed = (*end - *start).count();
  if (!weekdays_only) return std::to_string(elapsed) + "日";
  // Count Monday-Friday in (start,end], excluding the start date just
  // like the elapsed-days command. Holidays are intentionally unknown.
  auto count = elapsed / 7 * 5;
  for (int i = 1; i <= elapsed % 7; ++i)
    if (weekday(*start + days(i)).iso_encoding() <= 5) ++count;
  return std::to_string(count) + "平日（祝日考慮なし）";
}

// Explicit work calendar, no statutory or company holidays guessed.
// Count working days strictly after/before the starting date; offsets can
// be zero (the unchanged date). Only supplied exceptions alter Mon–Fri.
inline std::optional<std::chrono::sys_days> BusinessDate(std::string_view raw) {
  using namespace std::chrono;
  const std::string text=Normalize(raw);
  if(text.size()!=10||!((text[4]=='/'&&text[7]=='/')||(text[4]=='-'&&text[7]=='-')))return {};
  const auto y=UnsignedDecimal(std::string_view(text).substr(0,4),9999),
             m=UnsignedDecimal(std::string_view(text).substr(5,2),12),
             d=UnsignedDecimal(std::string_view(text).substr(8,2),31);
  if(!y||!m||!d||!*y)return {};
  const year_month_day date=year(static_cast<int>(*y)) / *m / *d;
  if(!date.ok())return {};
  return sys_days(date);
}
inline std::string BusinessIso(std::chrono::sys_days date) {
  using namespace std::chrono;
  const year_month_day d(date);
  auto pad=[](int n,size_t width){std::string s=std::to_string(n);if(s.size()<width)s.insert(0,width-s.size(),'0');return s;};
  return pad(int(d.year()),4)+"/"+pad(unsigned(d.month()),2)+"/"+pad(unsigned(d.day()),2);
}
inline std::string BusinessDateLabel(std::chrono::sys_days date) {
  using namespace std::chrono;
  const year_month_day d(date);
  constexpr std::string_view names[]={"日","月","火","水","木","金","土"};
  return std::to_string(int(d.year()))+"年"+std::to_string(unsigned(d.month()))+"月"+
      std::to_string(unsigned(d.day()))+"日（"+std::string(names[weekday(date).c_encoding()])+"）";
}
struct BusinessDayResult {
  std::string iso,label,error;
  size_t elapsed=0,weekend=0,holiday=0,overrides=0,holiday_count=0,override_count=0;
  bool working=false;
};
struct BusinessCalendar {
  std::set<std::chrono::sys_days> holidays,workdays;
  std::string error;
};
inline BusinessCalendar ParseBusinessCalendar(std::string_view holidays,std::string_view workdays){
  using namespace std::chrono;
  BusinessCalendar cal;
  auto fail=[](std::string error){BusinessCalendar r;r.error=std::move(error);return r;};
  if(holidays.size()>8192||workdays.size()>8192)return fail("limit");
  auto parse_list=[](std::string_view list,std::set<sys_days>* out){
    size_t lines=0;
    while(!list.empty()){
      const auto end=list.find('\n');auto row=list.substr(0,end);
      if(end==list.npos)list={};else list.remove_prefix(end+1);
      if(++lines>512)return false;
      if(row.ends_with('\r'))row.remove_suffix(1);
      while(!row.empty()&&row.front()==' ')row.remove_prefix(1);
      while(!row.empty()&&row.back()==' ')row.remove_suffix(1);
      if(row.empty())continue;
      auto date=BusinessDate(row);if(!date)return false;
      out->insert(*date);
    }
    return true;
  };
  if(!parse_list(holidays,&cal.holidays))return fail("holidays");
  if(!parse_list(workdays,&cal.workdays))return fail("workdays");
  for(const auto& date:cal.holidays)if(cal.workdays.contains(date))return fail("conflict");
  return cal;
}
inline BusinessDayResult BusinessDayOffsetWithCalendar(std::chrono::sys_days start,int offset,
    const BusinessCalendar& cal){
  using namespace std::chrono;
  auto fail=[](std::string e){BusinessDayResult r;r.error=std::move(e);return r;};
  if(!cal.error.empty())return fail(cal.error);
  if(offset<-3660||offset>3660)return fail("limit");
  const auto& holiday_set=cal.holidays;const auto& workday_set=cal.workdays;
  BusinessDayResult r;
  r.holiday_count=holiday_set.size();r.override_count=workday_set.size();
  auto date=start;
  const auto lower=sys_days(year(1)/1/1),upper=sys_days(year(9999)/12/31);
  const int direction=offset<0?-1:1;
  int remaining=offset<0?-offset:offset;
  while(remaining>0){
    date+=days(direction);
    if(date<lower||date>upper||++r.elapsed>10000)return fail("range");
    if(workday_set.contains(date)){++r.overrides;--remaining;}
    else if(holiday_set.contains(date))++r.holiday;
    else if(weekday(date).iso_encoding()>5)++r.weekend;
    else --remaining;
  }
  r.iso=BusinessIso(date);r.label=BusinessDateLabel(date);
  r.working=workday_set.contains(date)||(!holiday_set.contains(date)&&weekday(date).iso_encoding()<=5);
  return r;
}
inline BusinessDayResult BusinessDayOffset(std::string_view start_text,int offset,
    std::string_view holidays={},std::string_view workdays={}) {
  auto fail=[](std::string e){BusinessDayResult r;r.error=std::move(e);return r;};
  if(offset<-3660||offset>3660||holidays.size()>8192||workdays.size()>8192)return fail("limit");
  const auto start=BusinessDate(start_text);if(!start)return fail("date");
  return BusinessDayOffsetWithCalendar(*start,offset,ParseBusinessCalendar(holidays,workdays));
}
inline std::string BusinessQuickDate(std::string_view expr,std::chrono::year_month_day today) {
  if(!expr.starts_with("biz:")||!expr.ends_with('='))return {};
  expr.remove_prefix(4);expr.remove_suffix(1);
  std::string start;
  if(expr.starts_with("today")){if(!today.ok())return {};start=BusinessIso(std::chrono::sys_days(today));expr.remove_prefix(5);}
  else if(expr.size()>=10){start=std::string(expr.substr(0,10));expr.remove_prefix(10);}
  else return {};
  if(expr.size()<2||(expr.front()!='+'&&expr.front()!='-'))return {};
  const auto n=UnsignedDecimal(expr.substr(1),3660);
  if(!n)return {};
  const auto result=BusinessDayOffset(start,expr.front()=='-'?-static_cast<int>(*n):static_cast<int>(*n));
  if(!result.error.empty())return {};
  return result.label+(result.working?"（土日除外・祝日未考慮）":"（起算日・休業日、祝日未考慮）");
}

// Explicit calendar planning, with month shifts that clamp only when the
// target month does not contain the original day. No holiday, locale, or
// company calendar is inferred. A nonexistent fifth weekday is rejected.
inline std::optional<std::chrono::year_month> ShiftCalendarMonth(
    std::chrono::year_month base,int delta){
  using namespace std::chrono;
  if(!base.ok())return {};
  const int index=(int(base.year())-1)*12+int(unsigned(base.month()))-1;
  const int result=index+delta;
  if(result<0||result>=9999*12)return {};
  return year(result/12+1)/month(static_cast<unsigned>(result%12+1));
}

inline std::string MonthSchedule(std::string_view raw,std::chrono::year_month_day today){
  using namespace std::chrono;
  const std::string normalized=Normalize(raw);
  std::string_view command(normalized);
  if(!today.ok()||command.empty()||command.size()>95||!command.ends_with('='))return {};
  command.remove_suffix(1);
  const auto now=sys_days(today);
  auto month_label=[](year_month ym,unsigned selected){
    const year_month_day date=ym/day(selected);
    return date.ok()?BusinessDateLabel(sys_days(date)):std::string();
  };

  // Date arithmetic with explicitly named month/year/week units. This path
  // never interprets ordinary day/weekday offsets or arbitrary arithmetic.
  std::optional<sys_days> base;
  std::string_view suffix=command;
  if(suffix.starts_with("今日")){base=now;suffix.remove_prefix(std::string_view("今日").size());}
  else if(suffix.starts_with("きょう")){base=now;suffix.remove_prefix(std::string_view("きょう").size());}
  else if(suffix.size()>=10){
    base=BusinessDate(suffix.substr(0,10));
    if(base)suffix.remove_prefix(10);
  }
  if(base&&suffix.size()>1&&(suffix.front()=='+'||suffix.front()=='-')){
    const int sign=suffix.front()=='-'?-1:1;
    suffix.remove_prefix(1);
    struct Unit{std::string_view suffix;int months,week,max;};
    constexpr Unit units[]={
      {"しゅうかん",0,1,520},{"週間",0,1,520},{"週",0,1,520},
      {"かげつ",1,0,1200},{"ヶ月",1,0,1200},{"か月",1,0,1200},
      {"カ月",1,0,1200},{"ヵ月",1,0,1200},{"箇月",1,0,1200},
      {"ねん",12,0,100},{"年",12,0,100},
    };
    for(const auto& u:units){
      if(!suffix.ends_with(u.suffix))continue;
      const auto count=UnsignedDecimal(suffix.substr(0,suffix.size()-u.suffix.size()),u.max);
      if(!count)return {};
      if(u.week){
        const auto date=*base+days(sign*static_cast<int>(*count)*7);
        if(date<sys_days(year(1)/1/1)||date>sys_days(year(9999)/12/31))return {};
        return BusinessDateLabel(date);
      }
      const year_month_day old(*base);
      const auto shifted=ShiftCalendarMonth(old.year()/old.month(),sign*static_cast<int>(*count)*u.months);
      if(!shifted)return {};
      const auto maxday=unsigned((*shifted/last).day());
      const auto selected=std::min(unsigned(old.day()),maxday);
      return month_label(*shifted,selected)+(selected!=unsigned(old.day())?"（月末調整）":"");
    }
  }

  // Month first/last day and nth/last weekday of an explicit month.
  struct MonthPrefix{std::string_view word;int delta;};
  constexpr MonthPrefix prefixes[]={
    {"今月",0},{"こんげつ",0},{"来月",1},{"らいげつ",1},
    {"再来月",2},{"さらいげつ",2},{"先月",-1},{"せんげつ",-1},
    {"先々月",-2},{"せんせんげつ",-2},
  };
  std::optional<year_month> ym;
  suffix=command;
  for(const auto& prefix:prefixes){
    if(!suffix.starts_with(prefix.word))continue;
    ym=ShiftCalendarMonth(today.year()/today.month(),prefix.delta);
    if(!ym)return {};
    suffix.remove_prefix(prefix.word.size());break;
  }
  if(!ym&&suffix.size()>7&&(suffix[4]=='/'||suffix[4]=='-')){
    auto y=UnsignedDecimal(suffix.substr(0,4),9999);
    auto m=UnsignedDecimal(suffix.substr(5,2),12);
    if(!y||!m||!*y||!*m)return {};
    ym=year(static_cast<int>(*y))/month(static_cast<unsigned>(*m));
    if(!ym->ok())return {};
    suffix.remove_prefix(7);
  }
  if(!ym||suffix.empty())return {};
  const auto maxday=unsigned((*ym/last).day());
  if(suffix=="初"||suffix=="初日"||suffix=="1日"||suffix=="しょにち"||suffix=="ついたち")
    return month_label(*ym,1);
  if(suffix=="末"||suffix=="末日"||suffix=="まつ"||suffix=="まつじつ")
    return month_label(*ym,maxday);

  bool final_weekday=false;
  unsigned nth=0;
  for(std::string_view prefix:{"最終","さいしゅう","最後の","さいごの"}){
    if(suffix.starts_with(prefix)){suffix.remove_prefix(prefix.size());final_weekday=true;break;}
  }
  if(!final_weekday){
    std::string_view ordinal;
    if(suffix.starts_with("第"))ordinal="第";
    else if(suffix.starts_with("だい"))ordinal="だい";
    if(ordinal.empty())return {};
    suffix.remove_prefix(ordinal.size());
    if(suffix.empty()||suffix.front()<'1'||suffix.front()>'5')return {};
    nth=static_cast<unsigned>(suffix.front()-'0');suffix.remove_prefix(1);
  }
  constexpr std::array<std::string_view,7> words={"月曜日","火曜日","水曜日","木曜日","金曜日","土曜日","日曜日"};
  constexpr std::array<std::string_view,7> kana={"げつようび","かようび","すいようび","もくようび","きんようび","どようび","にちようび"};
  unsigned target=0;
  for(size_t i=0;i<words.size();++i)if(suffix==words[i]||suffix==kana[i]){target=static_cast<unsigned>(i+1);break;}
  if(!target)return {};
  unsigned selected=0;
  if(final_weekday){
    const unsigned ending=weekday(sys_days(*ym/day(maxday))).iso_encoding();
    selected=maxday-((ending+7-target)%7);
  }else{
    const unsigned first=weekday(sys_days(*ym/day(1))).iso_encoding();
    selected=1+(target+7-first)%7+7*(nth-1);
    if(selected>maxday)return {};
  }
  return month_label(*ym,selected);
}

// Relative dates use calendar days, not 24-hour increments across DST.
inline std::string Calendar(std::string_view expr,
                            std::chrono::year_month_day today) {
  using namespace std::chrono;
  if (!today.ok()) return {};
  if (expr.starts_with("biz:"))return BusinessQuickDate(expr,today);
  if (auto month = MonthSchedule(expr,today); !month.empty())return month;
  if (expr.ends_with('=')) {
    if (auto interval = DateInterval(expr.substr(0, expr.size() - 1)); !interval.empty())
      return interval;
  }
  sys_days date(today);
  // Calendar commands such as 今週金曜日= / らいしゅうげつようび=
  // use Japanese business weeks starting Monday, not "next occurrence".
  bool named = false;
  bool weekday_offset = false;
  if (expr.ends_with('=')) {
    auto command = expr.substr(0, expr.size() - 1);
    struct RelativeDay { std::string_view kana; std::string_view word; int delta; };
    constexpr RelativeDay relative[] = {
      {"きょう","今日",0}, {"あした","明日",1}, {"あす","明日",1},
      {"あさって","明後日",2}, {"きのう","昨日",-1}, {"おととい","一昨日",-2},
    };
    for (const auto& e : relative) {
      if (command == e.kana || command == e.word) {
        date += days(e.delta); named = true; break;
      }
    }
    if (!named) {
      struct WeekPrefix { std::string_view kana; std::string_view word; int week; };
      constexpr WeekPrefix prefixes[] = {
        {"こんしゅう","今週",0}, {"らいしゅう","来週",1},
        {"さらいしゅう","再来週",2}, {"せんしゅう","先週",-1},
      };
      constexpr std::array<std::string_view,7> kanji = {
        "月曜日","火曜日","水曜日","木曜日","金曜日","土曜日","日曜日"};
      constexpr std::array<std::string_view,7> kana = {
        "げつようび","かようび","すいようび","もくようび",
        "きんようび","どようび","にちようび"};
      for (const auto& p : prefixes) {
        auto suffix = command;
        if (suffix.starts_with(p.kana)) suffix.remove_prefix(p.kana.size());
        else if (suffix.starts_with(p.word)) suffix.remove_prefix(p.word.size());
        else continue;
        for (size_t i = 0; i < kana.size(); ++i) {
          if (suffix != kana[i] && suffix != kanji[i]) continue;
          date += days(p.week * 7 + static_cast<int>(i) -
                       (static_cast<int>(weekday(date).iso_encoding()) - 1));
          named = true; break;
        }
        if (named) break;
      }
    }
  }
  if (named) {
    // Already resolved a complete explicit named command.
  } else if (expr == "らいしゅう" || expr == "来週") {
    date += days(7);
  } else {
    if (!expr.ends_with('=')) return {};
    expr.remove_suffix(1);
    if (expr.starts_with("きょう")) expr.remove_prefix(sizeof("きょう") - 1);
    else if (expr.starts_with("今日")) expr.remove_prefix(sizeof("今日") - 1);
    else if (expr.size() >= 10 && expr[4] == '/' && expr[7] == '/') {
      auto read = [](std::string_view n) {
        unsigned out = 0;
        auto r = std::from_chars(n.data(), n.data() + n.size(), out);
        return r.ec == std::errc() && r.ptr == n.data() + n.size() ? out : 0u;
      };
      const unsigned y = read(expr.substr(0, 4));
      const year_month_day specified = year(static_cast<int>(y)) /
          read(expr.substr(5, 2)) / read(expr.substr(8, 2));
      if (y < 1 || !specified.ok()) return {};
      date = sys_days(specified);
      expr.remove_prefix(10);
    } else return {};
    if (!expr.empty()) {
      if (expr.front() != '+' && expr.front() != '-') return {};
      const int sign = expr.front() == '-' ? -1 : 1;
      expr.remove_prefix(1);
      weekday_offset = expr.ends_with("平日");
      if (weekday_offset) expr.remove_suffix(sizeof("平日") - 1);
      else if (expr.ends_with("日")) expr.remove_suffix(sizeof("日") - 1);
      if (expr.empty() || expr.size() > 4) return {};
      unsigned delta = 0;
      const auto r = std::from_chars(expr.data(), expr.data() + expr.size(), delta);
      if (r.ec != std::errc() || r.ptr != expr.data() + expr.size() ||
          delta > 3660) return {};
      if (weekday_offset) {
        while (delta > 0) {
          date += days(sign);
          if (weekday(date).iso_encoding() <= 5) --delta;
        }
      } else {
        date += days(sign * static_cast<int>(delta));
      }
    }
  }
  const year_month_day d(date);
  const int y = static_cast<int>(d.year());
  if (y < 1 || y > 9999) return {};
  constexpr std::array kWeek = {"日", "月", "火", "水", "木", "金", "土"};
  return std::to_string(y) + "年" + std::to_string(static_cast<unsigned>(d.month())) +
      "月" + std::to_string(static_cast<unsigned>(d.day())) + "日（" +
      kWeek[weekday(date).c_encoding()] + "）" +
      (weekday_offset ? "（祝日考慮なし）" : "");
}

// Expand only explicitly reserved Rekey fields in a user-registered phrase.
// Literal braces and legacy manual placeholders (e.g. {{対象}}) stay intact.
struct TemplateClock {
  std::chrono::year_month_day date{};
  int hour = -1;
  int minute = -1;
};
inline TemplateClock LocalTemplateClock() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  if (localtime_s(&local, &now) != 0) return {};
#else
  if (localtime_r(&now, &local) == nullptr) return {};
#endif
  return {std::chrono::year{local.tm_year + 1900} /
              (local.tm_mon + 1) / local.tm_mday,
          local.tm_hour, local.tm_min};
}
inline constexpr std::array<std::string_view, 9> kTemplateFields = {
    "今日", "昨日", "明日", "来週月曜", "月末", "日付", "曜日", "時刻", "日時"};
inline constexpr std::string_view kTemplateMarker = "{{rekey:";
inline std::optional<std::string> ExpandLocalTemplate(
    std::string_view source, TemplateClock clock) {
  using namespace std::chrono;
  if (source.size() > 16384) return std::nullopt;
  if (source.find(kTemplateMarker) == source.npos) return std::string(source);
  if (!clock.date.ok() || static_cast<int>(clock.date.year()) < 1 ||
      static_cast<int>(clock.date.year()) > 9999 || clock.hour < 0 ||
      clock.hour > 23 || clock.minute < 0 || clock.minute > 59) return std::nullopt;
  const auto two = [](int n) { return (n < 10 ? "0" : "") + std::to_string(n); };
  const auto day = sys_days(clock.date);
  const std::string time = two(clock.hour) + ":" + two(clock.minute);
  constexpr std::array<std::string_view, 7> week = {
      "日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"};
  const std::string date = std::to_string(static_cast<int>(clock.date.year())) +
      "/" + two(static_cast<unsigned>(clock.date.month())) +
      "/" + two(static_cast<unsigned>(clock.date.day()));
  std::string out;
  size_t count = 0;
  while (!source.empty()) {
    const size_t start = source.find(kTemplateMarker);
    if (start == source.npos) { out += source; break; }
    out += source.substr(0, start);
    source.remove_prefix(start + kTemplateMarker.size());
    const size_t end = source.find("}}");
    if (end == source.npos || end > 64 || ++count > 64) return std::nullopt;
    const auto name = source.substr(0, end);
    source.remove_prefix(end + 2);
    std::string value;
    if (name == "今日") value = Calendar("今日=", clock.date);
    else if (name == "昨日") value = Calendar("昨日=", clock.date);
    else if (name == "明日") value = Calendar("明日=", clock.date);
    else if (name == "来週月曜") value = Calendar("来週月曜日=", clock.date);
    else if (name == "月末") {
      const year_month_day last_day(
          clock.date.year() / clock.date.month() / last);
      value = Calendar("今日=", last_day);
    } else if (name == "日付") value = date;
    else if (name == "曜日") value = std::string(week[weekday(day).c_encoding()]);
    else if (name == "時刻") value = time;
    else if (name == "日時") value = date + " " + time;
    else return std::nullopt;
    if (value.empty()) return std::nullopt;
    out += value;
    if (out.size() > 16384) return std::nullopt;
  }
  if (out.size() > 16384) return std::nullopt;
  return out;
}

// Explicit prompt fields for the local phrase picker. They are independent
// from clock fields and legacy literal {{text}} placeholders. Never expand
// prompt fields in the IME candidate path or store their entered values.
inline constexpr std::string_view kManualTemplateMarker = "{{rekey-input:";
struct ManualTemplateSlot {
  size_t start;
  size_t end;
  std::string name;
};
inline bool SafeManualFieldText(std::string_view text, bool label) {
  if (text.empty() || text.size() > (label ? 64u : 4096u)) return false;
  bool nonspace = false;
  for (size_t i = 0; i < text.size();) {
    const unsigned char first = text[i++];
    uint32_t cp = first;
    unsigned tail = 0;
    if (first >= 0xc2 && first <= 0xdf) { cp = first & 0x1f; tail = 1; }
    else if (first >= 0xe0 && first <= 0xef) { cp = first & 0xf; tail = 2; }
    else if (first >= 0xf0 && first <= 0xf4) { cp = first & 7; tail = 3; }
    else if (first >= 0x80) return false;
    const unsigned count = tail;
    if (i + tail > text.size()) return false;
    while (tail--) {
      const unsigned char c = text[i++];
      if ((c & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (c & 0x3f);
    }
    if ((count == 1 && cp < 0x80) || (count == 2 && cp < 0x800) ||
        (count == 3 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp < 0x20 ||
        (cp >= 0x7f && cp <= 0x9f) || cp == 0x061c ||
        cp == 0x200e || cp == 0x200f || cp == 0x2028 || cp == 0x2029 ||
        (cp >= 0x202a && cp <= 0x202e) || (cp >= 0x2066 && cp <= 0x2069))
      return false;
    if (label && (cp == '{' || cp == '}' || cp == ':' || cp == 0xff1a))
      return false;
    if (cp != ' ' && cp != 0x3000 && cp != 0xa0) nonspace = true;
  }
  return nonspace && (!label || (text.front() != ' ' && text.back() != ' '));
}
inline std::optional<std::vector<ManualTemplateSlot>> ManualTemplateSlots(
    std::string_view source) {
  if (source.size() > 16384) return std::nullopt;
  std::vector<ManualTemplateSlot> manual_slots;
  std::set<std::string> names;
  size_t pos = 0;
  for (;;) {
    const size_t start = source.find(kManualTemplateMarker, pos);
    if (start == source.npos) break;
    const size_t begin = start + kManualTemplateMarker.size();
    const size_t end = source.find("}}", begin);
    if (end == source.npos || manual_slots.size() >= 64 ||
        !SafeManualFieldText(source.substr(begin, end-begin), true))
      return std::nullopt;
    std::string name(source.substr(begin,end-begin));
    names.insert(name);
    if (names.size() > 12) return std::nullopt;
    pos = end + 2;
    manual_slots.push_back({start,pos,std::move(name)});
  }
  return manual_slots;
}
inline std::optional<std::vector<std::string>> ManualTemplateFields(
    std::string_view source) {
  auto manual_slots = ManualTemplateSlots(source);
  if (!manual_slots) return std::nullopt;
  std::vector<std::string> fields;
  for (const auto& slot : *manual_slots)
    if (std::find(fields.begin(), fields.end(), slot.name) == fields.end())
      fields.push_back(slot.name);
  return fields;
}
inline std::optional<std::string> FillManualTemplate(
    std::string_view source, TemplateClock clock,
    const std::map<std::string,std::string>& values) {
  auto expanded = ExpandLocalTemplate(source,clock);
  if (!expanded) return std::nullopt;
  auto manual_slots = ManualTemplateSlots(*expanded);
  auto fields = ManualTemplateFields(*expanded);
  if (!manual_slots || !fields || fields->size() != values.size())
    return std::nullopt;
  std::string output;
  size_t previous = 0;
  for (const auto& slot : *manual_slots) {
    auto value = values.find(slot.name);
    if (value == values.end() || !SafeManualFieldText(value->second,false))
      return std::nullopt;
    output += std::string_view(*expanded).substr(previous,slot.start-previous);
    output += value->second;
    if (output.size() > 16384) return std::nullopt;
    previous = slot.end;
  }
  output += std::string_view(*expanded).substr(previous);
  if (output.size() > 16384) return std::nullopt;
  return output;
}

// Explicit local table conversion. No implicit clipboard read, network or saved history.
// Keep each field verbatim: leading zeros, trailing spaces and empty columns matter.
enum class TableMode { kCsvToTsv, kTsvToCsv, kUniqueCsv, kUniqueTsv,
                       kTransposeCsv, kTransposeTsv, kMarkdownCsv, kMarkdownTsv, kRecordsCsv, kRecordsTsv };
struct TableResult {
  std::string text;
  size_t rows = 0;
  size_t cols = 0;
  size_t removed = 0;
  size_t multiline_cells=0,escaped_cells=0;
  bool formula_like = false;
  std::string error;
};
using TableRow = std::vector<std::string>;
struct ParsedTable {
  std::vector<TableRow> rows;
  std::string error;
};
inline ParsedTable ParseTable(std::string_view input, char source) {
  ParsedTable result;
  auto fail = [&](std::string why) { return ParsedTable{{}, std::move(why)}; };
  constexpr size_t kMaxBytes = 262144, kMaxRows = 4096, kMaxCols = 256,
                   kMaxCells = 65536;
  if (input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
  if (input.empty() || input.size() > kMaxBytes) return fail("size");
  auto& table = result.rows;
  TableRow row;
  std::string value;
  enum class State { kStart, kPlain, kQuoted, kAfterQuote } state = State::kStart;
  size_t cells = 0;
  bool ended_row = false;
  auto push_field = [&] {
    if (row.size() == kMaxCols || cells == kMaxCells) return false;
    row.push_back(std::move(value)); value.clear(); ++cells;
    state = State::kStart; return true;
  };
  auto push_row = [&] {
    if (table.size() == kMaxRows || !push_field()) return false;
    table.push_back(std::move(row)); row.clear(); return true;
  };
  for (size_t i = 0; i < input.size(); ++i) {
    const char c = input[i];
    const unsigned char u = static_cast<unsigned char>(c);
    if ((u < 32 && c != '\t' && c != '\r' && c != '\n') || u == 127)
      return fail("control");
    ended_row = false;
    if (state == State::kQuoted) {
      if (c == '"') {
        if (i + 1 < input.size() && input[i + 1] == '"') { value += '"'; ++i; }
        else state = State::kAfterQuote;
      } else value += c;
      continue;
    }
    if (c == source) {
      if (!push_field()) return fail("limit");
    } else if (c == '\n' || c == '\r') {
      if (c == '\r' && i + 1 < input.size() && input[i + 1] == '\n') ++i;
      if (!push_row()) return fail("limit");
      ended_row = true;
    } else if (c == '"') {
      if (state != State::kStart) return fail("quote");
      state = State::kQuoted;
    } else {
      if (state == State::kAfterQuote) return fail("quote");
      value += c; state = State::kPlain;
    }
  }
  if (state == State::kQuoted) return fail("quote");
  // A final line delimiter terminates the last row; it does not create a new row.
  if (!ended_row && !push_row()) return fail("limit");
  if (table.empty()) return fail("size");
  return result;
}

// Local batch drafts from explicitly pasted table data. Always match full
// field names to unique headings, never recurse into inserted values,
// infer mail recipients, send messages, or modify registered templates.
struct BatchPhraseRow {
  size_t row=0;
  std::string text,issue;
};
struct BatchPhraseResult {
  std::vector<BatchPhraseRow> rows;
  std::string tsv,error,missing_field;
  size_t generated=0,missing=0,invalid=0,error_row=0;
  bool formula_like=false;
};
inline bool SafeBatchPhraseText(std::string_view text) {
  if(text.empty()||text.size()>4096)return false;
  std::string normalized(text);
  for(size_t i=0;i<text.size();++i){
    if(text[i]=='\r'&&(i+1>=text.size()||text[i+1]!='\n'))return false;
    if(text[i]=='\r'||text[i]=='\n'||text[i]=='\t')normalized[i]=' ';
  }
  return SafeManualFieldText(normalized,false);
}
inline BatchPhraseResult MergeBatchPhrases(std::string_view input,bool csv,
                                            std::string_view source,TemplateClock clock){
  BatchPhraseResult r;
  auto fail=[](std::string error,size_t row=0,std::string field={}){
    BatchPhraseResult out;out.error=std::move(error);out.error_row=row;out.missing_field=std::move(field);return out;
  };
  if(!SafeBatchPhraseText(source))return fail("template");
  const auto expanded=ExpandLocalTemplate(source,clock);
  if(!expanded)return fail("template");
  const auto manual_slots=ManualTemplateSlots(*expanded);
  const auto fields=ManualTemplateFields(*expanded);
  if(!manual_slots||!fields||fields->empty())return fail("fields");
  const auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;
  if(table.size()<2||table.size()>257)return fail("rows");
  const auto& headings=table.front();
  std::map<std::string,size_t> columns;
  for(size_t j=0;j<headings.size();++j)
    if(!SafeBatchPhraseText(headings[j])||!columns.emplace(headings[j],j).second)return fail("headers",1);
  for(const auto& field:*fields)
    if(!columns.count(field))return fail("missing_header",1,field);
  for(size_t i=1;i<table.size();++i)if(table[i].size()!=headings.size())return fail("rectangle",i+1);
  r.tsv="元レコード\t状態\t確認項目\t本文";
  constexpr size_t kOutput=1048576;
  auto append=[&](std::string_view value){
    const auto first=value.find_first_not_of(" \t\r\n");
    r.formula_like|=first!=value.npos&&std::string_view("=+-@").find(value[first])!=value.npos;
    const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
    if(quote)r.tsv+='\"';
    for(char c:value){if(c=='\"')r.tsv+='\"';r.tsv+=c;if(r.tsv.size()>kOutput)return false;}
    if(quote)r.tsv+='\"';
    return r.tsv.size()<=kOutput;
  };
  for(size_t i=1;i<table.size();++i){
    BatchPhraseRow row;row.row=i+1;bool missing=false,invalid=false;
    std::string issue;
    for(const auto& field:*fields){
      const auto& value=table[i][columns.at(field)];
      if(!value.empty()&&SafeBatchPhraseText(value))continue;
      if(!issue.empty())issue+=" / ";
      issue+=field;issue+=value.empty()?"：空欄":"：不正値";
      missing|=value.empty();invalid|=!value.empty();
    }
    if(!missing&&!invalid){
      size_t previous=0;
      for(const auto& slot:*manual_slots){
        row.text+=std::string_view(*expanded).substr(previous,slot.start-previous);
        row.text+=table[i][columns.at(slot.name)];
        previous=slot.end;
        if(row.text.size()>16384)break;
      }
      if(row.text.size()<=16384)row.text+=std::string_view(*expanded).substr(previous);
      if(row.text.size()>16384){row.text.clear();issue="本文の上限";invalid=true;}
    }
    row.issue=std::move(issue);
    if(invalid)++r.invalid;else if(missing)++r.missing;else ++r.generated;
    const std::string state=invalid?"不正・要確認":missing?"空欄・要確認":"作成済";
    r.tsv+='\n';
    const std::array<std::string,4> out={std::to_string(row.row),state,row.issue,row.text};
    for(size_t j=0;j<out.size();++j){if(j)r.tsv+='\t';if(!append(out[j]))return fail("output_limit");}
    r.rows.push_back(std::move(row));
  }
  return r;
}

// Spreadsheet-friendly bulk phrase import/export. Input is explicit pasted
// CSV/TSV, never a clipboard monitor. Preserve complete cells, including
// embedded quoted LF/tab and literal leading zeros.
struct PhraseTableEntry {
  std::string reading,body,category;
  bool favorite=false;
  bool operator==(const PhraseTableEntry&) const = default;
};
struct PhraseTableResult {
  std::vector<PhraseTableEntry> entries;
  std::string error;
  size_t error_row=0;
};
inline PhraseTableResult ParsePhraseTable(std::string_view input,bool csv,bool header) {
  PhraseTableResult r;
  auto fail=[&](std::string e,size_t i=0){r.entries.clear();r.error=std::move(e);r.error_row=i;return r;};
  auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t width=rows.front().size(),first=header?1:0;
  if(width<2||width>4)return fail("columns",1);
  if(header){
    constexpr std::string_view names[]={"よみ","本文","カテゴリー","お気に入り"};
    for(size_t i=0;i<width;++i)if(rows[0][i]!=names[i])return fail("header",1);
  }
  if(rows.size()<=first||rows.size()-first>500)return fail("count");
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];
    if(row.size()!=width)return fail("rectangle",i+1);
    if(row[0].empty()||row[1].empty())return fail("empty",i+1);
    bool favorite=false;
    if(width==4){
      const auto& v=row[3];
      if(v=="1"||v=="true")favorite=true;
      else if(v!=""&&v!="0"&&v!="false")return fail("favorite",i+1);
    }
    r.entries.push_back({row[0],row[1],width>=3?row[2]:"",favorite});
  }
  return r;
}
inline std::optional<std::string> PhrasesToTsv(std::span<const PhraseTableEntry> entries) {
  if(entries.empty()||entries.size()>500)return {};
  std::string out="よみ\t本文\tカテゴリー\tお気に入り";
  for(const auto& e:entries){
    out+='\n';std::string_view cells[]={e.reading,e.body,e.category,e.favorite?"1":"0"};
    for(size_t i=0;i<4;++i){
      if(i)out+='\t';
      const auto c=cells[i];const bool quote=c.find_first_of("\t\r\n\"")!=c.npos;
      if(quote)out+='"';
      for(char ch:c){if(ch=='"')out+='"';out+=ch;}
      if(quote)out+='"';
    }
    if(out.size()>262144)return {};
  }
  return out;
}

// Convert copied spreadsheet data to human-readable sharing text.
// Header is explicit, not guessed, and no links, rich HTML, or sending
// action are constructed from pasted cells.
inline TableResult TableSharingText(std::string_view input,bool csv,bool markdown){
  TableResult r;
  constexpr size_t kLimit=524288;
  auto fail=[](std::string why){TableResult out;out.error=std::move(why);return out;};
  const auto p=ParseTable(input,csv?',':'\t');if(!p.error.empty())return fail(p.error);
  const auto& table=p.rows;
  if(table.size()<2)return fail("header_rows");
  size_t width=table.front().size();
  std::set<std::string> seen;
  for(const auto& row:table)if(row.size()!=width)return fail("rectangle");
  for(const auto& name:table.front()){
    if(name.find_first_not_of(" \t\r\n")==name.npos||(!markdown&&name.find_first_of("\t\r\n")!=name.npos)||!seen.insert(name).second)return fail("headers");
  }
  r.rows=table.size()-1;r.cols=width;
  auto append=[&](std::string_view v){if(v.size()>kLimit-r.text.size())return false;r.text+=v;return true;};
  auto cell=[&](std::string_view v){
    bool escaped=false,multi=false;
    for(size_t i=0;i<v.size();++i){
      const unsigned char c=static_cast<unsigned char>(v[i]);
      if(c=='\r'||c=='\n'){
        if(c=='\r'&&i+1<v.size()&&v[i+1]=='\n')++i;
        multi=true;escaped=true;
        if(!append(markdown?"<br>":"\n    "))return false;
      }else if(markdown&&(std::string_view("&<>|\\`*_~[]!").find(static_cast<char>(c))!=std::string_view::npos||c=='\t'||(c==' '&&(i==0||i+1==v.size())))){
        escaped=true;const auto entity="&#"+std::to_string(c)+";";if(!append(entity))return false;
      }else if(!append(v.substr(i,1)))return false;
    }
    r.multiline_cells+=multi;r.escaped_cells+=escaped;return true;
  };
  if(markdown){
    for(size_t i=0;i<table.size();++i){
      if(i&&!append("\n"))return fail("limit");
      if(!append("|"))return fail("limit");
      for(const auto& v:table[i])if(!append(" ")||!cell(v)||!append(" |"))return fail("limit");
      if(i==0){if(!append("\n|"))return fail("limit");for(size_t j=0;j<width;++j)if(!append(" --- |"))return fail("limit");}
    }
  }else{
    for(size_t i=1;i<table.size();++i){
      if(i>1&&!append("\n\n"))return fail("limit");
      if(!append("【"+std::to_string(i)+"】"))return fail("limit");
      for(size_t j=0;j<width;++j){
        if(!append("\n・")||!append(table.front()[j])||!append("：")||!cell(table[i][j]))return fail("limit");
      }
    }
  }
  return r;
}

inline TableResult TransformTable(std::string_view input, TableMode mode) {
  if(mode==TableMode::kMarkdownCsv||mode==TableMode::kMarkdownTsv||mode==TableMode::kRecordsCsv||mode==TableMode::kRecordsTsv)
    return TableSharingText(input,mode==TableMode::kMarkdownCsv||mode==TableMode::kRecordsCsv,mode==TableMode::kMarkdownCsv||mode==TableMode::kMarkdownTsv);
  TableResult result;
  auto fail = [&](std::string why) { result.error = std::move(why); return result; };
  constexpr size_t kMaxCols = 256, kMaxOutput = 524288;
  const bool csv = mode == TableMode::kCsvToTsv || mode == TableMode::kUniqueCsv ||
                   mode == TableMode::kTransposeCsv;
  const char source = csv ? ',' : '\t';
  const char destination = mode == TableMode::kCsvToTsv ? '\t' :
                           mode == TableMode::kTsvToCsv ? ',' : source;
  using Row = TableRow;
  auto parsed = ParseTable(input, source);
  if (!parsed.error.empty()) return fail(std::move(parsed.error));
  auto& table = parsed.rows;
  if (mode == TableMode::kUniqueCsv || mode == TableMode::kUniqueTsv) {
    std::set<Row> seen;
    std::vector<Row> unique;
    for (auto& r : table) {
      if (seen.insert(r).second) unique.push_back(std::move(r));
      else ++result.removed;
    }
    table = std::move(unique);
  }
  if (mode == TableMode::kTransposeCsv || mode == TableMode::kTransposeTsv) {
    const size_t width = table.front().size();
    if (table.size() > kMaxCols || std::any_of(table.begin(), table.end(),
        [width](const Row& r) { return r.size() != width; })) return fail("rectangle");
    std::vector<Row> transposed(width);
    for (auto& r : table) for (size_t j = 0; j < width; ++j)
      transposed[j].push_back(std::move(r[j]));
    table = std::move(transposed);
  }
  result.rows = table.size();
  for (size_t i = 0; i < table.size(); ++i) {
    if (i) result.text += '\n';
    const auto& r = table[i];
    result.cols = std::max(result.cols, r.size());
    for (size_t j = 0; j < r.size(); ++j) {
      if (j) result.text += destination;
      const auto& field = r[j];
      const auto first = field.find_first_not_of(" \t\r\n");
      if (first != std::string::npos && std::string_view("=+-@").find(field[first]) != std::string_view::npos)
        result.formula_like = true;
      const bool quoted = (r.size() == 1 && field.empty()) ||
                          field.find(destination) != std::string::npos ||
                          field.find_first_of("\"\r\n") != std::string::npos;
      if (quoted) result.text += '"';
      for (auto c : field) { if (c == '"') result.text += '"'; result.text += c; }
      if (quoted) result.text += '"';
      if (result.text.size() > kMaxOutput) { result.text.clear(); return fail("limit"); }
    }
  }
  return result;
}

// Exact many-to-one lookup: retain every A row, append selected B fields only
// for a unique nonblank B key. Never silently choose between duplicate B rows.
// Purely lexical Windows path inventory. No filesystem access, resolving,
// existence checks, or assumptions that a dotted terminal name is a file.
struct WindowsPathParts {
  std::string kind,root,error;
  TableRow parts;
  bool trailing=false;
};
inline std::string PathAsciiFold(std::string_view text,bool ignore_case){
  std::string out(text);
  if(ignore_case)for(auto& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
  return out;
}
inline bool SafePathPart(std::string_view part){
  if(!SafeManualFieldText(part,false)||part=="."||part==".."||
     part.back()==' '||part.back()=='.'||part.find_first_of("<>:\"|?*")!=part.npos)
    return false;
  const auto dot=part.find('.');
  const auto stem=PathAsciiFold(part.substr(0,dot),true);
  if(stem=="con"||stem=="prn"||stem=="aux"||stem=="nul"||
     (stem.size()==4&&(stem.starts_with("com")||stem.starts_with("lpt"))&&
      stem[3]>='1'&&stem[3]<='9'))return false;
  return true;
}
inline WindowsPathParts ParseWindowsPath(std::string_view source){
  WindowsPathParts r;
  auto fail=[&](std::string reason){r.error=std::move(reason);r.kind.clear();r.root.clear();r.parts.clear();return r;};
  if(source.empty())return fail("空欄");
  if(source.size()>4096||!SafeManualFieldText(source,false))return fail("文字・長さ");
  if(source.front()=='"'||source.back()=='"'){
    if(source.size()<3||source.front()!='"'||source.back()!='"')return fail("引用符");
    source.remove_prefix(1);source.remove_suffix(1);
  }
  std::string path(source);std::replace(path.begin(),path.end(),'/','\\');
  std::string_view rest(path);
  std::string prefix;
  bool extended=false,unc=false;
  if(rest.starts_with(R"(\\?\)")){
    if(source.find('/')!=source.npos)return fail("拡張パスの区切り");
    extended=true;prefix=R"(\\?\)";rest.remove_prefix(4);
    if(PathAsciiFold(rest.substr(0,4),true)==R"(unc\)"){
      prefix+=std::string(rest.substr(0,4));rest.remove_prefix(4);unc=true;
    }
  }else if(rest.starts_with(R"(\\.\)"))return fail("デバイスパス非対応");
  else if(rest.starts_with(R"(\\)")){prefix=R"(\\)";rest.remove_prefix(2);unc=true;}
  if(unc){
    const auto sep=rest.find('\\');
    if(sep==rest.npos||sep==0||!SafePathPart(rest.substr(0,sep)))return fail("UNCサーバー・共有名");
    const auto server=rest.substr(0,sep);rest.remove_prefix(sep+1);
    const auto split=rest.find('\\');const auto share=rest.substr(0,split);
    if(!SafePathPart(share))return fail("UNCサーバー・共有名");
    r.kind=extended?"拡張UNC":"UNC";
    r.root=prefix+std::string(server)+"\\"+std::string(share)+"\\";
    if(split==rest.npos){rest={};}
    else rest.remove_prefix(split+1);
  }else{
    if(rest.size()<3||!((rest[0]>='A'&&rest[0]<='Z')||(rest[0]>='a'&&rest[0]<='z'))||
       rest[1]!=':'||rest[2]!='\\')return fail(extended?"拡張ドライブ非対応":"絶対パスではない");
    r.kind=extended?"拡張ドライブ":"ドライブ";
    r.root=prefix+std::string(rest.substr(0,3));rest.remove_prefix(3);
  }
  r.trailing=path.ends_with('\\');
  // A root already consumes its one delimiter. Reject doubled empty segments,
  // dot traversal and Windows normalisation aliases rather than resolving.
  if(!rest.empty()&&rest.front()=='\\')return fail("空のパス要素");
  if(!rest.empty()&&rest.back()=='\\')rest.remove_suffix(1);
  while(!rest.empty()){
    const auto pos=rest.find('\\');const auto part=rest.substr(0,pos);
    if(!SafePathPart(part))return fail("パス要素要確認");
    r.parts.emplace_back(part);
    if(r.parts.size()>256)return fail("要素数");
    if(pos==rest.npos)break;
    rest.remove_prefix(pos+1);
    if(rest.empty())return fail("空のパス要素");
  }
  return r;
}
inline std::string PathJoin(std::string_view root,const TableRow& parts,size_t begin,size_t end){
  std::string out(root);
  for(size_t i=begin;i<end;++i){
    if(!out.empty()&&out.back()!='\\')out+='\\';
    out+=parts[i];
  }
  return out;
}
struct PathInventoryResult {
  std::string text,error;
  size_t valid=0,invalid=0,duplicate=0,below_base=0,outside_base=0;
  bool formula_like=false;
};
inline PathInventoryResult InventoryWindowsPaths(std::string_view input,
    std::string_view base_text,bool ignore_case){
  PathInventoryResult r;
  constexpr size_t kMaxBytes=262144,kMaxRows=4096,kMaxOutput=1048576;
  auto fail=[&](std::string why){r=PathInventoryResult{};r.error=std::move(why);return r;};
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  if(input.empty()||input.size()>kMaxBytes)return fail("size");
  const bool with_base=!base_text.empty();
  const auto base=with_base?ParseWindowsPath(base_text):WindowsPathParts{};
  if(with_base&&!base.error.empty())return fail("base");
  std::map<std::string,size_t> seen;
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)r.text+='\t';
      const auto& val=row[i];const auto q=val.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=val.npos&&std::string_view("=+-@").find(val[q])!=val.npos;
      const bool quote=val.find_first_of("\t\r\n\"")!=val.npos;
      if(quote)r.text+='"';
      for(char c:val){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
    }
    return r.text.size()<=kMaxOutput;
  };
  if(!append({"元行","状態","種類","ルート","親パス","末尾名","拡張子候補","基準との関係","相対パス","重複元行","原文"}))return fail("limit");
  size_t row=0;
  while(!input.empty()){
    const auto end=input.find_first_of("\r\n");const auto line=input.substr(0,end);
    if(++row>kMaxRows)return fail("limit");
    // Stop on unsafe text as a whole, rather than emitting misleading
    // display-control characters in an otherwise copyable table.
    if(line.size()>4096||(!line.empty()&&!SafeManualFieldText(line,false)))return fail("text");
    const auto path=ParseWindowsPath(line);
    TableRow values(11);values[0]=std::to_string(row);values[10]=std::string(line);
    if(!path.error.empty()){++r.invalid;values[1]=path.error;}
    else {
      ++r.valid;values[1]="構文確認";values[2]=path.kind;values[3]=path.root;
      if(!path.parts.empty()){
        values[4]=PathJoin(path.root,path.parts,0,path.parts.size()-1);
        values[5]=path.parts.back();
        const auto dot=values[5].rfind('.');
        if(!path.trailing&&dot!=values[5].npos&&dot>0&&dot+1<values[5].size())
          values[6]=values[5].substr(dot+1);
      }
      std::string identity=PathJoin(path.root,path.parts,0,path.parts.size());
      if(path.trailing&&!path.parts.empty())identity+='\\';
      auto [it,added]=seen.emplace(PathAsciiFold(identity,ignore_case),row);
      if(!added){++r.duplicate;values[9]=std::to_string(it->second);}
      if(with_base){
        auto equals=[&](const std::string& a,const std::string& b){
          return PathAsciiFold(a,ignore_case)==PathAsciiFold(b,ignore_case);
        };
        bool below=equals(path.root,base.root)&&path.parts.size()>=base.parts.size();
        for(size_t i=0;i<base.parts.size()&&below;++i)below=equals(path.parts[i],base.parts[i]);
        if(below){
          ++r.below_base;values[7]=path.parts.size()==base.parts.size()?"基準と同じ":"基準配下";
          values[8]=path.parts.size()==base.parts.size()?".":PathJoin("",path.parts,base.parts.size(),path.parts.size());
          if(path.parts.size()>base.parts.size()&&path.trailing)values[8]+='\\';
        }else{++r.outside_base;values[7]="基準外";}
      }
    }
    if(!append(values))return fail("limit");
    if(end==input.npos)break;
    const size_t consume=end+1+(input[end]=='\r'&&end+1<input.size()&&input[end+1]=='\n');
    input.remove_prefix(consume);
  }
  return r;
}

// Compare selected path lists across explicitly different base roots. The
// only comparison identity is the relative component sequence, including
// an authored trailing separator. Absolute paths are evidence, not keys.
struct RelativePathCompareResult {
  std::string text,error;
  std::array<size_t,2> eligible{},excluded{};
  size_t matched=0,a_only=0,b_only=0,duplicate_keys=0;
  // Match / differ / unknown / invalid only among uniquely matched names.
  std::array<size_t,4> size_status{},hash_status{};
  bool formula_like=false;
};
struct RelativePathSample {
  size_t row=0;
  std::string raw,key,reason,raw_size,raw_hash;
  std::optional<uint64_t> bytes;
  std::string hash;
  bool invalid_size=false,invalid_hash=false;
};
inline std::optional<uint64_t> RelativeSampleSize(std::string_view raw){
  if(raw.empty()||raw.size()>20||raw.find_first_not_of("0123456789")!=raw.npos)return {};
  uint64_t n=0;
  const auto p=std::from_chars(raw.data(),raw.data()+raw.size(),n);
  if(p.ec!=std::errc()||p.ptr!=raw.data()+raw.size())return {};
  return n;
}
// Group a user-supplied path/byte inventory by its lexical relative parent
// prefix and optionally extension. We neither enumerate files nor infer
// sizes, file type, storage usage, hard links, or actual path equivalence.
struct PathCapacityResult {
  std::string summary,detail,error,total_bytes="0";
  size_t unique=0,known=0,missing=0,invalid_size=0,excluded=0,duplicate_rows=0,groups=0;
  bool formula_like=false;
};
inline void AddPathBytes(std::string* total,uint64_t bytes){
  // At most 4096 unsigned 64-bit inputs. Exact decimal addition works on
  // MSVC too, without overflowing or using floating-point for sums.
  std::string rhs=std::to_string(bytes),out;
  size_t a=total->size(),b=rhs.size();int carry=0;
  while(a||b||carry){
    int digit=carry;
    if(a)digit+=(*total)[--a]-'0';
    if(b)digit+=rhs[--b]-'0';
    out+=static_cast<char>('0'+digit%10);carry=digit/10;
  }
  std::reverse(out.begin(),out.end());*total=std::move(out);
}
inline PathCapacityResult InventoryPathCapacity(std::string_view input,
    std::string_view base_text,int depth,bool extensions,bool ignore_case){
  PathCapacityResult r;
  constexpr size_t kMaxInput=262144,kMaxRows=4096,kMaxOutput=1048576;
  auto fail=[&](std::string error){r=PathCapacityResult{};r.error=std::move(error);return r;};
  const auto base=ParseWindowsPath(base_text);
  if(!base.error.empty())return fail("base");
  if(depth<0||depth>8)return fail("depth");
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  if(input.empty()||input.size()>kMaxInput)return fail("size");
  struct Sample{
    size_t line=0;
    std::string raw,raw_bytes,relative,key,folder,extension,reason;
    std::optional<uint64_t> bytes;
  };
  std::vector<Sample> samples;
  std::map<std::string,size_t> counts;
  auto equal=[&](std::string_view a,std::string_view b){
    return PathAsciiFold(a,ignore_case)==PathAsciiFold(b,ignore_case);
  };
  while(!input.empty()){
    const auto end=input.find_first_of("\r\n");const auto row=input.substr(0,end);
    if(row.size()>4096||samples.size()>=kMaxRows)return fail("limit");
    Sample s;s.line=samples.size()+1;s.raw=std::string(row);
    // Verify each physical TSV field even if the row has too many columns.
    auto rest=row;size_t fields=0;std::string_view path_text;
    while(true){
      const auto tab=rest.find('\t');auto part=rest.substr(0,tab);
      if(!part.empty()&&!SafeManualFieldText(part,false)&&
          !(fields>0&&part.find_first_not_of(' ')==part.npos))return fail("text");
      if(fields==0)path_text=part;
      if(fields==1)s.raw_bytes=std::string(part);
      ++fields;
      if(tab==rest.npos)break;
      rest.remove_prefix(tab+1);
    }
    const auto path=ParseWindowsPath(path_text);
    if(fields>2)s.reason="列数要確認";
    else if(!path.error.empty())s.reason="構文要確認: "+path.error;
    else {
      bool below=equal(base.root,path.root)&&path.parts.size()>=base.parts.size();
      for(size_t i=0;i<base.parts.size()&&below;++i)below=equal(base.parts[i],path.parts[i]);
      if(!below)s.reason="基準外";
      else if(path.parts.size()==base.parts.size())s.reason="基準自体";
      else if(path.trailing)s.reason="末尾区切り付き（集計対象外）";
      else {
        s.relative=PathJoin("",path.parts,base.parts.size(),path.parts.size());
        s.key=PathAsciiFold(s.relative,ignore_case);++counts[s.key];
        const size_t folders=path.parts.size()-base.parts.size()-1;
        const size_t n=std::min(folders,static_cast<size_t>(depth));
        s.folder=n?PathAsciiFold(PathJoin("",path.parts,base.parts.size(),base.parts.size()+n),ignore_case):".";
        if(extensions){
          const auto& name=path.parts.back();auto dot=name.rfind('.');
          if(dot!=name.npos&&dot>0&&dot+1<name.size())
            s.extension=PathAsciiFold(std::string_view(name).substr(dot+1),ignore_case);
        }
        if(!s.raw_bytes.empty())s.bytes=RelativeSampleSize(s.raw_bytes);
      }
    }
    samples.push_back(std::move(s));
    if(end==input.npos)break;
    input.remove_prefix(end+1+(input[end]=='\r'&&end+1<input.size()&&input[end+1]=='\n'));
  }
  struct Aggregate {size_t unique=0,known=0,missing=0,invalid=0;std::string bytes="0";};
  std::map<std::pair<std::string,std::string>,Aggregate> groups;
  auto append=[&](std::string* out,const TableRow& row){
    if(!out->empty())*out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)*out+='\t';const auto& value=row[i];
      const auto first=value.find_first_not_of(" \t\r\n");
      r.formula_like|=first!=value.npos&&std::string_view("=+-@").find(value[first])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)*out+='"';for(char c:value){if(c=='"')*out+='"';*out+=c;if(out->size()>kMaxOutput)return false;}
      if(quote)*out+='"';
    }
    return out->size()<=kMaxOutput;
  };
  if(!append(&r.detail,{"元行","状態","相対パス","集計グループ","拡張子候補","入力バイト数","原文"}))return fail("limit");
  for(auto& s:samples){
    if(!s.reason.empty())++r.excluded;
    else if(counts[s.key]>1){s.reason="相対パス重複（全行除外）";++r.duplicate_rows;}
    else{
      ++r.unique;auto& group=groups[{s.folder,s.extension}];++group.unique;
      if(s.bytes){
        s.reason="容量確認";++r.known;++group.known;
        AddPathBytes(&r.total_bytes,*s.bytes);AddPathBytes(&group.bytes,*s.bytes);
      }else if(s.raw_bytes.empty()){
        s.reason="容量未入力";++r.missing;++group.missing;
      }else{s.reason="容量不正";++r.invalid_size;++group.invalid;}
    }
    if(!append(&r.detail,{std::to_string(s.line),s.reason,s.relative,s.folder,s.extension,s.raw_bytes,s.raw}))return fail("limit");
  }
  if(!append(&r.summary,{"基準配下の親グループ","拡張子候補","一意対象","容量確認","容量未入力","容量不正","既知バイト合計"}))return fail("limit");
  for(const auto& [key,g]:groups)
    if(!append(&r.summary,{key.first,key.second,std::to_string(g.unique),std::to_string(g.known),std::to_string(g.missing),std::to_string(g.invalid),g.bytes}))return fail("limit");
  r.groups=groups.size();
  if(!append(&r.summary,{"合計（重複・基準外等を除く）","",std::to_string(r.unique),std::to_string(r.known),std::to_string(r.missing),std::to_string(r.invalid_size),r.total_bytes}))return fail("limit");
  return r;
}
inline std::string RelativeSampleHash(std::string_view raw){
  if(raw.size()!=64||raw.find_first_not_of("0123456789abcdefABCDEF")!=raw.npos)return {};
  return PathAsciiFold(raw,true);
}
inline int RelativeMetadataStatus(bool invalid_a,bool invalid_b,bool has_a,bool has_b,bool equal){
  if(invalid_a||invalid_b)return 3;
  if(!has_a||!has_b)return 2;
  return equal?0:1;
}
inline RelativePathCompareResult CompareRelativePaths(std::string_view a,
    std::string_view base_a,std::string_view b,std::string_view base_b,
    bool ignore_case,bool allow_empty,bool compare_metadata=false){
  RelativePathCompareResult r;
  constexpr size_t kMaxInput=262144,kMaxRows=4096,kMaxOutput=1048576;
  auto fail=[&](std::string error){r=RelativePathCompareResult{};r.error=std::move(error);return r;};
  const std::array<WindowsPathParts,2> bases={ParseWindowsPath(base_a),ParseWindowsPath(base_b)};
  if(!bases[0].error.empty())return fail("baseA");
  if(!bases[1].error.empty())return fail("baseB");
  std::array<std::vector<RelativePathSample>,2> rows;
  std::array<std::map<std::string,std::vector<size_t>>,2> index;
  std::vector<std::string> ordered;
  std::set<std::string> all;
  auto equal=[&](std::string_view x,std::string_view y){
    return PathAsciiFold(x,ignore_case)==PathAsciiFold(y,ignore_case);
  };
  std::array<std::string_view,2> raw={a,b};
  for(int side=0;side<2;++side){
    auto input=raw[side];
    if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
    if(input.size()>kMaxInput||(!allow_empty&&input.empty()))return fail(side==0?"inputA":"inputB");
    size_t number=0;
    while(!input.empty()){
      size_t end=input.find_first_of("\r\n");
      auto line=input.substr(0,end);
      if(++number>kMaxRows||line.size()>4096)return fail(side==0?"limitA":"limitB");
      RelativePathSample sample;sample.row=number;sample.raw=std::string(line);
      std::string_view path_text=line;
      if(compare_metadata){
        // Strict one physical line = path, optional byte count, optional
        // SHA-256, separated only by literal tabs. Preserve the raw row.
        std::array<std::string_view,3> fields{};
        size_t width=0;
        auto rest=line;
        while(true){
          const auto tab=rest.find('\t');
          const auto part=rest.substr(0,tab);
          if(!part.empty()&&!SafeManualFieldText(part,false)&&
             !(width>0&&part.find_first_not_of(' ')==part.npos))return fail(side==0?"textA":"textB");
          if(width<fields.size())fields[width]=part;
          ++width;
          if(tab==rest.npos)break;
          rest.remove_prefix(tab+1);
        }
        path_text=fields[0];
        if(width>fields.size())sample.reason="列数要確認（パス・バイト数・SHA-256）";
        sample.raw_size=std::string(fields[1]);sample.raw_hash=std::string(fields[2]);
        if(!sample.raw_size.empty()){
          sample.bytes=RelativeSampleSize(sample.raw_size);
          sample.invalid_size=!sample.bytes.has_value();
        }
        if(!sample.raw_hash.empty()){
          sample.hash=RelativeSampleHash(sample.raw_hash);
          sample.invalid_hash=sample.hash.empty();
        }
      }else if(!line.empty()&&!SafeManualFieldText(line,false))return fail(side==0?"textA":"textB");
      auto path=ParseWindowsPath(path_text);
      if(!sample.reason.empty()){
        // An invalid row structure cannot be counted as a path match.
      }else if(!path.error.empty())sample.reason="構文要確認: "+path.error;
      else {
        const auto& base=bases[side];
        bool prefix=equal(path.root,base.root)&&path.parts.size()>=base.parts.size();
        for(size_t j=0;j<base.parts.size()&&prefix;++j)prefix=equal(path.parts[j],base.parts[j]);
        if(!prefix)sample.reason="基準外";
        else if(path.parts.size()==base.parts.size())sample.reason="基準自体（除外）";
        else{
          sample.key=PathJoin("",path.parts,base.parts.size(),path.parts.size());
          if(path.trailing)sample.key+='\\';
        }
      }
      if(sample.key.empty())++r.excluded[side];
      else{
        ++r.eligible[side];auto key=PathAsciiFold(sample.key,ignore_case);
        if(all.insert(key).second)ordered.push_back(key);
        index[side][key].push_back(rows[side].size());
      }
      rows[side].push_back(std::move(sample));
      if(end==input.npos)break;
      input.remove_prefix(end+1+(input[end]=='\r'&&end+1<input.size()&&input[end+1]=='\n'));
    }
  }
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)r.text+='\t';const auto& value=row[i];
      const auto p=value.find_first_not_of(" \t\r\n");
      r.formula_like|=p!=value.npos&&std::string_view("=+-@").find(value[p])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)r.text+='"';for(char c:value){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
    }
    return r.text.size()<=kMaxOutput;
  };
  TableRow header={"状態","A相対パス","B相対パス","A元行","B元行","A件数","B件数","A原文","B原文","備考"};
  if(compare_metadata)header.insert(header.end(),{"Aバイト数","Bバイト数","容量比較","A SHA-256","B SHA-256","提示ハッシュ比較"});
  if(!append(header))return fail("limit");
  constexpr std::string_view metadata_labels[]={"一致","不一致","未確認","不正"};
  for(const auto& key:ordered){
    TableRow output(compare_metadata?16:10);std::array<size_t,2> count{};
    std::array<const RelativePathSample*,2> unique{};
    for(int side=0;side<2;++side){
      auto it=index[side].find(key);
      if(it==index[side].end()){output[5+side]="0";continue;}
      count[side]=it->second.size();output[5+side]=std::to_string(count[side]);
      if(count[side]==1)unique[side]=&rows[side][it->second.front()];
      for(size_t k:it->second){
        const auto& sample=rows[side][k];
        if(!output[3+side].empty()){output[3+side]+=',';output[1+side]+='\n';output[7+side]+='\n';}
        output[3+side]+=std::to_string(sample.row);output[1+side]+=sample.key;output[7+side]+=sample.raw;
      }
    }
    if(count[0]>1||count[1]>1){output[0]="重複要確認";output[9]="一致・片側のみには算入しない";++r.duplicate_keys;}
    else if(count[0]&&count[1]){output[0]="名称一致";++r.matched;}
    else if(count[0]){output[0]="A一覧のみ";++r.a_only;}
    else{output[0]="B一覧のみ";++r.b_only;}
    if(compare_metadata){
      for(int side=0;side<2;++side)if(unique[side]){
        output[10+side]=unique[side]->raw_size;
        output[13+side]=unique[side]->raw_hash;
      }
      if(unique[0]&&unique[1]){
        const auto& x=*unique[0];const auto& y=*unique[1];
        const int size=RelativeMetadataStatus(x.invalid_size,y.invalid_size,x.bytes.has_value(),y.bytes.has_value(),x.bytes==y.bytes);
        const int hash=RelativeMetadataStatus(x.invalid_hash,y.invalid_hash,!x.hash.empty(),!y.hash.empty(),x.hash==y.hash);
        output[12]=metadata_labels[size];++r.size_status[size];
        output[15]=metadata_labels[hash];++r.hash_status[hash];
        // The supplied metadata is not independently verified. A matching
        // hash and different provided length is contradictory evidence.
        if(size==1&&hash==0)output[9]="容量と提示ハッシュの結果が矛盾（要確認）";
      }else{
        output[12]="対象外";output[15]="対象外";
      }
    }
    if(!append(output))return fail("limit");
  }
  for(int side=0;side<2;++side)for(const auto& sample:rows[side]){
    if(!sample.key.empty())continue;
    TableRow output(compare_metadata?16:10);output[0]=side==0?"A除外":"B除外";
    output[3+side]=std::to_string(sample.row);output[5+side]="1";
    output[7+side]=sample.raw;output[9]=sample.reason;
    if(compare_metadata){
      output[10+side]=sample.raw_size;output[13+side]=sample.raw_hash;
      output[12]="対象外";output[15]="対象外";
    }
    if(!append(output))return fail("limit");
  }
  return r;
}

// JSON records to a pasteable table, using exact numeric lexemes rather
// than a double-valued JSON DOM. Nested values retain their original JSON.
struct JsonTableResult {
  std::string text,error;
  size_t rows=0,columns=0,missing=0,nulls=0,error_offset=0;
  bool formula_like=false;
};
struct JsonTableCell { std::string value,type; };
class JsonTableParser {
 public:
  explicit JsonTableParser(std::string_view s):s_(s){}
  using Record=std::map<std::string,JsonTableCell>;
  bool Read(std::vector<Record>* rows,std::vector<std::string>* keys){
    Space();
    if(Take('[')){
      Space();
      if(Take(']'))return false;
      while(true){
        if(rows->size()>=4096)return false;
        Record row;if(!Object(1,&row,keys))return false;rows->push_back(std::move(row));
        Space();if(Take(']'))break;if(!Take(','))return false;
      }
    }else{
      Record row;if(!Object(1,&row,keys))return false;rows->push_back(std::move(row));
    }
    Space();return pos_==s_.size()&&!keys->empty();
  }
  size_t offset()const{return pos_;}
 private:
  std::string_view s_;
  size_t pos_=0,tokens_=0;
  void Space(){while(pos_<s_.size()&&std::string_view(" \t\r\n").find(s_[pos_])!=std::string_view::npos)++pos_;}
  bool Take(char c){if(pos_>=s_.size()||s_[pos_]!=c)return false;++pos_;return true;}
  bool Word(std::string_view w){if(!s_.substr(pos_).starts_with(w))return false;pos_+=w.size();return true;}
  static bool Digit(char c){return c>='0'&&c<='9';}
  bool Digits(){size_t first=pos_;while(pos_<s_.size()&&Digit(s_[pos_]))++pos_;return pos_>first;}
  bool Number(){
    Take('-');if(pos_==s_.size())return false;
    if(Take('0')){if(pos_<s_.size()&&Digit(s_[pos_]))return false;}
    else if(!Digits())return false;
    if(Take('.')&&!Digits())return false;
    if(Take('e')||Take('E')){if(!Take('+'))Take('-');if(!Digits())return false;}
    return true;
  }
  bool Hex4(uint32_t* x){
    *x=0;if(pos_+4>s_.size())return false;
    for(int i=0;i<4;++i){
      char c=s_[pos_++];int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
      if(n<0)return false;*x=(*x<<4)|static_cast<uint32_t>(n);
    }return true;
  }
  static bool Put(uint32_t cp,std::string* out){
    // Reject controls that cannot safely be shown/copied. Escaped TAB/CR/LF
    // are allowed, and the TSV serializer quotes their cells.
    if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||
       (cp<0x20&&cp!=9&&cp!=10&&cp!=13)||(cp>=0x7f&&cp<=0x9f)||
       cp==0x061c||cp==0x200e||cp==0x200f||cp==0x2028||cp==0x2029||
       (cp>=0x202a&&cp<=0x202e)||(cp>=0x2066&&cp<=0x2069))return false;
    if(cp<0x80)out->push_back(static_cast<char>(cp));
    else if(cp<0x800){out->push_back(static_cast<char>(0xc0|(cp>>6)));out->push_back(static_cast<char>(0x80|(cp&63)));}
    else if(cp<0x10000){out->push_back(static_cast<char>(0xe0|(cp>>12)));out->push_back(static_cast<char>(0x80|((cp>>6)&63)));out->push_back(static_cast<char>(0x80|(cp&63)));}
    else {out->push_back(static_cast<char>(0xf0|(cp>>18)));out->push_back(static_cast<char>(0x80|((cp>>12)&63)));out->push_back(static_cast<char>(0x80|((cp>>6)&63)));out->push_back(static_cast<char>(0x80|(cp&63)));}
    return true;
  }
  bool String(std::string* result){
    if(!Take('"'))return false;
    while(pos_<s_.size()){
      unsigned char c=s_[pos_++];if(c=='"')return true;
      uint32_t cp=c;
      if(c=='\\'){
        if(pos_==s_.size())return false;
        const char e=s_[pos_++];
        if(e=='"'||e=='\\'||e=='/')cp=static_cast<unsigned char>(e);
        else if(e=='n')cp=10;else if(e=='r')cp=13;else if(e=='t')cp=9;
        else if(e=='u'){
          if(!Hex4(&cp))return false;
          if(cp>=0xd800&&cp<=0xdbff){
            uint32_t low=0;if(!Word("\\u")||!Hex4(&low)||low<0xdc00||low>0xdfff)return false;
            cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
          }
        }else return false;
      }else if(c<0x20)return false;
      else if(c>=0x80){
        int n=0;uint32_t min=0;
        if(c>=0xc2&&c<=0xdf){n=1;min=0x80;cp=c&31;}
        else if(c>=0xe0&&c<=0xef){n=2;min=0x800;cp=c&15;}
        else if(c>=0xf0&&c<=0xf4){n=3;min=0x10000;cp=c&7;}
        else return false;
        if(pos_+n>s_.size())return false;
        while(n--){unsigned char t=s_[pos_++];if((t&0xc0)!=0x80)return false;cp=(cp<<6)|(t&63);}
        if(cp<min)return false;
      }
      if(!Put(cp,result)||result->size()>262144)return false;
    }
    return false;
  }
  bool Object(int depth,Record* row,std::vector<std::string>* keys){
    Space();if(depth>20||!Take('{'))return false;Space();if(Take('}'))return true;
    std::set<std::string> seen;
    while(true){
      Space();std::string key;if(!String(&key)||!seen.insert(key).second||++tokens_>65536)return false;
      Space();if(!Take(':'))return false;JsonTableCell cell;
      if(!Value(depth+1,&cell))return false;
      if(row){
        if(key.size()>256||!SafeManualFieldText(key,false))return false;
        if(std::find(keys->begin(),keys->end(),key)==keys->end()){
          if(keys->size()>=64)return false;keys->push_back(key);
        }
        row->emplace(std::move(key),std::move(cell));
      }
      Space();if(Take('}'))return true;if(!Take(','))return false;
    }
  }
  bool Array(int depth){
    if(depth>20||!Take('['))return false;Space();if(Take(']'))return true;
    while(true){JsonTableCell item;if(!Value(depth+1,&item))return false;
      Space();if(Take(']'))return true;if(!Take(','))return false;}
  }
  bool Value(int depth,JsonTableCell* cell){
    Space();if(depth>20||++tokens_>65536||pos_==s_.size())return false;
    const size_t first=pos_;
    char c=s_[pos_];
    if(c=='"'){cell->type="string";return String(&cell->value);}
    if(c=='{'){cell->type="object";if(!Object(depth,nullptr,nullptr))return false;}
    else if(c=='['){cell->type="array";if(!Array(depth))return false;}
    else if(c=='t'||c=='f'){cell->type="boolean";if(!Word(c=='t'?"true":"false"))return false;}
    else if(c=='n'){cell->type="null";if(!Word("null"))return false;}
    else {cell->type="number";if(!Number())return false;}
    cell->value=std::string(s_.substr(first,pos_-first));return true;
  }
};
inline JsonTableResult JsonRecordsToTsv(std::string_view input,bool show_types){
  JsonTableResult r;
  constexpr size_t kMaxInput=262144,kMaxOutput=1048576;
  auto fail=[&](std::string error,size_t offset=0){r=JsonTableResult{};r.error=std::move(error);r.error_offset=offset;return r;};
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  if(input.empty()||input.size()>kMaxInput)return fail("size");
  JsonTableParser parser(input);
  std::vector<JsonTableParser::Record> rows;std::vector<std::string> keys;
  if(!parser.Read(&rows,&keys))return fail("json",parser.offset());
  r.rows=rows.size();r.columns=keys.size();
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)r.text+='\t';const auto& val=row[i];
      auto p=val.find_first_not_of(" \t\r\n");r.formula_like|=p!=val.npos&&std::string_view("=+-@").find(val[p])!=val.npos;
      const bool quote=val.find_first_of("\t\r\n\"")!=val.npos;
      if(quote)r.text+='"';
      for(char c:val){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
    }
    return r.text.size()<=kMaxOutput;
  };
  TableRow header={"元レコード"};for(const auto& key:keys){
    header.push_back("値:"+key);if(show_types)header.push_back("型:"+key);
  }
  if(!append(header))return fail("limit");
  for(size_t i=0;i<rows.size();++i){
    TableRow record={std::to_string(i+1)};
    for(const auto& key:keys){
      auto it=rows[i].find(key);
      if(it==rows[i].end()){++r.missing;record.emplace_back();if(show_types)record.push_back("missing");}
      else{record.push_back(it->second.value);if(it->second.type=="null")++r.nulls;if(show_types)record.push_back(it->second.type);}
    }
    if(!append(record))return fail("limit");
  }
  return r;
}

struct TableLookupOptions {
  bool csv_a=false,csv_b=false,header=true;
  std::string keys_a="1",keys_b="1",columns_b="2";
};
struct TableLookupResult {
  std::string text,error;
  size_t rows=0,matched=0,not_found=0,ambiguous=0,blank=0,
      master_blank=0,master_duplicate_rows=0,error_row=0;
  bool formula_like=false;
};
inline std::optional<std::vector<size_t>> LookupColumns(
    std::string_view s,size_t width,size_t max_count) {
  if(s.empty()||s.size()>2048)return std::nullopt;
  std::vector<size_t> result;
  while(true){
    const auto comma=s.find(',');auto v=s.substr(0,comma);
    while(v.starts_with(" "))v.remove_prefix(1);
    while(v.ends_with(" "))v.remove_suffix(1);
    if(v.empty())return std::nullopt;
    unsigned n=0;const auto c=std::from_chars(v.data(),v.data()+v.size(),n);
    if(c.ec!=std::errc{}||c.ptr!=v.data()+v.size()||!n||n>width||
       std::find(result.begin(),result.end(),n-1)!=result.end()||
       result.size()>=max_count)return std::nullopt;
    result.push_back(n-1);
    if(comma==std::string_view::npos)break;
    s.remove_prefix(comma+1);
  }
  return result;
}
// Derive new columns without modifying a single original cell. No regex,
// number coercion, or implicit trimming; blank components are not skipped.
enum class ColumnTransformMode { kJoin, kSplit, kReplace, kNormalize, kFillDown };
struct ColumnTransformOptions {
  bool csv=false,header=true;
  ColumnTransformMode mode=ColumnTransformMode::kJoin;
  std::string columns="1,2",separator="-",replacement="",heading="加工";
  size_t parts=2;
  unsigned normalize_mask=3; // 1: outer spaces/tabs; 2: full-width ASCII; 4: ASCII lowercase.
  std::string fill_groups; // exact contiguous boundary columns; empty = explicit whole block
};
struct ColumnTransformResult {
  std::string text,error;
  size_t rows=0,cols=0,padded=0,changed=0,error_row=0,collision_groups=0,collision_cells=0,blanked=0;
  size_t filled=0,fill_held=0,fill_barriers=0;
  bool formula_like=false;
};
// No general Unicode compatibility folding; preserve kana, kanji, emoji,
 // line breaks and the original cells. Only explicit ASCII/space options.
inline std::string NormalizeColumnCell(std::string_view value,unsigned mask){
  std::string out;out.reserve(value.size());
  constexpr std::string_view ideographic="\xe3\x80\x80";
  for(size_t i=0;i<value.size();){
    const auto c=static_cast<unsigned char>(value[i]);
    if((mask&2)&&value.substr(i,3)==ideographic){out+=' ';i+=3;continue;}
    if((mask&2)&&c==0xef&&i+2<value.size()){
      const auto b=static_cast<unsigned char>(value[i+1]),d=static_cast<unsigned char>(value[i+2]);
      if((b==0xbc&&d>=0x81&&d<=0xbf)||(b==0xbd&&d>=0x80&&d<=0x9e)){
        out+=static_cast<char>((b==0xbc?0x21:0x60)+(d-(b==0xbc?0x81:0x80)));
        i+=3;continue;
      }
    }
    out+=value[i++];
  }
  if(mask&1){
    size_t a=0,b=out.size();
    while(a<b){if(out[a]==' '||out[a]=='\t')++a;else if(std::string_view(out).substr(a,3)==ideographic)a+=3;else break;}
    while(b>a){if(out[b-1]==' '||out[b-1]=='\t')--b;else if(b-a>=3&&std::string_view(out).substr(b-3,3)==ideographic)b-=3;else break;}
    out=out.substr(a,b-a);
  }
  if(mask&4)for(char& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
  return out;
}
inline ColumnTransformResult TransformColumns(std::string_view input,
                                               const ColumnTransformOptions& o) {
  constexpr size_t kMaxOutput=524288,kMaxCols=256;
  auto fail=[](std::string why,size_t row=0){
    ColumnTransformResult r;r.error=std::move(why);r.error_row=row;return r;
  };
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;
  const size_t width=table.front().size(),first=o.header?1:0;
  if(table.size()<=first)return fail("empty");
  for(size_t i=0;i<table.size();++i)
    if(table[i].size()!=width)return fail("rectangle",i+1);
  const auto cols=LookupColumns(o.columns,width,16);
  if(!cols)return fail("columns");
  if(static_cast<int>(o.mode)<0||static_cast<int>(o.mode)>4)return fail("option");
  if(o.mode==ColumnTransformMode::kNormalize&&(o.normalize_mask==0||o.normalize_mask>7))return fail("normalize");
  if(o.heading.empty()||o.heading.size()>128||o.separator.size()>128||
     o.replacement.size()>128||o.heading.find('\0')!=std::string::npos||
     o.separator.find('\0')!=std::string::npos||
     o.replacement.find('\0')!=std::string::npos)return fail("option");
  if((o.mode==ColumnTransformMode::kSplit||o.mode==ColumnTransformMode::kReplace)&&o.separator.empty())return fail("separator");
  if(o.mode==ColumnTransformMode::kSplit&&(cols->size()!=1||o.parts<2||o.parts>16))
    return fail("parts");
  std::vector<size_t> groups;
  if(o.mode==ColumnTransformMode::kFillDown&&!o.fill_groups.empty()){
    auto parsed_groups=LookupColumns(o.fill_groups,width,16);
    if(!parsed_groups)return fail("fill_groups");
    groups=*parsed_groups;
    for(size_t c:groups)if(std::find(cols->begin(),cols->end(),c)!=cols->end())return fail("fill_groups");
  }
  const size_t extra=o.mode==ColumnTransformMode::kJoin?1:
    o.mode==ColumnTransformMode::kSplit?o.parts:o.mode==ColumnTransformMode::kNormalize?cols->size()*2:
    o.mode==ColumnTransformMode::kFillDown?cols->size()*3:cols->size();
  if(width+extra>kMaxCols)return fail("width");
  ColumnTransformResult r;r.cols=width+extra;
  // Detect only collisions from distinct original, nonblank values within
  // the same selected column. Never merge records or infer equivalence.
  struct NormalWitness{std::string original;bool collision=false;};
  std::vector<std::map<std::string,NormalWitness>> witnesses(cols->size());
  if(o.mode==ColumnTransformMode::kNormalize){
    for(size_t i=first;i<table.size();++i)for(size_t j=0;j<cols->size();++j){
      const auto& value=table[i][(*cols)[j]];const auto key=NormalizeColumnCell(value,o.normalize_mask);
      if(key.empty())continue;
      auto [it,inserted]=witnesses[j].try_emplace(key,NormalWitness{value,false});
      if(!inserted&&it->second.original!=value&&!it->second.collision){it->second.collision=true;++r.collision_groups;}
    }
  }
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';
      const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)r.text+='"';
      for(char c:value){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>kMaxOutput)return false;
    }
    return true;
  };
  if(o.header){
    TableRow h=table.front();
    if(o.mode==ColumnTransformMode::kFillDown){
      for(size_t col:*cols){const auto name=o.heading+" 列"+std::to_string(col+1);h.push_back(name);h.push_back(name+" 元行");h.push_back(name+" 判定");}
    }else if(o.mode==ColumnTransformMode::kNormalize){
      for(size_t col:*cols){const auto name=o.heading+" 列"+std::to_string(col+1);h.push_back(name);h.push_back(name+" 照合注意");}
    }else for(size_t j=0;j<extra;++j){
      std::string name=o.heading;
      if(extra>1)name+=" "+std::to_string(j+1);
      h.push_back(std::move(name));
    }
    if(!append(h))return fail("limit");
  }
  // Every copied value refers to the original nonempty source row, never
  // an earlier filled row. Reset on group changes, incomplete groups, and
  // all-blank separators. A space-only selected cell is not an empty cell.
  struct FillWitness {std::string value;size_t row=0;};
  std::vector<FillWitness> fill(cols->size());
  TableRow last_group;bool group_active=false;
  auto blank=[](std::string_view value){return NormalizeColumnCell(value,1).empty();};
  for(size_t i=first;i<table.size();++i){
    TableRow row=table[i];
    if(o.mode==ColumnTransformMode::kFillDown){
      const bool separator=std::all_of(row.begin(),row.end(),[&](const auto& s){return blank(s);});
      TableRow key;bool incomplete=false;
      for(size_t c:groups){key.push_back(row[c]);incomplete|=blank(row[c]);}
      const bool barrier=separator||incomplete;
      if(barrier||!group_active||key!=last_group)std::fill(fill.begin(),fill.end(),FillWitness{});
      if(barrier){++r.fill_barriers;group_active=false;last_group.clear();}
      else{group_active=true;last_group=std::move(key);}
      for(size_t j=0;j<cols->size();++j){
        const std::string value=row[(*cols)[j]];
        if(!value.empty()){
          // Explicit whitespace-only cells are neither overwritten nor used
          // as fill witnesses, and intentionally break that column's chain.
          if(blank(value))fill[j]={};
          else if(!barrier)fill[j]={value,i+1};
          row.push_back(value);row.push_back(std::to_string(i+1));row.push_back(blank(value)?"空白文字・保持":"元値");
        }else if(!barrier&&fill[j].row){
          row.push_back(fill[j].value);row.push_back(std::to_string(fill[j].row));row.push_back("上の値・候補");++r.filled;
        }else{
          row.push_back("");row.push_back("");row.push_back(separator?"区切り":incomplete?"区分不明":"補完元なし");++r.fill_held;
        }
      }
    }else if(o.mode==ColumnTransformMode::kJoin){
      std::string joined;
      for(size_t j=0;j<cols->size();++j){
        if(j)joined+=o.separator;
        joined+=row[(*cols)[j]];
        if(joined.size()>kMaxOutput)return fail("limit",i+1);
      }
      row.push_back(std::move(joined));
    }else if(o.mode==ColumnTransformMode::kSplit){
      const auto& value=table[i][cols->front()];
      size_t beginning=0,count=0;
      while(true){
        if(count==o.parts)return fail("split_overflow",i+1);
        const size_t end=value.find(o.separator,beginning);
        row.push_back(value.substr(beginning,end==value.npos?value.npos:end-beginning));
        ++count;
        if(end==value.npos)break;
        beginning=end+o.separator.size();
      }
      if(count<o.parts){r.padded+=o.parts-count;row.resize(width+o.parts);}
    }else if(o.mode==ColumnTransformMode::kNormalize){
      for(size_t j=0;j<cols->size();++j){
        const auto& value=table[i][(*cols)[j]];auto result=NormalizeColumnCell(value,o.normalize_mask);
        if(result!=value)++r.changed;
        std::string status;
        if(result.empty()&&!value.empty()){status="空欄化";++r.blanked;}
        else if(!result.empty()&&witnesses[j].at(result).collision){status="表記統合・要確認";++r.collision_cells;}
        row.push_back(std::move(result));row.push_back(std::move(status));
      }
    }else{
      for(size_t c:*cols){
        const auto& value=table[i][c];std::string result;
        size_t beginning=0;
        while(true){
          const size_t end=value.find(o.separator,beginning);
          if(end==value.npos){result.append(value,beginning,value.npos);break;}
          result.append(value,beginning,end-beginning);result+=o.replacement;
          if(result.size()>kMaxOutput)return fail("limit",i+1);
          beginning=end+o.separator.size();
        }
        if(result!=value)++r.changed;
        row.push_back(std::move(result));
      }
    }
    if(!append(row))return fail("limit",i+1);
    ++r.rows;
  }
  return r;
}

// Explicitly selected columns only. Do not return an original-to-label
// mapping, coerce IDs, or imply that remaining columns are anonymous.
// Repeated values are linked only within each selected column and this run.
enum class ColumnMaskMode { kMask, kPseudonym, kRemove };
struct ColumnMaskOptions {
  bool csv=false,header=true;
  ColumnMaskMode mode=ColumnMaskMode::kMask;
  std::string columns;
};
struct ColumnMaskResult {
  std::string text,error;
  size_t rows=0,columns=0,selected=0,changed=0,blank=0,unique=0,error_row=0;
  bool formula_like=false;
};
inline ColumnMaskResult MaskTableColumns(std::string_view input,const ColumnMaskOptions& o) {
  auto fail=[](std::string error,size_t row=0){ColumnMaskResult r;r.error=std::move(error);r.error_row=row;return r;};
  if(static_cast<int>(o.mode)<0||static_cast<int>(o.mode)>2)return fail("mode");
  const auto parsed=ParseTable(input,o.csv?',':'\t');if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;const size_t width=table.front().size(),first=o.header?1:0;
  if(table.size()<=first)return fail("empty");
  const auto cols=LookupColumns(o.columns,width,256);if(!cols)return fail("columns");
  std::vector<bool> selected(width,false);for(size_t c:*cols)selected[c]=true;
  if(o.mode==ColumnMaskMode::kRemove&&cols->size()==width)return fail("all_columns");
  constexpr std::string_view marker="<REKEY_COLUMN_";
  for(size_t i=0;i<table.size();++i){
    if(table[i].size()!=width)return fail("rectangle",i+1);
    if(o.mode!=ColumnMaskMode::kRemove)
      for(const auto& cell:table[i])if(cell.find(marker)!=cell.npos)return fail("reserved",i+1);
  }
  ColumnMaskResult r;r.rows=table.size()-first;r.selected=cols->size();
  r.columns=width-(o.mode==ColumnMaskMode::kRemove?cols->size():0);
  std::vector<std::map<std::string,size_t>> seen(width);
  for(size_t i=0;i<table.size();++i){
    if(i)r.text+='\n';
    size_t written=0;
    for(size_t j=0;j<width;++j){
      const auto& original=table[i][j];
      if(selected[j]&&o.mode==ColumnMaskMode::kRemove){
        if(i>=first){if(original.empty())++r.blank;else ++r.changed;}
        continue;
      }
      std::string_view cell=original;std::string token;
      if(i>=first&&selected[j]){
        if(original.empty())++r.blank;
        else{
          ++r.changed;
          if(o.mode==ColumnMaskMode::kMask)token="<REKEY_COLUMN_MASKED>";
          else{
            auto& values=seen[j];auto [it,added]=values.try_emplace(original,values.size()+1);
            if(added)++r.unique;
            token="<REKEY_COLUMN_"+std::to_string(j+1)+"_"+std::to_string(it->second)+">";
          }
          cell=token;
        }
      }
      if(written++)r.text+='\t';
      const auto q=cell.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=cell.npos&&std::string_view("=+-@").find(cell[q])!=cell.npos;
      // A one-column blank final record must not disappear on reparse.
      const bool quote=(cell.empty()&&r.columns==1)||cell.find_first_of("\t\r\n\"")!=cell.npos;
      if(quote)r.text+='"';
      for(char c:cell){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>524288)return fail("limit",i+1);}
      if(quote)r.text+='"';if(r.text.size()>524288)return fail("limit",i+1);
    }
  }
  return r;
}

// Quick local diff and explicit selection of pasted-text differences, not a file editor.
// Keep repeated lines, original text, line numbers and final-newline
// distinction. CRLF/LF/CR are logical line boundaries (Qt paste also
// normalizes them). Whitespace folding is explicit and affects matching only.
struct TextDiffOptions {
  bool ignore_edge_space=false;
  bool ignore_ascii_width=false,ignore_space_width=false,ignore_zero_width=false;
};
struct TextDiffBlock {
  size_t a_begin=0,a_end=0,b_begin=0,b_end=0; // zero-based half-open
  bool edge_only=false,unicode_only=false;
};
struct TextDiffResult {
  std::string full,changes,changed_spans,block_list,error;
  std::vector<TextDiffBlock> blocks;
  bool block_over_limit=false;
  size_t span_pairs=0,span_unpaired=0,span_invalid=0;
  bool span_over_limit=false,span_formula_like=false;
  size_t a_rows=0,b_rows=0,equal=0,space_only=0,unicode_only=0,removed=0,added=0;
  bool formula_like=false;
};
struct TextDiffLine {std::string_view value;bool ended=false;};
inline std::optional<std::vector<TextDiffLine>> TextDiffLines(std::string_view text){
  if(text.size()>262144)return {};
  for(unsigned char c:text)if((c<32&&c!='\t'&&c!='\n'&&c!='\r')||c==127)return {};
  std::vector<TextDiffLine> rows;
  while(!text.empty()){
    if(rows.size()==2048)return {};
    const auto end=text.find_first_of("\r\n");
    rows.push_back({text.substr(0,end),end!=text.npos});
    if(end==text.npos)break;
    const size_t advance=end+1+(text[end]=='\r'&&end+1<text.size()&&text[end+1]=='\n');
    text.remove_prefix(advance);
  }
  return rows;
}
inline std::string_view TextDiffKey(std::string_view s,bool trim){
  if(!trim)return s;
  const auto first=s.find_first_not_of(" \t");if(first==s.npos)return {};
  return s.substr(first,s.find_last_not_of(" \t")-first+1);
}
// Validate Unicode scalars and return byte offsets. Offsets are scalar
// positions, not UTF-8 byte counts or grapheme clusters; never split a
// multibyte character. Invalid encoding falls back to whole-line evidence.
inline std::optional<std::vector<size_t>> DiffScalarOffsets(std::string_view v){
  std::vector<size_t> out{0};
  for(size_t i=0;i<v.size();){
    const auto a=static_cast<unsigned char>(v[i]);
    size_t len=a<0x80?1:a>=0xc2&&a<=0xdf?2:a>=0xe0&&a<=0xef?3:a>=0xf0&&a<=0xf4?4:0;
    if(!len||len>v.size()-i)return {};
    for(size_t j=1;j<len;++j)if((static_cast<unsigned char>(v[i+j])&0xc0)!=0x80)return {};
    if(len>=3){
      const auto b=static_cast<unsigned char>(v[i+1]);
      if((a==0xe0&&b<0xa0)||(a==0xed&&b>=0xa0)||(a==0xf0&&b<0x90)||(a==0xf4&&b>=0x90))return {};
    }
    i+=len;out.push_back(i);
  }
  return out;
}
// Explicit pasted-text terminology mapping. Never write the source,
// cascade replacements, guess spelling, or silently choose overlapping rules.
struct TerminologyResult {
  std::string text,audit,summary,error;
  size_t applied=0,held=0,conflict_groups=0,error_row=0,unchanged=0;
  bool formula_like=false;
};
// Input is validated by DiffScalarOffsets before decoding. Each folded
// scalar has a one-to-one original position; never apply general NFKC,
// transliteration, or non-ASCII case conversion.
inline char32_t TermScalar(std::string_view glyph) {
  char32_t cp=static_cast<unsigned char>(glyph[0]);
  if(glyph.size()>1){
    cp &= (1u<<(7-glyph.size()))-1u;
    for(size_t i=1;i<glyph.size();++i)cp=(cp<<6)|(static_cast<unsigned char>(glyph[i])&63);
  }
  return cp;
}
inline std::u32string TermScalars(std::string_view text,const std::vector<size_t>& offsets) {
  std::u32string out;out.reserve(offsets.size()-1);
  for(size_t i=0;i+1<offsets.size();++i)
    out+=TermScalar(text.substr(offsets[i],offsets[i+1]-offsets[i]));
  return out;
}
inline char32_t TermAsciiWidth(char32_t cp) {
  return cp>=0xff01&&cp<=0xff5e?cp-0xfee0:cp;
}
inline char32_t TermFold(char32_t cp,int mode) {
  if(mode&2)cp=TermAsciiWidth(cp);
  if(mode&1){
    if(cp>='A'&&cp<='Z')cp+=32;
    else if(cp>=0xff21&&cp<=0xff3a)cp+=32;
  }
  return cp;
}
inline bool TermIdentifier(char32_t cp) {
  cp=TermAsciiWidth(cp);
  // Protect adjacent ASCII/fullwidth path/hostname/account/code glyphs.
  // Japanese prose remains a boundary; explicit 文字列 enables otherwise.
  return (cp>='0'&&cp<='9')||(cp>='A'&&cp<='Z')||(cp>='a'&&cp<='z')||
    (cp<128&&std::string_view("_.-:/@\\+%?&=#").find(static_cast<char>(cp))!=std::string_view::npos)||
    cp==0x00a5||cp==0xffe5||cp==0x2010||cp==0x2011||cp==0x2212;
}
inline bool TermAlphabeticOrNumeric(char32_t cp){
  cp=TermAsciiWidth(cp);
  return (cp>='0'&&cp<='9')||(cp>='A'&&cp<='Z')||(cp>='a'&&cp<='z');
}
inline TerminologyResult NormalizeTerminology(std::string_view source,std::string_view rules) {
  TerminologyResult r;
  auto fail=[&](std::string why,size_t row=0){r={};r.error=std::move(why);r.error_row=row;return r;};
  if(source.empty()||source.size()>262144||rules.size()>65536||
     !TextDiffLines(source))return fail("source");
  const auto scalar_offsets=DiffScalarOffsets(source);if(!scalar_offsets)return fail("source");
  const auto scalars=TermScalars(source,*scalar_offsets);
  const auto table=ParseTable(rules,'\t');
  if(!table.error.empty()||table.rows.size()<2||table.rows.size()>129||
     table.rows[0]!=TableRow{"元の用語","統一後","一致方法"})return fail("rules");
  struct Rule {std::string from,to,method;std::u32string key;int mode=0;size_t applied=0,held=0,unchanged=0;};
  std::vector<Rule> map;std::set<std::string> unique;
  // 0: exact token; 1: Latin case; 2: fullwidth ASCII; 3: both; 4:
  // literal substring. Case/width opt-in is per rule, never the document.
  auto valid_term=[](std::string_view s){
    return !s.empty()&&s.size()<=192&&DiffScalarOffsets(s).has_value()&&
      std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});
  };
  for(size_t i=1;i<table.rows.size();++i){
    const auto& row=table.rows[i];
    if(row.size()!=3||!valid_term(row[0])||!valid_term(row[1])||
       !unique.insert(row[0]).second)return fail("rule",i+1);
    const int mode=row[2]=="単語"?0:row[2]=="大小無視"?1:row[2]=="全半角無視"?2:
      row[2]=="全半角・大小無視"?3:row[2]=="文字列"?4:-1;
    if(mode<0||((mode==0||mode==4)&&row[0]==row[1]))return fail("rule",i+1);
    auto key=TermScalars(row[0],*DiffScalarOffsets(row[0]));
    if(mode!=4){
      if(!std::all_of(key.begin(),key.end(),TermIdentifier))return fail("token",i+1);
      if(mode!=0&&!std::any_of(key.begin(),key.end(),TermAlphabeticOrNumeric))return fail("token",i+1);
      for(auto& cp:key)cp=TermFold(cp,mode);
    }
    map.push_back({row[0],row[1],row[2],std::move(key),mode});
  }
  // Fold source once per explicitly requested case/width mode. Keep the
  // original offsets for exact original spelling/line/character in audit.
  std::array<std::optional<std::u32string>,4> folded;
  struct Hit {size_t begin,end,rule;};
  std::vector<Hit> matches;
  for(size_t i=0;i<map.size();++i){
    const auto& rule=map[i];size_t at=0;
    const std::u32string* searchable=&scalars;
    if(rule.mode>0&&rule.mode<4){
      auto& f=folded[rule.mode];
      if(!f){f=scalars;for(auto& cp:*f)cp=TermFold(cp,rule.mode);}
      searchable=&*f;
    }
    while((at=searchable->find(rule.key,at))!=searchable->npos){
      const size_t end=at+rule.key.size();
      const bool left=at==0||!TermIdentifier(scalars[at-1]);
      const bool right=end==scalars.size()||!TermIdentifier(scalars[end]);
      if(rule.mode==4||(left&&right)){
        if(matches.size()==4096)return fail("matches");
        matches.push_back({(*scalar_offsets)[at],(*scalar_offsets)[end],i});
      }
      ++at; // Keep overlapping occurrences for explicit conflict audit.
    }
  }
  std::sort(matches.begin(),matches.end(),[](const Hit& a,const Hit& b){
    if(a.begin!=b.begin)return a.begin<b.begin;
    if(a.end!=b.end)return a.end<b.end;
    return a.rule<b.rule;
  });
  std::vector<size_t> lines{0};
  for(size_t i=0;i<source.size();++i)if(source[i]=='\r'||source[i]=='\n'){
    if(source[i]=='\r'&&i+1<source.size()&&source[i+1]=='\n')++i;
    lines.push_back(i+1);
  }
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){if(i)out+='\t';const auto& v=row[i];const auto q=v.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=v.npos&&std::string_view("=+-@").find(v[q])!=v.npos;
      const bool quoted=v.find_first_of("\t\r\n\"")!=v.npos;if(quoted)out+='\"';
      for(char c:v){if(c=='\"')out+='\"';out+=c;if(out.size()>1048576)return false;}
      if(quoted)out+='\"';if(out.size()>1048576)return false;
    }return true;
  };
  if(!append(r.audit,{"原文行","原文開始位置（文字）","ルール行","原文一致文字列","統一後","判定","ルール指定","一致方法"})||
     !append(r.summary,{"ルール行","元の用語","統一後","一致方法","適用","競合保留","既に統一済み"}))return fail("limit");
  size_t cursor=0;
  for(size_t i=0;i<matches.size();){
    size_t j=i+1,end=matches[i].end;
    while(j<matches.size()&&matches[j].begin<end){end=std::max(end,matches[j].end);++j;}
    const bool conflict=j-i>1;
    const auto start=matches[i].begin;
    r.text.append(source.substr(cursor,start-cursor));
    if(conflict){r.text.append(source.substr(start,end-start));++r.conflict_groups;}
    else r.text+=map[matches[i].rule].to;
    for(size_t k=i;k<j;++k){
      const auto& hit=matches[k];auto& rule=map[hit.rule];
      const auto matched=source.substr(hit.begin,hit.end-hit.begin);
      const size_t row=static_cast<size_t>(std::upper_bound(lines.begin(),lines.end(),hit.begin)-lines.begin());
      const auto start_scalar=std::lower_bound(scalar_offsets->begin(),scalar_offsets->end(),hit.begin);
      const auto line_scalar=std::lower_bound(scalar_offsets->begin(),scalar_offsets->end(),lines[row-1]);
      if(start_scalar==scalar_offsets->end()||*start_scalar!=hit.begin||line_scalar==scalar_offsets->end()||*line_scalar!=lines[row-1])return fail("offset");
      const bool unchanged=matched==rule.to;
      if(conflict){++r.held;++rule.held;}
      else if(unchanged){++r.unchanged;++rule.unchanged;}
      else{++r.applied;++rule.applied;}
      if(!append(r.audit,{std::to_string(row),std::to_string(start_scalar-line_scalar+1),std::to_string(hit.rule+2),std::string(matched),rule.to,conflict?"競合・原文保持":unchanged?"既に統一済み":"適用案",rule.from,rule.method}))return fail("limit");
    }
    cursor=end;i=j;
    if(r.text.size()>1048576)return fail("limit");
  }
  r.text.append(source.substr(cursor));if(r.text.size()>1048576)return fail("limit");
  for(size_t i=0;i<map.size();++i){const auto& rule=map[i];if(!append(r.summary,{
    std::to_string(i+2),rule.from,rule.to,rule.method,std::to_string(rule.applied),std::to_string(rule.held),std::to_string(rule.unchanged)}))return fail("limit");}
  return r;
}
// Match-only normalization, identical explicit low-risk classes as the
// Unicode audit. No NFKC, case fold, Japanese kana fold, joiner/bidi removal
// or change to source data. Invalid UTF-8 remains byte-exact.
inline std::string TextDiffCompareKey(std::string_view value,const TextDiffOptions& o){
  if(!o.ignore_ascii_width&&!o.ignore_space_width&&!o.ignore_zero_width)
    return std::string(TextDiffKey(value,o.ignore_edge_space));
  const auto offsets=DiffScalarOffsets(value);
  if(!offsets)return std::string(value);
  std::string out;out.reserve(value.size());
  for(size_t i=0;i+1<offsets->size();++i){
    const auto glyph=value.substr((*offsets)[i],(*offsets)[i+1]-(*offsets)[i]);
    const auto cp=TermScalar(glyph);
    if(o.ignore_ascii_width&&cp>=0xff01&&cp<=0xff5e)out+=static_cast<char>(cp-0xfee0);
    else if(o.ignore_space_width&&(cp==0x3000||cp==0xa0||cp==0x202f||cp==0x2007))out+=' ';
    else if(o.ignore_zero_width&&(cp==0x200b||cp==0xfeff)){}
    else out+=glyph;
  }
  return std::string(TextDiffKey(out,o.ignore_edge_space));
}
inline TextDiffResult ComparePastedText(std::string_view a,std::string_view b,const TextDiffOptions& o={}){
  auto fail=[](std::string e){TextDiffResult r;r.error=std::move(e);return r;};
  const auto left=TextDiffLines(a),right=TextDiffLines(b);
  if(!left||!right)return fail("input_limit_or_control");
  TextDiffResult r;r.a_rows=left->size();r.b_rows=right->size();
  std::map<std::pair<std::string,bool>,size_t> intern;
  auto ids=[&](const auto& rows){
    std::vector<size_t> result;result.reserve(rows.size());
    for(const auto& line:rows){
      auto [it,added]=intern.try_emplace(std::make_pair(TextDiffCompareKey(line.value,o),line.ended),intern.size()+1);
      result.push_back(it->second);
    }return result;
  };
  const auto x=ids(*left),y=ids(*right);const size_t n=x.size(),m=y.size(),stride=m+1;
  // Interning avoids repeated comparison of long identical lines. The
  // bounded dynamic program yields a minimal add/delete alignment. Tie:
  // consume A first; do not turn arbitrary replacements into matched rows.
  std::vector<uint16_t> lcs((n+1)*(m+1),0);
  for(size_t i=n;i-->0;)for(size_t j=m;j-->0;)
    lcs[i*stride+j]=x[i]==y[j]?static_cast<uint16_t>(1+lcs[(i+1)*stride+j+1]):
      std::max(lcs[(i+1)*stride+j],lcs[i*stride+j+1]);
  auto append=[&](std::string& out,const TableRow& row,bool& formula_like){
    if(!out.empty())out+='\n';
    for(size_t k=0;k<row.size();++k){
      if(k)out+='\t';const auto& cell=row[k];const auto q=cell.find_first_not_of(" \t\r\n");
      formula_like|=q!=cell.npos&&std::string_view("=+-@").find(cell[q])!=cell.npos;
      const bool quoted=cell.find_first_of("\t\r\n\"")!=cell.npos;if(quoted)out+='"';
      for(char c:cell){if(c=='"')out+='"';out+=c;if(out.size()>1048576)return false;}
      if(quoted)out+='"';if(out.size()>1048576)return false;
    }return true;
  };
  const TableRow header={"判定","A行","A原文","A行末改行","B行","B原文","B行末改行"};
  if(!append(r.full,header,r.formula_like)||!append(r.changes,header,r.formula_like))return fail("output_limit");
  // The same deterministic LCS alignment supplies atomic review blocks.
  // Deletions and additions without a common intervening line are a
  // single choice, never independently paired or reordered.
  const TableRow block_header={"変更番号","種類","A開始位置","A行数","A原文",
                              "B開始位置","B行数","B原文"};
  auto block_text=[](const auto& rows,size_t start,size_t end){
    std::string out;
    for(size_t i=start;i<end;++i){out+=rows[i].value;if(rows[i].ended)out+='\n';}
    return out;
  };
  auto add_block=[&](TextDiffBlock item){
    r.blocks.push_back(item);
    if(!r.block_over_limit&&!append(r.block_list,{
      std::to_string(r.blocks.size()),item.unicode_only?"文字表記差":item.edge_only?"前後空白差":"変更ブロック",
      std::to_string(item.a_begin+1),std::to_string(item.a_end-item.a_begin),
      block_text(*left,item.a_begin,item.a_end),
      std::to_string(item.b_begin+1),std::to_string(item.b_end-item.b_begin),
      block_text(*right,item.b_begin,item.b_end)},r.formula_like)){
      r.block_list.clear();r.block_over_limit=true;
    }
  };
  if(!append(r.block_list,block_header,r.formula_like))return fail("output_limit");
  std::optional<TextDiffBlock> pending_block;
  const TableRow span_header={"判定","A行","A開始位置","A文字数","A変化範囲","A行末改行",
                              "B行","B開始位置","B文字数","B変化範囲","B行末改行"};
  auto span_append=[&](const TableRow& row){
    if(!r.span_over_limit&&!append(r.changed_spans,row,r.span_formula_like)){
      r.changed_spans.clear();r.span_over_limit=true;
    }
  };
  span_append(span_header);
  // Only a single deletion and a single addition in the same unmatched
  // block may be presented side by side. Never pair a multi-line block
  // by similarity or imply that arbitrary lines share an identity.
  std::vector<TableRow> block;
  auto span_row=[&](const TableRow* l,const TableRow* rr,bool paired){
    TableRow row(11);
    if(l){row[1]=(*l)[1];row[4]=(*l)[2];row[5]=(*l)[3];}
    if(rr){row[6]=(*rr)[4];row[9]=(*rr)[5];row[10]=(*rr)[6];}
    const auto lo=l?DiffScalarOffsets(row[4]):std::optional<std::vector<size_t>>{};
    const auto ro=rr?DiffScalarOffsets(row[9]):std::optional<std::vector<size_t>>{};
    if(paired&&lo&&ro){
      ++r.span_pairs;
      const std::string_view lv=row[4],rv=row[9];
      size_t prefix=0,suffix=0,ln=lo->size()-1,rn=ro->size()-1;
      auto same=[&](size_t a,size_t b){
        return lv.substr((*lo)[a],(*lo)[a+1]-(*lo)[a])==rv.substr((*ro)[b],(*ro)[b+1]-(*ro)[b]);
      };
      while(prefix<std::min(ln,rn)&&same(prefix,prefix))++prefix;
      while(suffix<std::min(ln-prefix,rn-prefix)&&same(ln-suffix-1,rn-suffix-1))++suffix;
      size_t lc=ln-prefix-suffix,rc=rn-prefix-suffix;
      row[0]=lc==0&&rc==0?"行末改行差":(l==rr?(*l)[0]:"1対1の変化範囲");
      row[2]=std::to_string(prefix+1);row[3]=std::to_string(lc);
      row[7]=std::to_string(prefix+1);row[8]=std::to_string(rc);
      // Substrings are copied before mutating the backing original strings.
      const std::string ltext(lv.substr((*lo)[prefix],(*lo)[prefix+lc]-(*lo)[prefix]));
      const std::string rtext(rv.substr((*ro)[prefix],(*ro)[prefix+rc]-(*ro)[prefix]));
      row[4]=ltext;row[9]=rtext;
    }else{
      ++r.span_unpaired;
      if((l&&!lo)||(rr&&!ro)){++r.span_invalid;row[0]="文字位置不明・行全体";}
      else row[0]=l?"行削除":"行追加";
      if(paired)row[0]="文字位置不明・行全体";
      if(lo){row[2]="1";row[3]=std::to_string(lo->size()-1);}
      if(ro){row[7]="1";row[8]=std::to_string(ro->size()-1);}
    }
    span_append(row);
  };
  auto flush=[&]{
    if(pending_block){add_block(*pending_block);pending_block.reset();}
    if(block.size()==2&&block[0][0]=="削除"&&block[1][0]=="追加")
      span_row(&block[0],&block[1],true);
    else for(const auto& row:block)
      span_row(row[0]=="削除"?&row:nullptr,row[0]=="追加"?&row:nullptr,false);
    block.clear();
  };
  size_t i=0,j=0;
  while(i<n||j<m){
    const size_t a_start=i,b_start=j;
    TableRow row(7);bool changed;
    auto set_left=[&]{row[1]=std::to_string(i+1);row[2]=std::string((*left)[i].value);row[3]=(*left)[i].ended?"あり":"なし";++i;};
    auto set_right=[&]{row[4]=std::to_string(j+1);row[5]=std::string((*right)[j].value);row[6]=(*right)[j].ended?"あり":"なし";++j;};
    if(i<n&&j<m&&x[i]==y[j]){
      changed=(*left)[i].value!=(*right)[j].value;
      if(changed){
        if(o.ignore_edge_space&&TextDiffKey((*left)[i].value,true)==TextDiffKey((*right)[j].value,true)){
          ++r.space_only;row[0]="前後空白差";
        }else{++r.unicode_only;row[0]="文字表記差";}
      }else{++r.equal;row[0]="一致";}
      set_left();set_right();
    }else if(i<n&&(j==m||lcs[(i+1)*stride+j]>=lcs[i*stride+j+1])){
      row[0]="削除";changed=true;++r.removed;set_left();
    }else{row[0]="追加";changed=true;++r.added;set_right();}
    if(!append(r.full,row,r.formula_like)||(changed&&!append(r.changes,row,r.formula_like)))return fail("output_limit");
    if(row[0]=="削除"||row[0]=="追加"){
      if(!pending_block)pending_block=TextDiffBlock{a_start,i,b_start,j,false};
      else{pending_block->a_end=i;pending_block->b_end=j;}
      block.push_back(std::move(row));
    }else{
      flush();
      if(changed){span_row(&row,&row,true);add_block({a_start,i,b_start,j,row[0]=="前後空白差",row[0]=="文字表記差"});}
    }
  }
  flush();
  return r;
}

// Produce a new draft from A plus only the selected whole differences
// shown by the exact current comparison. No original edits, no patch
// file, no implicit replacement, and no guessed line pairing.
struct TextDiffSelectionResult {
  std::string text,error;
  size_t blocks=0,selected=0,kept=0;
};
inline TextDiffSelectionResult SelectTextDiff(std::string_view a,std::string_view b,
    std::string_view selection,const TextDiffOptions& o={}){
  TextDiffSelectionResult r;
  auto fail=[](std::string e){TextDiffSelectionResult f;f.error=std::move(e);return f;};
  const auto diff=ComparePastedText(a,b,o);
  if(!diff.error.empty()||diff.block_over_limit)return fail("comparison");
  const auto left=TextDiffLines(a),right=TextDiffLines(b);
  if(!left||!right||!DiffScalarOffsets(a)||!DiffScalarOffsets(b))return fail("input");
  r.blocks=diff.blocks.size();
  if(selection.size()>8192)return fail("selection");
  auto trim=[](std::string_view v){const auto start=v.find_first_not_of(" \t");
    return start==v.npos?std::string_view{}:v.substr(start,v.find_last_not_of(" \t")-start+1);};
  selection=trim(selection);std::set<size_t> chosen;
  if(selection=="all"||selection=="全て"){
    for(size_t i=1;i<=r.blocks;++i)chosen.insert(i);
  }else if(!selection.empty()&&selection!="none"&&selection!="なし"){
    auto number=[&](std::string_view v)->std::optional<size_t>{
      v=trim(v);size_t n=0;
      if(v.empty())return {};
      const auto [p,ec]=std::from_chars(v.data(),v.data()+v.size(),n);
      if(ec!=std::errc{}||p!=v.data()+v.size()||n<1||n>r.blocks)return {};
      return n;
    };
    while(!selection.empty()){
      const size_t comma=selection.find(',');const auto token=trim(selection.substr(0,comma));
      const size_t dash=token.find('-');const auto first=number(token.substr(0,dash));
      const auto last=dash==token.npos?first:number(token.substr(dash+1));
      if(!first||!last||*first>*last)return fail("selection");
      for(size_t id=*first;id<=*last;++id)chosen.insert(id);
      if(comma==selection.npos)break;
      selection.remove_prefix(comma+1);if(trim(selection).empty())return fail("selection");
    }
  }
  bool terminated=true;
  auto append=[&](const auto& rows,size_t start,size_t end){
    if(start>end||end>rows.size())return false;
    for(size_t i=start;i<end;++i){
      if(!terminated)return false; // never fabricate a missing newline
      const auto& row=rows[i];r.text+=row.value;
      if(row.ended)r.text+='\n';
      terminated=row.ended;
      if(r.text.size()>524288)return false;
    }
    return true;
  };
  size_t a_cursor=0,b_cursor=0;
  for(size_t i=0;i<diff.blocks.size();++i){
    const auto& block=diff.blocks[i];
    if(block.a_begin<a_cursor||block.b_begin<b_cursor||
       block.a_begin-a_cursor!=block.b_begin-b_cursor||
       !append(*left,a_cursor,block.a_begin))return fail("alignment");
    const bool take=chosen.contains(i+1);
    if(!(take?append(*right,block.b_begin,block.b_end):
              append(*left,block.a_begin,block.a_end)))return fail("alignment");
    a_cursor=block.a_end;b_cursor=block.b_end;
  }
  if(a_cursor>left->size()||b_cursor>right->size()||
     left->size()-a_cursor!=right->size()-b_cursor||
     !append(*left,a_cursor,left->size()))return fail("alignment");
  r.selected=chosen.size();r.kept=r.blocks-r.selected;
  return r;
}

// Melt wide reports (e.g. room / Mon / Tue / Wed) into an auditable
// long table. Original row and column numbers distinguish even identical
// labels or keys. This does not merge, deduplicate, or coerce any value.
// Expand a list inside one selected column to one output row per item.
// Preserve the original row, item ordinal and empty items. Delimiters are
// explicit literal strings; there is no guessing about CSV inside cells.
struct RowExplodeOptions {
  bool csv=false,header=true,trim=false,newlines=false;
  size_t column=2;
  std::string delimiter=",";
};
struct RowExplodeResult {
  std::string table,summary,error;
  size_t input_rows=0,output_rows=0,blank_items=0,unique_values=0,error_row=0;
  bool formula_like=false;
};
inline RowExplodeResult ExplodeRows(std::string_view input,const RowExplodeOptions& o){
  RowExplodeResult r;
  auto fail=[&](std::string e,size_t row=0){r={};r.error=std::move(e);r.error_row=row;return r;};
  if(input.size()>262144)return fail("limit");
  if(!o.newlines&&(o.delimiter.empty()||o.delimiter.size()>64||o.delimiter.find_first_of("\r\n")!=std::string::npos))return fail("separator");
  const auto parsed=ParseTable(input,o.csv?',':'\t');if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;size_t first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");size_t width=rows.front().size();
  if(width+4>256||rows.size()>2048)return fail("limit");
  if(!o.column||o.column>width)return fail("columns");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)target+='\t';const auto& v=row[i];
      const auto q=v.find_first_not_of(" \t\r\n");r.formula_like|=q!=v.npos&&std::string_view("=+-@").find(v[q])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)target+='"';
      for(char c:v){if(c=='"')target+='"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='"';if(target.size()>1048576)return false;
    }return true;
  };
  TableRow heads={"原表レコード","項目順","展開値","判定"};
  if(o.header)heads.insert(heads.end(),rows.front().begin(),rows.front().end());
  else for(size_t i=0;i<width;++i)heads.push_back("第"+std::to_string(i+1)+"列");
  if(!append(r.table,heads)||!append(r.summary,{"展開値","出現件数","原表行数"}))return fail("limit");
  struct Counts{size_t items=0,source_rows=0,last_row=0;};
  std::map<std::string,Counts> sums;
  std::vector<std::string> order;
  r.input_rows=rows.size()-first;
  for(size_t i=first;i<rows.size();++i){
    const auto& raw=rows[i];std::string_view rest=raw[o.column-1];size_t ordinal=0;
    while(true){
      if(++ordinal>256||r.output_rows>=4096)return fail("limit",i+1);
      const auto at=o.newlines?rest.find_first_of("\r\n"):rest.find(o.delimiter);
      auto value=rest.substr(0,at);
      if(o.trim){while(!value.empty()&&(value.front()==' '||value.front()=='\t'))value.remove_prefix(1);while(!value.empty()&&(value.back()==' '||value.back()=='\t'))value.remove_suffix(1);}
      const bool blank=value.empty();r.blank_items+=blank;
      TableRow out={std::to_string(i+1),std::to_string(ordinal),std::string(value),blank?"空欄":"値あり"};
      out.insert(out.end(),raw.begin(),raw.end());
      if(!append(r.table,out))return fail("limit",i+1);
      auto [it,inserted]=sums.try_emplace(std::string(value));if(inserted)order.push_back(it->first);
      auto& count=it->second;++count.items;
      if(count.last_row!=i+1){count.last_row=i+1;++count.source_rows;}
      ++r.output_rows;
      if(at==rest.npos)break;
      const size_t length=o.newlines?(rest[at]=='\r'&&at+1<rest.size()&&rest[at+1]=='\n'?2:1):o.delimiter.size();
      rest.remove_prefix(at+length);
    }
  }
  r.unique_values=sums.size();
  for(const auto& name:order){
    const auto& n=sums.at(name);
    if(!append(r.summary,{name,std::to_string(n.items),std::to_string(n.source_rows)}))return fail("limit");
  }
  return r;
}

// Compare a declared device × KB matrix against explicitly pasted observations.
// The source status is an opaque value, not interpreted as installation success.
struct UpdateMatrixOptions {
  bool csv=false,header=true;
  size_t device=1,kb=2,status=3;
  // User-supplied exact state labels only. Never infer success from words
  // such as Installed, a recorded row, or a missing observation.
  std::string complete_values,action_values;
};
struct UpdateMatrixResult {
  std::string matrix,summary,observations,device_summary,review,error;
  size_t review_pairs=0;bool review_over_limit=false;
  size_t devices=0,kbs=0,pairs=0,missing=0,single=0,blank=0,repeated=0,conflict=0,
         outside=0,invalid=0,matched_rows=0,error_row=0;
  bool formula_like=false;
};
inline std::optional<std::string> UpdateKB(std::string_view s) {
  if(s.size()<3||s.size()>14||(s[0]!='K'&&s[0]!='k')||(s[1]!='B'&&s[1]!='b'))return {};
  for(char c:s.substr(2))if(c<'0'||c>'9')return {};
  return "KB"+std::string(s.substr(2));
}
inline UpdateMatrixResult CheckUpdateMatrix(std::string_view device_list,std::string_view kb_list,
                                             std::string_view evidence,const UpdateMatrixOptions& o){
  UpdateMatrixResult r;
  auto fail=[&](std::string e,size_t row=0){r={};r.error=std::move(e);r.error_row=row;return r;};
  auto devices=ParseTable(device_list,'\t'),kbs=ParseTable(kb_list,'\t'),obs=ParseTable(evidence,o.csv?',':'\t');
  if(!devices.error.empty()||!kbs.error.empty()||!obs.error.empty())return fail("format");
  if(devices.rows.empty()||kbs.rows.empty()||devices.rows.size()>1024||kbs.rows.size()>128||
     devices.rows.size()*kbs.rows.size()>4096||obs.rows.size()>2048)return fail("limit");
  std::set<std::string> complete,action;
  auto labels=[](std::string_view text,std::set<std::string>* out){
    if(text.empty())return true;
    auto p=ParseTable(text,'\t');
    if(!p.error.empty()||p.rows.size()>64)return false;
    for(const auto& row:p.rows){
      if(row.size()!=1||row[0].size()>256||row[0].find_first_not_of(" \t\r\n")==std::string::npos||
         row[0].find_first_of("\t\r\n")!=std::string::npos||!out->insert(row[0]).second)return false;
    }
    return true;
  };
  if(!labels(o.complete_values,&complete)||!labels(o.action_values,&action))return fail("status_values");
  for(const auto& v:complete)if(action.contains(v))return fail("status_overlap");
  std::vector<std::string> device_ids,kb_ids;std::map<std::string,size_t> device_index,kb_index;
  for(size_t i=0;i<devices.rows.size();++i){
    const auto& row=devices.rows[i];if(row.size()!=1||row[0].empty()||row[0].size()>256||
      row[0].find_first_of("\t\r\n")!=std::string::npos||row[0].find_first_not_of(" ")==std::string::npos)
      return fail("device",i+1);
    if(!device_index.emplace(row[0],i).second)return fail("duplicate_device",i+1);
    device_ids.push_back(row[0]);
  }
  for(size_t i=0;i<kbs.rows.size();++i){
    const auto& row=kbs.rows[i];if(row.size()!=1)return fail("kb",i+1);
    auto key=UpdateKB(row[0]);if(!key)return fail("kb",i+1);
    if(!kb_index.emplace(*key,i).second)return fail("duplicate_kb",i+1);
    kb_ids.push_back(*key);
  }
  const auto& rows=obs.rows;const size_t first=o.header?1:0,width=rows.front().size();
  if(width+2>256||!o.device||!o.kb||!o.status||o.device>width||o.kb>width||o.status>width||
     o.device==o.kb||o.device==o.status||o.kb==o.status)return fail("columns");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  struct Cell{size_t count=0;std::string first;bool conflict=false;std::string record_numbers;};
  std::vector<Cell> cells(device_ids.size()*kb_ids.size());
  std::vector<std::array<size_t,5>> totals(kb_ids.size());
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';const auto& v=row[i];auto n=v.find_first_not_of(" \t\r\n");
      r.formula_like|=n!=v.npos&&std::string_view("=+-@").find(v[n])!=v.npos;
      bool q=v.find_first_of("\t\r\n\"")!=v.npos;if(q)out+='"';
      for(char x:v){if(x=='"')out+='"';out+=x;if(out.size()>1048576)return false;}
      if(q)out+='"';if(out.size()>1048576)return false;
    }return true;
  };
  TableRow headings={"元レコード","対象判定"};
  if(o.header)headings.insert(headings.end(),rows.front().begin(),rows.front().end());
  else for(size_t i=0;i<width;++i)headings.push_back("第"+std::to_string(i+1)+"列");
  if(!append(r.observations,headings))return fail("limit");
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];const auto& device=row[o.device-1];auto kb=UpdateKB(row[o.kb-1]);
    std::string disposition;
    if(device.empty()||!kb){disposition="識別子不明・不正";++r.invalid;}
    else {
      auto d=device_index.find(device),k=kb_index.find(*kb);
      if(d==device_index.end()||k==kb_index.end()){disposition="対象外";++r.outside;}
      else {
        disposition="対象記録";++r.matched_rows;
        auto& cell=cells[d->second*kb_ids.size()+k->second];const auto& value=row[o.status-1];
        if(cell.count==0)cell.first=value;else if(cell.first!=value)cell.conflict=true;
        ++cell.count;
        if(!cell.record_numbers.empty())cell.record_numbers+=',';
        cell.record_numbers+=std::to_string(i+1);
      }
    }
    TableRow out={std::to_string(i+1),disposition};out.insert(out.end(),row.begin(),row.end());
    if(!append(r.observations,out))return fail("limit",i+1);
  }
  r.devices=device_ids.size();r.kbs=kb_ids.size();r.pairs=cells.size();
  TableRow matrix_head={"端末"};matrix_head.insert(matrix_head.end(),kb_ids.begin(),kb_ids.end());
  if(!append(r.matrix,matrix_head)||!append(r.summary,{"更新番号","対象端末","記録なし","単一記録あり","単一状態空欄","複数同一状態","複数異なる状態"}))return fail("limit");
  if(!append(r.device_summary,{"端末","対象KB","記録なし","単一の指定完了状態","単一の指定要対応状態","単一の未分類状態","単一状態空欄","複数同一状態","複数異なる状態","点検結果"}))return fail("limit");
  if(!append(r.review,{"端末","更新番号","確認区分","記録件数","単一・同一状態の値","元レコード番号（カンマ区切り）"}))return fail("limit");
  for(size_t i=0;i<device_ids.size();++i){
    TableRow row={device_ids[i]};
    std::array<size_t,7> d{};
    for(size_t j=0;j<kb_ids.size();++j){
      const auto& x=cells[i*kb_ids.size()+j];auto& n=totals[j];
      std::string review_category;
      if(!x.count){review_category="記録なし";row.push_back("記録なし");++r.missing;++n[0];++d[0];}
      else if(x.count==1&&x.first.empty()){review_category="状態空欄";row.push_back("状態空欄");++r.blank;++n[2];++d[4];}
      else if(x.count==1){
        row.push_back("記録: "+x.first);++r.single;++n[1];
        if(complete.contains(x.first))++d[1];
        else if(action.contains(x.first)){++d[2];review_category="指定要対応状態";}
        else{++d[3];review_category="未分類状態";}
      }
      else if(x.conflict){review_category="複数異なる状態";row.push_back("複数異なる状態 ("+std::to_string(x.count)+")");++r.conflict;++n[4];++d[6];}
      else{review_category="複数同一状態";row.push_back("複数同一状態 ("+std::to_string(x.count)+"): "+(x.first.empty()?"状態空欄":x.first));++r.repeated;++n[3];++d[5];}
      // Only a single explicitly designated complete observation is excluded.
      // Conflicts are never collapsed into a fabricated latest state.
      if(!review_category.empty()){
        ++r.review_pairs;
        if(!r.review_over_limit&&!append(r.review,{device_ids[i],kb_ids[j],review_category,
            std::to_string(x.count),x.conflict?std::string():x.first,x.record_numbers})){
          r.review.clear();r.review_over_limit=true;
        }
      }
    }
    if(!append(r.matrix,row))return fail("limit");
    const bool unresolved=d[0]||d[3]||d[4]||d[5]||d[6];
    std::string judgment="状態指定なし";
    if(!complete.empty()||!action.empty()){
      if(d[1]==kb_ids.size())judgment="全KBが指定完了状態（観測）";
      else if(d[2])judgment=unresolved?"指定要対応状態あり・未確認あり":"指定要対応状態あり";
      else judgment="未確認あり";
    }
    TableRow device_row={device_ids[i],std::to_string(kb_ids.size())};
    for(size_t count:d)device_row.push_back(std::to_string(count));
    device_row.push_back(std::move(judgment));
    if(!append(r.device_summary,device_row))return fail("limit");
  }
  for(size_t j=0;j<kb_ids.size();++j){
    const auto& n=totals[j];if(!append(r.summary,{kb_ids[j],std::to_string(r.devices),std::to_string(n[0]),std::to_string(n[1]),std::to_string(n[2]),std::to_string(n[3]),std::to_string(n[4])}))return fail("limit");
  }
  return r;
}

struct TableUnpivotOptions {
  bool csv=false,header=true,skip_empty=false;
  std::string id_columns="1",value_columns;
};
struct TableUnpivotResult {
  std::string text,error;
  size_t input_rows=0,rows=0,cols=0,skipped=0,value_columns=0,error_row=0;
  bool formula_like=false;
};
inline TableUnpivotResult UnpivotTable(std::string_view input,const TableUnpivotOptions& o) {
  constexpr size_t kMaxOutput=524288,kMaxRows=20000;
  auto fail=[](std::string why,size_t row=0){
    TableUnpivotResult r;r.error=std::move(why);r.error_row=row;return r;
  };
  auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;const size_t first=o.header?1:0,width=table.front().size();
  if(table.size()<=first)return fail("empty");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  std::vector<size_t> ids,values;
  if(!o.id_columns.empty()){
    auto found=LookupColumns(o.id_columns,width,16);
    if(!found)return fail("keys");
    ids=std::move(*found);
  }
  if(!o.value_columns.empty()){
    auto found=LookupColumns(o.value_columns,width,64);
    if(!found)return fail("columns");
    values=std::move(*found);
  }else{
    for(size_t c=0;c<width;++c)
      if(std::find(ids.begin(),ids.end(),c)==ids.end())values.push_back(c);
  }
  if(values.empty()||values.size()>64)return fail("columns");
  for(size_t c:values)
    if(std::find(ids.begin(),ids.end(),c)!=ids.end())return fail("overlap");
  TableUnpivotResult r;r.input_rows=table.size()-first;r.cols=ids.size()+4;r.value_columns=values.size();
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';
      const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)r.text+='"';
      for(char c:value){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>kMaxOutput)return false;
    }
    return true;
  };
  // Always label origin coordinates, including a headerless input. The
  // source row is a data-record number (one-based, including header), not
  // a physical text line when a quoted cell spans multiple lines.
  TableRow header;
  auto name=[&](size_t c){return o.header?table.front()[c]:"列"+std::to_string(c+1);};
  for(size_t c:ids)header.push_back("キー列"+std::to_string(c+1)+":"+name(c));
  header.insert(header.end(),{"元レコード","元列番号","元列名","値"});
  if(!append(header))return fail("limit");
  for(size_t i=first;i<table.size();++i){
    for(size_t c:values){
      if(o.skip_empty&&table[i][c].empty()){++r.skipped;continue;}
      if(r.rows>=kMaxRows)return fail("limit",i+1);
      TableRow row;
      for(size_t key:ids)row.push_back(table[i][key]);
      row.push_back(std::to_string(i+1));row.push_back(std::to_string(c+1));
      row.push_back(name(c));row.push_back(table[i][c]);
      if(!append(row))return fail("limit",i+1);
      ++r.rows;
    }
  }
  return r;
}

// Append two headered tables by exact column name, not column number.
// No automatic deduplication, coercion, or matching by similar names.
struct TableStackOptions { bool csv_a=false,csv_b=false,allow_union=false; };
struct TableStackResult {
  std::string text,error;
  TableRow only_a,only_b;
  size_t rows_a=0,rows_b=0,cols=0,error_row=0,missing_cells=0;
  char error_input='-';
  bool formula_like=false;
};
inline TableStackResult StackTables(std::string_view a,std::string_view b,
                                    const TableStackOptions& o) {
  constexpr size_t kMaxOutput=524288,kMaxCells=131072,kMaxCols=256;
  auto fail=[](std::string why,char side='-',size_t row=0){
    TableStackResult r;r.error=std::move(why);r.error_input=side;r.error_row=row;return r;
  };
  auto pa=ParseTable(a,o.csv_a?',':'\t'),pb=ParseTable(b,o.csv_b?',':'\t');
  if(!pa.error.empty())return fail(pa.error,'A');
  if(!pb.error.empty())return fail(pb.error,'B');
  const auto& ra=pa.rows;const auto& rb=pb.rows;
  for(const auto* rows:{&ra,&rb}){
    const char side=rows==&ra?'A':'B';const auto& header=rows->front();
    std::set<std::string> seen;
    for(const auto& h:header)
      if(h.find_first_not_of(" \t\r\n")==h.npos||!seen.insert(h).second)return fail("header",side,1);
    for(size_t i=1;i<rows->size();++i)
      if((*rows)[i].size()!=header.size())return fail("rectangle",side,i+1);
  }
  if(ra.size()==1&&rb.size()==1)return fail("empty");
  TableStackResult r;r.rows_a=ra.size()-1;r.rows_b=rb.size()-1;
  const auto& ha=ra.front();const auto& hb=rb.front();
  TableRow columns=ha;
  for(const auto& h:ha)if(std::find(hb.begin(),hb.end(),h)==hb.end())r.only_a.push_back(h);
  for(const auto& h:hb)if(std::find(ha.begin(),ha.end(),h)==ha.end()){r.only_b.push_back(h);columns.push_back(h);}
  if(!o.allow_union&&(!r.only_a.empty()||!r.only_b.empty())){
    auto lost_a=std::move(r.only_a),lost_b=std::move(r.only_b);
    r=fail("schema");r.only_a=std::move(lost_a);r.only_b=std::move(lost_b);return r;
  }
  r.cols=columns.size()+2;
  if(r.cols>kMaxCols||(r.rows_a+r.rows_b+1)>kMaxCells/r.cols)return fail("limit");
  auto unique_heading=[&](std::string base){
    std::string heading=base;
    for(size_t i=2;std::find(columns.begin(),columns.end(),heading)!=columns.end();++i)
      heading=base+"_"+std::to_string(i);
    return heading;
  };
  TableRow header={unique_heading("入力元"),unique_heading("元レコード")};
  header.insert(header.end(),columns.begin(),columns.end());
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';
      const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)r.text+='"';
      for(char c:value){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>kMaxOutput)return false;
    }return true;
  };
  if(!append(header))return fail("limit");
  for(const auto* rows:{&ra,&rb}){
    const char side=rows==&ra?'A':'B';const auto& names=rows->front();
    std::vector<size_t> map;
    for(const auto& h:columns)map.push_back(std::find(names.begin(),names.end(),h)-names.begin());
    for(size_t i=1;i<rows->size();++i){
      TableRow out={std::string(1,side),std::to_string(i+1)};
      for(size_t c:map){
        if(c==names.size()){out.emplace_back();++r.missing_cells;}
        else out.push_back((*rows)[i][c]);
      }
      if(!append(out))return fail("limit",side,i+1);
    }
  }
  return r;
}

// Independent pasted tables, with explicit source boundaries and format.
// No delimiter guessing, source file access, collapsing duplicate records,
// or reusing an already-stacked table's provenance as source data.
struct ManyStackInput {std::string_view text;bool csv=false;};
struct ManyStackSource {
  size_t rows=0,missing_cells=0;
  TableRow absent_columns;
};
struct ManyStackResult {
  std::string text,error;
  size_t error_source=0,error_row=0,rows=0,cols=0,missing_cells=0;
  std::vector<ManyStackSource> sources;
  bool formula_like=false;
};
inline ManyStackResult StackManyTables(std::span<const ManyStackInput> input,bool allow_union){
  constexpr size_t kMaxOutput=524288,kMaxCells=131072,kMaxCols=256,kMaxInput=1048576;
  auto fail=[](std::string error,size_t source=0,size_t row=0){
    ManyStackResult r;r.error=std::move(error);r.error_source=source;r.error_row=row;return r;
  };
  if(input.size()<2||input.size()>8)return fail("count");
  size_t bytes=0;
  std::vector<ParsedTable> parsed;
  TableRow columns;
  ManyStackResult r;r.sources.resize(input.size());
  for(size_t s=0;s<input.size();++s){
    if(input[s].text.size()>kMaxInput-bytes)return fail("limit",s+1);
    bytes+=input[s].text.size();
    auto p=ParseTable(input[s].text,input[s].csv?',':'\t');
    if(!p.error.empty())return fail(p.error,s+1);
    const auto& header=p.rows.front();
    std::set<std::string> seen;
    for(const auto& h:header){
      if(h.find_first_not_of(" \t\r\n")==h.npos||!seen.insert(h).second)return fail("header",s+1,1);
      if(std::find(columns.begin(),columns.end(),h)==columns.end())columns.push_back(h);
    }
    for(size_t i=1;i<p.rows.size();++i)if(p.rows[i].size()!=header.size())return fail("rectangle",s+1,i+1);
    r.sources[s].rows=p.rows.size()-1;r.rows+=r.sources[s].rows;
    parsed.push_back(std::move(p));
  }
  if(!r.rows)return fail("empty");
  r.cols=columns.size()+2;
  if(r.cols>kMaxCols||(r.rows+1)>kMaxCells/r.cols)return fail("limit");
  bool schema_diff=false;
  std::vector<std::vector<size_t>> mappings;
  for(size_t s=0;s<parsed.size();++s){
    const auto& header=parsed[s].rows.front();std::vector<size_t> map;
    for(const auto& name:columns){
      auto it=std::find(header.begin(),header.end(),name);
      if(it==header.end()){r.sources[s].absent_columns.push_back(name);schema_diff=true;}
      map.push_back(it-header.begin());
    }
    r.sources[s].missing_cells=r.sources[s].absent_columns.size()*r.sources[s].rows;
    r.missing_cells+=r.sources[s].missing_cells;
    mappings.push_back(std::move(map));
  }
  if(schema_diff&&!allow_union){r.error="schema";return r;}
  auto unique_heading=[&](std::string base){
    std::string heading=base;
    for(size_t i=2;std::find(columns.begin(),columns.end(),heading)!=columns.end();++i)heading=base+"_"+std::to_string(i);
    return heading;
  };
  TableRow heading={unique_heading("入力元"),unique_heading("元レコード")};
  heading.insert(heading.end(),columns.begin(),columns.end());
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=std::string_view::npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)r.text+='"';
      for(char c:value){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>kMaxOutput)return false;
    }return true;
  };
  if(!append(heading))return fail("limit");
  for(size_t s=0;s<parsed.size();++s){
    const auto& rows=parsed[s].rows;
    for(size_t i=1;i<rows.size();++i){
      TableRow out={std::string(1,static_cast<char>('A'+s)),std::to_string(i+1)};
      for(size_t c:mappings[s])out.push_back(c==rows.front().size()?"":rows[i][c]);
      if(!append(out))return fail("limit",s+1,i+1);
    }
  }
  return r;
}

// Exact presence/count matrix across independent pasted exports. Blank
// keys never match and remain separately traceable by source and row.
// Column order and schema beyond the explicit key do not affect identity.
struct ManyCoverageResult{
  std::string text,error,summary_text,pattern_text,issue_text;
  size_t error_source=0,error_row=0,keys=0,all=0,partial=0,duplicates=0,blank=0,issues=0;
  bool issue_limit=false;
  size_t value_equal=0,value_changed=0,value_held=0,value_within=0;
  bool formula_like=false;
};
struct ManyNumericRange {std::string low,high,span;bool equal=false,within=false;};
inline bool ManyNumericToleranceValid(std::string_view tolerance);
inline std::optional<ManyNumericRange> ManyNumericRangeFor(const TableRow& raw,std::string_view tolerance);
inline ManyCoverageResult CoverManyTables(std::span<const ManyStackInput> inputs,const TableRow& keys,const TableRow& values={},const TableRow& numeric={},std::string_view tolerance="0"){
  constexpr size_t kMaxInput=1048576,kMaxOutput=524288,kMaxRows=16384;
  auto fail=[](std::string error,size_t s=0,size_t row=0){
    ManyCoverageResult r;r.error=std::move(error);r.error_source=s;r.error_row=row;return r;
  };
  if(inputs.size()<2||inputs.size()>8)return fail("count");
  std::set<std::string> keyset;
  if(keys.empty()||keys.size()>8)return fail("keys");
  for(auto& k:keys)if(k.find_first_not_of(" \t\r\n")==k.npos||!keyset.insert(k).second)return fail("keys");
  std::set<std::string> value_set;
  if(values.size()>8)return fail("value_fields");
  for(const auto& v:values)if(v.find_first_not_of(" \t\r\n")==v.npos||keyset.count(v)||!value_set.insert(v).second)return fail("value_fields");
  std::set<std::string> numeric_set;
  if(numeric.size()>8)return fail("numeric_fields");
  for(const auto& v:numeric)if(!value_set.count(v)||!numeric_set.insert(v).second)return fail("numeric_fields");
  if(!numeric.empty()&&!ManyNumericToleranceValid(tolerance))return fail("numeric_tolerance");
  struct Item {TableRow key;std::array<std::vector<size_t>,8> rows;std::array<TableRow,8> first_values;bool blank=false;};
  std::vector<Item> items;std::map<TableRow,size_t> index;
  size_t bytes=0,rows=0;
  for(size_t s=0;s<inputs.size();++s){
    if(inputs[s].text.size()>kMaxInput-bytes)return fail("limit",s+1);
    bytes+=inputs[s].text.size();
    auto p=ParseTable(inputs[s].text,inputs[s].csv?',':'\t');
    if(!p.error.empty())return fail(p.error,s+1);
    const auto& header=p.rows.front();
    std::map<std::string,size_t> headings;
    for(size_t j=0;j<header.size();++j)if(header[j].find_first_not_of(" \t\r\n")==header[j].npos||!headings.emplace(header[j],j).second)return fail("header",s+1,1);
    std::vector<size_t> columns;
    for(auto& k:keys){auto found=headings.find(k);if(found==headings.end())return fail("missing_key",s+1,1);columns.push_back(found->second);}
    std::vector<size_t> value_cols;
    for(const auto& v:values){auto found=headings.find(v);if(found==headings.end())return fail("missing_value",s+1,1);value_cols.push_back(found->second);}
    for(size_t j=1;j<p.rows.size();++j){
      if(p.rows[j].size()!=header.size())return fail("rectangle",s+1,j+1);
      if(++rows>kMaxRows)return fail("limit",s+1,j+1);
      TableRow key;bool blank=false;
      for(size_t c:columns){const auto& v=p.rows[j][c];key.push_back(v);blank|=v.find_first_not_of(" \t\r\n")==v.npos;}
      size_t pos=items.size();
      if(!blank){auto [it,fresh]=index.emplace(key,pos);pos=it->second;}
      if(pos==items.size()){Item item;item.key=std::move(key);item.blank=blank;items.push_back(std::move(item));}
      if(items[pos].rows[s].empty())for(size_t c:value_cols)items[pos].first_values[s].push_back(p.rows[j][c]);
      items[pos].rows[s].push_back(j+1);
    }
  }
  if(!rows)return fail("empty");
  ManyCoverageResult r;r.keys=index.size();
  struct SourceCounts {size_t records=0,present=0,unique=0,duplicate_keys=0,duplicate_records=0,blank=0;};
  std::array<SourceCounts,8> summary{};
  std::array<size_t,256> patterns{},pattern_duplicates{};
  std::set<std::string> used=keyset;
  auto heading=[&](std::string base){std::string h=base;for(size_t i=2;!used.insert(h).second;++i)h=base+"_"+std::to_string(i);return h;};
  TableRow header=keys;header.push_back(heading("照合状態"));
  for(size_t s=0;s<inputs.size();++s){std::string name="表";name+=static_cast<char>('A'+s);header.push_back(heading(name+"件数"));header.push_back(heading(name+"元レコード"));}
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';const auto& v=row[j];const auto q=v.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=v.npos&&std::string_view("=+-@").find(v[q])!=std::string_view::npos;
      bool quote=v.find_first_of("\t\r\n\"")!=v.npos;if(quote)target+='"';
      for(char ch:v){if(ch=='"')target+='"';target+=ch;if(target.size()>kMaxOutput)return false;}
      if(quote)target+='"';
    }return target.size()<=kMaxOutput;
  };
  if(!values.empty()){
    header.push_back(heading("値照合"));header.push_back(heading("差分列"));
    for(size_t s=0;s<inputs.size();++s){std::string name="表";name+=static_cast<char>('A'+s);for(const auto& v:values)header.push_back(heading(name+"："+v));}
    for(const auto& v:numeric){header.push_back(heading(v+"：最小"));header.push_back(heading(v+"：最大"));header.push_back(heading(v+"：最大差"));}
  }
  if(!append(r.text,header))return fail("limit");
  TableRow issue_header=header;
  issue_header.push_back(heading("要確認理由"));
  issue_header.push_back(heading("未出現表"));
  issue_header.push_back(heading("重複表"));
  issue_header.push_back(heading("空欄キーの表"));
  if(!append(r.issue_text,issue_header)){r.issue_limit=true;r.issue_text.clear();}
  const unsigned full=(1u<<inputs.size())-1;
  auto sources=[&](unsigned mask){std::string out;for(size_t s=0;s<inputs.size();++s)if(mask&(1u<<s)){if(!out.empty())out+="・";out+="表";out+=static_cast<char>('A'+s);}return out.empty()?std::string("なし"):out;};
  for(const auto& item:items){
    TableRow out=item.key;size_t present=0;bool dup=false;unsigned mask=0,duplicate_mask=0,blank_mask=0;
    for(size_t s=0;s<inputs.size();++s){
      const auto count=item.rows[s].size();auto& a=summary[s];a.records+=count;
      if(item.blank){a.blank+=count;if(count)blank_mask|=1u<<s;continue;}
      if(count){
        ++present;mask|=1u<<s;++a.present;
        if(count==1)++a.unique;
        else{dup=true;duplicate_mask|=1u<<s;++a.duplicate_keys;a.duplicate_records+=count;}
      }
    }
    if(!item.blank){++patterns[mask];if(dup)++pattern_duplicates[mask];}
    if(item.blank){++r.blank;out.push_back("キー空欄");}
    else{if(present==inputs.size()){++r.all;out.push_back("全表");}else{++r.partial;out.push_back("一部");}
      if(dup){++r.duplicates;out.back()+="・重複";}}
    for(size_t s=0;s<inputs.size();++s){
      const auto& list=item.rows[s];
      out.push_back(item.blank&&list.empty()?"":std::to_string(list.size()));
      std::string refs;for(auto j:list){if(!refs.empty())refs+=",";refs+=std::to_string(j);}out.push_back(std::move(refs));
    }
    std::string value_issue;
    if(!values.empty()){
      std::string status,diff;
      std::map<std::string,ManyNumericRange> ranges;
      if(item.blank){status="保留：キー空欄";++r.value_held;}
      else if(dup){status="保留：重複";++r.value_held;}
      else if(present!=inputs.size()){status="保留：一部未出現";++r.value_held;}
      else{
        bool missing=false;
        for(size_t s=0;s<inputs.size();++s)
          for(const auto& v:item.first_values[s])missing|=v.find_first_not_of(" \t\r\n")==v.npos;
        if(missing){status="保留：値空欄";++r.value_held;}
        else{
          bool invalid=false,within=false;
          for(size_t col=0;col<values.size();++col){
            const auto& v=item.first_values[0][col];bool changed=false;
            if(numeric_set.count(values[col])){
              TableRow raw;for(size_t s=0;s<inputs.size();++s)raw.push_back(item.first_values[s][col]);
              auto range=ManyNumericRangeFor(raw,tolerance);
              if(!range){invalid=true;break;}
              changed=!range->within;within|=!range->equal&&range->within;
              ranges.emplace(values[col],std::move(*range));
            }else for(size_t s=1;s<inputs.size();++s)changed|=item.first_values[s][col]!=v;
            if(changed){if(!diff.empty())diff+=", ";diff+=values[col];}
          }
          if(invalid){status="保留：数値不正";diff.clear();ranges.clear();++r.value_held;}
          else if(!diff.empty()){status="差分";++r.value_changed;}
          else if(within){status="許容範囲内";++r.value_within;}
          else{status="一致";++r.value_equal;}
        }
      }
      if(!item.blank&&!dup&&present==inputs.size()&&status!="一致"&&status!="許容範囲内")value_issue=status;
      out.push_back(std::move(status));out.push_back(std::move(diff));
      for(size_t s=0;s<inputs.size();++s)for(size_t col=0;col<values.size();++col)
        out.push_back(item.rows[s].size()==1?item.first_values[s][col]:"");
      for(const auto& v:numeric){const auto it=ranges.find(v);if(it==ranges.end())out.insert(out.end(),3,"");else{out.push_back(it->second.low);out.push_back(it->second.high);out.push_back(it->second.span);}}
    }
    if(!append(r.text,out))return fail("limit");
    // The action list is a lossless subset of the detail (same columns
    // and record references), not a guessed merged inventory.
    std::string reason;
    if(item.blank)reason="キー空欄";
    else{
      if(mask!=full)reason="未出現";
      if(dup){if(!reason.empty())reason+="・";reason+="重複";}
      if(!value_issue.empty())reason=value_issue;
    }
    if(!reason.empty()){
      ++r.issues;out.push_back(reason);
      out.push_back(item.blank?"":sources(full^mask));
      out.push_back(item.blank?"":sources(duplicate_mask));
      out.push_back(item.blank?sources(blank_mask):"");
      if(!r.issue_limit&&!append(r.issue_text,out)){r.issue_limit=true;r.issue_text.clear();}
    }
  }
  // Aggregate distinct nonblank keys. Blank keys have no identity, and
  // duplicate records are not silently reduced to one row.
  r.summary_text="表\t元レコード数\t出現キー数\t一意キー数\t未出現キー数\t重複キー数\t重複キーの元レコード数\tキー空欄行数";
  for(size_t s=0;s<inputs.size();++s){
    const auto& a=summary[s];r.summary_text+="\n表";r.summary_text+=static_cast<char>('A'+s);
    for(auto n:{a.records,a.present,a.unique,r.keys-a.present,a.duplicate_keys,a.duplicate_records,a.blank})
      r.summary_text+='\t'+std::to_string(n);
  }
  r.pattern_text="出現する表\t未出現の表\tキー数\t重複を含むキー数";
  for(unsigned mask=1;mask<=full;++mask)if(patterns[mask]){
    r.pattern_text+='\n'+sources(mask)+'\t'+sources(full^mask)+'\t'+std::to_string(patterns[mask])+'\t'+std::to_string(pattern_duplicates[mask]);
  }
  return r;
}

// Map an exported inventory to a repeatable report schema by exact column
// names, not changing numbers/row order. Only explicitly optional columns
// may be absent; audit separates absent columns from present empty cells.
struct TableSchemaResult {
  std::string text,audit,error;
  size_t rows=0,cols=0,unused=0,missing_columns=0,missing_cells=0,error_row=0;
  char error_input='-';
  bool formula_like=false;
};
inline bool ValidSchemaColumn(std::string_view name) {
  return !name.empty()&&name.size()<=512&&
    name.find_first_not_of(" \t\r\n")!=name.npos&&name.find_first_of("\t\r\n")==name.npos;
}
// Produce an editable mapping starter, with headings only. Never copy any
// source data cells into the recipe or overwrite an existing mapping.
inline TableSchemaResult SchemaTemplateFromTable(std::string_view input,bool csv,bool positional=false) {
  auto fail=[](std::string why,size_t row=0){TableSchemaResult r;r.error=std::move(why);r.error_input='A';r.error_row=row;return r;};
  const auto src=ParseTable(input,csv?',':'\t');
  if(!src.error.empty())return fail(src.error);
  const auto& heads=src.rows.front();
  std::set<std::string> names;
  if(heads.size()>256)return fail("limit",1);
  if(!positional)for(const auto& name:heads)if(!ValidSchemaColumn(name)||!names.insert(name).second)return fail("source_header",1);
  for(size_t i=1;i<src.rows.size();++i)if(src.rows[i].size()!=heads.size())return fail("rectangle",i+1);
  TableSchemaResult r;r.rows=src.rows.size()-1;r.cols=heads.size();
  r.text="出力列名\t種別\t元列名または固定値";
  auto encode=[](const std::string& value){
    if(value.find_first_of("\t\r\n\"")==value.npos)return value;
    std::string cell="\"";for(char c:value){if(c=='"')cell+='"';cell+=c;}cell+='"';return cell;
  };
  for(size_t i=0;i<heads.size();++i){
    const auto& name=heads[i];
    const std::string value=positional?std::to_string(i+1)+"|"+name:name;
    if(positional)r.text+="\n列"+std::to_string(i+1)+"\t列番号\t"+encode(value);
    else {const auto cell=encode(name);r.text+="\n"+cell+"\t列\t"+cell;}
    if(r.text.size()>262144)return fail("limit");
    const auto q=name.find_first_not_of(" \t\r\n");
    r.formula_like|=q!=name.npos&&std::string_view("=+-@").find(name[q])!=name.npos;
  }
  return r;
}
inline TableSchemaResult StandardizeTable(std::string_view input,
    std::string_view mapping,bool csv) {
  constexpr size_t kMaxOutput=524288,kMaxCells=65536;
  auto fail=[](std::string why,char side='-',size_t row=0){
    TableSchemaResult r;r.error=std::move(why);r.error_input=side;r.error_row=row;return r;};
  const auto src=ParseTable(input,csv?',':'\t'), rules=ParseTable(mapping,'\t');
  if(!src.error.empty())return fail(src.error,'A');
  if(!rules.error.empty())return fail(rules.error,'M');
  const auto& heads=src.rows.front();
  // Explicit positional recipes are a separate reviewed mode: every
  // sourced output must name the one-based column AND exact current header.
  // Never silently reinterpret a name-based recipe with duplicate headings.
  bool has_position=false,has_named=false;
  for(size_t i=1;i<rules.rows.size();++i)if(rules.rows[i].size()==3){
    const auto& mode=rules.rows[i][1];
    has_position|=mode=="列番号";
    has_named|=mode=="列"||mode=="任意列"||mode=="候補列"||mode=="任意候補列";
  }
  const bool reviewed_position_only=has_position&&!has_named;
  std::map<std::string,size_t> index;
  for(size_t i=0;i<heads.size();++i){
    if(reviewed_position_only)continue;
    if(!ValidSchemaColumn(heads[i])||!index.emplace(heads[i],i).second)return fail("source_header",'A',1);
  }
  for(size_t i=1;i<src.rows.size();++i)
    if(src.rows[i].size()!=heads.size())return fail("rectangle",'A',i+1);
  if(rules.rows.front()!=TableRow{"出力列名","種別","元列名または固定値"})
    return fail("mapping_header",'M',1);
  if(rules.rows.size()<2||rules.rows.size()>257)return fail("mapping_count",'M');
  TableSchemaResult r;r.rows=src.rows.size()-1;r.cols=rules.rows.size()-1;
  if(src.rows.size()>kMaxCells/r.cols)return fail("limit");
  struct Rule{std::string name,mode,value;size_t source;};
  std::vector<Rule> plan;
  std::set<std::string> outputs;std::set<size_t> used;
  for(size_t i=1;i<rules.rows.size();++i){
    const auto& row=rules.rows[i];
    if(row.size()!=3||!ValidSchemaColumn(row[0])||!outputs.insert(row[0]).second)
      return fail("mapping_row",'M',i+1);
    Rule rule{row[0],row[1],row[2],heads.size()};
    if(rule.mode=="列番号"){
      // First | separates the positive decimal column number from the
      // exact heading. Blank, quotes, tabs, newlines and later | are data.
      const size_t sep=rule.value.find('|');
      if(sep==std::string::npos||sep==0)return fail("position_rule",'M',i+1);
      const std::string_view raw(rule.value.data(),sep);
      if(raw.find_first_not_of("0123456789")!=raw.npos||raw.front()=='0')return fail("position_rule",'M',i+1);
      const auto col=LookupColumns(raw,heads.size(),1);
      if(!col)return fail("position_rule",'M',i+1);
      rule.source=col->front();
      if(heads[rule.source]!=rule.value.substr(sep+1))return fail("position_header",'M',i+1);
      used.insert(rule.source);
    }else if(rule.mode=="列"||rule.mode=="任意列"){
      if(!ValidSchemaColumn(rule.value))return fail("source_name",'M',i+1);
      const auto it=index.find(rule.value);
      if(it==index.end()){
        if(rule.mode=="列")return fail("missing_required",'M',i+1);
        ++r.missing_columns;r.missing_cells+=r.rows;
      }else{rule.source=it->second;used.insert(rule.source);}
    }else if(rule.mode=="候補列"||rule.mode=="任意候補列"){
      // Alternatives are explicit, case-sensitive headings. Do not choose
      // the first when two headings coexist (even if their values agree).
      std::set<std::string> aliases;size_t begin=0;
      while(true){
        const auto end=rule.value.find('|',begin);
        const auto name=rule.value.substr(begin,end==rule.value.npos?rule.value.size()-begin:end-begin);
        if(!ValidSchemaColumn(name)||!aliases.insert(name).second||aliases.size()>8)
          return fail("alias_names",'M',i+1);
        const auto it=index.find(name);
        if(it!=index.end()){
          if(rule.source<heads.size())return fail("ambiguous_alias",'M',i+1);
          rule.source=it->second;
        }
        if(end==rule.value.npos)break;
        begin=end+1;
      }
      if(rule.source==heads.size()){
        if(rule.mode=="候補列")return fail("missing_required",'M',i+1);
        ++r.missing_columns;r.missing_cells+=r.rows;
      }else used.insert(rule.source);
    }else if(rule.mode=="空欄"){
      if(!rule.value.empty())return fail("blank_value",'M',i+1);
    }else if(rule.mode!="固定")return fail("mode",'M',i+1);
    plan.push_back(std::move(rule));
  }
  auto append=[&](std::string& dest,const TableRow& row){
    if(!dest.empty())dest+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)dest+='\t';
      const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos||(row.size()==1&&value.empty());
      if(quote)dest+='"';
      for(char c:value){if(c=='"')dest+='"';dest+=c;if(dest.size()>kMaxOutput)return false;}
      if(quote)dest+='"';
      if(dest.size()>kMaxOutput)return false;
    }return true;
  };
  TableRow out_heads;for(const auto& rule:plan)out_heads.push_back(rule.name);
  if(!append(r.text,out_heads)||!append(r.audit,{"出力列名","種別","元列名または固定値","状態","元列番号","既存空欄数","明示補完セル数"}))return fail("limit");
  std::vector<size_t> empty(plan.size());
  for(size_t i=1;i<src.rows.size();++i){
    TableRow row;
    for(size_t j=0;j<plan.size();++j){
      const auto& rule=plan[j];
      if(rule.source<heads.size()){row.push_back(src.rows[i][rule.source]);if(row.back().empty())++empty[j];}
      else row.push_back(rule.mode=="固定"?rule.value:"");
    }
    if(!append(r.text,row))return fail("limit",'A',i+1);
  }
  for(size_t j=0;j<plan.size();++j){
    const auto& q=plan[j];const bool found=q.source<heads.size();
    const bool alternative=q.mode=="候補列"||q.mode=="任意候補列";
    const std::string status=found?(q.mode=="列番号"?"確認済み列番号: "+heads[q.source]:alternative?"採用元列: "+heads[q.source]:"元列あり"):
      (q.mode=="任意列"||q.mode=="任意候補列")?"元列なし・空欄":q.mode=="固定"?"固定値":"明示空欄";
    if(!append(r.audit,{q.name,q.mode,q.value,status,found?std::to_string(q.source+1):"",found?std::to_string(empty[j]):"",found?"0":std::to_string(r.rows)}))return fail("limit");
  }
  for(size_t i=0;i<heads.size();++i)if(!used.contains(i)){
    ++r.unused;
    if(!append(r.audit,{"","",heads[i],"未使用元列",std::to_string(i+1),"",""}))return fail("limit");
  }
  return r;
}

inline TableLookupResult LookupTable(std::string_view a,std::string_view b,
                                     const TableLookupOptions& o) {
  TableLookupResult r;
  auto fail=[](std::string why,size_t row=0){
    TableLookupResult f;f.error=std::move(why);f.error_row=row;return f;};
  const auto x=ParseTable(a,o.csv_a?',':'\t'),y=ParseTable(b,o.csv_b?',':'\t');
  if(!x.error.empty())return fail("A:"+x.error);
  if(!y.error.empty())return fail("B:"+y.error);
  const size_t wa=x.rows.front().size(),wb=y.rows.front().size(),start=o.header?1:0;
  for(size_t i=0;i<x.rows.size();++i)if(x.rows[i].size()!=wa)return fail("A:rectangle",i+1);
  for(size_t i=0;i<y.rows.size();++i)if(y.rows[i].size()!=wb)return fail("B:rectangle",i+1);
  const auto ka=LookupColumns(o.keys_a,wa,8),kb=LookupColumns(o.keys_b,wb,8),
      cb=LookupColumns(o.columns_b,wb,64);
  if(!ka||!kb||ka->size()!=kb->size())return fail("keys");
  if(!cb)return fail("columns");
  if(wa+cb->size()+1>256)return fail("width");
  if(x.rows.size()==start)return fail("A:empty");
  // Vector keys prevent accidental collisions from concatenating delimiters.
  auto key=[](const TableRow& row,const std::vector<size_t>& cols)
      ->std::optional<TableRow>{
    TableRow k;
    for(size_t j:cols){
      const auto& v=row[j];
      if(v.find_first_not_of(" \t\r\n")==v.npos)return std::nullopt;
      k.push_back(v);
    }
    return k;
  };
  std::map<TableRow,std::vector<size_t>> index;
  for(size_t i=start;i<y.rows.size();++i){
    auto k=key(y.rows[i],*kb);
    if(!k){++r.master_blank;continue;}
    index[*k].push_back(i);
  }
  for(const auto& [k,ids]:index)if(ids.size()>1)r.master_duplicate_rows+=ids.size();
  constexpr size_t kMaxOutput=1048576;
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';
      const auto& v=row[j];const auto pos=v.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=v.npos&&std::string_view("=+-@").find(v[pos])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)r.text+='"';
      for(char c:v){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>kMaxOutput)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>kMaxOutput)return false;
    }
    return true;
  };
  if(o.header){
    TableRow h=x.rows.front();
    for(auto c:*cb)h.push_back("B:"+y.rows.front()[c]);
    h.push_back("照合結果");
    if(!append(h))return fail("limit");
  }
  for(size_t i=start;i<x.rows.size();++i){
    TableRow row=x.rows[i];auto k=key(row,*ka);std::string status;
    const auto it=k?index.find(*k):index.end();
    if(!k){status="空白キー";++r.blank;}
    else if(it==index.end()){status="未一致";++r.not_found;}
    else if(it->second.size()!=1){status="B重複";++r.ambiguous;}
    else{status="一致";++r.matched;}
    if(status=="一致"){
      for(size_t c:*cb)row.push_back(y.rows[it->second.front()][c]);
    }else row.resize(row.size()+cb->size());
    row.push_back(std::move(status));
    if(!append(row))return fail("limit");
    ++r.rows;
  }
  return r;
}

// Reconcile two lists of composite keys. Unlike directional enrichment this
// audits both sides. Duplicate keys are never reported as "missing"; one
// review row represents the key with exact multiplicities and source lines.
struct TableReconcileResult {
  std::string text,error;
  size_t a_rows=0,b_rows=0,a_only=0,b_only=0,shared=0,ambiguous=0,
      blank_a=0,blank_b=0,error_row=0;
  bool formula_like=false;
};
inline TableReconcileResult ReconcileTable(std::string_view a,std::string_view b,
                                          const TableLookupOptions& o) {
  auto fail=[](std::string why,size_t row=0){
    TableReconcileResult f;f.error=std::move(why);f.error_row=row;return f;
  };
  TableReconcileResult r;
  const auto x=ParseTable(a,o.csv_a?',':'\t'),y=ParseTable(b,o.csv_b?',':'\t');
  if(!x.error.empty())return fail("A:"+x.error);
  if(!y.error.empty())return fail("B:"+y.error);
  const size_t wa=x.rows.front().size(),wb=y.rows.front().size(),start=o.header?1:0;
  for(size_t i=0;i<x.rows.size();++i)if(x.rows[i].size()!=wa)return fail("A:rectangle",i+1);
  for(size_t i=0;i<y.rows.size();++i)if(y.rows[i].size()!=wb)return fail("B:rectangle",i+1);
  const auto ka=LookupColumns(o.keys_a,wa,8),kb=LookupColumns(o.keys_b,wb,8);
  if(!ka||!kb||ka->size()!=kb->size())return fail("keys");
  struct Record {TableRow key;std::array<std::vector<size_t>,2> lines;};
  std::vector<Record> records,blanks;
  std::map<TableRow,size_t> by_key;
  auto add=[&](const ParsedTable& p,const std::vector<size_t>& cols,size_t side){
    for(size_t i=start;i<p.rows.size();++i){
      TableRow key;bool blank=false;
      for(auto j:cols){const auto& v=p.rows[i][j];key.push_back(v);blank|=v.find_first_not_of(" \t\r\n")==v.npos;}
      if(blank){
        Record rec{std::move(key),{}};rec.lines[side].push_back(i+1);blanks.push_back(std::move(rec));
        if(side==0)++r.blank_a;else ++r.blank_b;
      }else{
        const auto [it,added]=by_key.emplace(key,records.size());
        if(added)records.push_back({std::move(key),{}});
        records[it->second].lines[side].push_back(i+1);
      }
    }
  };
  r.a_rows=x.rows.size()-start;r.b_rows=y.rows.size()-start;
  add(x,*ka,0);add(y,*kb,1);
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';
      const auto& v=row[j];const auto pos=v.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=v.npos&&std::string_view("=+-@").find(v[pos])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)r.text+='"';
      for(char c:v){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>1048576)return false;}
      if(quote)r.text+='"';
      if(r.text.size()>1048576)return false;
    }
    return true;
  };
  auto lines=[](const std::vector<size_t>& ids){
    std::string out;for(auto i:ids){if(!out.empty())out+=',';out+=std::to_string(i);}return out;
  };
  TableRow header={"区分"};
  for(size_t j=0;j<ka->size();++j)header.push_back("キー"+std::to_string(j+1));
  header.insert(header.end(),{"A件数","B件数","A入力行","B入力行"});
  if(!append(header))return fail("limit");
  auto append_record=[&](const Record& rec,std::string label){
    TableRow row={std::move(label)};row.insert(row.end(),rec.key.begin(),rec.key.end());
    row.push_back(std::to_string(rec.lines[0].size()));row.push_back(std::to_string(rec.lines[1].size()));
    row.push_back(lines(rec.lines[0]));row.push_back(lines(rec.lines[1]));
    return append(row);
  };
  // A first-seen order followed by B-only keys, no sorting or coercion.
  for(const auto& rec:records){
    if(rec.lines[0].size()>1||rec.lines[1].size()>1){
      ++r.ambiguous;if(!append_record(rec,"重複キー・要確認"))return fail("limit");
    }else if(rec.lines[0].empty()){
      ++r.b_only;if(!append_record(rec,"Bのみ"))return fail("limit");
    }else if(rec.lines[1].empty()){
      ++r.a_only;if(!append_record(rec,"Aのみ"))return fail("limit");
    }else ++r.shared;
  }
  for(const auto& rec:blanks)
    if(!append_record(rec,rec.lines[0].empty()?"B空白キー":"A空白キー"))return fail("limit");
  return r;
}

// Compare explicitly selected many-to-many relationship tuples, not unique
// entities. Repeated exact tuples remain one observed relation with counts
// and source record IDs. A-only/B-only describe the supplied tables only.
struct RelationDiffOptions {
  bool csv_a=false,csv_b=false,header=true;
  std::string group_a="1",group_b="1",member_a="2",member_b="2";
};
struct RelationDiffResult {
  std::string differences,all,summary,error;
  size_t a_rows=0,b_rows=0,groups=0,relations=0,shared=0,a_only=0,b_only=0,
      duplicate_relations=0,duplicate_a=0,duplicate_b=0,blank_a=0,blank_b=0,
      ungrouped_a=0,ungrouped_b=0,error_row=0;
  bool formula_like=false;
};
inline RelationDiffResult CompareRelations(std::string_view a,std::string_view b,
                                           const RelationDiffOptions& o) {
  auto fail=[](std::string why,size_t row=0) {
    RelationDiffResult f;f.error=std::move(why);f.error_row=row;return f;
  };
  RelationDiffResult r;
  const auto x=ParseTable(a,o.csv_a?',':'\t'),y=ParseTable(b,o.csv_b?',':'\t');
  if(!x.error.empty())return fail("A:"+x.error);
  if(!y.error.empty())return fail("B:"+y.error);
  const size_t wa=x.rows.front().size(),wb=y.rows.front().size(),first=o.header?1:0;
  for(size_t i=0;i<x.rows.size();++i)if(x.rows[i].size()!=wa)return fail("A:rectangle",i+1);
  for(size_t i=0;i<y.rows.size();++i)if(y.rows[i].size()!=wb)return fail("B:rectangle",i+1);
  const auto ga=LookupColumns(o.group_a,wa,8),gb=LookupColumns(o.group_b,wb,8),
      ma=LookupColumns(o.member_a,wa,8),mb=LookupColumns(o.member_b,wb,8);
  if(!ga||!gb||!ma||!mb||ga->size()!=gb->size()||ma->size()!=mb->size())
    return fail("columns");
  auto disjoint=[](const auto& g,const auto& m){
    for(auto k:g)if(std::find(m.begin(),m.end(),k)!=m.end())return false;
    return true;
  };
  if(!disjoint(*ga,*ma)||!disjoint(*gb,*mb))return fail("columns");
  if(x.rows.size()==first&&y.rows.size()==first)return fail("empty");
  struct Counts {
    size_t shared=0,a_only=0,b_only=0,dup_a=0,dup_b=0,blank_a=0,blank_b=0;
  };
  struct Relation {
    TableRow group,member;std::array<std::vector<size_t>,2> refs;
    bool blank=false;
  };
  std::map<TableRow,Counts> groups;
  std::map<std::pair<TableRow,TableRow>,size_t> by_relation;
  std::vector<Relation> relations,blanks;
  auto component=[](const TableRow& row,const std::vector<size_t>& columns) {
    TableRow result;bool blank=false;
    for(size_t c:columns){const auto& v=row[c];result.push_back(v);blank|=v.find_first_not_of(" \t\r\n")==v.npos;}
    return std::pair{std::move(result),blank};
  };
  auto add=[&](const ParsedTable& p,const std::vector<size_t>& gc,const std::vector<size_t>& mc,size_t side){
    for(size_t i=first;i<p.rows.size();++i){
      auto [g,g_blank]=component(p.rows[i],gc);
      auto [m,m_blank]=component(p.rows[i],mc);
      if(g_blank||m_blank){
        Relation rel{g,m,{},true};rel.refs[side].push_back(i+1);blanks.push_back(std::move(rel));
        if(side==0)++r.blank_a;else ++r.blank_b;
        if(g_blank){if(side==0)++r.ungrouped_a;else ++r.ungrouped_b;}
        else {auto& c=groups[g];if(side==0)++c.blank_a;else ++c.blank_b;}
      } else {
        groups.try_emplace(g);
        const auto [it,inserted]=by_relation.emplace(std::pair{g,m},relations.size());
        if(inserted)relations.push_back({std::move(g),std::move(m),{},false});
        relations[it->second].refs[side].push_back(i+1);
      }
    }
  };
  r.a_rows=x.rows.size()-first;r.b_rows=y.rows.size()-first;
  add(x,*ga,*ma,0);add(y,*gb,*mb,1);
  r.relations=relations.size();r.groups=groups.size();
  auto append=[&](std::string& dest,const TableRow& row){
    if(!dest.empty())dest+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)dest+='\t';
      const auto& v=row[i];const auto pos=v.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=v.npos&&std::string_view("=+-@").find(v[pos])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)dest+='"';
      for(char c:v){if(c=='"')dest+='"';dest+=c;if(dest.size()>1048576)return false;}
      if(quote)dest+='"';
      if(dest.size()>1048576)return false;
    }
    return true;
  };
  auto ids=[](const std::vector<size_t>& rows){std::string s;for(auto i:rows){if(!s.empty())s+=',';s+=std::to_string(i);}return s;};
  TableRow h={"区分","重複"};
  for(size_t i=0;i<ga->size();++i)h.push_back("主体"+std::to_string(i+1));
  for(size_t i=0;i<ma->size();++i)h.push_back("関連値"+std::to_string(i+1));
  h.insert(h.end(),{"A件数","B件数","Aレコード","Bレコード"});
  if(!append(r.all,h)||!append(r.differences,h))return fail("limit");
  auto render=[&](const Relation& rec){
    const auto na=rec.refs[0].size(),nb=rec.refs[1].size();
    const bool dup=na>1||nb>1;
    const char* status=rec.blank?(na?"A空欄・要確認":"B空欄・要確認"):na&&nb?"共通":na?"Aのみ":"Bのみ";
    const char* d=na>1&&nb>1?"A/B重複":na>1?"A重複":nb>1?"B重複":"";
    if(!rec.blank){
      auto& c=groups[rec.group];
      if(na&&nb){++c.shared;++r.shared;}else if(na){++c.a_only;++r.a_only;}else{++c.b_only;++r.b_only;}
      if(dup)++r.duplicate_relations;
      if(na>1){c.dup_a+=na-1;r.duplicate_a+=na-1;}
      if(nb>1){c.dup_b+=nb-1;r.duplicate_b+=nb-1;}
    }
    TableRow row={status,d};
    row.insert(row.end(),rec.group.begin(),rec.group.end());row.insert(row.end(),rec.member.begin(),rec.member.end());
    row.insert(row.end(),{std::to_string(na),std::to_string(nb),ids(rec.refs[0]),ids(rec.refs[1])});
    return append(r.all,row)&&((!rec.blank&&na&&nb&&!dup)||append(r.differences,row));
  };
  for(const auto& rec:relations)if(!render(rec))return fail("limit");
  for(const auto& rec:blanks)if(!render(rec))return fail("limit");
  TableRow sh;
  for(size_t i=0;i<ga->size();++i)sh.push_back("主体"+std::to_string(i+1));
  sh.insert(sh.end(),{"A関連数","B関連数","共通","Aのみ","Bのみ","A余分な重複行","B余分な重複行","A空欄行","B空欄行","確認"});
  if(!append(r.summary,sh))return fail("limit");
  for(const auto& [g,c]:groups){
    TableRow row=g;
    const bool issue=c.dup_a||c.dup_b||c.blank_a||c.blank_b;
    row.insert(row.end(),{std::to_string(c.shared+c.a_only),std::to_string(c.shared+c.b_only),
      std::to_string(c.shared),std::to_string(c.a_only),std::to_string(c.b_only),
      std::to_string(c.dup_a),std::to_string(c.dup_b),std::to_string(c.blank_a),
      std::to_string(c.blank_b),issue?"空欄・重複を確認":c.a_only||c.b_only?"入力差あり":"入力上一致"});
    if(!append(r.summary,row))return fail("limit");
  }
  return r;
}

// Candidate-only comparison. Keys stay vectors, original components and
// source row IDs remain visible. Normalized equality never enriches rows,
// approves a merge, or selects among duplicate A/B records.
struct NormalizedKeyAuditResult {
  std::string text,error;
  size_t a_rows=0,b_rows=0,exact=0,candidates=0,ambiguous=0,a_only=0,b_only=0,
      blank_a=0,blank_b=0,error_row=0;
  bool formula_like=false;
};
inline NormalizedKeyAuditResult AuditNormalizedKeys(std::string_view a,
    std::string_view b,const TableLookupOptions& o,unsigned mask){
  auto fail=[](std::string why,size_t row=0){NormalizedKeyAuditResult f;f.error=std::move(why);f.error_row=row;return f;};
  if(mask==0||mask>7)return fail("normalize");
  const auto x=ParseTable(a,o.csv_a?',':'\t'),y=ParseTable(b,o.csv_b?',':'\t');
  if(!x.error.empty())return fail("A:"+x.error);
  if(!y.error.empty())return fail("B:"+y.error);
  const size_t wa=x.rows.front().size(),wb=y.rows.front().size(),start=o.header?1:0;
  for(size_t i=0;i<x.rows.size();++i)if(x.rows[i].size()!=wa)return fail("A:rectangle",i+1);
  for(size_t i=0;i<y.rows.size();++i)if(y.rows[i].size()!=wb)return fail("B:rectangle",i+1);
  const auto ka=LookupColumns(o.keys_a,wa,8),kb=LookupColumns(o.keys_b,wb,8);
  if(!ka||!kb||ka->size()!=kb->size())return fail("keys");
  struct Row{size_t side,line;TableRow original;};
  struct Group{TableRow key;std::array<std::vector<Row>,2> records;};
  std::vector<Group> groups;std::vector<std::pair<TableRow,Row>> blanks;
  std::map<TableRow,size_t> index;
  NormalizedKeyAuditResult r;r.a_rows=x.rows.size()-start;r.b_rows=y.rows.size()-start;
  auto add=[&](const ParsedTable& p,const std::vector<size_t>& cols,size_t side){
    for(size_t i=start;i<p.rows.size();++i){
      TableRow original,key;bool blank=false;
      for(size_t c:cols){
        const auto& v=p.rows[i][c];original.push_back(v);key.push_back(NormalizeColumnCell(v,mask));
        blank|=NormalizeColumnCell(key.back(),2).find_first_not_of(" \t\r\n")==std::string::npos;
      }
      Row row{side,i+1,std::move(original)};
      if(blank){blanks.emplace_back(std::move(key),std::move(row));if(side)++r.blank_b;else ++r.blank_a;continue;}
      auto [it,new_group]=index.emplace(key,groups.size());
      if(new_group)groups.push_back({std::move(key),{}});
      groups[it->second].records[side].push_back(std::move(row));
    }
  };
  add(x,*ka,0);add(y,*kb,1);
  auto append=[&](const TableRow& row){
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';const auto& v=row[j];const auto pos=v.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=v.npos&&std::string_view("=+-@").find(v[pos])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)r.text+='"';
      for(char c:v){if(c=='"')r.text+='"';r.text+=c;if(r.text.size()>1048576)return false;}
      if(quote)r.text+='"';if(r.text.size()>1048576)return false;
    }return true;
  };
  TableRow h={"候補組","区分","入力元","元レコード","A件数","B件数","相手元レコード"};
  auto column_pair=[&](size_t i){return "A"+std::to_string((*ka)[i]+1)+"/B"+std::to_string((*kb)[i]+1);};
  for(size_t i=0;i<ka->size();++i)h.push_back("元キー"+std::to_string(i+1)+"("+column_pair(i)+")");
  for(size_t i=0;i<ka->size();++i)h.push_back("加工キー"+std::to_string(i+1)+"("+column_pair(i)+")");
  h.push_back("相手と異なるキー（1対1のみ）");
  h.push_back("この行の加工内容");
  if(!append(h))return fail("limit");
  auto add_row=[&](const Row& rec,const TableRow& key,std::string id,std::string label,size_t a_count,size_t b_count,std::string counterpart,std::string difference){
    TableRow row={std::move(id),std::move(label),rec.side?"B":"A",std::to_string(rec.line),std::to_string(a_count),std::to_string(b_count),std::move(counterpart)};
    row.insert(row.end(),rec.original.begin(),rec.original.end());row.insert(row.end(),key.begin(),key.end());
    row.push_back(std::move(difference));
    // Explain only the actual per-cell transformations. Do not imply any
    // operation was required when it made no change, or infer a device owner.
    std::string operations;
    for(size_t j=0;j<rec.original.size();++j){
      std::string value=rec.original[j],steps;
      auto step=[&](unsigned bit,std::string_view name){
        if(!(mask&bit))return;
        auto next=NormalizeColumnCell(value,bit);
        if(next!=value){if(!steps.empty())steps+="・";steps+=name;value=std::move(next);}
      };
      step(2,"全半角");step(1,"前後空白");step(4,"大小文字");
      if(!steps.empty()){
        if(!operations.empty())operations+=" / ";
        operations+="キー"+std::to_string(j+1)+":"+steps;
      }
    }
    row.push_back(operations.empty()?"変更なし":operations);
    return append(row);
  };
  for(size_t i=0;i<groups.size();++i){
    const auto& g=groups[i];const size_t na=g.records[0].size(),nb=g.records[1].size();
    std::string label;
    if(na>1||nb>1){label="重複・表記衝突 要確認";++r.ambiguous;}
    else if(!nb){label="Aのみ";++r.a_only;}
    else if(!na){label="Bのみ";++r.b_only;}
    else if(g.records[0][0].original==g.records[1][0].original){label="完全一致";++r.exact;}
    else{label="表記ゆれ候補";++r.candidates;}
    std::string difference;
    if(na==1&&nb==1){
      for(size_t j=0;j<g.key.size();++j)if(g.records[0][0].original[j]!=g.records[1][0].original[j]){
        if(!difference.empty())difference+=" / ";
        difference+="キー"+std::to_string(j+1)+"("+column_pair(j)+")";
      }
      if(difference.empty())difference="なし";
    }
    for(size_t side=0;side<2;++side)for(const auto& rec:g.records[side]){
      const auto other=na==1&&nb==1?std::to_string(g.records[1-side][0].line):std::string{};
      if(!add_row(rec,g.key,std::to_string(i+1),label,na,nb,other,difference))return fail("limit");
    }
  }
  for(const auto& [key,rec]:blanks)
    if(!add_row(rec,key,"","空白キー",rec.side?0:1,rec.side?1:0,"",""))return fail("limit");
  return r;
}

// Explicit column projection, literal filtering and exact stable sorting.
enum class QueryFilter { kNone, kEqual, kContains, kNotEqual, kEmpty, kNotEmpty };
enum class QuerySort { kNone, kTextAsc, kTextDesc, kDecimalAsc, kDecimalDesc };
enum class QueryConditionMode { kNone, kEqual, kContains, kNotEqual, kEmpty,
  kNotEmpty, kDecimalGe, kDecimalLe, kDecimalGt, kDecimalLt };
struct TableQueryCondition {
  QueryConditionMode mode=QueryConditionMode::kNone;
  size_t col=1;
  std::string term;
};
struct TableQuerySortCriterion {
  QuerySort mode=QuerySort::kNone;
  size_t col=1;
};
struct TableQueryOptions {
  bool csv=false, header=true;
  std::string columns;
  QueryFilter filter=QueryFilter::kNone;
  size_t filter_col=1;
  std::string term;
  QuerySort sort=QuerySort::kNone;
  size_t sort_col=1;
  std::vector<TableQueryCondition> conditions;
  bool any_condition=false;  // false: AND; true: OR
  std::vector<TableQuerySortCriterion> additional_sort;  // up to 3, in priority order
};
struct TableQueryResult {
  std::string text,error,audit;
  size_t rows=0,input_rows=0,cols=0,error_row=0;
  bool formula_like=false,audit_formula_like=false,audit_limited=false;
  size_t error_condition=0,error_sort=0;
};
struct ExactDecimalSortKey {
  bool negative=false,blank=false;
  std::string_view whole,fraction;
};
inline std::optional<ExactDecimalSortKey> DecimalSortKey(std::string_view s) {
  if(s.empty())return ExactDecimalSortKey{false,true,{},{}};
  if(s.size()>128)return std::nullopt;
  bool negative=s.front()=='-';
  if(negative||s.front()=='+')s.remove_prefix(1);
  const size_t dot=s.find('.');
  auto whole=s.substr(0,dot),fraction=dot==std::string_view::npos?
      std::string_view{}:s.substr(dot+1);
  auto digits=[](std::string_view t) {
    return std::all_of(t.begin(),t.end(),[](char c){return c>='0'&&c<='9';});
  };
  if(whole.empty()||!digits(whole)||(dot!=std::string_view::npos&&
      (fraction.empty()||!digits(fraction))))return std::nullopt;
  while(!whole.empty()&&whole.front()=='0')whole.remove_prefix(1);
  while(!fraction.empty()&&fraction.back()=='0')fraction.remove_suffix(1);
  if(whole.empty()&&fraction.empty())negative=false;
  return ExactDecimalSortKey{negative,false,whole,fraction};
}
inline int CompareDecimalSortKey(const ExactDecimalSortKey& a,const ExactDecimalSortKey& b) {
  if(a.negative!=b.negative)return a.negative?-1:1;
  int cmp=0;
  if(a.whole.size()!=b.whole.size())cmp=a.whole.size()<b.whole.size()?-1:1;
  else if(a.whole!=b.whole)cmp=a.whole<b.whole?-1:1;
  else if(a.fraction!=b.fraction)cmp=a.fraction<b.fraction?-1:1;
  return a.negative?-cmp:cmp;
}
inline TableQueryResult QueryTable(std::string_view input,const TableQueryOptions& o) {
  TableQueryResult r;
  auto fail=[&](std::string error,size_t row=0){
    r.text.clear();r.audit.clear();r.rows=0;r.error=std::move(error);r.error_row=row;return r;
  };
  auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(std::move(parsed.error));
  const auto& table=parsed.rows;
  const size_t width=table.front().size(),first=o.header?1:0;
  r.input_rows=table.size()-first;
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  if(static_cast<int>(o.filter)<0||static_cast<int>(o.filter)>5||
     static_cast<int>(o.sort)<0||static_cast<int>(o.sort)>4)return fail("option");
  std::vector<size_t> columns;
  if(o.columns.empty()) {
    for(size_t i=0;i<width;++i)columns.push_back(i);
  }else{
    std::string_view rest=o.columns;
    for(;;){
      const auto comma=rest.find(',');auto part=rest.substr(0,comma);
      while(!part.empty()&&part.front()==' ')part.remove_prefix(1);
      while(!part.empty()&&part.back()==' ')part.remove_suffix(1);
      if(part.empty())return fail("columns");
      unsigned col=0;auto conv=std::from_chars(part.data(),part.data()+part.size(),col);
      if(conv.ec!=std::errc{}||conv.ptr!=part.data()+part.size()||col<1||col>width||
          std::find(columns.begin(),columns.end(),col-1)!=columns.end())return fail("columns");
      columns.push_back(col-1);
      if(comma==std::string_view::npos)break;
      rest.remove_prefix(comma+1);
    }
  }
  r.cols=columns.size();
  if(o.filter!=QueryFilter::kNone&&(o.filter_col<1||o.filter_col>width))return fail("filter_col");
  if(o.additional_sort.size()>3)return fail("sort_limit");
  std::vector<TableQuerySortCriterion> sorts={{o.sort,o.sort_col}};
  sorts.insert(sorts.end(),o.additional_sort.begin(),o.additional_sort.end());
  std::set<size_t> seen_sort_cols;
  std::array<bool,4> numeric_sort{};
  size_t active_sorts=0;
  for(size_t k=0;k<sorts.size();++k){
    const auto& sort=sorts[k];const int mode=static_cast<int>(sort.mode);
    if(mode<0||mode>4){r.error_sort=k+1;return fail("sort_mode");}
    if(mode==0)continue;
    if(sort.col<1||sort.col>width){r.error_sort=k+1;return fail("sort_col");}
    if(!seen_sort_cols.insert(sort.col).second){r.error_sort=k+1;return fail("sort_duplicate");}
    numeric_sort[k]=mode>=3;++active_sorts;
  }
  if(o.term.size()>4096)return fail("term");
  if(o.conditions.size()>4 ||
      (o.filter!=QueryFilter::kNone&&o.conditions.size()==4))return fail("condition_limit");
  std::vector<TableQueryCondition> conditions;
  if(o.filter!=QueryFilter::kNone)
    conditions.push_back({static_cast<QueryConditionMode>(o.filter),o.filter_col,o.term});
  for(const auto& c:o.conditions)conditions.push_back(c);
  std::vector<std::optional<ExactDecimalSortKey>> thresholds(conditions.size());
  size_t applicable=0;
  for(size_t k=0;k<conditions.size();++k){
    const auto& c=conditions[k];const int mode=static_cast<int>(c.mode);
    if(mode<0||mode>9){r.error_condition=k+1;return fail("condition_mode");}
    if(mode==0)continue;
    ++applicable;
    if(c.col<1||c.col>width){r.error_condition=k+1;return fail("filter_col");}
    if(c.term.size()>4096){r.error_condition=k+1;return fail("term");}
    if(mode>=6){
      auto key=DecimalSortKey(c.term);
      if(!key||key->blank){r.error_condition=k+1;return fail("condition_term");}
      thresholds[k]=*key;
    }
  }
  std::vector<size_t> rows;
  std::vector<std::array<ExactDecimalSortKey,4>> keys(table.size());
  // Each active criterion is evaluated exactly once, independently of AND/OR.
  // 0 disabled, 1 matches, 2 does not match, 3 numeric blank.
  std::vector<std::array<uint8_t,4>> decisions(table.size());
  for(size_t i=first;i<table.size();++i){
    bool keep=!o.any_condition || applicable==0;
    // Validate every active numeric criterion even under OR or after a failed
    // AND condition; malformed data must not be silently treated as zero.
    for(size_t k=0;k<conditions.size();++k){
      const auto& c=conditions[k];const int mode=static_cast<int>(c.mode);
      if(mode==0)continue;
      const auto& v=table[i][c.col-1];bool match=false;
      if(mode>=6){
        auto key=DecimalSortKey(v);
        if(!key){r.error_condition=k+1;return fail("condition_number",i+1);}
        if(!key->blank){
          const int cmp=CompareDecimalSortKey(*key,*thresholds[k]);
          match=mode==6?cmp>=0:mode==7?cmp<=0:mode==8?cmp>0:cmp<0;
        }
      }else match=mode==1?v==c.term:mode==2?v.find(c.term)!=std::string::npos:
          mode==3?v!=c.term:mode==4?v.empty():!v.empty();
      decisions[i][k]=mode>=6&&v.empty()?3:match?1:2;
      if(o.any_condition)keep=keep||match;else keep=keep&&match;
    }
    if(!keep)continue;
    for(size_t k=0;k<sorts.size();++k)if(numeric_sort[k]){
      auto key=DecimalSortKey(table[i][sorts[k].col-1]);
      if(!key){r.error_sort=k+1;return fail("number",i+1);}
      keys[i][k]=*key;
    }
    rows.push_back(i);
  }
  if(active_sorts){
    std::stable_sort(rows.begin(),rows.end(),[&](size_t a,size_t b){
      for(size_t k=0;k<sorts.size();++k){
        const auto& sort=sorts[k];if(sort.mode==QuerySort::kNone)continue;
        const bool desc=sort.mode==QuerySort::kTextDesc||sort.mode==QuerySort::kDecimalDesc;
        int cmp=0;
        if(numeric_sort[k]){
          const auto& x=keys[a][k];const auto& y=keys[b][k];
          if(x.blank!=y.blank)return !x.blank; // missing always last per numeric tier
          if(x.blank)continue;
          cmp=CompareDecimalSortKey(x,y);
        }else{
          const auto& x=table[a][sort.col-1];const auto& y=table[b][sort.col-1];
          cmp=x<y?-1:x>y?1:0;
        }
        if(cmp)return desc?cmp>0:cmp<0;
      }
      return false; // all active tiers equal; preserve exact input order
    });
  }
  r.rows=rows.size();
  std::vector<size_t> output_record(table.size(),0);
  for(size_t j=0;j<rows.size();++j)output_record[rows[j]]=j+1+first;
  if(o.header)rows.insert(rows.begin(),0);
  for(size_t i=0;i<rows.size();++i){
    if(i)r.text+='\n';
    for(size_t j=0;j<columns.size();++j){
      if(j)r.text+='\t';
      const auto& field=table[rows[i]][columns[j]];
      const auto pos=field.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(field[pos])!=std::string_view::npos;
      const bool quoted=(columns.size()==1&&field.empty())||field.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quoted)r.text+='"';
      for(char c:field){if(c=='"')r.text+='"';r.text+=c;}
      if(quoted)r.text+='"';
      if(r.text.size()>524288)return fail("limit");
    }
  }
  // Audit ORIGINAL records in input order. The optional output row is
  // the exact logical row in the sorted/projection output (with header).
  // It is never fabricated for an excluded record. A bounded separate
  // audit cannot invalidate a valid extraction.
  auto append_audit=[&](const TableRow& row){
    if(!r.audit.empty())r.audit+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.audit+='\t';const auto& field=row[j];
      const auto pos=field.find_first_not_of(" \t\r\n");
      r.audit_formula_like|=pos!=field.npos&&std::string_view("=+-@").find(field[pos])!=std::string_view::npos;
      const bool quoted=field.find_first_of("\t\r\n\"")!=field.npos;
      if(quoted)r.audit+='\"';
      for(char c:field){if(c=='\"')r.audit+='\"';r.audit+=c;if(r.audit.size()>1048576)return false;}
      if(quoted)r.audit+='\"';
      if(r.audit.size()>1048576)return false;
    }return true;
  };
  TableRow audit_header={"元レコード","判定","出力レコード"};
  for(size_t k=0;k<conditions.size();++k)
    if(conditions[k].mode!=QueryConditionMode::kNone)audit_header.push_back("条件"+std::to_string(k+1));
  if(o.header)audit_header.insert(audit_header.end(),table[0].begin(),table[0].end());
  else for(size_t j=0;j<width;++j)audit_header.push_back("列"+std::to_string(j+1));
  bool audit_ok=append_audit(audit_header);
  for(size_t i=first;audit_ok&&i<table.size();++i){
    TableRow row={std::to_string(i+1),output_record[i]?"抽出":"対象外",
      output_record[i]?std::to_string(output_record[i]):""};
    for(size_t k=0;k<conditions.size();++k){
      const uint8_t decision=decisions[i][k];
      if(decision)row.push_back(decision==1?"一致":decision==3?"空欄（数値対象外）":"不一致");
    }
    row.insert(row.end(),table[i].begin(),table[i].end());
    audit_ok=append_audit(row);
  }
  if(!audit_ok){r.audit.clear();r.audit_limited=true;r.audit_formula_like=false;}
  return r;
}

// Group rows by exact original fields; calculate counts and exact signed
// decimal totals without a floating-point conversion. No implicit file I/O.
struct TableGroupOptions {
  bool csv=false,header=true;
  std::string keys="1";  // One-based comma-separated original columns.
  size_t measure_col=0;  // 0 means count only.
};
struct TableGroupMember {
  TableRow key;
  std::vector<size_t> rows;  // original zero-based records in input order
};
struct TableGroupAggregate {
  size_t count=0,values=0;
  bool sum_negative=false;
  std::string sum_digits;
};
struct TableGroupResult {
  std::string text,error,shares,distribution;
  size_t input_rows=0,groups=0,error_row=0;
  bool formula_like=false,header=true,share_limited=false,share_formula_like=false,distribution_limited=false,distribution_formula_like=false;
  std::string numeric_share_note;
  std::vector<TableRow> source_rows;
  std::vector<TableGroupMember> members;
  TableRow key_headings;
  std::vector<TableGroupAggregate> aggregates;
};
struct TableGroupDetail {
  std::string text,error;
  size_t rows=0;
  bool formula_like=false;
};
inline TableGroupDetail ExtractTableGroup(const TableGroupResult& source,size_t group){
  TableGroupDetail out;
  if(!source.error.empty()||group>=source.members.size()||source.source_rows.empty()){
    out.error="group";return out;
  }
  auto append=[&](const TableRow& row){
    if(!out.text.empty())out.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)out.text+='\t';const auto& field=row[j];
      const auto pos=field.find_first_not_of(" \t\r\n");
      out.formula_like|=pos!=field.npos&&std::string_view("=+-@").find(field[pos])!=field.npos;
      // Quote an empty single-cell record so that it remains a record.
      const bool quoted=field.find_first_of("\t\r\n\"")!=field.npos||(row.size()==1&&field.empty());
      if(quoted)out.text+='"';
      for(char c:field){if(c=='"')out.text+='"';out.text+=c;}
      if(quoted)out.text+='"';
      if(out.text.size()>524288)return false;
    }
    return true;
  };
  if(source.header&&!append(source.source_rows.front())){out={};out.error="limit";return out;}
  const auto& rows=source.members[group].rows;
  for(size_t i:rows){
    if(i>=source.source_rows.size()||(source.header&&i==0)||!append(source.source_rows[i])){out={};out.error="limit";return out;}
    ++out.rows;
  }
  return out;
}
struct GroupDecimal {
  bool negative=false;
  std::string digits="0";  // Canonical unsigned integer at scale 6.
};
inline std::optional<GroupDecimal> GroupDecimalParse(std::string_view text) {
  auto k=DecimalSortKey(text);
  if(!k||k->blank||k->fraction.size()>6)return std::nullopt;
  std::string d(k->whole);d+=k->fraction;d.append(6-k->fraction.size(),'0');
  const auto pos=d.find_first_not_of('0');
  return GroupDecimal{k->negative,pos==std::string::npos?"0":d.substr(pos)};
}
inline int GroupMagnitude(std::string_view a,std::string_view b) {
  return a.size()!=b.size()?(a.size()<b.size()?-1:1):a==b?0:a<b?-1:1;
}
inline int GroupCompare(const GroupDecimal& a,const GroupDecimal& b) {
  if(a.negative!=b.negative)return a.negative?-1:1;
  const int m=GroupMagnitude(a.digits,b.digits);return a.negative?-m:m;
}
inline GroupDecimal GroupAdd(GroupDecimal a,const GroupDecimal& b) {
  std::string_view x=a.digits,y=b.digits;
  const bool same=a.negative==b.negative;
  bool neg=a.negative;
  if(!same&&GroupMagnitude(x,y)<0){std::swap(x,y);neg=b.negative;}
  std::string out;int carry=0;
  const size_t n=std::max(x.size(),y.size());
  for(size_t i=0;i<n;++i){
    int u=i<x.size()?x[x.size()-1-i]-'0':0;
    const int v=i<y.size()?y[y.size()-1-i]-'0':0;
    if(same){u+=v+carry;carry=u/10;out+=static_cast<char>('0'+u%10);}
    else{u-=v+carry;carry=u<0;if(carry)u+=10;out+=static_cast<char>('0'+u);}
  }
  if(same&&carry)out+=static_cast<char>('0'+carry);
  while(out.size()>1&&out.back()=='0')out.pop_back();
  std::reverse(out.begin(),out.end());
  if(out=="0")neg=false;
  return {neg,std::move(out)};
}
inline std::string GroupFormat(const GroupDecimal& d) {
  std::string s=d.digits;
  if(s.size()<=6)s.insert(0,7-s.size(),'0');
  s.insert(s.size()-6,1,'.');
  while(s.back()=='0')s.pop_back();
  if(s.back()=='.')s.pop_back();
  if(d.negative&&s!="0")s.insert(0,1,'-');
  return s;
}
// Numeric audit uses the same exact fixed-scale decimal parser as the
// two-table comparison. No floating-point conversion, no implicit units.
inline bool ManyNumericToleranceValid(std::string_view tolerance){
  auto t=GroupDecimalParse(tolerance);return t&&!t->negative;
}
inline std::optional<ManyNumericRange> ManyNumericRangeFor(const TableRow& raw,std::string_view tolerance){
  auto t=GroupDecimalParse(tolerance);if(!t||t->negative||raw.empty())return std::nullopt;
  auto a=GroupDecimalParse(raw.front());if(!a)return std::nullopt;
  GroupDecimal low=*a,high=*a;
  for(const auto& v:raw){auto x=GroupDecimalParse(v);if(!x)return std::nullopt;
    if(GroupCompare(*x,low)<0)low=*x;if(GroupCompare(*x,high)>0)high=*x;}
  auto neg=low;neg.negative=neg.digits!="0"&&!neg.negative;
  auto spread=GroupAdd(high,neg);
  return ManyNumericRange{GroupFormat(low),GroupFormat(high),GroupFormat(spread),
    spread.digits=="0",GroupCompare(spread,*t)<=0};
}
// Divide the exact scaled integer magnitude by a bounded record count.
// Round at 6 fractional digits, with ties away from zero; no floating
// point or loss of the integer part even for a 100-digit input.
inline GroupDecimal GroupDivideRounded(const GroupDecimal& value,size_t count){
  if(!count||count>1000000)return {};
  size_t rem=0;std::string quotient;
  for(char c:value.digits){
    rem=rem*10+static_cast<size_t>(c-'0');
    quotient.push_back(static_cast<char>('0'+rem/count));rem%=count;
  }
  auto first=quotient.find_first_not_of('0');
  quotient=first==quotient.npos?"0":quotient.substr(first);
  if(rem*2>=count){
    size_t i=quotient.size();
    while(i&&quotient[i-1]=='9'){quotient[i-1]='0';--i;}
    if(i)++quotient[i-1];else quotient.insert(0,1,'1');
  }
  return {value.negative&&quotient!="0",std::move(quotient)};
}
// Exact positive integer multiplication for proportion rounding. The
// grouped decimal values share a scale, so no floating point conversion.
inline std::string GroupMultiplySmall(std::string_view digits,unsigned factor){
  if(!factor||digits=="0")return "0";
  std::string result;unsigned carry=0;
  for(size_t i=digits.size();i>0;--i){
    const unsigned n=static_cast<unsigned>(digits[i-1]-'0')*factor+carry;
    result.push_back(static_cast<char>('0'+n%10));carry=n/10;
  }
  while(carry){result.push_back(static_cast<char>('0'+carry%10));carry/=10;}
  std::reverse(result.begin(),result.end());return result;
}
inline std::string GroupSharePercent(std::string_view part,std::string_view whole){
  if(whole=="0"||GroupMagnitude(part,whole)>0)return {};
  // Half-up to two decimal places: k is the largest basis-point value
  // whose midpoint threshold (2*k-1)*whole <= 20000*part.
  unsigned low=0,high=10000;
  const std::string scaled=GroupMultiplySmall(part,20000);
  while(low<high){
    const unsigned mid=(low+high+1)/2;
    if(GroupMagnitude(scaled,GroupMultiplySmall(whole,2*mid-1))>=0)low=mid;
    else high=mid-1;
  }
  return std::to_string(low/100)+"."+std::string(low%100<10?"0":"")+std::to_string(low%100);
}
// Compare two selected columns in one explicitly aligned table. Exactly
// signed decimal arithmetic at scale six, no rounding or guessed unit
// conversions. Original records stay in place; missing/invalid inputs
// remain undecidable (even if the other value is zero).
// Local comparison of explicitly pasted TCP/UDP ports. Port overlap
// alone is not a rule conflict, permission, vulnerability, or scan result.
// No host or network access; one inclusive decimal port/range per cell.
struct PortRangeOptions {
  bool csv=false,header=true;
  size_t protocol_col=2,port_col=3;
};
struct PortRangeResult {
  std::string pairs,audit,error;
  size_t rows=0,valid=0,invalid=0,overlapping_rows=0,pair_count=0,shown=0,error_row=0;
  size_t tcp_ports=0,udp_ports=0;
  bool truncated=false,formula_like=false;
};
inline std::string_view PortTrim(std::string_view s){
  while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
  while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
  return s;
}
inline std::optional<std::pair<unsigned,unsigned>> ParsePortRange(std::string_view text){
  text=PortTrim(text);
  auto number=[](std::string_view s)->std::optional<unsigned>{
    s=PortTrim(s);
    if(s.empty()||s.size()>5||!std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';}))return std::nullopt;
    unsigned n=0;auto conv=std::from_chars(s.data(),s.data()+s.size(),n);
    if(conv.ec!=std::errc{}||conv.ptr!=s.data()+s.size()||n<1||n>65535)return std::nullopt;
    return n;
  };
  auto dash=text.find('-');auto low=number(text.substr(0,dash));if(!low)return std::nullopt;
  auto high=dash==text.npos?low:number(text.substr(dash+1));
  if(!high||*low>*high)return std::nullopt;
  return std::pair{*low,*high};
}
inline int PortProtocol(std::string_view text){
  text=PortTrim(text);
  if(text.size()!=3)return -1;
  std::string lower;for(char c:text)lower+=c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;
  return lower=="tcp"?0:lower=="udp"?1:-1;
}
inline PortRangeResult AuditPortRanges(std::string_view input,const PortRangeOptions& o) {
  PortRangeResult r;
  auto fail=[&](std::string error,size_t row=0){r=PortRangeResult{};r.error=std::move(error);r.error_row=row;return r;};
  auto p=ParseTable(input,o.csv?',':'\t');if(!p.error.empty())return fail(p.error);
  const auto& rows=p.rows;const size_t width=rows.front().size(),first=o.header?1:0;
  if(!o.protocol_col||!o.port_col||o.protocol_col>width||o.port_col>width||o.protocol_col==o.port_col)return fail("columns");
  if(rows.size()-first>1024)return fail("limit");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  struct Entry{int proto=-1;std::optional<std::pair<unsigned,unsigned>> range;size_t overlaps=0;};
  std::vector<Entry> entries;entries.reserve(rows.size()-first);
  std::array<std::vector<std::pair<unsigned,unsigned>>,2> ranges;
  for(size_t i=first;i<rows.size();++i){
    Entry e{PortProtocol(rows[i][o.protocol_col-1]),ParsePortRange(rows[i][o.port_col-1]),0};
    if(e.proto<0||!e.range)++r.invalid;
    else{++r.valid;ranges[e.proto].push_back(*e.range);}
    entries.push_back(e);
  }
  r.rows=entries.size();
  auto covered=[](std::vector<std::pair<unsigned,unsigned>>& a){
    if(a.empty())return size_t{0};
    std::sort(a.begin(),a.end());
    auto [low,high]=a.front();size_t total=0;
    for(auto [l,h]:a){
      if(l>high+1){total+=high-low+1;low=l;high=h;}
      else high=std::max(high,h);
    }
    return total+high-low+1;
  };
  r.tcp_ports=covered(ranges[0]);r.udp_ports=covered(ranges[1]);
  auto formatted=[](unsigned low,unsigned high){return low==high?std::to_string(low):std::to_string(low)+"-"+std::to_string(high);};
  r.pairs="元の行A\t元の行B\tプロトコル\tAの範囲\tBの範囲\t重複範囲\t関係";
  for(size_t i=0;i<entries.size();++i){
    auto& a=entries[i];if(a.proto<0||!a.range)continue;
    for(size_t j=i+1;j<entries.size();++j){
      auto& b=entries[j];if(b.proto!=a.proto||!b.range)continue;
      auto [al,ah]=*a.range;auto [bl,bh]=*b.range;
      const auto lo=std::max(al,bl),hi=std::min(ah,bh);if(lo>hi)continue;
      ++r.pair_count;++a.overlaps;++b.overlaps;
      if(r.shown>=4096){r.truncated=true;continue;}
      std::string relation=al==bl&&ah==bh?"同一範囲":al<=bl&&ah>=bh?"AがBを含む":bl<=al&&bh>=ah?"BがAを含む":"一部重複";
      auto line="\n"+std::to_string(i+first+1)+"\t"+std::to_string(j+first+1)+"\t"+(a.proto==0?"TCP":"UDP")+"\t"+formatted(al,ah)+"\t"+formatted(bl,bh)+"\t"+formatted(lo,hi)+"\t"+relation;
      if(r.pairs.size()+line.size()>524288){r.truncated=true;continue;}
      r.pairs+=line;++r.shown;
    }
  }
  auto append=[&](const TableRow& row){
    if(!r.audit.empty())r.audit+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.audit+='\t';const auto& f=row[j];
      const auto pos=f.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(f[pos])!=std::string_view::npos;
      const bool quote=f.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quote)r.audit+='"';for(char c:f){if(c=='"')r.audit+='"';r.audit+=c;}if(quote)r.audit+='"';
      if(r.audit.size()>524288)return false;
    }
    return true;
  };
  TableRow heading={"元の行","状態","プロトコル判定","ポート判定","重複相手の行数"};
  if(o.header)heading.insert(heading.end(),rows[0].begin(),rows[0].end());
  else for(size_t j=0;j<width;++j)heading.push_back("列"+std::to_string(j+1));
  if(!append(heading))return fail("limit");
  for(size_t i=0;i<entries.size();++i){
    const auto& e=entries[i];const bool valid=e.proto>=0&&e.range.has_value();
    if(e.overlaps)++r.overlapping_rows;
    TableRow audit={std::to_string(i+first+1),!valid?"要確認":e.overlaps?"範囲重複":"重複なし",
      e.proto<0?"不明・不正":e.proto==0?"TCP":"UDP",
      e.range?formatted(e.range->first,e.range->second):"不明・不正",valid?std::to_string(e.overlaps):""};
    audit.insert(audit.end(),rows[i+first].begin(),rows[i+first].end());
    if(!append(audit))return fail("limit");
  }
  return r;
}

struct NumericAuditOptions {
  bool csv=false,header=true;
  size_t expected_col=2,observed_col=3;
  std::string tolerance="0";
};
struct NumericAuditResult {
  std::string full,exceptions,error;
  size_t rows=0,equal=0,within=0,above=0,below=0,missing=0,invalid=0,error_row=0;
  bool formula_like=false;
};
inline NumericAuditResult AuditNumericDifference(std::string_view input,const NumericAuditOptions& o) {
  NumericAuditResult r;
  auto fail=[&](std::string error,size_t row=0){
    r=NumericAuditResult{};r.error=std::move(error);r.error_row=row;return r;
  };
  auto threshold=GroupDecimalParse(o.tolerance);
  if(!threshold||threshold->negative)return fail("tolerance");
  auto p=ParseTable(input,o.csv?',':'\t');
  if(!p.error.empty())return fail(p.error);
  const auto& table=p.rows;const size_t width=table.front().size(),first=o.header?1:0;
  if(o.expected_col==0||o.observed_col==0||o.expected_col>width||o.observed_col>width||
     o.expected_col==o.observed_col)return fail("columns");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';const auto& f=row[i];
      const auto pos=f.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(f[pos])!=std::string_view::npos;
      const bool quote=f.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quote)out+='"';for(char c:f){if(c=='"')out+='"';out+=c;}if(quote)out+='"';
      if(out.size()>524288)return false;
    }
    return true;
  };
  TableRow headings={"元の行","判定","差（実測-基準）","絶対差","基準値状態","実測値状態"};
  if(o.header)headings.insert(headings.end(),table.front().begin(),table.front().end());
  else for(size_t j=0;j<width;++j)headings.push_back("列"+std::to_string(j+1));
  if(!append(r.full,headings)||!append(r.exceptions,headings))return fail("limit");
  for(size_t i=first;i<table.size();++i){
    const auto& a=table[i][o.expected_col-1];const auto& b=table[i][o.observed_col-1];
    auto expected=GroupDecimalParse(a),observed=GroupDecimalParse(b);
    const std::string as=a.empty()?"空欄":expected?"数値":"不正";
    const std::string bs=b.empty()?"空欄":observed?"数値":"不正";
    std::string status,difference,absolute;bool exception=true;
    if(!expected||!observed){
      if(as=="不正"||bs=="不正"){status="数値不正・要確認";++r.invalid;}
      else{status="空欄・要確認";++r.missing;}
    }else{
      expected->negative=expected->digits!="0"&&!expected->negative;
      auto d=GroupAdd(*observed,*expected);difference=GroupFormat(d);
      GroupDecimal magnitude=d;magnitude.negative=false;absolute=GroupFormat(magnitude);
      if(d.digits=="0"){status="一致";++r.equal;exception=false;}
      else if(GroupCompare(magnitude,*threshold)<=0){status="許容範囲内";++r.within;exception=false;}
      else if(d.negative){status="減少超過";++r.below;}
      else{status="増加超過";++r.above;}
    }
    TableRow row={std::to_string(i+1),status,difference,absolute,as,bs};
    row.insert(row.end(),table[i].begin(),table[i].end());
    if(!append(r.full,row)||(exception&&!append(r.exceptions,row)))return fail("limit");
    ++r.rows;
  }
  return r;
}
inline TableGroupResult GroupTable(std::string_view input,const TableGroupOptions& o) {
  TableGroupResult r;
  auto fail=[&](std::string err,size_t row=0){r={};r.error=std::move(err);r.error_row=row;return r;};
  auto p=ParseTable(input,o.csv?',':'\t');if(!p.error.empty())return fail(p.error);
  const auto& rows=p.rows;const size_t width=rows.front().size(),first=o.header?1:0;
  r.input_rows=rows.size()-first;
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  if(o.measure_col>width)return fail("measure");
  std::vector<size_t> keys;
  std::string_view rest=o.keys;
  for(;;){
    const auto comma=rest.find(',');auto part=rest.substr(0,comma);
    while(!part.empty()&&part.front()==' ')part.remove_prefix(1);
    while(!part.empty()&&part.back()==' ')part.remove_suffix(1);
    if(part.empty()||keys.size()>=8)return fail("keys");
    unsigned col=0;auto conv=std::from_chars(part.data(),part.data()+part.size(),col);
    if(conv.ec!=std::errc{}||conv.ptr!=part.data()+part.size()||col<1||col>width||
        std::find(keys.begin(),keys.end(),col-1)!=keys.end())return fail("keys");
    keys.push_back(col-1);if(comma==std::string_view::npos)break;rest.remove_prefix(comma+1);
  }
  struct Group {TableRow key;size_t count=0,values=0;GroupDecimal sum,min,max;std::vector<GroupDecimal> observations;};
  std::map<TableRow,size_t> indices;std::vector<Group> groups;
  GroupDecimal overall_sum;bool negative_value=false;size_t overall_values=0;
  for(size_t i=first;i<rows.size();++i){
    TableRow key;for(size_t c:keys)key.push_back(rows[i][c]);
    auto [it,fresh]=indices.emplace(key,groups.size());
    if(fresh){
      r.members.push_back({key,{}});
      groups.push_back(Group{std::move(key),0,0,{},{},{},{}});
    }
    r.members[it->second].rows.push_back(i);
    auto& g=groups[it->second];++g.count;
    if(o.measure_col==0)continue;
    const auto& v=rows[i][o.measure_col-1];
    if(v.empty())continue;
    auto val=GroupDecimalParse(v);if(!val)return fail("number",i+1);
    if(!g.values){g.min=*val;g.max=*val;}
    else {if(GroupCompare(*val,g.min)<0)g.min=*val;if(GroupCompare(*val,g.max)>0)g.max=*val;}
    g.sum=GroupAdd(std::move(g.sum),*val);++g.values;g.observations.push_back(*val);
    negative_value|=val->negative;overall_sum=GroupAdd(std::move(overall_sum),*val);++overall_values;
  }
  r.groups=groups.size();
  std::vector<TableRow> output;TableRow heading;
  for(size_t c:keys)heading.push_back(o.header?rows.front()[c]:"列"+std::to_string(c+1));
  r.key_headings=heading;
  heading.push_back("件数");
  if(o.measure_col){heading.insert(heading.end(),{"数値件数","空欄件数","合計","最小","最大"});}
  output.push_back(std::move(heading));
  for(const auto& g:groups){
    r.aggregates.push_back({g.count,g.values,g.sum.negative,g.sum.digits});
    TableRow row=g.key;row.push_back(std::to_string(g.count));
    if(o.measure_col){
      row.push_back(std::to_string(g.values));row.push_back(std::to_string(g.count-g.values));
      row.push_back(g.values?GroupFormat(g.sum):"");
      row.push_back(g.values?GroupFormat(g.min):"");
      row.push_back(g.values?GroupFormat(g.max):"");
    }
    output.push_back(std::move(row));
  }
  for(size_t i=0;i<output.size();++i){
    if(i)r.text+='\n';
    for(size_t j=0;j<output[i].size();++j){
      if(j)r.text+='\t';const auto& field=output[i][j];
      const size_t pos=field.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(field[pos])!=std::string_view::npos;
      const bool quoted=field.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quoted)r.text+='"';
      for(char c:field){if(c=='"')r.text+='"';r.text+=c;}
      if(quoted)r.text+='"';
      if(r.text.size()>524288)return fail("limit");
    }
  }
  // Separate proportion view; existing aggregate and source rows stay
  // unchanged. Negative values or a zero denominator are not pie shares.
  bool numeric_share=o.measure_col&&overall_values>0&&!negative_value&&overall_sum.digits!="0";
  if(o.measure_col&&!numeric_share)r.numeric_share_note=negative_value?"負数を含むため数値構成比なし":overall_values==0?"数値なし":"合計0のため数値構成比なし";
  auto append_share=[&](const TableRow& row){
    if(!r.shares.empty())r.shares+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.shares+='\t';const auto& f=row[j];
      const auto pos=f.find_first_not_of(" \t\r\n");
      r.share_formula_like|=pos!=f.npos&&std::string_view("=+-@").find(f[pos])!=std::string_view::npos;
      const bool quote=f.find_first_of("\t\r\n\"")!=f.npos;
      if(quote)r.shares+='\"';
      for(char c:f){if(c=='\"')r.shares+='\"';r.shares+=c;if(r.shares.size()>524288)return false;}
      if(quote)r.shares+='\"';
      if(r.shares.size()>524288)return false;
    }return true;
  };
  TableRow share_header=output.front();share_header.resize(keys.size());
  share_header.insert(share_header.end(),{"件数","件数構成比(%)"});
  if(o.measure_col)share_header.insert(share_header.end(),{"数値件数","空欄件数","合計","数値合計構成比(%)"});
  bool share_ok=append_share(share_header);
  for(const auto& g:groups){
    if(!share_ok)break;
    TableRow row=g.key;row.push_back(std::to_string(g.count));
    row.push_back(GroupSharePercent(std::to_string(g.count),std::to_string(r.input_rows)));
    if(o.measure_col){
      row.push_back(std::to_string(g.values));row.push_back(std::to_string(g.count-g.values));
      row.push_back(g.values?GroupFormat(g.sum):"");
      row.push_back(numeric_share&&g.values?GroupSharePercent(g.sum.digits,overall_sum.digits):"");
    }
    share_ok=append_share(row);
  }
  if(!share_ok){r.shares.clear();r.share_limited=true;r.share_formula_like=false;}
  // Distribution is a separate bounded view, preserving previous
  // summary, proportion and every original-group record. Empty numeric
  // groups remain empty, not zero. P90/P95 use the observed nearest rank.
  if(o.measure_col){
    auto append_distribution=[&](const TableRow& row){
      if(!r.distribution.empty())r.distribution+='\n';
      for(size_t j=0;j<row.size();++j){
        if(j)r.distribution+='\t';const auto& field=row[j];
        const auto pos=field.find_first_not_of(" \t\r\n");
        r.distribution_formula_like|=pos!=field.npos&&std::string_view("=+-@").find(field[pos])!=field.npos;
        const bool quote=field.find_first_of("\t\r\n\"")!=field.npos;
        if(quote)r.distribution+='\"';
        for(char c:field){if(c=='\"')r.distribution+='\"';r.distribution+=c;if(r.distribution.size()>524288)return false;}
        if(quote)r.distribution+='\"';
        if(r.distribution.size()>524288)return false;
      }
      return true;
    };
    TableRow heading=output.front();heading.resize(keys.size());
    heading.insert(heading.end(),{"数値件数","空欄件数","平均","中央値","P90","P95"});
    bool ok=append_distribution(heading);
    for(auto& g:groups){
      if(!ok)break;
      TableRow row=g.key;row.push_back(std::to_string(g.values));row.push_back(std::to_string(g.count-g.values));
      if(!g.values)row.insert(row.end(),4,"");
      else{
        auto& xs=g.observations;
        std::sort(xs.begin(),xs.end(),[](const GroupDecimal& x,const GroupDecimal& y){return GroupCompare(x,y)<0;});
        row.push_back(GroupFormat(GroupDivideRounded(g.sum,g.values)));
        const size_t n=xs.size(),mid=n/2;
        auto median=n%2?xs[mid]:GroupDivideRounded(GroupAdd(xs[mid-1],xs[mid]),2);
        row.push_back(GroupFormat(median));
        row.push_back(GroupFormat(xs[(n*90+99)/100-1]));
        row.push_back(GroupFormat(xs[(n*95+99)/100-1]));
      }
      ok=append_distribution(row);
    }
    if(!ok){r.distribution.clear();r.distribution_limited=true;r.distribution_formula_like=false;}
  }
  r.header=o.header;r.source_rows=std::move(p.rows);
  return r;
}

// Group-level comparison of two pasted snapshots, with independently
// selected key/measure columns. No claim about individual record changes.
// One-sided groups contribute zero count, not invented numeric totals.
struct TableGroupComparisonMember {
  TableRow key;
  std::array<std::optional<size_t>,2> index;
};
struct TableGroupComparison {
  std::string text,changed,error,value_delta;
  size_t value_differences=0,value_difference_groups=0;
  bool value_delta_available=false,value_delta_limited=false,value_delta_formula_like=false,text_values=false;
  size_t error_row=0,error_side=0,a_rows=0,b_rows=0,both=0,a_only=0,b_only=0,differences=0;
  bool formula_like=false,changed_formula_like=false;
  // Preserve independently parsed sources and group membership. No attempt
  // to pair individual records or combine different schemas.
  std::array<TableGroupResult,2> sources;
  std::vector<TableGroupComparisonMember> members;
};
inline TableGroupDetail ExtractComparedTableGroup(const TableGroupComparison& source,size_t group,size_t side){
  if(!source.error.empty()||group>=source.members.size()||side>=source.sources.size()){
    TableGroupDetail out;out.error="group";return out;
  }
  const auto i=source.members[group].index[side];
  if(!i)return {};  // no records on this side, not a fabricated empty record
  return ExtractTableGroup(source.sources[side],*i);
}
inline TableGroupComparison CompareTableGroups(std::string_view a,std::string_view b,
    const TableGroupOptions& ao,const TableGroupOptions& bo,bool text_values=false) {
  auto fail=[](std::string why,size_t side=0,size_t row=0){
    TableGroupComparison x;x.error=std::move(why);x.error_side=side;x.error_row=row;return x;};
  if(bool(ao.measure_col)!=bool(bo.measure_col)||(text_values&&(!ao.measure_col||!bo.measure_col)))return fail("measure_pair");
  auto a_options=ao,b_options=bo;
  if(text_values){a_options.measure_col=0;b_options.measure_col=0;}
  auto x=GroupTable(a,a_options);if(!x.error.empty())return fail(x.error,1,x.error_row);
  auto y=GroupTable(b,b_options);if(!y.error.empty())return fail(y.error,2,y.error_row);
  if(text_values){
    if(x.source_rows.empty()||ao.measure_col>x.source_rows.front().size())return fail("measure",1);
    if(y.source_rows.empty()||bo.measure_col>y.source_rows.front().size())return fail("measure",2);
  }
  if(x.key_headings.size()!=y.key_headings.size()||x.key_headings.empty())return fail("key_pair");
  TableGroupComparison r;r.a_rows=x.input_rows;r.b_rows=y.input_rows;r.text_values=text_values;
  using Pair=std::array<std::optional<size_t>,2>;
  std::map<TableRow,size_t> positions;std::vector<std::pair<TableRow,Pair>> pairs;
  for(size_t side=0;side<2;++side){
    const auto& s=side?y:x;
    for(size_t i=0;i<s.members.size();++i){
      auto [it,fresh]=positions.emplace(s.members[i].key,pairs.size());
      if(fresh)pairs.push_back({s.members[i].key,{}});
      pairs[it->second].second[side]=i;
    }
  }
  auto append=[](std::string& text,bool& formula,const TableRow& row){
    if(!text.empty())text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)text+='\t';const auto& f=row[j];
      const auto pos=f.find_first_not_of(" \t\r\n");
      formula|=pos!=f.npos&&std::string_view("=+-@").find(f[pos])!=f.npos;
      const bool quoted=f.find_first_of("\t\r\n\"")!=f.npos;
      if(quoted)text+='\"';
      for(char c:f){if(c=='\"')text+='\"';text+=c;if(text.size()>524288)return false;}
      if(quoted)text+='\"';
    }return text.size()<=524288;
  };
  TableRow head;
  for(size_t i=0;i<x.key_headings.size();++i)
    head.push_back(x.key_headings[i]==y.key_headings[i]?x.key_headings[i]:
       "A:"+x.key_headings[i]+" / B:"+y.key_headings[i]);
  head.insert(head.end(),{"分類の対応","A件数","B件数","件数差(B-A)"});
  if(ao.measure_col&&!text_values)head.insert(head.end(),{"A数値件数","B数値件数","A空欄件数","B空欄件数","A合計","B合計","合計差(B-A)"});
  if(!append(r.text,r.formula_like,head)||!append(r.changed,r.changed_formula_like,head))return fail("limit");
  const TableGroupAggregate absent{};
  for(const auto& [key,match]:pairs){
    const auto& ax=match[0]?x.aggregates[*match[0]]:absent;
    const auto& by=match[1]?y.aggregates[*match[1]]:absent;
    const bool joint=match[0]&&match[1];
    bool difference=!joint||ax.count!=by.count;
    if(joint)++r.both;else if(match[0])++r.a_only;else ++r.b_only;
    const auto delta=static_cast<int64_t>(by.count)-static_cast<int64_t>(ax.count);
    TableRow row=key;
    row.insert(row.end(),{joint?"両方":match[0]?"Aのみ":"Bのみ",std::to_string(ax.count),std::to_string(by.count),std::to_string(delta)});
    if(ao.measure_col&&!text_values){
      const bool av=ax.values>0,bv=by.values>0;
      const GroupDecimal as{ax.sum_negative,av?ax.sum_digits:"0"},bs{by.sum_negative,bv?by.sum_digits:"0"};
      const std::string at=av?GroupFormat(as):"",bt=bv?GroupFormat(bs):"";
      std::string diff;
      if(av&&bv){auto opposite=as;if(opposite.digits!="0")opposite.negative=!opposite.negative;diff=GroupFormat(GroupAdd(bs,opposite));}
      difference|=ax.values!=by.values||ax.count-ax.values!=by.count-by.values||at!=bt;
      row.insert(row.end(),{std::to_string(ax.values),std::to_string(by.values),std::to_string(ax.count-ax.values),std::to_string(by.count-by.values),at,bt,diff});
    }
    if(!append(r.text,r.formula_like,row))return fail("limit");
    if(difference){++r.differences;if(!append(r.changed,r.changed_formula_like,row))return fail("limit");}
  }
  // Compare exact numeric multisets within each group. A changed distribution
  // can hide behind identical count and sum; never infer a row-to-row match.
  // Numerically equivalent strings share a bucket. Missing is separate from 0.
  if(text_values){
    // Categorical values (OS versions, patch status, device classes) are
    // compared byte-for-byte. No case folding, trimming or numeric coercion.
    r.value_delta_available=true;
    TableRow heading(head.begin(),head.begin()+x.key_headings.size());
    heading.insert(heading.end(),{"値区分","文字列","A件数","B件数","件数差(B-A)"});
    bool ok=append(r.value_delta,r.value_delta_formula_like,heading);
    for(const auto& [key,match]:pairs){
      if(!ok)break;
      std::map<std::string,std::array<size_t,2>> counts;
      for(size_t side=0;side<2;++side){
        if(!match[side])continue;
        const auto& source=side?y:x;
        const size_t column=(side?bo.measure_col:ao.measure_col)-1;
        for(size_t i:source.members[*match[side]].rows)++counts[source.source_rows[i][column]][side];
      }
      bool changed=false;
      for(const auto& [value,c]:counts){
        if(c[0]==c[1])continue;
        changed=true;++r.value_differences;
        TableRow row=key;
        row.insert(row.end(),{value.empty()?"空欄":"文字列",value,std::to_string(c[0]),
          std::to_string(c[1]),std::to_string(static_cast<int64_t>(c[1])-static_cast<int64_t>(c[0]))});
        if(!append(r.value_delta,r.value_delta_formula_like,row)){ok=false;break;}
      }
      if(changed)++r.value_difference_groups;
    }
    if(!ok){r.value_delta.clear();r.value_delta_limited=true;r.value_delta_formula_like=false;
      r.value_differences=0;r.value_difference_groups=0;}
  }else if(ao.measure_col){
    r.value_delta_available=true;
    TableRow heading(head.begin(),head.begin()+x.key_headings.size());
    heading.insert(heading.end(),{"値区分","数値","A件数","B件数","件数差(B-A)"});
    bool ok=append(r.value_delta,r.value_delta_formula_like,heading);
    auto less=[](const std::optional<GroupDecimal>& left,const std::optional<GroupDecimal>& right){
      if(!left||!right)return !left&&bool(right);
      return GroupCompare(*left,*right)<0;
    };
    for(const auto& [key,match]:pairs){
      if(!ok)break;
      std::map<std::optional<GroupDecimal>,std::array<size_t,2>,decltype(less)> counts(less);
      for(size_t side=0;side<2;++side){
        if(!match[side])continue;
        const auto& source=side?y:x;
        const size_t column=(side?bo.measure_col:ao.measure_col)-1;
        for(size_t i:source.members[*match[side]].rows){
          const auto& value=source.source_rows[i][column];
          const auto number=value.empty()?std::optional<GroupDecimal>{}:GroupDecimalParse(value);
          if(!value.empty()&&!number)return fail("number",side+1,i+1);
          ++counts[number][side];
        }
      }
      bool group_diff=false;
      for(const auto& [value,c]:counts){
        if(c[0]==c[1])continue;
        group_diff=true;++r.value_differences;
        TableRow row=key;
        row.insert(row.end(),{value?"数値":"空欄",value?GroupFormat(*value):"",
          std::to_string(c[0]),std::to_string(c[1]),
          std::to_string(static_cast<int64_t>(c[1])-static_cast<int64_t>(c[0]))});
        if(!append(r.value_delta,r.value_delta_formula_like,row)){ok=false;break;}
      }
      if(group_diff)++r.value_difference_groups;
    }
    if(!ok){r.value_delta.clear();r.value_delta_limited=true;r.value_delta_formula_like=false;
      r.value_differences=0;r.value_difference_groups=0;}
  }
  r.members.reserve(pairs.size());
  for(auto& [key,match]:pairs)r.members.push_back({std::move(key),match});
  r.sources={std::move(x),std::move(y)};
  return r;
}

// Exact local cross-tab: first-appearance row/column ordering, distinct
// empty keys, counts or exact signed decimals, and explicit marginal totals.
// No source mutation, file I/O, or implicit clipboard access.
struct TablePivotOptions {
  bool csv=false,header=true;
  size_t row_col=1,column_col=2,measure_col=0;  // 0 means count.
};
struct TablePivotResult {
  std::string text,error;
  size_t input_rows=0,row_groups=0,column_groups=0,values=0,missing=0,error_row=0;
  bool formula_like=false,header=true;
  size_t measure_col=0;
  std::vector<std::string> row_names,column_names;
  std::vector<TableRow> source_rows;
  std::vector<std::pair<size_t,size_t>> membership;  // data records, exact original order
};
inline TablePivotResult PivotTable(std::string_view input,const TablePivotOptions& o) {
  TablePivotResult r;
  auto fail=[&](std::string error,size_t row=0){
    r={};r.error=std::move(error);r.error_row=row;return r;
  };
  auto p=ParseTable(input,o.csv?',':'\t');if(!p.error.empty())return fail(p.error);
  const auto& rows=p.rows;const size_t width=rows.front().size(),first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  r.input_rows=rows.size()-first;r.header=o.header;r.measure_col=o.measure_col;
  r.membership.reserve(r.input_rows);
  if(!o.row_col||o.row_col>width||!o.column_col||o.column_col>width||
     o.row_col==o.column_col||o.measure_col>width||
     (o.measure_col&&(o.measure_col==o.row_col||o.measure_col==o.column_col)))
    return fail("columns");
  std::map<std::string,size_t> row_index,col_index;
  std::vector<std::string> row_names,col_names;
  struct Cell {
    size_t count=0,values=0;
    GroupDecimal sum;
    void Add(const std::optional<GroupDecimal>& value) {
      ++count;if(value){++values;sum=GroupAdd(std::move(sum),*value);}
    }
    std::string Text(bool measure)const {
      return measure?(values?GroupFormat(sum):""):std::to_string(count);
    }
  };
  std::map<std::pair<size_t,size_t>,Cell> cells;
  std::vector<Cell> row_totals,col_totals;Cell total;
  for(size_t i=first;i<rows.size();++i){
    if(rows[i].size()!=width)return fail("rectangle",i+1);
    const auto& row=rows[i];
    auto [ri,fresh_row]=row_index.emplace(row[o.row_col-1],row_names.size());
    auto [ci,fresh_col]=col_index.emplace(row[o.column_col-1],col_names.size());
    if(fresh_row){row_names.push_back(ri->first);row_totals.emplace_back();}
    if(fresh_col){col_names.push_back(ci->first);col_totals.emplace_back();}
    if(row_names.size()>256||col_names.size()>64||
        row_names.size()*col_names.size()>16384)return fail("groups",i+1);
    std::optional<GroupDecimal> value;
    if(o.measure_col){
      const auto& raw=row[o.measure_col-1];
      if(!raw.empty()){value=GroupDecimalParse(raw);if(!value)return fail("number",i+1);}
      if(value)++r.values;else ++r.missing;
    }
    r.membership.emplace_back(ri->second,ci->second);
    cells[{ri->second,ci->second}].Add(value);
    row_totals[ri->second].Add(value);col_totals[ci->second].Add(value);total.Add(value);
  }
  r.row_groups=row_names.size();r.column_groups=col_names.size();
  const bool measure=o.measure_col!=0;
  auto append_row=[&](const TableRow& row)->bool{
    if(!r.text.empty())r.text+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)r.text+='\t';const auto& field=row[j];
      const size_t pos=field.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(field[pos])!=std::string_view::npos;
      const bool quoted=field.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quoted)r.text+='"';
      for(char c:field){if(c=='"')r.text+='"';r.text+=c;}
      if(quoted)r.text+='"';
      if(r.text.size()>524288)return false;
    }
    return true;
  };
  TableRow header={"行種別",o.header?rows.front()[o.row_col-1]:"列"+std::to_string(o.row_col)};
  for(const auto& name:col_names)header.push_back("分類:"+name);
  header.push_back("合計");
  if(!append_row(header))return fail("limit");
  for(size_t i=0;i<row_names.size();++i){
    TableRow row={"データ",row_names[i]};
    for(size_t j=0;j<col_names.size();++j){
      const auto it=cells.find({i,j});
      row.push_back(it==cells.end()?(measure?"":"0"):it->second.Text(measure));
    }
    row.push_back(row_totals[i].Text(measure));if(!append_row(row))return fail("limit");
  }
  TableRow footer={"総計",""};
  for(const auto& c:col_totals)footer.push_back(c.Text(measure));
  footer.push_back(total.Text(measure));if(!append_row(footer))return fail("limit");
  r.row_names=std::move(row_names);r.column_names=std::move(col_names);
  r.source_rows=std::move(p.rows);
  return r;
}

// Audit actual inputs behind a single cell, a row/column subtotal or the grand
// total. Zero means all groups; positive indexes refer to the exact first-seen
// labels, not a possibly abbreviated GUI string.
struct PivotDetail {
  std::string text,error;
  size_t rows=0,values=0,missing=0;
  bool formula_like=false;
};
inline PivotDetail ExtractPivotDetail(const TablePivotResult& source,size_t row,size_t column){
  PivotDetail out;
  const size_t first=source.header?1:0;
  if(!source.error.empty()||source.source_rows.empty()||row>source.row_names.size()||
     column>source.column_names.size()||source.source_rows.size()!=source.membership.size()+first||
     source.membership.size()!=source.input_rows){out.error="selection";return out;}
  auto append=[&](const TableRow& record){
    if(!out.text.empty())out.text+='\n';
    for(size_t j=0;j<record.size();++j){
      if(j)out.text+='\t';const auto& value=record[j];
      auto pos=value.find_first_not_of(" \t\r\n");
      out.formula_like|=pos!=value.npos&&std::string_view("=+-@").find(value[pos])!=value.npos;
      const bool quoted=value.find_first_of("\t\r\n\"")!=value.npos||(record.size()==1&&value.empty());
      if(quoted)out.text+='\"';
      for(char c:value){if(c=='\"')out.text+='\"';out.text+=c;}
      if(quoted)out.text+='\"';
      if(out.text.size()>524288)return false;
    }
    return true;
  };
  if(source.header&&!append(source.source_rows.front())){out={};out.error="limit";return out;}
  for(size_t i=0;i<source.membership.size();++i){
    const auto [ri,ci]=source.membership[i];
    if((row&&ri!=row-1)||(column&&ci!=column-1))continue;
    const auto& record=source.source_rows[i+first];
    if(source.measure_col){
      if(record.size()<source.measure_col){out={};out.error="selection";return out;}
      if(record[source.measure_col-1].empty())++out.missing;else ++out.values;
    }
    if(!append(record)){out={};out.error="limit";return out;}
    ++out.rows;
  }
  return out;
}

// Explicit start/end intervals, distinct elapsed union and sum of work
// durations. No clock/timezone inference or double count of overlap in union.
struct IntervalBatchResult {
  std::string text,error,total_ms,union_ms;
  std::string coverage,window_ms,covered_ms,uncovered_ms,overlap_ms,longest_gap_ms,event_audit;
  std::string window_clock,covered_clock,uncovered_clock,overlap_clock,longest_gap_clock;
  size_t valid=0,invalid=0,escaped=0;
  size_t in_window=0,outside=0,clipped=0,zero=0,peak=0,gaps=0;
  bool window_enabled=false;
  bool event_mode=false;
  size_t event_rows=0,event_groups=0,event_missing_key=0,event_invalid_rows=0,event_missing_pairs=0,event_duplicate_groups=0,event_reversed_groups=0,event_invalid_groups=0;
};
inline std::optional<int64_t> IntervalEndpoint(std::string_view raw,int zone) {
  while(!raw.empty()&&(raw.front()==' '||raw.front()=='\r'))raw.remove_prefix(1);
  while(!raw.empty()&&(raw.back()==' '||raw.back()=='\r'))raw.remove_suffix(1);
  if(raw.empty()||raw.size()>95)return {};
  std::string expr=Normalize(raw);
  if(expr.starts_with("unix:")||expr.starts_with("unixms:"))return TimestampNanos(expr);
  if(expr.starts_with("ts:"))expr.erase(0,3);
  if(expr.size()>=10&&expr[4]=='/'&&expr[7]=='/'){expr[4]='-';expr[7]='-';}
  // Append an explicitly selected fixed zone only to a syntactically
  // zone-less full date/time. Never override a supplied offset.
  if(zone>0&&expr.size()>=19){
    const auto tail=std::string_view(expr).substr(19);
    const bool absent=tail.empty()||(tail.starts_with('.')&&tail.size()>=2&&tail.size()<=10&&
       std::all_of(tail.begin()+1,tail.end(),[](char c){return c>='0'&&c<='9';}));
    if(absent)expr+=zone==1?"+09:00":"Z";
  }
  return TimestampNanos("ts:"+expr);
}
// Keep the newest/maximum row for each exact composite key. A group is
// withheld if any comparison value is missing/invalid or if its maximum is
// tied (even identical rows). The audit preserves every original row.
struct LatestRowsOptions {
  bool csv=false,header=true;
  std::string keys="1";
  size_t order_col=2;
  int mode=0;  // calendar date, explicit/JST timestamp, exact decimal maximum
  std::string history_cols;  // optional 1-based columns, exact observation changes
  std::string cutoff;  // optional explicit reference value, same comparison mode
  std::string asof_from;  // optional earlier reference for observed snapshot comparison
};
struct LatestRowsResult {
  std::string text,audit,error,history,history_error,history_keys,history_transitions,history_keys_error,history_transitions_error,cutoff_audit,cutoff_error,asof_text,asof_audit,asof_error,asof_audit_error,asof_compare_keys,asof_compare_changes,asof_compare_error,asof_compare_keys_error,asof_compare_changes_error;
  size_t input_rows=0,groups=0,selected=0,older=0,missing_key=0,
      invalid_groups=0,tied_groups=0,held=0,error_row=0,
      history_changes=0,history_pairs=0,history_held_groups=0,history_held_rows=0,
      history_changed_groups=0,history_unchanged_groups=0,history_single_groups=0,history_transition_types=0,
      cutoff_before=0,cutoff_equal=0,cutoff_after=0,cutoff_held_rows=0,cutoff_missing_key_rows=0,
      asof_selected=0,asof_no_prior_groups=0,asof_invalid_groups=0,asof_tied_groups=0,asof_future_rows=0,asof_held_rows=0,
      asof_compare_changed=0,asof_compare_same=0,asof_compare_same_row=0,asof_compare_unobserved=0,asof_compare_held=0,asof_compare_change_cells=0;
  bool formula_like=false;
};
inline std::optional<int64_t> LatestCalendarDate(std::string_view s) {
  if(s.size()<8||s.size()>10||(s[4]!='-'&&s[4]!='/'))return {};
  const char sep=s[4];const auto m_end=s.find(sep,5);
  if(m_end==s.npos||m_end<6||m_end>7||s.size()-m_end<2||s.size()-m_end>3)return {};
  const auto y=UnsignedDecimal(s.substr(0,4),9999);
  const auto m=UnsignedDecimal(s.substr(5,m_end-5),12);
  const auto d=UnsignedDecimal(s.substr(m_end+1),31);
  if(!y||!m||!d||!*y)return {};
  const auto day=std::chrono::year{static_cast<int>(*y)}/ *m / *d;
  if(!day.ok())return {};
  return std::chrono::sys_days(day).time_since_epoch().count();
}
// Batch deadline calculator: reuse the exact single-date work calendar.
// Start dates and row offsets are explicit; actual deadline is optional.
// A missing or invalid field is never substituted with today or a default.
struct BusinessDeadlineOptions {
  bool csv=false,header=true;
  size_t start_col=2,offset_col=0,actual_col=0;
  int fixed_offset=5;
  std::string holidays,workdays;
};
struct BusinessDeadlineResult {
  std::string all,review,error;
  size_t rows=0,computed=0,uncomputed=0,review_rows=0,matched=0,earlier=0,later=0,
      actual_missing=0,actual_invalid=0,nonworking=0,holiday_count=0,workday_count=0,error_row=0;
  bool formula_like=false;
};
inline std::optional<int> BusinessBatchOffset(std::string_view v){
  if(v.empty())return {};
  bool neg=v.front()=='-';
  if(neg||v.front()=='+')v.remove_prefix(1);
  auto n=UnsignedDecimal(v,3660);
  if(!n)return {};
  return neg?-static_cast<int>(*n):static_cast<int>(*n);
}
inline BusinessDeadlineResult BusinessDeadlineTable(std::string_view input,const BusinessDeadlineOptions& o){
  using namespace std::chrono;
  BusinessDeadlineResult r;
  auto fail=[](std::string e,size_t row=0){BusinessDeadlineResult x;x.error=std::move(e);x.error_row=row;return x;};
  const auto cal=ParseBusinessCalendar(o.holidays,o.workdays);
  if(!cal.error.empty())return fail(cal.error);
  r.holiday_count=cal.holidays.size();r.workday_count=cal.workdays.size();
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;size_t width=rows.front().size(),first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  if(!o.start_col||o.start_col>width||o.offset_col>width||o.actual_col>width||
     o.start_col==o.offset_col||o.start_col==o.actual_col||
     (o.offset_col&&o.offset_col==o.actual_col)||(!o.offset_col&&(o.fixed_offset<-3660||o.fixed_offset>3660)))return fail("columns");
  if(width+8>256||rows.size()>4096)return fail("limit");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)out+='\t';const auto& v=row[j];const auto q=v.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=v.npos&&std::string_view("=+-@").find(v[q])!=v.npos;
      bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)out+='\"';
      for(char c:v){if(c=='\"')out+='\"';out+=c;}
      if(quote)out+='\"';
      if(out.size()>1048576)return false;
    }return true;
  };
  TableRow header={"原表レコード","計算期日","判定","暦日移動","除外土日","指定休日","指定出勤日","入力期日との差(暦日)"};
  if(o.header)header.insert(header.end(),rows[0].begin(),rows[0].end());
  else for(size_t j=0;j<width;++j)header.push_back("第"+std::to_string(j+1)+"列");
  if(!append(r.all,header)||!append(r.review,header))return fail("limit");
  size_t cost=0;
  for(size_t i=first;i<rows.size();++i){
    ++r.rows;const auto& row=rows[i];
    auto start=LatestCalendarDate(row[o.start_col-1]);
    auto n=o.offset_col?BusinessBatchOffset(row[o.offset_col-1]):std::optional<int>(o.fixed_offset);
    TableRow line(8);line[0]=std::to_string(i+1);bool needs=false;
    if(!start||!n){
      ++r.uncomputed;needs=true;
      if(!start)line[2]=row[o.start_col-1].empty()?"起算日空欄":"起算日不正";
      if(!n){if(!line[2].empty())line[2]+=" / ";line[2]+=row[o.offset_col-1].empty()?"営業日数空欄":"営業日数不正";}
    }else{
      auto result=BusinessDayOffsetWithCalendar(sys_days(days(*start)),*n,cal);
      if(!result.error.empty()){++r.uncomputed;needs=true;line[2]="計算範囲外";}
      else{
        ++r.computed;cost+=result.elapsed;if(cost>2000000)return fail("limit");
        line[1]=result.iso;line[3]=std::to_string(result.elapsed);
        line[4]=std::to_string(result.weekend);line[5]=std::to_string(result.holiday);line[6]=std::to_string(result.overrides);
        if(!result.working){++r.nonworking;needs=true;}
        line[2]="計算済み";
        if(o.actual_col){
          const auto& raw=row[o.actual_col-1];auto actual=LatestCalendarDate(raw);
          if(raw.empty()){++r.actual_missing;needs=true;line[2]="入力期日空欄";}
          else if(!actual){++r.actual_invalid;needs=true;line[2]="入力期日不正";}
          else{
            const auto expected=LatestCalendarDate(result.iso);if(!expected)return fail("range",i+1);
            const int64_t delta=*actual-*expected;line[7]=std::to_string(delta);
            if(delta<0){++r.earlier;needs=true;line[2]="入力期日が前";}
            else if(delta>0){++r.later;needs=true;line[2]="入力期日が後";}
            else{++r.matched;line[2]="一致";}
          }
        }
        if(!result.working)line[2]+=" / 計算期日は休業日";
      }
    }
    line.insert(line.end(),row.begin(),row.end());
    if(!append(r.all,line))return fail("limit");
    if(needs){++r.review_rows;if(!append(r.review,line))return fail("limit");}
  }
  return r;
}
// Calendar-day review of a pasted ledger. An explicit reference date and
// threshold are used for every row. Never turn missing/bad/future last-seen
// dates into a fictitious age or an OK result. In due-date mode a future
// date is expected; only the supplied deadline is evaluated.
struct DateReviewOptions {
  bool csv=false,header=true,deadline=false,timestamp=false;
  std::string reference;
  size_t date_col=2;
  int threshold=100;
  size_t reference_col=0,threshold_col=0;  // 0 = explicit fixed setting
};
struct DateReviewResult {
  std::string all,action,unknown,error;
  size_t input_rows=0,action_rows=0,ok=0,missing=0,invalid=0,
    future=0,overdue=0,today=0,soon=0,stale=0,error_row=0;
  size_t missing_reference=0,invalid_reference=0,missing_threshold=0,invalid_threshold=0;
  bool formula_like=false;
};
inline std::optional<int64_t> ReviewDateDay(std::string_view raw,bool timestamp) {
  if(!timestamp)return LatestCalendarDate(raw);
  const auto ns=IntervalEndpoint(raw,1);
  if(!ns)return {};
  // Floor to JST calendar date, including negative Unix time; avoid adding
  // directly to a potentially near-limit nanosecond timestamp.
  constexpr int64_t day=86400000000000LL,offset=32400000000000LL;
  int64_t whole=*ns/day;
  int64_t rem=*ns%day+offset;
  if(rem<0)--whole;
  else if(rem>=day)++whole;
  return whole;
}
inline DateReviewResult ReviewTableDates(std::string_view input,const DateReviewOptions& o) {
  DateReviewResult r;
  auto fail=[&](std::string error,size_t row=0){r.all.clear();r.action.clear();r.unknown.clear();r.error=std::move(error);r.error_row=row;return r;};
  const auto ref=LatestCalendarDate(o.reference);
  if((!o.reference_col&&!ref)||(!o.threshold_col&&(o.threshold<1||o.threshold>365000)))return fail("reference");
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;
  size_t first=o.header?1:0,width=table.front().size();
  r.input_rows=table.size()-first;
  if(!r.input_rows)return fail("empty");
  if(o.date_col<1||o.date_col>width||o.reference_col>width||o.threshold_col>width||
     (o.reference_col&&o.reference_col==o.date_col)||(o.threshold_col&&o.threshold_col==o.date_col)||
     (o.reference_col&&o.reference_col==o.threshold_col))return fail("column");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  auto append=[&](std::string& dst,const TableRow& row){
    if(!dst.empty())dst+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)dst+='\t';
      const auto& field=row[j];
      const auto k=field.find_first_not_of(" \t\r\n");
      // Preserve literal cells (including formulas) rather than rewriting
      // values. The UI warns that spreadsheet paste should use text cells.
      r.formula_like|=k!=std::string::npos&&std::string_view("=+-@").find(field[k])!=std::string_view::npos;
      const bool quote=field.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quote)dst+='"';for(char c:field){if(c=='"')dst+='"';dst+=c;}if(quote)dst+='"';
      if(dst.size()>524288)return false;
    }
    return true;
  };
  TableRow header={"原表の行","基準日",o.deadline?"期限までの日数":"経過日数","判定"};
  if(o.reference_col||o.threshold_col)header.push_back("適用基準日数");
  if(o.header)header.insert(header.end(),table[0].begin(),table[0].end());
  else for(size_t j=0;j<width;++j)header.push_back("列"+std::to_string(j+1));
  if(!append(r.all,header))return fail("limit");
  for(size_t i=first;i<table.size();++i){
    const auto& raw=table[i][o.date_col-1];
    std::string count,label;bool attention=false,uncertain=false;
    const auto& basis=o.reference_col?table[i][o.reference_col-1]:o.reference;
    const auto row_ref=o.reference_col?LatestCalendarDate(basis):ref;
    const auto threshold_raw=o.threshold_col?table[i][o.threshold_col-1]:std::to_string(o.threshold);
    const auto row_threshold=UnsignedDecimal(threshold_raw,365000);
    auto blank=[](std::string_view t){return t.find_first_not_of(" \t\r\n")==t.npos;};
    auto problem=[&](std::string_view msg){if(!label.empty())label+=" / ";label+=msg;uncertain=true;};
    if(!row_ref){if(blank(basis)){problem("基準日空欄");++r.missing_reference;}else{problem("基準日不正");++r.invalid_reference;}}
    if(!row_threshold||!*row_threshold){if(blank(threshold_raw)){problem("基準日数空欄");++r.missing_threshold;}else{problem("基準日数不正");++r.invalid_threshold;}}
    if(uncertain){}  // Do not silently fall back to the fixed settings.
    else if(blank(raw)){label="日付空欄";++r.missing;uncertain=true;}
    else if(const auto date=ReviewDateDay(raw,o.timestamp)){
      const int64_t diff=o.deadline?*date-*row_ref:*row_ref-*date;
      if(!o.deadline&&diff<0){label="未来日・要確認";++r.future;uncertain=true;}
      else {
        count=std::to_string(diff);
        if(o.deadline){
          if(diff<0){label="期限超過";++r.overdue;attention=true;}
          else if(diff==0){label="本日期限";++r.today;attention=true;}
          else if(diff<=static_cast<int64_t>(*row_threshold)){label="期限間近";++r.soon;attention=true;}
          else {label="期限内";++r.ok;}
        }else if(diff>=static_cast<int64_t>(*row_threshold)){label="基準日数以上";++r.stale;attention=true;}
        else {label="基準未満";++r.ok;}
      }
    }else {label="日付不正";++r.invalid;uncertain=true;}
    TableRow audit={std::to_string(i+1),basis,std::move(count),std::move(label)};
    if(o.reference_col||o.threshold_col)audit.push_back(row_threshold&&*row_threshold?std::to_string(*row_threshold):"");
    audit.insert(audit.end(),table[i].begin(),table[i].end());
    if(!append(r.all,audit))return fail("limit");
    if(attention){if(r.action.empty()&&!append(r.action,header))return fail("limit");if(!append(r.action,audit))return fail("limit");++r.action_rows;}
    if(uncertain){if(r.unknown.empty()&&!append(r.unknown,header))return fail("limit");if(!append(r.unknown,audit))return fail("limit");}
  }
  return r;
}

inline LatestRowsResult SelectLatestRows(std::string_view input,const LatestRowsOptions& o) {
  LatestRowsResult r;
  auto fail=[&](std::string error,size_t row=0){r.text.clear();r.audit.clear();r.error=std::move(error);r.error_row=row;return r;};
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;
  const size_t width=table.front().size(),first=o.header?1:0;
  r.input_rows=table.size()-first;
  if(!r.input_rows)return fail("empty");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  const auto cols=LookupColumns(o.keys,width,8);
  if(!cols)return fail("keys");
  if(o.order_col<1||o.order_col>width||std::find(cols->begin(),cols->end(),o.order_col-1)!=cols->end()||o.mode<0||o.mode>2)return fail("order");
  std::map<TableRow,std::vector<size_t>> groups;
  enum class State {kMissingKey,kInvalid,kGroupUnknown,kTie,kSelected,kOlder};
  std::vector<State> states(table.size(),State::kMissingKey);
  std::vector<std::optional<int64_t>> times(table.size());
  std::vector<std::optional<ExactDecimalSortKey>> numbers(table.size());
  for(size_t i=first;i<table.size();++i){
    TableRow key;bool blank=false;
    for(size_t c:*cols){key.push_back(table[i][c]);blank|=table[i][c].find_first_not_of(" \t\r\n")==std::string::npos;}
    if(blank){++r.missing_key;continue;}
    groups[std::move(key)].push_back(i);
    const auto& value=table[i][o.order_col-1];
    if(o.mode==0)times[i]=LatestCalendarDate(value);
    else if(o.mode==1)times[i]=IntervalEndpoint(value,1);
    else {numbers[i]=DecimalSortKey(value);if(numbers[i]&&numbers[i]->blank)numbers[i].reset();}
  }
  r.groups=groups.size();
  auto known=[&](size_t i){return o.mode==2?numbers[i].has_value():times[i].has_value();};
  auto cmp=[&](size_t a,size_t b){if(o.mode==2)return CompareDecimalSortKey(*numbers[a],*numbers[b]);return *times[a]<*times[b]?-1:*times[a]>*times[b]?1:0;};
  for(const auto& [key,rows]:groups){
    if(std::any_of(rows.begin(),rows.end(),[&](size_t i){return !known(i);})){
      ++r.invalid_groups;r.held+=rows.size();
      for(size_t i:rows)states[i]=known(i)?State::kGroupUnknown:State::kInvalid;
      continue;
    }
    size_t best=rows.front(),ties=0;
    for(size_t i:rows)if(cmp(i,best)>0)best=i;
    for(size_t i:rows)if(cmp(i,best)==0)++ties;
    if(ties>1){
      ++r.tied_groups;r.held+=rows.size();
      for(size_t i:rows)states[i]=State::kTie;
      continue;
    }
    for(size_t i:rows){states[i]=i==best?State::kSelected:State::kOlder;if(i==best)++r.selected;else ++r.older;}
  }
  // Both exports retain original cell values. Audit labels describe why each
  // row was or was not selected; output ordering follows the original table.
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)out+='\t';const auto& field=row[j];
      const auto pos=field.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=std::string::npos&&std::string_view("=+-@").find(field[pos])!=std::string_view::npos;
      const bool quote=(row.size()==1&&field.empty())||field.find_first_of("\t\r\n\"")!=std::string::npos;
      if(quote)out+='"';for(char c:field){if(c=='"')out+='"';out+=c;}if(quote)out+='"';
      if(out.size()>524288)return false;
    }
    return true;
  };
  TableRow heading={"原表の行","判定"};
  if(o.header)heading.insert(heading.end(),table[0].begin(),table[0].end());
  else for(size_t i=0;i<width;++i)heading.push_back("列"+std::to_string(i+1));
  if(!append(r.audit,heading))return fail("limit");
  if(r.selected&&o.header&&!append(r.text,table[0]))return fail("limit");
  const char* labels[]={"キー空欄","比較値不明・不正","同一キーに比較値不明","同順位の最大値あり","抽出","旧データ"};
  for(size_t i=first;i<table.size();++i){
    if(states[i]==State::kSelected&&!append(r.text,table[i]))return fail("limit");
    TableRow audit={std::to_string(i+1),labels[static_cast<int>(states[i])]};
    audit.insert(audit.end(),table[i].begin(),table[i].end());
    if(!append(r.audit,audit))return fail("limit");
  }
  // Compare only the independently selected latest row to an explicit
  // reference value of the same type. Historical older rows do not become
  // stale-device findings. Preserve all uncertain/keyless rows separately.
  if(!o.cutoff.empty()){
    std::optional<int64_t> time;
    std::optional<ExactDecimalSortKey> number;
    if(o.mode==0)time=LatestCalendarDate(o.cutoff);
    else if(o.mode==1)time=IntervalEndpoint(o.cutoff,1);
    else {number=DecimalSortKey(o.cutoff);if(number&&number->blank)number.reset();}
    if(o.mode==2?!number.has_value():!time.has_value()){r.cutoff_error="cutoff";r.asof_error="cutoff";r.asof_audit_error="cutoff";}
    else{
      TableRow cutoff_head={"原表の行","基準値判定","基準値"};
      if(o.header)cutoff_head.insert(cutoff_head.end(),table[0].begin(),table[0].end());
      else for(size_t j=0;j<width;++j)cutoff_head.push_back("列"+std::to_string(j+1));
      if(width>253)r.cutoff_error="limit";
      auto cutoff_append=[&](const TableRow& row){
        if(r.cutoff_error.empty()&&!append(r.cutoff_audit,row)){r.cutoff_audit.clear();r.cutoff_error="limit";}
      };
      cutoff_append(cutoff_head);
      for(size_t i=first;i<table.size();++i){
        std::string label;
        switch(states[i]){
          case State::kOlder:continue;
          case State::kMissingKey:label="キー空欄";++r.cutoff_missing_key_rows;break;
          case State::kInvalid:case State::kGroupUnknown:case State::kTie:
            label="保留（最新行不明）";++r.cutoff_held_rows;break;
          case State::kSelected:{
            const int c=o.mode==2?CompareDecimalSortKey(*numbers[i],*number):*times[i]<*time?-1:*times[i]>*time?1:0;
            if(c<0){label="基準値未満";++r.cutoff_before;}
            else if(c>0){label="基準値超過";++r.cutoff_after;}
            else {label="基準値一致";++r.cutoff_equal;}
            break;
          }
        }
        TableRow row={std::to_string(i+1),label,o.cutoff};
        row.insert(row.end(),table[i].begin(),table[i].end());cutoff_append(row);
      }
      // Independent retrospective selection: latest observation at or before
      // the explicit reference. A future observation is not a historical value.
      // Unknown order values hold the key because their side is unknown.
      enum class AsOf {kMissing,kUnknown,kGroupUnknown,kFuture,kTie,kOlder,kSelected};
      std::vector<AsOf> asof(table.size(),AsOf::kMissing);
      auto against=[&](size_t i){
        return o.mode==2?CompareDecimalSortKey(*numbers[i],*number):*times[i]<*time?-1:*times[i]>*time?1:0;
      };
      for(const auto& [key,rows]:groups){
        bool invalid=std::any_of(rows.begin(),rows.end(),[&](size_t i){return !known(i);});
        if(invalid){
          ++r.asof_invalid_groups;r.asof_held_rows+=rows.size();
          for(size_t i:rows)asof[i]=known(i)?AsOf::kGroupUnknown:AsOf::kUnknown;
          continue;
        }
        std::optional<size_t> best;
        for(size_t i:rows){
          if(against(i)>0){asof[i]=AsOf::kFuture;++r.asof_future_rows;continue;}
          asof[i]=AsOf::kOlder;
          if(!best||cmp(i,*best)>0)best=i;
        }
        if(!best){++r.asof_no_prior_groups;continue;}
        size_t ties=0;for(size_t i:rows)if(asof[i]==AsOf::kOlder&&cmp(i,*best)==0)++ties;
        if(ties>1){
          ++r.asof_tied_groups;
          for(size_t i:rows)if(asof[i]!=AsOf::kFuture){asof[i]=AsOf::kTie;++r.asof_held_rows;}
          continue;
        }
        asof[*best]=AsOf::kSelected;++r.asof_selected;
      }
      auto asof_append=[&](std::string& dst,std::string& err,const TableRow& row){
        if(err.empty()&&!append(dst,row)){dst.clear();err="limit";}
      };
      TableRow asof_head={"原表の行","時点判定","基準値"};
      if(o.header)asof_head.insert(asof_head.end(),table[0].begin(),table[0].end());
      else for(size_t j=0;j<width;++j)asof_head.push_back("列"+std::to_string(j+1));
      if(width>253)r.asof_audit_error="limit";
      asof_append(r.asof_audit,r.asof_audit_error,asof_head);
      if(r.asof_selected&&o.header)asof_append(r.asof_text,r.asof_error,table[0]);
      const char* asof_labels[]={"キー空欄","比較値不明・不正","同一キーに比較値不明","基準値より後","基準値以前の最大値が同順位","基準値以前の旧観測","時点の採用行"};
      for(size_t i=first;i<table.size();++i){
        if(asof[i]==AsOf::kSelected)asof_append(r.asof_text,r.asof_error,table[i]);
        TableRow row={std::to_string(i+1),asof_labels[static_cast<int>(asof[i])],o.cutoff};
        row.insert(row.end(),table[i].begin(),table[i].end());asof_append(r.asof_audit,r.asof_audit_error,row);
      }
    }
  }
  // Compare two explicit historical observation cutoffs independently.
  // Missing/ambiguous evidence is not an addition, deletion, or unchanged
  // device. Do not infer a state or order from a key or from future rows.
  if(!o.asof_from.empty()){
    std::optional<int64_t> a_time,b_time;
    std::optional<ExactDecimalSortKey> a_num,b_num;
    if(o.mode==0){a_time=LatestCalendarDate(o.asof_from);b_time=LatestCalendarDate(o.cutoff);}
    else if(o.mode==1){a_time=IntervalEndpoint(o.asof_from,1);b_time=IntervalEndpoint(o.cutoff,1);}
    else {
      a_num=DecimalSortKey(o.asof_from);b_num=DecimalSortKey(o.cutoff);
      if(a_num&&a_num->blank)a_num.reset();if(b_num&&b_num->blank)b_num.reset();
    }
    const bool valid=o.mode==2?a_num.has_value()&&b_num.has_value():a_time.has_value()&&b_time.has_value();
    if(!valid)r.asof_compare_error="reference";
    else if(o.mode==2?CompareDecimalSortKey(*a_num,*b_num)>0:*a_time>*b_time)r.asof_compare_error="order";
    else {
      struct Pick {std::optional<size_t> index;const char* status="以前の記録なし";bool held=false;};
      auto pick=[&](const std::vector<size_t>& rows,bool earlier){
        Pick p;
        if(std::any_of(rows.begin(),rows.end(),[&](size_t i){return !known(i);})){
          p.status="比較値不明";p.held=true;return p;
        }
        for(size_t i:rows){
          const int c=o.mode==2?CompareDecimalSortKey(*numbers[i],earlier?*a_num:*b_num):
              (*times[i]<(earlier?*a_time:*b_time)?-1:*times[i]>(earlier?*a_time:*b_time)?1:0);
          if(c<=0&&(!p.index||cmp(i,*p.index)>0))p.index=i;
        }
        if(!p.index)return p;
        size_t ties=0;for(size_t i:rows)if(cmp(i,*p.index)==0)++ties;
        if(ties>1){p.index.reset();p.status="同順位";p.held=true;}
        else p.status="採用";
        return p;
      };
      auto compare_append=[&](std::string& dst,std::string& error,const TableRow& row){
        if(error.empty()&&!append(dst,row)){dst.clear();error="limit";}
      };
      TableRow key_heading={"比較判定"};
      for(size_t c:*cols)key_heading.push_back(o.header?table[0][c]:"列"+std::to_string(c+1));
      key_heading.insert(key_heading.end(),{"A基準値","B基準値","A判定","B判定","A原表行","B原表行","A観測値","B観測値","変更列数"});
      auto change_heading=key_heading;
      change_heading.insert(change_heading.end(),{"変更列番号","変更列名","A値","B値"});
      compare_append(r.asof_compare_keys,r.asof_compare_keys_error,key_heading);
      compare_append(r.asof_compare_changes,r.asof_compare_changes_error,change_heading);
      for(const auto& [key,rows]:groups){
        const auto a=pick(rows,true),b=pick(rows,false);
        std::vector<size_t> diffs;
        std::string label;
        if(a.held||b.held){label="保留";++r.asof_compare_held;}
        else if(!a.index||!b.index){label="観測不足";++r.asof_compare_unobserved;}
        else if(*a.index==*b.index){label="同じ観測行";++r.asof_compare_same_row;}
        else {
          for(size_t c=0;c<width;++c)if(c!=o.order_col-1&&std::find(cols->begin(),cols->end(),c)==cols->end()&&table[*a.index][c]!=table[*b.index][c])diffs.push_back(c);
          if(diffs.empty()){label="観測値同一";++r.asof_compare_same;}
          else {label="観測値変更";++r.asof_compare_changed;r.asof_compare_change_cells+=diffs.size();}
        }
        TableRow row={label};row.insert(row.end(),key.begin(),key.end());
        row.insert(row.end(),{o.asof_from,o.cutoff,a.status,b.status,
          a.index?std::to_string(*a.index+1):"",b.index?std::to_string(*b.index+1):"",
          a.index?table[*a.index][o.order_col-1]:"",b.index?table[*b.index][o.order_col-1]:"",
          a.index&&b.index?std::to_string(diffs.size()):""});
        compare_append(r.asof_compare_keys,r.asof_compare_keys_error,row);
        for(size_t c:diffs){
          TableRow change=row;change.insert(change.end(),{std::to_string(c+1),o.header?table[0][c]:"列"+std::to_string(c+1),table[*a.index][c],table[*b.index][c]});
          compare_append(r.asof_compare_changes,r.asof_compare_changes_error,change);
        }
      }
    }
  }
  // Optional observed change history is independent of selecting the
  // latest row. Any unknown order value or any tie (including an older
  // tie) makes the sequence ambiguous; do not bridge across that group.
  // A blank observed value is still a value, not an invented missing row.
  if(!o.history_cols.empty()){
    const auto history_cols=LookupColumns(o.history_cols,width,32);
    if(!history_cols||std::any_of(history_cols->begin(),history_cols->end(),[&](size_t c){
      return c==o.order_col-1||std::find(cols->begin(),cols->end(),c)!=cols->end();
    })){r.history_error="columns";return r;}
    TableRow head={"判定"};
    for(size_t c:*cols)head.push_back(o.header?table[0][c]:"列"+std::to_string(c+1));
    head.insert(head.end(),{"前の原表行","後の原表行","前の比較値","後の比較値","変更列番号","変更列名","変更前","変更後"});
    // A detailed output limit must not prevent an independently complete
    // aggregate. Each view has its own cap and never emits partial output.
    auto history_append=[&](std::string& dst,std::string& error,const TableRow& row){
      if(error.empty()&&!append(dst,row)){dst.clear();error="limit";}
    };
    TableRow key_head={"判定"};for(size_t c:*cols)key_head.push_back(o.header?table[0][c]:"列"+std::to_string(c+1));
    key_head.insert(key_head.end(),{"観測行数","最初の原表行","最後の原表行","最初の比較値","最後の比較値","比較組数","変更件数","変更列数"});
    for(size_t c:*history_cols)key_head.push_back("最新・"+std::to_string(c+1)+"列 "+(o.header?table[0][c]:""));
    history_append(r.history,r.history_error,head);history_append(r.history_keys,r.history_keys_error,key_head);
    // Exact decoded values (including blanks and leading zeros) as keys.
    // Repeated A->B in one device counts as two events, one distinct key.
    using Transition=std::tuple<size_t,std::string,std::string>;
    std::map<Transition,std::pair<size_t,size_t>> transitions;
    for(const auto& [key,rows]:groups){
      const bool invalid=std::any_of(rows.begin(),rows.end(),[&](size_t i){return !known(i);});
      std::vector<size_t> sorted=rows;bool tied=false;
      if(!invalid){
        std::stable_sort(sorted.begin(),sorted.end(),[&](size_t a,size_t b){return cmp(a,b)<0;});
        for(size_t i=1;i<sorted.size();++i)if(cmp(sorted[i-1],sorted[i])==0){tied=true;break;}
      }
      if(invalid||tied){
        ++r.history_held_groups;r.history_held_rows+=rows.size();
        TableRow summary={invalid?"保留・比較値不明":"保留・同順位"};
        summary.insert(summary.end(),key.begin(),key.end());summary.push_back(std::to_string(rows.size()));
        summary.resize(key_head.size());history_append(r.history_keys,r.history_keys_error,summary);
        for(size_t i:rows){
          TableRow row={invalid?"保留・比較値不明":"保留・同順位"};
          row.insert(row.end(),key.begin(),key.end());
          row.insert(row.end(),{std::to_string(i+1),"",table[i][o.order_col-1],"","","","",""});
          history_append(r.history,r.history_error,row);
        }
        continue;
      }
      size_t changes=0;
      std::set<size_t> changed_cols;
      std::set<Transition> group_transitions;
      for(size_t i=1;i<sorted.size();++i){
        const size_t a=sorted[i-1],b=sorted[i];++r.history_pairs;
        for(size_t c:*history_cols){
          if(table[a][c]==table[b][c])continue;
          TableRow row={"変更"};row.insert(row.end(),key.begin(),key.end());
          row.insert(row.end(),{std::to_string(a+1),std::to_string(b+1),table[a][o.order_col-1],table[b][o.order_col-1],std::to_string(c+1),o.header?table[0][c]:"列"+std::to_string(c+1),table[a][c],table[b][c]});
          history_append(r.history,r.history_error,row);
          ++r.history_changes;++changes;changed_cols.insert(c);
          Transition transition={c,table[a][c],table[b][c]};
          ++transitions[transition].first;group_transitions.insert(std::move(transition));
        }
      }
      for(const auto& t:group_transitions)++transitions[t].second;
      if(changes)++r.history_changed_groups;
      else if(sorted.size()>1)++r.history_unchanged_groups;
      else ++r.history_single_groups;
      const size_t a=sorted.front(),b=sorted.back();
      TableRow summary={changes?"変更あり":sorted.size()>1?"観測値同一":"観測1件・比較なし"};
      summary.insert(summary.end(),key.begin(),key.end());
      summary.insert(summary.end(),{std::to_string(sorted.size()),std::to_string(a+1),std::to_string(b+1),
          table[a][o.order_col-1],table[b][o.order_col-1],std::to_string(sorted.size()-1),std::to_string(changes),std::to_string(changed_cols.size())});
      for(size_t c:*history_cols)summary.push_back(table[b][c]);
      history_append(r.history_keys,r.history_keys_error,summary);
    }
    r.history_transition_types=transitions.size();
    TableRow transit_head={"変更列番号","変更列名","変更前","変更後","変化件数","該当キー数"};
    history_append(r.history_transitions,r.history_transitions_error,transit_head);
    std::vector<std::pair<Transition,std::pair<size_t,size_t>>> ranked(transitions.begin(),transitions.end());
    std::sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){
      return a.second.first!=b.second.first?a.second.first>b.second.first:a.first<b.first;
    });
    for(const auto& [t,n]:ranked){
      const auto& [c,old_value,new_value]=t;
      history_append(r.history_transitions,r.history_transitions_error,{std::to_string(c+1),o.header?table[0][c]:"列"+std::to_string(c+1),old_value,new_value,std::to_string(n.first),std::to_string(n.second)});
    }
  }
  return r;
}

inline std::string IntervalClock(int64_t nanos) {
  const uint64_t value=static_cast<uint64_t>(nanos);
  const uint64_t secs=value/1000000000ULL;
  auto pad=[](uint64_t v,size_t n){auto s=std::to_string(v);if(s.size()<n)s.insert(0,n-s.size(),'0');return s;};
  std::string out=std::to_string(secs/3600)+":"+pad(secs/60%60,2)+":"+pad(secs%60,2);
  if(value%1000000000ULL){
    auto frac=pad(value%1000000000ULL,9);while(frac.back()=='0')frac.pop_back();out+="."+frac;
  }
  return out;
}
// The optional investigation window is explicit, half-open [start,end).
// Uncovered is absence of pasted interval evidence, never an outage finding.
inline IntervalBatchResult IntervalBatch(std::string_view text,int zone,
    std::string_view window_start={},std::string_view window_end={}) {
  IntervalBatchResult r;
  if(zone<0||zone>2||text.size()>262144){r.error="limit";return r;}
  std::optional<int64_t> low,high;
  if(!window_start.empty()||!window_end.empty()){
    low=IntervalEndpoint(window_start,zone);high=IntervalEndpoint(window_end,zone);
    if(!low||!high||*low>=*high){r.error="window";return r;}
    r.window_enabled=true;
  }
  std::vector<std::pair<int64_t,int64_t>> spans;
  GroupDecimal total;size_t line=0;
  std::string output="入力行\t状態\t開始(JST)\t終了(JST)\t所要時間(ms)\t所要時間(H:MM:SS)\tラベル";
  auto trim=[](std::string_view v){
    while(!v.empty()&&(v.front()==' '||v.front()=='\r'))v.remove_prefix(1);
    while(!v.empty()&&(v.back()==' '||v.back()=='\r'))v.remove_suffix(1);
    return v;
  };
  while(!text.empty()){
    const auto end=text.find('\n');auto row=trim(text.substr(0,end));++line;
    if(line>1000){r={};r.error="limit";return r;}
    if(end==text.npos)text={};else text.remove_prefix(end+1);
    if(row.empty())continue;
    const auto tab=row.find('\t');
    auto rest=tab==row.npos?std::string_view():row.substr(tab+1);
    const auto tab2=rest.find('\t');
    auto label=tab2==rest.npos?std::string_view():trim(rest.substr(tab2+1));
    bool label_ok=label.size()<=256;
    for(unsigned char c:label)if(c<32||c==127)label_ok=false;
    std::string safe_label=label_ok?std::string(label):"";
    if(!safe_label.empty()&&std::string_view("=+-@").find(safe_label.front())!=std::string_view::npos){
      safe_label.insert(safe_label.begin(),'\'');++r.escaped;
    }
    std::optional<int64_t> start,end_time;std::string status;
    if(tab==row.npos||!label_ok){status="形式不正";}
    else {
      start=IntervalEndpoint(row.substr(0,tab),zone);
      end_time=IntervalEndpoint(rest.substr(0,tab2),zone);
      if(!start)status="開始不正";else if(!end_time)status="終了不正";
      else if(*end_time<*start)status="逆順";else status="有効";
    }
    std::string millis,clock;
    if(status=="有効"){
      const int64_t duration=*end_time-*start;
      spans.emplace_back(*start,*end_time);
      // GroupDecimal's six-scale representation matches nanosecond to ms.
      total=GroupAdd(std::move(total),GroupDecimal{false,std::to_string(duration)});
      millis=TimestampDeltaMillis(duration);clock=IntervalClock(duration);++r.valid;
    }else ++r.invalid;
    output+="\n"+std::to_string(line)+"\t"+status+"\t"+
      (start?FormatTimestamp(*start).jst:"")+"\t"+
      (end_time?FormatTimestamp(*end_time).jst:"")+"\t"+millis+"\t"+clock+"\t"+safe_label;
    if(output.size()>524288){r={};r.error="limit";return r;}
  }
  if(!r.valid&&!r.invalid){r.error="empty";return r;}
  if(!spans.empty()){
    std::sort(spans.begin(),spans.end());
    auto merged=spans.front();int64_t union_total=0;
    for(size_t i=1;i<spans.size();++i){
      if(spans[i].first<=merged.second)merged.second=std::max(merged.second,spans[i].second);
      else{union_total+=merged.second-merged.first;merged=spans[i];}
    }
    union_total+=merged.second-merged.first;
    r.total_ms=GroupFormat(total);r.union_ms=TimestampDeltaMillis(union_total);
  }
  if(r.window_enabled){
    std::map<int64_t,int> edges;
    edges[*low]=0;edges[*high]=0;
    for(const auto& [a,b]:spans){
      if(a==b){++r.zero;continue;}
      const int64_t left=std::max(a,*low),right=std::min(b,*high);
      if(left>=right){++r.outside;continue;}
      ++r.in_window;
      if(left!=a||right!=b)++r.clipped;
      ++edges[left];--edges[right];
    }
    int active=0;int64_t previous=*low,covered=0,uncovered=0,overlap=0,longest_gap=0;
    r.coverage="区分\t開始(JST)\t終了(JST)\t区間(ms)\t区間(H:MM:SS)\t入力区間本数";
    for(const auto& [at,delta]:edges){
      if(at!=*high&&delta==0)continue; // equal end/start is not a gap
      if(at>previous){
        const int64_t duration=at-previous;
        if(active==0){uncovered+=duration;longest_gap=std::max(longest_gap,duration);++r.gaps;}
        else{covered+=duration;if(active>1)overlap+=duration;}
        r.peak=std::max(r.peak,static_cast<size_t>(active));
        r.coverage+="\n"+std::string(active==0?"入力上記録なし":active==1?"1区間":"重複区間")+"\t"+
          FormatTimestamp(previous).jst+"\t"+FormatTimestamp(at).jst+"\t"+
          TimestampDeltaMillis(duration)+"\t"+IntervalClock(duration)+"\t"+std::to_string(active);
        if(r.coverage.size()>524288){r={};r.error="limit";return r;}
      }
      active+=delta;previous=at;
    }
    r.window_ms=TimestampDeltaMillis(*high-*low);
    r.covered_ms=TimestampDeltaMillis(covered);
    r.uncovered_ms=TimestampDeltaMillis(uncovered);
    r.overlap_ms=TimestampDeltaMillis(overlap);
    r.longest_gap_ms=TimestampDeltaMillis(longest_gap);
    r.window_clock=IntervalClock(*high-*low);
    r.covered_clock=IntervalClock(covered);r.uncovered_clock=IntervalClock(uncovered);
    r.overlap_clock=IntervalClock(overlap);r.longest_gap_clock=IntervalClock(longest_gap);
  }
  r.text=std::move(output);return r;
}

// Explicit execution identifiers, not guessed pairing by timestamp or
// task name. Exactly one start and end with a confirmed order per ID.
// Any malformed event with that ID holds the whole group.
inline IntervalBatchResult IntervalEventBatch(std::string_view text,int zone,
    std::string_view window_start={},std::string_view window_end={}) {
  IntervalBatchResult r;r.event_mode=true;
  auto fail=[&](std::string reason){IntervalBatchResult out;out.event_mode=true;out.error=std::move(reason);return out;};
  if(zone<0||zone>2||text.size()>262144)return fail("limit");
  if(!window_start.empty()||!window_end.empty()){
    auto a=IntervalEndpoint(window_start,zone),b=IntervalEndpoint(window_end,zone);
    if(!a||!b||*a>=*b)return fail("window");
  }
  const auto parsed=ParseTable(text,'\t');
  if(!parsed.error.empty()||parsed.rows.empty()||parsed.rows.size()>1000)return fail("limit");
  const auto& table=parsed.rows;
  struct Event{std::string id,kind,raw,status;std::optional<int64_t> stamp;bool start=false,end=false,good=false;};
  std::vector<Event> events(table.size());
  std::map<std::string,std::vector<size_t>> groups;
  auto trim=[](std::string_view value){return value.find_first_not_of(" \t\r\n")!=std::string_view::npos;};
  auto single=[](std::string_view s){return s.size()<=256&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});};
  for(size_t i=0;i<table.size();++i){
    const auto& row=table[i];auto& e=events[i];++r.event_rows;
    e.id=row.empty()?"":row[0];e.kind=row.size()>1?row[1]:"";e.raw=row.size()>2?row[2]:"";
    if(!trim(e.id)||!single(e.id)){e.status="実行ID空欄・不正";++r.event_missing_key;continue;}
    groups[e.id].push_back(i);
    e.start=e.kind=="開始"||e.kind=="START"||e.kind=="start";
    e.end=e.kind=="終了"||e.kind=="END"||e.kind=="end";
    if(row.size()==3&&single(e.raw))e.stamp=IntervalEndpoint(e.raw,zone);
    e.good=row.size()==3&&(e.start||e.end)&&e.stamp.has_value();
    if(!e.good)++r.event_invalid_rows;
  }
  r.event_groups=groups.size();
  std::string pairs,summary="実行ID\t判定\t開始原表行\t終了原表行\t開始時刻原文\t終了時刻原文\t所要時間(ms)\t所要時間(H:MM:SS)";
  auto field=[&](std::string value){
    const auto pos=value.find_first_not_of(" \t\r\n");
    if(pos!=std::string::npos&&std::string_view("=+-@").find(value[pos])!=std::string_view::npos){value.insert(value.begin(),'\'');++r.escaped;}
    if(value.find_first_of("\t\r\n\"")==std::string::npos)return value;
    std::string out="\"";for(char c:value){if(c=='\"')out+='\"';out+=c;}out+='\"';return out;
  };
  auto append=[&](std::string& dst,const TableRow& row){
    dst+='\n';for(size_t j=0;j<row.size();++j){if(j)dst+='\t';dst+=field(row[j]);}
    return dst.size()<=524288;
  };
  for(const auto& [key,ids]:groups){
    std::vector<size_t> starts,ends;bool invalid=false;
    for(size_t i:ids){const auto& e=events[i];if(!e.good){invalid=true;continue;}if(e.start)starts.push_back(i);else ends.push_back(i);}
    std::string label;
    if(invalid){label="保留・記録不正";++r.event_invalid_groups;}
    else if(starts.size()>1||ends.size()>1){label="保留・開始または終了重複";++r.event_duplicate_groups;}
    else if(starts.empty()||ends.empty()){label="保留・開始または終了なし";++r.event_missing_pairs;}
    else if(*events[ends[0]].stamp<*events[starts[0]].stamp){label="保留・逆順";++r.event_reversed_groups;}
    else label="採用";
    for(size_t i:ids)events[i].status=label;
    std::string ai,bi,at,bt,millis,clock;
    if(starts.size()==1){ai=std::to_string(starts[0]+1);at=events[starts[0]].raw;}
    if(ends.size()==1){bi=std::to_string(ends[0]+1);bt=events[ends[0]].raw;}
    if(label=="採用"){
      const int64_t elapsed=*events[ends[0]].stamp-*events[starts[0]].stamp;
      millis=TimestampDeltaMillis(elapsed);clock=IntervalClock(elapsed);
      if(!pairs.empty())pairs+='\n';
      // Internal pair label is not the user's ID. It is used only by the
      // existing interval aggregate, and is never an inferred event.
      pairs+=at+"\t"+bt+"\t"+std::to_string(r.valid+1);++r.valid;
    }else ++r.invalid;
    if(!append(summary,{key,label,ai,bi,at,bt,millis,clock}))return fail("limit");
  }
  r.event_audit="原表行\t実行ID\t種別原文\t時刻原文\t原表列数\t判定";
  for(size_t i=0;i<events.size();++i){
    const auto& e=events[i];
    if(!append(r.event_audit,{std::to_string(i+1),e.id,e.kind,e.raw,std::to_string(table[i].size()),e.status}))return fail("limit");
  }
  // No verified pair means no duration/coverage claim, even if a window
  // is supplied. The original events and unresolved groups remain visible.
  if(!pairs.empty()){
    auto aggregate=IntervalBatch(pairs,zone,window_start,window_end);
    if(!aggregate.error.empty()||aggregate.valid!=r.valid||aggregate.invalid)return fail("limit");
    r.total_ms=std::move(aggregate.total_ms);r.union_ms=std::move(aggregate.union_ms);
    r.coverage=std::move(aggregate.coverage);r.window_ms=std::move(aggregate.window_ms);
    r.covered_ms=std::move(aggregate.covered_ms);r.uncovered_ms=std::move(aggregate.uncovered_ms);r.overlap_ms=std::move(aggregate.overlap_ms);r.longest_gap_ms=std::move(aggregate.longest_gap_ms);
    r.window_clock=std::move(aggregate.window_clock);r.covered_clock=std::move(aggregate.covered_clock);r.uncovered_clock=std::move(aggregate.uncovered_clock);r.overlap_clock=std::move(aggregate.overlap_clock);r.longest_gap_clock=std::move(aggregate.longest_gap_clock);
    r.window_enabled=aggregate.window_enabled;r.in_window=aggregate.in_window;r.outside=aggregate.outside;r.clipped=aggregate.clipped;r.zero=aggregate.zero;r.peak=aggregate.peak;r.gaps=aggregate.gaps;
  }
  r.text=std::move(summary);return r;
}

// Classify only an explicit leading level token (optionally following a
// syntactically validated date/time prefix). Keep source line numbers and
// unknown lines; text mentioning an error in the message is not a severity.
inline constexpr size_t kLogUnknown = 6;
inline constexpr std::array<std::string_view,7> kLogLabels={
  "重大","エラー","警告","情報","デバッグ","トレース","未分類"
};
struct LogRow {
  size_t level=kLogUnknown,line=0;
  std::string time,message;
};
inline std::string_view LogTrimLeft(std::string_view s) {
  while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
  return s;
}
inline std::pair<std::string_view,std::string_view> LogTimePrefix(std::string_view s) {
  const bool bracket=s.starts_with('[');
  auto v=bracket?s.substr(1):s;
  if(v.size()<19||!(v[4]=='-'||v[4]=='/')||v[7]!=v[4]||
     (v[10]!='T'&&v[10]!=' ')||v[13]!=':'||v[16]!=':')return {{},s};
  size_t n=19;
  if(n<v.size()&&v[n]=='.'){
    ++n;const size_t first=n;
    while(n<v.size()&&v[n]>='0'&&v[n]<='9')++n;
    if(n==first||n-first>9)return {{},s};
  }
  if(n<v.size()&&(v[n]=='Z'||v[n]=='z'))++n;
  else if(n<v.size()&&(v[n]=='+'||v[n]=='-')){
    if(v.size()-n<6)return {{},s};
    n+=6;
  }
  if(!IntervalEndpoint(v.substr(0,n),2))return {{},s};
  const auto raw=v.substr(0,n);
  if(bracket){
    if(n>=v.size()||v[n]!=']')return {{},s};
    ++n;
  }else if(n<v.size()&&v[n]!=' '&&v[n]!='\t')return {{},s};
  return {raw,LogTrimLeft(v.substr(n))};
}
inline LogRow ParseLogRow(std::string_view raw,size_t line) {
  LogRow r;r.line=line;
  auto s=LogTrimLeft(raw);
  auto [time,rest]=LogTimePrefix(s);
  if(!time.empty()){r.time=std::string(time);s=rest;}
  const bool bracket=s.starts_with('[');
  auto token=bracket?s.substr(1):s;
  const auto end=bracket?token.find(']'):token.find_first_of(" :\t");
  const auto level=token.substr(0,end);
  std::string folded(level);
  for(char& c:folded)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
  // Microsoft Event Viewer Japanese names plus exact conventional aliases.
  if(folded=="fatal"||folded=="critical"||folded=="crit"||level=="重大")r.level=0;
  else if(folded=="error"||folded=="err"||level=="エラー")r.level=1;
  else if(folded=="warn"||folded=="warning"||level=="警告")r.level=2;
  else if(folded=="info"||folded=="information"||level=="情報")r.level=3;
  else if(folded=="debug"||level=="デバッグ")r.level=4;
  else if(folded=="trace"||level=="トレース"||level=="詳細")r.level=5;
  if(bracket&&end==token.npos)r.level=kLogUnknown;
  if(!bracket&&end==token.npos&&r.level!=kLogUnknown){
    r.message.clear();return r;
  }
  if(r.level!=kLogUnknown){
    auto tail=token.substr(end+(bracket?1:0));
    if(bracket&&!tail.empty()&&tail.front()!=' '&&tail.front()!='\t'&&tail.front()!=':'){
      r.level=kLogUnknown;
    }else{
      tail=LogTrimLeft(tail);
      if(tail.starts_with(':'))tail=LogTrimLeft(tail.substr(1));
      r.message=std::string(tail);return r;
    }
  }
  r.message=std::string(s);return r;
}
struct LogClassifyResult {
  std::string details,groups,error;
  std::array<size_t,7> counts{};
  size_t lines=0,blank=0,unique=0,escaped=0,error_line=0;
};
inline LogClassifyResult ClassifyLog(std::string_view input,int filter=-1) {
  auto fail=[](std::string e,size_t line=0){
    LogClassifyResult r;r.error=std::move(e);r.error_line=line;return r;
  };
  if(filter < -1 || filter > 6 || input.size()>262144)return fail("limit");
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  LogClassifyResult r;
  struct Group {LogRow row;size_t count=0,last_line=0;std::string last_time;};
  std::vector<Group> groups;
  std::map<std::pair<size_t,std::string>,size_t> indices;
  std::string detail="入力行\tレベル\t記載時刻\tメッセージ";
  std::string summary="レベル\t件数\t最初の行\t最後の行\t最初の記載時刻\t最後の記載時刻\tメッセージ";
  auto encode=[&](std::string_view text){
    std::string cell(text);
    auto p=text.find_first_not_of(" \t");
    if(p!=text.npos&&std::string_view("=+-@").find(text[p])!=text.npos){
      cell.insert(cell.begin(),'\'');++r.escaped;
    }
    if(cell.find_first_of("\t\"")==std::string::npos)return cell;
    std::string out="\"";for(char c:cell){if(c=='"')out+='"';out+=c;}out+='"';return out;
  };
  while(!input.empty()){
    const auto e=input.find('\n');auto raw=input.substr(0,e);++r.lines;
    if(r.lines>4096)return fail("limit",r.lines);
    if(e==input.npos)input={};else input.remove_prefix(e+1);
    if(raw.ends_with('\r'))raw.remove_suffix(1);
    if(raw.size()>16384)return fail("limit",r.lines);
    for(unsigned char c:raw)if((c<32&&c!='\t')||c==127)return fail("control",r.lines);
    if(LogTrimLeft(raw).empty()){++r.blank;continue;}
    const auto row=ParseLogRow(raw,r.lines);++r.counts[row.level];
    if(filter!=-1&&row.level!=static_cast<size_t>(filter))continue;
    detail+="\n"+std::to_string(row.line)+"\t"+std::string(kLogLabels[row.level])+
      "\t"+encode(row.time)+"\t"+encode(row.message);
    auto key=std::pair{row.level,row.message};
    const auto [it,added]=indices.emplace(std::move(key),groups.size());
    if(added)groups.push_back({row,1,row.line,row.time});
    else{auto& g=groups[it->second];++g.count;g.last_line=row.line;g.last_time=row.time;}
    if(detail.size()>524288)return fail("limit",r.lines);
  }
  if(r.lines==r.blank)return fail("empty");
  for(const auto& g:groups){
    summary+="\n"+std::string(kLogLabels[g.row.level])+"\t"+std::to_string(g.count)+
      "\t"+std::to_string(g.row.line)+"\t"+std::to_string(g.last_line)+
      "\t"+encode(g.row.time)+"\t"+encode(g.last_time)+"\t"+encode(g.row.message);
    if(summary.size()>524288)return fail("limit");
  }
  r.unique=groups.size();
  r.details=std::move(detail);r.groups=std::move(summary);return r;
}

// Two independently pasted logs. The selected fixed timezone may only
// fill an absent offset; a recorded offset always wins. Untimed lines stay
// separate at the bottom instead of inheriting an adjacent timestamp.
struct LogTimelineResult {
  std::string text,error;
  std::array<size_t,2> rows{},blank{},timed{},unknown{};
  size_t error_line=0,error_side=0,escaped=0;
};
inline LogTimelineResult MergeLogTimeline(std::string_view a,std::string_view b,
                                         int zone_a,int zone_b) {
  LogTimelineResult r;
  auto fail=[](std::string e,size_t side=0,size_t line=0){
    LogTimelineResult v;v.error=std::move(e);v.error_side=side;v.error_line=line;return v;
  };
  if(zone_a<0||zone_a>2||zone_b<0||zone_b>2||a.size()>262144||b.size()>262144)return fail("limit");
  struct Entry {size_t side,line;LogRow row;std::string original;std::optional<int64_t> time;};
  std::vector<Entry> entries;
  std::array<std::string_view,2> inputs={a,b};
  const std::array<int,2> zones={zone_a,zone_b};
  for(size_t side=0;side<2;++side){
    auto input=inputs[side];
    if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
    while(!input.empty()){
      auto e=input.find('\n');auto raw=input.substr(0,e);
      size_t line=++r.rows[side];
      if(line>4096)return fail("limit",side,line);
      if(e==input.npos)input={};else input.remove_prefix(e+1);
      if(raw.ends_with('\r'))raw.remove_suffix(1);
      if(raw.size()>16384)return fail("limit",side,line);
      for(unsigned char c:raw)if((c<32&&c!='\t')||c==127)return fail("control",side,line);
      if(LogTrimLeft(raw).empty()){++r.blank[side];continue;}
      auto row=ParseLogRow(raw,line);
      auto time=row.time.empty()?std::nullopt:IntervalEndpoint(row.time,zones[side]);
      if(time)++r.timed[side];else ++r.unknown[side];
      entries.push_back({side,line,std::move(row),std::string(raw),time});
    }
  }
  if(entries.empty())return fail("empty");
  std::stable_sort(entries.begin(),entries.end(),[](const Entry& x,const Entry& y){
    if(x.time.has_value()!=y.time.has_value())return x.time.has_value();
    return x.time&&y.time&&*x.time<*y.time;
  });
  auto encode=[&](std::string_view text){
    std::string cell(text);
    auto p=text.find_first_not_of(" \t");
    if(p!=text.npos&&std::string_view("=+-@").find(text[p])!=text.npos){cell.insert(cell.begin(),'\'');++r.escaped;}
    if(cell.find_first_of("\t\"")==std::string::npos)return cell;
    std::string out="\"";for(char c:cell){if(c=='"')out+='"';out+=c;}out+='"';return out;
  };
  r.text="入力元\t元の行\tUTC\tJST\t前の記録との差(ms)\tレベル\t記載時刻\t原文";
  std::optional<int64_t> previous;
  for(const auto& v:entries){
    std::string utc,jst,delta;
    if(v.time){
      const auto t=FormatTimestamp(*v.time);utc=t.utc;jst=t.jst;
      if(previous)delta=TimestampDeltaMillis(*v.time-*previous);
      previous=v.time;
    }
    r.text+="\n"+std::string(v.side?"B":"A")+"\t"+std::to_string(v.line)+"\t"+utc+"\t"+jst+
      "\t"+delta+"\t"+std::string(kLogLabels[v.row.level])+"\t"+encode(v.row.time)+"\t"+encode(v.original);
    if(r.text.size()>1048576)return fail("output_limit",v.side,v.line);
  }
  return r;
}

// Compare two explicit one-column lists without mutating the original strings.
// Use the first spelling from each list for output, even when comparison is
// configured to ignore ASCII letter case or surrounding ASCII spaces.
struct ListCompareOptions {
  bool ignore_ascii_case = false;
  bool trim_ascii_spaces = false;
  bool skip_header_a = false;
  bool skip_header_b = false;
};
struct ListCompareResult {
  std::array<std::string, 5> outputs;  // A only, B only, both, A/B duplicates.
  std::array<size_t, 5> counts{};
  std::array<size_t, 2> unique{}, repeated{}, blank{};
  bool formula_like = false;
  std::array<bool, 2> empty_side{};
  std::array<bool, 2> header_skipped{};
  std::string error;
};
inline ListCompareResult CompareLists(std::string_view a, std::string_view b,
                                     ListCompareOptions options = {}) {
  constexpr size_t kMaxBytes = 262144, kMaxRows = 4096, kMaxLine = 4096;
  struct Entry { std::string key; std::string original; };
  struct List {
    std::vector<Entry> unique;
    std::set<std::string> keys, duplicate_keys;
    size_t repeated = 0, blank = 0;
  };
  ListCompareResult result;
  auto parse = [&](std::string_view input, List& list, bool skip_header,
                   size_t side) -> std::string {
    if (input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
    if (input.size() > kMaxBytes) return "limit";
    size_t n = 0;
    while (!input.empty()) {
      const auto end = input.find_first_of("\r\n");
      const auto line = input.substr(0, end);
      if (++n > kMaxRows || line.size() > kMaxLine) return "limit";
      if (end == input.npos) input = {};
      else {
        size_t skip = 1;
        if (input[end] == '\r' && end + 1 < input.size() &&
            input[end + 1] == '\n') ++skip;
        input.remove_prefix(end + skip);
      }
      for (unsigned char c : line)
        if (c < 32 || c == 127) return "control";
      if (skip_header && n == 1) { result.header_skipped[side] = true; continue; }
      auto key = line;
      if (options.trim_ascii_spaces) {
        const auto start = key.find_first_not_of(' ');
        if (start == key.npos) key = {};
        else key = key.substr(start, key.find_last_not_of(' ') - start + 1);
      }
      if (key.empty()) { ++list.blank; continue; }
      std::string folded(key);
      if (options.ignore_ascii_case) {
        for (char& c : folded)
          if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      }
      if (!list.keys.insert(folded).second) {
        ++list.repeated;
        list.duplicate_keys.insert(folded);
      } else {
        list.unique.push_back({std::move(folded), std::string(line)});
      }
    }
    return {};
  };
  List left, right;
  if (const auto err = parse(a, left, options.skip_header_a, 0); !err.empty()) { result.error = "A:" + err; return result; }
  if (const auto err = parse(b, right, options.skip_header_b, 1); !err.empty()) { result.error = "B:" + err; return result; }
  result.empty_side = {left.unique.empty(), right.unique.empty()};
  if (result.empty_side[0] && result.empty_side[1]) { result.error = "empty"; return result; }
  result.unique = {left.unique.size(), right.unique.size()};
  result.repeated = {left.repeated, right.repeated};
  result.blank = {left.blank, right.blank};
  auto append = [&](size_t i, const std::string& original) {
    if (result.counts[i]++) result.outputs[i] += '\n';
    result.outputs[i] += original;
    const auto first = original.find_first_not_of(' ');
    if (first != original.npos && std::string_view("=+-@").find(original[first]) != std::string_view::npos)
      result.formula_like = true;
  };
  for (const auto& e : left.unique) append(right.keys.contains(e.key) ? 2 : 0, e.original);
  for (const auto& e : right.unique) if (!left.keys.contains(e.key)) append(1, e.original);
  for (const auto& e : left.unique) if (left.duplicate_keys.contains(e.key)) append(3, e.original);
  for (const auto& e : right.unique) if (right.duplicate_keys.contains(e.key)) append(4, e.original);
  return result;
}


// Compare two explicitly pasted tables by a selected key, preserving all
// original text. Never join ambiguous duplicate or empty keys, never infer
// column mappings without explicit matching headings. No disk or clipboard I/O.
struct KeyedTableOptions {
  bool csv_a = false, csv_b = false, headers = true;
  size_t key_a = 0, key_b = 0;  // Zero-based, chosen separately.
  bool ignore_ascii_case = false, trim_ascii_spaces = false;
  // Optional one-based compound keys, supplied in corresponding order.
  std::string keys_a = {}, keys_b = {};
  // Optional A-side columns explicitly containing same-unit measurements.
  std::string numeric_columns_a = {}, numeric_tolerance = "0";
  // Explicit categorical columns plus optional before/after group column.
  std::string transition_columns_a = {}, transition_group_a = {};
  // Explicit opt-in: exact named common columns only; retain both side-only
  // columns in full rows. Missing column is not the same as an empty cell.
  bool allow_header_drift = false;
};
struct KeyedTableResult {
  std::array<std::string, 15> outputs;  // Existing fourteen plus schema correspondence audit.
  std::array<bool,10> summary_limited{};
  std::array<size_t, 5> counts{};
  std::array<size_t, 2> rows{}, blank{}, duplicate_rows{}, usable{};
  std::array<std::string, 2> key_labels;
  size_t changed_keys = 0, unchanged = 0;
  size_t transition_keys = 0, transition_changed = 0;
  size_t common_columns=0, only_a_columns=0, only_b_columns=0;
  bool schema_partial=false;
  size_t matched() const { return changed_keys + unchanged; }
  bool formula_like = false;
  std::string error;
};
inline KeyedTableResult CompareKeyedTables(std::string_view a, std::string_view b,
                                          KeyedTableOptions o = {}) {
  constexpr size_t kMaxOutput = 1048576, kMaxField = 262144;
  KeyedTableResult result;
  auto fail = [](std::string why) { KeyedTableResult r; r.error = std::move(why); return r; };
  auto parse = [](std::string_view input, bool csv) {
    if (input.empty() || input == "\xef\xbb\xbf") return ParsedTable{};
    return ParseTable(input,csv ? ',' : '\t');
  };
  auto left = parse(a,o.csv_a), right = parse(b,o.csv_b);
  if (!left.error.empty()) return fail("A:"+left.error);
  if (!right.error.empty()) return fail("B:"+right.error);
  if (left.rows.empty() && right.rows.empty()) return fail("empty");

  const size_t wa = left.rows.empty() ? right.rows.front().size() : left.rows.front().size();
  const size_t wb = right.rows.empty() ? wa : right.rows.front().size();
  auto uniform = [](const ParsedTable& t, size_t width) {
    return std::all_of(t.rows.begin(), t.rows.end(),
        [width](const TableRow& row){ return row.size()==width; });
  };
  if (!uniform(left,wa)) return fail("A:rectangle");
  if (!uniform(right,wb)) return fail("B:rectangle");
  std::vector<size_t> ka{o.key_a},kb{o.key_b};
  if(!o.keys_a.empty() || !o.keys_b.empty()){
    const auto x=LookupColumns(o.keys_a,wa,8),y=LookupColumns(o.keys_b,wb,8);
    if(!x||!y||x->size()!=y->size())return fail("keys");
    ka=*x;kb=*y;
  }
  if (ka.front()>=wa || kb.front()>=wb) return fail("key_column");
  if(o.allow_header_drift&&!o.headers)return fail("header_drift_requires_headers");
  if (wa!=wb && !o.allow_header_drift) return fail("columns");

  const size_t offset = o.headers ? 1 : 0;
  if (o.headers && (left.rows.empty() || right.rows.empty())) return fail("headers_missing");
  TableRow ha, hb;
  auto headings = [](size_t width) {
    TableRow row;
    for (size_t j=0;j<width;++j) row.push_back("列"+std::to_string(j+1));
    return row;
  };
  if (o.headers) { ha=left.rows.front(); hb=right.rows.front(); }
  else { ha=headings(wa); hb=headings(wb); }
  auto valid_headers=[](const TableRow& h) {
    std::set<std::string> names;
    for (const auto& x:h) if (x.empty() || !names.insert(x).second) return false;
    return true;
  };
  if (o.headers && (!valid_headers(ha) || !valid_headers(hb))) return fail("headers_duplicate");
  auto label=[](const TableRow& h,const std::vector<size_t>& keys){
    std::string text;
    for(size_t i=0;i<keys.size();++i){if(i)text+=" + ";text+=h[keys[i]];}
    return text;
  };
  result.key_labels={label(ha,ka),label(hb,kb)};
  auto contains=[](const std::vector<size_t>& keys,size_t c){
    return std::find(keys.begin(),keys.end(),c)!=keys.end();
  };
  std::vector<std::pair<size_t,size_t>> pairs;
  std::vector<size_t> others,only_a,only_b;
  for (size_t j=0;j<wb;++j) if (!contains(kb,j)) others.push_back(j);
  for (size_t i=0;i<wa;++i) {
    if (contains(ka,i)) continue;
    if (o.headers) {
      auto it=std::find_if(others.begin(),others.end(),[&](size_t j){return ha[i]==hb[j];});
      if (it==others.end()){
        if(!o.allow_header_drift)return fail("headers_mismatch");
        only_a.push_back(i);continue;
      }
      pairs.emplace_back(i,*it);
    } else {
      pairs.emplace_back(i,others[pairs.size()]);
    }
  }
  for(size_t j:others)
    if(std::none_of(pairs.begin(),pairs.end(),[&](const auto& pair){return pair.second==j;}))
      only_b.push_back(j);
  result.common_columns=pairs.size();result.only_a_columns=only_a.size();result.only_b_columns=only_b.size();
  result.schema_partial=!only_a.empty()||!only_b.empty();
  if(result.schema_partial&&!o.allow_header_drift)return fail("headers_mismatch");
  if(result.schema_partial&&pairs.empty())return fail("no_common_columns");
  std::vector<size_t> numeric_pairs;
  struct NumericColumn {
    size_t comparable=0, equal=0, within=0, up=0, down=0, missing=0, invalid=0;
    GroupDecimal before,after,delta;
  };
  std::vector<NumericColumn> numeric_stats;
  auto threshold=GroupDecimalParse(o.numeric_tolerance);
  if(!o.numeric_columns_a.empty()){
    const auto cols=LookupColumns(o.numeric_columns_a,wa,8);
    if(!cols)return fail("numeric_columns");
    if(!threshold||threshold->negative)return fail("numeric_tolerance");
    for(auto col:*cols){
      auto found=std::find_if(pairs.begin(),pairs.end(),[&](auto pair){return pair.first==col;});
      if(found==pairs.end())return fail("numeric_columns");
      numeric_pairs.push_back(static_cast<size_t>(found-pairs.begin()));
    }
    numeric_stats.resize(numeric_pairs.size());
  }
  std::vector<size_t> transition_pairs;
  std::optional<size_t> transition_group;
  auto transition_index=[&](size_t col)->std::optional<size_t>{
    auto it=std::find_if(pairs.begin(),pairs.end(),[&](auto pair){return pair.first==col;});
    if(it==pairs.end())return std::nullopt;
    return static_cast<size_t>(it-pairs.begin());
  };
  if(!o.transition_columns_a.empty()){
    const auto cols=LookupColumns(o.transition_columns_a,wa,8);
    if(!cols)return fail("transition_columns");
    for(size_t col:*cols){
      auto i=transition_index(col);
      if(!i)return fail("transition_columns");
      transition_pairs.push_back(*i);
    }
  }
  if(!o.transition_group_a.empty()){
    const auto cols=LookupColumns(o.transition_group_a,wa,1);
    if(!cols||transition_pairs.empty())return fail("transition_group");
    transition_group=transition_index(cols->front());
    if(!transition_group||std::find(transition_pairs.begin(),transition_pairs.end(),*transition_group)!=transition_pairs.end())
      return fail("transition_group");
  }
  // A bounded multiset of exact directional values, not a guessed pairing.
  using TransitionKey=std::array<std::string,4>;
  std::vector<std::map<TransitionKey,size_t>> transitions(transition_pairs.size());
  size_t transition_buckets=0,transition_bytes=0;
  result.rows={left.rows.size()-offset,right.rows.size()-offset};
  if (!result.rows[0] && !result.rows[1]) return fail("empty");
  using Key=std::vector<std::string>;
  using Index=std::map<Key,std::vector<size_t>>;
  Index li,ri;
  auto key=[&](std::string_view s) {
    if (o.trim_ascii_spaces) {
      const auto start=s.find_first_not_of(' ');
      s=start==s.npos ? std::string_view{} : s.substr(start,s.find_last_not_of(' ')-start+1);
    }
    std::string k(s);
    if (o.ignore_ascii_case) for(char& c:k) if(c>='A'&&c<='Z') c+='a'-'A';
    return k;
  };
  auto raw_key=[](const TableRow& row,const std::vector<size_t>& columns){
    TableRow values;
    for(auto c:columns)values.push_back(row[c]);
    return values;
  };
  auto composite=[&](const TableRow& row,const std::vector<size_t>& columns){
    Key values;
    for(auto c:columns){auto part=key(row[c]);if(part.empty())return Key{};values.push_back(std::move(part));}
    return values;
  };
  // Own output encoding: quote fields exactly, warn about formula-like values
  // and bound the aggregate output before returning anything for copy.
  size_t total=0;
  std::array<size_t,10> summary_bytes{};
  auto append_encoded_row=[&](size_t index,const TableRow& row) {
    auto& out=result.outputs[index];
    size_t& used=index<5?total:summary_bytes[index-5];
    size_t before=out.size();
    if (!out.empty()) out+='\n';
    for(size_t i=0;i<row.size();++i) {
      const auto& value=row[i];
      if(value.size()>kMaxField)return false;
      const auto first=value.find_first_not_of(" \t\r\n");
      if (first!=value.npos && std::string_view("=+-@").find(value[first])!=value.npos)
        result.formula_like=true;
      if(i)out+='\t';
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos || (row.size()==1&&value.empty());
      if(quote)out+='"';
      for(char c:value){if(c=='"')out+='"';out+=c;if(out.size()-before>kMaxOutput-used)return false;}
      if(quote)out+='"';
      if(out.size()-before>kMaxOutput-used)return false;
    }
    used+=out.size()-before;
    return true;
  };
  std::array<TableRow,5> output_headers = {{{"Aキー","Bキー","列名","A（基準）","B（比較先）"},ha,hb,{"キー","A件数","B件数"},{"側","元の行番号"}}};
  if(ka.size()>1){
    output_headers[0].clear();output_headers[3].clear();
    for(size_t j=0;j<ka.size();++j)output_headers[0].push_back("Aキー"+std::to_string(j+1));
    for(size_t j=0;j<kb.size();++j)output_headers[0].push_back("Bキー"+std::to_string(j+1));
    output_headers[0].insert(output_headers[0].end(),{"列名","A（基準）","B（比較先）"});
    for(size_t j=0;j<ka.size();++j)output_headers[3].push_back("キー"+std::to_string(j+1));
    output_headers[3].insert(output_headers[3].end(),{"A件数","B件数"});
  }
  auto append=[&](size_t category,const TableRow& row){
    if(!result.counts[category] && !append_encoded_row(category,output_headers[category]))return false;
    if(!append_encoded_row(category,row))return false;
    ++result.counts[category];return true;
  };
  // Separate bounded summary outputs preserve the original five results
  // even if an unusually large summary would exceed its own cap.
  auto summary=[&](size_t index,const TableRow& row){
    if(result.summary_limited[index-5])return;
    if(!append_encoded_row(index,row)){
      result.summary_limited[index-5]=true;
      result.outputs[index].clear();
    }
  };
  // A schema audit is an independent result, including explicit key
  // correspondence even when key headings differ.
  summary(14,{"区分","A列番号","A列名","B列番号","B列名","比較対象"});
  for(size_t i=0;i<ka.size();++i)
    summary(14,{"キー",std::to_string(ka[i]+1),ha[ka[i]],std::to_string(kb[i]+1),hb[kb[i]],"キー照合"});
  for(const auto& [x,y]:pairs)
    summary(14,{"共通列",std::to_string(x+1),ha[x],std::to_string(y+1),hb[y],"値の比較"});
  for(size_t x:only_a)summary(14,{"Aのみ",std::to_string(x+1),ha[x],"","","比較対象外"});
  for(size_t y:only_b)summary(14,{"Bのみ","","",std::to_string(y+1),hb[y],"比較対象外"});
  TableRow row_header=output_headers[0];
  row_header.resize(ka.size()+kb.size());
  row_header.insert(row_header.end(),{"A元行","B元行","比較列数","変更列数","空欄から入力","入力から空欄","その他変更","結果"});
  TableRow numeric_header=output_headers[0];
  numeric_header.resize(ka.size()+kb.size());
  numeric_header.insert(numeric_header.end(),{"A元行","B元行","列名","A列番号","B列番号","A（基準）","B（比較先）","差（B-A）","絶対差","A状態","B状態","判定"});
  if(!numeric_pairs.empty())summary(7,numeric_header);
  if(!transition_pairs.empty()){
    TableRow h=output_headers[0];h.resize(ka.size()+kb.size());
    h.insert(h.end(),{"A元行","B元行","列名","A列番号","B列番号","A分類","B分類","A値","B値","判定"});
    summary(13,h);
  }
  // Side-by-side copies of complete matched rows, with original key
  // spellings, source row numbers, and column correspondence. Do not
  // flatten keys into a string or invent missing/duplicate partners.
  TableRow paired_header={"A元行","B元行","変更列数","結果"};
  for(size_t j=0;j<ka.size();++j){
    paired_header.push_back("A:"+ha[ka[j]]);
    paired_header.push_back("B:"+hb[kb[j]]);
  }
  for(const auto& [x,y]:pairs){
    paired_header.push_back("A:"+ha[x]);
    paired_header.push_back("B:"+hb[y]);
  }
  for(size_t x:only_a)paired_header.push_back("Aのみ:"+ha[x]);
  for(size_t y:only_b)paired_header.push_back("Bのみ:"+hb[y]);
  std::vector<std::array<size_t,3>> by_column(pairs.size());
  auto index=[&](const ParsedTable& t, const std::vector<size_t>& ki, Index& indexes,size_t side) {
    for(size_t row=offset;row<t.rows.size();++row) {
      const auto k=composite(t.rows[row],ki);
      if(k.empty()) {
        ++result.blank[side];
        if(!append(4,{side?"B":"A",std::to_string(row+1)}))return false;
      } else indexes[k].push_back(row);
    }
    for(const auto& [k,r]:indexes) {
      if(r.size()>1) result.duplicate_rows[side]+=r.size();
      else ++result.usable[side];
    }
    return true;
  };
  if(!index(left,ka,li,0)||!index(right,kb,ri,1))return fail("output_limit");
  auto count=[](const Index& idx,const Key& k){auto it=idx.find(k);return it==idx.end()?size_t{0}:it->second.size();};
  // A single auditable list of all unresolved original records, not
  // merely duplicate keys. B columns are mapped only by the existing
  // verified correspondence; original values and logical row numbers
  // are retained. Even a unique row opposite duplicates is unresolved.
  TableRow unresolved_header={"側","元行","判定","A件数","B件数"};
  std::vector<size_t> aligned_b(wa,wb);  // wb means this column does not exist in B.
  for(size_t j=0;j<ka.size();++j)aligned_b[ka[j]]=kb[j];
  for(const auto& [x,y]:pairs)aligned_b[x]=y;
  for(size_t x=0;x<wa;++x){
    if(aligned_b[x]==wb){unresolved_header.push_back("Aのみ:"+ha[x]);continue;}
    const auto& y=hb[aligned_b[x]];
    unresolved_header.push_back(ha[x]==y?ha[x]:"A:"+ha[x]+" / B:"+y);
  }
  for(size_t y:only_b)unresolved_header.push_back("Bのみ:"+hb[y]);
  bool unresolved_started=false;
  auto unresolved=[&](const ParsedTable& t,const std::vector<size_t>& ki,bool is_a){
    for(size_t i=offset;i<t.rows.size();++i){
      const auto& row=t.rows[i];const auto k=composite(row,ki);
      const auto na=k.empty()?0:count(li,k),nb=k.empty()?0:count(ri,k);
      if(!k.empty()&&na==1&&nb==1)continue;
      const std::string reason=k.empty()?"空白キー":na>1||nb>1?"重複キー":is_a?"Aのみ":"Bのみ";
      if(!unresolved_started){summary(11,unresolved_header);unresolved_started=true;}
      TableRow out={is_a?"A":"B",std::to_string(i+1),reason,k.empty()?"":std::to_string(na),k.empty()?"":std::to_string(nb)};
      for(size_t x=0;x<wa;++x){
        if(is_a)out.push_back(row[x]);
        else out.push_back(aligned_b[x]==wb?std::string{}:row[aligned_b[x]]);
      }
      for(size_t y:only_b)out.push_back(is_a?std::string{}:row[y]);
      summary(11,out);
      if(result.summary_limited[6])break;
    }
  };
  unresolved(left,ka,true);unresolved(right,kb,false);
  std::set<Key> seen;
  // Process keys in A order, then B-only keys in B order.
  auto compare=[&](const ParsedTable& t,const std::vector<size_t>& ki,bool is_a){
    for(size_t i=offset;i<t.rows.size();++i) {
      const auto k=composite(t.rows[i],ki);
      if(k.empty()||!seen.insert(k).second)continue;
      size_t n_a=count(li,k),n_b=count(ri,k);
      if(n_a>1||n_b>1) {
        auto values=raw_key(t.rows[i],ki);
        values.insert(values.end(),{std::to_string(n_a),std::to_string(n_b)});
        if(!append(3,values))return false;
      } else if(n_a && !n_b) {
        if(!append(1,left.rows[li.at(k).front()]))return false;
      } else if(n_b && !n_a) {
        if(!append(2,right.rows[ri.at(k).front()]))return false;
      } else if(is_a) {
        const auto& l=left.rows[li.at(k).front()];
        const auto& r=right.rows[ri.at(k).front()];
        bool changed=false;
        std::array<size_t,3> row_changes{};
        for(size_t j=0;j<pairs.size();++j) {
          const auto [x,y]=pairs[j];
          if(l[x]==r[y])continue;
          changed=true;
          const size_t type=l[x].empty()?0:(r[y].empty()?1:2);
          ++row_changes[type];++by_column[j][type];
          auto values=raw_key(l,ka);const auto rkey=raw_key(r,kb);
          values.insert(values.end(),rkey.begin(),rkey.end());
          values.insert(values.end(),{ha[x],l[x],r[y]});
          if(!append(0,values))return false;
        }
        // Only compare numbers on genuinely unique matched keys, and only
        // in the user-selected columns; do not use missing values as zero.
        for(size_t j=0;j<numeric_pairs.size();++j){
          const auto [x,y]=pairs[numeric_pairs[j]];
          auto& stats=numeric_stats[j];
          auto av=GroupDecimalParse(l[x]),bv=GroupDecimalParse(r[y]);
          const std::string as=l[x].empty()?"空欄":av?"数値":"不正";
          const std::string bs=r[y].empty()?"空欄":bv?"数値":"不正";
          std::string diff,absolute,status;
          if(!av||!bv){
            if(as=="不正"||bs=="不正"){status="数値不正・要確認";++stats.invalid;}
            else{status="空欄・要確認";++stats.missing;}
          }else{
            ++stats.comparable;
            stats.before=GroupAdd(std::move(stats.before),*av);
            stats.after=GroupAdd(std::move(stats.after),*bv);
            av->negative=av->digits!="0"&&!av->negative;
            const auto d=GroupAdd(*bv,*av);diff=GroupFormat(d);
            auto magnitude=d;magnitude.negative=false;absolute=GroupFormat(magnitude);
            stats.delta=GroupAdd(std::move(stats.delta),d);
            if(d.digits=="0"){status="一致";++stats.equal;}
            else if(GroupCompare(magnitude,*threshold)<=0){status="許容範囲内";++stats.within;}
            else if(d.negative){status="減少超過";++stats.down;}
            else{status="増加超過";++stats.up;}
          }
          auto values=raw_key(l,ka);const auto rk=raw_key(r,kb);
          values.insert(values.end(),rk.begin(),rk.end());
          values.insert(values.end(),{std::to_string(li.at(k).front()+1),std::to_string(ri.at(k).front()+1),
              ha[x],std::to_string(x+1),std::to_string(y+1),l[x],r[y],diff,absolute,as,bs,status});
          summary(7,values);
        }
        if(!transition_pairs.empty()){
          ++result.transition_keys;
          bool changed_value=false;
          std::string ag,bg;
          if(transition_group){const auto [gx,gy]=pairs[*transition_group];ag=l[gx];bg=r[gy];}
          for(size_t j=0;j<transition_pairs.size();++j){
            const auto [x,y]=pairs[transition_pairs[j]];
            changed_value=changed_value||l[x]!=r[y];
            const std::string status=l[x]==r[y]?"変更なし":l[x].empty()?"空欄から入力":r[y].empty()?"入力から空欄":"変更あり";
            if(!result.summary_limited[7]){
              auto& buckets=transitions[j];
              TransitionKey key={ag,bg,l[x],r[y]};
              auto found=buckets.find(key);
              if(found!=buckets.end())++found->second;
              else{
                size_t bytes=0;for(const auto& k:key)bytes+=k.size();
                if(transition_buckets>=20000||bytes>kMaxOutput-transition_bytes){
                  result.summary_limited[7]=true;
                  for(auto& b:transitions)b.clear();
                }else{++transition_buckets;transition_bytes+=bytes;buckets.emplace(std::move(key),1);}
              }
            }
            if(!result.summary_limited[8]){
              auto values=raw_key(l,ka);const auto rk=raw_key(r,kb);
              values.insert(values.end(),rk.begin(),rk.end());
              values.insert(values.end(),{std::to_string(li.at(k).front()+1),std::to_string(ri.at(k).front()+1),
                ha[x],std::to_string(x+1),std::to_string(y+1),ag,bg,l[x],r[y],status});
              summary(13,values);
            }
          }
          if(changed_value)++result.transition_changed;
        }
        if(changed)++result.changed_keys;else ++result.unchanged;
        if(result.matched()==1)summary(6,row_header);
        auto row=raw_key(l,ka);const auto rk=raw_key(r,kb);
        row.insert(row.end(),rk.begin(),rk.end());
        const std::string row_status=result.schema_partial?(changed?"共通列変更あり":"共通列変更なし"):(changed?"変更あり":"変更なし");
        row.insert(row.end(),{std::to_string(li.at(k).front()+1),std::to_string(ri.at(k).front()+1),
            std::to_string(pairs.size()),std::to_string(row_changes[0]+row_changes[1]+row_changes[2]),
            std::to_string(row_changes[0]),std::to_string(row_changes[1]),std::to_string(row_changes[2]),
            row_status});
        summary(6,row);
        TableRow paired={std::to_string(li.at(k).front()+1),
                         std::to_string(ri.at(k).front()+1),
                         std::to_string(row_changes[0]+row_changes[1]+row_changes[2]),
                         row_status};
        for(size_t j=0;j<ka.size();++j){
          paired.push_back(l[ka[j]]);paired.push_back(r[kb[j]]);
        }
        for(const auto& [x,y]:pairs){
          paired.push_back(l[x]);paired.push_back(r[y]);
        }
        for(size_t x:only_a)paired.push_back(l[x]);
        for(size_t y:only_b)paired.push_back(r[y]);
        if(changed){
          if(result.changed_keys==1)summary(9,paired_header);
          summary(9,paired);
        }
        if(result.matched()==1)summary(10,paired_header);
        summary(10,paired);
      }
    }
    return true;
  };
  if(!compare(left,ka,true)||!compare(right,kb,false))return fail("output_limit");
  if(!pairs.empty()){
    summary(5,{"列名","A列番号","B列番号","照合済みキー","変更","変更なし","空欄から入力","入力から空欄","その他変更","結果"});
    for(size_t i=0;i<pairs.size();++i){
      const auto [x,y]=pairs[i];const auto& c=by_column[i];
      const size_t changed=c[0]+c[1]+c[2],matched=result.matched();
      summary(5,{ha[x],std::to_string(x+1),std::to_string(y+1),std::to_string(matched),
          std::to_string(changed),std::to_string(matched-changed),std::to_string(c[0]),
          std::to_string(c[1]),std::to_string(c[2]),matched?(changed?"変更あり":"変更なし"):"照合対象なし"});
    }
  }
  if(!numeric_pairs.empty()){
    summary(8,{"列名","A列番号","B列番号","照合済みキー","数値比較可","一致","許容範囲内","増加超過","減少超過","空欄","数値不正","A合計（比較可のみ）","B合計（比較可のみ）","差合計（B-A）","許容差"});
    for(size_t j=0;j<numeric_pairs.size();++j){
      const auto [x,y]=pairs[numeric_pairs[j]];const auto& n=numeric_stats[j];
      summary(8,{ha[x],std::to_string(x+1),std::to_string(y+1),std::to_string(result.matched()),
          std::to_string(n.comparable),std::to_string(n.equal),std::to_string(n.within),std::to_string(n.up),std::to_string(n.down),
          std::to_string(n.missing),std::to_string(n.invalid),n.comparable?GroupFormat(n.before):"",
          n.comparable?GroupFormat(n.after):"",n.comparable?GroupFormat(n.delta):"",GroupFormat(*threshold)});
    }
  }
  if(!transition_pairs.empty()&&!result.summary_limited[7]){
    summary(12,{"列名","A列番号","B列番号","分類列名","A分類","B分類","A値","B値","判定","キー件数"});
    for(size_t j=0;j<transition_pairs.size();++j){
      const auto [x,y]=pairs[transition_pairs[j]];
      for(const auto& [k,n]:transitions[j]){
        const auto& [ag,bg,av,bv]=k;
        summary(12,{ha[x],std::to_string(x+1),std::to_string(y+1),transition_group?ha[pairs[*transition_group].first]:"",
          ag,bg,av,bv,av==bv?"変更なし":av.empty()?"空欄から入力":bv.empty()?"入力から空欄":"変更あり",std::to_string(n)});
        if(result.summary_limited[7])break;
      }
    }
  }
  return result;
}

// Explicit local log extraction, not network discovery or actual reachability.
// Only syntactically valid address literals; version strings may also match.
enum class AddressKind { kIPv4, kIPv6, kMac };
struct ExtractedAddress {
  AddressKind kind;
  std::string address;
  size_t count;
  size_t first_line;
  // Lines are unique and in input order, even when a line contains the same
  // literal twice. The occurrence count above still counts each occurrence.
  // Total references are bounded by the 256 KiB input limit.
  std::vector<size_t> lines;
};
struct AddressExtractResult {
  std::vector<ExtractedAddress> values;
  std::array<size_t,3> occurrences{};
  std::string error;
};
namespace address_extract {
inline int Hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
inline bool Digit(char c) { return c >= '0' && c <= '9'; }
inline bool Token(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         Digit(c) || c == '.' || c == ':' || c == '-' || c == '_' ||
         c == '%';
}
inline std::optional<unsigned> Decimal(std::string_view s, unsigned max,
                                       bool no_leading_zero = false) {
  if (s.empty() || s.size() > 5 ||
      (no_leading_zero && s.size() > 1 && s[0] == '0')) return std::nullopt;
  unsigned value = 0;
  for (char c : s) {
    if (!Digit(c)) return std::nullopt;
    value = 10 * value + static_cast<unsigned>(c - '0');
    if (value > max) return std::nullopt;
  }
  return value;
}
inline std::optional<std::array<unsigned,4>> IPv4(std::string_view s) {
  std::array<unsigned,4> bytes{};
  for (size_t i=0; i<4; ++i) {
    auto dot = s.find('.');
    if ((i==3) != (dot==s.npos)) return std::nullopt;
    auto n = Decimal(s.substr(0,dot),255,true);
    if (!n) return std::nullopt;
    bytes[i] = *n;
    if (i<3) s.remove_prefix(dot+1);
  }
  return bytes;
}
inline std::string IPv4Text(const std::array<unsigned,4>& v) {
  return std::to_string(v[0])+"."+std::to_string(v[1])+"."+
         std::to_string(v[2])+"."+std::to_string(v[3]);
}
inline std::optional<std::string> Mac(std::string_view s) {
  const char sep = s.size()==17 ? s[2] : s.size()==14 ? '.' : '\0';
  if ((sep!=':' && sep!='-' && sep!='.') ||
      (sep=='.' && s.size()!=14)) return std::nullopt;
  const int group = sep=='.' ? 4 : 2;
  const int groups = sep=='.' ? 3 : 6;
  std::string out;
  for(int i=0;i<groups;++i) {
    for(int j=0;j<group;++j) {
      const int digit = Hex(s[i*(group+1)+j]);
      if(digit<0)return std::nullopt;
      if(!out.empty() && out.size()%3==2)out+=':';
      out+="0123456789ABCDEF"[digit];
    }
    if(i+1<groups && s[i*(group+1)+group]!=sep)return std::nullopt;
  }
  return out;
}
inline bool Groups(std::string_view s, std::vector<unsigned>* out,
                   bool allow_v4) {
  if(s.empty())return true;
  while(true) {
    const size_t colon=s.find(':');
    const auto g=s.substr(0,colon);
    if(g.empty())return false;
    if(g.find('.')!=g.npos) {
      if(!allow_v4 || colon!=s.npos)return false;
      const auto ip=IPv4(g);
      if(!ip)return false;
      out->push_back((*ip)[0]*256+(*ip)[1]);
      out->push_back((*ip)[2]*256+(*ip)[3]);
    } else {
      if(g.size()>4)return false;
      unsigned n=0;
      for(char c:g){const int x=Hex(c);if(x<0)return false;n=n*16+x;}
      out->push_back(n);
    }
    if(out->size()>8)return false;
    if(colon==s.npos)return true;
    s.remove_prefix(colon+1);
    if(s.empty())return false;
  }
}
inline std::string HexGroup(unsigned n) {
  char buf[4];
  auto r=std::to_chars(buf,buf+4,n,16);
  return std::string(buf,r.ptr);
}
inline std::optional<std::string> IPv6(std::string_view s) {
  if(s.find(':')==s.npos || s.size()>120)return std::nullopt;
  std::string zone;
  const size_t percent=s.find('%');
  if(percent!=s.npos) {
    const auto a=s.substr(percent+1);
    if(a.empty()||a.size()>64)return std::nullopt;
    for(char c:a)if(!Token(c)||c==':'||c=='%')return std::nullopt;
    zone="%"+std::string(a);
    s=s.substr(0,percent);
  }
  auto compression=s.find("::");
  std::vector<unsigned> a,b;
  if(compression==s.npos) {
    if(!Groups(s,&a,true)||a.size()!=8)return std::nullopt;
  }else{
    if(s.find("::",compression+2)!=s.npos ||
       !Groups(s.substr(0,compression),&a,false)||
       !Groups(s.substr(compression+2),&b,true)||
       a.size()+b.size()>=8)return std::nullopt;
    a.resize(8-b.size(),0);
    a.insert(a.end(),b.begin(),b.end());
  }
  // Canonical lowercase, longest run of at least 2 zeros, first tie wins.
  size_t best=8,n_best=1;
  for(size_t i=0;i<8;) {
    if(a[i]){++i;continue;}
    size_t j=i;while(j<8&&!a[j])++j;
    if(j-i>n_best){best=i;n_best=j-i;}
    i=j;
  }
  std::string result;
  for(size_t i=0;i<8;) {
    if(i==best){result+="::";i+=n_best;continue;}
    if(!result.empty()&&result.back()!=':')result+=':';
    result+=HexGroup(a[i++]);
  }
  return result+zone;
}
struct Parsed {
  AddressKind kind;
  std::string text;
  bool port = false;
};
inline std::optional<Parsed> Parse(std::string_view token) {
  if(token.size()>128 || token.empty())return std::nullopt;
  if(auto mac=Mac(token)) return Parsed{AddressKind::kMac,*mac};
  if(auto ip=IPv4(token))return Parsed{AddressKind::kIPv4,IPv4Text(*ip)};
  const auto colon=token.find(':');
  if(colon!=token.npos && token.find(':',colon+1)==token.npos) {
    const auto ip=IPv4(token.substr(0,colon));
    const auto port=Decimal(token.substr(colon+1),65535);
    if(ip&&port)return Parsed{AddressKind::kIPv4,IPv4Text(*ip),true};
  }
  if(auto ip=IPv6(token))return Parsed{AddressKind::kIPv6,*ip};
  return std::nullopt;
}
}  // namespace address_extract

// Offline comparison of two explicitly supplied DNS exports. These are
// observations only; no resolver access, CNAME inference, or configuration.
inline std::string_view DnsTrim(std::string_view s){
  while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
  while(!s.empty()&&(s.back()==' '||s.back()=='\t'))s.remove_suffix(1);
  return s;
}
inline std::optional<std::string> DnsHostKey(std::string_view raw){
  auto s=DnsTrim(raw);
  if(s.ends_with("."))s.remove_suffix(1);
  if(s.empty()||s.size()>253)return std::nullopt;
  std::string out;size_t count=0;
  for(char c:s){
    if(c=='.'){
      if(!count||out.back()=='-')return std::nullopt;
      count=0;out+=c;continue;
    }
    if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-')||
       (!count&&c=='-')||++count>63)return std::nullopt;
    out+=c;
  }
  if(!count||out.back()=='-')return std::nullopt;
  return out;
}
inline std::optional<std::string> DnsIpKey(std::string_view raw){
  const auto s=DnsTrim(raw);
  if(s.empty()||s.find_first_of("%/[]")!=s.npos)return std::nullopt;
  if(auto ip=address_extract::IPv4(s))return address_extract::IPv4Text(*ip);
  return address_extract::IPv6(s);
}
inline std::optional<std::string> DnsReverseKey(std::string_view raw){
  if(auto ip=DnsIpKey(raw))return ip;
  const auto owner=DnsHostKey(raw);
  if(!owner)return std::nullopt;
  auto stem=std::string_view(*owner);
  const bool v4=stem.ends_with(".in-addr.arpa"),v6=stem.ends_with(".ip6.arpa");
  if(!v4&&!v6)return std::nullopt;
  stem.remove_suffix(v4?std::string_view(".in-addr.arpa").size():std::string_view(".ip6.arpa").size());
  std::vector<std::string_view> parts;
  while(true){const auto pos=stem.find('.');parts.push_back(stem.substr(0,pos));if(pos==stem.npos)break;stem.remove_prefix(pos+1);}
  std::string text;
  if(v4){
    if(parts.size()!=4)return std::nullopt;
    for(auto it=parts.rbegin();it!=parts.rend();++it){
      if(!text.empty())text+='.';
      text+=*it;
    }
  }else{
    if(parts.size()!=32)return std::nullopt;
    for(size_t i=0;i<32;++i){
      const auto part=parts[31-i];
      if(part.size()!=1||address_extract::Hex(part[0])<0)return std::nullopt;
      if(i&&i%4==0)text+=':';
      text+=part;
    }
  }
  return DnsIpKey(text);
}
struct DnsAuditOptions {
  bool csv_forward=false,csv_reverse=false,header=true;
  // 1-based explicit export columns; 0 means no optional type filter.
  size_t forward_name=1,forward_ip=2,forward_type=0;
  size_t reverse_ip=1,reverse_name=2,reverse_type=0;
};
struct DnsAuditResult {
  std::string pairs,details,issues,error;
  size_t error_row=0,forward_rows=0,reverse_rows=0,matched=0,forward_only=0,reverse_only=0,
      invalid_forward=0,invalid_reverse=0,duplicate_pairs=0,multi_forward_ips=0,
      multi_ptr_names=0,skipped_forward=0,skipped_reverse=0;
  bool formula_like=false;
};
inline DnsAuditResult AuditDnsPairs(std::string_view forward,std::string_view reverse,
                                   const DnsAuditOptions& o={}){
  DnsAuditResult r;
  auto fail=[](std::string why,size_t row=0){DnsAuditResult f;f.error=std::move(why);f.error_row=row;return f;};
  const auto a=ParseTable(forward,o.csv_forward?',':'\t'),b=ParseTable(reverse,o.csv_reverse?',':'\t');
  if(!a.error.empty())return fail("A:"+a.error);
  if(!b.error.empty())return fail("PTR:"+b.error);
  const size_t first=o.header?1:0;
  struct Row {std::string name,ip,raw_name,raw_ip,raw_type,issue;size_t side,row;bool excluded=false;};
  struct Pair {std::array<std::vector<size_t>,2> refs;};
  std::vector<Row> records;
  std::map<std::pair<std::string,std::string>,Pair> pairs;
  std::map<std::string,std::set<std::string>> forward_ips,ptr_names;
  const ParsedTable* tables[]={&a,&b};
  for(size_t side=0;side<2;++side){
    const auto& t=*tables[side];
    const size_t width=t.rows.front().size();
    const size_t nc=side?o.reverse_name:o.forward_name,ic=side?o.reverse_ip:o.forward_ip,tc=side?o.reverse_type:o.forward_type;
    const std::string prefix=side?"PTR:":"A:";
    if(!nc||!ic||nc>width||ic>width||tc>width||nc==ic||tc==nc||tc==ic)return fail(prefix+"columns");
    for(size_t i=0;i<t.rows.size();++i)if(t.rows[i].size()!=width)return fail(prefix+"columns",i+1);
    for(size_t i=first;i<t.rows.size();++i){
      const auto& cells=t.rows[i];
      Row row{{},{},cells[nc-1],cells[ic-1],tc?cells[tc-1]:std::string(),{},side,i+1,false};
      std::string type(DnsTrim(row.raw_type));
      for(char& ch:type)if(ch>='a'&&ch<='z')ch=static_cast<char>(ch-'a'+'A');
      if(tc&&!type.empty()&&(side?type!="PTR":type!="A"&&type!="AAAA")){
        row.issue="対象外レコード種別";row.excluded=true;
        if(side)++r.skipped_reverse;else ++r.skipped_forward;
        records.push_back(std::move(row));continue;
      }
      auto add_issue=[&](std::string_view text){if(!row.issue.empty())row.issue+=" / ";row.issue+=text;};
      if(tc&&type.empty())add_issue("種別空欄");
      const auto name=DnsHostKey(row.raw_name);
      const auto ip=side?DnsReverseKey(row.raw_ip):DnsIpKey(row.raw_ip);
      if(name)row.name=*name;else add_issue("名前不正・空欄");
      if(ip)row.ip=*ip;else add_issue("IP・逆引き名不正");
      if(!side&&tc&&ip&&((type=="A"&&ip->find(':')!=ip->npos)||(type=="AAAA"&&ip->find(':')==ip->npos)))
        add_issue("A/AAAAとIPの種類が不一致");
      if(row.issue.empty()&&name&&ip){
        auto& found=pairs[{*name,*ip}];found.refs[side].push_back(records.size());
        if(side)ptr_names[*ip].insert(*name);else forward_ips[*name].insert(*ip);
      }else if(side)++r.invalid_reverse;else ++r.invalid_forward;
      records.push_back(std::move(row));
    }
  }
  r.forward_rows=a.rows.size()-first;r.reverse_rows=b.rows.size()-first;
  for(const auto& [_,items]:forward_ips)r.multi_forward_ips+=items.size()>1;
  for(const auto& [_,items]:ptr_names)r.multi_ptr_names+=items.size()>1;
  auto append=[&](std::string& dest,const TableRow& row){
    if(!dest.empty())dest+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)dest+='\t';
      const auto& v=row[i];const auto pos=v.find_first_not_of(" \t\r\n");
      r.formula_like|=pos!=v.npos&&std::string_view("=+-@").find(v[pos])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)dest+='"';
      for(char c:v){if(c=='"')dest+='"';dest+=c;if(dest.size()>1048576)return false;}
      if(quote)dest+='"';
      if(dest.size()>1048576)return false;
    }
    return true;
  };
  const TableRow pair_header={"判定","正規化名","正規化IP","正引き件数","PTR件数","正引き元行","PTR元行","重複","複数IP・PTR名"};
  const TableRow row_header={"入力区分","元行","元の名前","元IP・逆引き名","正規化名","正規化IP","判定","重複","元の種別"};
  if(!append(r.pairs,pair_header)||!append(r.details,row_header)||!append(r.issues,row_header))return fail("limit");
  std::map<std::pair<std::string,std::string>,std::pair<std::string,std::string>> labels;
  auto ids=[&](const std::vector<size_t>& indexes){std::string x;for(size_t i:indexes){if(!x.empty())x+=',';x+=std::to_string(records[i].row);}return x;};
  for(const auto& [key,rec]:pairs){
    const auto& [name,ip]=key;
    const size_t f=rec.refs[0].size(),p=rec.refs[1].size();
    std::string status;
    if(f&&p){status="正逆一致";++r.matched;}
    else if(f){status=ptr_names.contains(ip)?"PTR名不一致":"PTR未収録";++r.forward_only;}
    else {status=forward_ips.contains(name)?"正引きIP不一致":"正引き未収録";++r.reverse_only;}
    std::string dup=f>1&&p>1?"両方重複":f>1?"正引き重複":p>1?"PTR重複":"";
    if(!dup.empty())++r.duplicate_pairs;
    std::string multi;
    if(auto it=forward_ips.find(name);it!=forward_ips.end()&&it->second.size()>1)multi="複数IP";
    if(auto it=ptr_names.find(ip);it!=ptr_names.end()&&it->second.size()>1){if(!multi.empty())multi+=" / ";multi+="複数PTR名";}
    if(!append(r.pairs,{status,name,ip,std::to_string(f),std::to_string(p),ids(rec.refs[0]),ids(rec.refs[1]),dup,multi}))return fail("limit");
    labels.emplace(key,std::pair{status,dup});
  }
  for(const auto& row:records){
    const auto found=labels.find({row.name,row.ip});
    const bool valid=row.issue.empty()&&found!=labels.end();
    const std::string status=valid?found->second.first:row.issue;
    const std::string dup=valid?found->second.second:"";
    TableRow cells={row.side?"PTR":"A/AAAA",std::to_string(row.row),row.raw_name,row.raw_ip,row.name,row.ip,status,dup,row.raw_type};
    if(!append(r.details,cells))return fail("limit");
    if(!row.excluded&&(status!="正逆一致"||!dup.empty())&&!append(r.issues,cells))return fail("limit");
  }
  return r;
}
// Explicit schema inspection of a pasted ledger. Results preserve every
// original field, including IDs and whitespace. No source writes, network,
// guessed headings or inference that an address/device is actually online.
struct LedgerAuditOptions {
  bool csv=false,header=true,ignore_ascii_case=false,trim_ascii_spaces=false;
  std::string required_columns,unique_columns,format_rules;
  bool canonical_address_keys=false;
  std::string allowed_values_tsv;
  std::string conditional_required_tsv;
  std::string row_relations_tsv;
};
struct LedgerAuditResult {
  std::string all,issues,passed,relations_report,error;
  size_t input_rows=0,issue_rows=0,ok_rows=0,missing_cells=0,
      missing_key_rows=0,duplicate_keys=0,duplicate_rows=0,
      invalid_cells=0,blank_type_cells=0,error_row=0;
  size_t invalid_key_rows=0,disallowed_cells=0,blank_allowed_cells=0;
  size_t conditional_rows=0,conditional_cells=0,conditional_missing=0,conditional_issue_rows=0;
  size_t relations_checked=0,relations_passed=0,relations_failed=0,relations_unknown=0,relations_issue_rows=0;
  size_t relations_skipped=0;
  bool formula_like=false;
};
inline bool LedgerBlank(std::string_view value) {
  while(!value.empty()){
    if(value.starts_with("\xe3\x80\x80"))value.remove_prefix(3);
    else if(std::string_view(" \t\r\n").find(value.front())!=std::string_view::npos)value.remove_prefix(1);
    else return false;
  }
  return true;
}
inline std::string_view LedgerTrimAscii(std::string_view value) {
  while(value.starts_with(" "))value.remove_prefix(1);
  while(value.ends_with(" "))value.remove_suffix(1);
  return value;
}
inline bool LedgerFormatValid(std::string_view value,std::string_view type) {
  using namespace address_extract;
  if(value.empty())return false;
  if(type=="ipv4")return IPv4(value).has_value();
  if(type=="ipv6")return value.find('%')==value.npos&&IPv6(value).has_value();
  if(type=="mac")return Mac(value).has_value()||
      (value.size()==12&&std::all_of(value.begin(),value.end(),[](char c){return Hex(c)>=0;}));
  if(type=="date")return LatestCalendarDate(value).has_value();
  if(type=="datetime"){
    if(value.find_first_of("\r\n\t")==value.npos&&LedgerTrimAscii(value)==value)
      return IntervalEndpoint(value,0).has_value();
    return false;
  }
  if(type=="digits")return std::all_of(value.begin(),value.end(),[](char c){return Digit(c);});
  if(type=="sha256")return value.size()==64&&std::all_of(value.begin(),value.end(),[](char c){return Hex(c)>=0;});
  return false;
}
inline std::optional<std::map<size_t,std::string>> LedgerRules(std::string_view spec,size_t width) {
  std::map<size_t,std::string> out;
  if(LedgerBlank(spec))return out;
  if(spec.size()>2048)return std::nullopt;
  while(true){
    const auto comma=spec.find_first_of(",\n");const auto item=LedgerTrimAscii(spec.substr(0,comma));
    const auto colon=item.find(':');
    if(colon==item.npos||item.find(':',colon+1)!=item.npos)return std::nullopt;
    const auto col=LookupColumns(LedgerTrimAscii(item.substr(0,colon)),width,1);
    const auto type=PathAsciiFold(LedgerTrimAscii(item.substr(colon+1)),true);
    if(!col||out.size()>=32||out.contains(col->front())||
       (type!="ipv4"&&type!="ipv6"&&type!="mac"&&type!="date"&&type!="datetime"&&type!="digits"&&type!="sha256"))return std::nullopt;
    out.emplace(col->front(),type);
    if(comma==spec.npos)break;
    spec.remove_prefix(comma+1);
    if(spec.empty())return std::nullopt;
  }
  return out;
}
// Equivalent network address spellings are opt-in and limited to columns
// explicitly declared as IP or MAC. Never normalize arbitrary text or IDs.
inline std::optional<std::string> LedgerAddressKey(std::string_view value,std::string_view type) {
  using namespace address_extract;
  if(type=="ipv4"){auto v=IPv4(value);return v?std::optional<std::string>(IPv4Text(*v)):std::nullopt;}
  if(type=="ipv6"){if(value.find('%')!=value.npos)return std::nullopt;return IPv6(value);}
  if(type=="mac"){
    if(value.size()==12&&LedgerFormatValid(value,type)){
      std::string out;for(char c:value){if(!out.empty()&&out.size()%3==2)out+=':';out+="0123456789ABCDEF"[Hex(c)];}
      return out;
    }
    return Mac(value);
  }
  return std::string(value);
}
// One record per allowed value: column number TAB exact value. Quoted TSV
// values may contain separators and newlines. Empty cells are optional;
// required-column rules separately control missing values.
inline std::optional<std::map<size_t,std::set<std::string>>> LedgerAllowedValues(
    std::string_view spec,size_t width) {
  std::map<size_t,std::set<std::string>> result;
  if(LedgerBlank(spec))return result;
  if(spec.size()>65536)return std::nullopt;
  const auto p=ParseTable(spec,'\t');
  if(!p.error.empty()||p.rows.size()>1024)return std::nullopt;
  for(const auto& row:p.rows){
    if(row.size()!=2||LedgerBlank(row[1]))return std::nullopt;
    const auto col=LookupColumns(row[0],width,1);
    if(!col||result.size()>64)return std::nullopt;
    result[col->front()].insert(row[1]);
    if(result.size()>64)return std::nullopt;
  }
  return result;
}
// Explicit conditional requirement: one exact trigger column/value and
// one to sixteen required column numbers per TSV record. A repeated rule
// is idempotent. Multiple matching rules are ANDed (required union).
struct LedgerConditionalRule {size_t trigger;std::string value;std::vector<size_t> required;};
inline std::optional<std::vector<LedgerConditionalRule>> LedgerConditionalRequired(
    std::string_view spec,size_t width){
  std::vector<LedgerConditionalRule> out;
  if(LedgerBlank(spec))return out;
  if(spec.size()>65536)return std::nullopt;
  const auto p=ParseTable(spec,'\t');
  if(!p.error.empty()||p.rows.size()>128)return std::nullopt;
  for(const auto& row:p.rows){
    if(row.size()!=3||LedgerBlank(row[1]))return std::nullopt;
    const auto trigger=LookupColumns(row[0],width,1),req=LookupColumns(row[2],width,16);
    if(!trigger||!req||std::find(req->begin(),req->end(),trigger->front())!=req->end())return std::nullopt;
    out.push_back({trigger->front(),row[1],*req});
  }
  return out;
}
// Explicit row-level checks with optional exact activation column/value.
// Syntax: left column TAB mode TAB right column [TAB condition column TAB exact value].
// No inferred correspondence, numeric/date typing, coercion or blank-equals-blank.
enum class LedgerRelationKind {kTextEq,kTextNe,kNumEq,kNumLe,kNumGe,kDateEq,kDateLe,kDateGe};
struct LedgerRelationRule {size_t left,right;LedgerRelationKind kind;size_t trigger;std::string value;};
inline std::optional<std::vector<LedgerRelationRule>> LedgerRelations(std::string_view spec,size_t width){
  std::vector<LedgerRelationRule> out;
  if(LedgerBlank(spec))return out;
  if(spec.size()>65536)return std::nullopt;
  const auto p=ParseTable(spec,'\t');
  if(!p.error.empty()||p.rows.size()>128)return std::nullopt;
  static const std::map<std::string,LedgerRelationKind> modes={
    {"文字一致",LedgerRelationKind::kTextEq},{"文字不一致",LedgerRelationKind::kTextNe},
    {"数値一致",LedgerRelationKind::kNumEq},{"数値以下",LedgerRelationKind::kNumLe},{"数値以上",LedgerRelationKind::kNumGe},
    {"日付一致",LedgerRelationKind::kDateEq},{"日付以前",LedgerRelationKind::kDateLe},{"日付以後",LedgerRelationKind::kDateGe}};
  std::set<std::tuple<size_t,size_t,LedgerRelationKind,size_t,std::string>> seen;
  for(const auto& row:p.rows){
    if(row.size()!=3&&row.size()!=5)return std::nullopt;
    auto l=LookupColumns(row[0],width,1),r=LookupColumns(row[2],width,1);
    auto k=modes.find(row[1]);if(!l||!r||l->front()==r->front()||k==modes.end())return std::nullopt;
    size_t t=width;std::string val;
    if(row.size()==5){auto c=LookupColumns(row[3],width,1);if(!c||LedgerBlank(row[4]))return std::nullopt;t=c->front();val=row[4];}
    auto key=std::make_tuple(l->front(),r->front(),k->second,t,val);
    if(seen.insert(key).second)out.push_back({l->front(),r->front(),k->second,t,std::move(val)});
  }
  return out;
}
inline std::string LedgerRelationLabel(LedgerRelationKind k){
  switch(k){
    case LedgerRelationKind::kTextEq:return "文字一致";case LedgerRelationKind::kTextNe:return "文字不一致";
    case LedgerRelationKind::kNumEq:return "数値一致";case LedgerRelationKind::kNumLe:return "数値以下";case LedgerRelationKind::kNumGe:return "数値以上";
    case LedgerRelationKind::kDateEq:return "日付一致";case LedgerRelationKind::kDateLe:return "日付以前";case LedgerRelationKind::kDateGe:return "日付以後";
  }
  return {};
}
// nullopt means not assessable, never pass (even for two empty values).
inline std::optional<bool> LedgerRelationPass(std::string_view a,std::string_view b,LedgerRelationKind k){
  if(LedgerBlank(a)||LedgerBlank(b))return {};
  if(k==LedgerRelationKind::kTextEq)return a==b;
  if(k==LedgerRelationKind::kTextNe)return a!=b;
  if(k==LedgerRelationKind::kNumEq||k==LedgerRelationKind::kNumLe||k==LedgerRelationKind::kNumGe){
    auto x=GroupDecimalParse(a),y=GroupDecimalParse(b);if(!x||!y)return {};
    const int cmp=GroupCompare(*x,*y);
    return k==LedgerRelationKind::kNumEq?cmp==0:k==LedgerRelationKind::kNumLe?cmp<=0:cmp>=0;
  }
  auto x=LatestCalendarDate(a),y=LatestCalendarDate(b);if(!x||!y)return {};
  return k==LedgerRelationKind::kDateEq?*x==*y:k==LedgerRelationKind::kDateLe?*x<=*y:*x>=*y;
}
inline LedgerAuditResult AuditLedger(std::string_view input,const LedgerAuditOptions& o) {
  LedgerAuditResult r;
  auto fail=[&](std::string e,size_t row=0){r={};r.error=std::move(e);r.error_row=row;return r;};
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t width=rows.front().size(),first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  auto columns=[&](const std::string& value,size_t limit)->std::optional<std::vector<size_t>>{
    if(LedgerBlank(value))return std::vector<size_t>{};
    return LookupColumns(value,width,limit);
  };
  const auto req=columns(o.required_columns,64),unique=columns(o.unique_columns,8);
  const auto types=LedgerRules(o.format_rules,width);
  const auto allowed=LedgerAllowedValues(o.allowed_values_tsv,width);
  const auto conditional=LedgerConditionalRequired(o.conditional_required_tsv,width);
  const auto relations=LedgerRelations(o.row_relations_tsv,width);
  if(!req||!unique)return fail("columns");
  if(!types)return fail("rules");
  if(!allowed)return fail("allowed");
  if(!conditional)return fail("conditional");
  if(!relations)return fail("relations");
  if(req->empty()&&unique->empty()&&types->empty()&&allowed->empty()&&conditional->empty()&&relations->empty())return fail("no_checks");
  if(width+3>256||rows.size()>4096)return fail("limit");
  r.input_rows=rows.size()-first;
  std::vector<std::vector<std::string>> problems(rows.size());
  std::map<TableRow,std::vector<size_t>> keys;
  struct RelationCount{size_t passed=0,failed=0,unknown=0,skipped=0;};
  std::vector<RelationCount> relation_counts(relations->size());
  auto col_text=[](size_t c){return "第"+std::to_string(c+1)+"列";};
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];auto& issue=problems[i];
    for(size_t c:*req)if(LedgerBlank(row[c])){
      issue.push_back("必須空欄:"+col_text(c));++r.missing_cells;
    }
    std::set<size_t> conditional_cols;
    for(const auto& rule:*conditional)if(row[rule.trigger]==rule.value)
      conditional_cols.insert(rule.required.begin(),rule.required.end());
    if(!conditional_cols.empty())++r.conditional_rows;
    r.conditional_cells+=conditional_cols.size();bool missing_condition=false;
    for(size_t c:conditional_cols)if(LedgerBlank(row[c])){
      issue.push_back("条件付き必須空欄:"+col_text(c));++r.conditional_missing;missing_condition=true;
    }
    if(missing_condition)++r.conditional_issue_rows;
    bool relation_issue=false;
    for(size_t ri=0;ri<relations->size();++ri){
      const auto& rule=(*relations)[ri];auto& rc=relation_counts[ri];
      const auto label=col_text(rule.left)+" "+LedgerRelationLabel(rule.kind)+" "+col_text(rule.right);
      // An empty trigger value is unknown, not an assertion that the rule is inactive.
      if(rule.trigger<width&&LedgerBlank(row[rule.trigger])){
        ++r.relations_unknown;++r.relations_checked;++rc.unknown;relation_issue=true;
        issue.push_back("列間検査の条件空欄:"+col_text(rule.trigger)+" ("+label+")");continue;
      }
      if(rule.trigger<width&&row[rule.trigger]!=rule.value){++r.relations_skipped;++rc.skipped;continue;}
      ++r.relations_checked;
      auto verdict=LedgerRelationPass(row[rule.left],row[rule.right],rule.kind);
      if(!verdict){++r.relations_unknown;++rc.unknown;relation_issue=true;issue.push_back("列間比較不能:"+label);}
      else if(!*verdict){++r.relations_failed;++rc.failed;relation_issue=true;issue.push_back("列間条件不一致:"+label);}
      else {++r.relations_passed;++rc.passed;}
    }
    if(relation_issue)++r.relations_issue_rows;
    if(!unique->empty()){
      TableRow key;bool blank_key=false,invalid_key=false;
      for(size_t c:*unique){
        if(LedgerBlank(row[c])){issue.push_back("キー空欄:"+col_text(c));blank_key=true;continue;}
        std::string_view value=row[c];
        if(o.trim_ascii_spaces)value=LedgerTrimAscii(value);
        const auto type=types->find(c);
        if(o.canonical_address_keys&&type!=types->end()&&
           (type->second=="ipv4"||type->second=="ipv6"||type->second=="mac")){
          auto canonical=LedgerAddressKey(value,type->second);
          if(!canonical){issue.push_back("キー形式不正:"+col_text(c));invalid_key=true;continue;}
          key.push_back(std::move(*canonical));
        }else key.push_back(PathAsciiFold(value,o.ignore_ascii_case));
      }
      if(blank_key)++r.missing_key_rows;
      if(invalid_key)++r.invalid_key_rows;
      if(!blank_key&&!invalid_key)keys[std::move(key)].push_back(i);
    }
    for(const auto& [c,type]:*types){
      if(LedgerBlank(row[c])){++r.blank_type_cells;continue;}
      if(!LedgerFormatValid(row[c],type)){
        issue.push_back("形式不正:"+col_text(c)+"("+type+")");++r.invalid_cells;
      }
    }
    for(const auto& [c,values]:*allowed){
      if(LedgerBlank(row[c])){++r.blank_allowed_cells;continue;}
      if(!values.contains(row[c])){issue.push_back("許可値外:"+col_text(c));++r.disallowed_cells;}
    }
  }
  for(const auto& [key,which]:keys)if(which.size()>1){
    ++r.duplicate_keys;r.duplicate_rows+=which.size();
    const auto issue="キー重複("+std::to_string(which.size())+"行)";
    for(size_t i:which)problems[i].push_back(issue);
  }
  constexpr size_t kLimit=1048576;
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';
      const auto& value=row[j];const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='"';
      for(char c:value){if(c=='"')target+='"';target+=c;if(target.size()>kLimit)return false;}
      if(quote)target+='"';
      if(target.size()>kLimit)return false;
    }return true;
  };
  if(!relations->empty()){
    if(!append(r.relations_report,{"左列","比較","右列","条件列","条件値","一致","不一致","比較不能","条件外"}))return fail("limit");
    for(size_t i=0;i<relations->size();++i){
      const auto& q=(*relations)[i];const auto& c=relation_counts[i];
      TableRow line={std::to_string(q.left+1),LedgerRelationLabel(q.kind),std::to_string(q.right+1),
        q.trigger==width?"":std::to_string(q.trigger+1),q.value,std::to_string(c.passed),std::to_string(c.failed),std::to_string(c.unknown),std::to_string(c.skipped)};
      if(!append(r.relations_report,line))return fail("limit");
    }
  }
  TableRow heading={"原表レコード","判定","確認内容"};
  if(o.header)heading.insert(heading.end(),rows.front().begin(),rows.front().end());
  else for(size_t c=0;c<width;++c)heading.push_back(col_text(c));
  if(!append(r.all,heading)||!append(r.issues,heading)||!append(r.passed,heading))return fail("limit");
  for(size_t i=first;i<rows.size();++i){
    const auto& issue=problems[i];std::string reason;
    for(const auto& msg:issue){if(!reason.empty())reason+=" / ";reason+=msg;}
    bool ok=issue.empty();if(ok)++r.ok_rows;else ++r.issue_rows;
    TableRow row={std::to_string(i+1),ok?"指定項目内OK":"要確認",std::move(reason)};
    row.insert(row.end(),rows[i].begin(),rows[i].end());
    if(!append(r.all,row)||!append(ok?r.passed:r.issues,row))return fail("limit");
  }
  return r;
}

// Automatic, descriptive column profiling before defining ledger rules.
// Counts are exact observed cells, not guessed field types or validity.
// A candidate key is only unique and nonblank IN THIS pasted sample.
struct ColumnProfile {
  size_t empty=0,whitespace=0,nonblank=0,distinct=0,duplicate_values=0,duplicate_rows=0,
         digits=0,leading_zeros=0,dates=0,ipv4=0,ipv6=0,mac=0,formula_like=0;
  bool key_candidate=false;
  std::string heading,heading_status;
};
struct ColumnProfileResult {
  std::string summary,details,error;
  std::vector<ColumnProfile> columns;
  size_t rows=0,key_candidates=0,duplicate_groups=0,blank_groups=0,error_row=0;
  bool detail_over_limit=false,formula_like=false;
};
inline ColumnProfileResult ProfileColumns(std::string_view input,bool csv,bool header){
  ColumnProfileResult r;
  auto fail=[](std::string why,size_t row=0){ColumnProfileResult x;x.error=std::move(why);x.error_row=row;return x;};
  const auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;
  const size_t first=header?1:0,width=table.front().size();
  if(table.size()<=first)return fail("empty");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  r.rows=table.size()-first;r.columns.resize(width);
  std::map<std::string,size_t> headings;
  if(header)for(const auto& h:table.front())++headings[h];
  constexpr size_t kMaxOutput=1048576;
  auto formula=[](std::string_view v){
    while(!v.empty()&&(v.starts_with(" ")||v.starts_with("\t")||v.starts_with("\r")||v.starts_with("\n")||v.starts_with("　"))){
      v.remove_prefix(v.starts_with("　")?3:1);
    }
    return !v.empty()&&std::string_view("=+-@").find(v.front())!=std::string_view::npos;
  };
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t c=0;c<row.size();++c){
      if(c)target+='\t';
      const auto& v=row[c];r.formula_like|=formula(v);
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)target+='\"';
      for(char ch:v){if(ch=='\"')target+='\"';target+=ch;if(target.size()>kMaxOutput)return false;}
      if(quote)target+='\"';
    }
    return target.size()<=kMaxOutput;
  };
  auto n=[](size_t x){return std::to_string(x);};
  if(!append(r.summary,{"列番号","列名","見出し確認","データ数","空文字","空白のみ","非空白","ユニーク値数（非空白）","重複値の種類数","重複対象行数","数字のみ","先頭ゼロ付き数字","日付形式","IPv4形式","IPv6形式","MAC形式","式に見える値","一意キー候補（貼付範囲）"}))return fail("limit");
  append(r.details,{"列番号","列名","確認区分","原値","出現件数","元レコード番号"});
  for(size_t c=0;c<width;++c){
    auto& x=r.columns[c];
    x.heading=header?table.front()[c]:"第"+n(c+1)+"列";
    x.heading_status=!header?"見出しなし":LedgerBlank(x.heading)?"空欄":headings[x.heading]>1?"同名見出し":"";
    std::map<std::string,std::vector<size_t>> groups;
    for(size_t i=first;i<table.size();++i){
      const auto& v=table[i][c];groups[v].push_back(i+1);
      if(v.empty()){++x.empty;continue;}
      if(LedgerBlank(v)){++x.whitespace;continue;}
      ++x.nonblank;
      if(LedgerFormatValid(v,"digits")){++x.digits;if(v.size()>1&&v.front()=='0')++x.leading_zeros;}
      if(LedgerFormatValid(v,"date"))++x.dates;
      if(LedgerFormatValid(v,"ipv4"))++x.ipv4;
      if(LedgerFormatValid(v,"ipv6"))++x.ipv6;
      if(LedgerFormatValid(v,"mac"))++x.mac;
      if(formula(v))++x.formula_like;
    }
    for(const auto& [value,records]:groups){
      const bool blank=LedgerBlank(value);
      if(!blank){++x.distinct;if(records.size()>1){++x.duplicate_values;x.duplicate_rows+=records.size();++r.duplicate_groups;}}
      else ++r.blank_groups;
      if((blank||records.size()>1)&&!r.detail_over_limit){
        std::string list;for(size_t record:records){if(!list.empty())list+=',';list+=n(record);}
        if(!append(r.details,{n(c+1),x.heading,value.empty()?"空文字":blank?"空白のみ":"重複値",value,n(records.size()),std::move(list)})){
          r.details.clear();r.detail_over_limit=true;
        }
      }
    }
    x.key_candidate=r.rows>=2&&x.nonblank==r.rows&&x.distinct==r.rows;
    if(x.key_candidate)++r.key_candidates;
    r.formula_like|=x.formula_like>0;
    if(!append(r.summary,{n(c+1),x.heading,x.heading_status,n(r.rows),n(x.empty),n(x.whitespace),n(x.nonblank),n(x.distinct),n(x.duplicate_values),n(x.duplicate_rows),n(x.digits),n(x.leading_zeros),n(x.dates),n(x.ipv4),n(x.ipv6),n(x.mac),n(x.formula_like),x.key_candidate?"候補":"対象外"}))return fail("limit");
  }
  return r;
}

// Candidate keys are measured only within an explicitly nominated sample
// of at most eight columns. Tuple boundaries are structural, never joined
// with a delimiter. Empty/whitespace-only components exclude a row.
struct CompositeKeyObservation {
  std::vector<size_t> columns;
  size_t blank_rows=0,distinct=0,duplicate_groups=0,duplicate_rows=0;
  bool unique=false,minimal=false;
};
struct CompositeKeyResult {
  std::vector<CompositeKeyObservation> observations;
  std::string text,error;
  size_t rows=0,minimal_candidates=0,error_row=0;
};
inline CompositeKeyResult InspectCompositeKeys(std::string_view input,bool csv,bool header,
                                                std::string_view nominated){
  CompositeKeyResult r;
  auto fail=[](std::string why,size_t row=0){CompositeKeyResult x;x.error=std::move(why);x.error_row=row;return x;};
  const auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;const size_t first=header?1:0,width=table.front().size();
  if(table.size()<=first)return fail("empty");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  auto selected=LookupColumns(nominated,width,8);
  if(!selected||selected->size()<2)return fail("columns");
  std::sort(selected->begin(),selected->end());
  r.rows=table.size()-first;
  std::set<std::vector<size_t>> unique;
  auto inspect=[&](std::vector<size_t> cols){
    CompositeKeyObservation x;x.columns=cols;
    // No string copies; comparison is lexicographic on the exact fields.
    std::map<std::array<std::string_view,3>,size_t> counts;
    for(size_t i=first;i<table.size();++i){
      std::array<std::string_view,3> key{};bool missing=false;
      for(size_t c=0;c<cols.size();++c){
        key[c]=table[i][cols[c]];
        missing|=LedgerBlank(key[c]);
      }
      if(missing)++x.blank_rows;else ++counts[key];
    }
    x.distinct=counts.size();
    for(const auto& [key,count]:counts)if(count>1){++x.duplicate_groups;x.duplicate_rows+=count;}
    x.unique=r.rows>=2&&x.blank_rows==0&&x.distinct==r.rows;
    x.minimal=x.unique;
    // All smaller subsets are evaluated before this candidate.
    if(x.unique){
      for(const auto& sub:unique)if(sub.size()<cols.size()&&
          std::includes(cols.begin(),cols.end(),sub.begin(),sub.end())){x.minimal=false;break;}
      unique.insert(cols);
    }
    if(cols.size()>1){
      if(x.minimal)++r.minimal_candidates;
      for(auto& c:x.columns)++c;
      r.observations.push_back(std::move(x));
    }
  };
  const auto& c=*selected;
  for(size_t a:c)inspect({a});
  for(size_t i=0;i<c.size();++i)for(size_t j=i+1;j<c.size();++j)inspect({c[i],c[j]});
  for(size_t i=0;i<c.size();++i)for(size_t j=i+1;j<c.size();++j)
    for(size_t k=j+1;k<c.size();++k)inspect({c[i],c[j],c[k]});
  r.text="列番号の組合せ\tデータ数\t欠損行数\tユニーク値数（非欠損）\t重複組数\t重複対象行数\t判定（貼付範囲のみ）";
  for(const auto& x:r.observations){
    r.text+='\n';for(size_t i=0;i<x.columns.size();++i){if(i)r.text+=',';r.text+=std::to_string(x.columns[i]);}
    for(size_t v:{r.rows,x.blank_rows,x.distinct,x.duplicate_groups,x.duplicate_rows})r.text+='\t'+std::to_string(v);
    r.text+='\t';r.text+=r.rows<2?"データ不足":x.minimal?"最小複合キー候補":x.unique?"より少ない列で一意":"候補外";
  }
  return r;
}

// Only a selected candidate is expanded to source rows. Structural tuple
// matching, exact source order and original values; blank components are
// a separate issue, never a shared key. Group ID = first original record.
struct CompositeKeyAuditResult {
  std::string all,issues,error;
  size_t rows=0,blank_rows=0,duplicate_rows=0,duplicate_groups=0,error_row=0;
  bool formula_like=false;
};
inline CompositeKeyAuditResult AuditCompositeKey(std::string_view input,bool csv,bool header,
                                                  std::string_view chosen){
  CompositeKeyAuditResult r;
  auto fail=[](std::string why,size_t row=0){CompositeKeyAuditResult x;x.error=std::move(why);x.error_row=row;return x;};
  const auto parsed=ParseTable(input,csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;const size_t first=header?1:0,width=table.front().size();
  if(table.size()<=first)return fail("empty");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  const auto selected=LookupColumns(chosen,width,3);
  if(!selected||selected->size()<2)return fail("columns");
  if(width+5>256)return fail("limit");
  r.rows=table.size()-first;
  std::vector<std::string> missing(table.size());
  std::vector<size_t> group_first(table.size()),group_count(table.size());
  std::map<std::array<std::string_view,3>,std::vector<size_t>> groups;
  for(size_t i=first;i<table.size();++i){
    std::array<std::string_view,3> key{};
    for(size_t k=0;k<selected->size();++k){
      const auto col=(*selected)[k];key[k]=table[i][col];
      if(LedgerBlank(key[k])){if(!missing[i].empty())missing[i]+=',';missing[i]+=std::to_string(col+1);}
    }
    if(!missing[i].empty())++r.blank_rows;
    else groups[key].push_back(i);
  }
  for(const auto& [key,indices]:groups)if(indices.size()>1){
    ++r.duplicate_groups;r.duplicate_rows+=indices.size();
    for(size_t i:indices){group_first[i]=indices.front()+1;group_count[i]=indices.size();}
  }
  auto append=[&](std::string& target,const TableRow& cells){
    constexpr size_t kLimit=1048576;
    if(!target.empty())target+='\n';
    for(size_t i=0;i<cells.size();++i){
      if(i)target+='\t';
      const auto& cell=cells[i];std::string_view v=cell;
      while(!v.empty()&&(v.starts_with("　")||std::string_view(" \t\r\n").find(v.front())!=v.npos))
        v.remove_prefix(v.starts_with("　")?3:1);
      r.formula_like|=!v.empty()&&std::string_view("=+-@").find(v.front())!=v.npos;
      const bool quote=cell.find_first_of("\t\r\n\"")!=cell.npos;
      if(quote)target+='"';
      for(char ch:cell){if(ch=='"')target+='"';target+=ch;if(target.size()>kLimit)return false;}
      if(quote)target+='"';
      if(target.size()>kLimit)return false;
    }
    return true;
  };
  TableRow heading={"原表レコード","判定","重複組の先頭レコード","重複組の行数","欠損列番号"};
  if(header)heading.insert(heading.end(),table.front().begin(),table.front().end());
  else for(size_t c=0;c<width;++c)heading.push_back("第"+std::to_string(c+1)+"列");
  if(!append(r.all,heading)||!append(r.issues,heading))return fail("limit");
  for(size_t i=first;i<table.size();++i){
    const bool absent=!missing[i].empty(),duplicate=group_count[i]>0;
    TableRow row={std::to_string(i+1),absent?"キー欠損":duplicate?"キー重複":"指定キー内一意",
      duplicate?std::to_string(group_first[i]):"",duplicate?std::to_string(group_count[i]):"",missing[i]};
    row.insert(row.end(),table[i].begin(),table[i].end());
    if(!append(r.all,row)||((absent||duplicate)&&!append(r.issues,row)))return fail("limit");
  }
  return r;
}

// Pair explicitly identified start/finish event rows. Never invent a
// missing endpoint, infer success, or guess which overlapping job ended.
struct EventPairOptions {
  bool csv=false,header=true;
  std::string key_columns="1",start_value="開始",end_value="終了";
  size_t time_column=2,event_column=3;
  int zone=1;
};
struct EventPairResult {
  std::string pairs,audit,error,total_ms;
  size_t input_rows=0,groups=0,paired=0,start_missing=0,end_missing=0,
      missing_key=0,ignored=0,invalid_time=0,held_groups=0,held_rows=0,error_row=0;
  bool formula_like=false;
};
inline EventPairResult PairEvents(std::string_view input,const EventPairOptions& o) {
  EventPairResult r;
  auto fail=[&](std::string why,size_t row=0){r={};r.error=std::move(why);r.error_row=row;return r;};
  if(input.size()>262144||o.zone<0||o.zone>2)return fail("limit");
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;
  const size_t width=rows.front().size(),first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  if(rows.size()>2048||width+4>256)return fail("limit");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  const auto keys=LookupColumns(o.key_columns,width,8);
  if(!keys||o.time_column<1||o.time_column>width||o.event_column<1||o.event_column>width||
     o.time_column==o.event_column||
     std::find(keys->begin(),keys->end(),o.time_column-1)!=keys->end()||
     std::find(keys->begin(),keys->end(),o.event_column-1)!=keys->end())return fail("columns");
  if(LedgerBlank(o.start_value)||LedgerBlank(o.end_value)||o.start_value==o.end_value||
     o.start_value.size()>128||o.end_value.size()>128)return fail("events");
  enum class State {kIgnored,kMissingKey,kBadTime,kHeld,kStartMissing,kEndMissing,kStart,kEnd};
  struct Event {size_t row;bool start;std::optional<int64_t> epoch;};
  struct Pair {size_t start,end;int64_t begin,finish;TableRow key;};
  std::map<TableRow,std::vector<Event>> groups;
  std::vector<State> status(rows.size(),State::kIgnored);
  std::vector<size_t> partner(rows.size(),0);
  std::vector<std::string> reasons(rows.size());
  std::vector<Pair> pairs;
  r.input_rows=rows.size()-first;
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];const auto& event=row[o.event_column-1];
    if(event!=o.start_value&&event!=o.end_value){++r.ignored;continue;}
    TableRow key;
    for(auto col:*keys){if(LedgerBlank(row[col]))break;key.push_back(row[col]);}
    if(key.size()!=keys->size()){status[i]=State::kMissingKey;++r.missing_key;continue;}
    auto time=IntervalEndpoint(row[o.time_column-1],o.zone);
    if(!time){status[i]=State::kBadTime;++r.invalid_time;}
    groups[std::move(key)].push_back({i,event==o.start_value,time});
  }
  r.groups=groups.size();
  GroupDecimal total;
  for(auto& [key,events]:groups){
    std::string reason;
    if(std::any_of(events.begin(),events.end(),[](auto& e){return !e.epoch;}))reason="同一キーに時刻不正";
    if(reason.empty()){
      std::sort(events.begin(),events.end(),[](auto& a,auto& b){return *a.epoch<*b.epoch;});
      for(size_t j=1;j<events.size();++j)
        if(events[j].epoch==events[j-1].epoch){reason="同時刻の開始・終了あり";break;}
      for(size_t j=1;reason.empty()&&j<events.size();++j){
        if(events[j].start==events[j-1].start){reason="開始または終了が連続";break;}
        const auto a=*events[j-1].epoch,b=*events[j].epoch;
        if(events[j-1].start&&a<0&&b>INT64_MAX+a){reason="期間が上限外";break;}
      }
    }
    if(!reason.empty()){
      ++r.held_groups;r.held_rows+=events.size();
      for(auto& e:events){if(e.epoch)status[e.row]=State::kHeld;reasons[e.row]=reason;}
      continue;
    }
    // With alternating records, an unmatched leading end and unmatched
    // trailing start may be outside the supplied log window. No guess.
    for(size_t j=0;j<events.size();++j){
      auto& e=events[j];
      if(!e.start){status[e.row]=State::kStartMissing;++r.start_missing;continue;}
      if(j+1==events.size()){status[e.row]=State::kEndMissing;++r.end_missing;continue;}
      auto& end=events[++j];status[e.row]=State::kStart;status[end.row]=State::kEnd;
      partner[e.row]=end.row+1;partner[end.row]=e.row+1;
      pairs.push_back({e.row,end.row,*e.epoch,*end.epoch,key});
      total=GroupAdd(std::move(total),GroupDecimal{false,std::to_string(*end.epoch-*e.epoch)});
    }
  }
  // Pairs appear chronologically independent of pasted row order; the
  // audit is exactly in original record order with partner record numbers.
  std::sort(pairs.begin(),pairs.end(),[](const Pair& a,const Pair& b){return a.begin!=b.begin?a.begin<b.begin:a.start<b.start;});
  r.paired=pairs.size();r.total_ms=GroupFormat(total);
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';const auto& value=row[j];
      const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='"';
      for(char c:value){if(c=='"')target+='"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='"';if(target.size()>1048576)return false;
    }return true;
  };
  TableRow pair_head={"開始レコード","終了レコード","開始原文","終了原文","開始(JST)","終了(JST)","所要時間(ms)","所要時間(H:MM:SS)"};
  for(auto col:*keys)pair_head.push_back(o.header?rows[0][col]:"第"+std::to_string(col+1)+"列");
  if(!append(r.pairs,pair_head))return fail("limit");
  for(const auto& p:pairs){
    const auto duration=p.finish-p.begin;
    TableRow row={std::to_string(p.start+1),std::to_string(p.end+1),rows[p.start][o.time_column-1],rows[p.end][o.time_column-1],
      FormatTimestamp(p.begin).jst,FormatTimestamp(p.finish).jst,TimestampDeltaMillis(duration),IntervalClock(duration)};
    row.insert(row.end(),p.key.begin(),p.key.end());
    if(!append(r.pairs,row))return fail("limit");
  }
  TableRow audit_head={"原表レコード","判定","対応レコード","補足"};
  if(o.header)audit_head.insert(audit_head.end(),rows[0].begin(),rows[0].end());
  else for(size_t c=0;c<width;++c)audit_head.push_back("第"+std::to_string(c+1)+"列");
  if(!append(r.audit,audit_head))return fail("limit");
  const char* labels[]={"対象外","キー空欄","時刻不正","保留","開始未取得","終了未取得","開始照合","終了照合"};
  for(size_t i=first;i<rows.size();++i){
    TableRow row={std::to_string(i+1),labels[static_cast<int>(status[i])],partner[i]?std::to_string(partner[i]):"",reasons[i]};
    row.insert(row.end(),rows[i].begin(),rows[i].end());
    if(!append(r.audit,row))return fail("limit");
  }
  return r;
}

// Count supplied timestamped rows in explicit JST calendar buckets. No
// assumption of observation coverage, duplicate suppression or downtime.
struct TimeBucketOptions {
  bool csv=false,header=true;
  size_t time_column=1;
  std::string group_columns;
  int zone=1,granularity=0; // hour, day, month
};
struct TimeBucketResult {
  std::string counts,audit,error;
  size_t input_rows=0,valid_rows=0,invalid_time=0,missing_group=0,buckets=0,error_row=0;
  bool formula_like=false;
};
inline TimeBucketResult CountTimeBuckets(std::string_view input,const TimeBucketOptions& o) {
  TimeBucketResult r;
  auto fail=[&](std::string error,size_t row=0){r={};r.error=std::move(error);r.error_row=row;return r;};
  if(input.size()>262144||o.zone<0||o.zone>2||o.granularity<0||o.granularity>2)return fail("limit");
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t width=rows.front().size(),first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  if(rows.size()>2048||width+3>256)return fail("limit");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  const auto keys=LedgerBlank(o.group_columns)?std::optional<std::vector<size_t>>(std::vector<size_t>{}):LookupColumns(o.group_columns,width,8);
  if(!keys||o.time_column<1||o.time_column>width||
     std::find(keys->begin(),keys->end(),o.time_column-1)!=keys->end())return fail("columns");
  struct Bin { size_t count=0;int64_t first=0,last=0; };
  std::map<TableRow,Bin> bins;
  std::vector<std::string> status(rows.size()),bucket(rows.size());
  r.input_rows=rows.size()-first;
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];
    auto ts=IntervalEndpoint(row[o.time_column-1],o.zone);
    TableRow key;bool missing=false;
    for(auto col:*keys){if(LedgerBlank(row[col]))missing=true;key.push_back(row[col]);}
    if(!ts){++r.invalid_time;status[i]="時刻不正";continue;}
    if(missing){++r.missing_group;status[i]="分類空欄";continue;}
    const auto local=FormatTimestamp(*ts).jst;
    if(local.size()<19)return fail("time");
    bucket[i]=local.substr(0,o.granularity==0?13:o.granularity==1?10:7);
    if(o.granularity==0)bucket[i]+=":00";
    key.insert(key.begin(),bucket[i]);auto& bin=bins[key];
    if(bin.count==0){bin.first=*ts;bin.last=*ts;}
    else {bin.first=std::min(bin.first,*ts);bin.last=std::max(bin.last,*ts);}
    ++bin.count;++r.valid_rows;status[i]="集計済み";
  }
  r.buckets=bins.size();
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';const auto& value=row[j];
      const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='\"';
      for(char c:value){if(c=='\"')target+='\"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='\"';if(target.size()>1048576)return false;
    }return true;
  };
  TableRow head={"期間(JST)","記録件数","最初の記録(JST)","最後の記録(JST)"};
  for(auto col:*keys)head.push_back(o.header?rows[0][col]:"第"+std::to_string(col+1)+"列");
  if(!append(r.counts,head))return fail("limit");
  for(const auto& [key,b]:bins){
    TableRow row={key[0],std::to_string(b.count),FormatTimestamp(b.first).jst,FormatTimestamp(b.last).jst};
    row.insert(row.end(),key.begin()+1,key.end());
    if(!append(r.counts,row))return fail("limit");
  }
  TableRow audit_head={"原表レコード","判定","期間(JST)"};
  if(o.header)audit_head.insert(audit_head.end(),rows[0].begin(),rows[0].end());
  else for(size_t c=0;c<width;++c)audit_head.push_back("第"+std::to_string(c+1)+"列");
  if(!append(r.audit,audit_head))return fail("limit");
  for(size_t i=first;i<rows.size();++i){
    TableRow row={std::to_string(i+1),status[i],bucket[i]};
    row.insert(row.end(),rows[i].begin(),rows[i].end());
    if(!append(r.audit,row))return fail("limit");
  }
  return r;
}

// Audit explicitly supplied schedules against explicitly supplied event rows.
// Match only mutually unique same-key candidates inside the stated window.
// Never assign an event by proximity when there is a competing candidate.
// Explicitly declared periodic recording grid, with a non-overlapping
// tolerance around each planned timestamp. Observations do not prove that
// a snapshot is recoverable or that a missing record means execution failed.
struct CadenceOptions {
  bool csv=false,header=true;
  size_t time_column=1;
  int zone=1,minutes=60,tolerance=5;
  std::string start,end;
  size_t event_column=0;  // 0 = all pasted event kinds
  std::string event_value;
};
struct CadenceResult {
  std::string schedule_rows,audit,error;
  size_t expected=0,single=0,missing=0,multiple=0,outside=0,invalid=0,
    observed=0,longest_missing=0,error_row=0;
  size_t included=0,excluded=0;
  bool formula_like=false;
};
inline CadenceResult AuditCadence(std::string_view input,const CadenceOptions& o){
  CadenceResult r;
  auto fail=[&](std::string e,size_t row=0){r={};r.error=std::move(e);r.error_row=row;return r;};
  if(o.zone<0||o.zone>2||o.minutes<1||o.minutes>10080||o.tolerance<0||o.tolerance>=o.minutes||o.tolerance*2>=o.minutes)return fail("interval");
  const auto start=IntervalEndpoint(o.start,o.zone),end=IntervalEndpoint(o.end,o.zone);
  if(!start||!end||*end<*start)return fail("window");
  if(*start<0&&*end>INT64_MAX+*start)return fail("window");
  constexpr int64_t minute=60000000000LL;
  const int64_t step=int64_t{o.minutes}*minute,tolerance=int64_t{o.tolerance}*minute,span=*end-*start;
  if(span>366LL*1440*minute||span%step||span/step>=2048)return fail("window");
  const auto parsed=ParseTable(input,o.csv?',':'\t');if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t first=o.header?1:0,width=rows.front().size();
  if(!o.time_column||o.time_column>width||width+4>256||rows.size()>2048)return fail("columns");
  if(o.event_column>width||(o.event_column&&(o.event_column==o.time_column||LedgerBlank(o.event_value)||o.event_value.size()>1024)))return fail("event");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  r.expected=static_cast<size_t>(span/step)+1;r.observed=rows.size()-first;
  std::vector<int64_t> grid;grid.reserve(r.expected);
  for(size_t i=0;i<r.expected;++i)grid.push_back(*start+static_cast<int64_t>(i)*step);
  struct Observed{std::optional<int64_t> time;size_t slot=SIZE_MAX;std::optional<int64_t> delta;bool excluded=false;};
  std::vector<Observed> items(rows.size());std::vector<std::vector<size_t>> groups(r.expected);
  auto delta=[](int64_t a,int64_t b)->std::optional<int64_t>{
    if((b>0&&a<INT64_MIN+b)||(b<0&&a>INT64_MAX+b))return {};
    return a-b;
  };
  for(size_t i=first;i<rows.size();++i){
    auto& x=items[i];
    // The caller chooses the event kind. Exact equality only: a skipped or
    // failed row is never inferred to be a successful run, and remains in
    // the audit even when omitted from the selected event kind.
    if(o.event_column&&rows[i][o.event_column-1]!=o.event_value){x.excluded=true;++r.excluded;continue;}
    ++r.included;x.time=IntervalEndpoint(rows[i][o.time_column-1],o.zone);
    if(!x.time){++r.invalid;continue;}
    const auto it=std::lower_bound(grid.begin(),grid.end(),*x.time);
    size_t j=static_cast<size_t>(it-grid.begin());
    auto check=[&](size_t k){
      auto d=delta(*x.time,grid[k]);if(!d||*d<-tolerance||*d>tolerance)return;
      x.slot=k;x.delta=d;groups[k].push_back(i);
    };
    if(j<grid.size())check(j);
    if(j>0&&x.slot==SIZE_MAX)check(j-1);
    if(x.slot==SIZE_MAX)++r.outside;
  }
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';const auto& v=row[i];const auto n=v.find_first_not_of(" \t\r\n");
      r.formula_like|=n!=v.npos&&std::string_view("=+-@").find(v[n])!=v.npos;
      const bool quote=v.find_first_of("\t\r\n\"")!=v.npos;if(quote)out+='"';
      for(char x:v){if(x=='"')out+='"';out+=x;if(out.size()>1048576)return false;}
      if(quote)out+='"';if(out.size()>1048576)return false;
    }return true;
  };
  TableRow schedule_head={"予定時刻(JST)","判定","記録件数","実績時刻原文","差(ms)","元レコード"};
  if(o.event_column){schedule_head.push_back("対象種類列");schedule_head.push_back("対象種類値");}
  if(!append(r.schedule_rows,schedule_head))return fail("limit");
  size_t streak=0;
  for(size_t j=0;j<grid.size();++j){
    const auto& found=groups[j];
    TableRow row={FormatTimestamp(grid[j]).jst,"",std::to_string(found.size()),"","",""};
    if(found.empty()){row[1]="該当記録なし";++r.missing;++streak;r.longest_missing=std::max(r.longest_missing,streak);}
    else{
      streak=0;
      if(found.size()==1){++r.single;row[1]="単一記録";size_t i=found.front();row[3]=rows[i][o.time_column-1];row[4]=TimestampDeltaMillis(*items[i].delta);row[5]=std::to_string(i+1);}
      else{++r.multiple;row[1]="複数記録・要確認";}
    }
    if(o.event_column){row.push_back(std::to_string(o.event_column));row.push_back(o.event_value);}
    if(!append(r.schedule_rows,row))return fail("limit");
  }
  TableRow head={"元レコード","判定","予定時刻(JST)","差(ms)"};
  if(o.header)head.insert(head.end(),rows.front().begin(),rows.front().end());
  else for(size_t i=0;i<width;++i)head.push_back("第"+std::to_string(i+1)+"列");
  if(!append(r.audit,head))return fail("limit");
  for(size_t i=first;i<rows.size();++i){
    const auto& x=items[i];TableRow row={std::to_string(i+1),"","",""};
    if(x.excluded)row[1]="指定種類以外・対象外";
    else if(!x.time)row[1]="時刻不正";
    else if(x.slot==SIZE_MAX)row[1]="予定枠外";
    else{row[1]=groups[x.slot].size()==1?"単一記録":"複数記録・要確認";row[2]=FormatTimestamp(grid[x.slot]).jst;row[3]=TimestampDeltaMillis(*x.delta);}
    row.insert(row.end(),rows[i].begin(),rows[i].end());if(!append(r.audit,row))return fail("limit",i+1);
  }
  return r;
}

// Compare only pasted observation times with explicit requested times.
// A listed record is not evidence of successful backup or recoverability.
// Source roles are explicit labels, not evidence that the records belong
// to one another. A repository snapshot clock is not a source-data clock.
inline constexpr std::array<std::string_view,4> kRecoveryClockRoles={
  "未分類の記録","バックアップの版","元データのスナップショット","バックアップ保存先のスナップショット"};
inline std::string RecoveryClockLabel(size_t side,int role){
  if(side>1||role<0||role>=static_cast<int>(kRecoveryClockRoles.size()))return {};
  const std::string prefix=side?"B":"A";
  return role?prefix+"（"+std::string(kRecoveryClockRoles[role])+"）":prefix;
}
struct RecoveryPointOptions {
  int zone=1;
  std::array<int,2> max_age_minutes={1440,60};
  std::array<int,2> clock_roles={0,0};
};
struct RecoveryPointResult {
  std::string text,audit,error,report,coverage,gaps;
  std::array<size_t,2> valid{},invalid{},duplicates{},within{},older{},missing{},ties{};
  size_t targets=0,invalid_targets=0,error_row=0;
  bool formula_like=false;
};
inline RecoveryPointResult CompareRecoveryPoints(std::string_view targets,
    std::string_view a,std::string_view b,const RecoveryPointOptions& o) {
  RecoveryPointResult r;
  auto fail=[&](std::string reason,size_t row=0){r={};r.error=std::move(reason);r.error_row=row;return r;};
  if(o.zone<0||o.zone>2||std::any_of(o.max_age_minutes.begin(),o.max_age_minutes.end(),
     [](int m){return m<0||m>527040;})||std::any_of(o.clock_roles.begin(),o.clock_roles.end(),
     [](int v){return v<0||v>=static_cast<int>(kRecoveryClockRoles.size());}))return fail("limits");
  const std::array<std::string,2> label={RecoveryClockLabel(0,o.clock_roles[0]),RecoveryClockLabel(1,o.clock_roles[1])};
  if((targets.empty()&&a.empty()&&b.empty())||targets.size()>262144||a.size()>262144||b.size()>262144)return fail("size");
  const auto query=targets.empty()?ParsedTable{}:ParseTable(targets,'\t');
  if(!query.error.empty()||query.rows.size()>512)return fail("targets");
  for(size_t i=0;i<query.rows.size();++i)if(query.rows[i].size()!=1)return fail("target_column",i+1);
  std::array<ParsedTable,2> src;
  const std::array<std::string_view,2> inputs={a,b};
  using Index=std::map<int64_t,std::vector<size_t>>;
  std::array<Index,2> index;
  std::array<std::vector<std::optional<int64_t>>,2> times;
  for(size_t k=0;k<2;++k){
    if(inputs[k].empty())continue;
    src[k]=ParseTable(inputs[k],'\t');
    if(!src[k].error.empty()||src[k].rows.size()>2048)return fail(k?"source_b":"source_a");
    for(size_t i=0;i<src[k].rows.size();++i){
      if(src[k].rows[i].size()!=1)return fail(k?"source_b_column":"source_a_column",i+1);
      auto at=IntervalEndpoint(src[k].rows[i][0],o.zone);times[k].push_back(at);
      if(!at){++r.invalid[k];continue;}
      auto& rows=index[k][*at];if(!rows.empty())++r.duplicates[k];
      rows.push_back(i+1);++r.valid[k];
    }
  }
  auto append=[&](std::string& text,const TableRow& row){
    if(!text.empty())text+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)text+='\t';const auto& v=row[i];const auto at=v.find_first_not_of(" \t\r\n");
      r.formula_like|=at!=v.npos&&std::string_view("=+-@").find(v[at])!=v.npos;
      bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)text+='\"';for(char c:v){if(c=='\"')text+='\"';text+=c;if(text.size()>1048576)return false;}
      if(quote)text+='\"';if(text.size()>1048576)return false;
    }return true;
  };
  if(!append(r.text,{"希望元行","希望時刻原文","希望時刻(JST)",
    label[0]+" 判定（記録のみ）",label[0]+" 時刻(JST)",label[0]+" 経過時間",label[0]+" 元行",label[0]+" 同時刻件数",
    label[1]+" 判定（記録のみ）",label[1]+" 時刻(JST)",label[1]+" 経過時間",label[1]+" 元行",label[1]+" 同時刻件数"}))return fail("limit");
  r.report="復元候補の時刻照合（貼り付けた記録のみ）\n";
  r.report+="記録時刻は復元の成功・データ内容・現在の保持を保証しません。\n";
  if(o.clock_roles[0]==3||o.clock_roles[1]==3)
    r.report+="保存先のスナップショット時刻は保存先の保護時点です。スナップショット内のバックアップ版と、実際に復元できるかは未確認です。\n";
  for(size_t i=0;i<query.rows.size();++i){
    ++r.targets;const auto& raw=query.rows[i][0];const auto at=IntervalEndpoint(raw,o.zone);
    TableRow row={std::to_string(i+1),raw,at?FormatTimestamp(*at).jst:""};
    if(!at)++r.invalid_targets;
    r.report+="\n希望"+std::to_string(i+1)+"："+(at?FormatTimestamp(*at).jst:"時刻不正")+"\n";
    for(size_t k=0;k<2;++k){
      TableRow found(5);
      if(!at)found[0]="希望時刻不正";
      else {
        auto it=index[k].upper_bound(*at);
        if(it==index[k].begin()){found[0]="以前の記録なし";++r.missing[k];}
        else {
          --it;const int64_t stamp=it->first;
          found[1]=FormatTimestamp(stamp).jst;
          found[4]=std::to_string(it->second.size());
          if(it->second.size()==1)found[3]=std::to_string(it->second.front());
          else {++r.ties[k];found[0]="同時刻複数・要確認";}
          // A prior timestamp may be across the entire civil-time range.
          // Never overflow or fabricate a duration.
          if(stamp<0&&*at>INT64_MAX+stamp)found[0]="期間上限・要確認";
          else{
            const int64_t age=*at-stamp;
            found[2]=IntervalClock(age);
            const bool within=age<=int64_t{o.max_age_minutes[k]}*60000000000LL;
            if(it->second.size()==1){found[0]=within?"指定差以内":"指定差超過";if(within)++r.within[k];else ++r.older[k];}
          }
          if(r.invalid[k])found[0]+="（不正原行あり）";
        }
      }
      r.report+=label[k]+"：";
      if(!found[1].empty())r.report+="候補 "+found[1]+"／差 "+(found[2].empty()?"未算出":found[2])+"／";
      r.report+=found[0]+"（記録との差の上限 "+std::to_string(o.max_age_minutes[k])+"分）";
      if(!found[3].empty())r.report+="／元行 "+found[3];
      if(!found[4].empty()&&found[4]!="1")r.report+="／同時刻 "+found[4]+"件";
      r.report+="\n";
      row.insert(row.end(),found.begin(),found.end());
    }
    if(r.report.size()>1048576||!append(r.text,row))return fail("limit",i+1);
  }
  // Describe only the pasted clock observations. The oldest/newest
  // observed timestamps and gaps are not a guaranteed recovery window.
  // Invalid rows and duplicate times remain explicit, never invented.
  if(!append(r.coverage,{"入力元","判定（観測時刻のみ）","有効記録","不正記録","同時刻重複","異なる時刻数","最古時刻(JST)","最新時刻(JST)","観測範囲","最大記録間隔","最大間隔開始(JST)","最大間隔終了(JST)","差の上限(分)","上限超過間隔数","期間上限要確認数"}))return fail("limit");
  if(!append(r.gaps,{"入力元","判定（観測間隔のみ）","前時刻(JST)","次時刻(JST)","記録間隔","前元行（複数時空欄）","次元行（複数時空欄）","前同時刻数","次同時刻数","差の上限(分)"}))return fail("limit");
  for(size_t k=0;k<2;++k){
    const auto& idx=index[k];
    TableRow summary(15);summary[0]=label[k];summary[2]=std::to_string(r.valid[k]);summary[3]=std::to_string(r.invalid[k]);summary[4]=std::to_string(r.duplicates[k]);summary[5]=std::to_string(idx.size());summary[12]=std::to_string(o.max_age_minutes[k]);
    if(idx.empty()){summary[1]="有効時刻なし";if(!append(r.coverage,summary))return fail("limit");continue;}
    summary[1]="貼付有効時刻の範囲（復元可否とは別）";
    if(r.invalid[k])summary[1]+="・不正原行あり";
    if(r.duplicates[k])summary[1]+="・同時刻重複あり";
    summary[6]=FormatTimestamp(idx.begin()->first).jst;summary[7]=FormatTimestamp(idx.rbegin()->first).jst;
    auto span=[](int64_t from,int64_t to)->std::optional<int64_t>{
      if(to<from||(from<0&&to>INT64_MAX+from))return std::nullopt;
      return to-from;
    };
    if(auto width=span(idx.begin()->first,idx.rbegin()->first);width)summary[8]=IntervalClock(*width);
    else summary[8]="期間上限・要確認";
    size_t over=0,overflow=0;std::optional<int64_t> largest;
    for(auto it=std::next(idx.begin());it!=idx.end();++it){
      auto before=std::prev(it);
      auto delta=span(before->first,it->first);
      TableRow row(10);row[0]=label[k];row[2]=FormatTimestamp(before->first).jst;row[3]=FormatTimestamp(it->first).jst;
      row[5]=before->second.size()==1?std::to_string(before->second.front()):"";
      row[6]=it->second.size()==1?std::to_string(it->second.front()):"";
      row[7]=std::to_string(before->second.size());row[8]=std::to_string(it->second.size());row[9]=summary[12];
      if(!delta){row[1]="期間上限・要確認";++overflow;}
      else{
        row[4]=IntervalClock(*delta);
        const bool long_gap=*delta>int64_t{o.max_age_minutes[k]}*60000000000LL;
        row[1]=long_gap?"指定差上限を超える記録間隔":"指定差上限以内の記録間隔";
        if(long_gap)++over;
        if(!largest||*delta>*largest){largest=*delta;summary[9]=row[4];summary[10]=row[2];summary[11]=row[3];}
      }
      if(!append(r.gaps,row))return fail("limit");
    }
    summary[13]=std::to_string(over);summary[14]=std::to_string(overflow);
    if(overflow){summary[9]="期間上限・要確認";summary[10].clear();summary[11].clear();}
    if(!append(r.coverage,summary))return fail("limit");
  }
  if(!append(r.audit,{"入力元","元行","時刻原文","時刻(JST)","状態","同時刻件数"}))return fail("limit");
  for(size_t k=0;k<2;++k){
    for(size_t i=0;i<times[k].size();++i){
      const auto at=times[k][i];const size_t count=at?index[k].at(*at).size():0;
      if(!append(r.audit,{label[k],std::to_string(i+1),src[k].rows[i][0],
        at?FormatTimestamp(*at).jst:"",!at?"時刻不正":count>1?"同時刻複数":"時刻記録",at?std::to_string(count):""}))return fail("limit",i+1);
    }
  }
  return r;
}

// Generate a planned schedule only from an explicitly supplied range,
// job key and fixed interval. The output is a new TSV; it is not evidence
// of real executions, and no scheduling service or input table is changed.
struct ScheduleGridResult {
  std::string text,error;size_t rows=0,rules=0,error_rule=0;bool end_on_grid=false,formula_like=false;
};
// Explicit weekdays are always interpreted in Japan time. "月〜金" is
// intentionally not a synonym for holidays; excluded dates are separate.
inline std::optional<unsigned> ScheduleWeekdays(std::string_view raw){
  if(raw=="毎日")return 127u;
  if(raw.empty())return std::nullopt;
  constexpr std::array<std::string_view,7> days={"月","火","水","木","金","土","日"};
  unsigned mask=0;
  while(true){
    const auto comma=raw.find(',');const auto token=raw.substr(0,comma);
    auto it=std::find(days.begin(),days.end(),token);
    if(it==days.end())return std::nullopt;
    const unsigned bit=1u<<static_cast<unsigned>(it-days.begin());
    if(mask&bit)return std::nullopt;
    mask|=bit;
    if(comma==raw.npos)break;
    raw.remove_prefix(comma+1);
  }
  return mask;
}
inline std::optional<std::set<std::string>> ScheduleExcludedDates(std::string_view raw){
  std::set<std::string> days;
  if(raw.empty())return days;
  while(true){
    const auto comma=raw.find(',');const auto date=raw.substr(0,comma);
    if(date.size()!=10||date[4]!='-'||date[7]!='-')return std::nullopt;
    const std::string stamp=std::string(date)+" 00:00:00+09:00";
    const auto at=IntervalEndpoint(stamp,0);
    if(!at||*at>INT64_MAX-9LL*3600000000000LL||
       FormatTimestamp(*at).jst.substr(0,10)!=date||!days.emplace(date).second||days.size()>366)return std::nullopt;
    if(comma==raw.npos)break;
    raw.remove_prefix(comma+1);
  }
  return days;
}
inline ScheduleGridResult GenerateScheduleGrid(std::string_view start,std::string_view end,
    int minutes,int zone,std::string_view job,unsigned weekday_mask=127,
    const std::set<std::string>& excluded={}){
  ScheduleGridResult r;
  auto fail=[](std::string reason){ScheduleGridResult x;x.error=std::move(reason);return x;};
  if(zone<0||zone>2||minutes<1||minutes>527040||weekday_mask==0||weekday_mask>127||job.empty()||job.size()>256||
     job.find_first_not_of(" \t\r\n")==job.npos||job.find_first_of("\t\r\n")!=job.npos||
     job.find('\0')!=job.npos)return fail("input");
  const auto first=IntervalEndpoint(start,zone),last=IntervalEndpoint(end,zone);
  if(!first||!last||*last<*first||*last>INT64_MAX-9LL*3600000000000LL||
     (*first<0&&*last>INT64_MAX+*first))return fail("time");
  const int64_t span=*last-*first,step=int64_t{minutes}*60000000000LL;
  const int64_t count=span/step+1;
  // Existing schedule audit allows 2048 records including header.
  const bool filtered=weekday_mask!=127||!excluded.empty();
  if(count>(filtered?100000:2047))return fail("rows");
  r.rules=1;r.end_on_grid=false;
  const auto pos=job.find_first_not_of(' ');r.formula_like=pos!=job.npos&&std::string_view("=+-@").find(job[pos])!=std::string_view::npos;
  std::string key;
  if(job.find('"')!=job.npos){key+='"';for(char ch:job){if(ch=='"')key+='"';key+=ch;}key+='"';}
  else key=job;
  r.text="ジョブID\t時刻";
  for(int64_t i=0;i<count;++i){
    const auto at=*first+i*step;
    constexpr int64_t day_ns=86400000000000LL;
    const int64_t local=at+9LL*3600000000000LL;
    int64_t day=local/day_ns;if(local%day_ns<0)--day;
    const unsigned weekday=static_cast<unsigned>(((day+3)%7+7)%7);
    if(!(weekday_mask&(1u<<weekday)))continue;
    const std::string stamp=FormatTimestamp(at).jst;
    if(excluded.count(stamp.substr(0,10)))continue;
    if(++r.rows>2047)return fail("rows");
    r.text+='\n'+key+'\t'+stamp;
    r.end_on_grid=at==*last;
    if(r.text.size()>262144)return fail("size");
  }
  if(r.rows==0)return fail("no_occurrence");
  return r;
}
// Multiple explicitly supplied time windows, with each planned record
// traceable to its rule. Equal timestamps for different job IDs are fine;
// overlapping schedules for the same exact ID are ambiguous and rejected.
inline ScheduleGridResult GenerateScheduleGridBatch(std::string_view rules,int zone){
  ScheduleGridResult r;
  auto fail=[](std::string reason,size_t row=0){ScheduleGridResult x;x.error=std::move(reason);x.error_rule=row;return x;};
  if(rules.empty()||rules.size()>262144||zone<0||zone>2)return fail("input");
  const auto table=ParseTable(rules,'\t');
  if(!table.error.empty()||table.rows.size()<2||table.rows.size()>33)return fail("rules");
  const TableRow basic={"ジョブID","開始時刻","終了上限時刻","間隔（分）"};
  auto week=basic;week.push_back("曜日（JST）");
  auto exceptions=week;exceptions.push_back("除外日（JST）");
  if(table.rows[0]!=basic&&table.rows[0]!=week&&table.rows[0]!=exceptions)return fail("header",1);
  const size_t width=table.rows[0].size();
  std::set<std::pair<std::string,std::string>> seen;
  r.text="ジョブID\t時刻\t予定元ルール";r.end_on_grid=true;
  for(size_t j=1;j<table.rows.size();++j){
    const auto& row=table.rows[j];
    if(row.size()!=width)return fail("columns",j+1);
    int minutes=0;const auto raw=std::string_view(row[3]);
    if(raw.empty()||raw.size()>6)return fail("interval",j+1);
    for(const char c:raw){if(c<'0'||c>'9')return fail("interval",j+1);minutes=minutes*10+c-'0';}
    const auto mask=width>=5?ScheduleWeekdays(row[4]):std::optional<unsigned>(127u);
    if(!mask)return fail("weekdays",j+1);
    const auto excluded=width==6?ScheduleExcludedDates(row[5]):std::optional<std::set<std::string>>(std::set<std::string>{});
    if(!excluded)return fail("excluded_dates",j+1);
    const auto g=GenerateScheduleGrid(row[1],row[2],minutes,zone,row[0],*mask,*excluded);
    if(!g.error.empty())return fail(g.error,j+1);
    if(g.rows>2047-r.rows)return fail("rows",j+1);
    const auto list=ParseTable(g.text,'\t');
    if(!list.error.empty()||list.rows.size()!=g.rows+1)return fail("generated",j+1);
    for(size_t i=1;i<list.rows.size();++i){
      const auto& item=list.rows[i];
      if(item.size()!=2||!seen.emplace(item[0],item[1]).second)return fail("duplicate",j+1);
      std::string key;
      if(item[0].find('"')!=item[0].npos){key+='"';for(char ch:item[0]){if(ch=='"')key+='"';key+=ch;}key+='"';}
      else key=item[0];
      r.text+='\n'+key+'\t'+item[1]+'\t'+std::to_string(j+1);
      if(r.text.size()>262144)return fail("size",j+1);
    }
    ++r.rules;r.rows+=g.rows;r.end_on_grid&=g.end_on_grid;r.formula_like|=g.formula_like;
  }
  return r;
}
struct ScheduleAuditOptions {
  bool csv_a=false,csv_b=false,header=true;
  std::string keys_a="1",keys_b="1";
  size_t time_a=2,time_b=2;
  int zone_a=1,zone_b=1,early_minutes=5,late_minutes=30;
  std::string cutoff;
  int cutoff_zone=1;
};
struct ScheduleAuditResult {
  std::string plan,actual,review,summary,gaps,checkpoints,error;
  size_t review_rows=0,plan_not_due=0,plan_in_grace=0,actual_after_cutoff=0,summary_rows=0,gap_rows=0,gap_plans=0,checkpoint_rows=0;
  bool review_limit=false,summary_limit=false,gap_limit=false,checkpoint_limit=false;
  size_t plan_rows=0,actual_rows=0,matched=0,early=0,on_time=0,late=0,
      plan_unmatched=0,actual_unmatched=0,plan_held=0,actual_held=0,
      plan_invalid=0,actual_invalid=0,plan_blank=0,actual_blank=0,error_row=0;
  bool formula_like=false;
};
inline ScheduleAuditResult AuditSchedule(std::string_view planned,std::string_view actual,
                                          const ScheduleAuditOptions& o) {
  ScheduleAuditResult r;
  auto fail=[&](std::string err,size_t row=0){r={};r.error=std::move(err);r.error_row=row;return r;};
  if(planned.size()>262144||actual.size()>262144||o.zone_a<0||o.zone_a>2||
     o.zone_b<0||o.zone_b>2||o.early_minutes<0||o.early_minutes>1440||
     o.late_minutes<0||o.late_minutes>1440)return fail("limit");
  std::optional<int64_t> cutoff;
  if(!LedgerBlank(o.cutoff)){
    cutoff=IntervalEndpoint(o.cutoff,o.cutoff_zone);
    if(o.cutoff_zone<0||o.cutoff_zone>2||!cutoff)return fail("cutoff");
  }
  const auto a=ParseTable(planned,o.csv_a?',':'\t'),b=ParseTable(actual,o.csv_b?',':'\t');
  if(!a.error.empty())return fail("A:"+a.error);
  if(!b.error.empty())return fail("B:"+b.error);
  const auto& ar=a.rows;const auto& br=b.rows;
  const size_t first=o.header?1:0;
  if(ar.empty()||br.empty()||ar.size()+br.size()<=2*first)return fail("empty");
  for(size_t side=0;side<2;++side){
    const auto& rows=side?br:ar;
    if(rows.size()>2048||rows.front().size()+7>256)return fail("limit");
    for(size_t j=0;j<rows.size();++j)
      if(rows[j].size()!=rows.front().size())return fail(side?"B:rectangle":"A:rectangle",j+1);
  }
  auto keycols=[](std::string_view keys,size_t width){
    return LedgerBlank(keys)?std::optional<std::vector<size_t>>(std::vector<size_t>{}):LookupColumns(keys,width,8);
  };
  const auto ak=keycols(o.keys_a,ar.front().size()),bk=keycols(o.keys_b,br.front().size());
  if(!ak||!bk||ak->size()!=bk->size()||o.time_a<1||o.time_a>ar.front().size()||
     o.time_b<1||o.time_b>br.front().size()||
     std::find(ak->begin(),ak->end(),o.time_a-1)!=ak->end()||
     std::find(bk->begin(),bk->end(),o.time_b-1)!=bk->end())return fail("columns");
  struct Row { std::optional<int64_t> time;size_t candidates=0,other=0;
    std::string status,reason;std::optional<int64_t> delta; };
  struct Group {std::vector<size_t> a,b;bool invalid=false;};
  std::map<TableRow,Group> groups;
  std::vector<Row> aa(ar.size()),bb(br.size());
  r.plan_rows=ar.size()-first;r.actual_rows=br.size()-first;
  auto collect=[&](const auto& rows,const auto& keys,size_t t,int zone,auto& info,bool is_actual){
    for(size_t j=first;j<rows.size();++j){
      const auto& row=rows[j];auto& x=info[j];TableRow key;
      bool blank=false;
      for(auto k:keys){if(LedgerBlank(row[k]))blank=true;key.push_back(row[k]);}
      if(is_actual&&cutoff){
        const auto observed=IntervalEndpoint(row[t-1],zone);
        if(observed&&*observed>*cutoff){
          x.time=observed;x.status="基準時刻後";x.reason="監査対象外";++r.actual_after_cutoff;continue;
        }
      }
      if(blank){x.status="キー空欄";++(is_actual?r.actual_blank:r.plan_blank);continue;}
      x.time=IntervalEndpoint(row[t-1],zone);
      auto& g=groups[key];
      (is_actual?g.b:g.a).push_back(j);
      if(!x.time){x.status="時刻不正";g.invalid=true;++(is_actual?r.actual_invalid:r.plan_invalid);}
    }
  };
  collect(ar,*ak,o.time_a,o.zone_a,aa,false);
  collect(br,*bk,o.time_b,o.zone_b,bb,true);
  const int64_t before=int64_t{o.early_minutes}*60000000000LL,after=int64_t{o.late_minutes}*60000000000LL;
  auto delta=[](int64_t x,int64_t y)->std::optional<int64_t>{
    if((y>0&&x<INT64_MIN+y)||(y<0&&x>INT64_MAX+y))return {};
    return x-y;
  };
  for(const auto& [key,g]:groups){
    if(g.invalid){
      for(auto j:g.a)if(aa[j].time){aa[j].status="保留";aa[j].reason="同一キーに時刻不正";++r.plan_held;}
      for(auto j:g.b)if(bb[j].time){bb[j].status="保留";bb[j].reason="同一キーに時刻不正";++r.actual_held;}
      continue;
    }
    for(auto i:g.a)for(auto j:g.b){
      const auto d=delta(*bb[j].time,*aa[i].time);
      if(!d||*d<-before||*d>after)continue;
      ++aa[i].candidates;aa[i].other=j;
      ++bb[j].candidates;bb[j].other=i;
    }
    for(auto i:g.a){
      auto& x=aa[i];
      if(!x.candidates){
        if(cutoff&&*cutoff<*x.time){x.status="未到来";x.reason="監査基準時刻後の予定";++r.plan_not_due;}
        else if(cutoff){
          const auto elapsed=delta(*cutoff,*x.time);
          if(elapsed&&*elapsed<after){x.status="許容時間内";x.reason="実績確認の猶予中";++r.plan_in_grace;}
          else{x.status="該当実績なし";++r.plan_unmatched;}
        }else{x.status="該当実績なし";++r.plan_unmatched;}
        continue;
      }
      auto& y=bb[x.other];
      if(x.candidates!=1||y.candidates!=1){x.status="保留";x.reason="複数の照合候補";++r.plan_held;continue;}
      x.delta=delta(*y.time,*x.time);y.delta=x.delta;
      const auto d=*x.delta;
      x.status=y.status=d<0?"早い":d>0?"遅い":"時刻一致";
      ++r.matched;if(d<0)++r.early;else if(d>0)++r.late;else ++r.on_time;
    }
    for(auto j:g.b){
      auto& y=bb[j];
      if(!y.status.empty())continue;
      if(!y.candidates){y.status="該当予定なし";++r.actual_unmatched;}
      else{y.status="保留";y.reason="複数の照合候補";++r.actual_held;}
    }
  }
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';const auto& value=row[j];
      const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='\"';
      for(char c:value){if(c=='\"')target+='\"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='\"';if(target.size()>1048576)return false;
    }return true;
  };
  auto output=[&](std::string& target,const auto& rows,const auto& info,
                  const auto& other_rows,size_t other_time,bool is_actual){
    TableRow head={"原表レコード","判定","候補数",is_actual?"予定レコード":"実績レコード",
      is_actual?"予定時刻原文":"実績時刻原文","実績－予定(ms)","補足"};
    if(o.header)head.insert(head.end(),rows[0].begin(),rows[0].end());
    else for(size_t j=0;j<rows[0].size();++j)head.push_back("第"+std::to_string(j+1)+"列");
    if(!append(target,head))return false;
    for(size_t i=first;i<rows.size();++i){
      const auto& x=info[i];const bool paired=x.delta.has_value();
      TableRow row={std::to_string(i+1),x.status,x.time&&x.reason!="同一キーに時刻不正"?std::to_string(x.candidates):"",
        paired?std::to_string(x.other+1):"",paired?other_rows[x.other][other_time-1]:"",
        paired?TimestampDeltaMillis(*x.delta):"",x.reason};
      row.insert(row.end(),rows[i].begin(),rows[i].end());
      if(!append(target,row))return false;
    }return true;
  };
  if(!output(r.plan,ar,aa,br,o.time_b,false)||!output(r.actual,br,bb,ar,o.time_a,true))return fail("limit");
  // One concise review queue across both views. Matched rows with a time
  // difference occur once (from A); never label a tolerated difference an
  // execution failure. Unpaired, held, invalid and blank rows keep their
  // own record references and raw timestamps. Full existing views remain.
  TableRow review_head={"区分","判定","予定レコード","予定時刻原文","実績レコード","実績時刻原文","実績－予定(ms)","補足"};
  for(size_t i=0;i<ak->size();++i)review_head.push_back("キー"+std::to_string(i+1));
  if(!append(r.review,review_head))r.review_limit=true;
  auto review=[&](const auto& rows,const auto& info,const auto& keys,
                  size_t time,const auto& other_rows,size_t other_time,bool actual_side){
    for(size_t i=first;i<rows.size();++i){
      const auto& x=info[i];const bool paired=x.delta.has_value();
      if(x.status=="時刻一致"||x.status=="未到来"||x.status=="許容時間内"||x.status=="基準時刻後"||(actual_side&&paired))continue;
      ++r.review_rows;
      if(r.review_limit)continue;
      TableRow row={paired?"照合済み":actual_side?"実績B":"予定A",
        x.status,actual_side?"":std::to_string(i+1),
        actual_side?"":rows[i][time-1],
        actual_side?std::to_string(i+1):paired?std::to_string(x.other+1):"",
        actual_side?rows[i][time-1]:paired?other_rows[x.other][other_time-1]:"",
        paired?TimestampDeltaMillis(*x.delta):"",
        paired?"許容範囲内の時刻差":x.reason};
      for(auto key:keys)row.push_back(rows[i][key]);
      if(!append(r.review,row)){r.review.clear();r.review_limit=true;}
    }
  };
  review(ar,aa,*ak,o.time_a,br,o.time_b,false);
  review(br,bb,*bk,o.time_b,ar,o.time_a,true);
  // Key-level report over already classified rows, not a second matcher.
  // Matched records count once per pair, from the plan. A/B counts
  // deliberately include out-of-scope/blank/invalid rows, separately shown.
  using Counts=std::array<size_t,17>;
  std::map<TableRow,Counts> by_key;
  auto summarize=[&](const auto& rows,const auto& info,const auto& keys,bool actual_side){
    for(size_t i=first;i<rows.size();++i){
      TableRow key;for(auto k:keys)key.push_back(rows[i][k]);
      auto& c=by_key[key];const auto& x=info[i];++c[actual_side?1:0];
      if(x.delta.has_value()){
        if(!actual_side){++c[2];++c[*x.delta<0?3:*x.delta>0?5:4];}
      }else if(x.status=="該当実績なし")++c[6];
      else if(x.status=="該当予定なし")++c[7];
      else if(x.status=="保留")++c[actual_side?9:8];
      else if(x.status=="時刻不正")++c[actual_side?11:10];
      else if(x.status=="キー空欄")++c[actual_side?13:12];
      else if(x.status=="未到来")++c[14];
      else if(x.status=="許容時間内")++c[15];
      else if(x.status=="基準時刻後")++c[16];
    }
  };
  summarize(ar,aa,*ak,false);summarize(br,bb,*bk,true);
  TableRow heading={"集計区分"};
  for(size_t i=0;i<ak->size();++i)heading.push_back("キー"+std::to_string(i+1));
  const TableRow labels={"予定行数","実績行数","一意照合","早い","時刻一致","遅い","実績なし","予定なし","保留A","保留B","時刻不正A","時刻不正B","キー空欄A","キー空欄B","未到来","許容時間内","基準時刻後の実績"};
  heading.insert(heading.end(),labels.begin(),labels.end());
  r.summary_rows=by_key.size();
  if(!append(r.summary,heading))r.summary_limit=true;
  for(const auto& [key,c]:by_key){
    if(r.summary_limit)break;
    const bool blank=std::any_of(key.begin(),key.end(),[](const auto& value){return LedgerBlank(value);});
    TableRow row={key.empty()?"全体":blank?"キー空欄":"キー別"};
    row.insert(row.end(),key.begin(),key.end());
    for(auto count:c)row.push_back(std::to_string(count));
    if(!append(r.summary,row)){r.summary.clear();r.summary_limit=true;}
  }
  // Consecutive recorded plan omissions by exact key, NOT outage duration.
  // Other classifications and duplicate plan times split the sequence.
  TableRow gap_head={"区分","開始予定時刻原文","終了予定時刻原文","連続予定数","開始原表レコード","終了原表レコード","対象原表レコード"};
  for(size_t i=0;i<ak->size();++i)gap_head.push_back("キー"+std::to_string(i+1));
  if(!append(r.gaps,gap_head))r.gap_limit=true;
  for(const auto& [key,g]:groups){
    if(g.invalid||g.a.empty())continue;
    auto indices=g.a;
    std::sort(indices.begin(),indices.end(),[&](size_t x,size_t y){return *aa[x].time==*aa[y].time?x<y:*aa[x].time<*aa[y].time;});
    std::vector<size_t> run;
    auto flush=[&]{
      if(run.empty())return;
      ++r.gap_rows;r.gap_plans+=run.size();
      if(!r.gap_limit){
        std::string record_ids;
        for(auto i:run){if(!record_ids.empty())record_ids+=",";record_ids+=std::to_string(i+1);}
        TableRow row={key.empty()?"全体":"キー別",ar[run.front()][o.time_a-1],ar[run.back()][o.time_a-1],
          std::to_string(run.size()),std::to_string(run.front()+1),std::to_string(run.back()+1),std::move(record_ids)};
        row.insert(row.end(),key.begin(),key.end());
        if(!append(r.gaps,row)){r.gaps.clear();r.gap_limit=true;}
      }
      run.clear();
    };
    for(size_t p=0;p<indices.size();){
      size_t end=p+1;
      while(end<indices.size()&&aa[indices[end]].time==aa[indices[p]].time)++end;
      if(end-p!=1){
        // Same-key same-time plan rows cannot establish consecutive unique
        // occurrences. Retain all in individual views and split the gap.
        flush();p=end;continue;
      }
      const auto i=indices[p];
      if(aa[i].status=="該当実績なし")run.push_back(i);else flush();
      p=end;
    }
    flush();
  }
  // Per-key operational checkpoints from the already classified rows.
  // A timestamp is an observation, never confirmation of successful execution.
  TableRow checkpoint_head={"区分","判断状態","最新実績原文","最新実績レコード","最新照合予定原文","最新照合予定レコード","対応実績原文","対応実績レコード","最古の未照合予定原文","最古の未照合予定レコード","次の未到来予定原文","次の未到来予定レコード","猶予中の予定数"};
  for(size_t i=0;i<ak->size();++i)checkpoint_head.push_back("キー"+std::to_string(i+1));
  if(!append(r.checkpoints,checkpoint_head))r.checkpoint_limit=true;
  for(const auto& [key,g]:groups){
    ++r.checkpoint_rows;
    if(r.checkpoint_limit)continue;
    using Rows=std::vector<size_t>;
    auto pick=[&](const Rows& ids,const auto& info,auto allowed,bool latest){
      Rows hits;
      for(auto i:ids){
        if(!info[i].time||!allowed(info[i]))continue;
        if(hits.empty()||(latest?*info[i].time>*info[hits.front()].time:*info[i].time<*info[hits.front()].time))hits={i};
        else if(info[i].time==info[hits.front()].time)hits.push_back(i);
      }
      return hits;
    };
    auto refs=[](const Rows& ids){
      std::string s;
      for(auto i:ids){if(!s.empty())s+=",";s+=std::to_string(i+1);}
      return s;
    };
    auto value=[](const auto& rows,const Rows& ids,size_t col){
      return ids.size()==1?rows[ids.front()][col-1]:std::string{};
    };
    Rows last,paired,paired_b,missing,future;
    size_t grace=0;
    if(!g.invalid){
      last=pick(g.b,bb,[](const auto& x){return x.status!="基準時刻後";},true);
      paired=pick(g.a,aa,[](const auto& x){return x.delta.has_value();},true);
      if(paired.size()==1)paired_b={aa[paired.front()].other};
      missing=pick(g.a,aa,[](const auto& x){return x.status=="該当実績なし";},false);
      future=pick(g.a,aa,[](const auto& x){return x.status=="未到来";},false);
      for(auto i:g.a)if(aa[i].status=="許容時間内")++grace;
    }
    const bool duplicate=last.size()>1||paired.size()>1||missing.size()>1||future.size()>1;
    TableRow row={key.empty()?"全体":"キー別",g.invalid?"保留：時刻不正":duplicate?"同時刻複数：原表確認":"記録の確認用",
      value(br,last,o.time_b),refs(last),value(ar,paired,o.time_a),refs(paired),value(br,paired_b,o.time_b),refs(paired_b),
      value(ar,missing,o.time_a),refs(missing),value(ar,future,o.time_a),refs(future),g.invalid?"":std::to_string(grace)};
    row.insert(row.end(),key.begin(),key.end());
    if(!append(r.checkpoints,row)){r.checkpoints.clear();r.checkpoint_limit=true;}
  }
  return r;
}

// Directly audit an explicit generated schedule against the supplied actual
// records. The generated table is immutable, with known schema. Respect
// the actual input's chosen key/time/format/zone and header option.
inline ScheduleAuditResult AuditGeneratedSchedule(const ScheduleGridResult& generated,
    std::string_view actual,ScheduleAuditOptions options){
  if(!generated.error.empty()||generated.text.empty()||!generated.rows){
    ScheduleAuditResult r;r.error="generated";return r;
  }
  options.csv_a=false;options.zone_a=0;options.time_a=2;
  if(generated.rules>1&&LedgerBlank(options.keys_b)){ScheduleAuditResult r;r.error="requires_job_key";return r;}
  options.keys_a=LedgerBlank(options.keys_b)?"":"1";
  std::string_view planned=generated.text;
  if(!options.header){
    const auto at=planned.find('\n');
    if(at==planned.npos){ScheduleAuditResult r;r.error="generated";return r;}
    planned.remove_prefix(at+1);
  }
  return AuditSchedule(planned,actual,options);
}

// Batch report calculations from user supplied measurements only. Keep source
// size, stored size and transferred size separate: dedup, incrementals and
// compression cannot be inferred from any of those values.
struct BackupBatchOptions {
  bool csv=false,header=true;
  size_t source=2,stored=3,transferred=4,files=5,elapsed=6;
  size_t storage_before=0,storage_after=0;
};
struct BackupBatchResult {
  std::string table,error;
  size_t rows=0,capacity_rows=0,ratio_rows=0,transfer_rows=0,file_rows=0,
      missing_rows=0,invalid_rows=0,zero_duration_rows=0,zero_basis_rows=0,error_row=0;
  size_t growth_rows=0,growth_ratio_rows=0,growth_zero_basis=0;
  bool formula_like=false;
};
inline std::optional<uint64_t> BackupBatchElapsed(std::string_view text){
  const auto valid=BackupDuration(text);
  if(valid)return valid;
  // A recorded zero is not missing. It can be printed but cannot be used
  // as a denominator. Only syntactically valid zero durations qualify.
  auto colon=text.find(':');
  if(colon<1||colon>4||text.substr(0,colon).find_first_not_of('0')!=text.npos)return {};
  const auto tail=text.substr(colon+1);
  return tail=="00"||tail=="00:00"?std::optional<uint64_t>(0):std::nullopt;
}
inline BackupBatchResult MeasureBackupTable(std::string_view input,const BackupBatchOptions& o){
  BackupBatchResult r;
  auto fail=[&](std::string err,size_t row=0){r={};r.error=std::move(err);r.error_row=row;return r;};
  if(input.size()>262144)return fail("limit");
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;const size_t first=o.header?1:0;
  if(rows.size()<=first)return fail("empty");
  const size_t width=rows.front().size();
  const bool growth=o.storage_before&&o.storage_after;
  if(rows.size()>2048||width+11+(growth?4:0)>256)return fail("limit");
  for(size_t j=0;j<rows.size();++j)if(rows[j].size()!=width)return fail("rectangle",j+1);
  const std::array<size_t,7> columns={o.source,o.stored,o.transferred,o.files,o.elapsed,o.storage_before,o.storage_after};
  std::set<size_t> used;
  for(auto col:columns)if(col&&(col>width||!used.insert(col).second))return fail("columns");
  if((o.storage_before!=0)!=(o.storage_after!=0))return fail("columns");
  if(!((o.source&&o.stored)||(o.transferred&&o.elapsed)||(o.files&&o.elapsed)||growth))return fail("columns");
  auto append=[&](std::string& target,const TableRow& row){
    if(!target.empty())target+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)target+='\t';const auto& value=row[j];
      const auto q=value.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=value.npos&&std::string_view("=+-@").find(value[q])!=value.npos;
      const bool quote=value.find_first_of("\t\r\n\"")!=value.npos;
      if(quote)target+='\"';
      for(char c:value){if(c=='\"')target+='\"';target+=c;if(target.size()>1048576)return false;}
      if(quote)target+='\"';if(target.size()>1048576)return false;
    }return true;
  };
  TableRow header={"原表レコード","計測確認","容量差(B概算)","保存容量比(%)","削減率(%)","経過秒",
    "転送(MB/s)","転送(MiB/s)","転送(Mbps)","件/秒","件/時間"};
  if(growth)header.insert(header.end(),{"保存先増減(B概算)","保存先増減(TB)","保存先増減(TiB)","前回比増減(%)"});
  if(o.header)header.insert(header.end(),rows[0].begin(),rows[0].end());
  else for(size_t j=0;j<width;++j)header.push_back("第"+std::to_string(j+1)+"列");
  if(!append(r.table,header))return fail("limit");
  r.rows=rows.size()-first;
  for(size_t i=first;i<rows.size();++i){
    const auto& row=rows[i];std::string notes;bool missing=false,invalid=false;
    auto note=[&](std::string_view text){if(!notes.empty())notes+=" / ";notes+=text;};
    auto raw=[&](size_t col,std::string_view label)->std::optional<std::string_view>{
      if(!col)return {};
      const auto value=LedgerTrimAscii(row[col-1]);
      if(LedgerBlank(value)){missing=true;note(std::string(label)+"空欄");return {};}
      return value;
    };
    auto bytes=[&](size_t col,std::string_view label)->std::optional<double>{
      const auto value=raw(col,label);if(!value)return {};
      const auto result=BackupBytes(*value);
      if(!result){invalid=true;note(std::string(label)+"不正");}
      return result;
    };
    const auto src=bytes(o.source,"元容量"),dst=bytes(o.stored,"保存容量"),sent=bytes(o.transferred,"転送容量");
    const auto before=bytes(o.storage_before,"前回保存先容量"),after=bytes(o.storage_after,"今回保存先容量");
    std::optional<uint64_t> files,seconds;
    if(const auto v=raw(o.files,"件数")){
      files=WorkUnsigned(*v,1000000000000ULL);
      if(!files){invalid=true;note("件数不正");}
    }
    if(const auto v=raw(o.elapsed,"経過時間")){
      seconds=BackupBatchElapsed(*v);
      if(!seconds){invalid=true;note("経過時間不正");}
    }
    TableRow out(growth?15:11);
    out[0]=std::to_string(i+1);
    if(src&&dst){
      ++r.capacity_rows;
      const double delta=*dst-*src;
      out[2]=BackupFormat(delta==0?0.0:delta);
      if(*src>0){
        ++r.ratio_rows;out[3]=BackupFormat(*dst / *src * 100.0);
        // Negative reduction explicitly means an increase.
        const double reduction=-delta / *src *100.0;out[4]=BackupFormat(reduction==0?0.0:reduction);
      }else{note("元容量0・比率なし");++r.zero_basis_rows;}
    }
    if(seconds){
      out[5]=std::to_string(*seconds);
      if(*seconds==0){note("経過0秒・速度なし");++r.zero_duration_rows;}
      else{
        if(sent){++r.transfer_rows;const double speed=*sent/double(*seconds);
          out[6]=BackupFormat(speed/1e6);out[7]=BackupFormat(speed/1048576.0);out[8]=BackupFormat(speed*8.0/1e6);}
        if(files){++r.file_rows;const double speed=double(*files)/double(*seconds);
          out[9]=BackupFormat(speed);out[10]=BackupFormat(speed*3600.0);}
      }
    }
    // Actual destination occupied-capacity difference is not transferred
    // size or source compression. Values can be negative (capacity fell).
    if(growth&&before&&after){
      ++r.growth_rows;double change=*after-*before;if(change==0.0)change=0.0;
      out[11]=BackupFormat(change);out[12]=BackupFormat(change/1e12);out[13]=BackupFormat(change/1099511627776.0);
      if(*before>0){++r.growth_ratio_rows;out[14]=BackupFormat(change / *before *100.0);}
      else{++r.growth_zero_basis;note("前回保存先容量0・増減率なし");}
    }
    if(missing)++r.missing_rows;
    if(invalid)++r.invalid_rows;
    out[1]=notes.empty()?"指定項目内OK":std::move(notes);
    out.insert(out.end(),row.begin(),row.end());
    if(!append(r.table,out))return fail("limit");
  }
  return r;
}

// Capacity trend from explicit observations only. Group by exact target,
// retain original records, and sort known timestamps internally. The
// scenario is conditional on the latest observed interval continuing;
// never extrapolate through duplicate/invalid observations or guess units.
struct StorageTrendOptions {
  bool csv=false,header=true;
  size_t target=1,time=2,used=3,limit=4; // zero limit column disables forecast
  int zone=1;  // explicitly selected JST when absent; 0 requires zone
  int horizon_days=30; // explicit conditional capacity planning horizon
};
struct StorageTrendResult {
  std::string summary,audit,baseline_report,scenario_report,error;
  size_t rows=0,groups=0,intervals=0,forecasts=0,reached=0,held=0,
      missing_key=0,invalid=0,tied=0,error_row=0;
  bool formula_like=false;
};
inline StorageTrendResult AnalyzeStorageTrend(std::string_view input,const StorageTrendOptions& o){
  StorageTrendResult r;
  auto fail=[&](std::string err,size_t row=0){r={};r.error=std::move(err);r.error_row=row;return r;};
  if(input.size()>262144)return fail("limit");
  const auto parsed=ParseTable(input,o.csv?',':'\t');if(!parsed.error.empty())return fail(parsed.error);
  const auto& table=parsed.rows;const size_t first=o.header?1:0;
  if(table.size()<=first)return fail("empty");
  const size_t width=table.front().size();
  if(table.size()>2048||width+8>256)return fail("limit");
  for(size_t i=0;i<table.size();++i)if(table[i].size()!=width)return fail("rectangle",i+1);
  if(!o.target||!o.time||!o.used||o.zone<0||o.zone>2||o.horizon_days<1||o.horizon_days>3650)return fail("columns");
  std::set<size_t> cols;
  for(size_t c:{o.target,o.time,o.used,o.limit})if(c&&(c>width||!cols.insert(c).second))return fail("columns");
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t j=0;j<row.size();++j){
      if(j)out+='\t';const auto& v=row[j];auto q=v.find_first_not_of(" \t\r\n");
      r.formula_like|=q!=v.npos&&std::string_view("=+-@").find(v[q])!=v.npos;
      bool quote=v.find_first_of("\t\r\n\"")!=v.npos;
      if(quote)out+='\"';for(char c:v){if(c=='\"')out+='\"';out+=c;}
      if(quote)out+='\"';if(out.size()>1048576)return false;
    }return true;
  };
  struct Obs {
    std::optional<int64_t> at;std::optional<double> used,limit;
    std::string note;size_t prev=0;std::string days,delta,rate,remaining;
  };
  std::vector<Obs> obs(table.size());std::map<std::string,std::vector<size_t>> groups;
  auto note=[](Obs& a,std::string_view v){if(!a.note.empty())a.note+=" / ";a.note+=v;};
  r.rows=table.size()-first;
  for(size_t i=first;i<table.size();++i){
    const auto& row=table[i];auto& a=obs[i];
    if(LedgerBlank(row[o.target-1])){note(a,"対象空欄");++r.missing_key;}
    else groups[row[o.target-1]].push_back(i);
    a.at=IntervalEndpoint(row[o.time-1],o.zone);
    a.used=BackupBytes(LedgerTrimAscii(row[o.used-1]));
    if(!a.at)note(a,"時刻不明・不正");
    if(!a.used)note(a,"使用容量不明・不正");
    if(!a.at||!a.used)++r.invalid;
    if(o.limit){
      const auto val=LedgerTrimAscii(row[o.limit-1]);
      if(!LedgerBlank(val)){
        a.limit=BackupBytes(val);
        if(!a.limit||*a.limit<=0){a.limit={};note(a,"上限不正");}
      }else note(a,"上限未指定");
      if(a.used&&a.limit)a.remaining=BackupFormat((*a.limit-*a.used)/1e9);
    }
  }
  r.groups=groups.size();
  constexpr long double day_ns=86400000000000.0L;
  auto elapsed=[&](int64_t a,int64_t b){return static_cast<double>((static_cast<long double>(b)-static_cast<long double>(a))/day_ns);};
  if(!append(r.summary,{"対象","判定","観測件数","最新元レコード","最新観測時刻","最新使用(GB)","最新上限(GB)","上限まで(GB)","前回との差(GB)","直近経過日","直近増加(GB/日)","全期間純増(GB/日)","条件付き上限到達目安(日後)",
      "初回元レコード","入力内の最初の観測時刻","初回使用(GB)","初回からの純増減(GB)","初回からの純増減(TB)","初回からの純増減(TiB)","初回からの経過日","初回比増減(%)"}))return fail("limit");
  // This compact view is for actual destination usage reporting. It
  // does not present the latest-interval rate as total backup growth,
  // or claim the earliest supplied measurement predates the backup.
  if(!append(r.baseline_report,{"対象","初回基準の比較判定","観測件数","初回元レコード","入力内の最初の観測時刻","初回使用(GB)","最新元レコード","最新観測時刻","最新使用(GB)","初回からの純増減(GB)","初回からの純増減(TB)","初回からの純増減(TiB)","経過日","初回比増減(%)"}))return fail("limit");
  if(!append(r.scenario_report,{"対象","使用する実測ペース","想定日数","判定","最新観測時刻","最新使用(GB)","最新上限(GB)","純増減(GB/日)","条件付き想定増減(GB)","条件付き想定使用(GB)","条件付き上限余裕(GB)","条件付き上限超過(GB)"}))return fail("limit");
  // Independent scenarios only. Do not aggregate targets or use historical
  // limits to fill absent current ones. Negative-rate scenarios below
  // zero are not meaningful and are held instead of clamped.
  auto scenario=[&](std::string_view key,std::string_view method,std::string_view held,size_t latest,std::optional<double> rate){
    TableRow row(12);row[0]=key;row[1]=method;row[2]=std::to_string(o.horizon_days);
    if(!held.empty()){row[3]=held;return append(r.scenario_report,row);}
    const auto& last=obs[latest];row[4]=table[latest][o.time-1];row[5]=BackupFormat(*last.used/1e9);
    if(last.limit)row[6]=BackupFormat(*last.limit/1e9);
    if(!rate){row[3]="観測1件・試算なし";return append(r.scenario_report,row);}
    const double gain=*rate*o.horizon_days, projected=*last.used/1e9+gain;
    if(!std::isfinite(*rate)||!std::isfinite(gain)||!std::isfinite(projected)||projected<0||projected>1e15){
      row[3]="想定値が範囲外・試算保留";return append(r.scenario_report,row);
    }
    row[7]=BackupFormat(*rate);row[8]=BackupFormat(gain);row[9]=BackupFormat(projected);
    row[3]="実測ペース継続の仮定";
    if(last.limit){const double free=*last.limit/1e9-projected;row[10]=BackupFormat(free);row[11]=BackupFormat(std::max(0.0,-free));if(free<0)row[3]="実測ペース継続の仮定・上限超過";}
    else row[3]="実測ペース継続の仮定・最新上限なし";
    return append(r.scenario_report,row);
  };
  for(auto& [key,indices]:groups){
    TableRow out(21);out[0]=key;out[2]=std::to_string(indices.size());
    TableRow report(14);report[0]=key;report[2]=out[2];
    bool bad=false,tie=false;
    for(size_t i:indices)bad|=!obs[i].at||!obs[i].used;
    std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b){return obs[a].at<obs[b].at;});
    for(size_t k=1;k<indices.size();++k){
      const auto a=indices[k-1],b=indices[k];
      if(obs[a].at&&obs[b].at&&obs[a].at==obs[b].at){tie=true;note(obs[a],"同時刻重複");note(obs[b],"同時刻重複");}
    }
    if(bad||tie){
      if(tie)++r.tied;++r.held;out[1]=bad&&tie?"時刻・容量不明と重複・保留":tie?"同時刻重複・保留":"時刻・容量不明・保留";
      for(size_t i:indices)note(obs[i],"対象全体の推移保留");
      report[1]=out[1];if(!append(r.summary,out)||!append(r.baseline_report,report)||!scenario(key,"直近区間",out[1],0,{})||!scenario(key,"入力全期間",out[1],0,{}))return fail("limit");continue;
    }
    for(size_t k=1;k<indices.size();++k){
      const auto a=indices[k-1],b=indices[k];auto& v=obs[b];
      const double days=elapsed(*obs[a].at,*v.at);
      const double gb=(*v.used-*obs[a].used)/1e9;
      v.prev=a+1;v.days=BackupFormat(days);v.delta=BackupFormat(gb==0?0:gb);
      v.rate=BackupFormat(gb/days);++r.intervals;
    }
    size_t latest=indices.back();const auto& last=obs[latest];
    out[3]=std::to_string(latest+1);out[4]=table[latest][o.time-1];out[5]=BackupFormat(*last.used/1e9);
    if(last.limit){out[6]=BackupFormat(*last.limit/1e9);out[7]=last.remaining;}
    out[8]=last.delta;out[9]=last.days;out[10]=last.rate;
    const size_t first_index=indices.front();const auto& oldest=obs[first_index];
    out[13]=std::to_string(first_index+1);out[14]=table[first_index][o.time-1];out[15]=BackupFormat(*oldest.used/1e9);
    report[3]=out[13];report[4]=out[14];report[5]=out[15];
    report[6]=out[3];report[7]=out[4];report[8]=out[5];
    if(indices.size()>=2){
      double change=*last.used-*oldest.used;if(change==0)change=0;
      const double days=elapsed(*oldest.at,*last.at);
      out[11]=BackupFormat(change/1e9/days);
      out[16]=BackupFormat(change/1e9);out[17]=BackupFormat(change/1e12);
      out[18]=BackupFormat(change/1099511627776.0);out[19]=BackupFormat(days);
      if(*oldest.used>0)out[20]=BackupFormat(change / *oldest.used * 100.0);
      for(size_t i=0;i<5;++i)report[9+i]=out[16+i];
      report[1]=*oldest.used==0?"入力内の初回基準（初回0・比率なし）":"入力内の初回基準";
    }else report[1]="観測1件・比較なし";
    if(last.limit&&*last.used>=*last.limit){out[1]="上限到達済（観測）";out[12]="0";++r.reached;}
    else if(indices.size()<2){out[1]="観測1件・推移なし";}
    else if(!last.limit){out[1]="実測推移のみ・最新上限なし";}
    else{
      const auto& prior=obs[indices[indices.size()-2]];
      const double grow=*last.used-*prior.used;
      if(grow<=0)out[1]="直近増加なし・到達目安なし";
      else{
        const double d=(*last.limit-*last.used)/grow*elapsed(*prior.at,*last.at);
        if(!std::isfinite(d)||d>365250.0)out[1]="条件付き到達目安が1000年超・表示なし";
        else{out[1]="直近増加継続を仮定した参考値";out[12]=BackupFormat(d);++r.forecasts;}
      }
    }
    std::optional<double> recent_rate,full_rate;
    if(indices.size()>=2){
      const auto& prior=obs[indices[indices.size()-2]];
      recent_rate=(*last.used-*prior.used)/1e9/elapsed(*prior.at,*last.at);
      full_rate=(*last.used-*oldest.used)/1e9/elapsed(*oldest.at,*last.at);
    }
    if(!append(r.summary,out)||!append(r.baseline_report,report)||!scenario(key,"直近区間","",latest,recent_rate)||!scenario(key,"入力全期間","",latest,full_rate))return fail("limit");
  }
  TableRow h={"原表レコード","確認","直前元レコード","経過日","使用増減(GB)","増減(GB/日)","上限まで(GB)"};
  if(o.header)h.insert(h.end(),table.front().begin(),table.front().end());
  else for(size_t c=0;c<width;++c)h.push_back("第"+std::to_string(c+1)+"列");
  if(!append(r.audit,h))return fail("limit");
  for(size_t i=first;i<table.size();++i){
    const auto& a=obs[i];TableRow row={std::to_string(i+1),a.note.empty()?"観測値":a.note,a.prev?std::to_string(a.prev):"",a.days,a.delta,a.rate,a.remaining};
    row.insert(row.end(),table[i].begin(),table[i].end());if(!append(r.audit,row))return fail("limit");
  }
  return r;
}

inline AddressExtractResult ExtractAddresses(std::string_view text) {
  using namespace address_extract;
  constexpr size_t kInputLimit=256*1024,kUniqueLimit=4096;
  AddressExtractResult result;
  if(text.size()>kInputLimit){result.error="size";return result;}
  std::map<std::pair<AddressKind,std::string>,size_t> seen;
  auto fail=[&](const char* why){result={};result.error=why;return result;};
  size_t line=1;
  for(size_t i=0;i<text.size();) {
    if(text[i]=='\r'){++line;++i;if(i<text.size()&&text[i]=='\n')++i;continue;}
    if(text[i]=='\n'){++line;++i;continue;}
    if(!Token(text[i])){++i;continue;}
    const size_t start=i;
    while(i<text.size()&&Token(text[i]))++i;
    auto token=text.substr(start,i-start);
    // Common log keys attached with a colon; not arbitrary partial tokens.
    const size_t colon=token.find(':');
    if(colon!=token.npos && colon<=7) {
      std::string label(token.substr(0,colon));
      for(char& c:label)if(c>='A'&&c<='Z')c+='a'-'A';
      constexpr std::string_view labels[]={"src","dst","ip","ipv4","ipv6","mac","gateway","peer","local","remote"};
      if(std::find(std::begin(labels),std::end(labels),label)!=std::end(labels))
        token.remove_prefix(colon+1);
    }
    auto item=Parse(token);
    // A sentence-ending ASCII period is a delimiter; do not accept a
    // malformed longer dotted token or cut an identifier into substrings.
    if(!item && token.size()>1 && token.back()=='.' &&
       token[token.size()-2]!='.') item=Parse(token.substr(0,token.size()-1));
    if(!item)continue;
    if(i<text.size() && text[i]=='/' && item->kind!=AddressKind::kMac &&
       !item->port && i+1<text.size() && Digit(text[i+1])) {
      const size_t begin=++i;
      while(i<text.size()&&Token(text[i]))++i;
      auto prefix_token=text.substr(begin,i-begin);
      if(!prefix_token.empty()&&prefix_token.back()=='.')prefix_token.remove_suffix(1);
      const auto prefix=Decimal(prefix_token,item->kind==AddressKind::kIPv4?32:128,true);
      if(!prefix)continue;
      item->text+="/"+std::to_string(*prefix);
    }
    auto key=std::make_pair(item->kind,item->text);
    auto [it,inserted]=seen.try_emplace(key,result.values.size());
    if(inserted) {
      if(result.values.size()==kUniqueLimit)return fail("count");
      result.values.push_back({item->kind,std::move(item->text),0,line,{}});
    }
    auto& entry=result.values[it->second];
    ++entry.count;
    if(entry.lines.empty()||entry.lines.back()!=line)
      entry.lines.push_back(line);
    ++result.occurrences[static_cast<size_t>(item->kind)];
  }
  return result;
}

// Local address and explicit literal redaction. No persistent mapping or network.
// Recognized address identities keep a stable label in one run; ports and
// CIDR prefix lengths stay literal. This cannot ensure full anonymization.
struct AddressMaskResult {
  std::string text,error;
  std::array<size_t,3> occurrences{},unique{};
  size_t literal_occurrences=0,literal_unique=0,merged_occurrences=0,merged_unique=0;
};
inline AddressMaskResult MaskAddresses(std::string_view text,std::string_view literal_list={}) {
  using namespace address_extract;
  AddressMaskResult r;
  auto fail=[](std::string why){AddressMaskResult v;v.error=std::move(why);return v;};
  constexpr size_t kInputLimit=256*1024,kOutputLimit=1024*1024,kUniqueLimit=4096;
  if(text.empty())return fail("empty");
  if(text.size()>kInputLimit)return fail("size");
  for(unsigned char c:text)if((c<32&&c!='\r'&&c!='\n'&&c!='\t')||c==127)return fail("control");
  constexpr std::array<std::string_view,5> markers={"<REKEY_IPv4_","<REKEY_IPv6_","<REKEY_MAC_","<REKEY_TEXT_","<REKEY_MASK_"};
  for(auto marker:markers)if(text.find(marker)!=text.npos)return fail("reserved");
  // User-supplied exact literals are opt-in, case-sensitive and never stored.
  // Preserve spaces as typed, do not treat any entry as a regular expression.
  if(literal_list.size()>16384)return fail("literals");
  std::set<std::string> literals;
  size_t lines=0;
  while(!literal_list.empty()){
    size_t end=literal_list.find('\n');
    auto line=literal_list.substr(0,end);
    if(end==literal_list.npos)literal_list={};else literal_list.remove_prefix(end+1);
    if(line.ends_with('\r'))line.remove_suffix(1);
    if(++lines>64)return fail("literals");
    if(line.empty())continue;
    if(line.size()<2||line.size()>256)return fail("literals");
    for(unsigned char c:line)if(c<32||c==127)return fail("literals");
    for(auto marker:markers)if(line.find(marker)!=line.npos)return fail("literals");
    literals.emplace(line);
  }
  struct Span {size_t first,last,kind;std::string key;};
  std::vector<Span> spans;
  constexpr size_t kSpanLimit=131072;
  for(size_t i=0;i<text.size();){
    if(!Token(text[i])){++i;continue;}
    size_t start=i;
    while(i<text.size()&&Token(text[i]))++i;
    auto token=text.substr(start,i-start);
    // Same common labels as the extraction tool. Keep the literal label.
    const size_t colon=token.find(':');
    if(colon!=token.npos&&colon<=7){
      std::string label(token.substr(0,colon));
      for(char& c:label)if(c>='A'&&c<='Z')c+='a'-'A';
      constexpr std::string_view labels[]={"src","dst","ip","ipv4","ipv6","mac","gateway","peer","local","remote"};
      if(std::find(std::begin(labels),std::end(labels),label)!=std::end(labels)){
        start+=colon+1;token.remove_prefix(colon+1);
      }
    }
    auto item=Parse(token);
    if(!item&&token.size()>1&&token.back()=='.'&&token[token.size()-2]!='.'){
      token.remove_suffix(1);item=Parse(token);
    }
    if(!item)continue;
    size_t end=start+token.size();
    // A parsed IPv4:port retains the port text, delimiter and any punctuation.
    if(item->port)end=start+token.find(':');
    if(spans.size()>=kSpanLimit)return fail("span_limit");
    spans.push_back({start,end,static_cast<size_t>(item->kind),std::move(item->text)});
  }
  for(const auto& literal:literals){
    size_t from=0;
    while(true){
      const size_t at=text.find(literal,from);
      if(at==text.npos)break;
      if(spans.size()>=kSpanLimit)return fail("span_limit");
      spans.push_back({at,at+literal.size(),3,literal});
      from=at+1;  // Overlaps must all be included to avoid partial leakage.
    }
  }
  std::sort(spans.begin(),spans.end(),[](const Span& a,const Span& b){
    if(a.first!=b.first)return a.first<b.first;
    if(a.last!=b.last)return a.last>b.last;
    return a.kind<b.kind;  // exact same span: favor canonical address
  });
  std::map<std::pair<size_t,std::string>,size_t> seen;
  std::array<size_t,5> occurrences{},unique{};
  size_t copied=0;
  for(size_t i=0;i<spans.size();){
    Span span=std::move(spans[i++]);
    size_t end=span.last;
    while(i<spans.size()&&spans[i].first<end){
      end=std::max(end,spans[i].last);++i;
    }
    if(end!=span.last){
      // An intersecting range extends past the first/longest span. Mask the
      // entire connected union, not a partial secret or partial IP.
      span.last=end;span.kind=4;span.key=std::string(text.substr(span.first,span.last-span.first));
    }
    auto key=std::make_pair(span.kind,std::move(span.key));
    auto it=seen.find(key);
    if(it==seen.end()){
      if(seen.size()>=kUniqueLimit)return fail("count");
      it=seen.emplace(std::move(key),++unique[span.kind]).first;
    }
    ++occurrences[span.kind];
    r.text.append(text.substr(copied,span.first-copied));
    r.text.append(markers[span.kind]);r.text+=std::to_string(it->second);r.text+='>';
    copied=span.last;
    if(r.text.size()>kOutputLimit)return fail("output");
  }
  for(size_t k=0;k<3;++k){r.occurrences[k]=occurrences[k];r.unique[k]=unique[k];}
  r.literal_occurrences=occurrences[3];r.literal_unique=unique[3];
  r.merged_occurrences=occurrences[4];r.merged_unique=unique[4];
  r.text.append(text.substr(copied));
  if(r.text.size()>kOutputLimit)return fail("output");
  return r;
}

// Personal rules have already passed the same native UI parser. Keep
// duplicate detection and the no-overwrite merge policy separate from Qt.
enum class PersonalRuleScope { kWhole, kSuffix, kUnits };
struct PersonalRuleEntry {
  std::string typed;
  std::string corrected;
  std::string surface;
  PersonalRuleScope scope = PersonalRuleScope::kWhole;
  bool operator==(const PersonalRuleEntry&) const = default;
};
struct PersonalRuleMerge {
  bool ok = false;
  std::vector<PersonalRuleEntry> rows;
  size_t added = 0;
  size_t duplicates = 0;
  std::vector<std::string> conflicts;
};
inline PersonalRuleMerge MergePersonalRuleTables(
    const std::vector<PersonalRuleEntry>& current,
    const std::vector<PersonalRuleEntry>& imported) {
  constexpr size_t kLimit = 300;
  PersonalRuleMerge result;
  if (current.size() > kLimit || imported.empty() || imported.size() > kLimit)
    return result;
  std::map<std::string, size_t> current_keys;
  std::set<std::string> incoming_keys;
  auto valid = [](const PersonalRuleEntry& e) {
    return !e.typed.empty() && !e.corrected.empty() &&
        e.typed.size() <= 144 && e.corrected.size() <= 144 &&
        e.surface.size() <= 144 &&
        (e.scope == PersonalRuleScope::kWhole ||
         e.scope == PersonalRuleScope::kSuffix ||
         e.scope == PersonalRuleScope::kUnits);
  };
  for (size_t i = 0; i < current.size(); ++i) {
    if (!valid(current[i]) || !current_keys.emplace(current[i].typed,i).second)
      return {};
  }
  for (const auto& e : imported) {
    if (!valid(e) || !incoming_keys.insert(e.typed).second) return {};
  }
  result.rows = current;
  for (const auto& e : imported) {
    const auto it = current_keys.find(e.typed);
    if (it == current_keys.end()) {
      if (result.rows.size() == kLimit) return {};
      result.rows.push_back(e);
      ++result.added;
    } else if (current[it->second] == e) {
      ++result.duplicates;
    } else {
      result.conflicts.push_back(e.typed);
    }
  }
  result.ok = true;
  return result;
}

// Deterministic sample of explicitly supplied records, not a network/file
// scan and not an assertion of statistical representativeness. Stable raw
// IDs, rather than row order, determine selection. Duplicate/blank IDs
// are excluded completely, never arbitrarily merged or repaired.
struct InspectionSampleOptions {
  bool csv=false,header=true;
  size_t key=1,group=0,per_group=3;
  uint32_t seed=1;
};
struct InspectionSampleResult {
  std::string selected,coverage,excluded,error;
  size_t rows=0,eligible=0,picked=0,groups=0,blank_key=0,duplicates=0,blank_group=0,shortfall=0,error_row=0;
  bool formula_like=false;
};
inline uint64_t InspectionOrder(std::string_view key,uint32_t seed) {
  // FNV-1a with fixed unsigned arithmetic and a final avalanche. It is
  // a reproducible ordering only; not a cryptographic or private identifier.
  uint64_t h=14695981039346656037ull;
  for(unsigned i=0;i<4;++i){h^=(seed>>(i*8))&255u;h*=1099511628211ull;}
  for(unsigned char c:key){h^=c;h*=1099511628211ull;}
  h^=h>>30;h*=0xbf58476d1ce4e5b9ull;h^=h>>27;h*=0x94d049bb133111ebull;return h^(h>>31);
}
inline InspectionSampleResult SampleInspectionRows(std::string_view input,const InspectionSampleOptions& o){
  InspectionSampleResult r;
  auto fail=[&](std::string reason,size_t row=0){r={};r.error=std::move(reason);r.error_row=row;return r;};
  const auto table=ParseTable(input,o.csv?',':'	');
  if(!table.error.empty())return fail(table.error);
  const auto& rows=table.rows;const size_t width=rows.front().size(),start=o.header?1:0;
  if(width+2>256||o.key<1||o.key>width||o.group>width||o.group==o.key||o.per_group<1||o.per_group>1000)return fail("columns");
  for(size_t i=0;i<rows.size();++i)if(rows[i].size()!=width)return fail("rectangle",i+1);
  std::map<std::string,size_t> frequency;
  for(size_t i=start;i<rows.size();++i)if(!LedgerBlank(rows[i][o.key-1]))++frequency[rows[i][o.key-1]];
  struct Candidate{size_t row;uint64_t order;};
  struct Group{size_t observed=0,excluded=0;std::vector<Candidate> eligible;};
  std::map<std::string,Group> groups;
  std::vector<std::string> disposition(rows.size());
  r.rows=rows.size()-start;
  for(size_t i=start;i<rows.size();++i){
    const auto& row=rows[i];const auto& key=row[o.key-1];
    const std::string group=o.group?row[o.group-1]:"全体";
    const bool no_group=o.group&&LedgerBlank(group);
    Group* g=nullptr;
    if(!no_group){g=&groups[group];++g->observed;}
    if(LedgerBlank(key)){disposition[i]="識別子空欄";++r.blank_key;}
    else if(frequency.at(key)>1){disposition[i]="識別子重複（全行除外）";++r.duplicates;}
    else if(no_group){disposition[i]="分類空欄";++r.blank_group;}
    else {g->eligible.push_back({i,InspectionOrder(key,o.seed)});++r.eligible;}
    if(g&&!disposition[i].empty())++g->excluded;
  }
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';
      const auto& v=row[i];auto k=v.find_first_not_of(" \t\r\n");
      r.formula_like|=k!=v.npos&&std::string_view("=+-@").find(v[k])!=v.npos;
      const bool q=v.find_first_of("\t\r\n\"")!=v.npos;
      if(q)out+='"';
      for(char c:v){if(c=='"')out+='"';out+=c;}
      if(q)out+='"';
      if(out.size()>1048576)return false;
    }return true;
  };
  auto heading=[&](std::string extra){TableRow h={"元レコード",std::move(extra)};
    if(o.header)h.insert(h.end(),rows.front().begin(),rows.front().end());
    else for(size_t j=0;j<width;++j)h.push_back("第"+std::to_string(j+1)+"列");return h;};
  if(!append(r.selected,heading("分類内抽出順位"))||!append(r.excluded,heading("除外理由"))||
     !append(r.coverage,{"分類","入力件数","除外件数","抽出可能件数","指定件数","抽出件数","不足数"}))return fail("limit");
  r.groups=groups.size();
  for(auto& [name,g]:groups){
    std::sort(g.eligible.begin(),g.eligible.end(),[&](const Candidate& a,const Candidate& b){
      if(a.order!=b.order)return a.order<b.order;return rows[a.row][o.key-1]<rows[b.row][o.key-1];});
    const size_t picked=std::min(o.per_group,g.eligible.size()),shortfall=o.per_group-picked;
    r.picked+=picked;r.shortfall+=shortfall;
    if(!append(r.coverage,{name,std::to_string(g.observed),std::to_string(g.excluded),std::to_string(g.eligible.size()),std::to_string(o.per_group),std::to_string(picked),std::to_string(shortfall)}))return fail("limit");
    for(size_t i=0;i<picked;++i){const auto row=g.eligible[i].row;TableRow a={std::to_string(row+1),std::to_string(i+1)};
      a.insert(a.end(),rows[row].begin(),rows[row].end());if(!append(r.selected,a))return fail("limit");}
  }
  for(size_t i=start;i<rows.size();++i)if(!disposition[i].empty()){
    TableRow a={std::to_string(i+1),disposition[i]};a.insert(a.end(),rows[i].begin(),rows[i].end());
    if(!append(r.excluded,a))return fail("limit");
  }
  return r;
}

// Reconcile a planned inspection list with explicitly recorded outcomes only.
// No outcome is inferred from absence or chosen from duplicate evidence.
struct InspectionAuditOptions {
  bool csv_plan=false,csv_evidence=false,header_plan=true,header_evidence=true;
  size_t plan_key=1,evidence_key=1,group=0,outcome=2;
};
struct InspectionAuditResult {
  std::string detail,coverage,evidence,error;
  size_t error_row=0,planned=0,evidence_rows=0,blank_evidence=0,unexpected=0,ambiguous_evidence=0;
  // success, failure, not-run, unrecognized (including blank), no record,
  // duplicate evidence, invalid plan.
  std::array<size_t,7> counts{};
  bool formula_like=false;
};
inline InspectionAuditResult AuditInspectionResults(std::string_view plan,std::string_view evidence,const InspectionAuditOptions& o){
  InspectionAuditResult r;
  auto fail=[&](std::string why,size_t row=0){r={};r.error=std::move(why);r.error_row=row;return r;};
  auto a=ParseTable(plan,o.csv_plan?',':'\t');
  auto b=ParseTable(evidence,o.csv_evidence?',':'\t');
  if(!a.error.empty())return fail("plan:"+a.error);
  if(!b.error.empty())return fail("evidence:"+b.error);
  const size_t aw=a.rows.front().size(),bw=b.rows.front().size(),as=o.header_plan?1:0,bs=o.header_evidence?1:0;
  if(aw>252||bw>254||!o.plan_key||o.plan_key>aw||o.group>aw||o.group==o.plan_key||
     !o.evidence_key||o.evidence_key>bw||!o.outcome||o.outcome>bw||o.outcome==o.evidence_key)return fail("columns");
  for(size_t i=0;i<a.rows.size();++i)if(a.rows[i].size()!=aw)return fail("plan:rectangle",i+1);
  for(size_t i=0;i<b.rows.size();++i)if(b.rows[i].size()!=bw)return fail("evidence:rectangle",i+1);
  std::map<std::string,std::vector<size_t>> ap,bp;
  for(size_t i=as;i<a.rows.size();++i)if(!LedgerBlank(a.rows[i][o.plan_key-1]))ap[a.rows[i][o.plan_key-1]].push_back(i);
  for(size_t i=bs;i<b.rows.size();++i)if(!LedgerBlank(b.rows[i][o.evidence_key-1]))bp[b.rows[i][o.evidence_key-1]].push_back(i);
  r.planned=a.rows.size()-as;r.evidence_rows=b.rows.size()-bs;
  constexpr std::array<const char*,7> labels={"成功","失敗","未実施","結果要確認","記録なし","記録重複","予定要確認"};
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)out+='\t';
      const auto& v=row[i];auto k=v.find_first_not_of(" \t\r\n");
      r.formula_like|=k!=v.npos&&std::string_view("=+-@").find(v[k])!=v.npos;
      const bool q=v.find_first_of("\t\r\n\"")!=v.npos;
      if(q)out+='"';for(char c:v){if(c=='"')out+='"';out+=c;}if(q)out+='"';
      if(out.size()>1048576)return false;
    }return true;
  };
  auto heading=[](TableRow h,const ParsedTable& t,bool header){
    if(header)h.insert(h.end(),t.rows.front().begin(),t.rows.front().end());
    else for(size_t j=0;j<t.rows.front().size();++j)h.push_back("第"+std::to_string(j+1)+"列");
    return h;
  };
  TableRow ch={"分類","分類状態","予定行数"};for(auto* x:labels)ch.push_back(x);
  if(!append(r.coverage,ch)||!append(r.detail,heading({"予定元行","判定","記録元行","記録結果（原文）"},a,o.header_plan))||
     !append(r.evidence,heading({"記録元行","対応状態"},b,o.header_evidence)))return fail("limit");
  std::map<std::pair<bool,std::string>,std::array<size_t,7>> groups;
  for(size_t i=as;i<a.rows.size();++i){
    const auto& row=a.rows[i];const auto& id=row[o.plan_key-1];
    const std::string group=o.group?row[o.group-1]:"全体";
    size_t state=6;std::string source,value;
    if(!LedgerBlank(id)&&ap.at(id).size()==1){
      auto it=bp.find(id);
      if(it==bp.end())state=4;
      else if(it->second.size()!=1)state=5;
      else{
        const size_t j=it->second.front();source=std::to_string(j+1);value=b.rows[j][o.outcome-1];
        state=value=="成功"?0:value=="失敗"?1:value=="未実施"?2:3;
      }
    }
    ++r.counts[state];++groups[{o.group&&LedgerBlank(group),group}][state];
    TableRow out={std::to_string(i+1),labels[state],source,value};out.insert(out.end(),row.begin(),row.end());
    if(!append(r.detail,out))return fail("limit");
  }
  for(size_t i=bs;i<b.rows.size();++i){
    const auto& row=b.rows[i];const auto& id=row[o.evidence_key-1];std::string state;
    if(LedgerBlank(id)){state="識別子空欄";++r.blank_evidence;}
    else if(!ap.contains(id)){state="予定外";++r.unexpected;}
    else if(ap.at(id).size()!=1||bp.at(id).size()!=1){state="重複・対応要確認";++r.ambiguous_evidence;}
    else state="予定と対応";
    TableRow out={std::to_string(i+1),state};out.insert(out.end(),row.begin(),row.end());
    if(!append(r.evidence,out))return fail("limit");
  }
  for(const auto& [key,c]:groups){
    size_t total=0;for(auto n:c)total+=n;
    TableRow row={key.second,key.first?"分類空欄":"分類あり",std::to_string(total)};
    for(auto n:c)row.push_back(std::to_string(n));
    if(!append(r.coverage,row))return fail("limit");
  }
  return r;
}

// Explicit pasted-text line-wrap reflow. No content is removed except
// nominated newline boundaries; ordinary paragraphs, structure and mixed
// technical tokens are preserved conservatively unless explicitly selected.
struct DocumentReflowOptions {
  int mode=0; // 0 Japanese, 1 English, 2 explicit no space, 3 explicit space
  size_t min_line=18;
  std::string boundaries;
};
struct DocumentReflowResult {
  std::string text,audit,error;
  size_t rows=0,joined=0,held=0,error_row=0,spaces_inserted=0;
};
inline DocumentReflowResult ReflowDocument(std::string_view input,const DocumentReflowOptions& o){
  DocumentReflowResult r;
  auto fail=[&](std::string error,size_t row=0){r={};r.error=std::move(error);r.error_row=row;return r;};
  if(o.mode<0||o.mode>3||o.min_line<1||o.min_line>200)return fail("options");
  const auto parsed=TextDiffLines(input);
  if(!parsed||parsed->empty())return fail("size/control");
  struct L{std::string_view text;std::u32string cp;bool ended;};
  std::vector<L> lines;lines.reserve(parsed->size());
  for(size_t i=0;i<parsed->size();++i){
    auto v=(*parsed)[i];const auto offsets=DiffScalarOffsets(v.value);
    if(!offsets)return fail("utf8",i+1);
    lines.push_back({v.value,TermScalars(v.value,*offsets),v.ended});
  }
  r.rows=lines.size();std::set<size_t> explicit_rows;
  if(o.mode>=2){
    if(o.boundaries.empty()||o.boundaries.size()>8192)return fail("指定行");
    std::string_view list=o.boundaries;
    auto trim=[](std::string_view s){const auto p=s.find_first_not_of(" \t");if(p==s.npos)return std::string_view{};return s.substr(p,s.find_last_not_of(" \t")-p+1);};
    auto number=[&](std::string_view raw)->std::optional<size_t>{
      raw=trim(raw);if(raw.empty())return {};size_t n=0;auto [p,ec]=std::from_chars(raw.data(),raw.data()+raw.size(),n);
      if(ec!=std::errc{}||p!=raw.data()+raw.size()||n<1||n>=lines.size())return {};
      return n;
    };
    while(!list.empty()){
      size_t comma=list.find(',');auto token=trim(list.substr(0,comma));size_t dash=token.find('-');
      const auto from=number(token.substr(0,dash)),to=dash==token.npos?from:number(token.substr(dash+1));
      if(!from||!to||*from>*to)return fail("指定行");
      for(size_t n=*from;n<=*to;++n)explicit_rows.insert(n);
      if(comma==list.npos)break;
      list.remove_prefix(comma+1);if(trim(list).empty())return fail("指定行");
    }
  }
  auto jp=[](char32_t c){return (c>=0x3041&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||c==0x3005||c==0x3006;};
  auto latin=[](char32_t c){return (c>=U'a'&&c<=U'z')||(c>=U'A'&&c<=U'Z');};
  auto hs=[](char32_t c){return c==U' '||c==U'\t'||c==0x3000;};
  auto terminal=[](char32_t c){return std::u32string_view(U"。！？.!?：:；;").find(c)!=std::u32string_view::npos;};
  auto heading=[](std::u32string_view c){
    if(c.empty())return true;
    if(std::u32string_view(U"・●○■□◆◇▶►※★☆◎△▲▼#-＊*【「（〔〈《").find(c.front())!=std::u32string_view::npos||
       (c.front()>=0x2460&&c.front()<=0x2473)||c.front()==U'('||c.front()==U'[')return true;
    auto digit=[](char32_t x){return (x>=U'0'&&x<=U'9')||(x>=0xff10&&x<=0xff19);};
    size_t n=0;while(n<c.size()&&digit(c[n]))++n;
    if(n&&n<c.size()&&std::u32string_view(U".．、)）:：").find(c[n])!=std::u32string_view::npos)return true;
    return c.size()>=3&&c.front()==U'第'&&digit(c[1]);
  };
  auto technical=[](std::string_view v){
    return v.find('\t')!=v.npos||v.find("://")!=v.npos||v.find('\\')!=v.npos||v.find('@')!=v.npos||
           v.find(char(96))!=v.npos||v.find(" = ")!=v.npos||v.find("->")!=v.npos;
  };
  r.audit="改行元行\t判定\t理由";
  for(size_t i=0;i<lines.size();++i){
    const auto& a=lines[i];r.text+=a.text;
    if(!a.ended)continue;
    if(i+1==lines.size()){r.text+='\n';continue;}
    const auto& b=lines[i+1];bool join=false;std::string reason;
    if(o.mode>=2){
      join=explicit_rows.contains(i+1);
      if(join&&(LedgerBlank(a.text)||LedgerBlank(b.text)))return fail("空行は結合不可",i+1);
      reason=join?"指定行":"指定外";
    }else if(LedgerBlank(a.text)||LedgerBlank(b.text))reason="空行・段落";
    else if(technical(a.text)||technical(b.text))reason="表・URL・パス等";
    else if(hs(a.cp.front())||hs(b.cp.front()))reason="インデント";
    else if(heading(a.cp)||heading(b.cp))reason="箇条書き・見出し候補";
    else if(a.cp.size()<o.min_line)reason="短い行";
    else if(hs(a.cp.back()))reason="行末空白";
    else if(terminal(a.cp.back()))reason="文末・見出し記号";
    else if(o.mode==0){
      const char32_t x=a.cp.back(),y=b.cp.front();
      join=(jp(x)||x==U'、'||x==U'）'||x==U'」')&&jp(y);
      reason=join?"和文の折り返し候補":"文字種が不明確";
    }else{
      // Do not repair hyphenation or split identifiers. A single space
      // is inserted between ordinary Latin text edges only.
      const char32_t x=a.cp.back(),y=b.cp.front();
      join=(latin(x)||x==U','||x==U')'||x==U'"')&&latin(y);
      reason=join?"英文の折り返し候補":"文字種・ハイフン等";
    }
    if(join){
      ++r.joined;
      if((o.mode==1||o.mode==3)&&!hs(a.cp.back())&&!hs(b.cp.front())){r.text+=' ';++r.spaces_inserted;}
    }else{r.text+='\n';++r.held;}
    r.audit+='\n';r.audit+=std::to_string(i+1);r.audit+=join?"\t結合\t":"\t保持\t";r.audit+=reason;
    if(r.text.size()>524288||r.audit.size()>524288)return fail("limit");
  }
  return r;
}


// Convert explicitly labeled, pasted text records to a table. No regex,
// parsing of commands, remote/device reads, guessed record boundaries,
// multiline reconstruction, or duplicate-value selection.
struct RecordFieldsOptions {
  int delimiter=0; // 0 colon, 1 full-width colon, 2 equals, 3 tab
  bool marker_mode=false,strip_separator_space=false;
  std::string marker;
};
struct RecordFieldsResult {
  std::string table,field_audit,line_audit,error;
  size_t records=0,fields=0,values=0,empty=0,missing=0,duplicate_fields=0,
         duplicate_lines=0,unknown=0,unparsed=0,separators=0,error_row=0;
  bool formula_like=false;
};
inline RecordFieldsResult ExtractRecordFields(std::string_view input,std::string_view field_list,
                                              const RecordFieldsOptions& o={}){
  RecordFieldsResult r;
  auto fail=[](std::string reason,size_t row=0){RecordFieldsResult f;f.error=std::move(reason);f.error_row=row;return f;};
  constexpr std::string_view delimiters[]={":","：","=","\t"};
  if(o.delimiter<0||o.delimiter>3)return fail("区切り");
  const auto delimiter=delimiters[o.delimiter];
  const auto rows=TextDiffLines(input),labels=TextDiffLines(field_list);
  if(!rows||!labels||rows->empty()||labels->empty()||field_list.size()>8192||
     !DiffScalarOffsets(input)||!DiffScalarOffsets(field_list))return fail("入力・文字コード");
  if(o.marker_mode&&(o.marker.empty()||o.marker.size()>256||o.marker.find_first_of("\r\n")!=o.marker.npos||
      LedgerBlank(o.marker)||!DiffScalarOffsets(o.marker)||!TextDiffLines(o.marker)))return fail("レコード区切り");
  std::vector<std::string> fields;
  std::map<std::string,size_t> key_index;
  for(size_t i=0;i<labels->size();++i){
    const auto key=TextDiffKey((*labels)[i].value,true);
    if(key.empty())continue;
    if(key.size()>128||key.find(delimiter)!=key.npos||key.find('\t')!=key.npos||
       LedgerBlank(key)||fields.size()==32||
       !key_index.emplace(std::string(key),fields.size()).second)return fail("項目名",i+1);
    fields.emplace_back(key);
  }
  if(fields.empty())return fail("項目名");
  r.fields=fields.size();
  auto append=[&](std::string& out,const TableRow& row){
    if(!out.empty())out+='\n';
    for(size_t k=0;k<row.size();++k){
      if(k)out+='\t';const auto& v=row[k];const auto start=v.find_first_not_of(" \t\r\n");
      r.formula_like|=start!=v.npos&&std::string_view("=+-@").find(v[start])!=v.npos;
      const bool quoted=v.find_first_of("\t\r\n\"")!=v.npos;if(quoted)out+='"';
      for(char c:v){if(c=='"')out+='"';out+=c;if(out.size()>1048576)return false;}
      if(quoted)out+='"';if(out.size()>1048576)return false;
    }return true;
  };
  TableRow header={"レコード","元開始行","元終了行"};
  header.insert(header.end(),fields.begin(),fields.end());
  if(!append(r.table,header)||!append(r.field_audit,{"レコード","項目","状態","出現数","元行","抽出値"})||
     !append(r.line_audit,{"レコード","元行","状態","項目","抽出値","原文"}))return fail("容量");
  struct Found{size_t line;std::string value;};
  std::vector<std::vector<Found>> occurrences(fields.size());
  struct Raw{size_t line;int field=-1;std::string label,value,raw;};
  std::vector<Raw> raw;
  size_t start=0,end=0;
  auto flush=[&](){
    if(raw.empty())return true;
    ++r.records;const auto id=std::to_string(r.records);
    TableRow row={id,std::to_string(start),std::to_string(end)};
    for(size_t k=0;k<fields.size();++k){
      auto& found=occurrences[k];std::string state,lines,value;
      if(found.empty()){state="未記録";++r.missing;}
      else if(found.size()>1){state="重複・不採用";++r.duplicate_fields;r.duplicate_lines+=found.size();}
      else{value=found.front().value;if(value.empty()){state="記録あり・空欄";++r.empty;}else{state="記録あり";++r.values;}}
      for(const auto& f:found){if(!lines.empty())lines+=',';lines+=std::to_string(f.line);}
      row.push_back(value);
      if(!append(r.field_audit,{id,fields[k],state,std::to_string(found.size()),lines,value}))return false;
    }
    if(!append(r.table,row))return false;
    for(const auto& line:raw){
      std::string state;
      if(line.field==-2){state="未解析行";++r.unparsed;}
      else if(line.field<0){state="未指定項目";++r.unknown;}
      else if(occurrences[static_cast<size_t>(line.field)].size()>1)state="重複・不採用";
      else state=line.value.empty()?"記録あり・空欄":"抽出";
      if(!append(r.line_audit,{id,std::to_string(line.line),state,line.label,line.value,line.raw}))return false;
    }
    for(auto& found:occurrences)found.clear();raw.clear();start=end=0;return true;
  };
  for(size_t i=0;i<rows->size();++i){
    const auto line=(*rows)[i].value;
    const bool blank=LedgerBlank(line);
    const bool split=o.marker_mode?line==o.marker:blank;
    if(split){
      if(!flush())return fail("容量",i+1);
      ++r.separators;
      if(!append(r.line_audit,{"",std::to_string(i+1),"区切り行","","",std::string(line)}))return fail("容量",i+1);
      continue;
    }
    // In explicit-marker mode blank lines remain audited raw lines of
    // the current record, never silently split or attach to a value.
    if(start==0)start=i+1;end=i+1;
    Raw entry{i+1,-2,{}, {},std::string(line)};
    const auto pos=line.find(delimiter);
    if(pos!=line.npos){
      const auto key=TextDiffKey(line.substr(0,pos),true);
      auto value=line.substr(pos+delimiter.size());
      if(o.strip_separator_space&&value.starts_with(" "))value.remove_prefix(1);
      if(!key.empty()&&!LedgerBlank(key)){
        entry.label=std::string(key);entry.value=std::string(value);
        const auto it=key_index.find(entry.label);
        if(it!=key_index.end()){
          entry.field=static_cast<int>(it->second);
          occurrences[it->second].push_back({i+1,entry.value});
        }else entry.field=-1;
      }
    }
    raw.push_back(std::move(entry));
  }
  if(!flush())return fail("容量");
  if(r.records==0)return fail("レコードなし");
  return r;
}

// Compare dotted numeric version components in user-provided inventory.
// Never ask a host for its version, infer an installation, or interpret a
// vendor's non-numeric release naming as a numeric version.
struct InventoryVersion {
  std::array<std::string,4> part;
  size_t precision=0;
};
inline std::optional<InventoryVersion> ParseInventoryVersion(std::string_view raw) {
  raw=LedgerTrimAscii(raw);
  if(raw.empty()||raw.size()>84)return std::nullopt;
  InventoryVersion v;v.part.fill("0");
  while(!raw.empty()){
    if(v.precision==v.part.size())return std::nullopt;
    const auto dot=raw.find('.');
    const auto p=raw.substr(0,dot);
    if(p.empty()||p.size()>20||!std::all_of(p.begin(),p.end(),[](char ch){return ch>='0'&&ch<='9';}))return std::nullopt;
    const auto first=p.find_first_not_of('0');
    v.part[v.precision++]=first==p.npos?"0":std::string(p.substr(first));
    if(dot==raw.npos)break;
    raw.remove_prefix(dot+1);if(raw.empty())return std::nullopt;
  }
  return v;
}
inline int CompareInventoryVersions(const InventoryVersion& a,const InventoryVersion& b){
  for(size_t i=0;i<a.part.size();++i){
    const auto& x=a.part[i];const auto& y=b.part[i];
    if(x.size()!=y.size())return x.size()<y.size()?-1:1;
    if(x!=y)return x<y?-1:1;
  }
  return 0;
}
struct VersionInventoryOptions{
  bool csv=false,header=true,zero_pad=false;
  size_t name_column=2,version_column=3;
};
struct VersionInventoryResult{
  std::string all,issues,summary,error;
  size_t rows=0,passed=0,older=0,newer=0,missing=0,invalid=0,precision=0,unlisted=0,
         blank_name=0,unobserved=0,error_row=0;
  bool formula_like=false;
};
inline VersionInventoryResult AuditVersionInventory(std::string_view input,std::string_view rules,
                                                     const VersionInventoryOptions& o={}){
  VersionInventoryResult r;
  auto fail=[](std::string why,size_t row=0){VersionInventoryResult f;f.error=std::move(why);f.error_row=row;return f;};
  if(input.size()>262144||rules.size()>262144||!DiffScalarOffsets(input)||!DiffScalarOffsets(rules))return fail("容量・文字コード");
  const auto a=ParseTable(input,o.csv?',':'\t'),b=ParseTable(rules,'\t');
  if(!a.error.empty())return fail("実績："+a.error);
  if(!b.error.empty())return fail("基準："+b.error);
  const size_t first=o.header?1:0,width=a.rows.front().size();
  if(a.rows.size()<=first||!o.name_column||!o.version_column||o.name_column==o.version_column||
      o.name_column>width||o.version_column>width)return fail("実績の列指定");
  for(size_t i=0;i<a.rows.size();++i)if(a.rows[i].size()!=width)return fail("実績の列数",i+1);
  struct Rule{std::string name,mode,target;InventoryVersion v;size_t row;std::array<size_t,6> counts{};};
  std::vector<Rule> policies;std::map<std::string,size_t> ids;
  for(size_t i=0;i<b.rows.size();++i){
    const auto& row=b.rows[i];
    if(row.size()!=3||LedgerBlank(row[0])||row[0].size()>512||
        (row[1]!="="&&row[1]!=">="&&row[1]!="<="))return fail("基準の製品名・比較方法・版",i+1);
    const auto v=ParseInventoryVersion(row[2]);
    if(!v||!ids.emplace(row[0],policies.size()).second)return fail("基準の版形式または製品名重複",i+1);
    policies.push_back({row[0],row[1],row[2],*v,i+1,{}});
  }
  constexpr size_t limit=1048576;
  auto append=[&](std::string& dest,const TableRow& row){
    if(!dest.empty())dest+='\n';
    for(size_t c=0;c<row.size();++c){
      if(c)dest+='\t';const auto& x=row[c];
      auto vv=std::string_view(x);
      while(!vv.empty()&&(vv.starts_with(" ")||vv.starts_with("\t")||vv.starts_with("\r")||vv.starts_with("\n")||vv.starts_with("　")))
        vv.remove_prefix(vv.starts_with("　")?3:1);
      r.formula_like|=!vv.empty()&&std::string_view("=+-@").find(vv.front())!=std::string_view::npos;
      const bool quote=x.find_first_of("\t\r\n\"")!=x.npos;if(quote)dest+='"';
      for(char ch:x){if(ch=='"')dest+='"';dest+=ch;if(dest.size()>limit)return false;}
      if(quote)dest+='"';if(dest.size()>limit)return false;
    }return true;
  };
  auto n=[](size_t x){return std::to_string(x);};
  TableRow headings={"実績元レコード","判定","基準元レコード","比較方法","基準版"};
  for(size_t c=0;c<width;++c)headings.push_back(o.header?a.rows.front()[c]:"元第"+n(c+1)+"列");
  if(!append(r.all,headings)||!append(r.issues,headings)||
     !append(r.summary,{"製品名","基準元レコード","比較方法","基準版","実績記録数","一致・範囲内","基準より古い","基準より新しい","版未記録","版形式未対応","桁数不一致","記録状態"}))return fail("容量");
  for(size_t i=first;i<a.rows.size();++i){
    const auto& row=a.rows[i];const auto& name=row[o.name_column-1];const auto& raw=row[o.version_column-1];
    const auto found=ids.find(name);std::string status,ref,mode,target;bool passed=false;
    ++r.rows;
    if(LedgerBlank(name)){status="製品名未記録";++r.blank_name;}
    else if(found==ids.end()){status="基準未登録";++r.unlisted;}
    else{
      auto& p=policies[found->second];ref=n(p.row);mode=p.mode;target=p.target;
      if(LedgerBlank(raw)){status="版未記録";++r.missing;++p.counts[3];}
      else if(const auto v=ParseInventoryVersion(raw);!v){status="版形式未対応";++r.invalid;++p.counts[4];}
      else if(!o.zero_pad&&v->precision!=p.v.precision){status="桁数不一致・保留";++r.precision;++p.counts[5];}
      else{
        const int cmp=CompareInventoryVersions(*v,p.v);
        if(cmp==0||(p.mode==">="&&cmp>0)||(p.mode=="<="&&cmp<0)){
          status="基準内";++r.passed;++p.counts[0];passed=true;
        }else if(cmp<0){status="基準より古い";++r.older;++p.counts[1];}
        else{status="基準より新しい";++r.newer;++p.counts[2];}
      }
    }
    TableRow out={n(i+1),status,ref,mode,target};out.insert(out.end(),row.begin(),row.end());
    if(!append(r.all,out)||(!passed&&!append(r.issues,out)))return fail("容量",i+1);
  }
  for(const auto& p:policies){
    size_t total=0;for(auto c:p.counts)total+=c;
    if(!total)++r.unobserved;
    TableRow row={p.name,n(p.row),p.mode,p.target,n(total)};
    for(auto c:p.counts)row.push_back(n(c));
    row.push_back(total?"記録あり":"実績記録なし");
    if(!append(r.summary,row))return fail("容量",p.row);
  }
  return r;
}

// Exact decimal byte calculations from pasted values, never measurement
// of a file, filesystem or live NAS. Six fractional digits retained from
// input. Decimal TB and binary TiB are distinct; no implicit unit guessing.
struct CapacityUnit{std::string_view label;uint64_t factor;};
inline constexpr CapacityUnit kCapacityUnits[]={
    {"B",1},{"KB",1000},{"MB",1000000},{"GB",1000000000},{"TB",1000000000000ULL},
    {"PB",1000000000000000ULL},{"KiB",1024},{"MiB",1048576},{"GiB",1073741824},
    {"TiB",1099511627776ULL},{"PiB",1125899906842624ULL}};
inline const CapacityUnit* CapacityUnitFor(std::string_view s){
  if(s=="kB")s="KB";
  for(const auto& u:kCapacityUnits)if(s==u.label)return &u;
  return nullptr;
}
inline std::optional<GroupDecimal> ParseCapacityMagnitude(std::string_view raw){
  raw=LedgerTrimAscii(raw);
  if(raw.empty()||raw.size()>36)return std::nullopt;
  const auto dot=raw.find('.');
  const auto whole=raw.substr(0,dot);
  const auto fraction=dot==raw.npos?std::string_view{}:raw.substr(dot+1);
  if(whole.empty()||(dot!=raw.npos&&fraction.empty())||fraction.size()>6||
      !std::all_of(fraction.begin(),fraction.end(),[](char c){return c>='0'&&c<='9';}))return std::nullopt;
  std::string digits;
  size_t start=0;bool comma=whole.find(',')!=whole.npos;
  for(;;){
    const auto next=whole.find(',',start);auto part=whole.substr(start,next==whole.npos?whole.npos:next-start);
    if(part.empty()||(comma&&((start==0&&part.size()>3)||(start!=0&&part.size()!=3)))||
      !std::all_of(part.begin(),part.end(),[](char c){return c>='0'&&c<='9';}))return std::nullopt;
    digits.append(part);
    if(next==whole.npos)break;
    start=next+1;
  }
  if(digits.size()>20)return std::nullopt;
  if(dot!=raw.npos){digits+='.';digits+=fraction;}
  return GroupDecimalParse(digits);
}
inline GroupDecimal CapacityMultiply(const GroupDecimal& n,uint64_t factor){
  // factor <= 2^50; nine times factor plus carry fits uint64.
  std::string rev;uint64_t carry=0;
  for(auto it=n.digits.rbegin();it!=n.digits.rend();++it){
    const uint64_t v=static_cast<uint64_t>(*it-'0')*factor+carry;
    rev+=static_cast<char>('0'+v%10);carry=v/10;
  }
  while(carry){rev+=static_cast<char>('0'+carry%10);carry/=10;}
  while(rev.size()>1&&rev.back()=='0')rev.pop_back();
  std::reverse(rev.begin(),rev.end());
  return {false,std::move(rev)};
}
inline std::pair<GroupDecimal,bool> CapacityDivide(const GroupDecimal& n,uint64_t factor){
  // Divide scaled integer digits. Half-up to six decimal places, and keep
  // the remainder flag so a rounded display is never called exact.
  std::string digits;uint64_t rem=0;
  for(char ch:n.digits){const uint64_t v=rem*10+static_cast<uint64_t>(ch-'0');
    digits+=static_cast<char>('0'+v/factor);rem=v%factor;}
  const auto first=digits.find_first_not_of('0');
  GroupDecimal q{false,first==digits.npos?"0":digits.substr(first)};
  if(rem*2>=factor)q=GroupAdd(q,{false,"1"});
  return {std::move(q),rem!=0};
}
struct CapacityValue{std::string status,unit;std::optional<GroupDecimal> bytes;};
inline CapacityValue ParseCapacityValue(std::string_view raw,std::string_view default_unit){
  if(LedgerBlank(raw))return {"未記録","",{}};
  const auto cell=LedgerTrimAscii(raw);
  size_t cut=cell.size();
  while(cut>0&&((cell[cut-1]>='A'&&cell[cut-1]<='Z')||(cell[cut-1]>='a'&&cell[cut-1]<='z')))--cut;
  const auto suffix=cell.substr(cut);
  const auto number=LedgerTrimAscii(cell.substr(0,cut));
  const auto value=ParseCapacityMagnitude(number);
  if(!value)return {"数値形式未対応",std::string(suffix),{}};
  if(suffix.empty()&&default_unit.empty())return {"単位未指定","",{}};
  const auto* unit=CapacityUnitFor(suffix.empty()?default_unit:suffix);
  if(!unit)return {"単位未対応",std::string(suffix),{}};
  return {suffix.empty()?"指定単位で換算":"換算",std::string(unit->label),CapacityMultiply(*value,unit->factor)};
}
struct CapacityNormalizeOptions{
  bool csv=false,header=true;
  size_t column=2,group=0;
  std::string default_unit,target_unit="GB";
};
struct CapacityNormalizeResult{
  std::string all,issues,summary,error;
  size_t rows=0,converted=0,defaulted=0,missing=0,unit_missing=0,invalid=0,fractional=0,rounded=0,groups=0,error_row=0;
  bool formula_like=false;
};
inline CapacityNormalizeResult NormalizeCapacityTable(std::string_view source,const CapacityNormalizeOptions& o={}){
  CapacityNormalizeResult r;
  auto fail=[](std::string reason,size_t row=0){CapacityNormalizeResult f;f.error=std::move(reason);f.error_row=row;return f;};
  const auto* target=CapacityUnitFor(o.target_unit);
  if(!target||(!o.default_unit.empty()&&!CapacityUnitFor(o.default_unit)))return fail("単位指定");
  if(source.size()>262144||!DiffScalarOffsets(source))return fail("容量・文字コード");
  const auto data=ParseTable(source,o.csv?',':'\t');
  if(!data.error.empty())return fail(data.error);
  const size_t first=o.header?1:0,width=data.rows.front().size();
  if(data.rows.size()<=first||!o.column||o.column>width||o.group>width||o.column==o.group)return fail("列指定");
  for(size_t i=0;i<data.rows.size();++i)if(data.rows[i].size()!=width)return fail("列数",i+1);
  auto append=[&](std::string& dst,const TableRow& row){
    if(!dst.empty())dst+='\n';
    for(size_t i=0;i<row.size();++i){
      if(i)dst+='\t';const auto& x=row[i];auto v=std::string_view(x);
      while(!v.empty()&&(v.starts_with(" ")||v.starts_with("\t")||v.starts_with("\r")||v.starts_with("\n")||v.starts_with("　")))v.remove_prefix(v.starts_with("　")?3:1);
      r.formula_like|=!v.empty()&&std::string_view("=+-@").find(v.front())!=std::string_view::npos;
      const bool q=x.find_first_of("\t\r\n\"")!=x.npos;if(q)dst+='"';
      for(char ch:x){if(ch=='"')dst+='"';dst+=ch;if(dst.size()>1048576)return false;}
      if(q)dst+='"';if(dst.size()>1048576)return false;
    }return true;
  };
  const auto n=[](size_t v){return std::to_string(v);};
  const std::string target_label="換算("+std::string(target->label)+")";
  TableRow headings={"元レコード","状態","適用単位","計算バイト数",target_label,"換算値丸め","端数バイト"};
  for(size_t i=0;i<width;++i)headings.push_back(o.header?data.rows.front()[i]:"元第"+n(i+1)+"列");
  if(!append(r.all,headings)||!append(r.issues,headings)||
    !append(r.summary,{"区分","分類","実績記録数","換算できた行","未記録・未対応","指定単位使用","計算バイト合計",std::string(target->label)+"換算合計","合計丸め","端数バイト行"}))return fail("出力容量");
  struct Aggregate{size_t rows=0,valid=0,defaulted=0,fractional=0;GroupDecimal total;};
  Aggregate overall;std::map<std::string,Aggregate> groups;
  for(size_t i=first;i<data.rows.size();++i){
    const auto& row=data.rows[i];const auto v=ParseCapacityValue(row[o.column-1],o.default_unit);
    ++r.rows;std::string group=o.group?row[o.group-1]:"";
    const bool group_blank=o.group&&LedgerBlank(group);
    // Blank groups remain distinct from any named group (including a
    // literal name equal to the displayed Japanese state).
    Aggregate* g=o.group?&groups[group_blank?std::string():group]:nullptr;
    ++overall.rows;if(g)++g->rows;
    std::string bytes,converted,round,fractional;
    if(v.bytes){
      ++r.converted;bytes=GroupFormat(*v.bytes);
      auto [unit_value,rounded]=CapacityDivide(*v.bytes,target->factor);
      converted=GroupFormat(unit_value);round=rounded?"小数6桁丸め":"なし";if(rounded)++r.rounded;
      const bool has_fraction=bytes.find('.')!=bytes.npos;
      if(has_fraction){fractional="端数あり・計算値";++r.fractional;}
      const bool def=v.status=="指定単位で換算";if(def)++r.defaulted;
      for(auto* p:{&overall,g})if(p){++p->valid;p->defaulted+=def;p->fractional+=has_fraction;p->total=GroupAdd(p->total,*v.bytes);}
    }else if(v.status=="未記録")++r.missing;
    else if(v.status=="単位未指定")++r.unit_missing;
    else ++r.invalid;
    TableRow out={n(i+1),v.status,v.unit,bytes,converted,round,fractional};
    out.insert(out.end(),row.begin(),row.end());
    if(!append(r.all,out)||((!v.bytes||!fractional.empty())&&!append(r.issues,out)))return fail("出力容量",i+1);
  }
  auto summary_row=[&](const std::string& role,const std::string& name,const Aggregate& g){
    auto [v,rounded]=CapacityDivide(g.total,target->factor);
    return append(r.summary,{role,name,n(g.rows),n(g.valid),n(g.rows-g.valid),n(g.defaulted),
      g.valid?GroupFormat(g.total):"",g.valid?GroupFormat(v):"",g.valid?(rounded?"小数6桁丸め":"なし"):"",n(g.fractional)});
  };
  if(!summary_row("全記録","",overall))return fail("出力容量");
  for(const auto& [name,g]:groups)if(!summary_row(name.empty()?"分類未記録":"分類",name,g))return fail("出力容量");
  r.groups=groups.size();return r;
}

// Audit pasted text without silently normalizing identifiers, Japanese or
// emoji. Only user-selected, reversible categories are transformed.
struct UnicodeAuditOptions {
  bool ascii_width=false,space_width=false,strip_zero_width=false,strip_trailing_ascii_space=false;
};
struct UnicodeAuditResult {
  std::string text,audit,summary,error;
  size_t scalars=0,lines=0,findings=0,changed=0,affected_lines=0,protected_count=0;
};
inline std::string UnicodeCodePoint(char32_t cp){
  static constexpr char digits[]="0123456789ABCDEF";
  std::string text;
  do{text+=digits[cp&15];cp>>=4;}while(cp);
  while(text.size()<4)text+='0';
  std::reverse(text.begin(),text.end());return "U+"+text;
}
inline UnicodeAuditResult AuditUnicodeText(std::string_view source,const UnicodeAuditOptions& o={}){
  UnicodeAuditResult r;
  auto fail=[](std::string reason){UnicodeAuditResult f;f.error=std::move(reason);return f;};
  if(source.size()>262144)return fail("入力容量");
  const auto offsets=DiffScalarOffsets(source);
  if(!offsets)return fail("UTF-8形式");
  r.scalars=offsets->size()-1;r.lines=source.empty()?0:1;
  r.audit="行\t文字位置\tUTF-8バイト位置\tコードポイント\t分類\t扱い";
  r.summary="分類\t検出数\t変更数";
  std::map<std::string,std::pair<size_t,size_t>> totals;
  std::set<size_t> affected;
  enum class Kind{None,Width,Space,Zero,Trailing,Protect};
  size_t line=1,column=1,space_end=0;bool prev_cr=false;
  for(size_t i=0;i<r.scalars;++i){
    const auto at=(*offsets)[i],end=(*offsets)[i+1];
    const auto glyph=source.substr(at,end-at);const auto cp=TermScalar(glyph);
    std::string_view name;Kind kind=Kind::None;
    if(cp>=0xff01&&cp<=0xff5e){name="全角ASCII";kind=Kind::Width;}
    else if(cp==0x3000){name="全角空白";kind=Kind::Space;}
    else if(cp==0xa0||cp==0x202f||cp==0x2007){name="改行しない空白";kind=Kind::Space;}
    else if(cp==0x200b||cp==0xfeff){name=cp==0x200b?"ゼロ幅空白":"BOM／ゼロ幅空白";kind=Kind::Zero;}
    else if(cp==0x20){
      // A single forward span recognizes trailing ASCII spaces without
      // counting tabs (which may be table delimiters) as safe to remove.
      if(at>=space_end){const auto after=source.find_first_not_of(' ',end);space_end=after==source.npos?source.size():after;}
      if(space_end==source.size()||source[space_end]=='\r'||source[space_end]=='\n'){name="行末半角空白";kind=Kind::Trailing;}
    }else if(cp==0x200c||cp==0x200d||cp==0x2060){name="結合・単語制御";kind=Kind::Protect;}
    else if((cp>=0x202a&&cp<=0x202e)||(cp>=0x2066&&cp<=0x2069)||cp==0x200e||cp==0x200f||cp==0x061c){name="方向制御";kind=Kind::Protect;}
    else if((cp>=0xfe00&&cp<=0xfe0f)||(cp>=0xe0100&&cp<=0xe01ef)){name="異体字・絵文字セレクタ";kind=Kind::Protect;}
    else if(cp==0xad||cp==0x180e||cp==0x2028||cp==0x2029||(cp>=0x2000&&cp<=0x200a)||cp==0x205f){name="特殊空白・書式";kind=Kind::Protect;}
    else if((cp<0x20&&cp!='\r'&&cp!='\n'&&cp!='\t')||(cp>=0x7f&&cp<=0x9f)){name="制御文字";kind=Kind::Protect;}
    bool change=false;
    switch(kind){
      case Kind::Width:change=o.ascii_width;if(change)r.text+=static_cast<char>(cp-0xfee0);break;
      case Kind::Space:change=o.space_width;if(change)r.text+=' ';break;
      case Kind::Zero:change=o.strip_zero_width;break;
      case Kind::Trailing:change=o.strip_trailing_ascii_space;break;
      default:break;
    }
    if(!change)r.text+=glyph;
    if(kind!=Kind::None){
      ++r.findings;affected.insert(line);auto& t=totals[std::string(name)];++t.first;
      if(change){++r.changed;++t.second;}
      if(kind==Kind::Protect)++r.protected_count;
      r.audit+='\n'+std::to_string(line)+'\t'+std::to_string(column)+'\t'+std::to_string(at+1)+'\t'+UnicodeCodePoint(cp)+'\t'+std::string(name)+'\t'+(change?"変更":kind==Kind::Protect?"保護・確認":"保持");
      if(r.audit.size()>1048576)return fail("点検結果容量（入力を分割）");
    }
    if(cp=='\r'){++line;column=1;prev_cr=true;}
    else if(cp=='\n'){if(!prev_cr)++line;column=1;prev_cr=false;}
    else{++column;prev_cr=false;}
  }
  r.lines=source.empty()?0:line;r.affected_lines=affected.size();
  for(const auto& [name,count]:totals)r.summary+='\n'+name+'\t'+std::to_string(count.first)+'\t'+std::to_string(count.second);
  return r;
}


// Explicitly flatten pasted hierarchical spreadsheet headings. Only the
// designated header records can change: all body cells survive byte-for-byte
// inside their parsed field representation. No inference from data rows.
struct MultiHeaderOptions {
  bool csv=false, fill_horizontal=false, qualify_ambiguous=false;
  size_t header_rows=2;
  std::string separator=" / ";
};
struct MultiHeaderResult {
  std::string text,audit,error;
  size_t data_rows=0,columns=0,filled=0,blank=0,duplicate=0,qualified=0,error_row=0;
  bool formula_like=false,audit_formula_like=false,ready=false;
};
inline MultiHeaderResult FlattenMultiHeader(std::string_view input,const MultiHeaderOptions& o={}){
  MultiHeaderResult r;
  auto fail=[](std::string error,size_t row=0){MultiHeaderResult x;x.error=std::move(error);x.error_row=row;return x;};
  if(o.header_rows<1||o.header_rows>8||o.separator.empty()||o.separator.size()>32||
     o.separator.find_first_of("\t\r\n")!=o.separator.npos||!DiffScalarOffsets(o.separator))return fail("見出し設定");
  const auto parsed=ParseTable(input,o.csv?',':'\t');
  if(!parsed.error.empty())return fail(parsed.error);
  const auto& rows=parsed.rows;
  if(rows.size()<=o.header_rows)return fail("見出し行とデータ行が必要");
  const auto width=rows.front().size();
  if(!width)return fail("列がありません");
  for(size_t i=0;i<rows.size();++i){
    if(rows[i].size()!=width)return fail("列数不一致",i+1);
    for(const auto& v:rows[i])if(!DiffScalarOffsets(v))return fail("UTF-8形式",i+1);
  }
  r.data_rows=rows.size()-o.header_rows;r.columns=width;
  TableRow labels(width),carry(o.header_rows);
  std::vector<size_t> inherited(width);
  std::map<std::string,size_t> count;
  auto blank=[](std::string_view s){return LedgerBlank(s);};
  for(size_t c=0;c<width;++c){
    std::string previous;
    for(size_t h=0;h<o.header_rows;++h){
      const auto& v=rows[h][c];
      if(!v.empty()){
        carry[h]=v;
        // A new explicit ancestor is a boundary. Never fill a subordinate
        // label from the preceding group, even if its name was identical.
        for(size_t j=h+1;j<o.header_rows;++j)carry[j].clear();
      }
      const auto& label=(o.fill_horizontal&&v.empty())?carry[h]:v;
      if(v.empty()&&!label.empty()){++r.filled;++inherited[c];}
      if(blank(label)||label==previous)continue;
      if(!labels[c].empty())labels[c]+=o.separator;
      labels[c]+=label;previous=label;
    }
    if(blank(labels[c])){labels[c].clear();++r.blank;}
    else ++count[labels[c]];
  }
  for(const auto& label:labels)if(!label.empty()&&count[label]>1)++r.duplicate;
  TableRow finals=labels;std::set<std::string> occupied;
  for(const auto& label:labels)if(!label.empty())occupied.insert(label);
  std::vector<std::string> statuses(width);
  for(size_t c=0;c<width;++c){
    const bool missing=labels[c].empty(),dup=!missing&&count[labels[c]]>1;
    statuses[c]=missing?"空欄":dup?"重複":inherited[c]?"左補完":"原文";
    if(!(missing||dup)||!o.qualify_ambiguous)continue;
    const std::string stem=(missing?"":labels[c]+" ")+"[列"+std::to_string(c+1)+"]";
    auto qualified=stem;
    for(size_t suffix=2;occupied.count(qualified);++suffix)qualified=stem+"("+std::to_string(suffix)+")";
    occupied.insert(qualified);finals[c]=std::move(qualified);
    statuses[c]+="・列番号付与";++r.qualified;
  }
  constexpr size_t cap=1048576;
  auto append=[](std::string& out,const TableRow& fields,bool& formula)->bool{
    if(!out.empty())out+='\n';
    for(size_t j=0;j<fields.size();++j){
      if(j)out+='\t';
      const auto& field=fields[j];const auto first=field.find_first_not_of(" \t\r\n");
      formula|=first!=field.npos&&std::string_view("=+-@").find(field[first])!=field.npos;
      const bool quote=(fields.size()==1&&field.empty())||field.find_first_of("\t\r\n\"")!=field.npos;
      if(quote)out+='"';
      for(char ch:field){if(ch=='"')out+='"';out+=ch;if(out.size()>cap)return false;}
      if(quote)out+='"';
    }
    return out.size()<=cap;
  };
  TableRow audit_head={"元列番号","状態","左補完数","平坦見出し","出力見出し"};
  for(size_t h=0;h<o.header_rows;++h)audit_head.push_back("元見出し"+std::to_string(h+1));
  if(!append(r.audit,audit_head,r.audit_formula_like))return fail("出力容量");
  for(size_t c=0;c<width;++c){
    TableRow row={std::to_string(c+1),statuses[c],std::to_string(inherited[c]),labels[c],finals[c]};
    for(size_t h=0;h<o.header_rows;++h)row.push_back(rows[h][c]);
    if(!append(r.audit,row,r.audit_formula_like))return fail("出力容量");
  }
  r.ready=o.qualify_ambiguous||(r.blank==0&&r.duplicate==0);
  if(!r.ready)return r;
  if(!append(r.text,finals,r.formula_like))return fail("出力容量");
  for(size_t i=o.header_rows;i<rows.size();++i)if(!append(r.text,rows[i],r.formula_like))return fail("出力容量",i+1);
  return r;
}

}  // namespace mozc::rekey_tools

#endif  // MOZC_REWRITER_REKEY_TOOLS_H_
