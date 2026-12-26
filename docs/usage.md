# hajimu_pdf の仕様と使用例

[READMEに戻る](../README.md)

A4 PDF帳票の生成。Cairoと日本語フォントが必要。1行1要素、1ページ38行。失敗時は元ファイルを維持します。

C++17 と make でビルド。失敗時は直後の `エラー()` / `last_error()` で確認してください。

```jp
取り込む "hajimu_pdf" として P
表示(P["write"]("report.pdf",["請求書","合計 1,000円"]))
P["作成"]("report.pdf",["WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"])
表示(P["エラー"]() != "")
```

検証: `python3 stress.py pdf /path/to/nihongo`。

帳票/report("pages.pdf","月次集計",["売上 100","合計 100"]) は表題を各ページに再掲し、本文を実測幅で折り返し、ページ番号とPDFタイトルを付けます。元の write は長すぎる行をエラーにします。

各配列要素の中でも LF・CRLF・CR は同じ改行として表示します。空行と末尾改行も保持してページを送ります。
