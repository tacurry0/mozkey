// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/assistant_dialog.h"

#include <QBoxLayout>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QDialogButtonBox>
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
#include <QTableWidget>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QVariant>
#include <QSignalBlocker>
#include <QGridLayout>
#include <QSizePolicy>
#include <array>
#include <utility>
#include <algorithm>
#include <vector>

#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/draft_diff.h"
#include "gui/rekey_assist/structured_notes.h"
#include "gui/rekey_assist/local_job.h"
#include "gui/rekey_assist/microphone.h"

namespace mozc::gui {
namespace assist {
namespace {
class DraftDialog final : public QDialog {
 public:
  explicit DraftDialog(QWidget* parent,std::function<bool()> allowed)
      : QDialog(parent),allowed_(std::move(allowed)) {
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
    add("table-message-drafts","Excel用TSV・定型文の差し込み／個別下書き一括作成");
    add("table-evidence-values","Excel用TSV・複数資料の期待値と実績値の照合");
    add("table-evidence-coverage","Excel用TSV・複数資料の対象照合（別の列名に対応）");
    add("table-snapshot-history","Excel用TSV・3〜5時点の台帳履歴・変化");
    add("table-network-identity","IT台帳・ホスト名／IPv4／MACの対応確認");
    add("table-deployment-review","更新配布／配布対象・実績の照合");
    add("table-membership-review","AD・アクセス管理台帳／グループ所属の2時点比較");
    add("table-capacity-review","NAS・容量の単位換算／増減／残容量");
    add("table-ipv4-ranges","IT台帳・IPv4アドレスを指定範囲で分類");
    add("table-sort-select","Excel用TSV・複数列で並べ替え／必要列だけ出力");
    add("table-filter","Excel用TSV・複数条件で行を抽出");
    add("table-backup-freshness","バックアップ／最終成功記録と許容間隔の確認");
    add("table-duration","Excel用TSV・開始／終了の所要時間と重複区間");
    add("table-numeric-change","Excel用TSV・前回／今回の数値増減");
    add("table-numeric-rollup","Excel用TSV・分類別の数値合計／最大・最小");
    add("table-cross-count","Excel用TSV・2列のクロス集計");
    add("table-value-audit", "Excel用TSV・列の値別件数／重複・空欄を確認");
    add("table-compare","Excel用TSV・前回と今回の表を照合");
    add("table-change-verification","設定変更／変更前・予定値・実績値の照合");
    add("table-change-plan","Excel用TSV・変更行の前回値／今回値を抽出");
    add("reference-table-join","Excel用TSV・参照表から列を追加");
    add("change-work-plan","設定変更・作業計画／確認／切戻し準備");
    add("incident-report","障害連絡／状況・時系列・復旧確認");
    add("work-report", "ラベル付きメモ→作業報告");
    add("meeting-notes", "ラベル付きメモ→議事録");
    add("meeting-followup","議事録・決定事項と対応事項を抽出");
    add("quick-reply", "ラベル付きメモ→業務チャット返信");
    add("task-register", "ラベル付きメモ→課題管理表・共有文");
    add("task-compare", "課題管理表の前回・今回比較");
    add("task-scope", "課題管理表・担当／状態／期限で抽出");
    add("task-dependencies","課題管理表・作業の前提条件と後続影響を確認");
    add("task-progress", "課題管理表・担当と状態の件数集計／次回引継ぎ");
    add("task-deadline-extract", "課題管理表・基準日から期限別の行を抽出");
    add("task-reference-date", "課題管理表・基準日で期限を確認");
    add("verification-register", "ラベル付き検証記録→チェックシート・報告");
    add("verification-compare", "検証表の前回・今回比較／再確認の追跡");
    add("verification-extract", "検証表・判定や記録漏れで行を抽出");
    add("verification-target", "検証表・判定集計／次回検証シート");
    add("verification-handoff", "検証記録→対応課題の引継ぎ");
    add("draft-audit", "文章チェック（原文を変更しない）");
    add("draft-date-audit","日付・曜日の一括チェック／修正案");
    add("draft-version-compare","変更前・変更後の文章比較／差分一覧");
    add("glossary", "用語・表記ゆれを一括修正");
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
#ifdef _WIN32
    for(const auto& task:kOllamaTasks)
      add(task.id.data(),task.label.data());
#endif
    bar->addWidget(action_, 1);
    task_search_toggle_=Button("assistTaskSearchToggle","探す");
    task_search_toggle_->setCheckable(true);task_search_toggle_->setShortcut(QKeySequence("Ctrl+K"));
    task_search_toggle_->setToolTip(QStringLiteral("処理方法を検索（Ctrl+K）。選ぶまで処理・候補を変更しません。"));
    bar->addWidget(task_search_toggle_);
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
    // Explicitly pinned action IDs only, retained in this process session.
    // No source, candidate, model, query, usage history or file is saved.
    auto* pin_header=new QHBoxLayout;
    auto* pin_label=new QLabel(QStringLiteral("よく使う処理（起動中のみ・6件）"));
    pin_header->addWidget(pin_label,1);
    task_pin_toggle_=Button("assistTaskPinToggle","☆ ショートカットに追加");
    task_pin_toggle_->setToolTip(QStringLiteral("選択中の処理IDだけを起動中のメモリに保持します。下書き・候補・使用履歴は保存しません。"));
    pin_header->addWidget(task_pin_toggle_);root->addLayout(pin_header);
    task_pin_panel_=new QWidget;task_pin_panel_->setObjectName("assistTaskPinPanel");
    auto* pin_grid=new QGridLayout(task_pin_panel_);pin_grid->setContentsMargins(0,0,0,0);
    for(int i=0;i<static_cast<int>(task_pin_buttons_.size());++i){
      auto* button=Button("assistTaskPin","");
      button->setObjectName(QStringLiteral("assistTaskPin%1").arg(i+1));
      button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
      button->hide();task_pin_buttons_[i]=button;
      pin_grid->addWidget(button,i/3,i%3);
      connect(button,&QPushButton::clicked,this,[this,i]{ChooseTaskPin(i);});
    }
    root->addWidget(task_pin_panel_);
    connect(task_pin_toggle_,&QPushButton::clicked,this,[this]{ToggleTaskPin();});
    LoadTaskPins();RefreshTaskPins();
    task_search_panel_=new QWidget;task_search_panel_->setObjectName("assistTaskSearchPanel");
    auto* search_layout=new QVBoxLayout(task_search_panel_);search_layout->setContentsMargins(0,0,0,0);
    auto* search_bar=new QHBoxLayout;
    task_search_query_=new QLineEdit;task_search_query_->setObjectName("assistTaskSearchQuery");
    task_search_query_->setPlaceholderText(QStringLiteral("処理を検索（議事録、検証、翻訳…）"));
    task_search_query_->setAccessibleName(QStringLiteral("処理方法の検索"));
    task_search_query_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    task_search_query_->setMaxLength(80);search_bar->addWidget(task_search_query_,1);
    task_search_group_=new QComboBox;task_search_group_->setObjectName("assistTaskSearchGroup");
    task_search_group_->addItems({QStringLiteral("すべて"),QStringLiteral("標準ルール"),QStringLiteral("AI追加パック"),QStringLiteral("Ollama"),
      QStringLiteral("文章整形"),QStringLiteral("業務メモ・報告"),QStringLiteral("課題管理"),QStringLiteral("検証記録"),QStringLiteral("翻訳"),QStringLiteral("数値・ID保護"),QStringLiteral("ショートカット")});
    task_search_group_->setAccessibleName(QStringLiteral("処理の種類・目的"));
    search_bar->addWidget(task_search_group_);search_layout->addLayout(search_bar);
    task_search_list_=new QListWidget;task_search_list_->setObjectName("assistTaskSearchList");
    task_search_list_->setAccessibleName(QStringLiteral("検索した処理方法"));task_search_list_->setMaximumHeight(170);
    search_layout->addWidget(task_search_list_);
    auto* search_buttons=new QHBoxLayout;
    task_search_status_=new QLabel;task_search_status_->setObjectName("assistTaskSearchStatus");search_buttons->addWidget(task_search_status_,1);
    task_search_select_=Button("assistTaskSearchSelect","選択");
    task_search_pin_=Button("assistTaskSearchPin","☆ 追加");
    task_search_pin_->setToolTip(QStringLiteral("検索で選んだ処理をショートカットに追加・解除します。現在の処理や候補は変えません。"));
    auto* search_close=Button("assistTaskSearchClose","閉じる");search_buttons->addWidget(task_search_pin_);search_buttons->addWidget(task_search_select_);search_buttons->addWidget(search_close);
    search_layout->addLayout(search_buttons);task_search_panel_->hide();root->addWidget(task_search_panel_);
    connect(task_search_toggle_,&QPushButton::toggled,this,[this](bool show){SetTaskSearch(show);});
    connect(task_search_query_,&QLineEdit::textChanged,this,[this]{RefreshTaskSearch();});
    connect(task_search_group_,&QComboBox::currentIndexChanged,this,[this]{RefreshTaskSearch();});
    connect(task_search_list_,&QListWidget::currentRowChanged,this,[this]{RefreshTaskSearchSelection();});
    connect(task_search_pin_,&QPushButton::clicked,this,[this]{
      const auto* item=task_search_list_->currentItem();
      if(item)ToggleTaskPinId(item->data(Qt::UserRole).toString());
    });
    connect(task_search_select_,&QPushButton::clicked,this,[this]{ChooseTaskSearch();});
    connect(task_search_list_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem*){ChooseTaskSearch();});
    connect(task_search_query_,&QLineEdit::returnPressed,this,[this]{if(task_search_select_->isEnabled())ChooseTaskSearch();});
    connect(search_close,&QPushButton::clicked,this,[this]{CloseTaskSearch(true);});
    glossary_=new QWidget;
    glossary_->setObjectName("assistGlossary");
    auto* glossary_layout=new QVBoxLayout(glossary_);
    glossary_layout->setContentsMargins(0,0,0,0);
    auto* glossary_hint=new QLabel(QStringLiteral(
      "置換前と置換後をタブ区切りで1行1組（64組まで）。Excelの2列も貼り付けられます。"
      "大文字小文字を区別し、長い語を優先。同じ箇所を連鎖置換しません。"
      "英数字の識別子の一部分は置換しません。"));
    glossary_hint->setWordWrap(true);
    glossary_layout->addWidget(glossary_hint);
    glossary_rules_=new QPlainTextEdit;
    glossary_rules_->setObjectName("assistGlossaryRules");
    glossary_rules_->setAccessibleName(QStringLiteral("変更前・変更後のタブ区切り表"));
    glossary_rules_->setPlaceholderText(QStringLiteral("ファイルサーバー\tファイルサーバ\nSynologyNAS\tSynology NAS"));
    glossary_rules_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    glossary_rules_->setMaximumHeight(110);
    glossary_layout->addWidget(glossary_rules_);
    glossary_hold_=new QCheckBox(QStringLiteral("重複して一致する箇所は原文のまま保留"));
    glossary_hold_->setObjectName("assistGlossaryHold");glossary_hold_->setChecked(false);
    glossary_hold_->setToolTip(QStringLiteral("チェックなしは従来の長い語優先。チェックありは重なる置換候補全体を保留し、他の一意な候補だけを置換案にします。"));
    glossary_layout->addWidget(glossary_hold_);
    glossary_->hide();
    root->addWidget(glossary_);
    ollama_panel_=new QWidget;
    auto* ol=new QVBoxLayout(ollama_panel_);
    ol->setContentsMargins(0,0,0,0);
    auto* oh=new QLabel(QStringLiteral("既存のOllamaをPC内で使用します。クラウド無効とローカルGGUFを確認します。英数字を保護する業務文・CJK文翻訳モードでは値を伏せ、原文の値を復元します。モデルの追加・起動は行いません。"));
    oh->setWordWrap(true);
    ol->addWidget(oh);
    auto* ob=new QHBoxLayout;
    ollama_models_=new QComboBox;
    ollama_models_->setObjectName("assistOllamaModel");
    ollama_models_->setAccessibleName(QStringLiteral("ローカルモデル"));
    ob->addWidget(ollama_models_,1);
    ollama_discover_=Button("assistOllamaDiscover","ローカルモデルを確認");
    ob->addWidget(ollama_discover_);
    ol->addLayout(ob);
    auto* preset_bar=new QHBoxLayout;
    auto* preset_label=new QLabel(QStringLiteral("動作設定"));
    preset_bar->addWidget(preset_label);
    ollama_preset_=new QComboBox;
    ollama_preset_->setObjectName("assistOllamaPreset");
    ollama_preset_->setAccessibleName(QStringLiteral("ローカルAI動作設定"));
    for(const auto& preset:kOllamaRuntimePresets)
      ollama_preset_->addItem(QString::fromUtf8(preset.label.data(),preset.label.size()),QString::fromLatin1(preset.id.data(),preset.id.size()));
    preset_label->setBuddy(ollama_preset_);
    preset_bar->addWidget(ollama_preset_,1);
    ol->addLayout(preset_bar);
    ollama_preset_info_=new QLabel;
    ollama_preset_info_->setObjectName("assistOllamaPresetInfo");
    ollama_preset_info_->setWordWrap(true);
    ol->addWidget(ollama_preset_info_);
    protected_names_=new QPlainTextEdit;
    protected_names_->setObjectName("assistProtectedNames");
    protected_names_->setAccessibleName(QStringLiteral("指定語句を保護（任意）"));
    protected_names_->setPlaceholderText(QStringLiteral("伏せたい英語の人名・社名（1行1件、16件まで）\n例：Acme Corp"));
    protected_names_->setToolTip(QStringLiteral("半角英字と単語間の半角スペース。大文字小文字まで完全一致する語句のみ保護。未一致・重複は処理を中止します。指定外の固有名詞は保護されません。保存しません。"));
    protected_names_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    protected_names_->setMaximumHeight(76);protected_names_->hide();
    ol->addWidget(protected_names_);
    protected_picker_=new QWidget;
    auto* picker_bar=new QHBoxLayout(protected_picker_);picker_bar->setContentsMargins(0,0,0,0);
    protected_selected_=Button("assistProtectSelected","下書きの選択語を追加");
    protected_selected_->setToolTip(QStringLiteral("選択した語句を完全一致で登録し、選択解除します。必要なら処理範囲を選び直してください。"));
    protected_quoted_=Button("assistProtectQuoted","引用語から選ぶ");
    protected_quoted_->setToolTip(QStringLiteral("処理範囲内の引用符に囲まれた語句だけを候補にします。自動登録しません。"));
    picker_bar->addWidget(protected_selected_);picker_bar->addWidget(protected_quoted_);
    protected_picker_->hide();ol->addWidget(protected_picker_);
    connect(protected_selected_,&QPushButton::clicked,this,[this]{AddSelectedProtection();});
    connect(protected_quoted_,&QPushButton::clicked,this,[this]{PickQuotedProtection();});

