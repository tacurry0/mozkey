// Copyright 2026 Rekey contributors. See LICENSE.
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_LEXICON_SETTINGS_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_LEXICON_SETTINGS_H_

#include <functional>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace mozc::config {
class Config;
}

namespace mozc::gui {

class RekeyLexiconSettings final : public QWidget {
 public:
  explicit RekeyLexiconSettings(QWidget* parent = nullptr);
  void Load(const config::Config& config);
  void Save(config::Config* config);
  std::function<void()> changed;

 private:
  void AddRule();
  void SetRule(int row, const QString& name, int style);
  void RefreshButtons();
  void ManageHistory();

  QCheckBox* enabled_;
  QCheckBox* learning_;
  QTableWidget* rules_;
  QLineEdit* name_;
  QComboBox* style_;
  QComboBox* examples_;
  QPushButton* save_rule_;
  QPushButton* delete_rule_;
  QLabel* message_;
  bool editable_ = false;
  bool rules_changed_ = false;
};

}  // namespace mozc::gui
#endif  // MOZC_GUI_CONFIG_DIALOG_REKEY_LEXICON_SETTINGS_H_
