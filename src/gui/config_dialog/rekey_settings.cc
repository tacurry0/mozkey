// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#include "gui/config_dialog/rekey_settings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

#include "request/rekey_policy.h"

namespace mozc::gui {
namespace {
QLabel* Heading(const QString& text, int delta = 2) {
  auto* label = new QLabel(text);
  QFont font = label->font();
  if (font.pointSizeF() > 0) {
    font.setPointSizeF(font.pointSizeF() + delta);
  } else {
    font.setPixelSize(font.pixelSize() + delta);
  }
  font.setWeight(QFont::DemiBold);
  label->setFont(font);
  label->setTextFormat(Qt::PlainText);
  label->setWordWrap(true);
  return label;
}

QLabel* Note(const QString& text) {
  auto* label = new QLabel(text);
  label->setWordWrap(true);
  label->setTextFormat(Qt::PlainText);
  return label;
}

QScrollArea* Scroll(QWidget* content) {
  auto* area = new QScrollArea;
  area->setFrameShape(QFrame::NoFrame);
  area->setWidgetResizable(true);
  area->setWidget(content);
  return area;
}

QVBoxLayout* Page(QTabWidget* tabs, const char* name) {
  auto* body = new QWidget;
  auto* layout = new QVBoxLayout(body);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(12);
  layout->setSizeConstraint(QLayout::SetMinAndMaxSize);
  auto* area = Scroll(body);
  area->setObjectName(QString::fromLatin1(name));
  tabs->addTab(area, QString());
  return layout;
}

// Use a real button for native keyboard, accessibility, focus and high-contrast
// handling. The two lines are drawn at the system font scale, not fixed DPI.
class ShortcutRow final : public QPushButton {
 public:
  ShortcutRow(const QString& title, const QString& detail, const QString& glyph,
              std::function<void()> activate)
      : title_(title), detail_(detail), glyph_(glyph) {
    setAccessibleName(title);
    setAccessibleDescription(detail);
    setToolTip(detail);
    setAutoDefault(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QPushButton::clicked, this, std::move(activate));
  }
  QSize sizeHint() const override {
    return {260, std::max(64, fontMetrics().height() * 2 + 24)};
  }
  QSize minimumSizeHint() const override { return sizeHint(); }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette colors = palette();
    const QColor accent = colors.color(QPalette::Highlight);
    const QColor ink = colors.color(QPalette::Text);
    const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
    painter.setPen(QPen(hasFocus() || underMouse() ? accent
                                                   : colors.color(QPalette::Mid),
                        hasFocus() ? 2 : 1));
    painter.setBrush(colors.base());
    painter.drawRoundedRect(card, 8, 8);
    if (isDown() || underMouse()) {
      painter.setPen(Qt::NoPen);
      QColor tint = accent;
      tint.setAlpha(isDown() ? 35 : 15);
      painter.setBrush(tint);
      painter.drawRoundedRect(card, 8, 8);
    }
    const int side = height() - 26;
    const QRect key(14, 13, side, side);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawRoundedRect(key, 7, 7);
    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    painter.setFont(bold);
    painter.setPen(colors.color(QPalette::HighlightedText));
    painter.drawText(key, Qt::AlignCenter, glyph_);
    painter.setPen(ink);
    const int line = fontMetrics().height();
    const int x = key.right() + 14;
    const int span = width() - x - 30;
    painter.drawText(QRect(x, height() / 2 - line - 1, span, line),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(title_, Qt::ElideRight, span));
    painter.setFont(font());
    painter.drawText(QRect(x, height() / 2 + 1, span, line),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     fontMetrics().elidedText(detail_, Qt::ElideRight, span));
    painter.setPen(QPen(ink, 1.5));
    const QPoint mid(width() - 16, height() / 2);
    painter.drawLine(mid - QPoint(4, 4), mid);
    painter.drawLine(mid - QPoint(4, -4), mid);
  }

