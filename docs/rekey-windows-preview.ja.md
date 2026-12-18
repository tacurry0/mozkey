# Rekey 0.5.7 開発候補｜Windows x64

**未署名・隔離した検証用 VM 専用。常用機には入れないでください。** これは配布承認、v1.0 のリリース、署名済みの Mozkey ではありません。現在の v0.1 はユーザー実機で日本語入力と Mozkey との共存が確認されています。以下は新しい候補の確認手順で、旧版を再確認いただく依頼ではありません。

## この候補の変更点

- 0.5.7 では「確認してくたさい」のように、辞書で裏付けた動作の「してくたさい」だけを未確定の段階で「してください」に直せるようにします。「きのうのせっていをかくにんしてくたさい」のような長い入力では、通常変換が選んだ「機能の設定を」と動作を変えず、語尾だけを直します。他の濁点、予測欄、保護欄への適用は広げません。合成読み19例で確認済み。Windowsの入力経路は専用ゲートで追加試験し、実アプリは別途確認します。
- 「AI補正：最強」「もしかして」変換、ライブ変換がすべて有効な場合に限り、辞書で十分な裏付けを得た一部の読み誤りを、Space の前の未確定表示で補正します。入力だけでは確定しません。表示中に物理 Enter を押した場合のみ補正を確定し、通常変換や取り消しは引き続き使えます。確定済みの文書は書き換えず、設定値や初期値も変更しません。
- 合成入力の Linux 検査では「よおしくおねがいします」→「よろしくお願いします」「こにちは」→「こんにちは」などを確認しました。「yろしく」や、英単語を日本語モードで入力した場合の一般的な自動復元は対象外です。候補の絞り込みや検査条件は [読み補正プレビューの検証記録](rekey-live-reading-preview-qa.ja.md) を参照。Windows の TSF、実アプリおよび実際の Zenz モデルとの動作は未確認です。 前面の通常欄だと Windows が明示できない場合には追加補正を行わず、一般的なアプリが条件を満たすかは別途検証が必要です。
- 表示版は 0.5.7、MSI の技術版は 102.5.7、主要プログラムのファイル版は 102.5.7.0 になる設定です。製品系列・TSF・サービス・設定の保存先を変更しません。この文書だけではビルドや配布の完了を示しません。
- 0.5.5 から引き続き、最強かつ「もしかして」が有効な通常欄で、全文「よおしくおねがいします」に Space を押したときだけ、既存の読み補正候補「よろしくお願いします」を先頭にします。Space では確定せず、元の候補も残します。確定済みの文章、他の読み、候補生成や学習を変更しません。[合成入力による検査](rekey-greeting-regression.ja.md)と Windows 実入力は別の確認です。
- AI 補正を標準・強・最強にしても「もしかして」変換がオフなら読み補正候補は出ません。設定画面で停止の理由と設定場所が分かり、最強では候補を選んで確定する手順も確認できます。既存設定を自動変更しません。
- 最強の明示変換で「再接続ができきました」等を読み補正の候補に追加します。通常候補はそのまま、選んだ場合だけ補正し、対象は辞書で裏付けた動作名詞＋がと丁寧な可能表現内の1かな重複です。配布版の日次辞書を利用した Linux 合成検査を行いました。Windows 実入力は別確認です。
- 読み補正・定型文・専門語・設定画面の変更は同じコミットの変更履歴とテスト記録を参照。外部サービスによる文章・音声の送信や自動更新は導入しません。
- MSI の製品系列、アップグレード範囲、ファイル版、必要なライセンス、インストール後のサービス・COM・TSF・外向き通信遮断規則を検査するコードを追加。テストの追加だけでは動作確認済みにはなりません。
- 製品の自動通信は不要。更新情報は必要時に利用者が [Releases](https://github.com/tacurry0/mozkey/releases) を開いて確認します。Actions の一時成果物はリリースではありません。

## 成果物の確認と導入

1. [Windows draft](https://github.com/tacurry0/mozkey/actions/workflows/rekey-windows-draft.yml) の対象 SHA の実行を選び、`baseline` と `lifecycle` 全 9 経路の結果を別々に確認。成果物は後続検査のため先に保存されるので、ダウンロード可能でも検査合格とは限りません。失敗・中断・比較資産の失効時に配布を進めないでください。設定画面の保存・再表示と TSF の対話確認は [別手順](rekey-windows-settings-smoke-053.ja.md) です。
2. 破棄可能な Windows 11 x64 VM でスナップショットを取得し、日本語の入力環境を用意。Microsoft IME など代替入力手段を残し、実データを持ち込まないでください。検証用のユーザー辞書、設定、学習、表示、Zenz、定型文を記録。プロファイルは通常 `%USERPROFILE%\AppData\LocalLow\Rekey`（FOLDERID_LocalAppDataLow）。更新前にアプリを終了し、VM 全体のスナップショットとプロファイルの別コピーを保存します。
3. `rekey-draft-vm-only-x64-<run id>` を展開。一般権限の PowerShell で対象フォルダーから次を実行。これは読み取り専用で、インストールも再起動もしません。ハッシュは破損検出用で、署名の代わりにはなりません。同じ ZIP の情報だけで作者の真正性を判定せず、公式リポジトリの実行元・コミット・Actions の成果物ダイジェストも照合してください。

```powershell
$ErrorActionPreference = 'Stop'
$msi = @(Get-ChildItem -File -Filter 'Rekey-DRAFT-VM-only-x64-*.msi')
if ($msi.Count -ne 1) { throw 'Unexpected MSI count' }
$line = (Get-Content -LiteralPath ./SHA256SUMS.txt -Raw).Trim()
$actual = (Get-FileHash -LiteralPath $msi[0].FullName -Algorithm SHA256).Hash
if ($line -ine "$actual *$($msi[0].Name)") { throw 'SHA256 mismatch' }
Get-Content ./BUILD.txt
Get-AuthenticodeSignature -LiteralPath $msi[0].FullName | Select-Object Status
```

4. 新規導入は未導入 VM で MSI を対話実行。上書きは **旧版を先に削除せず**、旧版入り VM の複製に同じ MSI を対話実行。管理者権限と確認が必要。インストール先は通常 `%ProgramFiles(x86)%\Rekey`。未署名のためポリシーが拒否する場合は中止し、保護を解除しないでください。再起動要求時は VM を再起動します。
5. Win+Space で切り替え、通常・ライブ変換、確定と取り消し、辞書、キー設定、表示、学習、Zenz、定型文を更新前後で比較。Mozkey も同様に入力確認。メモ帳、Chrome、Edge、Word、Outlook、Excel、VS Code、パスワード欄と長時間利用は別の実機・対話確認が必要です。
6. 別々の複製で「設定 → アプリ → インストールされているアプリ」から Rekey のみ、または Mozkey のみを削除し、必要時に再起動。もう一方の起動・入力・辞書・候補・遮断規則を確認後、再インストールを確認。失敗時は VM 全体を復元し、旧 MSI の強制ダウングレードや手作業のレジストリ削除はしません。

## 既知の制約と検査対象

- `windows-2025` は Windows Server のホストランナーです。Windows 11 の実アプリ、実入力、再起動後、DPI、実際のモデルの速度・精度、ネットワーク実測、障害注入によるトランザクションのロールバックを代替しません。3010 は再起動要求です。再起動前の検査が通っても、再起動後の確認は別です。
- `Clean` は新規・削除・即時再導入・再削除。`Upgrade` は初期ドラフト相当、`UpgradeFrom051`、`UpgradeFrom052`、`UpgradeFrom053`、`UpgradeFrom054`、`UpgradeFrom055` は配布した版の実物をそれぞれ更新し、旧版 MSI の再適用が新しい版の検出によって拒否されることを検査します。0.5.2、0.5.3、0.5.4、0.5.5 からの試験には「最強」と「もしかして」変換オフを明示した合成設定を使います。`RemoveRekey` と `RemoveMozkey` は導入順と削除順を入れ替えます。データ保持の判定は辞書・設定のバイト保持に限り、学習 DB、アプリ別設定、設定画面の保存・再表示の確認ではありません。
- 比較用の旧 Rekey は [初期ドラフト成功時](https://github.com/tacurry0/mozkey/actions/runs/46383430666) と同じソース `8a4cbb3d` の [別の x64 ジョブ](https://github.com/tacurry0/mozkey/actions/runs/46383430527/job/141728781740)。初期ドラフト自体の一時成果物は取得できず、ユーザーの実際の MSI とバイト単位の一致は未確認です。比較用 Mozkey は [06eeacc1 の x64 版](https://github.com/tacurry0/mozkey/actions/runs/46375074180)。いずれも検証専用で再配布・推奨しません。取得元、版、サイズ、ZIP と MSI の SHA-256 は `tools/rekey/installer_history.json` に固定しています。比較資産が期限切れなら、別の「最新版」を自動代用せず、出所の分かる同一ハッシュの保管物を用意するか、別の比較として記録します。
- 初期ドラフト相当と Mozkey の両 MSI の実物をオフラインで読み、どちらも技術版 101.1.0、主要 8 ファイルの版は 101.1.0.0、各 28 件の Component GUID の共通要素は 0 件と確認。UpgradeCode、サービス名、ディレクトリ、Run / SysProcs の名前は異なります。これは候補の検査結果ではありません。
- [0.5.1 の実物](https://github.com/tacurry0/mozkey/actions/runs/49473172299) は技術版 102.5.1。旧候補の SHA-256 と製品コードを固定し、候補版には異なる製品コードとより大きな版番号を要求します。0.5.1 の一時成果物は 2026-12-22 16:04（日本時間）に失効予定です。失効後の同一ハッシュの比較元がなければ更新試験は保留し、別ビルドで代用しません。
- [配布した 0.5.2 の実物](https://github.com/tacurry0/mozkey/actions/runs/49709775081) は技術版 102.5.2。上書き試験では実物の MSI（114,987,008 バイト、SHA-256 `b843aa6de4f4b98afdb976e3a90a0591614553a28d550fdd0d432846c19f16c5`）だけを使います。0.5.2 の一時成果物は 2026-12-23 13:41（日本時間）に失効予定です。新しい版は旧版を先に削除せずに試験し、同一版を再ビルドした MSI は更新用に扱いません。

- [配布した 0.5.3 の実物](https://github.com/tacurry0/mozkey/actions/runs/49722973009) は技術版 102.5.3。上書き試験の比較元は 115,011,584 バイト、SHA-256 `a3d75eb8ea16bcb4057af7422f8155e12c23f85b3521f023f1b29cb2f2c94b7e` の MSI のみです。一時成果物は 2026-12-23 14:55（日本時間）に失効予定です。検証済みと称する前に、すべての比較元が取得可能であることを確認してください。

- [配布した 0.5.4 の実物](https://github.com/tacurry0/mozkey/actions/runs/49736373173) は技術版 102.5.4。比較元は 114,974,720 バイト、SHA-256 `9b475d5b90ab6b865c8a61c426fd69a0efd07c901708b75247855a5890cc31ba` の MSI に固定しています。元 ZIP は 114,998,088 バイト、SHA-256 `04192093ad1c544fb8d6ddde3e11a1014c76da2bc4416a1389cb0f01c927efc3`。一時成果物は 2026-12-23 16:34（日本時間）に失効予定です。

- [配布した 0.5.5 の実物](https://github.com/tacurry0/mozkey/actions/runs/49756784413) は技術版 102.5.5。比較元は 114,991,104 バイト、SHA-256 `5ffcfdad2cd74da9e32baf4777c90050a8df40ffe7fe953904bbdc4dc2a87473` の MSI。元 ZIP は 115,015,433 バイト、SHA-256 `84e4fc136baa966a0e080dee9fcf28f9dae626f1bfa939bffb2fff3e0cf7611e`。一時成果物は 2026-12-23 19:24（日本時間）に失効予定です。他の版の失効も含め、同じハッシュの比較元がない場合は試験を保留します。

## ビルド用辞書の取得が停止した場合

`Prepare daily dictionary` は、日付を固定した日本語版 Wikipedia の索引をビルド時だけ取得します。Wikimedia が応答しない場合は [Wikimedia 掲載の Your.org ミラー](https://meta.wikimedia.org/wiki/Mirroring_Wikimedia_project_XML_dumps) と [同じ SHA-256・容量を固定する FreeBSD ports の配布キャッシュ](https://cgit.freebsd.org/ports/commit/?id=19cbb11ea49150c9c2394566efd127beec65ca0b) を順に試します。取得元に関係なく `tools/dictionary/locks/daily_sources.json` のサイズと SHA-256 に一致した場合のみ採用し、不一致はビルド停止です。最新版、別日の索引、`sample` 辞書では代用しません。すでに検証済みの同一ファイルが手元にあれば、`dist/dictionary/locked-sources/` に元のファイル名で配置すると同じ照合を行って再利用します。インストール後の入力・変換にネット通信は追加されません。

## 同梱モデル・ライセンス

ローカル読み評価用は Zenz v3.2 small Q5_K_M と Windows x64 のパッチ済み llama.cpp。対象リビジョンとハッシュは `llama_runtime.lock.json` を参照。別の大規模言語モデル、翻訳・音声モデルはこの MSI に追加していません。ライセンスは `LICENSE` と `THIRD_PARTY_NOTICES.md`、導入先の `licenses`（モデル通知・Apache-2.0・llama.cpp MIT 等）、`documents`（クレジット・辞書通知・SudachiDict）を参照。
