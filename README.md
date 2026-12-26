# hajimu_pdf

A4 PDF帳票の生成。Cairoと日本語フォントが必要。1行1要素、1ページ38行。失敗時は元ファイルを維持します。

C++17 と make でビルド。失敗時は直後の `エラー()` / `last_error()` で確認してください。

```jp
取り込む "hajimu_pdf" として P
表示(P["write"]("report.pdf",["請求書","合計 1,000円"]))
P["作成"]("report.pdf",["WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"])
表示(P["エラー"]() != "")
```

検証: `python3 stress.py pdf /path/to/nihongo`。