 private:
  const QString title_, detail_, glyph_;
};

// Move existing Zenz controls as intact widgets / sublayouts. Their pointers,
// translation, connections and saved values do not change. Keep unrelated rows
// (including future additions) on their original page.
void MoveZenzControls(QTabWidget* tabs, QVBoxLayout* destination) {
  auto* group = tabs->findChild<QWidget*>("inputAssistanceGroup");
  auto* grid = group ? qobject_cast<QGridLayout*>(group->layout()) : nullptr;
  if (!grid) return;
  auto* advanced = new QGridLayout;
  advanced->setHorizontalSpacing(12);
  advanced->setVerticalSpacing(9);
  destination->addLayout(advanced);
  for (int i = 0; i < grid->count();) {
    QLayoutItem* item = grid->itemAt(i);
    QWidget* widget = item->widget();
    QLayout* layout = item->layout();
    const QString name = widget ? widget->objectName()
                                : layout ? layout->objectName() : QString();
    if (!name.startsWith("zenz") && name != "editZenzFeedbackButton") {
      ++i;
      continue;
    }
    int row, column, rows, columns;
    grid->getItemPosition(i, &row, &column, &rows, &columns);
    grid->takeAt(i);
    if (layout) {
      advanced->addLayout(layout, row, column, rows, columns);
    } else {
      advanced->addWidget(widget, row, column, rows, columns, item->alignment());
      delete item;
    }
  }
  if (auto* notice = tabs->findChild<QLabel*>("zenzLearningIndependenceNoticeLabel")) {
    notice->setText(QStringLiteral("Zenz の学習設定と記録の管理は「AI 補正」から開けます。"));
  }
}

QPushButton* Action(const QString& text, const std::function<void()>& fn) {
  auto* button = new QPushButton(text);
  button->setAutoDefault(true);
  button->setMinimumHeight(std::max(32, button->fontMetrics().height() + 12));
  QObject::connect(button, &QPushButton::clicked, button, fn);
  return button;
}
}  // namespace