    UpdateOllamaPresetInfo();
    ollama_panel_->hide();
    root->addWidget(ollama_panel_);
    reply_panel_=new QWidget;
    auto* reply_layout=new QVBoxLayout(reply_panel_);
    reply_layout->setContentsMargins(0,0,0,0);
    auto* reply_bar=new QHBoxLayout;
    reply_layout->addLayout(reply_bar);
    reply_template_=new QComboBox;
    reply_template_->setObjectName("assistReplyTemplate");
    reply_template_->setAccessibleName(QStringLiteral("返信の種類"));
    reply_template_->addItem(QStringLiteral("日程調整"),QStringLiteral("日程"));
    reply_template_->addItem(QStringLiteral("受領連絡"),QStringLiteral("受領"));
    reply_template_->addItem(QStringLiteral("確認結果"),QStringLiteral("確認"));
    reply_template_->addItem(QStringLiteral("依頼"),QStringLiteral("依頼"));
    reply_bar->addWidget(reply_template_,1);
    reply_fill_=Button("assistReplyFill","入力ひな形");
    reply_fill_->setToolTip(QStringLiteral("下書きが空の場合だけ必要な入力欄を入れます。既存の文章は上書きしません。"));
    reply_bar->addWidget(reply_fill_);
    template_view_=Button("assistTemplateView","ひな形を見る");
    template_view_->setToolTip(QStringLiteral("空の入力欄を別枠に表示します。既存の下書き・候補は変更しません。"));
    reply_bar->addWidget(template_view_);
    paired_input_=Button("assistPairedInput","2表を貼り付ける");
    paired_input_->setToolTip(QStringLiteral("2つの見出し付きTSVを別々に貼り付け、照合列を指定。空の下書きにのみ明示反映します。"));
    reply_bar->addWidget(paired_input_);
    paired_input_->hide();
    template_preview_=new QPlainTextEdit;
    template_preview_->setObjectName("assistTemplatePreview");
    template_preview_->setAccessibleName(QStringLiteral("空の入力ひな形（読み取り専用）"));
    template_preview_->setReadOnly(true);template_preview_->setMaximumHeight(120);
    template_preview_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    template_preview_->hide();reply_layout->addWidget(template_preview_);
    memo_clear_empty_=Button("assistMemoClearEmpty","空欄の任意欄を整理");
    memo_append_=Button("assistMemoAppend","次の項目を追加");
    memo_clear_empty_->setToolTip(QStringLiteral("下書き全体の空の任意欄だけ取り除きます。範囲選択中は利用できません。入力済みの文字・判定・必須欄は変更しません。"));
    memo_append_->setToolTip(QStringLiteral("現在の記録が有効な場合に、新しい空の記録欄を末尾に追加します。範囲選択中は利用できません。"));
    memo_actions_=new QWidget;
    auto* memo_bar=new QHBoxLayout(memo_actions_);
    memo_bar->setContentsMargins(0,0,0,0);
    memo_bar->addWidget(memo_clear_empty_);memo_bar->addWidget(memo_append_);
    reply_layout->addWidget(memo_actions_);
    memo_import_table_=Button("assistMemoImportTable","表→記録欄");
    memo_import_table_->setToolTip(QStringLiteral("既知の列名を持つExcel用TSVを下書き全体に貼り、記録欄へ変換します。空欄は未記入のまま。未知・重複列や判定は拒否し、元に戻せます。"));
    memo_bar->addWidget(memo_import_table_);
    memo_actions_->hide();
    memo_import_table_->hide();
    memo_clear_empty_->hide();memo_append_->hide();

    reply_panel_->hide();
    root->addWidget(reply_panel_);

    auto* panels = new QBoxLayout(width() < 650 ? QBoxLayout::TopToBottom
                                                : QBoxLayout::LeftToRight);
    source_ =
        Panel(panels, "assistSource", "下書き", "例：お世話になております。");
    target_ = Panel(panels, "assistTarget", "候補  /  編集できます",
                    "候補はここに表示されます。");
    target_->setReadOnly(true);
    root->addLayout(panels, 1);
    protected_edit_status_=new QLabel;
    protected_edit_status_->setObjectName("assistProtectedEditStatus");
    protected_edit_status_->setWordWrap(true);
    protected_edit_status_->hide();
    root->addWidget(protected_edit_status_);

    variations_ = new QComboBox;
    variations_->setObjectName("assistAlternatives");
    variations_->setAccessibleName(QStringLiteral("言い換えの候補"));
    variations_->hide();
    auto* variations_bar=new QHBoxLayout;
    variations_bar->addWidget(variations_,1);
    report_bundle_toggle_=Button("assistReportBundleToggle","複数の結果をまとめる");
    report_bundle_toggle_->setCheckable(true);report_bundle_toggle_->hide();
    report_bundle_toggle_->setToolTip(QStringLiteral("確認結果を選び、見出し付きの共有用テキストにまとめます。Excel用の単一表ではありません。"));
    variations_bar->addWidget(report_bundle_toggle_);
    root->addLayout(variations_bar);
    report_bundle_panel_=new QWidget;
    report_bundle_panel_->setObjectName("assistReportBundlePanel");
    auto* bundle_layout=new QVBoxLayout(report_bundle_panel_);bundle_layout->setContentsMargins(0,0,0,0);
    auto* bundle_hint=new QLabel(QStringLiteral("共有したい結果にチェック。元の各表・値は変えません。文章用（Excelには個別結果をコピー）。"));
    bundle_hint->setWordWrap(true);bundle_layout->addWidget(bundle_hint);
    report_bundle_list_=new QListWidget;
    report_bundle_list_->setObjectName("assistReportBundleList");
    report_bundle_list_->setMaximumHeight(120);bundle_layout->addWidget(report_bundle_list_);
    auto* bundle_bar=new QHBoxLayout;
    auto* bundle_all=Button("assistReportBundleAll","すべて");
    auto* bundle_none=Button("assistReportBundleNone","解除");
    bundle_bar->addWidget(bundle_all);bundle_bar->addWidget(bundle_none);bundle_bar->addStretch();
    bundle_layout->addLayout(bundle_bar);
    report_bundle_panel_->hide();root->addWidget(report_bundle_panel_);
    connect(report_bundle_toggle_,&QPushButton::toggled,this,[this](bool open){if(open)OpenReportBundle();else CloseReportBundle(true);});
    connect(report_bundle_list_,&QListWidget::itemChanged,this,[this](QListWidgetItem*){RefreshReportBundle();});
    connect(bundle_all,&QPushButton::clicked,this,[this]{SelectReportBundle(true);});
    connect(bundle_none,&QPushButton::clicked,this,[this]{SelectReportBundle(false);});
    // Explicit one-slot in-memory candidate comparison. No automatic
    // history, disk write, clipboard or model invocation.
    auto* held_bar=new QHBoxLayout;
    hold_current_=Button("assistHoldCurrent","候補を保留");
    hold_swap_=Button("assistHoldSwap","保留候補を戻す");
    hold_show_=Button("assistHoldShow","保留を表示");
    hold_show_->setCheckable(true);
    hold_clear_=Button("assistHoldClear","保留を消去");
    for(auto* button:{hold_current_,hold_swap_,hold_show_,hold_clear_})held_bar->addWidget(button);
    root->addLayout(held_bar);
    held_preview_=new QPlainTextEdit;
    held_preview_->setObjectName("assistHeldCandidate");
    held_preview_->setAccessibleName(QStringLiteral("保留した候補（読み取り専用）"));
    held_preview_->setReadOnly(true);
    held_preview_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    held_preview_->setMaximumHeight(140);held_preview_->hide();
    root->addWidget(held_preview_);
    connect(hold_current_,&QPushButton::clicked,this,[this]{HoldCurrent();});
    connect(hold_swap_,&QPushButton::clicked,this,[this]{RestoreHeld();});
    connect(hold_clear_,&QPushButton::clicked,this,[this]{ClearHeld();RefreshHold();});
    connect(hold_show_,&QPushButton::toggled,this,[this](bool){
      if(!CheckPrivacy())return;RefreshHold();
    });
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
    // Selective review operates only on the existing editable suggestion.
    selective_=new QWidget;
    selective_->setObjectName("assistSelectiveChanges");
    auto* review_layout=new QVBoxLayout(selective_);
    review_layout->setContentsMargins(0,0,0,0);
    review_hint_=new QLabel(QStringLiteral(
        "必要な変更だけにチェックを入れてください。近い編集は1件にまとまることがあります。英数字・記号の違いも確認し、必要なら候補を直接編集できます。"
        "下書きは「下書きに反映」を押すまで変更されません。"));
    review_hint_->setWordWrap(true);
    review_layout->addWidget(review_hint_);
    review_table_=new QTableWidget(0,3);
    review_table_->setObjectName("assistSelectiveTable");
    review_table_->setAccessibleName(QStringLiteral("変更ごとの採用選択"));
    review_table_->setHorizontalHeaderLabels({QStringLiteral("採用 / 位置"),
        QStringLiteral("原文"),QStringLiteral("候補")});
    review_table_->verticalHeader()->hide();
    review_table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    review_table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    review_table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    review_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    review_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    review_table_->setWordWrap(true);
    review_table_->setMaximumHeight(240);
    review_layout->addWidget(review_table_);
    auto* review_buttons=new QHBoxLayout;
    review_all_=Button("assistSelectiveAll","全選択");
    review_none_=Button("assistSelectiveNone","全解除");
    review_apply_=Button("assistSelectiveApply","選択した変更を候補へ");
    review_buttons->addWidget(review_all_);
    review_buttons->addWidget(review_none_);
    review_buttons->addStretch();
    review_apply_->setEnabled(false);
    review_buttons->addWidget(review_apply_);
    review_layout->addLayout(review_buttons);
    selective_->hide();
    root->addWidget(selective_);
    connect(review_all_,&QPushButton::clicked,this,[this]{CheckReview(true);});
    connect(review_none_,&QPushButton::clicked,this,[this]{CheckReview(false);});
    connect(review_apply_,&QPushButton::clicked,this,[this]{ApplyReview();});
    connect(review_table_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem*){UpdateReviewSelection();});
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
    connect(glossary_rules_,&QPlainTextEdit::textChanged,this,[this]{Invalidate();});
    connect(glossary_hold_,&QCheckBox::toggled,this,[this](bool){Invalidate();});
    connect(reply_fill_,&QPushButton::clicked,this,[this]{
      if(job_||microphone_.recording()||!source_->toPlainText().isEmpty()||!CheckPrivacy())return;
      const auto task=action_->currentData().toString();
      const auto kind=reply_template_->currentData().toString().toStdString();
      const auto skeleton=task=="quick-reply"?structured_notes::QuickReplyTemplate(kind):structured_notes::StructuredMemoTemplate(task.toStdString());
      if(!skeleton)return;
      source_->setPlainText(QString::fromUtf8(skeleton->data(),static_cast<qsizetype>(skeleton->size())));
      auto cursor=source_->textCursor();cursor.movePosition(QTextCursor::Start);
      if(task=="quick-reply"||task=="task-compare"||task=="verification-compare")cursor.movePosition(QTextCursor::NextBlock);
      if(task=="table-change-verification")cursor.movePosition(QTextCursor::End);
      else cursor.movePosition(QTextCursor::EndOfBlock);
      source_->setTextCursor(cursor);source_->setFocus();
      if(task=="table-message-drafts")
        status_->setText(QStringLiteral("テンプレートに［列名］を記入し、【データ】の下にExcelの見出しと行を貼り付けます。"));
      else if(task=="incident-report")
        status_->setText(QStringLiteral("件名と確認済みの記録だけ記入。時系列の見出しの下に実際の記録を貼り付けます。空欄は未記入のまま。"));
      else if(task=="table-change-verification")
        status_->setText(QStringLiteral("固定見出しの下に範囲・項目・変更前・予定値・実績値を記入します。確認済みの空値は【空値】、未取得は空欄のまま。"));
      else if(task=="table-backup-freshness")
        status_->setText(QStringLiteral("基準時刻を秒まで記入し、固定見出しの下に実際のTSV行を貼り付けます。成功記録なしは「未記録」、不明は空欄のまま。"));
      else if(task=="table-evidence-values"||task=="table-evidence-coverage"||task=="table-snapshot-history"||task=="table-deployment-review"||task=="table-membership-review"||task=="table-network-identity"||task=="table-capacity-review"||task=="table-ipv4-ranges"||task=="table-sort-select"||task=="table-filter"||task=="table-backup-freshness"||task=="table-duration"||task=="table-numeric-change"||task=="table-numeric-rollup"||task=="table-cross-count"||task=="table-compare"||task=="table-change-verification"||task=="table-change-plan"||task=="reference-table-join"||task=="table-value-audit")
        status_->setText(QStringLiteral("列名を記入し、空の位置に見出しと実際の表を貼り付けます。ひな形にデータ行は含まれていません。"));
      else if(task=="task-dependencies")
        status_->setText(QStringLiteral("見出しの下に実際の作業行を貼り付けてください。前提なしは「なし」と記入。空欄は未確認です。"));
      else if(task=="task-compare"||task=="verification-compare")
        status_->setText(QStringLiteral("【前回】【今回】の直後に、実際の記録または見出し付きTSVを貼り付けます。"));
      else if(task=="task-scope"||task=="verification-extract")
        status_->setText(QStringLiteral("対象条件を記入してください。空欄は実際の空欄を抽出します。不要な条件行は削除してください。"));
      else if(task=="task-deadline-extract"||task=="task-reference-date")
        status_->setText(QStringLiteral("基準日を自分で記入し、実際の記録を入力してください。日付や記録は自動で補いません。"));
    });
    connect(paired_input_,&QPushButton::clicked,this,[this]{OpenPairedInput();});
    connect(template_view_,&QPushButton::clicked,this,[this]{
      if(job_||microphone_.recording()||!isActiveWindow()||!CheckPrivacy())return;
      const auto task=action_->currentData().toString();
      const auto kind=reply_template_->currentData().toString().toStdString();
      const auto skeleton=task=="quick-reply"?structured_notes::QuickReplyTemplate(kind):structured_notes::StructuredMemoTemplate(task.toStdString());
      if(!skeleton||!CheckPrivacy())return;
      if(template_preview_->isVisible()){template_preview_->hide();template_preview_->clear();return;}
      template_preview_->setPlainText(QString::fromUtf8(skeleton->data(),static_cast<qsizetype>(skeleton->size())));
      template_preview_->show();
      status_->setText(QStringLiteral("空の入力ひな形を表示しました。下書き・候補は変更していません。"));
    });
    connect(memo_clear_empty_,&QPushButton::clicked,this,[this]{
      if(job_||microphone_.recording()||source_->textCursor().hasSelection()||!CheckPrivacy())return;
      const auto task=action_->currentData().toString().toStdString();
      const auto raw=source_->toPlainText().toUtf8();
      const auto result=structured_notes::RemoveEmptyMemoOptionalFields(std::string_view(raw.constData(),raw.size()),task);
      if(!result){status_->setText(QStringLiteral("必須欄・重複・不明な欄・値の形式を確認してください。下書きは変更していません。"));return;}
      if(!result->removed){status_->setText(QStringLiteral("整理する空欄はありません。"));return;}
      auto cursor=source_->textCursor();cursor.beginEditBlock();cursor.select(QTextCursor::Document);
      cursor.insertText(QString::fromUtf8(result->text.data(),result->text.size()));cursor.endEditBlock();
      source_->setTextCursor(cursor);
      status_->setText(QStringLiteral("任意欄の空欄 %1件だけ整理しました。入力済みの値は変更していません。").arg(static_cast<qulonglong>(result->removed)));
    });
    connect(memo_append_,&QPushButton::clicked,this,[this]{
      if(job_||microphone_.recording()||source_->textCursor().hasSelection()||!CheckPrivacy())return;
      const auto task=action_->currentData().toString().toStdString();const auto raw=source_->toPlainText().toUtf8();
      if(!structured_notes::CanAppendMemoRecord(std::string_view(raw.constData(),raw.size()),task)){
        status_->setText(QStringLiteral("現在の記録を完成させ、未記入の任意欄を整理してから追加してください。"));return;
      }
      const auto skeleton=task=="change-work-plan"?std::optional<std::string_view>(structured_notes::ChangeItemTemplate()):structured_notes::StructuredMemoTemplate(task);if(!skeleton)return;
      if(static_cast<size_t>(raw.size())+skeleton->size()+2>32768){status_->setText(QStringLiteral("これ以上追加できません。"));return;}
      auto cursor=source_->textCursor();cursor.movePosition(QTextCursor::End);cursor.beginEditBlock();
      cursor.insertText(QStringLiteral("\n\n"));const auto first=cursor.position();
      cursor.insertText(QString::fromUtf8(skeleton->data(),skeleton->size()));cursor.endEditBlock();
      cursor.setPosition(first);cursor.movePosition(QTextCursor::EndOfBlock);source_->setTextCursor(cursor);source_->setFocus();
      status_->setText(QStringLiteral("新しい空の記録欄を追加しました。未記入の任意欄は整理できます。"));
    });
    connect(memo_import_table_,&QPushButton::clicked,this,[this]{
      if(job_||microphone_.recording()||source_->textCursor().hasSelection()||!CheckPrivacy())return;
      const auto task=action_->currentData().toString();
      const auto input=source_->toPlainText();const auto raw=input.toUtf8();
      const auto result=structured_notes::RegisterTableToMemo(std::string_view(raw.constData(),raw.size()),task.toStdString());
      if(!result||!SafeRuleSelection(task,input)){
        status_->setText(QStringLiteral("既知の列名・列数・値・判定を確認してください。下書きは変更していません。"));return;}
      const auto memo=QString::fromUtf8(result->text.data(),static_cast<qsizetype>(result->text.size()));
      // Reuse the existing NFKC, sensitive text and output guards before
      // replacing the draft. No clipboard, model or external I/O.
      if(memo.toUtf8().toStdString()!=result->text||Suggestions(task,memo).isEmpty()||!CheckPrivacy()){
        status_->setText(QStringLiteral("安全な形式の記録欄に変換できません。下書きは変更していません。"));return;}
      auto cursor=source_->textCursor();cursor.beginEditBlock();cursor.select(QTextCursor::Document);
      cursor.insertText(memo);cursor.endEditBlock();source_->setTextCursor(cursor);
      status_->setText(QStringLiteral("%1件を記録欄に変換しました。元の値・空欄・判定を保持しています。Ctrl+Zで戻せます。").arg(static_cast<qulonglong>(result->rows)));
    });
    connect(ollama_discover_,&QPushButton::clicked,this,[this]{DiscoverOllama();});
    // The exact draft/scope/task/protected terms still gate a held
    // candidate if only the local model or runtime preset is changed.
    connect(ollama_models_,&QComboBox::currentIndexChanged,this,[this]{Invalidate(true);});
    connect(ollama_preset_,&QComboBox::currentIndexChanged,this,[this]{Invalidate(true);UpdateOllamaPresetInfo();});
    connect(protected_names_,&QPlainTextEdit::textChanged,this,[this]{Invalidate();});
    connect(preview_, &QPushButton::clicked, this, [this] { Preview(); });
    connect(cancel_, &QPushButton::clicked, this, [this] {
      Invalidate();
      status_->setText(
          QStringLiteral("中止しました。下書きに変更はありません。"));
    });
    connect(apply_, &QPushButton::clicked, this, [this] { Apply(); });
    connect(copy_, &QPushButton::clicked, this, [this] {
      const QString result = target_->toPlainText();
      if (!Matches() || !ValidResult(result)||!CheckPrivacy()) return;
      QApplication::clipboard()->setText(result, QClipboard::Clipboard);
      status_->setText(ReportOnly(task_)?QStringLiteral("確認結果をコピーしました。下書きは変更していません。"):QStringLiteral("候補をコピーしました。下書きは変更していません。"));
    });
    connect(target_, &QPlainTextEdit::textChanged, this, [this] {
      const bool matched=Matches();
      const bool good = matched && ValidResult(target_->toPlainText());
      const auto id=task_.toStdString();
      const bool protected_business=OllamaTaskCjkLiteralTerms(id)&&!OllamaTaskIsProtectedTranslation(id);
      const bool show_protected=matched&&protected_business&&!target_->toPlainText().isEmpty();
      protected_edit_status_->setVisible(show_protected);
      if(show_protected)protected_edit_status_->setText(good?
        QStringLiteral("保護した数値・ID・指定語句は原文と一致しています。"):
        QStringLiteral("保護条件を満たしていません。元の数値・ID・指定語句を維持するまでコピー・反映できません。"));
      const bool writable=good&&!ReportOnly(task_);
      apply_->setEnabled(writable);
      copy_->setEnabled(good);
      const bool bundle=ReportBundleAvailable()&&(good||report_bundle_panel_->isVisible());
      report_bundle_toggle_->setVisible(bundle);
      if(!bundle)CloseReportBundle(false);
      diff_toggle_->setEnabled(writable);
      if (!writable) diff_toggle_->setChecked(false);
      RefreshDifference();
      RefreshHold();
    });
    connect(variations_, &QComboBox::activated, this, [this](int index) {
      if (!Matches() || index<0 || index>=variations_->count()) return;
      if(report_bundle_panel_->isVisible())CloseReportBundle(false);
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
      CloseTaskSearch(false);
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

  // Explicit task IDs only; no disk/registry use, no automatic history.
  // The Qt assistant is modal on the GUI thread. Pins survive reopening
  // while this same process lives, and disappear when it exits.
  static constexpr int kTaskPinLimit=6;
  static QStringList& SessionTaskPins(){
    static QStringList ids;
    return ids;
  }
  void LoadTaskPins(){
    for(const auto& id:SessionTaskPins()){
      if(task_pins_.size()>=kTaskPinLimit)break;
      if(action_->findData(id)>=0&&!task_pins_.contains(id))task_pins_.append(id);
    }
  }
  void RefreshTaskPins(){
    if(!task_pin_panel_)return;
    for(int i=0;i<static_cast<int>(task_pin_buttons_.size());++i){
      auto* button=task_pin_buttons_[i];
      const int index=i<task_pins_.size()?action_->findData(task_pins_[i]):-1;
      button->setVisible(index>=0);
      button->setProperty("assistTaskId",index>=0?task_pins_[i]:QString());
      if(index<0){button->setShortcut(QKeySequence());button->setText({});continue;}
      const auto full=action_->itemText(index);
      const auto shortened=full.size()>16?full.left(16)+QStringLiteral("…"):full;
      button->setText(QStringLiteral("%1. %2").arg(i+1).arg(shortened));
      button->setToolTip(QStringLiteral("%1（Ctrl+%2）。選択だけ行います。").arg(full).arg(i+1));
      button->setAccessibleName(full);
      button->setShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(i+1)));
    }
    task_pin_panel_->setVisible(!task_pins_.isEmpty());
    RefreshTaskPinControls();
  }
  void RefreshTaskPinControls(){
    if(!task_pin_toggle_)return;
    const bool idle=!job_&&!microphone_.recording();
    const auto id=action_->currentData().toString();
    const bool pinned=task_pins_.contains(id);
    task_pin_toggle_->setText(pinned?QStringLiteral("★ ショートカット解除"):QStringLiteral("☆ ショートカットに追加"));
    task_pin_toggle_->setEnabled(idle&&!id.isEmpty());
    for(auto* button:task_pin_buttons_)if(button)button->setEnabled(idle);
  }
  void ChooseTaskPin(int slot){
    if(job_||microphone_.recording()||!isActiveWindow()||slot<0||slot>=task_pins_.size()||!CheckPrivacy())return;
    const int index=action_->findData(task_pins_[slot]);
    if(index<0)return;
    CloseTaskSearch(true);
    // Choosing the same operation retains the valid current candidate.
    // Choosing another uses the normal explicit action-change path.
    action_->setCurrentIndex(index);
    if(source_)source_->setFocus();
  }
  void ToggleTaskPin(){ToggleTaskPinId(action_->currentData().toString());}
  void ToggleTaskPinId(const QString& id){
    if(job_||microphone_.recording()||!isActiveWindow()||!CheckPrivacy())return;
    if(id.isEmpty()||action_->findData(id)<0)return;
    const bool pinned=task_pins_.contains(id);
    if(!pinned&&task_pins_.size()>=kTaskPinLimit){
      status_->setText(QStringLiteral("ショートカットは6件までです。既存の1件を解除してから追加してください。"));return;
    }
    if(pinned)task_pins_.removeAll(id);else task_pins_.append(id);
    SessionTaskPins()=task_pins_;
    RefreshTaskPins();
    if(task_search_panel_->isVisible())RefreshTaskSearch();
    status_->setText(pinned?QStringLiteral("ショートカットを解除しました。"):
      QStringLiteral("処理をショートカットに追加しました（この起動中のみ）。"));
  }

