// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_
#define MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_

class QWidget;

namespace mozc::gui {
// Opens an ephemeral local draft. Never imports from the active app.
void ShowRekeyAssistant(QWidget* parent);
}  // namespace mozc::gui
#endif  // MOZC_GUI_REKEY_ASSIST_ASSISTANT_DIALOG_H_