RekeySettings::RekeySettings(QDialog* dialog, QTabWidget* tabs,
                             QVBoxLayout* parent_layout, QWidget* lexicon,
                             const QString& build,
                             const RekeySettingsActions& actions)
    : QWidget(dialog), tabs_(tabs) {
  setObjectName("rekeySettings");
  if (auto* footer = dialog->findChild<QDialogButtonBox*>("configDialogButtonBox")) {
    footer->button(QDialogButtonBox::Ok)->setText(QStringLiteral("OK"));
    footer->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("キャンセル"));
    footer->button(QDialogButtonBox::Apply)->setText(QStringLiteral("適用"));
    for (auto* button : footer->buttons()) {
      button->setMinimumSize(82, std::max(32, button->fontMetrics().height() + 12));
    }
  }
  parent_layout->removeWidget(tabs);
  parent_layout->addWidget(this, 1);
  auto* content = new QHBoxLayout(this);
  content->setContentsMargins(0, 0, 0, 0);
  content->setSpacing(14);
  sidebar_ = new QWidget(this);
  auto* side = new QVBoxLayout(sidebar_);
  side->setContentsMargins(0, 0, 0, 0);
  side->setSpacing(12);
  side->addWidget(Heading(QStringLiteral("  Rekey"), 6));
  rail_ = new QListWidget;
  rail_->setObjectName("rekeySections");
  rail_->installEventFilter(this);
  rail_->setAccessibleName(QStringLiteral("設定カテゴリ"));
  rail_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  rail_->setFrameShape(QFrame::NoFrame);
  rail_->setUniformItemSizes(true);
  rail_->setSpacing(2);
  rail_->setStyleSheet(QStringLiteral(
      "QListWidget#rekeySections {background: transparent;}"
      "QListWidget#rekeySections::item {padding: 7px 10px; border-radius: 5px;}"
      "QListWidget#rekeySections::item:selected {background: palette(highlight);"
      "color: palette(highlighted-text);}"));
  side->addWidget(rail_, 1);
  content->addWidget(sidebar_);

  auto* right = new QVBoxLayout;
  right->setSpacing(9);
  content->addLayout(right, 1);
  auto* header = new QHBoxLayout;
  right->addLayout(header);
  title_ = Heading(QString(), 5);
  title_->setMinimumWidth(0);
  title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  header->addWidget(title_, 1);
  compact_ = new QComboBox;
  compact_->setObjectName("rekeyCompactSections");
  compact_->setAccessibleName(QStringLiteral("設定カテゴリ"));
  compact_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  compact_->setMinimumContentsLength(5);
  header->addWidget(compact_, 1);
  search_ = new QLineEdit;
  search_->setObjectName("rekeySearch");
  search_->installEventFilter(this);
  search_->setAccessibleName(QStringLiteral("設定カテゴリを検索"));
  search_->setPlaceholderText(QStringLiteral("設定を検索   Ctrl+F"));
  search_->setClearButtonEnabled(true);
  search_->setMaximumWidth(270);
  search_->setMinimumHeight(std::max(30, fontMetrics().height() + 10));
  header->addWidget(search_, 1);
  auto* launch = new QPushButton(QStringLiteral("ツール"));
  launch->setObjectName("rekeyQuickTools");
  launch->setAutoDefault(false);
  launch->setMinimumHeight(search_->minimumHeight());
  launch->setToolTip(QStringLiteral("ツールを開く  Ctrl+K"));
  auto* menu = new QMenu(launch);
  launch->setMenu(menu);
  header->addWidget(launch);
  empty_ = Note(QStringLiteral("一致する設定がありません。検索語を短くしてください。"));
  empty_->hide();
  right->addWidget(empty_);
  right->addWidget(tabs_, 1);
  tabs_->tabBar()->hide();
  tabs_->setDocumentMode(true);
  tabs_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  for (auto* area : tabs_->findChildren<QScrollArea*>()) {
    if (area->objectName() == "inputSupportScrollArea" ||
        area->objectName() == "inputAppearanceScrollArea") {
      area->setMinimumWidth(0);
      area->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    }
  }

  auto* home = Page(tabs_, "rekeyHome");
  auto* ai = Page(tabs_, "rekeyCorrection");
  ai->addWidget(Heading(QStringLiteral("補正レベル")));
  level_ = new QComboBox;
  level_->setObjectName("rekeyCorrectionLevel");
  level_->setAccessibleName(QStringLiteral("補正レベル"));
  level_->addItem(QStringLiteral("従来の設定を使う"));
  level_->addItem(QStringLiteral("OFF"), 0);
  level_->addItem(QStringLiteral("弱"), 1);
  level_->addItem(QStringLiteral("標準"), 2);
  level_->addItem(QStringLiteral("強"), 3);
  level_->addItem(QStringLiteral("最強"), 4);
  ai->addWidget(level_);
  auto* explanation = Note(QString());
  explanation->setObjectName("rekeyCorrectionDescription");
  ai->addWidget(explanation);
  // This shared spelling switch remains in 辞書・学習. The settings page
  // can explain a blocked selection but must never change the switch for it.
  const auto* spelling = tabs_->findChild<QCheckBox*>("spellingCorrectionCheckBox");
  const auto describe = [this, explanation, spelling] {
    const QStringList notes = {
        QStringLiteral("更新前と同じ動作です。強さを選ぶまで Zenz の設定を優先します。"),
        QStringLiteral("Rekey の追加補正と手動・自動の Zenz を停止します。通常の誤り訂正は別設定です。"),
        QStringLiteral("明らかな読み間違いを候補に加えます。Zenz は手動でのみ利用できます。"),
        QStringLiteral("読みの揺れや前後の文脈に基づく予測を候補に加えます。"),
        QStringLiteral("標準の候補に加え、助詞や敬語などの言い換えを提案します。"),
        QStringLiteral("変換キーを押すと、脱字などを広めに探します。\n"
                      "使うときは「読み補正」を、使わないときは通常候補を選んで確定します。")};
    const int i = level_->currentIndex();
    const auto selected = Correction();
    const rekey::CorrectionPolicy policy{selected.has_value(),
                                         selected.value_or(0)};
    QString message = i >= 0 && i < notes.size()
                          ? notes.at(i)
                          : QStringLiteral("このバージョンで不明な値です。変更しなければそのまま保存します。");
    if (policy.contextual_candidates() && spelling && !spelling->isChecked()) {
      message = QStringLiteral(
                    "Rekey の読み補正候補は停止中です。\n「辞書・学習」で %1 をオンにすると使えます。"
                    "Zenz ライブ補正とは別の設定です。")
                    .arg(spelling->text());
    }
    explanation->setText(message);
    level_->setAccessibleDescription(explanation->text());
  };
  connect(level_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [describe, changed = actions.changed] { describe(); changed(); });
  if (spelling) connect(spelling, &QCheckBox::toggled, this, describe);
  describe();
  ai->addWidget(Note(QStringLiteral(
      "自動の Zenz 補正には「入力サポート」のライブ変換と下のライブ補正の両方が必要です。"
      "OFF・弱でも詳細設定の値は保持されます。")));
  MoveZenzControls(tabs_, ai);
  ai->addStretch();

  auto* keys = Page(tabs_, "rekeyKeyboard");
  for (const char* object : {"keymapHeader", "keymapGroup"}) {
    if (auto* child = tabs_->findChild<QWidget*>(object)) {
      keys->addWidget(child);
    }
  }
  keys->addStretch();
  auto* profiles = Scroll(lexicon);
  profiles->setObjectName("rekeyProfiles");
  tabs_->addTab(profiles, QString());

  auto* tools = Page(tabs_, "rekeyUtils");
  tools->addWidget(Heading(QStringLiteral("文章を作る")));
  tools->addWidget(Action(QStringLiteral("文章アシスタントを開く…"), actions.assistant));
  tools->addWidget(Note(QStringLiteral(
      "下書きの校正や言い換えを試せます。生成・翻訳・音声入力には別途ローカルモデルが必要です。")));
  tools->addSpacing(8);
  tools->addWidget(Heading(QStringLiteral("入力を助けるツール")));
  menu->addAction(QStringLiteral("文章アシスタント…"), this, actions.assistant);
  const QStringList tools_text = {QStringLiteral("定型文"), QStringLiteral("絵文字・顔文字"),
                                  QStringLiteral("クリップボード"), QStringLiteral("統計"),
                                  QStringLiteral("計算・変換")};
  for (int i = 0; i < tools_text.size(); ++i) {
#ifndef _WIN32
    if (i == 2) continue;
#endif
    const auto open = [i, callback = actions.tools] { callback(i); };
    const auto label = tools_text.at(i) + QStringLiteral("…");
    menu->addAction(label, this, open);
    tools->addWidget(Action(label, open));
  }
  tools->addStretch();
  auto* transfer = Page(tabs_, "rekeyTransfer");
  transfer->addWidget(Heading(QStringLiteral("候補ウィンドウのテーマ")));
  transfer->addWidget(Note(QStringLiteral(
      "変換・予測の配色、フォント、サイズ、角丸、透明度、影の設定を JSON で移します。"
      "辞書や学習履歴、入力内容は含みません。")));
  transfer->addWidget(Action(QStringLiteral("テーマを保存…"), actions.export_theme));
  transfer->addWidget(Action(QStringLiteral("テーマを読み込んで確認…"), actions.import_theme));
  transfer->addWidget(Note(QStringLiteral(
      "読み込んだ設定は「外観」で確認し、「適用」または「OK」で保存できます。")));
  transfer->addStretch();
  auto* about = Page(tabs_, "rekeyAbout");
  about->addWidget(Heading(QStringLiteral("Rekey")));
  about->addWidget(Note(QStringLiteral("日本語入力ソフトウェア　/　ビルド %1").arg(build)));
  about->addSpacing(10);
  auto* diagnostic = Action(QStringLiteral("入力・登録状態を確認…"),
      actions.diagnostics ? actions.diagnostics : std::function<void()>{[] {}});
  diagnostic->setObjectName("rekeyInputDiagnostics");
  diagnostic->setEnabled(static_cast<bool>(actions.diagnostics));
  about->addWidget(diagnostic);
  about->addWidget(Note(QStringLiteral("補正が動作しない場合、設定値・WindowsのIME登録・現在のRekeyサーバーを読み取り専用で確認できます。入力した文章は収集しません。")));
  about->addSpacing(10);
  about->addWidget(Heading(QStringLiteral("アップデートを手動で確認")));
  about->addWidget(Note(QStringLiteral(
      "自動で通信しません。下のアドレスをコピーして、ブラウザーでリリースノートと既知の問題を確認してください。")));
  auto* address = new QLineEdit(QStringLiteral("https://github.com/tacurry0/mozkey/releases"));
  address->setObjectName("rekeyReleaseAddress");
  address->setReadOnly(true);
  address->setAccessibleName(QStringLiteral("公式の配布ページのアドレス"));
  about->addWidget(address);
  about->addWidget(Note(QStringLiteral(
      "更新時は配布元と SHA-256 を確認し、設定や辞書のバックアップを取ってからインストーラーを実行してください。"
      "開発版は検証用で、安定版とは異なります。")));
  about->addStretch();

  const auto page = [this](const char* name, const QString& label, const QString& keywords) {
    QWidget* widget = tabs_->findChild<QWidget*>(name);
    const int index = tabs_->indexOf(widget);
    if (index < 0) return;
    tabs_->setTabText(index, label);
    auto* row = new QListWidgetItem(label, rail_);
    row->setData(Qt::UserRole, index);
    row->setData(Qt::UserRole + 1, label + " " + keywords);
    row->setToolTip(keywords);
  };
  page("rekeyHome", QStringLiteral("ホーム"), QStringLiteral("トップ はじめに"));
  page("basicTab", QStringLiteral("入力・変換"), QStringLiteral("かな ローマ字 記号 句読点 スペース"));
  page("inputsupport_tab", QStringLiteral("入力サポート"), QStringLiteral("ライブ変換 全角 半角 自動確定 Shift"));
  page("rekeyCorrection", QStringLiteral("AI 補正"), QStringLiteral("Zenz 誤字 脱字 敬語 文脈 フィードバック"));
  page("suggestionsTab", QStringLiteral("予測候補"), QStringLiteral("サジェスト 履歴 候補数 業務 日付 曜日 休日 営業日 年度 時間 進捗 容量"));
  page("dictionaryTab", QStringLiteral("辞書・学習"), QStringLiteral("ユーザー辞書 英字 定型文 変換履歴 計算 日付 TSV もしかして 誤り訂正"));
  page("rekeyProfiles", QStringLiteral("アプリ別設定"), QStringLiteral("追加辞書 専門用語 IT プロファイル"));
  page("rekeyUtils", QStringLiteral("ツール"), QStringLiteral("AI 文章アシスタント 翻訳 音声入力 定型文 絵文字 顔文字 クリップボード 統計 計算 変換 サブネット IP 作業時間"));
  page("inputAppearanceTab", QStringLiteral("外観"), QStringLiteral("テーマ 配色 フォント ルビ プレビュー インジケーター"));
  page("rekeyKeyboard", QStringLiteral("キーボード"), QStringLiteral("キー設定 キーマップ ショートカット ローマ字テーブル"));
  page("privacyTab", QStringLiteral("プライバシー"), QStringLiteral("シークレット プレゼンテーション"));
  page("rekeyTransfer", QStringLiteral("テーマの移行"), QStringLiteral("保存 バックアップ 読み込み インポート エクスポート"));
  page("miscTab", QStringLiteral("システム"), QStringLiteral("既定 IME 管理者 スタートアップ"));
  page("rekeyAbout", QStringLiteral("Rekey について"), QStringLiteral("アップデート バージョン 更新 GitHub 入力診断 補正 登録 状態"));
  sidebar_->setFixedWidth(std::max(176, rail_->sizeHintForColumn(0) + 38));
  home->addWidget(Heading(QStringLiteral("よく使う設定")));
  const auto shortcut = [this, home](const QString& label, const QString& hint,
                                     const QString& mark, const char* target) {
    auto* page = tabs_->findChild<QWidget*>(target);
    if (page) home->addWidget(new ShortcutRow(label, hint, mark, [this, page] { Navigate(page); }));
  };
  shortcut(QStringLiteral("入力・変換"), QStringLiteral("入力方式、句読点、記号とスペース"), QStringLiteral("あ"), "basicTab");
  shortcut(QStringLiteral("AI 補正"), QStringLiteral("補正の強さ、Zenz の動作と学習"), QStringLiteral("AI"), "rekeyCorrection");
  shortcut(QStringLiteral("辞書・学習"), QStringLiteral("よく使う言葉の登録と変換履歴の管理"), QStringLiteral("辞"), "dictionaryTab");
  shortcut(QStringLiteral("外観"), QStringLiteral("変換候補と予測ウィンドウのプレビュー"), QStringLiteral("色"), "inputAppearanceTab");
  home->addWidget(new ShortcutRow(QStringLiteral("文章アシスタント"),
      QStringLiteral("ローカルで下書きの校正・言い換え"), QStringLiteral("文"), actions.assistant));
  home->addWidget(Note(QStringLiteral("Ctrl+F で設定を検索　　Ctrl+K でツールを開く")));
  home->addStretch();

  connect(rail_, &QListWidget::currentRowChanged, this, [this](int row) {
    if (row >= 0) Navigate(tabs_->widget(rail_->item(row)->data(Qt::UserRole).toInt()));
  });
  connect(compact_, QOverload<int>::of(&QComboBox::activated), this, [this](int row) {
    if (row >= 0) Navigate(tabs_->widget(compact_->itemData(row).toInt()));
  });
  connect(tabs_, &QTabWidget::currentChanged, this, [this](int) {
    Navigate(tabs_->currentWidget());
  });
  // Reparented controls and controls focused by shortcuts can bypass
  // QScrollArea::focusNextPrevChild. Keep each nested viewport in view.
  connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* focus) {
    if (!focus || focus->window() != window() || !tabs_->isAncestorOf(focus)) return;
    QWidget* target = focus;
    for (QWidget* w = focus->parentWidget(); w && w != tabs_; w = w->parentWidget()) {
      if (auto* area = qobject_cast<QScrollArea*>(w)) {
        if (area->widget() && area->widget()->isAncestorOf(target)) {
          area->ensureWidgetVisible(target, 10, 12);
        }
        target = area;
      }
    }
  });
  connect(search_, &QLineEdit::textChanged, this, &RekeySettings::Filter);
  auto* find = new QShortcut(QKeySequence::Find, this);
  connect(find, &QShortcut::activated, this, [this] { search_->setFocus(); search_->selectAll(); });
  auto* quick = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
  connect(quick, &QShortcut::activated, launch, &QPushButton::showMenu);
  Navigate(tabs_->findChild<QWidget*>("rekeyHome"));
  Filter(QString());
  const auto available = dialog->screen()->availableGeometry().size();
  dialog->resize(std::min(1010, std::max(360, available.width() - 48)),
                 std::min(740, std::max(320, available.height() - 72)));
  rail_->setFocus();
}

