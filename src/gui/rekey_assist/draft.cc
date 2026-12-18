// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/draft.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>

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
  if (task == "ko") return result.contains(hangul) && !result.contains(kana);
  if (task == "tw") return result.contains(han) && !result.contains(kana);
  if (task == "ja") return result.contains(kana);
  if (task == "en")
    return result.contains(latin) && !result.contains(kana) &&
           !result.contains(han) && !result.contains(hangul);
  return true;
}

QStringList Suggestions(const QString& task, const QString& source) {
  if (!SafeSelection(source)) return {};
  QString text = source;
  if (task == "fix") {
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
    static const QRegularExpression request(
        QStringLiteral("^(?:ご)?(確認|検討|対応|返信|連絡|共有|調整|回答)(?:を)"
                       "?お願いします[。！!]?$"));
    const auto match = request.match(source.trimmed());
    if (!match.hasMatch()) return {};
    return {QStringLiteral("ご%1をお願いいたします。").arg(match.captured(1)),
            QStringLiteral("お手数ですが、ご%1いただけますと幸いです。")
                .arg(match.captured(1)),
            QStringLiteral("ご%1のほど、よろしくお願いいたします。")
                .arg(match.captured(1))};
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
  if (source == text) return {};
  return {text};
}
}  // namespace mozc::gui::assist
