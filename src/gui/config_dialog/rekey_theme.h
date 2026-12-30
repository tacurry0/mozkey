// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_THEME_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_THEME_H_

#include <QByteArray>
#include <cstdint>
#include <functional>

class QPushButton;
class QWidget;

namespace mozc::gui {
// Only named appearance controls participate. Never serialize the Config
// itself: it may contain user words, phrases and model prompt settings.
inline constexpr int kRekeyThemeMaxBytes = 64 * 1024;
QByteArray EncodeRekeyTheme(QWidget* root);
bool ApplyRekeyTheme(QWidget* root, const QByteArray& json,
                     const std::function<void(QPushButton*, uint32_t)>& set_color);
}  // namespace mozc::gui
#endif  // MOZC_GUI_CONFIG_DIALOG_REKEY_THEME_H_
