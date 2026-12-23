// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/assistant_dialog.h"

#include <QBoxLayout>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <utility>

#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/local_job.h"
#include "gui/rekey_assist/microphone.h"

namespace mozc::gui {
namespace assist {
namespace {
class DraftDialog final : public QDialog {
 public:
  explicit DraftDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Rekey  /  文章アシスタント"));
    const auto available = screen()->availableGeometry().size();
    resize(QSize(820, 550).boundedTo(available * 0.9));
    auto* frame = new QVBoxLayout(this);
    frame->setContentsMargins(0, 0, 0, 0);
    recording_ = new QLabel;
    recording_->setWordWrap(true);
    recording_->setMargin(12);
    recording_->setStyleSheet(QStringLiteral(
        "background-color:#972b38;color:white;font-weight:bold;"));
    recording_->hide();
    frame->addWidget(recording_);
    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    frame->addWidget(scroll);
    auto* content = new QWidget;
    scroll->setWidget(content);
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(22, 18, 22, 18);
    root->setSpacing(12);
    auto* title = new QLabel(QStringLiteral("文章アシスタント"));
    auto font = title->font();
    font.setBold(true);
    if (font.pointSizeF() > 0) font.setPointSizeF(font.pointSizeF() * 1.35);
    title->setFont(font);
    root->addWidget(title);
    auto* hint = new QLabel(QStringLiteral(
        "下書きに入力するか、貼り付けてください。選択部分があれば、その範囲だけ"
        "を処理します。"
        "他のアプリは変更しません。機密情報は入力しないでください。"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* bar = new QHBoxLayout;
    action_ = new QComboBox;
    action_->setObjectName("assistAction");
    action_->setAccessibleName(QStringLiteral("処理方法"));
    auto add = [this](const char* id, const char* name) {
      action_->addItem(QString::fromUtf8(name), QString::fromLatin1(id));
    };
    add("fix", "表記・誤字の確認");
    add("request", "丁寧な依頼にする");
    add("compact", "重複表現を短くする");
    add("list", "文ごとに箇条書き");
    add("extract", "依頼・決定事項を抜粋");
    add("numbered", "作業手順にする（行ごとに番号）");
    add("checklist", "チェックリストにする");
    add("unique-lines", "重複する行を整理");
    add("tidy-lines", "余分な空行・末尾の空白を整理");
    const bool writer = writer_.present();
    const bool speech = speech_.present();
    if (writer) {
      add("proof", "AI  /  誤字・脱字");
      add("grammar", "AI  /  文法・助詞");
      add("polish", "AI  /  添削");
      add("polite", "AI  /  です・ます調");
      add("honor", "AI  /  敬語");
      add("mail", "AI  /  メール本文");
      add("casual", "AI  /  カジュアル");
      add("short", "AI  /  簡潔にする");
      add("summary", "AI  /  要約");
      add("expand", "AI  /  説明を加える");
      add("continue", "AI  /  続きを提案");
      add("bullets", "AI  /  要点の箇条書き");
      add("ja", "翻訳  /  日本語");
      add("en", "翻訳  /  English");
      add("tw", "翻訳  /  臺灣華語（繁體）");
      add("ko", "翻訳  /  한국어");
    }
    bar->addWidget(action_, 1);
    preview_ = Button("assistPreview", "候補を作る");
    preview_->setShortcut(QKeySequence("Ctrl+Return"));
    preview_->setToolTip(QStringLiteral("Ctrl + Enter"));
    bar->addWidget(preview_);
    if (speech) {
      mic_ = Button("assistRecord", "録音開始");
      mic_->setToolTip(QStringLiteral(
          "Ctrl + Shift + R  /  停止後に日本語を認識（最長30秒）"));
      mic_->setShortcut(QKeySequence("Ctrl+Shift+R"));
      bar->addWidget(mic_);
      connect(mic_, &QPushButton::clicked, this, [this] {
        if (microphone_.recording())
          StopRecording();
        else
          StartRecording();
      });
      connect(&timer_, &QTimer::timeout, this, [this] {
        if (!isVisible() || !isActiveWindow())
          Invalidate();
        else if (clock_.elapsed() >= 30000)
          StopRecording();
        else
          RecordingStatus();
      });
    }
    root->addLayout(bar);
    auto* panels = new QBoxLayout(width() < 650 ? QBoxLayout::TopToBottom
                                                : QBoxLayout::LeftToRight);
    source_ =
        Panel(panels, "assistSource", "下書き", "例：お世話になております。");
    target_ = Panel(panels, "assistTarget", "候補  /  編集できます",
                    "候補はここに表示されます。");
    target_->setReadOnly(true);
    root->addLayout(panels, 1);

    variations_ = new QComboBox;
    variations_->setObjectName("assistAlternatives");
    variations_->setAccessibleName(QStringLiteral("言い換えの候補"));
    variations_->hide();
    root->addWidget(variations_);
    status_ = new QLabel;
    status_->setObjectName("assistStatus");
    status_->setWordWrap(true);
    root->addWidget(status_);
    auto* footer = new QHBoxLayout;
    cancel_ = Button("assistCancel", "中止");
    undo_ = Button("assistUndo", "元に戻す");
    apply_ = Button("assistApply", "下書きに反映");
    copy_ = Button("assistCopy", "候補をコピー");
    copy_->setEnabled(false);
    auto* close = Button("assistClose", "閉じる");
    footer->addWidget(cancel_);
    footer->addWidget(undo_);
    footer->addStretch();
    footer->addWidget(copy_);
    footer->addWidget(apply_);
    footer->addWidget(close);
    root->addLayout(footer);
    auto* note = new QLabel(
        QStringLiteral(
            "PC内のみ  ·  下書きは閉じると破棄  ·  標準はルール処理\n"
            "生成・翻訳：%1　音声認識：%2")
            .arg(writer ? "実験版（Qwen3）" : "追加パック未導入",
                 speech ? "実験版（Whisper）" : "追加パック未導入"));
    note->setWordWrap(true);
    root->addWidget(note);

    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(source_, &QPlainTextEdit::textChanged, this, [this] {
      undo_->setEnabled(false);
      Invalidate();
    });
    connect(source_, &QPlainTextEdit::cursorPositionChanged, this,
            [this] { Invalidate(); });
    connect(source_, &QPlainTextEdit::selectionChanged, this,
            [this] { Invalidate(); });
    connect(action_, &QComboBox::currentIndexChanged, this,
            [this] { Invalidate(); });
    connect(preview_, &QPushButton::clicked, this, [this] { Preview(); });
    connect(cancel_, &QPushButton::clicked, this, [this] {
      Invalidate();
      status_->setText(
          QStringLiteral("中止しました。下書きに変更はありません。"));
    });
    connect(apply_, &QPushButton::clicked, this, [this] { Apply(); });
    connect(copy_, &QPushButton::clicked, this, [this] {
      const QString result = target_->toPlainText();
      if (!Matches() || !SafePreview(task_, result)) return;
      QApplication::clipboard()->setText(result, QClipboard::Clipboard);
      status_->setText(QStringLiteral("候補をコピーしました。下書きは変更していません。"));
    });
    connect(target_, &QPlainTextEdit::textChanged, this, [this] {
      const bool good = Matches() && SafePreview(task_, target_->toPlainText());
      apply_->setEnabled(good);
      copy_->setEnabled(good);
    });
    connect(variations_, &QComboBox::textActivated, target_,
            &QPlainTextEdit::setPlainText);
    connect(undo_, &QPushButton::clicked, this, [this] {
      if (undo_revision_ == source_->document()->revision()) source_->undo();
      undo_->setEnabled(false);
    });
    undo_->setEnabled(false);
    Invalidate();
    source_->setFocus();
  }

  ~DraftDialog() override {
    timer_.stop();
    microphone_.Stop(false);
    if (job_) {
      job_->requestInterruption();
      job_->wait();
      delete job_;
    }
  }

 protected:
  bool event(QEvent* event) override {
    if (status_ && (event->type() == QEvent::WindowDeactivate ||
                    event->type() == QEvent::Hide)) {
      Invalidate();
      undo_->setEnabled(false);
    }
    return QDialog::event(event);
  }

 private:
  static QPushButton* Button(const char* id, const char* label) {
    auto* button = new QPushButton(QString::fromUtf8(label));
    button->setObjectName(id);
    button->setAutoDefault(false);
    return button;
  }

  static QPlainTextEdit* Panel(QBoxLayout* layout, const char* id,
                               const char* name, const char* hint) {
    auto* column = new QVBoxLayout;
    auto* label = new QLabel(QString::fromUtf8(name));
    column->addWidget(label);
    auto* editor = new QPlainTextEdit;
    editor->setObjectName(id);
    editor->setAccessibleName(label->text());
    editor->setMinimumSize(170, 90);
    editor->setAcceptDrops(false);
    editor->setTabChangesFocus(true);
    editor->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    editor->setPlaceholderText(QString::fromUtf8(hint));
    label->setBuddy(editor);
    column->addWidget(editor, 1);
    layout->addLayout(column, 1);
    return editor;
  }

  void Controls() {
    const bool recording = microphone_.recording();
    const bool free = !recording && !job_;
    recording_->setVisible(recording);
    preview_->setEnabled(free);
    action_->setEnabled(free);
    cancel_->setEnabled(!free && valid_);
    if (mic_) {
      mic_->setEnabled(!job_);
      mic_->setText(recording ? "録音停止" : "録音開始");
      mic_->setShortcut(QKeySequence("Ctrl+Shift+R"));
    }
  }

  void Invalidate() {
    valid_ = false;
    timer_.stop();
    microphone_.Stop(false);
    if (job_) job_->requestInterruption();
    original_.clear();
    target_->setReadOnly(true);
    target_->clear();
    variations_->hide();
    variations_->clear();
    apply_->setEnabled(false);
    copy_->setEnabled(false);
    const auto selected = source_->textCursor().hasSelection();
    if (action_->currentData().toString() == "request") {
      status_->setText(
          QStringLiteral("例：「確認お願いします。」のような依頼に対し、言い換"
                         "えを提案します。"));
    } else {
      status_->setText(
          selected ? "選択部分だけが対象です。"
                   : "下書き全体が対象です。Ctrl + Enter で候補を作成します。");
    }
    Controls();
  }

  void Capture(bool voice) {
    Invalidate();
    task_ = voice ? QStringLiteral("voice") : action_->currentData().toString();
    const auto cursor = source_->textCursor();
    revision_ = source_->document()->revision();
    anchor_ = cursor.anchor();
    position_ = cursor.position();
    start_ = cursor.selectionStart();
    end_ = cursor.selectionEnd();
    if (voice) {
      // Never overwrite a selection with a microphone transcript.
      start_ = end_ = position_;
    } else if (!cursor.hasSelection()) {
      start_ = 0;
      end_ = source_->document()->characterCount() - 1;
    }
    original_ = source_->toPlainText().mid(start_, end_ - start_);
    valid_ = true;
  }

  bool Matches() const {
    return valid_ && isActiveWindow() && isVisible() &&
           source_->document()->revision() == revision_ &&
           source_->textCursor().anchor() == anchor_ &&
           source_->textCursor().position() == position_ &&
           source_->toPlainText().mid(start_, end_ - start_) == original_;
  }

  void Preview() {
    if (job_ || microphone_.recording() || !isActiveWindow()) return;
    Capture(false);
    if (!SafeRuleSelection(task_, original_)) {
      Invalidate();
      status_->setText(QStringLiteral(
          "入力内容が処理できません。文章編集では数値・識別子や4,096バイト超を"
          "除外します。行の整形では数値を保持できますが、機密らしい表記や長す"
          "ぎる入力は対象外です。"));
      return;
    }
    if (IsLocalRule(task_)) {
      ShowSuggestions(Suggestions(task_, original_));
    } else {
      Run(writer_, task_.toLatin1() + '\n' + original_.toUtf8());
    }
  }

  void Run(const Addon& addon, QByteArray data) {
    status_->setText(
        QStringLiteral("追加パックを検証してPC内で処理します。最長90秒です。"));
    job_ = new LocalJob(addon, std::move(data));
    Controls();
    connect(job_, &QThread::finished, this, [this] {
      auto* done = std::exchange(job_, nullptr);
      done->deleteLater();
      Controls();
      if (!Matches()) return;
      auto text = done->result();
      if (!SafePreview(task_, text)) {
        Invalidate();
        status_->setText(
            QStringLiteral("候補を取得できませんでした。追加パックと入力内容を"
                           "確認してください。"));
        return;
      }
      if (task_ == "bullets" && text.contains('\n')) {
        QStringList lines;
        for (auto line : text.split('\n', Qt::SkipEmptyParts)) {
          line = line.trimmed();
          if (line.isEmpty()) continue;
          if (!QStringLiteral("・•*-").contains(line.front()))
            line.prepend(QStringLiteral("・"));
          lines << line;
        }
        text = lines.join('\n');
      }
      if (task_ == "continue" && text != original_ &&
          !text.startsWith(original_))
        text.prepend(original_);
      if (task_ == "voice" &&
          !QStringLiteral("。！？!?…").contains(text.back()))
        text.append(QStringLiteral("。"));
      ShowSuggestions({text});
    });
    job_->start(QThread::LowPriority);
  }

  void ShowSuggestions(const QStringList& candidates) {
    if (!Matches()) return;
    if (candidates.isEmpty() || candidates.front() == original_) {
      Invalidate();
      status_->setText(
          QStringLiteral("この処理で提案できる変更はありません。"));
      return;
    }
    if (candidates.size() > 1) {
      variations_->addItems(candidates);
      variations_->show();
    }
    target_->setReadOnly(false);
    target_->setPlainText(candidates.front());
    status_->setText(
        task_ == "voice"
            ? QStringLiteral("認識結果を確認・編集してください。反映するとカー"
                             "ソル位置に挿入されます。")
            : QStringLiteral("固有名詞や事実関係を原文と見比べてください。反映"
                             "するまで変更されません。"));
  }

  void Apply() {
    const auto replacement = target_->toPlainText();
    if (job_ || microphone_.recording() || !Matches() ||
        !SafePreview(task_, replacement))
      return;
    auto cursor = source_->textCursor();
    cursor.setPosition(start_);
    cursor.setPosition(end_, QTextCursor::KeepAnchor);
    cursor.beginEditBlock();
    cursor.insertText(replacement);
    cursor.endEditBlock();
    source_->setTextCursor(cursor);
    Invalidate();
    undo_revision_ = source_->document()->revision();
    undo_->setEnabled(true);
    status_->setText(QStringLiteral(
        "下書きに反映しました。必要な部分を選び、Ctrl + C でコピーできます。"));
    source_->setFocus();
  }

  void StartRecording() {
    if (job_ || !isActiveWindow() || !isVisible()) return;
    Capture(true);
    if (!microphone_.Start()) {
      Invalidate();
      status_->setText(
          QStringLiteral("録音を開始できません。マイクとWindowsのアクセス許可を"
                         "確認してください。"));
      return;
    }
    clock_.start();
    timer_.start(100);
    RecordingStatus();
    Controls();
  }

  void RecordingStatus() {
    recording_->setText(
        QStringLiteral("● 録音中　%1 / 30 "
                       "秒　停止すると認識します。画面移動・中止で破棄します。")
            .arg(clock_.elapsed() / 1000));
  }

  void StopRecording() {
    timer_.stop();
    auto pcm = microphone_.Stop(Matches());
    if (pcm.size() < 16000) {
      Invalidate();
      status_->setText(
          QStringLiteral("音声が短すぎるか、録音を取得できませんでした。"));
      return;
    }
    Run(speech_, std::move(pcm));
  }

  const Addon writer_ = InstalledAddon(false);
  const Addon speech_ = InstalledAddon(true);
  QPlainTextEdit* source_ = nullptr;
  QPlainTextEdit* target_ = nullptr;
  QComboBox* action_ = nullptr;
  QComboBox* variations_ = nullptr;
  QPushButton* cancel_ = nullptr;
  QPushButton* preview_ = nullptr;
  QPushButton* apply_ = nullptr;
  QPushButton* copy_ = nullptr;
  QPushButton* undo_ = nullptr;
  QPushButton* mic_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* recording_ = nullptr;
  LocalJob* job_ = nullptr;
  QTimer timer_;
  QElapsedTimer clock_;
  Microphone microphone_;
  QString task_;
  QString original_;
  bool valid_ = false;
  int revision_ = -1;
  int undo_revision_ = -1;
  int anchor_ = 0;
  int position_ = 0;
  int start_ = 0;
  int end_ = 0;
};
}  // namespace
}  // namespace assist

void ShowRekeyAssistant(QWidget* parent) {
  assist::DraftDialog dialog(parent);
  dialog.exec();
}
}  // namespace mozc::gui
