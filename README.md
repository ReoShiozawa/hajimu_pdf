# hajimu_pdf

PDF reports for Hajimu · [v0.3.0](https://github.com/ReoShiozawa/hajimu_pdf/releases/tag/v0.3.0) · [API](#api) · [技術資料](docs/usage.md) · [変更履歴](CHANGELOG.md)

文字列配列をA4のPDFにします。帳票では表題とページ番号が各ページに入り、長い行は描画幅で折り返されます。

## 導入

[はじむ](https://github.com/ReoShiozawa/hajimu) v1.5.2 と最新の署名付き公式レジストリで確認しています。対象は macOS arm64、Ubuntu 24.04 x64、Windows x64 です。

```sh
# 新しいディレクトリでのみ初期化
hajimu pkg init
hajimu pkg add hajimu_pdf
hajimu pkg audit
```

既存プロジェクトは初期化せず、更新時は `hajimu pkg update hajimu_pdf` を実行します。名前が見つからない場合は[公式一覧の更新と実行環境の準備](https://github.com/ReoShiozawa/hajimu/blob/main/docs/PACKAGE_MANAGEMENT_V2.md)を確認してください。

| macOS | Ubuntu 24.04 | Windows・MSYS2 UCRT64 |
|---|---|---|
| `brew install cairo` | `apt install libcairo2-dev fonts-noto-cjk poppler-utils` | `pacman -S --needed mingw-w64-ucrt-x86_64-cairo` |

ソースビルド用の開発ファイルも含みます。WindowsではUCRT64のbinをPATHに含めてください。

## 最初のプログラム

report.pdf を開いて日本語の表示を確認します。日本語が四角になる場合は対応フォントを導入してください。

[examples/quickstart.jp](examples/quickstart.jp) をプロジェクト直下で `hajimu quickstart.jp` として実行します。

```jp
取り込む "hajimu_pdf" として P
変数 lines = ["りんご  300円","みかん  200円","合計  500円"]
表示(P["帳票"]("report.pdf","購入明細",lines))
```

出力例：

```text
真
```

## API

v0.3.0: [画像と表の帳票 / Reports with PNG and tables](docs/usage.md#rich_report)

日本語名と英語名は同じ関数です。引数の順序も共通です。

| 日本語 | 英語と引数 |
|---|---|
| `作成` | `write(path, lines)` |
| `帳票` | `report(path, title, lines)` |
| `複合帳票` | `rich_report(path, title, blocks)` |
| [配置帳票](docs/usage.md#layout_report) | `layout_report(path, title, options, blocks)` |
| `エラー` | `last_error()` |

失敗時は次の操作の前に `P["エラー"]()` を確認してください。通常の戻り値が偽、空配列、0の場合と区別できます。制限とデータ形式は[技術資料](docs/usage.md)を参照してください。

## 開発とテスト

C++17、make、Python 3を使います。リポジトリ直下で実行してください。 pkg-configも必要です。

```sh
make
python3 stress.py pdf /path/to/nihongo
```

修正PRには、変更前に失敗して変更後に成功する最小の例を添えてください。[不具合報告](https://github.com/ReoShiozawa/hajimu_pdf/issues/new)にはOS、はじむとパッケージの版、期待結果、実際の出力を記載し、認証情報や個人データは除いてください。

## ライセンス
[MIT License](LICENSE) © 2026 Reo Shiozawa。
[第三者の権利表示と再配布条件](THIRD_PARTY_NOTICES.txt)も参照してください。

[mm指定のベクトル図面](docs/usage.md#用紙と線幅をmmで指定するベクトル図面)は、縮尺の違う図枠、円弧・ベジエ曲線、実寸の線幅と破線をPDFへ出力します。
