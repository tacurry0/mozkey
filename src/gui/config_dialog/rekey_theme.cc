// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#include "gui/config_dialog/rekey_theme.h"

#include <QComboBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QString>
#include <QVariant>
#include <QWidget>
#include <vector>

namespace mozc::gui {
namespace {
constexpr char kFormat[] = "rekey.appearance.1";

QMap<QString, QWidget*> ThemeControls(QWidget* root) {
  QMap<QString, QWidget*> fields;
  for (const QString& prefix : {QStringLiteral("candidateWindow"),
                                QStringLiteral("suggestWindow"),
                                QStringLiteral("rubyWindow")}) {
    for (const char* setting : {
             "ColorThemeComboBox", "SizePercentSpinBox", "CornerRadiusSpinBox",
             "OpacityPercentSpinBox", "ShadowSizeSpinBox",
             "ShadowOpacityPercentSpinBox", "ShadowAngleDegreesSpinBox",
             "ShadowDistanceSpinBox", "FontWeightComboBox", "FontNameComboBox",
             "BackgroundColorButton", "TextColorButton", "BorderColorButton",
             "SelectedBackgroundColorButton", "SelectedBorderColorButton",
             "ShortcutTextColorButton", "ShortcutBackgroundColorButton",
             "DescriptionTextColorButton", "FooterTextColorButton",
             "FooterBackgroundColorButton", "FooterBorderColorButton",
             "ScrollbarBackgroundColorButton", "ScrollbarIndicatorColorButton",
             "HorizontalPaddingSpinBox", "VerticalPaddingSpinBox",
             "CompositionGapSpinBox", "ExtraSpacingSpinBox"}) {
      QString key = prefix + QString::fromLatin1(setting);
      QString name = key;
      if (key == "candidateWindowFontNameComboBox") name = "candidateRubyFontComboBox";
#if !defined(_WIN32) && !defined(__APPLE__)
      if (key.endsWith("FontNameComboBox") || key.endsWith("FontWeightComboBox")) {
        name = key;
        name[0] = key.at(0).toUpper();
        name.replace("FontName", "Font");
        name.prepend("linux");
      }
#endif
      if (auto* field = root->findChild<QWidget*>(name)) {
        fields.insert(key, field);
      }
    }
  }
  return fields;
}
}  // namespace

QByteArray EncodeRekeyTheme(QWidget* root) {
  QJsonObject values;
  const auto fields = ThemeControls(root);
  for (auto i = fields.cbegin(); i != fields.cend(); ++i) {
    if (auto* combo = qobject_cast<QComboBox*>(i.value())) {
      if (i.key().endsWith("FontNameComboBox")) {
        values.insert(i.key(), combo->currentData().toString());
      } else {
        values.insert(i.key(), combo->currentData().toInt());
      }
    } else if (auto* spin = qobject_cast<QSpinBox*>(i.value())) {
      values.insert(i.key(), spin->value());
    } else if (auto* color = qobject_cast<QPushButton*>(i.value())) {
      if (color->property("rgb").isValid())
        values.insert(i.key(), color->property("rgb").toInt());
    }
  }
  return QJsonDocument(QJsonObject{{"format", QString::fromLatin1(kFormat)},
                                   {"values", values}}).toJson();
}

bool ApplyRekeyTheme(QWidget* root, const QByteArray& json,
                     const std::function<void(QPushButton*, uint32_t)>& set_color) {
  if (json.isEmpty() || json.size() > kRekeyThemeMaxBytes) return false;
  const auto object = QJsonDocument::fromJson(json).object();
  if (object.size() != 2 || object.value("format").toString() != kFormat) return false;
  const QJsonObject values = object.value("values").toObject();
  if (values.isEmpty()) return false;
  const auto fields = ThemeControls(root);
  // Validate the complete input against each live control's capabilities.
  // A missing font or a field from another platform must not leave a half-
  // applied theme. None of these actions save to the server.
  std::vector<std::function<void()>> changes;
  for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
    QWidget* field = fields.value(it.key());
    if (!field) return false;
    const QJsonValue value = it.value();
    if (auto* combo = qobject_cast<QComboBox*>(field)) {
      const bool font = it.key().endsWith("FontNameComboBox");
      if (font ? !value.isString() : value.toInt(-1) < 0) return false;
      const int index = font ? combo->findData(value.toString())
                             : combo->findData(value.toInt());
      if (index < 0) return false;
      changes.push_back([combo, index] { combo->setCurrentIndex(index); });
    } else if (auto* spin = qobject_cast<QSpinBox*>(field)) {
      const int number = value.toInt(-1);
      if (number < 0 || number < spin->minimum() || number > spin->maximum()) {
        return false;
      }
      changes.push_back([spin, number] { spin->setValue(number); });
    } else if (auto* color = qobject_cast<QPushButton*>(field)) {
      const int rgb = value.toInt(-1);
      if (rgb < 0 || rgb > 0xffffff || !color->property("rgb").isValid()) return false;
      changes.push_back([color, rgb, &set_color] { set_color(color, rgb); });
    } else {
      return false;
    }
  }
  for (const auto& apply : changes) apply();
  return true;
}
}  // namespace mozc::gui
