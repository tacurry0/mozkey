// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_DRAFT_H_
#define MOZC_GUI_REKEY_ASSIST_DRAFT_H_
#include <QString>
#include <QStringList>

namespace mozc::gui::assist {
bool SafeSelection(const QString& text);
bool IsLocalRule(const QString& task);
// Search only fixed action metadata, never source/candidate text. Group:
// 0 all, 1 deterministic rules, 2 installed AI pack, 3 local Ollama.
bool AssistantTaskMatches(const QString& id,const QString& label,
                          const QString& query,int group);
bool SafeRuleSelection(const QString& task, const QString& text, const QString& private_terms = {});
bool SafePreview(const QString& task, const QString& result);
// Cross-language protected names are permitted only as exact ordered source literals.
bool SafeResultPreview(const QString& task,const QString& result,
                       const QString& original,const QString& private_terms);
// Explicit session-only exact terms. Selection never infers names, modifies
// source text, invokes a model or persists anything. Atomic on invalid input.
struct ProtectedLiteralSelection {
  QString terms;
  int added=0;
  bool valid=false;
};
ProtectedLiteralSelection AddProtectedLiterals(const QString& task,const QString& source,
    const QString& existing,const QStringList& selected);
QStringList QuotedProtectedLiterals(const QString& task,const QString& source,
                                   const QString& existing);
// Exact two-document comparison, distinct from the table-pair API. Empty
// on one side is meaningful; no normalization, file reads, or source edit.
QString ComposeDraftVersionPair(const QString& before,const QString& after);
// Build an explicit two-table draft with no inferred mapping or source edit.
bool SupportsPairedTableInput(const QString& task);
QString ComposePairedTableDraft(const QString& task,const QString& first,
    const QString& second,const QString& keys,const QString& columns);
// Explicit three-source union for change verification. No inferred key,
// duplicate assignment, absent-as-zero or source modification.
QString ComposeTripleChangeDraft(const QString& before,const QString& planned,
    const QString& observed);
// Build plain-text, labelled report sections in their original order. No
// spreadsheet merge, generated content, storage or clipboard action.
QString ComposeReportBundle(const QString& task,const QString& original,
    const QStringList& labels,const QStringList& outputs,const QList<int>& selected);
QStringList Suggestions(const QString& task, const QString& source);
}  // namespace mozc::gui::assist
#endif
