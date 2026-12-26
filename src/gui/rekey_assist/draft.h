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
QStringList Suggestions(const QString& task, const QString& source);
}  // namespace mozc::gui::assist
#endif