void RekeySettings::Navigate(QWidget* page) {
  const int index = tabs_->indexOf(page);
  if (index < 0) return;
  const QSignalBlocker block(rail_);
  if (compact_->findData(index) < 0) search_->clear();
  for (int i = 0; i < rail_->count(); ++i) {
    if (rail_->item(i)->data(Qt::UserRole).toInt() == index) {
      rail_->setCurrentRow(i);
      break;
    }
  }
  compact_->setCurrentIndex(compact_->findData(index));
  title_->setText(tabs_->tabText(index));
  tabs_->setCurrentIndex(index);
}

void RekeySettings::Filter(const QString& query) {
  const QSignalBlocker block(rail_);
  const QStringList terms = query.simplified().split(' ', Qt::SkipEmptyParts);
  compact_->clear();
  for (int i = 0; i < rail_->count(); ++i) {
    auto* row = rail_->item(i);
    const QString text = row->data(Qt::UserRole + 1).toString();
    const bool match = std::all_of(terms.begin(), terms.end(), [&text](const QString& term) {
      return text.contains(term, Qt::CaseInsensitive);
    });
    row->setHidden(!match);
    if (match) compact_->addItem(row->text(), row->data(Qt::UserRole));
  }
  compact_->setCurrentIndex(compact_->findData(tabs_->currentIndex()));
  empty_->setVisible(compact_->count() == 0);
  if (compact_->count() && compact_->currentIndex() < 0) {
    Navigate(tabs_->widget(compact_->itemData(0).toInt()));
  }
}

