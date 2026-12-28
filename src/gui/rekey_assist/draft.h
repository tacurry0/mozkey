// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_DRAFT_H_
#define MOZC_GUI_REKEY_ASSIST_DRAFT_H_
#include <QString>
#include <QStringList>

namespace mozc::gui::assist {
bool SafeSelection(const QString& text);
bool IsLocalRule(const QString& task);
bool SafeRuleSelection(const QString& task, const QString& text, const QString& private_terms = {});
bool SafePreview(const QString& task, const QString& result);
// Cross-language protected names are permitted only as exact ordered source literals.
bool SafeResultPreview(const QString& task,const QString& result,
                       const QString& original,const QString& private_terms);
QStringList Suggestions(const QString& task, const QString& source);
}  // namespace mozc::gui::assist
#endif
