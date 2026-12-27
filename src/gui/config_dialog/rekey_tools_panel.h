// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_TOOLS_PANEL_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_TOOLS_PANEL_H_

#include <functional>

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
QString ExportPhraseTable(const QJsonArray& phrases);
QByteArray ExportPhrases(const QJsonArray& phrases);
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