  void CloseTaskSearch(bool refocus) {
    if(!task_search_panel_)return;
    const QSignalBlocker a(task_search_toggle_),b(task_search_query_),c(task_search_group_);
    task_search_toggle_->setChecked(false);task_search_query_->clear();
    task_search_group_->setCurrentIndex(0);task_search_list_->clear();
    task_search_status_->clear();task_search_select_->setEnabled(false);task_search_pin_->setEnabled(false);task_search_panel_->hide();
    if(refocus&&source_)source_->setFocus();
  }
  void SetTaskSearch(bool show) {
    if(!show){CloseTaskSearch(true);return;}
    if(job_||microphone_.recording()||!CheckPrivacy()){CloseTaskSearch(false);return;}
    task_search_panel_->show();RefreshTaskSearch();task_search_query_->setFocus();
  }
  void RefreshTaskSearch() {
    if(!task_search_panel_||!task_search_panel_->isVisible())return;
    if(!CheckPrivacy()){CloseTaskSearch(false);return;}
    QString previous=action_->currentData().toString();
    if(auto* selected=task_search_list_->currentItem())previous=selected->data(Qt::UserRole).toString();
    const QSignalBlocker block(task_search_list_);
    task_search_list_->clear();int row=-1,total=0;
    struct Hit {QString id,label;int score;bool pinned;};
    std::vector<Hit> hits;
    const auto fold=[](const QString& value){return value.normalized(QString::NormalizationForm_KC).toCaseFolded().simplified();};
    const QString q=fold(task_search_query_->text());
    for(int i=0;i<action_->count();++i){
      const auto id=action_->itemData(i).toString(),label=action_->itemText(i);
      const bool pinned=task_pins_.contains(id);
      const int group=task_search_group_->currentIndex();
      if(group==10&&!pinned)continue;
      if(!AssistantTaskMatches(id,label,task_search_query_->text(),group==10?0:group))continue;
      int score=0;
      if(!q.isEmpty()){
        const QString name=fold(label),key=fold(id);
        score=q==key||q==name?4:name.startsWith(q)?3:name.contains(q)?2:key.contains(q)?1:0;
      }
      hits.push_back({id,label,score,pinned});
    }
    std::stable_sort(hits.begin(),hits.end(),[](const Hit& a,const Hit& b){
      return a.score!=b.score?a.score>b.score:a.pinned&&!b.pinned;
    });
    for(const auto& hit:hits){
      auto* item=new QListWidgetItem(hit.pinned?QStringLiteral("★ ")+hit.label:hit.label,task_search_list_);item->setData(Qt::UserRole,hit.id);
      if(hit.id==previous)row=total;
      ++total;
    }
    // A filtered result is never chosen automatically; only list focus.
    if(row<0&&total>0)row=0;
    if(row>=0)task_search_list_->setCurrentRow(row);
    RefreshTaskSearchSelection();
    task_search_status_->setText(total?QStringLiteral("%1件・選ぶまで処理しません").arg(total):QStringLiteral("該当なし"));
  }
  void RefreshTaskSearchSelection(){
    if(!task_search_pin_||!task_search_select_)return;
    const auto* item=task_search_list_->currentItem();
    const bool enabled=item&&!job_&&!microphone_.recording();
    const bool pinned=item&&task_pins_.contains(item->data(Qt::UserRole).toString());
    task_search_select_->setEnabled(enabled);
    task_search_pin_->setEnabled(enabled);
    task_search_pin_->setText(pinned?QStringLiteral("★ 解除"):QStringLiteral("☆ 追加"));
  }
  void ChooseTaskSearch() {
    if(!task_search_panel_||!task_search_panel_->isVisible()||job_||microphone_.recording())return;
    if(!CheckPrivacy()){CloseTaskSearch(false);return;}
    const auto* selected=task_search_list_->currentItem();if(!selected)return;
    const int index=action_->findData(selected->data(Qt::UserRole));
    if(index<0)return;
    // The normal action change signal clears stale candidates only when
    // the actual action changes; opening/searching/closing is read-only.
    CloseTaskSearch(true);
    action_->setCurrentIndex(index);
  }

  void OpenPairedInput(){
    if(job_||microphone_.recording()||!source_->toPlainText().isEmpty()||!isActiveWindow()||!CheckPrivacy())return;
    const auto task=action_->currentData().toString();if(!SupportsPairedTableInput(task)&&task!="table-change-verification"&&task!="draft-version-compare")return;
    const bool join=task=="reference-table-join",deployment=task=="table-deployment-review";
    const bool messages=task=="table-message-drafts",triple=task=="table-change-verification",versions=task=="draft-version-compare";
    const bool fixed=triple||messages||versions||deployment||task=="table-membership-review";
    QDialog dialog(this);dialog.setObjectName("assistPairedInputDialog");
    dialog.setWindowTitle(versions?QStringLiteral("変更前・変更後の文章を貼り付ける"):triple?QStringLiteral("変更前・予定・実績の3表を貼り付ける"):messages?QStringLiteral("テンプレートと表を貼り付ける"):QStringLiteral("2つの表を貼り付ける"));dialog.resize(triple?900:720,550);
    auto* layout=new QVBoxLayout(&dialog);
    auto* hint=new QLabel(QStringLiteral("Excelの見出しを含む2つの範囲を、それぞれ貼り付けてください。元の表は変更しません。"));
    hint->setWordWrap(true);layout->addWidget(hint);
    auto* tables=new QHBoxLayout;
    const auto first_name=versions?"変更前の文":triple?"変更前":messages?"テンプレート":deployment?"配布対象":join?"元表":"前回";
    const auto second_name=versions?"変更後の文":triple?"予定値":messages?"データ表":deployment?"配布実績":join?"参照表":"今回";
    auto* first=Panel(tables,"assistPairedFirst",first_name,versions?"変更前の文章（空でも可）":messages?"［列名］で文面の差し込み箇所を指定":"見出しとデータを貼り付け");
    auto* second=Panel(tables,"assistPairedSecond",second_name,versions?"変更後の文章（空でも可）":"見出しとデータを貼り付け");
    auto* third=triple?Panel(tables,"assistPairedThird","実績値","見出しとデータを貼り付け"):nullptr;

    layout->addLayout(tables,1);
    auto* selectors=new QHBoxLayout;
    auto* keys=Panel(selectors,"assistPairedKeys","照合列（1行1列名・最大4）","例：端末ID");
    auto* columns=Panel(selectors,"assistPairedColumns",join?"追加列（任意・1行1列名）":"比較列（任意・1行1列名）","空欄ならキー以外の全列");
    keys->setMaximumHeight(90);columns->setMaximumHeight(90);
    auto* selector_widget=new QWidget;selector_widget->setLayout(selectors);layout->addWidget(selector_widget);
    selector_widget->setVisible(!fixed);
    if(versions){
      hint->setText(QStringLiteral("文章を別々に貼り付けます。各100行、合計UTF-8 8,000バイトまで。空白・空行・大小文字の違いを保持します。元の文章は変更しません。"));
    }else if(triple){
      hint->setText(QStringLiteral("各表は範囲・項目・値（または変更前／予定値／実績値）の3列。各表の複合キーは一意に。片側にない記録は空欄（不明）で統合し、確認済みの空値は【空値】のまま。元の表は変更しません。"));
    }else if(messages){
      hint->setText(QStringLiteral("文面には全角の［列名］を使用。データ表の見出しと完全一致させてください。40行まで。個別下書きのみ作成し、自動送信はしません。"));
    }else if(fixed){
      hint->setText(deployment?QStringLiteral("対象：範囲・端末・更新ID。実績：範囲・端末・更新ID・状態。見出しも貼り付けてください。"):QStringLiteral("前回・今回：範囲・グループ・メンバー・収録状態。見出しも貼り付けてください。"));
    }
    auto* feedback=new QLabel;feedback->setObjectName("assistPairedFeedback");feedback->setWordWrap(true);layout->addWidget(feedback);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* use=buttons->addButton(QStringLiteral("下書きに入れる"),QDialogButtonBox::AcceptRole);use->setObjectName("assistPairedUse");
    use->setAutoDefault(false);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QString result;
    connect(use,&QPushButton::clicked,&dialog,[&]{
      if(!allowed_||!allowed_()){dialog.reject();return;}
      result=versions?ComposeDraftVersionPair(first->toPlainText(),second->toPlainText()):triple?ComposeTripleChangeDraft(first->toPlainText(),second->toPlainText(),third->toPlainText()):
        ComposePairedTableDraft(task,first->toPlainText(),second->toPlainText(),keys->toPlainText(),columns->toPlainText());
      if(result.isEmpty()){feedback->setText(versions?QStringLiteral("文章の形式、100行・8,000バイトの上限、予約見出しと入力内容を確認してください。下書きは変更していません。"):triple?QStringLiteral("3表の見出し、範囲・項目の空欄や重複、文字形式と100キーの上限を確認してください。変更前の下書きはそのままです。"):messages?QStringLiteral("全角の［列名］、表の見出し、列数・文字形式、40行と入出力上限を確認してください。下書きは変更していません。"):QStringLiteral("見出し、照合列、TSVの列数・文字形式、入力上限を確認してください。表はそのままです。"));return;}
      dialog.accept();
    });
    first->setFocus();
    if(dialog.exec()!=QDialog::Accepted||result.isEmpty()||!CheckPrivacy()||action_->currentData().toString()!=task||!source_->toPlainText().isEmpty())return;
    // Explicit edit only after the exact source, task and privacy are rechecked.
    auto cursor=source_->textCursor();cursor.beginEditBlock();cursor.insertText(result);cursor.endEditBlock();
    source_->setTextCursor(cursor);source_->setFocus();
    status_->setText(versions?QStringLiteral("前後の文章を下書きにまとめました。候補を作ると差分を確認できます。元の文は変更していません。"):triple?QStringLiteral("3表を一意な範囲・項目で統合しました。候補作成後の元データ行は統合表の行番号です。片側にない値は空欄です。"):messages?QStringLiteral("テンプレートとデータを下書きにまとめました。候補を作ると各行の文面を確認できます。"):QStringLiteral("2表と指定列を下書きにまとめました。候補を作ると結果を確認できます。"));
  }

