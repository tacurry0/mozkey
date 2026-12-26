# Rekey 文章アシスタント（開発版 / Windows 11 x64）

## できることと境界

設定から必要な時だけ開く、使い捨ての下書きです。「候補を作る」(Ctrl+Enter) → 原文と候補を比較 → 候補を必要に応じ編集 →「下書きに反映」。範囲選択時は選択した部分だけ、未選択時は下書き全体が対象。反映は一つの編集操作で、直後の「元に戻す」または下書きの Ctrl+Z で戻せます。元のアプリには自動で書き戻しません。必要な文章を自分でコピーしてください。OSのクリップボード履歴・同期等は別管理です。機密情報は入力しないでください。

* 標準版はオフラインの**ルール**処理。限定した表記修正、短い依頼の敬語候補3通り、重複表現の短縮、句点ごとの箇条書き、決定・依頼文の原文抜粋です。該当しなければ候補なし。汎用AIではありません。
* 追加パックは下記の固定実行ファイル・モデルを用意した場合のみ。文章は誤字、文法、添削、丁寧語、敬語、メール、カジュアル、簡潔化、要約、拡張、続き、箇条書き、翻訳（日・英・台湾華語・韓）。小型モデルは誤訳・意味変更・作り話を起こし得るため**実験版**。文字種の検査は訳の正しさや繁体字の保証ではありません。
* 音声は「録音開始」またはダイアログ内 Ctrl+Shift+R でのみ開始。録音中の表示、同操作で停止、最長30秒、0.5秒未満・無音・明らかな無発話は拒否。停止後、日本語を認識し、末尾の句点が無ければ補い、編集可能な候補として表示。反映時は元のカーソルに挿入し、既存選択を上書きしません。中止・非表示・ウィンドウ非アクティブ時は録音を破棄。常駐録音・ショートカット監視なし。
* 直接のTSF文書取得、直前の自己確定範囲への自動再入力は**未実装**。フォーカスが移った別アプリの文章を置換するフォールバックはありません。TSFで実装する際は同じ文書・編集世代・範囲・自己確定の一致、私用欄の拒否、書込直前の編集セッション内再照合・取り消しが前提です。通常のIME変換・Zenzの採用判定や保存形式には触れません。

## 実装上の保護

下書きは通常入力スレッドで処理しません。編集時は選択の両端・文書リビジョン・対象文字列・画面のアクティブ状態を再照合。カーソル、対象文、選択、処理種別、画面が変われば結果・処理を破棄します。4,096 UTF-8 バイト超、数値、典型的なメール・パス・URL・コマンド・鍵らしい入力、制御文字等は対象外。人名・登録語やすべての機密は検出できません。下書きへの入力は明示操作のみ。アプリ内既存文書の走査、クリップボードの自動読取、ネットワーク送信、入力・音声のファイル保存、履歴への自動追加なし。メモリのゼロ化保証やOSのダンプ・ページングの禁止までは行いません。

追加パックは Windows の固定ドライブ上の標準 Program Files 系直下の Rekey/Assist 専用です。親フォルダ・対象の再解析ポイントを拒否し、管理者が配置した実行ファイルの SHA256 と内蔵のモデル SHA256 を処理ごとに別スレッドで照合。実行ファイルと隣のハッシュを同時に書き換えられる場合は保護にならないため、**一般ユーザーの書き込みを許可しない**こと。署名による発行元確認の代替ではありません。モデル・実行ファイルを任意パスから選ぶ機能はありません。

一度に1要求。子プロセスごとにモデルをロードし終了で解放。入力をコマンドライン・一時ファイルにせず、一方向ずつの標準入出力パイプで受け渡します。外部APIやローカルHTTPサーバーは使用しません。シェルを経由せず、モデル出力は実行せずプレーンテキストのみ。診断出力を破棄。入力の書き換え・中止時は子プロセスを停止。検証を含め90秒を目安に打ち切り、失敗時は下書きに変更なし。文章はプロンプト1,536トークン・生成512トークンを上限とし、上限打ち切り出力は使いません。音声は Windows WinMM のメモリ上の PCM 16 kHz mono 16 bit のみ。

## 採用候補と再現条件

基本MSIへの追加モデル・ライブラリの同梱はありません。製品からの自動取得なし。開発者が下記の**ソースとモデルのみ**を、信頼できる経路で別途入手します。

