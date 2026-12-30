// Copyright 2026 Rekey contributors. See LICENSE.
#include "gui/config_dialog/rekey_lexicon_settings.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QString>
#include <QTableWidget>
#include <QVBoxLayout>

#include "client/client.h"
#include "protocol/config.pb.h"
#include "rewriter/rekey_lexicon.h"

namespace mozc::gui {
namespace {

QLabel* Note(QVBoxLayout* layout, const QString& text) {
  auto* label = new QLabel(text);
  label->setWordWrap(true);
  label->setTextFormat(Qt::PlainText);
  layout->addWidget(label);
  return label;
}

QTableWidget* MakeTable(QVBoxLayout* layout, const QString& title,
                        const QStringList& headers) {
  auto* table = new QTableWidget(0, headers.size());
  table->setAccessibleName(title);
  table->setHorizontalHeaderLabels(headers);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::SingleSelection);
  table->verticalHeader()->hide();
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->setMinimumHeight(table->fontMetrics().height() * 7);
  layout->addWidget(table, 1);
  return table;
}

QPushButton* Button(QHBoxLayout* layout, const QString& text) {
  auto* button = new QPushButton(text);
  button->setAutoDefault(false);
  layout->addWidget(button);
  return button;
}

bool Confirm(QWidget* parent, const QString& text) {
  return QMessageBox::question(parent, QStringLiteral("Rekey 追加辞書"),
                               text, QMessageBox::Yes | QMessageBox::No,
                               QMessageBox::No) == QMessageBox::Yes;
}

}  // namespace

RekeyLexiconSettings::RekeyLexiconSettings(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  auto* profile_box = new QGroupBox(QStringLiteral("アプリごとの変換スタイル"));
  auto* profile = new QVBoxLayout(profile_box);
  layout->addWidget(profile_box, 1);
  Note(profile, QStringLiteral(
      "実行ファイル名を登録すると、対応する語句を通常候補の次から優先します。"
      "未登録のアプリには共通設定を使います。"));
  auto* entry = new QHBoxLayout();
  profile->addLayout(entry);
  name_ = new QLineEdit();
  name_->setAccessibleName(QStringLiteral("実行ファイル名"));
  name_->setPlaceholderText(QStringLiteral("例：outlook.exe"));
  name_->setMaxLength(rekey::kMaxAppName + 1);
  entry->addWidget(name_, 1);
  style_ = new QComboBox();
  style_->setAccessibleName(QStringLiteral("変換スタイル"));
  style_->addItems({QStringLiteral("標準"), QStringLiteral("ビジネス"),
                    QStringLiteral("チャット"), QStringLiteral("文書"),
                    QStringLiteral("コード"), QStringLiteral("端末")});
  entry->addWidget(style_);
  save_rule_ = Button(entry, QStringLiteral("追加・更新"));
  rules_ = MakeTable(profile, QStringLiteral("登録アプリ"),
                     {QStringLiteral("実行ファイル名"), QStringLiteral("スタイル")});
  rules_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  rules_->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  auto* toolbar = new QHBoxLayout();
  profile->addLayout(toolbar);
  examples_ = new QComboBox();
  examples_->setAccessibleName(QStringLiteral("設定例を選択して入力欄に読み込む"));
  examples_->addItem(QStringLiteral("設定例から選ぶ"));
  for (const auto& [exe, style] : {
           std::pair{"outlook.exe", 1}, {"olk.exe", 1}, {"ms-teams.exe", 2},
           {"teams.exe", 2}, {"winword.exe", 3}, {"code.exe", 4},
           {"powershell.exe", 5}, {"pwsh.exe", 5}}) {
    examples_->addItem(QString::fromLatin1(exe), style);
  }
  toolbar->addWidget(examples_);
  toolbar->addStretch();
  delete_rule_ = Button(toolbar, QStringLiteral("選択した設定を削除"));
  message_ = Note(profile, {});
  connect(examples_, &QComboBox::activated, this, [this](int index) {
    if (!editable_ || index < 1) return;
    name_->setText(examples_->itemText(index));
    style_->setCurrentIndex(examples_->itemData(index).toInt());
    examples_->setCurrentIndex(0);
    save_rule_->setFocus();
  });
  connect(name_, &QLineEdit::textChanged, this, [this] { RefreshButtons(); });
  connect(save_rule_, &QPushButton::clicked, this, [this] { AddRule(); });
  connect(rules_, &QTableWidget::itemSelectionChanged, this, [this] {
    const int row = rules_->currentRow();
    if (row >= 0 && rules_->item(row, 0) && rules_->item(row, 1)) {
      name_->setText(rules_->item(row, 0)->text());
      style_->setCurrentIndex(rules_->item(row, 1)->data(Qt::UserRole).toInt());
    }
    RefreshButtons();
  });
  connect(delete_rule_, &QPushButton::clicked, this, [this] {
    if (!editable_ || rules_->currentRow() < 0) return;
    rules_->removeRow(rules_->currentRow());
    rules_->setCurrentCell(-1, -1);
    name_->clear();
    rules_changed_ = true;
    RefreshButtons();
    if (changed) changed();
  });

  auto* dictionary_box = new QGroupBox(QStringLiteral("追加辞書と学習"));
  auto* dictionary = new QVBoxLayout(dictionary_box);
  layout->addWidget(dictionary_box);
  enabled_ = new QCheckBox(QStringLiteral("IT・ビジネス・スポーツなどの追加候補を表示"));
  learning_ = new QCheckBox(QStringLiteral("選んだ追加候補の回数をこの PC に記憶"));
  dictionary->addWidget(enabled_);
  dictionary->addWidget(learning_);
  Note(dictionary, QStringLiteral(
      "登録アプリごとに語句 ID と回数を保存します。未登録は共通で、"
      "固有名詞枠は対象外です。オフにしても過去の回数は残ります。"));
  auto* links = new QHBoxLayout();
  dictionary->addLayout(links);
  auto* history = Button(links, QStringLiteral("選択履歴の管理・バックアップ…"));
  links->addStretch();
  connect(enabled_, &QCheckBox::toggled, this, [this](bool enabled) {
    learning_->setEnabled(enabled);
    if (changed) changed();
  });
  connect(learning_, &QCheckBox::toggled, this,
          [this] { if (changed) changed(); });
  connect(history, &QPushButton::clicked, this, [this] { ManageHistory(); });
  RefreshButtons();
}