  void Controls() {
    const bool recording = microphone_.recording();
    const bool free = !recording && !job_;
    recording_->setVisible(recording);
    preview_->setEnabled(free&&(!IsOllama()||ollama_models_->currentIndex()>=0));
    ollama_discover_->setEnabled(free);
    ollama_models_->setEnabled(free&&ollama_models_->count()>0);
    ollama_preset_->setEnabled(free);
    protected_names_->setEnabled(free);
    protected_selected_->setEnabled(free&&source_->textCursor().hasSelection());
    protected_quoted_->setEnabled(free&&!source_->toPlainText().isEmpty());
    reply_template_->setEnabled(free);
    reply_fill_->setEnabled(free&&source_->toPlainText().isEmpty());
    template_view_->setEnabled(free);
    paired_input_->setEnabled(free&&source_->toPlainText().isEmpty());
    memo_clear_empty_->setEnabled(free&&!source_->toPlainText().isEmpty()&&!source_->textCursor().hasSelection());
    memo_append_->setEnabled(free&&!source_->toPlainText().isEmpty()&&!source_->textCursor().hasSelection());
    memo_import_table_->setEnabled(free&&source_->toPlainText().contains(QChar('\t'))&&!source_->textCursor().hasSelection());
    action_->setEnabled(free);
    task_search_toggle_->setEnabled(free);
    RefreshTaskPinControls();
    if(!free&&task_search_panel_->isVisible())CloseTaskSearch(false);
    cancel_->setEnabled(!free && (valid_||discovering_));
    RefreshHold();
    if (mic_) {
      mic_->setEnabled(!job_);
      mic_->setText(recording ? "録音停止" : "録音開始");
      mic_->setShortcut(QKeySequence("Ctrl+Shift+R"));
    }
  }

  bool ReportBundleAvailable()const {
    return Matches()&&ReportOnly(task_)&&task_!="table-message-drafts"&&
      !job_&&!microphone_.recording()&&variations_->isVisible()&&variations_->count()>=2&&variations_->count()<=43;
  }
  void CloseReportBundle(bool restore){
    if(!report_bundle_panel_)return;
    const bool was_open=report_bundle_panel_->isVisible();
    const QSignalBlocker toggle(report_bundle_toggle_),list(report_bundle_list_);
    report_bundle_toggle_->setChecked(false);report_bundle_list_->clear();
    report_bundle_panel_->hide();
    if(restore&&was_open&&ReportBundleAvailable()){
      const int index=variations_->currentIndex();
      if(index>=0&&variations_->itemData(index).isValid())target_->setPlainText(variations_->itemData(index).toString());
    }
  }
  void OpenReportBundle(){
    if(!ReportBundleAvailable()||!CheckPrivacy()){CloseReportBundle(false);return;}
    {
      const QSignalBlocker blocker(report_bundle_list_);
      report_bundle_list_->clear();
      for(int i=0;i<variations_->count();++i){
        auto* item=new QListWidgetItem(variations_->itemText(i),report_bundle_list_);
        item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
        item->setCheckState(i==variations_->currentIndex()?Qt::Checked:Qt::Unchecked);
      }
    }
    report_bundle_panel_->show();RefreshReportBundle();
  }
  QString CurrentReportBundle()const{
    if(!ReportBundleAvailable()||report_bundle_list_->count()!=variations_->count())return {};
    QStringList labels,outputs;QList<int> selected;
    for(int i=0;i<variations_->count();++i){
      if(report_bundle_list_->item(i)->text()!=variations_->itemText(i)||!variations_->itemData(i).isValid())return {};
      labels<<variations_->itemText(i);outputs<<variations_->itemData(i).toString();
      if(report_bundle_list_->item(i)->checkState()==Qt::Checked)selected<<i;
    }
    return ComposeReportBundle(task_,original_,labels,outputs,selected);
  }
  void RefreshReportBundle(){
    if(!report_bundle_panel_->isVisible())return;
    if(!CheckPrivacy())return;
    const auto result=CurrentReportBundle();
    target_->setReadOnly(true);target_->setPlainText(result);
    status_->setText(result.isEmpty()?QStringLiteral("結果を選択してください。まとめが長すぎる場合は件数を減らしてください。"):
      QStringLiteral("選んだ確認結果を見出し付きで表示中。通常の「確認結果をコピー」でコピーできます。"));
  }
  void SelectReportBundle(bool checked){
    if(!ReportBundleAvailable()||!report_bundle_panel_->isVisible()||!CheckPrivacy())return;
    {
      const QSignalBlocker blocker(report_bundle_list_);
      for(int i=0;i<report_bundle_list_->count();++i)report_bundle_list_->item(i)->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    }
    RefreshReportBundle();
  }