|用途|固定版と検証元|判断|
|---|---|---|
|日本語変換|既存の [Zenz ランタイムの固定情報](../src/zenz_runtime/llama_runtime.lock.json)|読み救済の既存経路を維持。一般指示・音声認識には転用しない。|
|文章・翻訳|[llama.cpp b6000](https://codeload.github.com/ggml-org/llama.cpp/tar.gz/refs/tags/b6000)（MIT）、[Qwen3-4B-GGUF](https://huggingface.co/Qwen/Qwen3-4B-GGUF/tree/bc640142c66e1fdd12af0bd68f40445458f3869b) の Qwen3-4B-Q4_K_M.gguf（Apache-2.0、2,497,280,256 B）|CPU 3スレッド、思考モードなし、greedy。日本語の例で前候補の誤訳が減ったが、実験版。|
|日本語認識|[whisper.cpp v1.7.6](https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/refs/tags/v1.7.6)（MIT）、[multilingual small Q5_1](https://huggingface.co/ggerganov/whisper.cpp/tree/5359861c739e955e79d9a303bcbc70fb988958b1) の ggml-small-q5_1.bin（190,085,487 B）|[Whisper本体・重み](https://github.com/openai/whisper#license)はMIT。CPU 3スレッド。量子化済み専用音声モデル。|
|他方式|[ONNX Runtime 実行プロバイダー](https://onnxruntime.ai/docs/execution-providers/)、GPU対応実装|最初はCPUに限定。追加DLL・ドライバ・GPUメモリ・別形式のモデル検証が必要なため、速度比較・Windows実装とも未実施。|

モデルは [check_workers.py](../tools/rekey/assist/check_workers.py) と [local_job.cc](../src/gui/rekey_assist/local_job.cc)、アーカイブは [CMakeLists.txt](../tools/rekey/assist/CMakeLists.txt) の SHA256 を参照。不一致時は再取得元を調査し、単に値を更新して通さないこと。個人開発用のローカル構築のみ。両ランタイムの LICENSE はステージに配置。パックを他者へ配布する前に、正確な重み・変換物を含め、MIT表示、Apache-2.0本文・該当するNOTICEと変更明示、同梱部品のライセンス・署名・配布権を別途レビューしてください。**このパックを公開しないこと。**

Windowsの隔離した開発VMで、VS 2022 C++ x64 開発ツール、Windows SDK、CMake 3.24以上、Python 3.11以上、AVX2/F16C/FMA対応CPUを用意。通常権限、リポジトリのルートで実行。新しい出力フォルダを指定。片方だけの場合は不要な引数の行を省略してください。

```powershell
python -B tools/rekey/assist/prepare_addon.py `
  --writer C:\inputs\llama.tgz C:\inputs\Qwen3-4B-Q4_K_M.gguf `
  --speech C:\inputs\whisper.tgz C:\inputs\ggml-small-q5_1.bin `
  --output C:\scratch\rekey-pack-trial
```

ダウンロード、インストール、常駐設定はしません。出力の Assist フォルダが検証対象です。合成入力でスモークテスト（音声は不正入力・無音の拒否のみ）と既存のPE通信検査を実施し、失敗したら利用しないこと。モデル・署名を管理者が確認した隔離VMでのみ、既存の保護された Rekey フォルダに Assist を**新規にコピー**して検証。権限継承・所有者・一般ユーザーに書き込み権限がないことを確認し、他のインストールや個人PCには適用しないこと。MSI管理外のためアンインストール前には追加分のみを別途撤去。クリーンな状態では標準処理だけが表示されます。

## 検証記録（2026-12-14、合成文のみ）

Debian 13 x86-64、共有クラウド AMD EPYC 9V74 表示、RAM 約9.7 GiB、GCC、CMake 3.31.6、Qt 6.8.2、CPU 3スレッド。各入力1回、モデルを毎回別プロセスでロードした壁時計。OSキャッシュは混在し、測定中も他のビルドが走っています。p95は最近順位法。Qt側の毎回のハッシュ検証時間は含めません。通常IME応答時間や実機の速度ではありません。

|実行|件数|中央値 ms|p95 / 最大 ms|観察|
|---|---:|---:|---:|---|
|[Qwen2.5-1.5B Q4_K_M](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF) 試作|16|1,898.7|3,498.7|翌日午後三時を明後日一時半と誤訳、韓国語に日本語が混在。不採用。|
|Qwen3-4B Q4_K_M|16|7,380.1|25,320.4|同じ入力集、プロンプトも変更。4翻訳の会議時刻は一致。活用誤りに過去形でなく現在形を提案、要約で変更の経緯を省略する等の限界。|
|Whisper base 試作|3|23,054.8|23,960.3|「資料の確認を」を「資料の確認の」と誤認。|
|Whisper small Q5_1|3|12,380.7|26,575.6|上記の誤りは解消。3件とも三→3と末尾句点を正規化すると一致。|

別途、上記の最終構成で各1プロセスずつ Linux の `getrusage(RUSAGE_CHILDREN)` を計測。文章（proof）は経過19.10秒、CPU 28.78秒 user + 3.30秒 system、最大RSS 4,173,848 KiB。合成声（会議）は経過29.67秒、CPU 49.56秒 user + 0.61秒 system、最大RSS 491,620 KiB。並列処理のためCPU秒は経過時間を超えます。別ランのため表の最大値には含めていません。

Nが少なく、モデル間で負荷が異なるため、速度優位・精度保証はできません。文章例「ご対応ありがとうござます。」→「ご対応ありがとうございます。」、台湾華語例「明日的會議是下午三點開始的。」。音声は pyopenjtalk-plus 0.4.1.post10、HTS Voice Mei（MMDAgent Project Team、名古屋工業大学、CC BY 3.0）の合成声を48→16 kHzに変換したもの。音声・モデルは収録していません。実話者・ノイズ・方言・長文、多言語の自然さ・固有名詞は未検証です。

Linux側の再現方法（依存物はローカルに準備済みとする）：

```bash
# リポジトリ直下。出力は別ディレクトリ。A は絶対パス。
A="$PWD/../rekey-experiment"
D=tools/rekey/assist
for pair in writer:llama speech:whisper; do
  kind=${pair%:*}
  cmake -S "$D" -B "$A/$kind" -DCMAKE_BUILD_TYPE=Release -DBACKEND="$kind" -DARCHIVE="$A/${pair#*:}.tgz"
  cmake --build "$A/$kind" --target "rekey-$kind" -j2
done
# 固定モデルを A 直下に q3.gguf、ggml-small-q5_1.bin として配置。
# --synthesize には事前導入した上記の音声ライブラリ・ローカル辞書が必要。
P="$PWD/$D/check_workers.py"
(cd "$A" && python -B "$P" --writer writer/rekey-writer --speech speech/rekey-speech --synthesize)
python -B -m unittest discover -s tools/rekey -p test_assist.py -v
G=src/gui/rekey_assist
g++ -std=c++20 -funsigned-char -fPIC -Isrc $(pkg-config --cflags Qt6Core gtest_main) "$G"/{draft,draft_test}.cc -o "$A/draft_test" $(pkg-config --libs Qt6Core gtest_main)
"$A/draft_test"
g++ -std=c++20 -funsigned-char -fPIC -Isrc $(pkg-config --cflags Qt6Widgets) "$G"/{assistant_dialog,draft,local_job,microphone}.cc "$D/qt_test.cc" -o "$A/ui" $(pkg-config --libs Qt6Widgets)
(cd "$A" && QT_QPA_PLATFORM=offscreen ./ui)
```

Qt単体画面で、未導入時の非表示、選択範囲だけの反映・取り消し、画面移動・選択や編集による破棄を確認。Linuxの疑似倍率は100/125/150/200%、ダークはテスト用パレットで、実WindowsのDPIやOSテーマではありません。Windows本体のビルド・マイク権限・実録音・TSF連携・負荷時の打鍵・ネットワークトレース・ACL・更新時の残存確認が別途必要です。

### 検証記録からチェックシート・報告文（次版候補）

文章アシスタントの「ラベル付き検証記録→チェックシート・報告」では、検証項目：から開始する入力ブロックを元順のまま連番付きTSVと報告文に整形します。対象、検証条件、期待結果、実際の結果、判定、根拠、次の対応、備考は任意で省略時は空欄のまま。入力した合格/OK、不合格/NG、未実施、要確認、保留、判定未記入の件数を区別し、期待結果の未記入および判定ありでも実際の結果・根拠が未記入の件数を明示します。重複項目名は別行として維持、同一ブロック内の重複ラベル・未知ラベル・空欄ラベル・未知判定・数式に見えるセルは拒否。原文は変更せず、結果は読み取り専用で明示コピーのみ。通信、推測による合否・実施結果の補完は行いません。Excelに貼る際は対象セルを文字列形式にしてください。
