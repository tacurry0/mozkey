// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_SETTINGS_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_SETTINGS_H_

#include <QString>
#include <QWidget>
#include <functional>
#include <optional>
#include <cstdint>

class QComboBox;
class QDialog;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QTabWidget;
class QVBoxLayout;

namespace mozc::gui {

// This widget manages navigation, not settings storage. The original controls,
// their signal connections and CompareAndSetConfig remain authoritative.
struct RekeySettingsActions {
  std::function<void()> assistant;
  std::function<void(int)> tools;
  std::function<void()> export_theme;
  std::function<void()> import_theme;
  std::function<void()> changed;
  std::function<void()> diagnostics;
};

class RekeySettings final : public QWidget {
 public:
  RekeySettings(QDialog* dialog, QTabWidget* tabs, QVBoxLayout* parent_layout,
                QWidget* lexicon, const QString& build,
                const RekeySettingsActions& actions);
  void LoadCorrection(std::optional<uint32_t> value);
  std::optional<uint32_t> Correction() const;

 protected:
  bool eventFilter(QObject* object, QEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  void Navigate(QWidget* page);
  void Filter(const QString& query);
  QTabWidget* tabs_;
  QListWidget* rail_;
  QLineEdit* search_;
  QLabel* title_;
  QLabel* empty_;
  QComboBox* compact_;
  QComboBox* level_;
  QWidget* sidebar_;
};
}  // namespace mozc::gui
#endif  // MOZC_GUI_CONFIG_DIALOG_REKEY_SETTINGS_H_
