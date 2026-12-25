// Copyright 2026. Distributed under the project's BSD-3-Clause license.
// Qt component test. See tools/test_rekey_settings.sh for build instructions.
#include "gui/config_dialog/rekey_settings.h"
#include "gui/config_dialog/rekey_theme.h"
#include "ui_config_dialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>
#include <QTranslator>
#include <cassert>
#include <iostream>
#include <limits>

namespace {
using namespace mozc::gui;

void TestTransfer() {
  QWidget controls;
  QComboBox theme(&controls);
  theme.setObjectName("candidateWindowColorThemeComboBox");
  theme.addItem("Light", 0);
  theme.addItem("Auto", 4);
  theme.setCurrentIndex(1);
  QSpinBox opacity(&controls);
  opacity.setObjectName("candidateWindowOpacityPercentSpinBox");
  opacity.setRange(20, 100);
  opacity.setValue(52);
  QSpinBox padding(&controls);
  padding.setObjectName("candidateWindowExtraSpacingSpinBox");
  padding.setRange(0, 6);
  padding.setValue(4);
  QPushButton custom(&controls);
  custom.setObjectName("suggestWindowTextColorButton");
  custom.setProperty("rgb", 0x2882ab);
  QLineEdit private_text(&controls);
  private_text.setObjectName("zenzLiveCorrectionTopicLineEdit");
  private_text.setText("synthetic-secret-must-not-be-exported");
  auto color = [](QPushButton* button, uint32_t rgb) {
    button->setProperty("rgb", rgb);
  };
  const QByteArray valid = EncodeRekeyTheme(&controls);
  assert(!valid.contains("synthetic-secret"));
  assert(!valid.contains("zenz"));
  opacity.setValue(100);
  padding.setValue(0);
  theme.setCurrentIndex(0);
  custom.setProperty("rgb", 0);
  auto malformed = QJsonDocument::fromJson(valid).object();
  auto fields = malformed["values"].toObject();
  for (const auto& invalid : {"zenzLiveCorrectionTopicLineEdit", "unknown",
                              "suggestWindowTextColorButton", "candidateWindowColorThemeComboBox",
                              "candidateWindowExtraSpacingSpinBox",
                              "candidateWindowOpacityPercentSpinBox"}) {
    for (const QJsonValue& bad : {QJsonValue(-2), QJsonValue(3.14), QJsonValue(0xffffff + 1),
                                  QJsonValue(true), QJsonValue("outside")}) {
      auto changed = fields;
      changed[invalid] = bad;
      malformed["values"] = changed;
      assert(!ApplyRekeyTheme(&controls, QJsonDocument(malformed).toJson(), color));
      assert(opacity.value() == 100 && theme.currentIndex() == 0);
      assert(padding.value() == 0);
      assert(custom.property("rgb").toUInt() == 0);
    }
  }
  assert(!ApplyRekeyTheme(&controls, QByteArray(kRekeyThemeMaxBytes + 1, ' '), color));
  assert(!ApplyRekeyTheme(&controls, "{bad json", color));
  assert(ApplyRekeyTheme(&controls, valid, color));
  assert(opacity.value() == 52 && theme.currentIndex() == 1);
  assert(padding.value() == 4);
  assert(custom.property("rgb").toUInt() == 0x2882ab);
  assert(EncodeRekeyTheme(&controls) == valid);
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  assert(argc == 4);
  QTranslator translator;
  assert(translator.load(QString::fromLocal8Bit(argv[1])));
  app.installTranslator(&translator);
  QDir output(QString::fromLocal8Bit(argv[2]));
  const QString mode = QString::fromLocal8Bit(argv[3]);
  if (mode == "dark") {
    QPalette p;
    for (auto role : {QPalette::Base, QPalette::Button, QPalette::Window}) {
      p.setColor(role, role == QPalette::Base ? QColor("#292d35") : QColor("#1e2229"));
    }
    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText,
                      QPalette::HighlightedText}) p.setColor(role, QColor("#f4f8fd"));
    p.setColor(QPalette::PlaceholderText, QColor("#bcc5d4"));
    p.setColor(QPalette::Highlight, QColor("#185b99"));
    p.setColor(QPalette::Mid, QColor("#465366"));
    app.setPalette(p);
  }
  TestTransfer();
  QDialog dialog;
  Ui_ConfigDialog ui;
  ui.setupUi(&dialog);
  auto* tabs = ui.configDialogTabWidget;
  // Match ConfigDialog's scrollable original tabs, without a server.
  for (auto* page : {ui.basicTab, ui.dictionaryTab, ui.suggestionsTab,
                     ui.privacyTab, ui.miscTab}) {
    auto* host = new QWidget;
    host->setLayout(page->layout());
    auto* area = new QScrollArea(page);
    area->setWidgetResizable(true);
    area->setWidget(host);
    (new QVBoxLayout(page))->addWidget(area);
  }
  ui.configDialogButtonBox->button(QDialogButtonBox::Ok)->setDefault(true);
  QSignalSpy saved(ui.configDialogButtonBox, &QDialogButtonBox::accepted);
  int assistant = 0;
  int diagnostics = 0;
  int tools = -1;
  int changes = 0;
  RekeySettingsActions actions;
  actions.assistant = [&] { ++assistant; };
  actions.diagnostics = [&] { ++diagnostics; };
  actions.tools = [&](int page) { tools = page; };
  actions.changed = [&] { ++changes; };
  actions.import_theme = actions.export_theme = [] {};
  auto* panel = new RekeySettings(&dialog, tabs, ui.configDialogTabLayout,
                                  new QWidget, "component test", actions);
  dialog.resize(970, 720);
  dialog.show();
  QApplication::processEvents();
  const auto shot = [&](const QString& page) {
    QApplication::processEvents();
    const QString file = page + "-" + mode + "-" + qEnvironmentVariable("QT_SCALE_FACTOR") + ".png";
    assert(dialog.grab().save(output.filePath(file)));
  };
  auto* search = panel->findChild<QLineEdit*>("rekeySearch");
  auto* rail = panel->findChild<QListWidget*>("rekeySections");
  auto* level = panel->findChild<QComboBox*>("rekeyCorrectionLevel");
  auto* help = panel->findChild<QLabel*>("rekeyCorrectionDescription");
  auto* spelling = ui.spellingCorrectionCheckBox;
  auto* compact = panel->findChild<QComboBox*>("rekeyCompactSections");
  auto* quick = panel->findChild<QPushButton*>("rekeyQuickTools");
  assert(tabs->currentWidget()->objectName() == "rekeyHome");
  assert(rail->count() == tabs->count() && rail->isVisible() && !compact->isVisible());
  assert(ui.keymapGroup->isVisibleTo(tabs->findChild<QWidget*>("rekeyKeyboard")));
  assert(!ui.basicTab->isAncestorOf(ui.keymapGroup));
  assert(!panel->Correction());
  shot("home");
  auto* diagnostic=panel->findChild<QPushButton*>("rekeyInputDiagnostics");
  assert(diagnostic&&diagnostic->isEnabled()&&diagnostics==0);
  diagnostic->click();
  assert(diagnostics==1);  // only the explicit button fires the callback.
  assert(saved.count()==0);
  QTest::keyClick(&dialog, Qt::Key_F, Qt::ControlModifier);
  assert(search->hasFocus());
  search->setText(QStringLiteral("Zenz"));
  assert(tabs->currentWidget()->objectName() == "rekeyCorrection");
  assert(ui.zenzLiveCorrectionCheckBox->isVisible());
  assert(ui.zenzFeedbackRecordingCheckBox->isVisible());
  assert(ui.zenzStrictReadingPreservationCheckBox->isVisible());
  QTest::keyClick(search, Qt::Key_Return);
  assert(saved.count() == 0);
  QTest::keyClick(rail, Qt::Key_Return);
  QApplication::processEvents();
  assert(tabs->currentWidget()->isAncestorOf(dialog.focusWidget()));
  assert(saved.count() == 0);
  assert(changes == 0);
  for (auto value : {0u, 1u, 2u, 3u, 4u, 5u, std::numeric_limits<uint32_t>::max()}) {
    panel->LoadCorrection(value);
    assert(panel->Correction() == value);
  }
  panel->LoadCorrection(std::nullopt);
  assert(!panel->Correction() && level->count() == 6);
  assert(help && ui.dictionaryTab->isAncestorOf(spelling));
  assert(spelling->text().contains(QStringLiteral("もしかして")));
  spelling->setChecked(false);
  const bool zenz_before = ui.zenzLiveCorrectionCheckBox->isChecked();
  QSignalSpy spell_toggles(spelling, &QCheckBox::toggled);
  const auto expect_blocked = [&] {
    assert(help->text().contains(QStringLiteral("停止中")));
    assert(help->text().contains(QStringLiteral("辞書・学習")));
    assert(help->text().contains(spelling->text()));
    assert(help->text().contains(QStringLiteral("Zenz ライブ補正とは別")));
    assert(level->accessibleDescription() == help->text());
  };
  for (auto level_value : {2u, 3u, 4u}) {
    panel->LoadCorrection(level_value);
    expect_blocked();
    assert(panel->Correction() == level_value && !spelling->isChecked());
  }
  for (auto level_value : {0u, 1u, 65536u}) {
    panel->LoadCorrection(level_value);
    assert(panel->Correction() == level_value && !spelling->isChecked());
    assert(!help->text().contains(QStringLiteral("停止中")));
  }
  panel->LoadCorrection(std::nullopt);
  assert(!panel->Correction() && !spelling->isChecked());
  assert(!help->text().contains(QStringLiteral("停止中")));
  level->setCurrentIndex(level->findData(4));
  assert(panel->Correction() == 4 && level->currentText() == QStringLiteral("最強"));
  expect_blocked();
  assert(spell_toggles.count() == 0 && saved.count() == 0);
  shot("correction-spelling-off");
  search->setText(QStringLiteral("もしかして"));
  assert(tabs->currentWidget() == ui.dictionaryTab);
  spelling->setFocus();
  QTest::keyClick(spelling, Qt::Key_Space);
  assert(spell_toggles.count() == 1 && spelling->isChecked());
  assert(panel->Correction() == 4 && saved.count() == 0);
  search->setText(QStringLiteral("AI 補正"));
  assert(tabs->currentWidget()->objectName() == "rekeyCorrection");
  assert(!help->text().contains(QStringLiteral("停止中")));
  assert(help->text().contains(QStringLiteral("読み補正")));
  assert(help->text().contains(QStringLiteral("通常候補")));
  assert(level->accessibleDescription() == help->text());
  assert(ui.zenzLiveCorrectionCheckBox->isChecked() == zenz_before);
  shot("correction-spelling-on");
  // ConfigDialog reloads the selected level first, then applies the saved
  // spelling switch. Neither configuration value may override the other.
  panel->LoadCorrection(4);
  spelling->setChecked(false);
  expect_blocked();
  panel->LoadCorrection(4);
  spelling->setChecked(true);
  assert(panel->Correction() == 4 && spelling->isChecked());
  assert(spell_toggles.count() == 3 && saved.count() == 0);
  assert(!help->text().contains(QStringLiteral("停止中")));
  level->setCurrentIndex(3);
  assert(panel->Correction() == 2 && changes > 0);
  search->clear();
  shot("correction");
  search->setFocus();
  search->setText("no matches 987");
  assert(compact->count() == 0);
  QTest::keyClick(search, Qt::Key_Escape);
  assert(dialog.isVisible() && search->text().isEmpty());
  for (int row = 0; row < rail->count(); ++row) {
    rail->setCurrentRow(row);
    QApplication::processEvents();
    assert(rail->currentItem()->text() == tabs->tabText(tabs->currentIndex()));
  }
  auto* address = panel->findChild<QLineEdit*>("rekeyReleaseAddress");
  assert(address->isReadOnly() && address->text() == "https://github.com/tacurry0/mozkey/releases");
  auto menu_items = quick->menu()->actions();
  menu_items.at(0)->trigger();
  menu_items.at(1)->trigger();
  assert(assistant == 1 && tools == 0);
  menu_items.at(2)->trigger();
  assert(tools == 1);
  menu_items.last()->trigger();
  assert(tools == 3);
  dialog.resize(555, 418);
  QApplication::processEvents();
  assert(compact->isVisible() && !rail->isVisible());
  assert(dialog.width() <= 555 && dialog.height() <= 418);
  search->setText(QStringLiteral("補正"));
  QApplication::processEvents();
  auto* correction = qobject_cast<QScrollArea*>(tabs->currentWidget());
  assert(correction && correction->verticalScrollBar()->maximum() > 0);
  ui.editZenzFeedbackButton->setFocus(Qt::TabFocusReason);
  QApplication::processEvents();
  assert(correction->verticalScrollBar()->value() > 0);
  assert(ui.editZenzFeedbackButton->visibleRegion().boundingRect().height() > 0);
  search->setText(QStringLiteral("更新"));
  assert(address->isVisible());
  shot("compact");
  assert(saved.count() == 0);
  std::cout << "PASS: " << mode.toStdString() << " scale=" << dialog.devicePixelRatioF()
            << " / Qt navigation, keyboard, controls, toolbar, themes\n";
}
