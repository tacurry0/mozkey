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
#include <QTextEdit>
#include <QTextCharFormat>
#include <QColor>
#include <QTextDocument>
#include <QTimer>
#include <QVariant>
#include <utility>

#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/draft_diff.h"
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
    add("request", "依頼文を整える（3つの丁寧さ）");
    add("compact", "重複表現を短くする");
    add("list", "文ごとに箇条書き");
    add("extract", "依頼・決定事項を抜粋");
    add("numbered", "作業手順にする（行ごとに番号）");
    add("checklist", "チェックリストにする");
    add("unique-lines", "重複する行を整理");
    add("tidy-lines", "余分な空行・末尾の空白を整理");
    add("work-report", "ラベル付きメモ→作業報告");
    add("meeting-notes", "ラベル付きメモ→議事録");
    add("draft-audit", "文章チェック（原文を変更しない）");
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
    diff_toggle_=Button("assistDiffToggle","変更箇所を確認");
    diff_toggle_->setCheckable(true);
    diff_toggle_->setEnabled(false);
    root->addWidget(diff_toggle_);
    diff_summary_=new QLabel;
    diff_summary_->setObjectName("assistDiffSummary");
    diff_summary_->setWordWrap(true);
    diff_summary_->hide();
    root->addWidget(diff_summary_);
    diff_context_=Button("assistDiffContext","変更箇所だけ");
    diff_context_->setCheckable(true);
    diff_context_->hide();
    root->addWidget(diff_context_);
    connect(diff_context_,&QPushButton::toggled,this,[this](bool compact){
      diff_context_->setText(compact?QStringLiteral("全文を表示"):QStringLiteral("変更箇所だけ"));
      RefreshDifference();
    });
    diff_view_=new QTextEdit;
    diff_view_->setObjectName("assistDiffView");
    diff_view_->setReadOnly(true);
    diff_view_->setAcceptRichText(false);
    diff_view_->setAcceptDrops(false);
    diff_view_->setAccessibleName(QStringLiteral("変更差分"));
    diff_view_->setMaximumHeight(240);
    diff_view_->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    diff_view_->hide();
    root->addWidget(diff_view_);
    connect(diff_toggle_,&QPushButton::toggled,this,[this](bool){RefreshDifference();});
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
      status_->setText(task_=="draft-audit"?QStringLiteral("確認結果をコピーしました。下書きは変更していません。"):QStringLiteral("候補をコピーしました。下書きは変更していません。"));
    });
    connect(target_, &QPlainTextEdit::textChanged, this, [this] {
      const bool good = Matches() && SafePreview(task_, target_->toPlainText());
      const bool writable=good&&task_!="draft-audit";
      apply_->setEnabled(writable);
      copy_->setEnabled(good);
      diff_toggle_->setEnabled(writable);
      if (!writable) diff_toggle_->setChecked(false);
      RefreshDifference();
    });
    connect(variations_, &QComboBox::activated, this, [this](int index) {
      if (!Matches() || index<0 || index>=variations_->count()) return;
      const QVariant data=variations_->itemData(index);
      target_->setPlainText(data.isValid() ? data.toString() : variations_->itemText(index));
    });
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
    label->setObjectName(QString::fromLatin1(id)+"Label");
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
    diff_toggle_->setChecked(false);
    diff_toggle_->setEnabled(false);
    diff_context_->setChecked(false);
    diff_context_->hide();
    diff_view_->clear();
    diff_view_->hide();
    diff_summary_->clear();
    diff_summary_->hide();
    target_->setReadOnly(true);
    target_->clear();
    variations_->hide();
    variations_->clear();
    apply_->setEnabled(false);
    copy_->setEnabled(false);
    const auto selected = source_->textCursor().hasSelection();
    const bool audit=action_->currentData().toString()=="draft-audit";
    if(auto* label=findChild<QLabel*>("assistTargetLabel"))
      label->setText(audit?QStringLiteral("確認結果 / 読み取り専用"):QStringLiteral("候補  /  編集できます"));
    target_->setAccessibleName(audit?QStringLiteral("確認結果"):QStringLiteral("候補"));
    copy_->setText(audit?QStringLiteral("確認結果をコピー"):QStringLiteral("候補をコピー"));
    preview_->setText(audit?QStringLiteral("文章を確認"):QStringLiteral("候補を作る"));

    if (action_->currentData().toString() == "request") {
      status_->setText(
          QStringLiteral("選択部分、または下書き全体の依頼表現を整えます。"
                         "機器名・日時・数値・段落はそのままです。"));
    } else if(audit) {
      status_->setText(QStringLiteral("対象範囲の括弧・連続する同一行・句読点・英数字の全角半角を確認します。原文は変更せず、内容の正しさを保証しません。"));
    } else if(action_->currentData().toString()=="work-report") {
      status_->setText(QStringLiteral("例：対象：FW 7.6.9\n作業内容：設定確認\n結果：異常なし\n次回対応：再確認。分類ラベルを付け、続きは・または字下げ。事実の追記はしません。"));
    } else if(action_->currentData().toString()=="meeting-notes") {
      status_->setText(QStringLiteral("例：議題：設定確認\n決定事項：A案\n対応事項：12/29に確認。分類ラベルを付け、続きは・または字下げ。事実の追記はしません。"));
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
          "入力内容が処理できません。AI編集では数値・識別子や4,096バイト超を"
          "除外します。ローカルの文章整理・行整形では数値を保持できますが、機密らしい表記や長す"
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

  void RefreshDifference() {
    const bool visible=task_!="draft-audit" && diff_toggle_->isChecked() && Matches() &&
                       SafePreview(task_,target_->toPlainText());
    diff_view_->setVisible(visible);
    diff_summary_->setVisible(visible);
    diff_context_->setVisible(visible);
    if (!visible) {
      diff_view_->clear();
      diff_summary_->clear();
      return;
    }
    const auto before=original_.toUtf8();
    const auto after=target_->toPlainText().toUtf8();
    const auto diff=CompareDrafts(
      std::string_view(before.constData(),before.size()),
      std::string_view(after.constData(),after.size()));
    diff_view_->clear();
    if (!diff) {
      diff_context_->setEnabled(false);
      diff_summary_->setText(QStringLiteral("差分表示の上限を超えています。原文と候補を直接確認してください。"));
      return;
    }
    diff_context_->setEnabled(true);
    if(diff->removed==0&&diff->inserted==0) {
      diff_summary_->setText(QStringLiteral("変更なし"));
      return;
    }
    diff_summary_->setText(QStringLiteral("赤：削除 %1文字　青：追加 %2文字%3")
      .arg(static_cast<qulonglong>(diff->removed))
      .arg(static_cast<qulonglong>(diff->inserted))
      .arg(diff->coarse?QStringLiteral("（広い変更はまとめて表示）"):QString()));
    QTextCursor cursor(diff_view_->document());
    auto write_chunk=[&](const DraftChunk& chunk) {
      QTextCharFormat format;
      if(chunk.change==DraftChange::kRemoved) {
        format.setForeground(QColor("#a32b39"));
        format.setBackground(QColor("#ffeded"));
        format.setFontStrikeOut(true);
      }else if(chunk.change==DraftChange::kInserted) {
        format.setForeground(QColor("#124d94"));
        format.setBackground(QColor("#e7f1ff"));
        format.setFontUnderline(true);
      }
      cursor.insertText(QString::fromUtf8(chunk.text.data(),chunk.text.size()),format);
    };
    if(diff_context_->isChecked()) {
      const auto context=ChangedDraftContext(*diff);
      auto omitted=[&](size_t n){
        if(n)cursor.insertText(QStringLiteral("… 変更なしの表示行 %1行を省略 …\n").arg(static_cast<qulonglong>(n)),QTextCharFormat());
      };
      for(const auto& hunk:context.hunks) {
        omitted(hunk.omitted_before);
        for(const auto& row:hunk.rows) {
          QTextCharFormat label;
          label.setFontWeight(QFont::DemiBold);
          cursor.insertText(QStringLiteral("原 %1 / 候 %2： ").arg(static_cast<qulonglong>(row.original_line)).arg(static_cast<qulonglong>(row.revised_line)),label);
          for(const auto& chunk:row.chunks)write_chunk(chunk);
          cursor.insertText(QStringLiteral("\n"),QTextCharFormat());
        }
      }
      omitted(context.omitted_after);
    } else {
      for(const auto& chunk:diff->chunks)write_chunk(chunk);
    }
    cursor.movePosition(QTextCursor::Start);
    diff_view_->setTextCursor(cursor);
  }

  void ShowSuggestions(const QStringList& candidates) {
    if (!Matches()) return;
    if (candidates.isEmpty() || candidates.front() == original_) {
      Invalidate();
      status_->setText(
          QStringLiteral("この処理で提案できる変更はありません。"));
      return;
    }
    if(task_=="draft-audit"){
      target_->setReadOnly(true);
      target_->setPlainText(candidates.front());
      apply_->setEnabled(false);
      diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("確認候補です。原文は変更されません。指摘箇所は確認対象範囲からの位置です。"));
      return;
    }
    if (candidates.size() > 1) {
      if (task_=="request") {
        const QStringList tones={QStringLiteral("標準"),QStringLiteral("やわらかめ"),QStringLiteral("より丁寧")};
        for (qsizetype i=0;i<candidates.size();++i) {
          const QString label=candidates.size()==3 ? tones.at(i)
            : QStringLiteral("候補 %1").arg(i+1);
          variations_->addItem(label,candidates.at(i));
        }
      } else {
        variations_->addItems(candidates);
      }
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
    if (task_=="draft-audit" || job_ || microphone_.recording() || !Matches() ||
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
  QPushButton* diff_toggle_ = nullptr;
  QPushButton* diff_context_ = nullptr;
  QLabel* diff_summary_ = nullptr;
  QTextEdit* diff_view_ = nullptr;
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