bool RekeySettings::eventFilter(QObject* object, QEvent* event) {
  if (object == rail_ && event->type() == QEvent::KeyPress) {
    const int key = static_cast<QKeyEvent*>(event)->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
      // Enter on the section list should enter its page, not click OK.
      auto* page = tabs_->currentWidget();
      if (page) {
        QWidget* next = page;
        while ((next = next->nextInFocusChain()) != page) {
          if (page->isAncestorOf(next) && next->isVisible() && next->isEnabled() &&
              (next->focusPolicy() & Qt::TabFocus)) {
            next->setFocus(Qt::TabFocusReason);
            break;
          }
        }
      }
      return true;
    }
  }
  if (object == search_ && event->type() == QEvent::KeyPress) {
    // Enter in a filter must never accidentally commit settings via OK.
    const int key = static_cast<QKeyEvent*>(event)->key();
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
      if (compact_->count() > 0) {
        Navigate(tabs_->widget(compact_->itemData(0).toInt()));
        if (sidebar_->isVisible()) {
          rail_->setFocus();
        } else {
          compact_->setFocus();
        }
      }
      return true;
    }
    if (key == Qt::Key_Escape && !search_->text().isEmpty()) {
      search_->clear();
      return true;
    }
  }
  return QWidget::eventFilter(object, event);
}

void RekeySettings::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  const bool wide = event->size().width() >= sidebar_->width() + 565;
  sidebar_->setVisible(wide);
  title_->setVisible(wide);
  compact_->setVisible(!wide);
}

void RekeySettings::LoadCorrection(std::optional<uint32_t> value) {
  constexpr int kBuiltInLevels = 6;  // Includes the unset/legacy entry.
  if (level_->count() > kBuiltInLevels) level_->removeItem(kBuiltInLevels);
  if (!value) {
    level_->setCurrentIndex(0);
    return;
  }
  int index = *value < kBuiltInLevels - 1
                  ? level_->findData(static_cast<int>(*value)) : -1;
  if (index < 0) {
    index = level_->count();
    level_->addItem(QStringLiteral("未対応（%1）").arg(*value), *value);
  }
  level_->setCurrentIndex(index);
}

std::optional<uint32_t> RekeySettings::Correction() const {
  if (level_->currentIndex() <= 0) return std::nullopt;
  return level_->currentData().toUInt();
}
}  // namespace mozc::gui