  static bool ReportOnly(const QString& task){
    return task=="draft-date-audit"||task=="draft-version-compare"||task=="incident-report"||task=="table-message-drafts"||task=="task-dependencies"||task=="table-evidence-values"||task=="table-evidence-coverage"||task=="table-snapshot-history"||task=="table-deployment-review"||task=="table-membership-review"||task=="table-network-identity"||task=="table-capacity-review"||task=="table-ipv4-ranges"||task=="table-sort-select"||task=="table-filter"||task=="table-backup-freshness"||task=="table-duration"||task=="table-numeric-change"||task=="table-numeric-rollup"||task=="change-work-plan"||task=="meeting-followup"||task=="table-cross-count"||task=="reference-table-join"||task=="table-compare"||task=="table-change-verification"||task=="table-change-plan"||task=="table-value-audit"||task=="draft-audit"||task=="task-register"||task=="verification-register"||task=="verification-compare"||task=="verification-handoff"||task=="task-compare"||task=="task-reference-date"||task=="task-progress"||task=="verification-target"||task=="verification-extract"||task=="task-scope"||task=="task-deadline-extract";
  }
  bool IsOllama()const {return action_->currentData().toString().startsWith("ollama-");}
  void UpdateOllamaPresetInfo(){
    const auto* preset=FindOllamaRuntimePreset(ollama_preset_->currentData().toString().toStdString());
    if(!preset){ollama_preset_info_->clear();return;}
    ollama_preset_info_->setText(QStringLiteral("コンテキスト %1 / 最大生成 %2 tokens / 入力 %3 UTF-8バイト / 最長 %4秒。メモリ使用量や速度はモデルによって異なります。")
      .arg(preset->context).arg(preset->predict).arg(preset->input_bytes).arg(preset->timeout_ms/1000));
  }
  struct HeldCandidate {
    QString text,task,original,terms,glossary;
    bool glossary_hold=false;
    int revision=-1,anchor=0,position=0,start=0,end=0;
  };
  bool SameHeldScope() const {
    if(!held_||!source_||!action_)return false;
    const auto& h=*held_;
    const auto cursor=source_->textCursor();
    return action_->currentData().toString()==h.task&&
      source_->document()->revision()==h.revision&&cursor.anchor()==h.anchor&&
      cursor.position()==h.position&&source_->toPlainText().mid(h.start,h.end-h.start)==h.original&&
      protected_names_->toPlainText()==h.terms&&glossary_rules_->toPlainText()==h.glossary&&
      glossary_hold_->isChecked()==h.glossary_hold;
  }
  void ClearHeld() {
    held_.reset();
    if(held_preview_){held_preview_->clear();held_preview_->hide();}
    if(hold_show_){const QSignalBlocker blocker(hold_show_);hold_show_->setChecked(false);}
  }
  void RefreshHold() {
    if(!hold_current_||!hold_swap_||!hold_show_||!hold_clear_||!held_preview_)return;
    const bool idle=!job_&&!microphone_.recording();
    const auto text=target_->toPlainText();
    const bool current=idle&&Matches()&&!ReportOnly(task_)&&task_!="voice"&&text!=original_&&ValidResult(text);
    const bool stored=SameHeldScope();
    hold_current_->setEnabled(current);
    hold_current_->setText(stored?QStringLiteral("候補を保留（上書き）"):QStringLiteral("候補を保留"));
    hold_swap_->setEnabled(idle&&stored);
    hold_swap_->setText(current&&stored?QStringLiteral("保留と入れ替え"):QStringLiteral("保留候補を戻す"));
    hold_show_->setEnabled(stored);
    hold_clear_->setEnabled(stored);
    held_preview_->setVisible(stored&&hold_show_->isChecked());
  }
  HeldCandidate MakeHeld(const QString& text)const {
    return {text,task_,original_,protected_names_->toPlainText(),glossary_rules_->toPlainText(),
      glossary_hold_->isChecked(),revision_,anchor_,position_,start_,end_};
  }
  void HoldCurrent() {
    if(job_||microphone_.recording()||!Matches()||ReportOnly(task_)||task_=="voice"||!CheckPrivacy())return;
    const auto text=target_->toPlainText();
    if(text==original_||!ValidResult(text))return;
    held_=MakeHeld(text);
    held_preview_->setPlainText(text);
    RefreshHold();
    status_->setText(QStringLiteral("候補を一時保留しました。同じ原文・範囲・処理で候補を作り直せます。フォーカスを外すと消去します。"));
  }
  void RestoreHeld() {
    if(job_||microphone_.recording()||!isActiveWindow()||!SameHeldScope()||!CheckPrivacy())return;
    const auto previous=*held_;
    const auto terms=OllamaTaskAcceptsLiteralTerms(previous.task.toStdString())?
        previous.terms:QString();
    if(!SafeRuleSelection(previous.task,previous.original,terms)||
       !SafeResultPreview(previous.task,previous.text,previous.original,terms)){
      ClearHeld();RefreshHold();return;
    }
    std::optional<HeldCandidate> next;
    const auto text=target_->toPlainText();
    if(Matches()&&task_==previous.task&&text!=original_&&text!=previous.text&&ValidResult(text))next=MakeHeld(text);
    // Retain only the other valid candidate. Re-capture the exact current
    // source; no comparison result is directly applied or copied.
    Capture(false);
    if(!Matches()||!CheckPrivacy())return;
    ClearHeld();
    if(next){held_=std::move(next);held_preview_->setPlainText(held_->text);}
    ShowSuggestions({previous.text});
    RefreshHold();
    if(Matches())status_->setText(QStringLiteral("保留した候補を表示しました。下書きは変更していません。"));
  }
  void Invalidate(bool retain_held=false) {
    if(!retain_held||!SameHeldScope())ClearHeld();
    discovering_=false;
    valid_ = false;
    timer_.stop();
    microphone_.Stop(false);
    if (job_) job_->requestInterruption();
    original_.clear();
    protected_edit_status_->hide();
    protected_edit_status_->clear();
    diff_toggle_->setChecked(false);
    diff_toggle_->setEnabled(false);
    diff_context_->setChecked(false);
    diff_context_->hide();
    diff_view_->clear();
    diff_view_->hide();
    diff_summary_->clear();
    diff_summary_->hide();
    CloseReportBundle(false);report_bundle_toggle_->hide();
    target_->setReadOnly(true);
    target_->clear();
    variations_->hide();
    variations_->clear();
    apply_->setEnabled(false);
    copy_->setEnabled(false);
    const auto selected = source_->textCursor().hasSelection();
    const bool audit=action_->currentData().toString()=="draft-audit";
    const bool report=ReportOnly(action_->currentData().toString());
    glossary_->setVisible(action_->currentData().toString()=="glossary");
    ollama_panel_->setVisible(IsOllama());
    const auto literal_task=action_->currentData().toString().toStdString();
    const bool english_literal=OllamaTaskEnglishSource(literal_task);
    protected_names_->setVisible(OllamaTaskAcceptsLiteralTerms(literal_task));
    protected_picker_->setVisible(OllamaTaskAcceptsLiteralTerms(literal_task));
    protected_names_->setPlaceholderText(english_literal?QStringLiteral("伏せたい英語の人名・社名（1行1件、16件まで）\n例：Acme Corp"):QStringLiteral("保護したい日本語の固有名詞・語句（1行1件、16件まで）\n例：東日本拠点"));
    protected_names_->setToolTip(english_literal?QStringLiteral("半角英字と単語間の半角スペース。完全一致する語句だけ保護。"):QStringLiteral("日本語・CJK文字を含む完全一致の語句。翻訳時もそのまま保持。未一致・重複・重なりは処理を中止。保存しません。"));
    template_preview_->hide();template_preview_->clear();
    const auto memo_action=action_->currentData().toString();
    const bool quick=memo_action=="quick-reply",record=structured_notes::RegisterMemoTask(memo_action.toStdString());
    const bool version_pair=memo_action=="draft-version-compare";
    reply_panel_->setVisible(version_pair||quick||structured_notes::StructuredMemoTemplate(memo_action.toStdString()).has_value());
    reply_fill_->setVisible(!version_pair);template_view_->setVisible(!version_pair);
    paired_input_->setVisible(SupportsPairedTableInput(memo_action)||memo_action=="table-change-verification"||memo_action=="draft-version-compare");
    paired_input_->setText(memo_action=="draft-version-compare"?QStringLiteral("前後の文章を貼り付ける"):memo_action=="table-change-verification"?QStringLiteral("3表を貼り付ける"):memo_action=="table-message-drafts"?QStringLiteral("テンプレートと表を貼り付け"):QStringLiteral("2表を貼り付ける"));
    paired_input_->setToolTip(memo_action=="draft-version-compare"?QStringLiteral("変更前・変更後の文章を別々に貼り付けます。空の下書きにのみ明示反映します。"):memo_action=="table-change-verification"?QStringLiteral("変更前・予定値・実績値の3表を別々に貼り付け、一意キーで統合。空の下書きにのみ明示反映します。"):memo_action=="table-message-drafts"?QStringLiteral("テンプレートと見出し付きTSVを別々に貼り付けます。空の下書きにのみ明示反映。"):QStringLiteral("2つの見出し付きTSVを別々に貼り付け、照合列を指定。空の下書きにのみ明示反映します。"));
    const bool change_plan=memo_action=="change-work-plan";
    reply_template_->setVisible(quick);memo_actions_->setVisible(record||change_plan);memo_clear_empty_->setVisible(record);memo_append_->setVisible(record||change_plan);memo_import_table_->setVisible(record);
    if(auto* label=findChild<QLabel*>("assistTargetLabel"))
      label->setText(report?QStringLiteral("確認結果 / 読み取り専用"):QStringLiteral("候補  /  編集できます"));
    target_->setAccessibleName(report?QStringLiteral("確認結果"):QStringLiteral("候補"));
    copy_->setText(report?QStringLiteral("確認結果をコピー"):QStringLiteral("候補をコピー"));
    preview_->setText(audit?QStringLiteral("文章を確認"):QStringLiteral("候補を作る"));

    if (action_->currentData().toString() == "request") {
      status_->setText(
          QStringLiteral("選択部分、または下書き全体の依頼表現を整えます。"
                         "機器名・日時・数値・段落はそのままです。"));
    } else if(action_->currentData().toString()=="glossary") {
      status_->setText(QStringLiteral("用語表を貼り付け、候補を作成してください。原文の選択範囲だけが対象です。候補は個別採用できます。用語表は保存・通信しません。"));
    } else if(IsOllama()) {
      status_->setText(QStringLiteral("ローカルモデルを選び、候補を作成してください。原文は確認して反映するまで変更されません。"));
    } else if(audit) {
      status_->setText(QStringLiteral("対象範囲の括弧・連続する同一行・句読点・英数字の全角半角を確認します。原文は変更せず、内容の正しさを保証しません。"));
    } else if(action_->currentData().toString()=="table-message-drafts"){
      status_->setText(QStringLiteral("【テンプレート】の下に文面を記入し、差し込み箇所を全角の［列名］で指定。【データ】の下に見出し付きTSVを貼り付けます。最大40行。空欄と完全反復行は保留。自動送信せず、個別の文面をコピーできます。"));
    } else if(action_->currentData().toString()=="table-evidence-values"){
      status_->setText(QStringLiteral("対象表・資料ごとのキー列（1〜4列）を同じ順に指定。各資料に「比較列：期待列名→実績列名」をタブ区切りで最大4行（キー列以外）。2〜4資料で、双方一意のキーだけ実績値を対応付けます。空欄・不明は保留。原文の完全一致だけを比較します。"));
    } else if(action_->currentData().toString()=="table-evidence-coverage"){
      status_->setText(QStringLiteral("【対象表】・キー列：の後に対応する列名（1〜4列）をタブ区切り。次行に見出し付きTSV。各【資料：名前】もキー列：とTSVを記入（2〜4資料）。見出し名が違っても指定順に完全一致。本数・順序を揃えてください。空欄・重複は保留します。"));
    } else if(action_->currentData().toString()=="table-snapshot-history"){
      status_->setText(QStringLiteral("キー列：の後に最大2列、追跡列：の後に最大3列をタブ区切り。入力順に【時点：名前】と同じ見出し付きTSVを3〜5時点貼り付け。未収録・重複・空欄を区別します。"));
    } else if(action_->currentData().toString()=="table-deployment-review"){
      status_->setText(QStringLiteral("【対象】範囲・端末・更新ID、【実績】同じ3列と状態のTSVを貼り付けます。状態：成功／失敗／処理中／未適用／対象外／不明。未収録は失敗扱いせず、実績の矛盾は保留します。"));
    } else if(action_->currentData().toString()=="table-membership-review"){
      status_->setText(QStringLiteral("【前回】【今回】に同じ見出し（範囲・グループ・メンバー・収録状態）のTSVを貼り付けます。収録状態は全件／一部／空集合（メンバー欄空欄）。一部や未収録は削除とは判断しません。実際の権限やADにはアクセスしません。"));
    } else if(action_->currentData().toString()=="table-network-identity"){
      status_->setText(QStringLiteral("セグメント・ホスト名・IPv4・MACの見出し付きTSVを貼り付けます。同一セグメント内の複数対応、同じ対応の反復、空欄／形式対象外を区別。実機通信は行いません。"));
    } else if(action_->currentData().toString()=="table-capacity-review"){
      status_->setText(QStringLiteral("対象・前回使用量・今回使用量・総容量の見出し付きTSVを入力。例：1.5 TB、512 GiB。単位必須、小数3桁まで。入力値をバイト換算し、増減・残容量・使用率を確認します。総容量が未記入でも増減を確認できます。"));
    } else if(action_->currentData().toString()=="table-ipv4-ranges"){
      status_->setText(QStringLiteral("IP列：の後に列名。範囲：の後に範囲名とCIDRをタブ区切り（最大16行）。CIDRはホスト部0のネットワークアドレスで指定。【表】の後に見出し付きTSVを貼り付けます。複数範囲・範囲外・保留を区別し、通信は行いません。"));
    } else if(action_->currentData().toString()=="table-sort-select"){
      status_->setText(QStringLiteral("出力列：の後に欲しい列名を出力順にタブ区切り。並べ替え：の後に列名・文字／数値／日時・昇順／降順をタブ区切り（最大4行）。【表】の後に見出し付きTSVを貼り付けます。日時は年/月/日 時:分[:秒]、数値は整数12桁・小数3桁以内。空欄・不正形式の行は保留します。"));
    } else if(action_->currentData().toString()=="table-filter"){
      status_->setText(QStringLiteral("条件結合：すべて またはいずれか。各「条件：列名→比較方法→値」をタブ区切りで最大8行、【表】の後に見出し付きTSV（2～32列）を貼り付けます。比較方法：一致、不一致、含む、含まない、先頭、末尾、空欄、入力あり、数値以上・以下・超・未満・一致。数値の空欄や不正形式は判定保留。空欄・入力ありは値不要です。"));
    } else if(action_->currentData().toString()=="table-backup-freshness"){
      status_->setText(QStringLiteral("基準時刻：に同じ現地時刻系の秒までの時刻を入力。範囲・対象・最終成功時刻・許容間隔分のTSVを貼り付けます。分精度は範囲で計算し、境界や重複は保留。実際の復元確認ではありません。"));
    } else if(action_->currentData().toString()=="table-duration"){
      status_->setText(QStringLiteral("分類列（1～2列）、開始列、終了列を指定し、見出し付きTSVを貼り付けます。同一の現地時刻系で YYYY/MM/DD HH:mm:ss または YYYY-MM-DD HH:mm を入力。秒の省略は00として計算します。行別の所要時間、分類別合計、重複除外区間、空欄・逆順・形式対象外を確認できます。"));
    } else if(action_->currentData().toString()=="table-numeric-change"){
      status_->setText(QStringLiteral("分類列（1～2列）、前回列、今回列を各1行で指定し、同じ行に対応する前回と今回の値があるTSVを貼り付けます。同じ単位だけ比較し、空欄はゼロにしません。"));
    } else if(action_->currentData().toString()=="table-numeric-rollup"){
      status_->setText(QStringLiteral("1行目に分類列（最大2列をタブ区切り）、2行目に数値列、続けて同じ単位の見出し付きTSVを貼り付けます。半角数字、小数3桁・整数12桁以内のみ集計。空欄や形式対象外は別表に残します。"));
    } else if(action_->currentData().toString()=="table-cross-count"){
      status_->setText(QStringLiteral("1行目に「行集計列：拠点」、2行目に「列集計列：状態」、続けて見出し付きTSVを貼り付けます。全行を集計し、行列別合計・元行・空欄を別表に出します。"));
    } else if(action_->currentData().toString()=="reference-table-join"){
      status_->setText(QStringLiteral("1行目に「照合列：端末ID」。複数キーは列名をタブ区切り（最大4列）。任意で次の行に「追加列：」と必要な参照列名をタブ区切りで指定し、【元表】・【参照表】と見出し付きTSVを貼り付けます。全キーが完全一致し一意の場合だけ追加します。"));
    } else if(action_->currentData().toString()=="draft-date-audit"){
      status_->setText(QStringLiteral("日程や案内文を貼り付けます。例：2027年1月12日(月)、2027/1/12(火)。年を明記した西暦の日付と曜日だけを照合し、年なし・不正な日付は保留。原文は変更しません。"));
    } else if(action_->currentData().toString()=="draft-version-compare"){
      status_->setText(QStringLiteral("「前後の文章を貼り付ける」から2つの文章を入力し、差分を確認します。空白・空行・大小文字は区別。意味・移動は判定せず、原文は変更しません。"));
    } else if(action_->currentData().toString()=="table-change-verification"){
      status_->setText(QStringLiteral("範囲・項目・変更前・予定値・実績値の見出し付きTSV。文字列の完全一致で予定値・旧値・予定外を区別。空欄は不明、【空値】は確認済みの空値。実際の設定は変更しません。"));
    } else if(action_->currentData().toString()=="table-compare"||action_->currentData().toString()=="table-change-plan"){
      status_->setText(QStringLiteral("1行目に「照合列：端末ID」（1～4列、タブ区切り）、任意で「比較列：」に対象列を指定し、【前回】【今回】と見出し付きTSVを貼り付けます。変更行の抽出では確認用の前回値・今回値の表も用意します。重複・空欄は保留し自動更新しません。"));
    } else if(action_->currentData().toString()=="table-value-audit"){
      status_->setText(QStringLiteral("1行目に「集計列：PC名」のように実際の列名を指定し、次の行から見出し付きのTSVを貼り付けます。完全一致の値別件数、重複する元行、空欄の元行を確認できます。原文は変更せず、数値化・空白削除もしません。Excelでは貼り付け先を文字列形式にしてください。"));
    } else if(action_->currentData().toString()=="quick-reply") {
      status_->setText(QStringLiteral("例：種類：日程\n第一希望：7日\n調整可能：8日\n同席：田中さん\n日程：第一希望、調整可能・同席（任意）。受領：受領物、次の対応（任意）。確認：確認対象・確認結果、次の対応（任意）。依頼：依頼事項、期限（任意）。宛名・補足も任意です。"));
    } else if(action_->currentData().toString()=="task-register") {
      status_->setText(QStringLiteral("例：課題：設定確認\n担当：田中\n期限：12/29\n状態：未着手\n対応：現行設定を確認\n補足：確認後に共有\n次の課題は再び「課題：」から。担当・期限・状態・対応・補足は任意。Excel用TSVとチャット共有文を作成します。原文は変更しません。Excelは貼り付け先を文字列形式に設定してください。"));
    } else if(action_->currentData().toString()=="task-scope"){
      status_->setText(QStringLiteral("先頭に「抽出担当：高橋」「抽出状態：未着手」など指定する欄だけ記入。抽出課題・抽出担当・抽出期限・抽出状態に対応し、指定欄が空なら実際の空欄を抽出します。次の行から課題メモまたは見出し付きTSVを貼り付けます。"));
    } else if(action_->currentData().toString()=="task-dependencies"){
      status_->setText(QStringLiteral("見出し付きTSV：ID・作業・担当・状態・前提ID（列順自由、補足列も保持）。IDは半角英数字と . _ -、前提はIDをカンマ区切り（最大12個）、前提なしは「なし」、空欄は未確認。状態は未着手／進行中／完了／保留。循環・欠落・重複や前提との矛盾、依存段階と後続範囲を確認します。実際の着手や承認は判定しません。"));
    } else if(action_->currentData().toString()=="task-progress"){
      status_->setText(QStringLiteral("課題メモまたは見出し付きTSVを貼り付けてください。入力された担当・状態の完全一致で行数を集計します。空欄・完了表記・その他の状態を分け、元の行番号も表示します。課題名の重複も別行のまま数えます。次回引継ぎ用・完了表記ありの保管用・元行対応表も作成できます。"));
    } else if(action_->currentData().toString()=="task-deadline-extract"){
      status_->setText(QStringLiteral("先頭に「基準日：2026/12/28」のように年月日を記入。必要なら続く行に「抽出担当：高橋」「抽出状態：未着手」など完全一致の条件を指定し、その下に課題メモまたは見出し付きTSVを貼り付けます。条件指定なしは全件。期限分類から元No.と全項目を抽出します。"));
    } else if(action_->currentData().toString()=="task-reference-date"){
      status_->setText(QStringLiteral("1行目に「基準日：2026/12/28」など年・月・日を記入し、次の行から課題メモまたは見出し付きTSVを貼り付けてください。基準日より前、同日、翌日～7日、8日以降、未確定、空欄、完了表記を分けます。担当別の期限集計と優先確認候補表も作成します。実際の完了や営業日は推定しません。"));
    } else if(action_->currentData().toString()=="task-compare"){
      status_->setText(QStringLiteral("【前回】【今回】の各行の下に課題メモまたは見出し付きTSVを貼り付けてください。課題名が完全一致して双方で一意の行だけを比較。変更・片側・重複に加え、担当・期限・状態・対応・補足の変更、担当／期限が空欄または記入された行、完了表記の変化を元No.付きTSVで抽出できます。担当・期限別の前回／今回集計と一意課題の移動も確認できます。"));
    } else if(action_->currentData().toString()=="verification-extract"){
      status_->setText(QStringLiteral("検証メモまたは見出し付きTSVを貼り付けます。必要なら先頭の行に「抽出対象：PC-001」「抽出検証条件：社内接続」「抽出検証項目：確認」など、完全一致の条件を指定します。判定・記録漏れ・次の対応から抽出種類を選べます。元No.と全項目を保持し、合否は推定しません。"));
    } else if(action_->currentData().toString()=="verification-target"){
      status_->setText(QStringLiteral("検証メモまたは見出し付き検証TSVを貼り付けます。対象や検証条件ごとの判定・記録漏れを集計します。全件または再確認候補だけの次回検証シートと、元記録の対応表も選べます。前回の結果・判定・根拠・対応・備考は次回へ引き継ぎません。"));
    } else if(action_->currentData().toString()=="verification-handoff"){
      status_->setText(QStringLiteral("検証メモまたは見出し付き検証TSVを貼り付けます。「次の対応」が明記された行だけを課題メモ・Excel用課題表に転記。元の検証番号、対象、条件、入力判定を保持し、担当・期限・状態は推定しません。"));
    } else if(action_->currentData().toString()=="verification-compare"){
      status_->setText(QStringLiteral("【前回】と【今回】をそれぞれ行頭に書き、直後に検証用TSV（列見出しを含む）またはラベル付き検証メモを貼り付けてください。検証項目・対象・検証条件が完全一致する行だけを比較。変更あり・片側のみ・重複キーに加え、合否・期待結果・実際の結果・根拠・次の対応・備考の変更、結果／根拠の空欄・記入の変化、新たな記録漏れ候補を個別TSVで抽出し、対象・検証条件別の前回／今回集計もできます。原文は変更しません。"));
    } else if(action_->currentData().toString()=="verification-register") {
      status_->setText(QStringLiteral("例：検証項目：SMB接続確認\n対象：PC-001\n検証条件：社内接続\n期待結果：接続可能\n実際の結果：接続可能\n判定：合格\n根拠：確認記録01\n次の対応：別環境で確認\n次の項目は再び「検証項目：」から。判定は合格・OK／不合格・NG／未実施／要確認／保留（任意）を明記。結果・根拠の未記入を集計し、合否は推定しません。Excel用TSVと報告文を選んでコピーできます。"));
    } else if(action_->currentData().toString()=="change-work-plan") {
      status_->setText(QStringLiteral("空の作業計画ひな形に作業名と明記された情報を入力し、対象ごとに「変更項目：」から追加します。未記入と実施・切戻し・確認の手順を分け、検証メモ・Excel用検証TSVにも転記できます。入力にない実施結果や承認、操作手順は補いません。"));
    } else if(action_->currentData().toString()=="incident-report"){
      status_->setText(QStringLiteral("件名・時刻系（JST、UTC、KST、日本時間、台湾時間、同一時刻系）・発生／検知／復旧時刻・影響・現在の状態などを記入。【時系列】の下に時刻・種別・記録のTSVを貼り付けます。時刻は年/月/日 時:分[:秒]。入力記録を整理し、原因・復旧・停止時間は推定しません。"));
    } else if(action_->currentData().toString()=="work-report") {
      status_->setText(QStringLiteral("例：対象：FW 7.6.9\n作業内容：設定確認\n結果：異常なし\n次回対応：再確認。分類ラベルを付け、続きは・または字下げ。事実の追記はしません。"));
    } else if(action_->currentData().toString()=="meeting-followup"){
      status_->setText(QStringLiteral("決定事項：や対応事項：、【決定事項】【対応事項】、議事録の■見出しから抽出します。担当・期限・状態は対応事項の直後に明記された欄のみ転記し、不明・重複は保留。原文は変更しません。"));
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
    Invalidate(!voice);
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

  bool ValidResult(const QString& text) const {
    if(report_bundle_panel_&&report_bundle_panel_->isVisible()&&text!=CurrentReportBundle())return false;
    const auto terms=OllamaTaskAcceptsLiteralTerms(task_.toStdString())?protected_names_->toPlainText():QString();
    return SafeResultPreview(task_,text,original_,terms);
  }

  bool Matches() const {
    return valid_ && isActiveWindow() && isVisible() &&
           source_->document()->revision() == revision_ &&
           source_->textCursor().anchor() == anchor_ &&
           source_->textCursor().position() == position_ &&
           source_->toPlainText().mid(start_, end_ - start_) == original_;
  }

  bool CheckPrivacy() {
    if(allowed_&&allowed_())return true;
    Invalidate();
    status_->setText(QStringLiteral("シークレットモード中、または設定を確認できません。処理は中止しました。下書きは変更していません。"));
    return false;
  }

  void AddSelectedProtection(){
    if(job_||microphone_.recording()||!isActiveWindow()||!CheckPrivacy())return;
    const auto task=action_->currentData().toString();
    auto cursor=source_->textCursor();
    if(!cursor.hasSelection())return;
    const auto source=source_->toPlainText();
    const auto term=source.mid(cursor.selectionStart(),cursor.selectionEnd()-cursor.selectionStart());
    const auto plan=AddProtectedLiterals(task,source,protected_names_->toPlainText(),{term});
    if(!plan.valid){status_->setText(QStringLiteral("選択語を追加できません。文字形式・全文の入力上限・重複する保護範囲を確認してください。"));return;}
    if(!CheckPrivacy())return;
    if(plan.added>0)protected_names_->setPlainText(plan.terms);
    cursor.setPosition(cursor.selectionEnd());source_->setTextCursor(cursor);
    status_->setText(QStringLiteral("保護語 %1件追加。処理範囲を選び直すか、全文の候補を作成してください。").arg(plan.added));
  }

  void PickQuotedProtection(){
    if(job_||microphone_.recording()||!isActiveWindow()||!CheckPrivacy())return;
    const auto task=action_->currentData().toString();
    const auto full=source_->toPlainText();const auto cursor=source_->textCursor();
    const auto scope=cursor.hasSelection()?full.mid(cursor.selectionStart(),cursor.selectionEnd()-cursor.selectionStart()):full;
    const auto existing=protected_names_->toPlainText();const auto revision=source_->document()->revision();
    const auto candidates=QuotedProtectedLiterals(task,scope,existing);
    if(candidates.isEmpty()){status_->setText(QStringLiteral("現在の処理範囲に追加できる引用語がありません。下書きから選択して追加することもできます。"));return;}
    QDialog dialog(this);dialog.setObjectName("assistQuotedProtectionDialog");
    dialog.setWindowTitle(QStringLiteral("保護語を選ぶ"));
    auto* layout=new QVBoxLayout(&dialog);
    auto* summary=new QLabel(QStringLiteral("引用語の候補です。変更したくない語句だけにチェックを入れてください。人名・社名を自動判定しません。"));
    summary->setWordWrap(true);layout->addWidget(summary);
    auto* list=new QListWidget;list->setObjectName("assistQuotedProtectionList");
    for(const auto& term:candidates){auto* item=new QListWidgetItem(term,list);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(Qt::Unchecked);}
    layout->addWidget(list);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* add=buttons->addButton(QStringLiteral("選択した語句を追加"),QDialogButtonBox::AcceptRole);
    add->setObjectName("assistQuotedProtectionAdd");add->setAutoDefault(false);add->setEnabled(false);layout->addWidget(buttons);
    const auto chosen=[&]{QStringList rows;for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)rows<<list->item(i)->text();return rows;};
    connect(list,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem*){add->setEnabled(!chosen().isEmpty());});
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(add->isEnabled())dialog.accept();});
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.resize(430,340);
    if(dialog.exec()!=QDialog::Accepted||!CheckPrivacy()||source_->document()->revision()!=revision||
       source_->toPlainText()!=full||source_->textCursor().anchor()!=cursor.anchor()||
       source_->textCursor().position()!=cursor.position()||protected_names_->toPlainText()!=existing||
       action_->currentData().toString()!=task)return;
    const auto plan=AddProtectedLiterals(task,scope,existing,chosen());
    if(!plan.valid){status_->setText(QStringLiteral("選んだ語句が重複・重なり、または上限に達しています。既存の保護語は変更していません。"));return;}
    if(plan.added>0)protected_names_->setPlainText(plan.terms);
    status_->setText(QStringLiteral("保護語 %1件追加しました。候補を作るまで処理しません。").arg(plan.added));
  }