void RekeyLexiconSettings::Load(const config::Config& config) {
  const QSignalBlocker block_dictionary(enabled_);
  const QSignalBlocker block_learning(learning_);
  const QSignalBlocker block_table(rules_);
  enabled_->setChecked(config.enable_rekey_lexicon());
  learning_->setChecked(config.learn_rekey_lexicon());
  learning_->setEnabled(enabled_->isChecked());
  rules_->setRowCount(0);
  rules_changed_ = false;
  editable_ = config.rekey_app_profiles_size() <= rekey::kMaxAppProfiles;
  std::set<std::string> names;
  for (const auto& profile : config.rekey_app_profiles()) {
    const auto name = rekey::AppBasename(profile.executable());
    if (!editable_ || name.empty() || !names.emplace(name).second ||
        profile.style() > rekey::kLastAppStyle) {
      editable_ = false;
      rules_->setRowCount(0);
      break;
    }
    SetRule(rules_->rowCount(), QString::fromStdString(name), profile.style());
  }
  name_->clear();
  name_->setEnabled(editable_);
  examples_->setEnabled(editable_);
  style_->setCurrentIndex(0);
  style_->setEnabled(editable_);
  RefreshButtons();
}

void RekeyLexiconSettings::Save(config::Config* config) {
  if (enabled_->isChecked() != config->enable_rekey_lexicon())
    config->set_enable_rekey_lexicon(enabled_->isChecked());
  if (learning_->isChecked() != config->learn_rekey_lexicon())
    config->set_learn_rekey_lexicon(learning_->isChecked());
  if (!editable_ || !rules_changed_) return;
  // Preserve unknown nested fields on surviving rules.
  auto originals = config->rekey_app_profiles();
  config->clear_rekey_app_profiles();
  for (int row = 0; row < rules_->rowCount(); ++row) {
    const auto name = rules_->item(row, 0)->text().toStdString();
    auto* rule = config->add_rekey_app_profiles();
    for (const auto& previous : originals) {
      if (rekey::AppBasename(previous.executable()) == name) {
        *rule = previous;
        break;
      }
    }
    rule->set_executable(name);
    rule->set_style(rules_->item(row, 1)->data(Qt::UserRole).toUInt());
  }
}

