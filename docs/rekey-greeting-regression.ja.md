# Rekey 読み補正: 明示的な Space の単独回帰試験

0.5.4 (source e05ee5af, production dictionary verified from delivered MSI)
の全読み「よおしくおねがいします」について、入力例は新規の合成打鍵
`yoosikuonegaisimasu` / `yooshikuonegaishimasu`。通常の第1文節「夜」、
全文「夜惜しくお願いします」に対し、既存の「Rekey 読み補正」
「よろしくお願いします」は第2候補。候補生成、文節化、学習を変えず、
最強かつ「もしかして」が有効な通常欄の明示的な無修飾 Space にだけ
この既存の全文候補を先頭に移す。新規学習と自動確定は禁止。

合成セッションの手順:

1. `src` から `bazel build --config oss_linux --config release_build --jobs=1 //session:rekey_session_probe`
   (Windows は `--config oss_windows`)。Linuxでは**隔離試験ツリーだけ**
   `src/rewriter/rewriter.cc` の Rekey 3登録条件を Linux 向けに置き換える。
   ビルド時同梱 sample は試験で使わない。試験は
   `--probe_dataset=/path/to/verified-data` で明示した配布版辞書のみ。
   0.5.4 の復元辞書 SHA-256 は
   `dc5bc638ea9f275c2065235060e0d2e2b51331e88ba3c7842b558ab86a7be2e7`。
   辞書・MSI・ユーザーデータは試験ソースに含めない。
2. `rekey_session_probe --probe_greeting --probe_mode=max --probe_dataset=…`。
   `--probe_greeting_live` で成立済みの通常ライブ変換でも反復する。
   空の一時プロファイルを使用し、ホストアプリには接続しない。
   Space なし Enter は、生読みまたは以前のライブ表示を確定する。
   1回目の Space はアプリに結果を返さず、候補ウィンドウの第1行とフォーカスが
   「よろしくお願いします」、未確定範囲は全文1つ。次の Enter で全文を一度だけ
   確定する。2回目の Space と Enter では元の候補も選択、確定できる。
3. 強、標準、弱、OFF、private、シークレット、独立つづり補正 OFF、コード用に
   `strong/standard/weak/off/private/incognito/spelling_off/code` で反復。
   正しい読みや一部だけ入力した場合、前置き付き別の文、引用、すでに確定した
   接尾部分、Space 時に保護欄へ移った場合は、新しい順位変更をしない。
   ライブ変換で保護コンテキストが後から付いた既存セッションの通常の
   候補移動動作はテストで改修前後を比較し、本変更では変えない。
4. `--probe_greeting_history` は別の一時プロファイルで学習を有効にし、
   該当補正だけを一度確定してから「強」へ下げる。元の「夜」が第1候補の
   ままであることを確認。候補に元から付いた NO_LEARNING の二つのビットは保持。
5. ベースライン/候補の同条件のログは `final-{baseline,candidate}-{normal,live}-{mode}.tsv`
   の名前で保存し、そのディレクトリで `python /path/to/tools/rekey/verify_greeting_replay.py`。
   最強の対象以外は完全一致すること、最強の全文表示・可視第1行・Space非確定・
   確定時の全文結果・元候補復帰を検査する。

Windows TSF 実機アプリのキー配送、実際の描画、ローカルZenz推論の保留/表示中は
このLinux試験の対象外。Zenzの既存処理が先に戻るコード経路を保持しており、
実機で通常ライブとZenz表示中を区別して別途確認する。