  void Preview() {
    if (job_ || microphone_.recording() || !isActiveWindow()) return;
    if(!CheckPrivacy())return;
    Capture(false);
    const auto private_terms=OllamaTaskAcceptsLiteralTerms(task_.toStdString())?protected_names_->toPlainText():QString();
    if (!SafeRuleSelection(task_, original_,private_terms)) {
      Invalidate();
      if(!private_terms.isEmpty()){
        status_->setText(QStringLiteral("入力条件または固有名詞の指定を確認してください。原文に完全一致しない名前、重複・重なり、機密表記などがある場合は処理しません。文章は送信していません。"));
        return;
      }
      status_->setText(QStringLiteral(
          "入力内容が処理できません。通常のAI編集では数値・識別子を除外します。"
          "Ollamaの英数字を保護する業務文・CJK文翻訳モードでは値を伏せて保持できます。機密らしい表記、"
          "コード、URL、上限を超えた入力は対象外です。"));
      return;
    }
    if(task_.startsWith("ollama-")){
      const auto model=ollama_models_->currentText();
      if(model.isEmpty()){Invalidate();return;}
      const auto preset_id=ollama_preset_->currentData().toString();
      const auto* preset=FindOllamaRuntimePreset(preset_id.toStdString());
      if(!preset||!ValidOllamaInputSize(*preset,static_cast<size_t>(original_.toUtf8().size()))){
        Invalidate();status_->setText(QStringLiteral("設定の入力上限を超えています。短い範囲を選ぶか、設定を変更してください。文章は送信していません。"));return;
      }
      status_->setText((OllamaTaskProtectsValues(task_.toStdString())?
          (OllamaTaskEnglishSource(task_.toStdString())?QStringLiteral("数値・略語・識別子を伏せて英文を翻訳します。指定した固有名詞も伏せます。指定外の普通の英単語や人名はモデルに渡ります。"):QStringLiteral("英数字と指定語句を伏せてローカルモデルで文章を整えます。値や語句を保持できない候補は破棄します。")):
          QStringLiteral("ローカル専用状態を再確認し、既存モデルで処理します。"))+
          QStringLiteral(" 最長%1秒です。").arg(preset->timeout_ms/1000));
      StartJob(new LocalJob(model,task_,original_.toUtf8(),preset_id,private_terms.toUtf8()));
    } else if(task_=="glossary"){
      const auto table=glossary_rules_->toPlainText();
      if(!SafeRuleSelection(task_,table)){
        Invalidate();
        status_->setText(QStringLiteral("用語表が入力条件を満たしません。機密情報やコード、URLを含めず、タブ区切りの2列で入力してください。"));
        return;
      }
      const auto a=original_.toUtf8(),b=table.toUtf8();
      const auto rules=ParseDraftGlossary(std::string_view(b.constData(),b.size()));
      if(!rules){
        Invalidate();
        status_->setText(QStringLiteral("用語表が無効です。1行2列・空欄なし・変更前の重複なし・64組以内にしてください。"));
        return;
      }
      const auto result=ReplaceDraftGlossary(std::string_view(a.constData(),a.size()),*rules,glossary_hold_->isChecked());
      if(!result){
        Invalidate();
        status_->setText(QStringLiteral("変換できませんでした。入力と出力の長さを確認してください。"));
        return;
      }
      if(result->total==0){
        Invalidate();
        status_->setText(result->held?QStringLiteral("%1候補（%2箇所）が競合したため全て保留しました。用語表を確認してください。下書きは変更していません。").arg(static_cast<qulonglong>(result->held)).arg(static_cast<qulonglong>(result->conflict_groups)):QStringLiteral("完全一致する置換対象がありません。下書きは変更していません。"));
        return;
      }
      const auto candidate=QString::fromUtf8(result->text.data(),result->text.size());
      if(!ValidResult(candidate)){
        Invalidate();
        status_->setText(QStringLiteral("結果が処理上限または入力条件に合いません。下書きは変更していません。"));
        return;
      }
      ShowSuggestions({candidate});
      if(Matches()){
        const auto unused=std::count(result->counts.begin(),result->counts.end(),0);
        QString report=QStringLiteral("%1箇所の置換（%2 / %3組が一致）。候補を確認してから反映してください。")
          .arg(static_cast<qulonglong>(result->total))
          .arg(static_cast<qulonglong>(rules->size()-unused))
          .arg(static_cast<qulonglong>(rules->size()));
        if(result->held)report+=QStringLiteral(" 重複候補 %1件（%2箇所）は原文保持。").arg(static_cast<qulonglong>(result->held)).arg(static_cast<qulonglong>(result->conflict_groups));
        status_->setText(report);
      }
    } else if (IsLocalRule(task_)) {
      const auto candidates=Suggestions(task_,original_);
      if(task_=="draft-date-audit"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("入力内容または件数上限（100件）を確認してください。原文は変更していません。"));return;
      }
      if(task_=="draft-version-compare"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("前後の文章と入出力の上限を確認してください。下書きは変更していません。"));return;
      }
      if(task_=="change-work-plan"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("作業名、変更項目、重複のないラベルと記載形式を確認してください。入力と出力の上限、数式・引用符にも注意してください。下書きは変更していません。"));return;
      }
      if(task_=="meeting-followup"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("決定事項・対応事項の明示見出し、記載内容、入力・出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-message-drafts"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("【テンプレート】【データ】、全角の［列名］、見出しの完全一致、TSV形式（最大40行）と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-evidence-values"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("資料ごとのキー列と比較列の指定（期待列・実績列、タブ区切り）、見出し付きTSV、入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-evidence-coverage"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("対象表、2〜4個の一意な資料名、資料ごとのキー列（本数・順序）、TSV形式と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-snapshot-history"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("キー列・追跡列・3〜5個の時点名、各表の同じ見出し、入力と出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-deployment-review"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("【対象】【実績】の指定見出し、TSV、入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-membership-review"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("【前回】【今回】、範囲・グループ・メンバー・収録状態の見出し、TSV形式と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-network-identity"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("セグメント・ホスト名・IPv4・MACの見出し、TSV形式と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-capacity-review"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("対象・前回使用量・今回使用量・総容量の見出しとTSV形式、入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-ipv4-ranges"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("IP列・範囲名・CIDR（ホスト部0）・【表】・TSVの見出し、入力と出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-sort-select"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("出力列・並べ替え列・型・順序、【表】、見出し、TSV形式と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-filter"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("条件結合、条件行のタブ区切り、列名・比較方法、【表】、見出しと入力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="incident-report"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("件名、認識できるラベル、【時系列】と時刻・種別・記録の固定見出し、100行と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-backup-freshness"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("基準時刻（秒まで）、固定見出し・見出し付きTSV、入力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-duration"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("分類列・開始列・終了列、重複のない見出し、TSV形式、入力と出力の上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-numeric-change"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("分類列・前回列・今回列、見出し、TSV形式、入出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-numeric-rollup"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("分類列・数値列、見出し、TSV形式、入力と出力の上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-cross-count"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("2つの異なる集計列と見出し付きTSV、出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="reference-table-join"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("照合列（1～4列）、任意の追加列、元表・参照表の見出し、TSV形式、出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="table-change-verification"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("固定見出し、見出し付きTSV（最大100行）、予約語【空値】と入出力上限を確認してください。原文は変更していません。"));return;
      }
      if((task_=="table-compare"||task_=="table-change-plan")&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("照合列、【前回】【今回】、重複のない同じ列見出し、各行の列数と出力上限を確認してください。数式・引用符を含む表は処理しません。原文は変更していません。"));return;
      }
      if(task_=="table-value-audit"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("集計列：列名、重複のない列見出し、各行の列数、入力・出力上限を確認してください。数式・引用符を含む表は処理しません。原文は変更していません。"));return;
      }
      if((task_=="verification-target"||task_=="verification-extract")&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("検証メモ・TSVの形式、判定の表記、入力条件と出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="verification-handoff"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("検証メモ・TSVの形式、判定、入力条件、転記の上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="task-scope"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("抽出条件と課題メモ／TSVの形式、出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="task-dependencies"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("ID・作業・担当・状態・前提IDの見出し、TSV形式、100行・1作業12前提の上限、数式や引用符を確認してください。原文は変更していません。"));return;
      }
      if(task_=="task-progress"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("課題メモ・TSVの列見出し、入力条件、集計の上限を確認してください。原文は変更していません。"));return;
      }
      if((task_=="task-reference-date"||task_=="task-deadline-extract")&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("基準日の年月日、課題メモ・TSVの列見出し、入力条件と出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="task-compare"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("【前回】【今回】の区切り、課題表の列見出し、入力内容と出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="verification-compare"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("【前回】【今回】の区切り、列見出し、判定・入力内容、出力上限を確認してください。原文は変更していません。"));return;
      }
      if(task_=="verification-register"&&candidates.isEmpty()){
        Invalidate();status_->setText(QStringLiteral("「検証項目：」から開始し、判定の表記・重複・空欄ラベル・表計算式となり得る値を確認してください。省略した項目は未記入として扱います。"));return;
      }
      if((task_=="quick-reply"||task_=="task-register")&&candidates.isEmpty()){
        const bool register_task=task_=="task-register";
        Invalidate();status_->setText(register_task?QStringLiteral("「課題：」から始めてください。重複・未知・空の項目、表計算式となり得る値は受け付けません。"):QStringLiteral("種類と必要なラベルを確認してください。重複、未知のラベル、未入力項目は補完しません。"));return;
      }
      ShowSuggestions(candidates);
    } else {
      Run(writer_, task_.toLatin1() + '\n' + original_.toUtf8());
    }
  }

  void Run(const Addon& addon, QByteArray data) {
    status_->setText(
        QStringLiteral("追加パックを検証してPC内で処理します。最長90秒です。"));
    StartJob(new LocalJob(addon,std::move(data)));
  }

  void DiscoverOllama(){
    if(job_||microphone_.recording()||!IsOllama()||!isActiveWindow())return;
    if(!CheckPrivacy())return;
    Invalidate();
    discovering_=true;
    status_->setText(QStringLiteral("ローカルモデルを確認しています。文章は送信しません。"));
    job_=new LocalJob(QString(),QString(),QByteArray());
    Controls();
    connect(job_,&QThread::finished,this,[this]{
      auto* done=std::exchange(job_,nullptr);
      const auto models=done->models();
      const auto error=done->error();
      done->deleteLater();
      const bool active=discovering_&&IsOllama()&&isVisible()&&isActiveWindow();
      discovering_=false;
      if(active&&CheckPrivacy()){
        const auto old=ollama_models_->currentText();
        const QSignalBlocker blocker(ollama_models_);
        ollama_models_->clear();
        if(error.isEmpty())ollama_models_->addItems(models);
        const int index=ollama_models_->findText(old);
        if(index>=0)ollama_models_->setCurrentIndex(index);
        status_->setText(error.isEmpty()?QStringLiteral("ローカルモデルを選び、候補を作成してください。"):error);
      }
      Controls();
    });
    job_->start(QThread::LowPriority);
  }

  void StartJob(LocalJob* job){
    job_=job;
    Controls();
    connect(job_, &QThread::finished, this, [this] {
      auto* done = std::exchange(job_, nullptr);
      done->deleteLater();
      Controls();
      if (!Matches()||!CheckPrivacy()) return;
      auto text = done->result();
      if (!ValidResult(text)) {
        Invalidate(true);
        status_->setText(task_.startsWith("ollama-")?
            (done->error().isEmpty()?QStringLiteral("ローカルモデルから有効な候補を取得できませんでした。"):done->error()):
            QStringLiteral("候補を取得できませんでした。追加パックと入力内容を確認してください。"));
        return;
      }
      if (OllamaTaskProtectsValues(task_.toStdString())) {
        ShowSuggestions({text});
        if(Matches())status_->setText((OllamaTaskEnglishSource(task_.toStdString())?QStringLiteral("保護対象の数値・略語・識別子は復元済みです。指定した固有名詞も復元済みです。指定外の普通の英単語や人名は保護されません。意味・単位・固有名詞を確認して反映してください。 "):QStringLiteral("保護した英数字と指定語句は原文どおりに復元済みです。単位・数値の対象・意味・事実を確認して反映してください。翻訳で指定した固有名詞はそのまま保持してください。 "))+done->performance());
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
      if(task_.startsWith("ollama-")&&Matches()&&!done->performance().isEmpty())status_->setText(status_->text()+QStringLiteral(" ")+done->performance());
    });
    job_->start(QThread::LowPriority);
  }

  void ClearReview() {
    review_plan_.reset();
    review_apply_->setEnabled(false);
    review_table_->setRowCount(0);
    selective_->hide();
  }
  void UpdateReviewSelection() {
    bool any=false;
    if(review_plan_&&Matches())for(int i=0;i<review_table_->rowCount();++i){
      const auto* item=review_table_->item(i,0);
      if(item&&item->checkState()==Qt::Checked){any=true;break;}
    }
    review_apply_->setEnabled(any);
  }
  void CheckReview(bool checked) {
    if(!review_plan_||!Matches())return;
    for(int i=0;i<review_table_->rowCount();++i)
      review_table_->item(i,0)->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    UpdateReviewSelection();
  }
  void RefreshReview(const QByteArray& before,const QByteArray& after, const DraftDifference& diff) {
    const std::string_view a(before.constData(),before.size()),b(after.constData(),after.size());
    if(review_plan_&&review_plan_->original==a&&review_plan_->revised==b){
      selective_->show();return; // e.g. full/context toggle; retain choices
    }
    ClearReview();
    // Translations, transcription and structural rewrites are reviewed as a
    // complete suggestion, not as a mixture of unrelated language fragments.
    const QStringList eligible={QStringLiteral("fix"),QStringLiteral("request"),
      QStringLiteral("compact"),QStringLiteral("proof"),QStringLiteral("grammar"),
      QStringLiteral("polish"),QStringLiteral("polite"),QStringLiteral("honor"),
      QStringLiteral("mail"),QStringLiteral("casual"),QStringLiteral("short"),QStringLiteral("glossary")};
    const auto* local_task=FindOllamaTask(task_.toStdString());
    if(!eligible.contains(task_)&&!(local_task&&local_task->reviewable))return;
    auto plan=SelectableDraftChangesFrom(a,b,diff);
    if(!plan){
      diff_summary_->setText(diff_summary_->text()+QStringLiteral(" / 個別採用は変更が広い・多い場合は利用できません。"));
      return;
    }
    if(plan->edits.empty())return;
    review_plan_=std::move(*plan);
    review_table_->setRowCount(static_cast<int>(review_plan_->edits.size()));
    auto cell=[](const std::string& value){
      const auto full=QString::fromUtf8(value.data(),value.size());
      auto shown=full.size()>180?full.left(179)+QStringLiteral("…"):full;
      shown.replace('\n',QStringLiteral("↵"));
      auto* item=new QTableWidgetItem(shown.isEmpty()?QStringLiteral("（なし）"):shown);
      item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
      item->setToolTip(QStringLiteral("<qt>%1</qt>").arg(full.toHtmlEscaped().replace('\n',QStringLiteral("<br>"))));
      return item;
    };
    for(int i=0;i<review_table_->rowCount();++i){
      const auto& edit=review_plan_->edits.at(i);
      auto* pick=new QTableWidgetItem(QStringLiteral("%1  原%2 / 候%3行")
         .arg(i+1).arg(static_cast<qulonglong>(edit.original_line))
         .arg(static_cast<qulonglong>(edit.revised_line)));
      pick->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsUserCheckable);
      if(DraftReviewValueChanged(edit)){
        pick->setText(pick->text()+QStringLiteral(" ※英数字等"));
        pick->setToolTip(QStringLiteral("英数字・記号の違いがあります。内容を確認してください。"));
      }
      pick->setCheckState(Qt::Unchecked);
      review_table_->setItem(i,0,pick);
      review_table_->setItem(i,1,cell(edit.before));
      review_table_->setItem(i,2,cell(edit.after));
    }
    selective_->show();
    UpdateReviewSelection();
  }
  void ApplyReview() {
    if(!review_plan_||!Matches()||ReportOnly(task_)||job_||microphone_.recording()||!CheckPrivacy())return;
    const auto before=original_.toUtf8();
    const auto after=target_->toPlainText().toUtf8();
    std::vector<bool> checked;
    for(int i=0;i<review_table_->rowCount();++i)
      checked.push_back(review_table_->item(i,0)->checkState()==Qt::Checked);
    if(std::none_of(checked.begin(),checked.end(),[](bool yes){return yes;}))return;
    const auto result=ComposeSelectedDraft(*review_plan_,
        std::string_view(before.constData(),before.size()),
        std::string_view(after.constData(),after.size()),checked);
    if(!result)return;
    const auto replacement=QString::fromUtf8(result->data(),result->size());
    if(!ValidResult(replacement)){
      status_->setText(QStringLiteral("選択した結果は処理上限または入力条件に合いません。候補は変更していません。"));
      return;
    }
    const auto count=std::count(checked.begin(),checked.end(),true);
    const auto total=checked.size();
    target_->setPlainText(replacement); // triggers a fresh diff + plan, source untouched
    status_->setText(QStringLiteral("%1 / %2件の変更を候補に反映しました。下書きは変更していません。")
        .arg(static_cast<qulonglong>(count)).arg(static_cast<qulonglong>(total)));
  }

  void RefreshDifference() {
    const bool visible=!ReportOnly(task_) && diff_toggle_->isChecked() && Matches() &&
                       ValidResult(target_->toPlainText());
    diff_view_->setVisible(visible);
    diff_summary_->setVisible(visible);
    diff_context_->setVisible(visible);
    if (!visible) {
      diff_view_->clear();
      diff_summary_->clear();
      ClearReview();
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
      ClearReview();
      diff_summary_->setText(QStringLiteral("差分表示の上限を超えています。原文と候補を直接確認してください。"));
      return;
    }
    diff_context_->setEnabled(true);
    if(diff->removed==0&&diff->inserted==0) {
      ClearReview();
      diff_summary_->setText(QStringLiteral("変更なし"));
      return;
    }
    diff_summary_->setText(QStringLiteral("赤：削除 %1文字　青：追加 %2文字%3")
      .arg(static_cast<qulonglong>(diff->removed))
      .arg(static_cast<qulonglong>(diff->inserted))
      .arg(diff->coarse?QStringLiteral("（広い変更はまとめて表示）"):QString()));
    RefreshReview(before,after,*diff);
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
      Invalidate(true);
      status_->setText(
          QStringLiteral("この処理で提案できる変更はありません。"));
      return;
    }
    if(task_=="change-work-plan"){
      if(candidates.size()!=static_cast<int>(structured_notes::kChangeWorkPlanLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kChangeWorkPlanLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("計画の下書き・チェック項目・検証メモを生成しました。未記入は別一覧、実施や承認は推定しません。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="meeting-followup"){
      if(candidates.size()!=static_cast<int>(structured_notes::kMeetingFollowupLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kMeetingFollowupLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("明記された事項だけを転記しました。確認保留と空欄は別のまま、課題メモは課題管理表に貼り付けできます。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="table-message-drafts"){
      if(candidates.size()<4||candidates.size()>43){Invalidate();return;}
      variations_->addItem(QStringLiteral("作成の概要"),candidates.at(0));
      variations_->addItem(QStringLiteral("作成済み文面まとめ"),candidates.at(1));
      variations_->addItem(QStringLiteral("元データ行別の確認表"),candidates.at(2));
      for(int i=3;i<candidates.size();++i)
        variations_->addItem(QStringLiteral("データ行 %1").arg(i-2),candidates.at(i));
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("差し込み文面を作成しました。候補を選んで確認し、必要なものだけコピーしてください。通信・自動送信は行いません。"));return;
    }
    if(task_=="table-evidence-values"){
      if(candidates.size()!=static_cast<int>(structured_notes::kEvidenceValuesLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kEvidenceValuesLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("期待値と実績値を元行付きで比較しました。空欄・重複・未収録は保留。実際の検証合格を保証しません。Excelのキー列は文字列形式に。"));return;
    }
    if(task_=="table-evidence-coverage"){
      if(candidates.size()!=static_cast<int>(structured_notes::kEvidenceCoverageLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kEvidenceCoverageLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("資料別の一致・未収録・保留と元行、対象外の資料行を分けました。入力表にないことは作業未実施とは断定しません。Excelのキー列は文字列形式に。"));return;
    }
    if(task_=="table-snapshot-history"){
      if(candidates.size()!=static_cast<int>(structured_notes::kSnapshotHistoryLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kSnapshotHistoryLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("時点履歴・隣接時点の変化・直近2時点・元行を分離しました。未収録は削除とは断定せず、重複は保留します。Excelの識別子列は文字列形式に。"));return;
    }
    if(task_=="table-deployment-review"){
      if(candidates.size()!=static_cast<int>(structured_notes::kDeploymentReviewLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kDeploymentReviewLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("配布実績の状態・未収録・不整合・予定外を区別。実際の端末へ接続せず、結果のみコピーできます。"));return;
    }
    if(task_=="table-membership-review"){
      if(candidates.size()!=static_cast<int>(structured_notes::kMembershipReviewLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kMembershipReviewLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("両時点の直接所属と全件／一部／空集合／未収録を区別。実際の権限変更ではありません。結果のみコピーできます。"));return;
    }
    if(task_=="table-network-identity"){
      if(candidates.size()!=static_cast<int>(structured_notes::kNetworkIdentityLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kNetworkIdentityLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("同一セグメント内の対応を6通りで確認。複数対応は障害確定ではありません。元行と表記を保持し、必要な結果のみコピーできます。"));return;
    }
    if(task_=="table-capacity-review"){
      if(candidates.size()!=static_cast<int>(structured_notes::kCapacityReviewLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kCapacityReviewLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("10進・2進単位を区別し、元行・換算・増減・超過・保留を表示しました。各対象の表示値から計算した結果で、実容量の測定や将来予測ではありません。"));return;
    }
    if(task_=="table-ipv4-ranges"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableIpv4Labels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableIpv4Labels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("単一・複数・範囲外・保留を別表にしました。数値上の包含判定だけで通信可否は確認していません。元行対応と範囲別件数を確認できます。"));return;
    }
    if(task_=="table-sort-select"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableSortLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableSortLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("指定列・全列の並べ替え結果、元行番号、保留理由を別表にしました。元の値と重複はそのままです。Excelでは識別子列を文字列形式へ。"));return;
    }
    if(task_=="table-filter"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableFilterLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableFilterLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("該当・非該当・判定保留を別表にしました。行順と元の列・値は変更しません。判定根拠・条件別件数も確認できます。Excelでは識別子列を文字列形式へ。"));return;
    }
    if(task_=="incident-report"){
      if(candidates.size()!=static_cast<int>(structured_notes::kIncidentLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kIncidentLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("入力記録から共有案・時系列・保留・未記入欄を作成しました。時刻の差は実停止時間ではありません。結果のみコピーできます。"));return;
    }
    if(task_=="table-backup-freshness"){
      if(candidates.size()!=static_cast<int>(structured_notes::kBackupFreshnessLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kBackupFreshnessLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("入力記録の経過と許容間隔を確認しました。実際の復元や完全性は検証していません。結果のみコピーできます。"));return;
    }
    if(task_=="table-duration"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableDurationLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableDurationLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("各行と分類別の所要時間を計算しました。重複除外は入力区間の和集合です。実稼働時間・時差・中断は推定しません。Excelは識別子列を文字列形式へ。"));return;
    }
    if(task_=="table-numeric-change"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableNumericChangeLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableNumericChangeLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("両方の数値が有効な行だけ比較しました。増加・減少・対象外の各元行を保持。単位変換しません。Excelでは識別子列を文字列形式にしてください。"));return;
    }
    if(task_=="table-numeric-rollup"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableNumericRollupLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableNumericRollupLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("適合する数値のみを集計し、元行と対象外を分けました。単位変換は行いません。Excelでは識別子列を文字列形式にしてください。"));return;
    }
    if(task_=="table-cross-count"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableCrossCountLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableCrossCountLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("元の全行を集計し、行列別合計と元行番号を保持しました。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="reference-table-join"){
      if(candidates.size()!=static_cast<int>(structured_notes::kReferenceTableJoinLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kReferenceTableJoinLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("元表の各行を保持し、参照表の一意な完全一致だけで列を追加しました。未照合は状態列で区別します。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="table-change-verification"){
      if(candidates.size()!=static_cast<int>(structured_notes::kChangeVerificationLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){const auto label=structured_notes::kChangeVerificationLabels[i];variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));}
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("入力の前・予定・実績を比較し、確認対象を分離しました。現地の設定変更・成功・切戻し要否を判断する処理ではありません。結果だけをコピーできます。"));return;
    }
    if(task_=="table-compare"||task_=="table-change-plan"){
      const int ordinary=static_cast<int>(structured_notes::kGenericTableComparisonLabels.size());
      const int count=ordinary+(task_=="table-change-plan"?static_cast<int>(structured_notes::kGenericChangePlanLabels.size()):0);
      if(candidates.size()!=count){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=i<ordinary?structured_notes::kGenericTableComparisonLabels[i]:structured_notes::kGenericChangePlanLabels[i-ordinary];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("完全一致の一意キーだけを比較しました。照合保留は自動対応せず、片側のみを実際の追加・削除とは断定しません。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="table-value-audit"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTableValueAuditLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTableValueAuditLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("元データの文字列で集計しました。種類を切り替え、必要な表をコピーしてください。該当0行は見出しのみです。Excelへの貼り付け先は文字列形式にしてください。"));return;
    }
    if(task_=="verification-extract"){
      if(candidates.size()!=static_cast<int>(structured_notes::kVerificationExtractLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kVerificationExtractLabels[i];
        const auto count=candidates.at(i).count(QChar('\n'));
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral("（%1行）").arg(count),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("入力値だけで抽出しました。各分類は重複する場合があります。元No.を保持し、0行の場合は見出しのみです。Excelは貼り付け先を文字列形式にしてください。"));return;
    }
    if(task_=="verification-target"){
      const int base=2+static_cast<int>(structured_notes::kVerificationMatrixLabels.size());
      if(candidates.size()!=base&&candidates.size()!=base+static_cast<int>(structured_notes::kVerificationRetestLabels.size())){Invalidate();return;}
      variations_->addItem(QStringLiteral("対象別の検証集計（共有文）"),candidates.at(0));
      variations_->addItem(QStringLiteral("対象別の検証集計TSV"),candidates.at(1));
      for(size_t i=0;i<structured_notes::kVerificationMatrixLabels.size();++i){
        const auto label=structured_notes::kVerificationMatrixLabels[i];
        const auto& value=candidates.at(static_cast<qsizetype>(i)+2);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1区分）").arg(value.count(QChar('\n'))),value);
      }
      for(int i=base;i<candidates.size();++i){
        const auto label=structured_notes::kVerificationRetestLabels[i-base];const auto& value=candidates.at(i);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1行）").arg(value.count(QChar('\n'))),value);
      }
      variations_->show();
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(candidates.size()==base?QStringLiteral("集計を作成しました。次回検証用TSVは出力上限または安全条件により表示していません。Excelは貼り付け先を文字列形式にしてください。"):QStringLiteral("対象・条件の入力値で集計。次回検証用TSVには項目・対象・条件・期待結果だけを転記し、結果・判定・根拠・対応・備考は空欄にします。元記録は別の対応表です。Excelは貼り付け先を文字列形式にしてください。"));return;
    }
    if(task_=="verification-handoff"){
      if(candidates.size()!=1&&candidates.size()!=3){Invalidate();return;}
      variations_->addItem(QStringLiteral("対応事項・転記元の確認"),candidates.at(0));
      if(candidates.size()==3){
        variations_->addItem(QStringLiteral("課題メモ（課題管理表に貼り付け）"),candidates.at(1));
        variations_->addItem(QStringLiteral("課題表Excel用TSV"),candidates.at(2));
        variations_->show();
      }
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("明記された次の対応のみ転記。担当・期限・状態は空欄です。必要な形式をコピーしてください。原文は変更しません。"));return;
    }
    if(task_=="task-scope"){
      if(candidates.size()!=2){Invalidate();return;}
      variations_->addItem(QStringLiteral("指定条件の課題一覧（共有文）"),candidates.at(0));
      variations_->addItem(QStringLiteral("抽出した課題表TSV"),candidates.at(1));variations_->show();
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("入力値の完全一致で抽出しました。元No.を保持し、0行は見出しだけです。Excelは貼り付け先を文字列形式にしてください。"));return;
    }
    if(task_=="task-dependencies"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTaskDependencyLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTaskDependencyLabels[i];
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size())),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("前提条件・循環・保留・後続範囲を元行付きで確認できます。着手・承認・実際の完了は保証しません。ExcelのID列は文字列形式にしてください。"));return;
    }
    if(task_=="task-progress"){
      if(candidates.size()!=2&&candidates.size()!=2+static_cast<int>(structured_notes::kTaskCarryForwardLabels.size())){Invalidate();return;}
      variations_->addItem(QStringLiteral("担当・状態別の件数（共有文）"),candidates.at(0));
      variations_->addItem(QStringLiteral("担当・状態別集計TSV"),candidates.at(1));
      for(int i=2;i<candidates.size();++i){
        const auto label=structured_notes::kTaskCarryForwardLabels[i-2];const auto& value=candidates.at(i);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1行）").arg(value.count(QChar('\n'))),value);
      }
      variations_->show();
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(candidates.size()==2?QStringLiteral("入力行の件数を集計しました。次回引継ぎTSVは出力上限または安全条件により表示していません。原文は変更しません。"):QStringLiteral("状態が完全一致で「完了」「対応済み」の行だけ別保管用へ分け、その他は次回用へ全項目を保持します。実際の完了は推定しません。原文は変更しません。Excelは文字列形式にしてください。"));return;
    }
    if(task_=="task-deadline-extract"){
      if(candidates.size()!=static_cast<int>(structured_notes::kTaskDeadlineLabels.size())){Invalidate();return;}
      for(int i=0;i<candidates.size();++i){
        const auto label=structured_notes::kTaskDeadlineLabels[i];
        const auto count=candidates.at(i).count(QChar('\n'));
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral("（%1行）").arg(count),candidates.at(i));
      }
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("指定された抽出条件と年月日で分類しました。完了表記は別分類、0行は見出しのみ。Excelは貼り付け先を文字列形式にしてください。"));return;
    }
    if(task_=="task-reference-date"){
      if(candidates.size()!=4){Invalidate();return;}
      variations_->addItem(QStringLiteral("基準日別の期限確認（共有文）"),candidates.at(0));
      variations_->addItem(QStringLiteral("全件期限確認TSV"),candidates.at(1));
      variations_->addItem(QStringLiteral("担当別期限集計TSV（%1区分）").arg(candidates.at(2).count(QChar('\n'))),candidates.at(2));
      variations_->addItem(QStringLiteral("担当別優先確認候補TSV（%1行）").arg(candidates.at(3).count(QChar('\n'))),candidates.at(3));variations_->show();
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("明記した基準日から暦日で比較しました。担当別集計と基準日以前・翌日～7日の候補を確認できます。実際の未完了は断定しません。原文は変更しません。Excelは貼り付け先を文字列形式にしてください。"));return;
    }
    if(task_=="verification-compare"||task_=="task-compare"){
      const bool verification=task_=="verification-compare";
      const size_t categories=verification?structured_notes::kVerificationComparisonLabels.size():structured_notes::kTaskComparisonLabels.size();
      const size_t rollups=verification?structured_notes::kVerificationRollupLabels.size():structured_notes::kTaskRollupLabels.size();
      const int base=2+static_cast<int>(categories+rollups);
      const int follow_count=verification?static_cast<int>(structured_notes::kVerificationFollowupTrackingLabels.size()):0;
      if(candidates.size()!=base&&candidates.size()!=base+follow_count){Invalidate();return;}
      variations_->addItem(QStringLiteral("比較結果（変更・片側・重複）"),candidates.at(0));
      variations_->addItem(QStringLiteral("全件比較TSV"),candidates.at(1));
      for(size_t i=0;i<categories;++i){
        const auto label=verification?structured_notes::kVerificationComparisonLabels[i]:structured_notes::kTaskComparisonLabels[i];
        const auto& value=candidates.at(static_cast<qsizetype>(i)+2);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1行）").arg(value.count(QChar('\n'))),value);
      }
      for(size_t i=0;i<rollups;++i){
        const auto label=verification?structured_notes::kVerificationRollupLabels[i]:structured_notes::kTaskRollupLabels[i];
        const auto& value=candidates.at(static_cast<qsizetype>(categories+i)+2);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1区分）").arg(value.count(QChar('\n'))),value);
      }
      for(int i=base;i<candidates.size();++i){
        const auto label=structured_notes::kVerificationFollowupTrackingLabels[i-base];const auto& value=candidates.at(i);
        variations_->addItem(QString::fromUtf8(label.data(),static_cast<qsizetype>(label.size()))+QStringLiteral(" TSV（%1行）").arg(value.count(QChar('\n'))),value);
      }
      variations_->show();
      target_->setReadOnly(true);target_->setPlainText(candidates.front());
      apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(verification?QStringLiteral("完全一致キーのみ比較。項目別変更は重複あり。合否表記ありで結果・根拠が空欄になった組合せを記録漏れ候補として表示し、実際の合否は推定しません。Excel用は文字列形式へ。原文は変更しません。")+(candidates.size()==base?QStringLiteral(" 再確認追跡TSVは出力上限または安全条件により表示していません。"):QStringLiteral(" 再確認追跡では期待結果変更・記録漏れ・重複／片側を区別します。")):QStringLiteral("完全一致キーのみ比較。項目別の変更は重複して含まれます。担当・期限別集計は各側の入力行を分離します。空欄や移動は実際の割当・期限廃止とは断定しません。Excel用は文字列形式へ。原文は変更しません。"));return;
    }
    if(task_=="task-register"||task_=="verification-register"){
      if(candidates.size()!=2&&candidates.size()!=3&&!(task_=="task-register"&&candidates.size()==4)){Invalidate();return;}
      variations_->addItem(QStringLiteral("Excel用TSV"),candidates.at(0));
      variations_->addItem(task_=="verification-register"?QStringLiteral("検証結果報告文"):QStringLiteral("チャット共有文"),candidates.at(1));
      if(candidates.size()>=3)variations_->addItem(task_=="verification-register"?QStringLiteral("再確認候補のみ"):QStringLiteral("担当別・引継ぎ対象"),candidates.at(2));
      if(task_=="task-register"&&candidates.size()==4)variations_->addItem(QStringLiteral("期限日別・引継ぎ対象"),candidates.at(3));
      variations_->show();
      target_->setReadOnly(true);
      target_->setPlainText(candidates.front());
      apply_->setEnabled(false);
      diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("必要な形式を選び、コピーしてください。原文は変更されません。Excelに貼る際は先に対象セルを文字列形式へ。"));
      return;
    }
    if(task_=="draft-date-audit"){
      const QStringList labels={QStringLiteral("チェック概要"),QStringLiteral("日付・曜日の照合一覧"),QStringLiteral("曜日のみ修正した文章")};
      if(candidates.size()!=labels.size()){Invalidate();return;}
      for(int i=0;i<labels.size();++i)variations_->addItem(labels.at(i),candidates.at(i));
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("年を明記した日付のみ照合しました。誤りの箇所を確認し、必要な修正案をコピーしてください。原文は変更しません。"));return;
    }
    if(task_=="draft-version-compare"){
      const QStringList labels={QStringLiteral("比較の概要"),QStringLiteral("変更箇所"),QStringLiteral("全行の対応"),QStringLiteral("文字単位の差分")};
      if(candidates.size()!=labels.size()){Invalidate();return;}
      for(int i=0;i<labels.size();++i)variations_->addItem(labels.at(i),candidates.at(i));
      variations_->show();target_->setReadOnly(true);target_->setPlainText(candidates.front());apply_->setEnabled(false);diff_toggle_->setEnabled(false);
      status_->setText(QStringLiteral("完全一致する文字列から差分を整理しました。原文は変更せず、必要な確認結果をコピーできます。"));return;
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
      if (task_=="request" || task_=="quick-reply") {
        const QStringList tones={QStringLiteral("標準"),QStringLiteral("やわらかめ"),task_=="quick-reply"?QStringLiteral("簡潔"):QStringLiteral("より丁寧")};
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
    if (ReportOnly(task_) || job_ || microphone_.recording() || !Matches() ||
        !ValidResult(replacement)||!CheckPrivacy())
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
    if (job_ || !isActiveWindow() || !isVisible()||!CheckPrivacy()) return;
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
    if(!CheckPrivacy())return;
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

  std::function<bool()> allowed_;
  const Addon writer_ = InstalledAddon(false);
  const Addon speech_ = InstalledAddon(true);
  QPlainTextEdit* source_ = nullptr;
  QPlainTextEdit* target_ = nullptr;
  QWidget* reply_panel_=nullptr;
  QWidget* memo_actions_=nullptr;
  QComboBox* reply_template_=nullptr;
  QPushButton* reply_fill_=nullptr;
  QPushButton* template_view_=nullptr;
  QPushButton* paired_input_=nullptr;
  QPlainTextEdit* template_preview_=nullptr;
  QPushButton *memo_clear_empty_=nullptr,*memo_append_=nullptr;
  QPushButton* memo_import_table_=nullptr;
  QWidget* ollama_panel_=nullptr;
  QComboBox* ollama_models_=nullptr;
  QComboBox* ollama_preset_=nullptr;
  QLabel* ollama_preset_info_=nullptr;
  QPlainTextEdit* protected_names_=nullptr;
  QWidget* protected_picker_=nullptr;
  QPushButton* protected_selected_=nullptr;
  QPushButton* protected_quoted_=nullptr;
  QLabel* protected_edit_status_=nullptr;
  QPushButton* ollama_discover_=nullptr;
  bool discovering_=false;
  QWidget* glossary_ = nullptr;
  QPlainTextEdit* glossary_rules_ = nullptr;
  QCheckBox* glossary_hold_=nullptr;
  QComboBox* action_ = nullptr;
  QStringList task_pins_;
  QWidget* task_pin_panel_=nullptr;
  QPushButton* task_pin_toggle_=nullptr;
  std::array<QPushButton*,kTaskPinLimit> task_pin_buttons_{};
  QWidget* task_search_panel_=nullptr;
  QLineEdit* task_search_query_=nullptr;
  QComboBox* task_search_group_=nullptr;
  QListWidget* task_search_list_=nullptr;
  QLabel* task_search_status_=nullptr;
  QPushButton* task_search_toggle_=nullptr,*task_search_select_=nullptr,*task_search_pin_=nullptr;

  QComboBox* variations_ = nullptr;
  QPushButton *report_bundle_toggle_=nullptr;
  QWidget* report_bundle_panel_=nullptr;
  QListWidget* report_bundle_list_=nullptr;
  QPushButton* cancel_ = nullptr;
  QPushButton* preview_ = nullptr;
  QPushButton* apply_ = nullptr;
  QPushButton* copy_ = nullptr;
  QPushButton* undo_ = nullptr;
  QPushButton *hold_current_=nullptr,*hold_swap_=nullptr,*hold_show_=nullptr,*hold_clear_=nullptr;
  QPlainTextEdit* held_preview_=nullptr;
  std::optional<HeldCandidate> held_;
  QPushButton* diff_toggle_ = nullptr;
  QPushButton* diff_context_ = nullptr;
  QLabel* diff_summary_ = nullptr;
  QTextEdit* diff_view_ = nullptr;
  QWidget* selective_ = nullptr;
  QLabel* review_hint_ = nullptr;
  QTableWidget* review_table_ = nullptr;
  QPushButton *review_all_ = nullptr, *review_none_ = nullptr, *review_apply_ = nullptr;
  std::optional<DraftSelectionPlan> review_plan_;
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

void ShowRekeyAssistant(QWidget* parent,std::function<bool()> allowed) {
  if(!allowed||!allowed())return;
  assist::DraftDialog dialog(parent,std::move(allowed));
  dialog.exec();
}
}  // namespace mozc::gui
