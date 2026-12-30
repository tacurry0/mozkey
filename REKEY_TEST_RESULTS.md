# Rekey テスト結果

## 基準コミット 295256b5

2026-12-14、隔離Linux作業環境。Windows機能・変換UI・入力性能の代替証拠ではない。

| テスト | コマンド | 結果 |
| --- | --- | --- |
| リリース関連Pythonテスト | `python3 -B -m unittest discover -s tools/release/tests -v` | 21件合格 |
| Rekeyソース識別子 | `python3 -B -m unittest discover -s tools/rekey -p test_identity.py -v` | 5件合格 |
| バージョンの検証 | `cd src && python3 -B -m unittest build_tools.mozc_version_mozkey_test` | 3件合格 |
| Zenz同梱ファイルのSHA照合 | `python3 tools/zenz_runtime/runtime_lock.py check` | 合格 |
| オフライン・シンボル静的検査 | `python3 tools/check_no_network_symbols.py` | 合格 |

「検査を追加」「試行したが環境起因で停止」「テスト実行して合格」を分ける。変換・速度測定では基準と候補で同じ入力、設定、モデル、端末にし、測れない値は記載しない。

## 2026-12-15 追加辞書の回帰確認

- C++20 単体で 246 件の完全一致検索、既存 ID、候補順位、学習の上限・取消・バックアップを検査。
- Rekey の Python テスト 27 件、リリース検査 21 件、オフラインのソース検査は合格。
- Windows の全体ビルド、候補 UI、実機の変換品質、MSI の上書き更新・共存・削除は未検証。
