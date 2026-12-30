// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_TOOLS_PANEL_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_TOOLS_PANEL_H_

#include <functional>
#include <optional>

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

class QPlainTextEdit;
namespace mozc::gui {
// Only transient UI state. The actual persisted phrases remain on the
// existing repeated Config.RekeyPhrase field (including v0.1 entries).
struct RekeyToolsDraft {
  QJsonArray phrases;
  QJsonObject picker;
  bool context_symbols = false;
  bool typing_stats = false;
  QJsonArray typo_rules;
  QJsonArray pinned_tools;
  QJsonArray terminology_presets;
  QJsonArray export_presets;
  void Set(QPlainTextEdit* edit) const;
  static RekeyToolsDraft Get(const QPlainTextEdit* edit);
};

using RekeyPrivacyProbe = std::function<bool()>;
void OpenRekeyTools(QPlainTextEdit* edit, int initial_tab = 0);

namespace tools_panel {
QJsonArray CanonicalTerminologyPresets(const QJsonArray& input);
QJsonArray DecodeTerminologyPresets(const QByteArray& data);
QJsonArray CanonicalExportPresets(const QJsonArray& input);
QJsonArray DecodeExportPresets(const QByteArray& data);
struct EventXmlReport {
  QString events_tsv,fields_tsv,groups_tsv,hosts_tsv,activities_tsv,named_data_tsv,named_header,error;
  QMap<QString,QStringList> named_lines;
  qint64 error_line=0;
  int events=0,fields=0,group_count=0,missing_id=0,missing_time=0;
  int host_group_count=0,activity_links=0,missing_computer=0,missing_activity=0,named_data_count=0;
  bool formula_like=false,named_output_limited=false;
};
EventXmlReport ParseEventXml(const QString& input);
QString NamedEventDataTsv(const EventXmlReport& report,const QString& exact_name);
bool ParseTypoRules(const QString& text, QJsonArray* rules, QString* error);
// Strict UTF-8 TSV export/import of correction-rule drafts. Existing
// conflicting entries are retained; imports never save settings directly.
// Edit a single exact persisted index in a parsed rule draft. No partial
// write, no settings access. A null replacement removes that selected rule.
struct TypoRuleEditPlan {
  QJsonArray rows;
  QString text;
  QString error;
  bool changed=false;
};
TypoRuleEditPlan EditTypoRuleDraft(const QString& current, int index,
                                  const std::optional<QJsonObject>& replacement);
QByteArray ExportTypoRules(const QString& text, QString* error);
bool MergeTypoRuleFile(const QByteArray& data, const QString& current,
                       QString* merged, int* added, int* duplicates,
                       QStringList* conflicts, QString* error);
bool ImportPhrases(const QByteArray& data, QJsonArray* dest);
struct PhraseTablePreview {
  QJsonArray merged;
  QJsonArray additions;
  int added=0,duplicates=0,metadata_conflicts=0;
  QString error;
};
PhraseTablePreview PreviewPhraseTable(const QString& text,bool csv,bool header,
                                     const QJsonArray& current);
// Exact persisted row indexes, independent of the filtered UI. Only metadata
// is edited; an invalid selection or over-limit result never changes the draft.
struct PhraseOrganizePlan {
  QJsonArray merged;
  int changed = 0;
  QString error;
};
PhraseOrganizePlan OrganizePhrases(const QJsonArray& current,
                                  const QVector<int>& selected,
                                  const std::optional<QString>& category,
                                  int favorite);
QString ExportPhraseTable(const QJsonArray& phrases);
QByteArray ExportPhrases(const QJsonArray& phrases);
// Explicit portable bundle for two user-maintained input assets only.
// No clipboard, typing records, application settings or learned history.
struct InputAssetPlan {
  QJsonArray phrases;
  QString typo_text;
  int phrase_added=0,phrase_duplicates=0,phrase_conflicts=0;
  int typo_added=0,typo_duplicates=0,typo_conflicts=0;
  QString error;
};
QByteArray ExportInputAssets(const QJsonArray& phrases,const QString& typo_text,
                             QString* error);
InputAssetPlan PreviewInputAssets(const QByteArray& data,
                                  const QJsonArray& current_phrases,
                                  const QString& current_typos);

struct Clip {
  QString text;
  qint64 created;
  bool pinned = false;
  bool favorite = false;
};
struct Clips {
  QVector<Clip> entries;
  int limit = 20;
  int days = 7;
  QStringList excluded;
  bool enabled = false;

  bool Prune(qint64 now);
  bool Add(const QString& text, qint64 now);
  bool Allowed(const QString& process, bool private_or_sensitive) const;
  QByteArray Encode() const;
  bool Decode(const QByteArray& bytes);
};
}  // namespace tools_panel
}  // namespace mozc::gui
#endif  // MOZC_GUI_CONFIG_DIALOG_REKEY_TOOLS_PANEL_H_