void RekeyLexiconSettings::SetRule(int row, const QString& name, int style) {
  if (row == rules_->rowCount()) rules_->insertRow(row);
  rules_->setItem(row, 0, new QTableWidgetItem(name));
  auto* label = new QTableWidgetItem(style_->itemText(style));
  label->setData(Qt::UserRole, style);
  rules_->setItem(row, 1, label);
}

void RekeyLexiconSettings::AddRule() {
  const auto normalized = rekey::AppBasename(name_->text().toStdString());
  if (!editable_ || normalized.empty()) return;
  const auto name = QString::fromStdString(normalized);
  int row = 0;
  while (row < rules_->rowCount() && rules_->item(row, 0)->text() != name) ++row;
  if (row >= rekey::kMaxAppProfiles) {
    message_->setText(QStringLiteral("登録上限は 32 件です。不要な設定を削除してください。"));
    return;
  }
  SetRule(row, name, style_->currentIndex());
  rules_->setCurrentCell(row, 0);
  rules_changed_ = true;
  RefreshButtons();
  if (changed) changed();
}

void RekeyLexiconSettings::RefreshButtons() {
  const bool valid = !rekey::AppBasename(name_->text().toStdString()).empty();
  save_rule_->setEnabled(editable_ && valid);
  delete_rule_->setEnabled(editable_ && !rules_->selectedItems().empty());
  if (!editable_) {
    message_->setText(QStringLiteral("未対応または重複する設定を検出しました。"
                                     "既存の登録を変更せず保持します。"));
  } else if (!name_->text().isEmpty() && !valid) {
    message_->setText(QStringLiteral("パスを含めず、半角英数字・空白・._- で"
                                     "末尾が .exe の名前を入力してください。"));
  } else {
    message_->setText(QStringLiteral("同名の設定は更新します。登録を削除しても"
                                     "選択履歴は別に残ります。"));
  }
}

