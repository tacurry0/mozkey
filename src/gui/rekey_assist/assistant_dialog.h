// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_
#define MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_

#include <functional>

class QWidget;

namespace mozc::gui {
// Opens an ephemeral local draft. Never imports from the active app.
// Recheck the caller-owned live privacy setting before processing drafts.
void ShowRekeyAssistant(QWidget* parent,std::function<bool()> allowed);
}  // namespace mozc::gui
#endif  // MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_
