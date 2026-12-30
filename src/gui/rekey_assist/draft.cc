// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/draft_diff.h"
#include "gui/rekey_assist/request_context.h"
#include "gui/rekey_assist/structured_notes.h"
#include "gui/rekey_assist/draft_audit.h"

#include <QDate>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QSet>

namespace mozc::gui::assist {
namespace {
bool Plain(const QString& text) {
  static const QRegularExpression invisible(QStringLiteral(
      R"([\x00-\x08\x0b-\x1f\x7f-\x9f\x{200b}-\x{200f}\x{202a}-\x{202e}\x{2060}-\x{206f}\x{feff}])"));
  return !text.trimmed().isEmpty() && !text.contains(invisible) &&
         !text.contains(QStringLiteral("<|")) &&
         !text.contains(QStringLiteral("<think>")) &&
         !text.contains(QStringLiteral("</think>")) &&
         !text.contains(QChar::ReplacementCharacter) &&
         QString::fromUtf8(text.toUtf8()) == text;
}

// These deterministic rules can work with ordinary prose containing version
// numbers, dates and device identifiers. The model path remains under
// SafeSelection. Refuse secrets, URLs and code/path fragments.
bool SafeBusinessProse(const QString& text,bool require_kana=true) {
  static const QRegularExpression kana(QStringLiteral("[ぁ-ゖァ-ヺ]"));
  static const QRegularExpression blocked(QStringLiteral(
      R"([@＠\x{005c}<>$\x{0060}{}]|https?://|file:|www\.|(?:^|\s)/[A-Za-z]|\b(?:password|passwd|token|secret|powershell|curl|sudo|cmd|ssh|bash|apikey|bearer)\b|パスワード|暗証番号|認証コード|秘密鍵|合言葉|APIキー|トークン)"),
      QRegularExpression::CaseInsensitiveOption);
  return text.size()<=12000 && text.toUtf8().size()<=32768 && Plain(text) &&
         (!require_kana || text.contains(kana)) &&
         !text.normalized(QString::NormalizationForm_KC).contains(blocked);
}
QStringList ProtectedBusinessTokens(const QString& text) {
  static const QRegularExpression spans(QStringLiteral(
      R"([A-Za-zＡ-Ｚａ-ｚ\p{N}][A-Za-zＡ-Ｚａ-ｚ\p{N}./:+_％%\-]*)"));
  QStringList result;
  auto it=spans.globalMatch(text);
  while(it.hasNext())result<<it.next().captured();
  return result;
}

QStringList Sentences(const QString& text) {
  QStringList lines;
  QString current;
  for (const auto ch : text) {
    current += ch;
    if (QStringLiteral("。！？\n").contains(ch)) {
      if (!current.trimmed().isEmpty()) lines << current.trimmed();
      current.clear();
    }
  }
  if (!current.trimmed().isEmpty()) lines << current.trimmed();
  return lines;
}
}  // namespace

bool SafeSelection(const QString& text) {
  // Conservative refusal for code, identifiers, figures and likely secrets.
  // Not a classifier for names or a promise to detect every secret.
  static const QRegularExpression protected_text(
      QStringLiteral(
          R"([\p{N}@＠\x{005c}/:=<>$#{}_;|％%~\x{0060}]|[A-Za-z]{16,}|[A-Za-z]+\.[A-Za-z]+|\b(?:password|passwd|token|secret|powershell|curl|sudo|cmd|ssh|bash|apikey|bearer)\b|パスワード|暗証番号|認証コード|秘密鍵|合言葉|APIキー|トークン)"),
      QRegularExpression::CaseInsensitiveOption);
  return text.size() <= 4096 && text.toUtf8().size() <= 4096 && Plain(text) &&
         !text.normalized(QString::NormalizationForm_KC)
              .contains(protected_text);
}

bool SafePreview(const QString& task, const QString& result) {
  if (result.size() > 16384 || !Plain(result)) return false;
  static const QRegularExpression kana(QStringLiteral("[ぁ-ゖァ-ヺ]"));
  static const QRegularExpression hangul(QStringLiteral("[가-힣]"));
  static const QRegularExpression han(QStringLiteral("[一-龯]"));
  static const QRegularExpression latin(QStringLiteral("[a-zA-Z]"));
  // A script match is not a translation quality judgment.
  if(task.startsWith("ollama-")){
    const auto* spec=FindOllamaTask(task.toStdString());
    if(!spec)return false;
    switch(spec->language){
      case OllamaLanguage::kJapanese:return result.contains(kana);
      case OllamaLanguage::kEnglish:return result.contains(latin)&&!result.contains(kana)&&!result.contains(han)&&!result.contains(hangul);
      case OllamaLanguage::kTraditionalChinese:return result.contains(han)&&!result.contains(kana);
      case OllamaLanguage::kKorean:return result.contains(hangul)&&!result.contains(kana);
    }
    return false;
  }
  if (task == "ko") return result.contains(hangul) && !result.contains(kana);
  if (task == "tw") return result.contains(han) && !result.contains(kana);
  if (task == "ja") return result.contains(kana);
  if (task == "en")
    return result.contains(latin) && !result.contains(kana) &&
           !result.contains(han) && !result.contains(hangul);
  return true;
}

bool SafeResultPreview(const QString& task,const QString& result,
                       const QString& original,const QString& private_terms){
  const auto id=task.toStdString();
  if(OllamaTaskCjkLiteralTerms(id)&&!OllamaTaskIsProtectedTranslation(id)){
    // Business editing, summarizing, email and bullet candidates promise
    // exact ordered values. Maintain that promise even after a manual edit
    // or a selective diff acceptance, not just after model restoration.
    if(!SafePreview(task,result)||!SafeRuleSelection(task,original,private_terms)||
       !SafeRuleSelection(task,result,private_terms))return false;
    const auto before=original.toUtf8(),after=result.toUtf8(),terms=private_terms.toUtf8();
    const auto literal=std::string_view(terms.constData(),terms.size());
    const auto a=MaskOllamaTaskValues(id,std::string_view(before.constData(),before.size()),literal);
    const auto b=MaskOllamaTaskValues(id,std::string_view(after.constData(),after.size()),literal);
    return a&&b&&a->values==b->values;
  }
  if(!OllamaTaskIsProtectedTranslation(id)||private_terms.isEmpty())
    return SafePreview(task,result);
  // The ordinary script gate still applies, but not to exact protected names
  // restored locally. Deliberate user edits must retain this ordered set.
  if(result.size()>16384||!Plain(result)||result.contains(QStringLiteral("【"))||
     result.contains(QStringLiteral("】")))return false;
  const auto src=original.toUtf8(),terms=private_terms.toUtf8(),out=result.toUtf8();
  auto plan=MaskOllamaTaskValues(task.toStdString(),std::string_view(src.constData(),src.size()),
                                std::string_view(terms.constData(),terms.size()));
  if(!plan||plan->literal_terms.empty())return false;
  const auto prose=OllamaLiteralProse(*plan,std::string_view(out.constData(),out.size()));
  return prose&&SafePreview(task,QString::fromUtf8(prose->data(),static_cast<qsizetype>(prose->size())));
}

QString ComposeReportBundle(const QString& task,const QString& original,
    const QStringList& labels,const QStringList& outputs,const QList<int>& selected){
  if(labels.size()!=outputs.size()||labels.size()<2||labels.size()>43||
     selected.isEmpty()||selected.size()>labels.size()||!IsLocalRule(task)||
     task=="table-message-drafts"||!SafeRuleSelection(task,original))return {};
  QSet<int> indices;
  for(int i:selected){
    if(i<0||i>=labels.size()||indices.contains(i))return {};
    indices.insert(i);
  }
  QString report;
  for(int i=0;i<labels.size();++i){
    if(!indices.contains(i))continue;
    const auto& label=labels.at(i);const auto& body=outputs.at(i);
    if(label.size()>120||label.contains(QChar('\n'))||label.contains(QChar('\t'))||
       !Plain(label)||!SafeResultPreview(task,body,original,{}))return {};
    if(!report.isEmpty())report+=QStringLiteral("\n\n");
    report+=QStringLiteral("■ ")+label+QStringLiteral("\n")+body;
    if(report.size()>16384||report.toUtf8().size()>32768)return {};
  }
  return report;
}

bool IsLocalRule(const QString& task) {
  return task == "fix" || task == "request" || task == "compact" ||
         task == "list" || task == "extract" || task == "numbered" ||
         task == "checklist" || task == "unique-lines" || task == "tidy-lines" || task == "draft-date-audit" || task == "draft-version-compare" || task == "table-message-drafts" || task == "table-evidence-values" || task == "table-evidence-coverage" || task == "table-snapshot-history" || task == "table-deployment-review" || task == "table-membership-review" || task == "table-network-identity" || task == "table-capacity-review" || task == "table-ipv4-ranges" || task == "table-sort-select" || task == "table-filter" || task == "table-backup-freshness" || task == "table-duration" || task == "table-numeric-change" || task == "table-numeric-rollup" || task == "table-cross-count" || task == "table-value-audit" || task == "table-compare" || task == "table-change-verification" || task == "table-change-plan" || task == "reference-table-join" ||
         task == "incident-report" || task == "change-work-plan" || task == "work-report" || task == "meeting-notes" || task == "meeting-followup" || task == "draft-audit" || task == "glossary" || task == "quick-reply" || task == "task-register" || task == "task-dependencies" || task == "verification-register" || task == "verification-compare" || task == "verification-handoff" || task == "task-compare" || task == "task-reference-date" || task == "task-progress" || task == "verification-target" || task == "verification-extract" || task == "task-scope" || task == "task-deadline-extract";
}

bool AssistantTaskMatches(const QString& id,const QString& label,
                          const QString& query,int group) {
  if(id.isEmpty()||id.size()>100||label.isEmpty()||label.size()>240||
     query.size()>80||group<0||group>9)return false;
  const int lane=IsLocalRule(id)?1:(id.startsWith("ollama-")?3:2);
  if(group>=1&&group<=3&&group!=lane)return false;
  const bool translation=id=="ja"||id=="en"||id=="tw"||id=="ko"||
      (FindOllamaTask(id.toStdString())&&(id.endsWith("-ja")||id.endsWith("-en")||id.endsWith("-tw")||id.endsWith("-ko")));
  const bool notes=id=="incident-report"||id=="table-message-drafts"||id=="change-work-plan"||id=="work-report"||id=="meeting-notes"||id=="meeting-followup"||id=="quick-reply"||id=="mail"||
      id=="ollama-mail"||id=="ollama-protected-mail"||id=="ollama-protected-bullets";
  const bool tasks=id.startsWith("task-")&&IsLocalRule(id);
  const bool checks=id.startsWith("verification-")&&IsLocalRule(id);
  const bool prose=!translation&&!notes&&!tasks&&!checks&&
      (IsLocalRule(id)||FindOllamaTask(id.toStdString())||
       QStringList{"proof","grammar","polish","polite","honor","casual","short","summary","expand","continue","bullets"}.contains(id));
  if((group==4&&!prose)||(group==5&&!notes)||(group==6&&!tasks)||(group==7&&!checks)||
     (group==8&&!translation)||(group==9&&!OllamaTaskProtectsValues(id.toStdString())))return false;
  QString alias;
  if(id=="fix")alias=QStringLiteral("誤字 脱字 表記 校正");
  else if(id=="request")alias=QStringLiteral("敬語 丁寧 依頼 お願い");
  else if(id=="table-message-drafts")alias=QStringLiteral("差し込み 一括 文面 チャット 通知 依頼 定型文 テンプレート Excel TSV メール 下書き");
  else if(id=="meeting-followup")alias=QStringLiteral("会議 議事録 決定事項 宿題 対応事項 課題 担当 期限 次回 引継ぎ 一覧 Excel TSV");
  else if(id=="meeting-notes")alias=QStringLiteral("会議 議事録 決定事項 議題");
  else if(id=="change-work-plan")alias=QStringLiteral("設定変更 作業計画 当日 手順 事前確認 影響 切戻し 切り戻し 検証 承認 変更前 変更後");
  else if(id=="incident-report")alias=QStringLiteral("障害 インシデント 障害連絡 影響 復旧 時系列 初報 経過 発生 検知 原因 暫定 対応 共有 TSV");
  else if(id=="work-report")alias=QStringLiteral("作業 報告 進捗");
  else if(id=="quick-reply")alias=QStringLiteral("返信 チャット 受領 日程調整");
  else if(id=="task-deadline-extract")alias=QStringLiteral("課題 タスク 台帳 期限 基準日 期日 抽出 今日 期限別");
  else if(id=="task-scope")alias=QStringLiteral("課題 タスク 台帳 担当 状態 期限 条件 抽出 絞り込み 引継ぎ");
  else if(id=="task-dependencies")alias=QStringLiteral("作業 課題 タスク 依存関係 前提ID 手順 順序 後続 影響 循環 着手 保留 Excel TSV");
  else if(id=="task-progress")alias=QStringLiteral("課題 タスク チケット 台帳 担当 状態 件数 進捗 集計 引継ぎ 次回 完了 保管 アーカイブ");
  else if(id=="task-reference-date")alias=QStringLiteral("課題 タスク チケット 台帳 期限 基準日 日数 期日 進捗");
  else if(id=="task-compare")alias=QStringLiteral("課題 タスク チケット 台帳 前回 今回 差分 比較 進捗 完了");
  else if(id=="task-register")alias=QStringLiteral("チケット タスク 課題 台帳 管理");
  else if(id=="verification-extract")alias=QStringLiteral("検証 不合格 未実施 判定 抽出 記録漏れ 証跡 対応");
  else if(id=="verification-target")alias=QStringLiteral("検証 対象 判定 件数 集計 結果 根拠 チェックシート 再検証 次回検証 ひな形");
  else if(id=="verification-handoff")alias=QStringLiteral("検証 対応 課題 台帳 引継ぎ 転記 作業 チェックシート");
  else if(id=="verification-compare")alias=QStringLiteral("検証 前回 今回 比較 差分 再検証 チェックシート 再確認 追跡 基準変更");
  else if(id=="verification-register")alias=QStringLiteral("検証 合否 チェックシート 証拠 点検");
  else if(id=="draft-audit")alias=QStringLiteral("点検 チェック 原文");
  else if(id=="draft-date-audit")alias=QStringLiteral("日付 曜日 年月日 カレンダー 予定 日程 日付チェック 校正 誤記 検証");
  else if(id=="draft-version-compare")alias=QStringLiteral("文章 文面 変更前 変更後 比較 差分 改行 校正 前回 今回");
  else if(id=="glossary")alias=QStringLiteral("用語 辞書 表記 統一 置換");
  else if(id=="reference-table-join")alias=QStringLiteral("Excel TSV 表 台帳 参照 マスター 結合 列追加 複合キー 複数条件 XLOOKUP VLOOKUP 転記");
  else if(id=="table-change-verification")alias=QStringLiteral("設定変更 予定 実績 変更前 変更後 照合 作業後 確認 台帳 予定外 FortiGate NAS");
  else if(id=="table-change-plan")alias=QStringLiteral("Excel TSV 台帳 変更行 転記 前回値 今回値 複合キー 比較 差分 戻し 確認");
  else if(id=="table-compare")alias=QStringLiteral("Excel TSV 表 台帳 列 差分 比較 前回 今回 照合 棚卸し ID");
  else if(id=="table-evidence-values")alias=QStringLiteral("Excel TSV 期待値 実績値 複数資料 証跡 実績 比較 検証 台帳 端末 確認 設定");
  else if(id=="table-evidence-coverage")alias=QStringLiteral("Excel TSV 複数資料 照合 証跡 対象 台帳 端末 ID 未照合 棚卸し 確認");
  else if(id=="table-snapshot-history")alias=QStringLiteral("Excel TSV 台帳 履歴 複数時点 スナップショット 前回 今回 経過 状態 差分 比較");
  else if(id=="table-deployment-review")alias=QStringLiteral("WSUS Windows Update KB 更新 配布 適用 端末 インストール 成功 失敗 棚卸し");
  else if(id=="table-membership-review")alias=QStringLiteral("AD Active Directory グループ 所属 メンバー 権限 棚卸し 差分 前回 今回 アカウント 共有フォルダ");
  else if(id=="table-network-identity")alias=QStringLiteral("端末 資産 台帳 IP IPv4 MAC ホスト名 セグメント 重複 DHCP 複数対応 照合");
  else if(id=="table-capacity-review")alias=QStringLiteral("NAS 容量 使用量 残容量 使用率 バックアップ GB TB GiB TiB 増減");
  else if(id=="table-ipv4-ranges")alias=QStringLiteral("IP IPv4 CIDR ネットワーク サブネット 範囲 セグメント 台帳 分類");
  else if(id=="table-sort-select")alias=QStringLiteral("Excel TSV 表 台帳 並べ替え ソート 昇順 降順 列選択 出力列 順番 日時 数値");
  else if(id=="table-filter")alias=QStringLiteral("Excel TSV 表 台帳 行 抽出 絞り込み フィルター AND OR 条件 含む 一致 空欄 数値 条件別");
  else if(id=="table-backup-freshness")alias=QStringLiteral("NAS バックアップ 成功時刻 スナップショット 許容間隔 経過 期限超過 記録 棚卸し");
  else if(id=="table-duration")alias=QStringLiteral("Excel TSV ログ 作業 開始 終了 時刻 日付 時間 所要時間 バックアップ 重複 稼働 区間 集計");
  else if(id=="table-numeric-change")alias=QStringLiteral("Excel TSV 表 台帳 前回 今回 容量 ファイル数 数値 増減 差分 比較 集計");
  else if(id=="table-numeric-rollup")alias=QStringLiteral("Excel TSV 表 台帳 容量 ファイル数 分類 集計 合計 SUM 最大 最小 数値");
  else if(id=="table-cross-count")alias=QStringLiteral("Excel TSV 表 台帳 ピボット クロス集計 行 列 件数 組み合わせ");
  else if(id=="table-value-audit")alias=QStringLiteral("Excel TSV 表 台帳 列 値 件数 集計 重複 空欄 ID 一覧 棚卸し");
  else if(id=="unique-lines")alias=QStringLiteral("重複 削除 一覧");
  else if(id=="list"||id=="numbered"||id=="checklist")alias=QStringLiteral("リスト 手順 箇条書き");
  else if(id=="en"||id.endsWith("-en"))alias=QStringLiteral("英語 英文 英訳 English");
  else if(id=="ja"||id.endsWith("-ja"))alias=QStringLiteral("日本語 和訳 Japanese");
  else if(id=="tw"||id.endsWith("-tw"))alias=QStringLiteral("台湾 華語 繁体字 中国語 臺灣");
  else if(id=="ko"||id.endsWith("-ko"))alias=QStringLiteral("韓国語 ハングル Korean");
  const auto fold=[](const QString& s){return s.normalized(QString::NormalizationForm_KC).toCaseFolded().simplified();};
  if(translation)alias+=QStringLiteral(" 翻訳 言語");
  if(OllamaTaskProtectsValues(id.toStdString()))alias+=QStringLiteral(" 保護 英数字 識別子 数値 ID 業務");
  const QString haystack=fold(id+" "+label+" "+alias);
  for(const auto& token:fold(query).split(' ',Qt::SkipEmptyParts))
    if(!haystack.contains(token))return false;
  return true;
}

bool SafeRuleSelection(const QString& task, const QString& text, const QString& private_terms) {
  if(!private_terms.isEmpty()&&!OllamaTaskAcceptsLiteralTerms(task.toStdString()))return false;
  if(OllamaTaskProtectsValues(task.toStdString())){
    // Explicit separate opt-in. Source is never passed to the local daemon
    // in its original form. Refuse secrets, command/code, URLs and paths
    // before masking, and reapply the original strict gate to the result.
    const bool english_source=OllamaTaskEnglishSource(task.toStdString());
    const bool translating=english_source||OllamaTaskIsProtectedTranslation(task.toStdString());
    if(text.toUtf8().size()>4096||!SafeBusinessProse(text,!translating))return false;
    // The exact-value mask preserves every source Latin token. English-only
    // source would hide the complete meaning, so protected translation is
    // limited to actual CJK prose; ordinary translation remains separate.
    if(translating){
      static const QRegularExpression cjk(QStringLiteral("[ぁ-ゖァ-ヺ一-龯가-힣]"));
      if(english_source){
        static const QRegularExpression non_english(QStringLiteral(R"([^\x20-\x7e\r\n\tＡ-Ｚａ-ｚ０-９．＿－／：＋％])"));
        if(text.contains(non_english)||text.contains(cjk))return false;
      }else if(!text.contains(cjk))return false;
    }
    const auto normalized=text.normalized(QString::NormalizationForm_KC);
    static const QRegularExpression code(QStringLiteral(
        R"([=;|#~]|(?:^|\s)[A-Za-z]:[/\\]|(?:^|[^A-Za-z])(?:netsh|regedit|diskpart|ipconfig|net\s+use|robocopy|certutil|invoke-webrequest)(?=$|[^A-Za-z])|個人番号|クレジットカード|口座番号|ワンタイムパスワード)"),
        QRegularExpression::CaseInsensitiveOption);
    if(normalized.contains(code))return false;
    const auto bytes=text.toUtf8();
    const auto terms=private_terms.toUtf8();
    auto plan=MaskOllamaTaskValues(task.toStdString(),std::string_view(bytes.constData(),bytes.size()),
                                  std::string_view(terms.constData(),terms.size()));
    if(!plan)return false;
    if(OllamaTaskIsProtectedTranslation(task.toStdString())&&!plan->literal_terms.empty()){
      const auto prose=OllamaMarkerProse(*plan,plan->masked);
      static const QRegularExpression cjk(QStringLiteral("[ぁ-ゖァ-ヺ一-龯가-힣]"));
      if(!prose||!QString::fromUtf8(prose->data(),static_cast<qsizetype>(prose->size())).contains(cjk))return false;
    }
    return SafeSelection(QString::fromUtf8(plan->masked.data(),static_cast<qsizetype>(plan->masked.size())));
  }
  if(task.startsWith("ollama-"))return FindOllamaTask(task.toStdString())&&SafeSelection(text);
  // Explicit user-supplied glossary rules also support ASCII-only business
  // terms. Keep the existing business secret/URL/code refusal.
  if(task=="table-message-drafts"||task=="draft-version-compare"||task=="draft-date-audit")return SafeBusinessProse(text,false);
  if(task=="incident-report"||task=="task-dependencies"||task=="table-evidence-values"||task=="table-evidence-coverage"||task=="table-snapshot-history"||task=="table-deployment-review"||task=="table-membership-review"||task=="table-network-identity"||task=="table-capacity-review"||task=="table-ipv4-ranges"||task=="table-sort-select"||task=="table-filter"||task=="table-backup-freshness"||task=="table-duration"||task=="table-numeric-change"||task=="table-numeric-rollup"||task=="change-work-plan"||task=="meeting-followup"||task=="table-cross-count"||task=="reference-table-join"||task=="table-compare"||task=="table-change-verification"||task=="table-change-plan"||task=="table-value-audit"||task=="glossary"||task=="quick-reply"||task=="task-register"||task=="verification-register"||task=="verification-compare"||task=="verification-handoff"||task=="task-compare"||task=="task-reference-date"||task=="task-progress"||task=="verification-target"||task=="verification-extract"||task=="task-scope"||task=="task-deadline-extract")return SafeBusinessProse(text,false);
  // These four operations only rearrange explicit draft lines in memory.
  // No model invocation, inference, history or automatic clipboard reading.
  // Keep the existing stricter selection gate for all other tasks.
  if (task != "numbered" && task != "checklist" &&
      task != "unique-lines" && task != "tidy-lines" &&
      task != "work-report" && task != "meeting-notes" && task != "draft-audit") {
    if (task=="fix" || task=="compact" || task=="list" || task=="extract" || task=="request")
      return SafeSelection(text) || SafeBusinessProse(text);
    return SafeSelection(text);
  }
  // The result preview is capped at 16 Ki UTF-16 units. Allow longer
  // business drafts, including numbers, without changing their characters.
  static const QRegularExpression secret(
      QStringLiteral(R"(\b(?:password|passwd|token|secret|apikey|bearer)\b|パスワード|暗証番号|認証コード|秘密鍵|合言葉|APIキー|トークン)"),
      QRegularExpression::CaseInsensitiveOption);
  return text.size() <= 12000 && text.toUtf8().size() <= 32768 &&
         Plain(text) &&
         !text.normalized(QString::NormalizationForm_KC).contains(secret);
}

ProtectedLiteralSelection AddProtectedLiterals(const QString& task,const QString& source,
    const QString& existing,const QStringList& selected){
  if(!OllamaTaskAcceptsLiteralTerms(task.toStdString())||selected.isEmpty()||selected.size()>16||
     source.toUtf8().size()>4096||existing.toUtf8().size()>2048)return {};
  const auto parse=[&](const QString& terms){
    const auto utf=terms.toUtf8();
    const std::string_view value(utf.constData(),utf.size());
    return OllamaTaskEnglishSource(task.toStdString())?ParseOllamaEnglishTerms(value):ParseOllamaCjkTerms(value);
  };
  auto known=parse(existing);
  if(!known)return {};
  ProtectedLiteralSelection result;result.terms=existing;
  for(const auto& term:selected){
    const auto single=parse(term);
    // Exactly one unmodified literal, not a list or an invisible suffix.
    if(!single||single->size()!=1||QString::fromUtf8(single->front().data(),
       static_cast<qsizetype>(single->front().size()))!=term||!source.contains(term))return {};
    if(std::find(known->begin(),known->end(),single->front())!=known->end())continue;
    if(known->size()>=16)return {};
    if(!result.terms.isEmpty()&&!result.terms.endsWith(QChar('\n')))result.terms+=QChar('\n');
    result.terms+=term;known->push_back(single->front());++result.added;
  }
  if(!SafeRuleSelection(task,source,result.terms))return {};
  result.valid=true;return result;
}
QStringList QuotedProtectedLiterals(const QString& task,const QString& source,const QString& existing){
  QStringList result;
  if(!OllamaTaskAcceptsLiteralTerms(task.toStdString())||source.toUtf8().size()>4096)return result;
  // An explicit quotation is only a candidate, never automatic protection.
  // Ordinary phrases and nested/unbalanced quotations are not inferred.
  static const QRegularExpression quote(QStringLiteral(R"REKEY(「([^「」『』\r\n]{1,48})」|『([^「」『』\r\n]{1,48})』|"([^"\r\n]{1,80})")REKEY"));
  auto matches=quote.globalMatch(source);
  while(matches.hasNext()&&result.size()<16){
    const auto hit=matches.next();QString term;
    for(int i=1;i<=3;++i)if(!hit.captured(i).isEmpty()){term=hit.captured(i);break;}
    if(term.isEmpty()||result.contains(term))continue;
    const auto plan=AddProtectedLiterals(task,source,existing,{term});
    if(plan.valid&&plan.added==1)result.append(term);
  }
  return result;
}

namespace {
const QString kDraftVersionBefore=QStringLiteral("【変更前の文】\n");
const QString kDraftVersionAfter=QStringLiteral("\n【変更後の文】\n");
bool DraftVersionText(const QString& text){
  const auto rows=text.split(QChar('\n'),Qt::KeepEmptyParts);
  if(rows.size()>100||text.contains(QChar('\r'))||text.contains(QChar(0x2028))||text.contains(QChar(0x2029)))return false;
  return std::none_of(rows.begin(),rows.end(),[](const QString& row){
    return row==QStringLiteral("【変更前の文】")||row==QStringLiteral("【変更後の文】");
  });
}
// A local calendar audit, not a semantic date parser. Only an explicit
// Gregorian year and a literal weekday can be corrected. A yearless or
// invalid date is reported and left untouched. The original is never
// normalized, and edits replace exactly one weekday character.
QStringList DraftDateAudit(const QString& source){
  // The named slash/hyphen separators must match. Do not find dates in
  // ASCII identifiers, paths or fragments of longer numbers/era dates.
  static const QRegularExpression date(QStringLiteral(
      R"((?<![0-9０-９A-Za-zＡ-Ｚａ-ｚ_/／\-－年])(?:(?:(?<jy>[0-9０-９]{4})年)?(?<jm>[0-9０-９]{1,2})月(?<jd>[0-9０-９]{1,2})日|(?:(?<sy>[0-9０-９]{4})(?<sep>[/／\-－]))?(?<sm>[0-9０-９]{1,2})(?<sep2>[/／\-－])(?<sd>[0-9０-９]{1,2}))[ \t　]*(?<open>[（(])(?<weekday>[月火水木金土日])(?:曜日)?(?<close>[）)])(?![0-9０-９A-Za-zＡ-Ｚａ-ｚ_]))"));
  const QString weekdays=QStringLiteral("月火水木金土日");
  QString corrected=source;
  QString details=QStringLiteral("確認対象（選択範囲内の行・文字位置）");
  int count=0,match=0,wrong=0,unknown=0,invalid=0;
  auto it=date.globalMatch(source);
  while(it.hasNext()){
    const auto m=it.next();
    if(++count>100)return {};
    const bool japanese=!m.captured("jm").isEmpty();
    const auto year=m.captured(japanese?"jy":"sy");
    const auto numeral=[](const QString& value){
      return value.normalized(QString::NormalizationForm_KC).toInt();
    };
    const int mon=numeral(m.captured(japanese?"jm":"sm"));
    const int day=numeral(m.captured(japanese?"jd":"sd"));
    const bool parens=(m.captured("open")==QStringLiteral("(")&&m.captured("close")==QStringLiteral(")"))||
                      (m.captured("open")==QStringLiteral("（")&&m.captured("close")==QStringLiteral("）"));
    // A yearless ISO-like month/day or a mixed separator is never guessed.
    // February 29 without year is possible, while e.g. February 30 is not.
    const bool sep_ok=japanese||year.isEmpty()||m.captured("sep")==m.captured("sep2");
    const int y=year.isEmpty()?2000:numeral(year);
    QString status;
    if(!parens||!sep_ok||y<=0||!QDate::isValid(y,mon,day)){
      ++invalid;status=QStringLiteral("保留：日付・区切り形式が不正");
    }else if(year.isEmpty()){
      ++unknown;status=QStringLiteral("保留：年の記載なし");
    }else{
      const auto expected=weekdays.mid(QDate(y,mon,day).dayOfWeek()-1,1);
      if(expected==m.captured("weekday")){++match;status=QStringLiteral("一致");}
      else{
        ++wrong;status=QStringLiteral("不一致：%1 → %2").arg(m.captured("weekday"),expected);
        corrected.replace(m.capturedStart("weekday"),1,expected);
      }
    }
    const auto start=m.capturedStart();
    const auto line=source.left(start).count(QChar('\n'))+1;
    const auto prev=start==0?-1:source.lastIndexOf(QChar('\n'),start-1);
    const auto column=source.mid(prev+1,start-prev-1).toUcs4().size()+1;
    details+=QStringLiteral("\n%1行 %2文字目：%3　%4").arg(line).arg(column).arg(m.captured(),status);
  }
  if(!count)details+=QStringLiteral("\n対象形式の日付・曜日表記なし");
  QString summary=QStringLiteral("日付・曜日チェック\n対象 %1件 / 一致 %2件 / 不一致 %3件 / 年なし %4件 / 日付・形式保留 %5件")
      .arg(count).arg(match).arg(wrong).arg(unknown).arg(invalid);
  summary+=QStringLiteral("\n年を明記した西暦の日付と括弧付き曜日のみ検算しました。年なし・不正な日付は修正せず、対応形式外・祝日・実際の日程は確認していません。");
  if(!count)summary+=QStringLiteral("\n対象表記が見つからないため、曜日の正しさは判断できません。");
  const QStringList out={summary,details,corrected};
  for(const auto& report:out)if(report.toUtf8().size()>32768||!SafePreview("draft-date-audit",report))return {};
  return out;
}

QStringList DraftVersionReports(const QString& source){
  if(!source.startsWith(kDraftVersionBefore))return {};
  const auto split=source.indexOf(kDraftVersionAfter,kDraftVersionBefore.size());
  if(split<0)return {};
  const auto before=source.mid(kDraftVersionBefore.size(),split-kDraftVersionBefore.size());
  const auto after=source.mid(split+kDraftVersionAfter.size());
  if((before.isEmpty()&&after.isEmpty())||!DraftVersionText(before)||!DraftVersionText(after)||
     before.toUtf8().size()+after.toUtf8().size()>8000)return {};
  // Exact logical lines: preserve trailing empty lines and every whitespace.
  // An empty document really has no lines. LCS aligns exact string equality,
  // never guesses whether a line was moved or rewritten.
  const auto a=before.isEmpty()?QStringList():before.split(QChar('\n'),Qt::KeepEmptyParts);
  const auto b=after.isEmpty()?QStringList():after.split(QChar('\n'),Qt::KeepEmptyParts);
  const int n=static_cast<int>(a.size()),m=static_cast<int>(b.size());
  std::vector<uint16_t> dp(static_cast<size_t>((n+1)*(m+1)));
  auto at=[&](int i,int j)->uint16_t&{return dp[static_cast<size_t>(i*(m+1)+j)];};
  for(int i=n;i-->0;)for(int j=m;j-->0;)
    at(i,j)=a[i]==b[j]?static_cast<uint16_t>(at(i+1,j+1)+1):std::max(at(i+1,j),at(i,j+1));
  int i=0,j=0,kept=0,removed=0,inserted=0,groups=0;
  bool in_group=false;
  QString all=QStringLiteral("全行の対応（同じ行は1回だけ表示）");
  QString changes=QStringLiteral("変更箇所（同じ位置とは断定しない削除・追加のまとまり）");
  auto append=[&](QString& out,const QString& kind,int old_line,int new_line,const QString& value){
    out+=QStringLiteral("\n")+kind+QStringLiteral("  旧:%1 新:%2  長さ:%3\n│").arg(old_line?QString::number(old_line):QStringLiteral("—"),
        new_line?QString::number(new_line):QStringLiteral("—")).arg(value.size())+value;
  };
  while(i<n||j<m){
    if(i<n&&j<m&&a[i]==b[j]){
      append(all,QStringLiteral("一致"),i+1,j+1,a[i]);++i;++j;++kept;in_group=false;
      continue;
    }
    if(!in_group){in_group=true;++groups;changes+=QStringLiteral("\n■ 変更群 %1").arg(groups);}
    if(i<n&&(j==m||at(i+1,j)>=at(i,j+1))){
      const auto kind=QStringLiteral("削除");append(all,kind,i+1,0,a[i]);append(changes,kind,i+1,0,a[i]);++i;++removed;
    }else{
      const auto kind=QStringLiteral("追加");append(all,kind,0,j+1,b[j]);append(changes,kind,0,j+1,b[j]);++j;++inserted;
    }
  }
  if(!groups)changes+=QStringLiteral("\n差分なし");
  const auto ab=before.toUtf8(),bb=after.toUtf8();
  const auto diff=CompareDrafts(std::string_view(ab.constData(),ab.size()),std::string_view(bb.constData(),bb.size()));
  if(!diff)return {};
  QString summary=QStringLiteral("文章の前後比較（文字列の完全一致のみ）\n旧 %1行 / 新 %2行\n一致 %3行 / 削除 %4行 / 追加 %5行 / 変更群 %6\n旧の末尾改行：%7 / 新の末尾改行：%8")
      .arg(n).arg(m).arg(kept).arg(removed).arg(inserted).arg(groups)
      .arg(before.endsWith(QChar('\n'))?QStringLiteral("あり"):QStringLiteral("なし"),
          after.endsWith(QChar('\n'))?QStringLiteral("あり"):QStringLiteral("なし"));
  summary+=QStringLiteral("\n文字単位の削除 %1 / 追加 %2（Unicodeコードポイント、%3）")
      .arg(static_cast<qulonglong>(diff->removed)).arg(static_cast<qulonglong>(diff->inserted))
      .arg(diff->coarse?QStringLiteral("大きい差分は一括表示"):QStringLiteral("完全一致に基づく整列"));
  summary+=QStringLiteral("\n空行・大文字小文字・空白を区別。変更の目的や意味、移動は判定しません。");
  QString chars=diff->coarse?QStringLiteral("文字差分（大きい差分は一括表示・細かな対応は未算出）"):QStringLiteral("文字差分（完全一致に基づく整列）");
  if(!diff->removed&&!diff->inserted)chars+=QStringLiteral("\n差分なし");
  for(const auto& chunk:diff->chunks){
    if(chunk.change==DraftChange::kSame)continue;
    const auto value=QString::fromUtf8(chunk.text.data(),static_cast<qsizetype>(chunk.text.size()));
    chars+=QStringLiteral("\n%1（%2 UTF-16）\n│").arg(chunk.change==DraftChange::kRemoved?QStringLiteral("削除"):QStringLiteral("追加")).arg(value.size())+value;
  }
  const QStringList out={summary,changes,all,chars};
  for(const auto& report:out)if(report.toUtf8().size()>32768||!SafePreview("draft-version-compare",report))return {};
  return out;
}
}  // namespace

QString ComposeDraftVersionPair(const QString& before,const QString& after){
  if(!DraftVersionText(before)||!DraftVersionText(after))return {};
  const auto out=kDraftVersionBefore+before+kDraftVersionAfter+after;
  return Suggestions("draft-version-compare",out).isEmpty()?QString():out;
}

QStringList Suggestions(const QString& task, const QString& source) {
  if (!SafeRuleSelection(task, source)) return {};
  QString text = source;
  if(task=="draft-version-compare")return DraftVersionReports(source);
  if(task=="draft-date-audit")return DraftDateAudit(source);
  if(task=="table-message-drafts"){
    const auto marker=QStringLiteral("\n【データ】\n");
    const auto boundary=source.indexOf(marker);
    if(boundary<0)return {};
    // Check actual table cells, not the prose template. Do not normalize
    // identifiers or literal text as part of rendering.
    for(const auto& line:source.mid(boundary+marker.size()).split(QChar('\n'),Qt::KeepEmptyParts)){
      for(const auto& cell:line.split(QChar('\t'),Qt::KeepEmptyParts)){
        const auto norm=cell.normalized(QString::NormalizationForm_KC);
        if(norm.contains(QChar(0x2028))||norm.contains(QChar(0x2029))||
           norm.contains(QChar(0x0085))||norm.contains(QChar('"')))return {};
        if(norm.trimmed().isEmpty()){
          const auto original=cell.toUtf8();
          if(!structured_notes::DraftBlank(std::string_view(original.constData(),original.size())))return {};
          continue;
        }
        const auto bytes=norm.trimmed().toUtf8();
        if(!structured_notes::TaskCellSafe(std::string_view(bytes.constData(),bytes.size())))return {};
      }
    }
    const auto bytes=source.toUtf8();
    const auto result=structured_notes::BuildTableMessageDrafts(std::string_view(bytes.constData(),bytes.size()));
    if(!result)return {};
    QStringList candidates;
    for(const auto& value:result->outputs){
      const auto text=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,text)||text.toUtf8().toStdString()!=value)return {};
      candidates<<text;
    }
    return candidates;
  }

  if(task=="incident-report"||task=="task-dependencies"||task=="table-evidence-values"||task=="table-evidence-coverage"||task=="table-snapshot-history"||task=="table-deployment-review"||task=="table-membership-review"||task=="table-network-identity"||task=="table-capacity-review"||task=="table-ipv4-ranges"||task=="table-sort-select"||task=="table-filter"||task=="table-backup-freshness"||task=="table-duration"||task=="table-numeric-change"||task=="table-numeric-rollup"||task=="table-cross-count"||task=="table-value-audit"||task=="table-compare"||task=="table-change-verification"||task=="table-change-plan"||task=="reference-table-join"){
    // Check each original field again after NFKC solely for spreadsheet
    // safety, not as a grouping key. Reject ambiguous quoting or line breaks.
    for(auto line:source.split(QChar('\n'),Qt::KeepEmptyParts)){
      if(line.endsWith(QChar('\r')))line.chop(1);
      // The timestamp marker is not itself a TSV cell; its label is
      // emitted unwrapped in the output. Check the extracted value after
      // NFKC as well, so compatibility formula punctuation cannot hide.
      if((task=="table-evidence-coverage"||task=="table-evidence-values")&&line.startsWith(QStringLiteral("【資料："))&&line.endsWith(QStringLiteral("】"))){
        const auto name=line.mid(QStringLiteral("【資料：").size(),line.size()-QStringLiteral("【資料：").size()-1);
        const auto normalized=name.normalized(QString::NormalizationForm_KC).trimmed().toUtf8();
        if(!structured_notes::TaskCellSafe(std::string_view(normalized.constData(),normalized.size())))return {};
      }
      if(task=="table-snapshot-history"&&line.startsWith(QStringLiteral("【時点："))&&line.endsWith(QStringLiteral("】"))){
        const auto name=line.mid(QStringLiteral("【時点：").size(),line.size()-QStringLiteral("【時点：").size()-1);
        const auto text=name.normalized(QString::NormalizationForm_KC).trimmed().toUtf8();
        if(!structured_notes::TaskCellSafe(std::string_view(text.constData(),text.size())))return {};
      }
      for(const auto& cell:line.split(QChar('\t'),Qt::KeepEmptyParts)){
        if(cell.isEmpty())continue;
        const auto norm=cell.normalized(QString::NormalizationForm_KC);
        if(norm.contains(QChar(0x2028))||norm.contains(QChar(0x2029))||
           norm.contains(QChar(0x0085))||norm.contains(QChar('"')))return {};
        const auto bytes=norm.trimmed().toUtf8();
        if(!structured_notes::TaskCellSafe(std::string_view(bytes.constData(),bytes.size())))return {};
      }
    }
    const auto input=source.toUtf8();
    const std::string_view view(input.constData(),input.size());
    std::vector<std::string> outputs;
    if(task=="incident-report"){
      const auto result=structured_notes::BuildIncidentReport(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="task-dependencies"){
      const auto result=structured_notes::ReviewTaskDependencies(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-evidence-coverage"||task=="table-evidence-values"){
      const auto result=structured_notes::ReconcileEvidenceCoverage(view,task=="table-evidence-values");if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-snapshot-history"){
      const auto result=structured_notes::TraceTableSnapshots(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-deployment-review"){
      const auto result=structured_notes::ReviewDeploymentCoverage(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-membership-review"){
      const auto result=structured_notes::ReviewMembershipSnapshots(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-network-identity"){
      const auto result=structured_notes::ReviewNetworkIdentity(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-capacity-review"){
      const auto result=structured_notes::ReviewCapacityTable(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-ipv4-ranges"){
      const auto result=structured_notes::ClassifyTableIpv4(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-sort-select"){
      const auto result=structured_notes::SortSelectGenericTable(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-filter"){
      const auto result=structured_notes::FilterGenericTable(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-backup-freshness"){
      const auto result=structured_notes::ReviewBackupFreshness(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-duration"){
      const auto result=structured_notes::SummarizeTableDuration(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-numeric-change"){
      const auto result=structured_notes::CompareTableNumbers(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-numeric-rollup"){
      const auto result=structured_notes::RollupTableNumbers(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-cross-count"){
      const auto result=structured_notes::CrossCountTable(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="reference-table-join"){
      const auto result=structured_notes::JoinReferenceTable(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-change-verification"){
      const auto result=structured_notes::VerifyPlannedChanges(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }else if(task=="table-compare"||task=="table-change-plan"){
      const bool plan=task=="table-change-plan";
      const auto result=structured_notes::CompareGenericTables(view,plan);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
      if(plan)outputs.insert(outputs.end(),result->plans.begin(),result->plans.end());
    }else{
      const auto result=structured_notes::AuditTableValues(view);if(!result)return {};
      outputs.assign(result->outputs.begin(),result->outputs.end());
    }
    QStringList answers;
    for(const auto& value:outputs){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="verification-extract"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseVerificationScope(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->table.rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    for(const auto& filter:parsed->filters){
      if(!filter||filter->empty())continue;
      const auto normalized=QString::fromUtf8(filter->data(),static_cast<qsizetype>(filter->size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto norm=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(norm.constData(),norm.size())))return {};
    }
    const auto result=structured_notes::VerificationExtractReport(parsed->table,parsed->filters);if(!result)return {};
    QStringList answers;
    for(const auto& value:result->tables){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="verification-target"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseVerificationMemoOrTable(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::VerificationTargetReport(*parsed);if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    for(const auto& value:result->matrices){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    // The existing matrices remain available if an additional export
    // would exceed the established size or preview-safety policy.
    if(const auto retest=structured_notes::VerificationRetestReport(*parsed);retest){
      QStringList extra;
      for(const auto& value:retest->tables){
        const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
        if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value){extra.clear();break;}
        extra<<candidate;
      }
      if(extra.size()==static_cast<qsizetype>(structured_notes::kVerificationRetestLabels.size()))answers.append(extra);
    }
    return answers;
  }
  if(task=="verification-handoff"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseVerificationMemoOrTable(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::VerificationToTaskHandoff(*parsed);if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->memo,result->tsv}){
      if(value.empty())continue;
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="task-scope"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseTaskScope(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->tasks.rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    for(const auto& filter:parsed->filters){
      if(!filter||filter->empty())continue;
      const auto normalized=QString::fromUtf8(filter->data(),static_cast<qsizetype>(filter->size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto norm=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(norm.constData(),norm.size())))return {};
    }
    const auto result=structured_notes::ExtractTaskScope(*parsed);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="task-progress"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseTaskMemoOrTable(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::TaskProgressReport(*parsed);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    if(const auto carry=structured_notes::TaskCarryForwardReport(*parsed);carry){
      QStringList extra;
      for(const auto& value:carry->tables){
        const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
        if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value){extra.clear();break;}
        extra<<candidate;
      }
      if(extra.size()==static_cast<qsizetype>(structured_notes::kTaskCarryForwardLabels.size()))answers.append(extra);
    }
    return answers;
  }
  if(task=="task-deadline-extract"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseScopedTaskDeadline(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->input.tasks.rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    for(const auto& filter:parsed->filters){
      if(!filter||filter->empty())continue;
      const auto normalized=QString::fromUtf8(filter->data(),static_cast<qsizetype>(filter->size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto norm=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(norm.constData(),norm.size())))return {};
    }
    const auto result=structured_notes::ExtractTaskDeadlineRows(parsed->input,parsed->filters);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:result->tables){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="task-reference-date"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseTaskReference(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto& row:parsed->tasks.rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::TaskReferenceDateReport(*parsed);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv,result->owner_tsv,result->priority_tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="task-compare"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseTaskComparison(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto* run:{&parsed->previous,&parsed->current})for(const auto& row:run->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::CompareTaskRegisters(*parsed);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    for(const auto& value:result->tables){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    for(const auto& value:result->rollups){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="verification-compare"){
    const auto bytes=source.toUtf8();
    const auto parsed=structured_notes::ParseVerificationComparison(std::string_view(bytes.constData(),bytes.size()));
    if(!parsed)return {};
    for(const auto* run:{&parsed->previous,&parsed->current})for(const auto& row:run->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    const auto result=structured_notes::CompareVerificationRuns(*parsed);
    if(!result)return {};
    QStringList answers;
    for(const auto& value:{result->summary,result->tsv}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    for(const auto& value:result->tables){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    for(const auto& value:result->rollups){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    if(const auto follow=structured_notes::TrackVerificationFollowup(*parsed);follow){
      QStringList extra;
      for(const auto& value:follow->tables){
        const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
        if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value){extra.clear();break;}
        extra<<candidate;
      }
      if(extra.size()==static_cast<qsizetype>(structured_notes::kVerificationFollowupTrackingLabels.size()))answers.append(extra);
    }
    return answers;
  }
  if(task=="task-register"||task=="verification-register"){
    const auto bytes=source.toUtf8();
    const auto text=std::string_view(bytes.constData(),bytes.size());
    const auto render=[&](const auto& result)->QStringList {
    if(!result)return {};
    // Inspect each NFKC-normalized value without changing the returned bytes.
    for(const auto& row:result->rows)for(const auto& value:row){
      if(value.empty())continue;
      const auto normalized=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size())).normalized(QString::NormalizationForm_KC);
      if(normalized.contains(QChar(0x2028))||normalized.contains(QChar(0x2029))||normalized.contains(QChar(0x0085)))return {};
      const auto normalized_bytes=normalized.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(normalized_bytes.constData(),normalized_bytes.size())))return {};
    }
    QStringList answers;
    for(const auto& value:{result->tsv,result->summary}){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
    };
    if(task=="verification-register"){
      const auto result=structured_notes::BuildVerificationRegister(text);
      auto answers=render(result);
      if(result&&!answers.isEmpty())if(const auto follow=structured_notes::VerificationFollowupReport(*result);follow){
        const auto candidate=QString::fromUtf8(follow->text.data(),static_cast<qsizetype>(follow->text.size()));
        if(SafePreview(task,candidate)&&candidate.toUtf8().toStdString()==follow->text)answers<<candidate;
      }
      return answers;
    }
    const auto result=structured_notes::BuildTaskRegister(text);
    auto answers=render(result);
    if(result&&!answers.isEmpty())if(const auto handoff=structured_notes::TaskHandoffReport(*result);handoff){
      const auto candidate=QString::fromUtf8(handoff->text.data(),static_cast<qsizetype>(handoff->text.size()));
      if(SafePreview(task,candidate)&&candidate.toUtf8().toStdString()==handoff->text)answers<<candidate;
    }
    if(result&&answers.size()==3)if(const auto dated=structured_notes::TaskDeadlineOrder(*result);dated){
      const auto candidate=QString::fromUtf8(dated->text.data(),static_cast<qsizetype>(dated->text.size()));
      if(SafePreview(task,candidate)&&candidate.toUtf8().toStdString()==dated->text)answers<<candidate;
    }
    return answers;
  }
  if(task=="quick-reply"){
    const auto bytes=source.toUtf8();
    const auto output=structured_notes::QuickReply(std::string_view(bytes.constData(),bytes.size()));
    if(!output)return {};
    QStringList answers;
    for(const auto& value:*output){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      if(!answers.contains(candidate))answers<<candidate;
    }
    return answers;
  }
  if(task=="change-work-plan"){
    if(source.contains(QChar(0x2028))||source.contains(QChar(0x2029))||
       source.contains(QChar(0x0085)))return {};
    const auto raw=source.toUtf8();
    const auto result=structured_notes::BuildChangeWorkPlan(std::string_view(raw.constData(),raw.size()));
    if(!result)return {};
    for(const auto& cell:result->cells){
      const auto norm=QString::fromUtf8(cell.data(),static_cast<qsizetype>(cell.size())).normalized(QString::NormalizationForm_KC);
      if(norm.contains(QChar(0x2028))||norm.contains(QChar(0x2029))||
         norm.contains(QChar(0x0085))||norm.contains(QChar('"')))return {};
      const auto bytes=norm.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(bytes.constData(),bytes.size())))return {};
    }
    QStringList answers;
    for(const auto& value:result->outputs){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="meeting-followup"){
    if(source.contains(QChar(0x2028))||source.contains(QChar(0x2029))||
       source.contains(QChar(0x0085)))return {};
    const auto raw=source.toUtf8();
    const auto result=structured_notes::ExtractMeetingFollowup(std::string_view(raw.constData(),raw.size()));
    if(!result)return {};
    for(const auto& cell:result->cells){
      const auto norm=QString::fromUtf8(cell.data(),static_cast<qsizetype>(cell.size())).normalized(QString::NormalizationForm_KC);
      if(norm.contains(QChar(0x2028))||norm.contains(QChar(0x2029))||
         norm.contains(QChar(0x0085))||norm.contains(QChar('"')))return {};
      const auto bytes=norm.trimmed().toUtf8();
      if(!structured_notes::TaskCellSafe(std::string_view(bytes.constData(),bytes.size())))return {};
    }
    QStringList answers;
    for(const auto& value:result->outputs){
      const auto candidate=QString::fromUtf8(value.data(),static_cast<qsizetype>(value.size()));
      if(!SafePreview(task,candidate)||candidate.toUtf8().toStdString()!=value)return {};
      answers<<candidate;
    }
    return answers;
  }
  if(task=="draft-audit"){
    const auto bytes=source.toUtf8();
    const auto output=draft_audit::Report(std::string_view(bytes.constData(),bytes.size()));
    if(!output)return {};
    const auto report=QString::fromUtf8(output->data(),static_cast<qsizetype>(output->size()));
    return SafePreview(task,report)?QStringList{report}:QStringList{};
  }
  if(task=="work-report"||task=="meeting-notes"){
    const auto bytes=source.toUtf8();
    const auto output=structured_notes::Format(
        std::string_view(bytes.constData(),bytes.size()),task=="meeting-notes");
    if(!output)return {};
    text=QString::fromUtf8(output->data(),static_cast<qsizetype>(output->size()));
    if(text==source||!SafePreview(task,text))return {};
    return {text};
  }
  if (task == "numbered" || task == "checklist" ||
      task == "unique-lines" || task == "tidy-lines") {
    const auto lines = source.split('\n');
    QStringList result;
    QSet<QString> seen;
    int number = 0;
    for (const QString& line : lines) {
      if (task == "tidy-lines") {
        // Keep leading spaces and tabs (indentation and table columns).
        // Remove only trailing ordinary spaces and duplicate blank lines.
        QString clean = line;
        while (!clean.isEmpty() &&
               (clean.back() == QChar(' ') || clean.back() == QChar(0x3000))) {
          clean.chop(1);
        }
        if (clean.trimmed().isEmpty()) {
          if (!result.isEmpty() && !result.back().isEmpty()) result << QString();
        } else {
          result << clean;
        }
        continue;
      }
      if (task == "unique-lines") {
        // Exact (not fuzzy) equality avoids merging different host names,
        // IPs, values, or indentation. Preserve ordering and blank lines.
        if (line.trimmed().isEmpty()) {
          result << line;
        } else if (!seen.contains(line)) {
          seen.insert(line);
          result << line;
        }
        continue;
      }
      if (line.trimmed().isEmpty()) {
        result << line;
        continue;
      }
      QString prefix = task == "numbered"
                           ? QString::number(++number) + QStringLiteral(". ")
                           : QStringLiteral("□ ");
      result << prefix + line;
    }
    if (task == "tidy-lines" && !result.isEmpty() && result.back().isEmpty())
      result.removeLast();
    text = result.join('\n');
    if (!SafePreview(task, text)) return {};
  } else if (task == "fix") {
    text.replace("ありがとうござます", "ありがとうございます")
        .replace("ありがとございます", "ありがとうございます")
        .replace("お世話になております", "お世話になっております")
        .replace("おせわになております", "お世話になっております")
        .replace("おねがします", "お願いします")
        .replace("いただけますでしょか", "いただけますでしょうか")
        .replace("よろくお願いします", "よろしくお願いします")
        .replace("させて頂きます", "させていただきます")
        .replace("承知致しました", "承知いたしました");
  } else if (task == "request") {
    const auto alternatives = request_context::Rewrite(source.toUtf8().toStdString());
    if (!alternatives) return {};
    QStringList results;
    const auto tokens = ProtectedBusinessTokens(source);
    for (const auto& variant : *alternatives) {
      const QString value=QString::fromUtf8(variant.data(),static_cast<qsizetype>(variant.size()));
      if (!SafePreview(task,value) || ProtectedBusinessTokens(value)!=tokens) return {};
      if (value!=source && !results.contains(value)) results<<value;
    }
    return results;
  } else if (task == "compact") {
    text.replace("ご確認いただくことは可能でしょうか", "ご確認いただけますか")
        .replace("していただくことはできますか", "していただけますか")
        .replace("まず最初に", "最初に")
        .replace("ということになります", "ということです")
        .replace("することができます", "できます")
        .replace("することが可能です", "できます");
  } else if (task == "list" || task == "extract") {
    const QStringList sentences = Sentences(source);
    if (sentences.size() < 2) return {};
    if (task == "list") {
      text = QStringLiteral("・") + sentences.join(QStringLiteral("\n・"));
    } else {
      // Extract original sentences only, keeping action items and decisions.
      static const QRegularExpression salient(
          QStringLiteral("決定|結論|必要|変更|期限|中止|延期|お願いします|"
                         "ください|完了|重要"));
      QStringList found;
      for (const QString& sentence : sentences) {
        if (sentence.contains(salient) && !found.contains(sentence))
          found << sentence;
        if (found.size() >= 3) break;
      }
      if (found.isEmpty() || found.size() >= sentences.size()) return {};
      text = found.join('\n');
    }
  } else {
    return {};
  }
  if (source == text || !SafePreview(task,text)) return {};
  // Extraction intentionally returns a subset of complete original sentences.
  // All other ordinary prose rules must preserve every numeric/Latin token
  // exactly, in its original order, even after Japanese replacements.
  if ((task=="fix" || task=="compact" || task=="list") &&
      ProtectedBusinessTokens(source)!=ProtectedBusinessTokens(text))return {};
  return {text};
}
QString ComposeTripleChangeDraft(const QString& before,const QString& planned,
    const QString& observed){
  const QString task="table-change-verification";
  if(before.toUtf8().size()+planned.toUtf8().size()+observed.toUtf8().size()>32768)return {};
  const std::array<QString,3> sources={before,planned,observed};
  const std::array<QString,3> labels={"変更前","予定値","実績値"};
  std::map<QString,std::array<QString,3>> values;
  QStringList order;
  const auto cell_safe=[](const QString& cell){
    if(cell.isEmpty())return true;
    const auto norm=cell.normalized(QString::NormalizationForm_KC);
    if(norm.contains(QChar('"'))||norm.contains(QChar(0x2028))||
       norm.contains(QChar(0x2029))||norm.contains(QChar(0x0085)))return false;
    const auto a=cell.toUtf8(),b=norm.trimmed().toUtf8();
    return structured_notes::TaskCellSafe(std::string_view(a.constData(),a.size()))&&
           structured_notes::TaskCellSafe(std::string_view(b.constData(),b.size()));
  };
  for(size_t slot=0;slot<sources.size();++slot){
    auto table=sources[slot];table.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    if(table.endsWith(QChar('\n')))table.chop(1);
    if(!SafeRuleSelection(task,table))return {};
    auto rows=table.split(QChar('\n'),Qt::KeepEmptyParts);
    if(rows.isEmpty()||rows.size()>101)return {};
    const auto header=rows.takeFirst();
    if(header!=QStringLiteral("範囲\t項目\t値")&&header!=QStringLiteral("範囲\t項目\t")+labels[slot])return {};
    QSet<QString> seen;
    for(const auto& row:rows){
      const auto cells=row.split(QChar('\t'),Qt::KeepEmptyParts);
      if(cells.size()!=3||cells[0].isEmpty()||cells[1].isEmpty()||
         cells[0]==QStringLiteral("【空値】")||cells[1]==QStringLiteral("【空値】"))return {};
      for(const auto& cell:cells)if(!cell_safe(cell))return {};
      const auto key=cells[0]+QChar('\t')+cells[1];
      // Duplicates in any source must be resolved before merging. Never
      // pick the first value or create a Cartesian join.
      if(seen.contains(key))return {};
      seen.insert(key);
      if(!values.contains(key)){if(order.size()>=100)return {};order<<key;}
      values[key][slot]=cells[2];
    }
  }
  if(order.isEmpty())return {};
  QString result=QStringLiteral("範囲\t項目\t変更前\t予定値\t実績値");
  for(const auto& key:order){
    result+=QChar('\n')+key;
    for(const auto& cell:values.at(key))result+=QChar('\t')+cell;
  }
  // Existing exact verification validates the complete combined draft.
  // Unmatched source keys remain empty (unknown), not confirmed empty.
  return Suggestions(task,result).isEmpty()?QString():result;
}

bool SupportsPairedTableInput(const QString& task){
  return task=="table-message-drafts"||task=="table-compare"||task=="table-change-plan"||
      task=="reference-table-join"||task=="table-membership-review"||
      task=="table-deployment-review";
}
QString ComposePairedTableDraft(const QString& task,const QString& first,
    const QString& second,const QString& keys,const QString& columns){
  if(!SupportsPairedTableInput(task))return {};
  const bool join=task=="reference-table-join";
  const bool deployment=task=="table-deployment-review";
  const bool fixed=deployment||task=="table-membership-review";
  auto clean=[](QString value){
    value.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    if(value.endsWith(QChar('\n')))value.chop(1);
    return value;
  };
  if(task=="table-message-drafts"){
    if(!keys.isEmpty()||!columns.isEmpty())return {};
    auto authored=first;
    authored.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    const auto pasted=clean(second);
    if(authored.isEmpty()||pasted.isEmpty())return {};
    const auto out=QStringLiteral("【テンプレート】\n")+authored+QStringLiteral("\n【データ】\n")+pasted;
    return Suggestions(task,out).isEmpty()?QString():out;
  }
  const auto a=clean(first),b=clean(second),k=clean(keys),c=clean(columns);
  if(a.isEmpty()||b.isEmpty()||a.toUtf8().size()+b.toUtf8().size()>32768)return {};
  // A pasted table cannot introduce structural markers from another slot.
  const QStringList reserved={"【前回】","【今回】","【元表】","【参照表】","【対象】","【実績】"};
  for(const auto& table:{a,b})for(const auto& row:table.split(QChar('\n'),Qt::KeepEmptyParts))
    if(row.isEmpty()||reserved.contains(row)||row.contains(QChar('\r')))return {};
  QString out;
  if(fixed){
    if(!k.isEmpty()||!c.isEmpty())return {};
  }else{
    auto names=[](const QString& value,int maximum)->QStringList{
      auto parts=value.split(QChar('\n'),Qt::KeepEmptyParts);
      if(parts.isEmpty()||parts.size()>maximum)return {};
      QStringList seen;
      for(const auto& part:parts){
        if(part.isEmpty()||part.contains(QChar('\t'))||part.contains(QChar('\r'))||seen.contains(part))return {};
        auto bytes=part.toUtf8();
        if(!structured_notes::TaskCellSafe(std::string_view(bytes.constData(),bytes.size())))return {};
        seen<<part;
      }
      return seen;
    };
    const auto key_names=names(k,4);if(key_names.isEmpty())return {};
    out=QStringLiteral("照合列：")+key_names.join(QChar('\t'))+QChar('\n');
    if(!c.isEmpty()){
      const auto column_names=names(c,32);if(column_names.isEmpty())return {};
      out+=(join?QStringLiteral("追加列："):QStringLiteral("比較列："))+column_names.join(QChar('\t'))+QChar('\n');
    }
  }
  out+=(deployment?QStringLiteral("【対象】"):join?QStringLiteral("【元表】"):QStringLiteral("【前回】"))+QChar('\n')+a+QChar('\n');
  out+=(deployment?QStringLiteral("【実績】"):join?QStringLiteral("【参照表】"):QStringLiteral("【今回】"))+QChar('\n')+b;
  // Reuse the existing complete rule validation, including NFKC formula,
  // sensitive value guards and output limits. No action or model invocation.
  return Suggestions(task,out).isEmpty()?QString():out;
}
}  // namespace mozc::gui::assist