void RekeyLexiconSettings::ManageHistory() {
  using rekey::Counts;
  client::Client client;
  std::string snapshot;
  const auto read = [&] {
    return client.RekeyLexiconHistory(&snapshot) ? rekey::DecodeCounts(snapshot)
                                                : std::nullopt;
  };
  auto counts = read();
  if (!counts) {
    QMessageBox::warning(this, QStringLiteral("追加辞書"),
        QStringLiteral("選択履歴を取得できません。Rekey サーバーとデータの形式を確認してください。"));
    return;
  }
  std::map<uint64_t, QString> labels{{0, QStringLiteral("共通")}};
  for (int i = 0; i < rules_->rowCount(); ++i) {
    const auto name = rules_->item(i, 0)->text();
    labels[rekey::AppScope(name.toStdString())] = name;
  }
  QDialog dialog(this);
  dialog.setWindowTitle(QStringLiteral("追加辞書の選択履歴"));
  dialog.resize(695, 470);
  auto* layout = new QVBoxLayout(&dialog);
  Note(layout, QStringLiteral("削除・復元はすぐに反映されます。"
                               "通常の学習履歴とユーザー辞書は変更しません。"));
  auto* rows = MakeTable(layout, dialog.windowTitle(),
      {QStringLiteral("アプリ"), QStringLiteral("読み"),
       QStringLiteral("表記"), QStringLiteral("回数")});
  rows->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  rows->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  auto* edit = new QHBoxLayout();
  layout->addLayout(edit);
  auto* remove = Button(edit, QStringLiteral("選択した履歴を削除"));
  auto* clear = Button(edit, QStringLiteral("すべて削除"));
  edit->addStretch();
  auto* files = new QHBoxLayout();
  layout->addLayout(files);
  auto* backup = Button(files, QStringLiteral("バックアップ…"));
  auto* restore = Button(files, QStringLiteral("復元…"));
  files->addStretch();
  auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
  close->button(QDialogButtonBox::Close)->setText(QStringLiteral("閉じる"));
  layout->addWidget(close);
  connect(close, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  std::vector<rekey::Selection> keys;
  const auto update = [&] {
    rows->setRowCount(0);
    keys.clear();
    int row = 0;
    for (const auto& [key, count] : *counts) {
      const auto* term = rekey::FindTerm(key.second);
      if (!term) continue;
      const auto label = labels.find(key.first);
      const QString app = label == labels.end()
          ? QStringLiteral("未登録 %1").arg(QString::number(key.first, 16).right(6))
          : label->second;
      rows->insertRow(row);
      keys.push_back(key);
      rows->setItem(row, 0, new QTableWidgetItem(app));
      rows->setItem(row, 1, new QTableWidgetItem(
          QString::fromUtf8(term->key.data(), term->key.size())));
      rows->setItem(row, 2, new QTableWidgetItem(
          QString::fromUtf8(term->text.data(), term->text.size())));
      rows->setItem(row, 3, new QTableWidgetItem(QString::number(count)));
      ++row;
    }
    clear->setEnabled(!counts->empty());
    remove->setEnabled(false);
    backup->setEnabled(!counts->empty());
  };
  const auto commit = [&](Counts replacement) {
    const auto bytes = rekey::EncodeCounts(replacement);
    if (!client.RekeyLexiconHistory(&snapshot, &bytes)) {
      QMessageBox::warning(&dialog, dialog.windowTitle(),
          QStringLiteral("履歴が変わったか、保存を確認できません。"
                         "履歴を開き直して確認してください。"));
      dialog.reject();
      return;
    }
    *counts = std::move(replacement);
    update();
  };
  connect(rows, &QTableWidget::itemSelectionChanged, &dialog, [=] {
    remove->setEnabled(!rows->selectedItems().empty());
  });
  connect(remove, &QPushButton::clicked, &dialog, [&] {
    const int row = rows->currentRow();
    if (row < 0 || static_cast<size_t>(row) >= keys.size() ||
        !Confirm(&dialog, QStringLiteral("選択した履歴を削除しますか？"))) return;
    auto replacement = *counts;
    replacement.erase(keys[row]);
    commit(std::move(replacement));
  });
  connect(clear, &QPushButton::clicked, &dialog, [&] {
    if (Confirm(&dialog, QStringLiteral("すべての追加辞書の履歴を削除しますか？")))
      commit({});
  });
  const QString filter = QStringLiteral("Rekey 追加辞書の履歴 (*.rkl)");
  connect(backup, &QPushButton::clicked, &dialog, [&] {
    if (!Confirm(&dialog, QStringLiteral("表示中の履歴を暗号化せずに保存します。"
        "語句 ID やアプリ識別値から使用傾向を推測できます。"
        "本人だけが使えるローカルの保存先を選んでください。"))) return;
    auto path = QFileDialog::getSaveFileName(&dialog, backup->text(),
        QStringLiteral("rekey-lexicon.rkl"), filter);
    if (path.isEmpty()) return;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(snapshot.data(), snapshot.size()) !=
            static_cast<qint64>(snapshot.size()) || !file.commit())
      QMessageBox::warning(&dialog, dialog.windowTitle(),
                           QStringLiteral("バックアップできませんでした。"));
  });
  connect(restore, &QPushButton::clicked, &dialog, [&] {
    const auto path = QFileDialog::getOpenFileName(&dialog, restore->text(), {}, filter);
    if (path.isEmpty()) return;
    QFile file(path);
    auto decoded = file.open(QIODevice::ReadOnly)
        ? rekey::DecodeCounts(file.read(rekey::kMaxSnapshotBytes + 1).toStdString())
        : std::nullopt;
    if (!decoded || file.error() != QFileDevice::NoError || !file.atEnd()) {
      QMessageBox::warning(&dialog, dialog.windowTitle(),
                           QStringLiteral("復元ファイルの形式や内容が正しくありません。"));
      return;
    }
    if (Confirm(&dialog, QStringLiteral("現在の履歴を %1 件の履歴で置き換えますか？")
                             .arg(decoded->size())))
      commit(std::move(*decoded));
  });
  update();
  dialog.exec();
}

}  // namespace mozc::gui
