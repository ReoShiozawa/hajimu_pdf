# hajimu_pdf の仕様と使用例

`エラー情報 / error_info()` はエラーがなければ `[]`、あれば
`["hajimu_pdf", 種別, コード, 説明]` を返します。種別は "operation"、個別コードのない場合は空文字列です。
通常のAPIを次に呼び出す前に取得してください。`last_error()` と同様、照会だけではエラーは消えません。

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

## rich_report

v0.3.0: `複合帳票 / rich_report(path, title, blocks)`.
空でない表題とブロック配列を渡します。A4縦、各ページに表題とページ番号。
Supply a nonempty title and at least one block. A4 portrait, repeating title and page number.

```jp
取り込む "./hajimu_pdf.hjp" として P
表示(P["複合帳票"]("集計.pdf","月別",[["本文","単位：万円"],["表",["月","売上"],[["1月",30],["2月",45]]]]))
print(P["rich_report"]("report.pdf","Sales",[["text","Q1"],["image","sales.png",420],["page"],["table",["Month","Sales"],[["Jan",30],["Feb",45]]]]))
```

- `["本文" / "text", string]`: 自動折り返し。Measured wrapping; CR, LF and CRLF start new lines.
- `["画像" / "image", pngPath, width]`: 信頼できるローカルPNG。幅は省略可、1〜505pt、中央揃え、縦横比維持。Trusted local PNG, up to 8192 px per side and 20 million pixels. Optional integer width defaults to 505 pt; centered and scaled proportionally to fit 680 pt height.
- `["表" / "table", headers, rows]`: 1〜12列の等幅表。見出しを改ページ時に再掲。各行は同じ列数で1行以上。1–12 equal columns; each data row must match the header count. Cells accept strings, numbers, booleans and null. Cells wrap, headers repeat and rows stay together. A header and row exceeding a page together fail.
- `["改ページ" / "page"]`: 強制改ページ。Always starts another page.

成功は真、失敗は無で既存ファイルを維持。Returns true or null; check `last_error()` immediately. Failures preserve the destination.

### 連携 / Integration

[売上帳票 / Sales example](../examples/plot_report.jp): 両リポジトリで make 後、pdf 直下で実行。Build both adjacent repositories, then run from pdf. Paths are relative to the working directory. Requires Cairo with PNG support and Japanese fonts; tests need Poppler (pdftotext, pdfimages).

```sh
make test HAJIMU=/path/to/nihongo
python3 tests/regression.py /path/to/nihongo ../plot/hajimu_plot.hjp
/path/to/nihongo examples/plot_report.jp
```

出力 / Replaces: sales.png, sales.pdf.

## layout_report

`配置帳票 / layout_report(path, title, options, blocks)` は複合帳票の全ブロックに対応。
All rich_report blocks are supported. Units are points (72 pt = 1 inch). Dimensions, margins and font sizes are integers.

```jp
取り込む "./hajimu_pdf.hjp" として P
変数 opts = [["用紙","A4"],["向き","横"],["余白",[24,40,28,40]],["文字サイズ",14]]
表示(P["配置帳票"]("研究.pdf","集計",opts,[["本文","観測結果"],["座標文字",50,200,"備考",16],["罫線",50,208,750,208,2]]))
print(P["layout_report"]("page.pdf","Results",[["paper","Letter"],["font","serif"],["size",12]],[["at",70,150,"Mean"],["rule",70,158,500,158]]))
```

| 設定 / Option | 値 / Value |
|---|---|
| 用紙 / paper | A3, A4 (default), A5, Letter, Legal, または / or [width,height] (200–3000 pt per side) |
| 向き / orientation | 縦 / portrait (default), 横 / landscape (指定寸法を交換 / swaps supplied dimensions) |
| 余白 / margin | 一律値または上・右・下・左 / uniform or [top,right,bottom,left], default [36,45,32,45] |
| 文字サイズ / size | 本文・表 / body and table 6–48 pt (default 12); header 18, footer 10 |
| フォント / font | インストール済みのファミリー名 / installed family, default Hiragino Sans on macOS, Noto Sans CJK JP elsewhere |

用紙・余白に応じて折り返し、画像幅、表の列幅と改ページ位置が変わります。本文領域不足はエラー。
Flow layout adapts to available space; insufficient space fails. Image width defaults to usable width and is capped there. Fonts use Cairo system matching: missing families may be substituted and missing glyphs may render as boxes. 日本語対応フォントを指定し、代替フォントや文字欠けを確認してください。

### 絶対配置 / Absolute placement

- `["座標文字" / "at", x, y, text, size?]`: 単一行、yはベースライン。Single line at the given baseline, optional 6–96 pt size.
- `["罫線" / "rule", x1, y1, x2, y2, width?]`: 任意方向の直線。Nonzero segment, 0.1–24 pt thick (default 1).

左上原点、右・下が正。現在ページに重ね、流し込み位置は進みません。余白内にも配置できますが、用紙外はエラー。重なりは自動調整しません。
Both also work in rich_report. Origin is the current page's top-left, positive right/down. Coordinates may be fractional. Overlays do not advance flow or avoid collisions; margins are accessible but off-page ink is rejected.

[連携例 / Research example](../examples/research.jp): 両リポジトリでビルド後、pdf 直下で / after building both plugins, run from pdf:
```sh
/path/to/nihongo examples/research.jp
pdftoppm -png -scale-to 620 research.pdf research
```
上書き出力 / Replaces dose.png, heat.png, box.png, research.pdf and preview PNGs. Regression tests require Poppler including pdftoppm.

### 用紙と線幅をmmで指定するベクトル図面

`図面作成 / drawing_mm(新規PDFパス, [用紙幅mm, 高さmm], [ページ1の命令配列, ...])` を使います。帳票と異なり、余白・見出し・ページ番号は追加されません。原点は紙面の左上、右・下が正です。A4縦は `[210,297]`、A3横は `[420,297]`。印刷側の「用紙に合わせる」は無効にしてください。

```hajimu
取り込む "hajimu_pdf" として PDF
var outline = [["M",0,0],["L",80,0],["L",80,40],["L",0,40],["Z"]]
var hole = [["A",40,20,6,0,360]]
var drawing_page = [["view",20,20,100,60,0.5],["width",0.35],["path",outline,"stroke"],["path",hole,"stroke"],["end_view"],["text",20,90,4,"図1  縮尺 1:2"]]
表示(PDF["図面作成"]("plate.pdf",[210,297],[drawing_page]))
```

上例ではモデルの幅80 mmが紙上40 mm、半径6 mmが紙上3 mmです。線幅0.35 mmはそのままです。モデルの原点は図枠の左上なので、枠線と重なる輪郭の線幅は半分クリップされます。余白が必要な場合は輪郭の座標を内側にずらしてください。

| ページ命令 | 意味 |
|---|---|
| `["view", x, y, 幅, 高さ, 縮尺]` / `["end_view"]` | 指定した紙面矩形内にクリップし、矩形の左上を原点にする。1:2なら0.5、2:1なら2。入れ子不可。 |
| `["width", mm]` | 紙上の線幅（0.01〜50、既定0.25）。 |
| `["dash", [実線長, 空白長, ...], 位相]` | 紙上mm単位の破線。空配列で実線に戻す。 |
| `["rgb", R, G, B]` | 線・塗り・文字の色。各0〜1。 |
| `["path", 輪郭, "stroke"/"fill"/"both"]` | 線のみ／偶奇則で塗りつぶし／両方。 |
| `["text", x, ベースラインy, フォントサイズmm, 文字列]` | 現在座標系に配置する一行の文字。フォントサイズは紙上で一定。利用可能な字形は環境依存。 |

輪郭は `["M",x,y]`（移動）、`["L",x,y]`（線）、`["C",cx1,cy1,cx2,cy2,x,y]`（3次ベジエ）、`["A",cx,cy,半径,開始角度,掃引角度]`、`["Z"]`（閉じる）。円弧は度数で0°が右向き、正が時計回り（負も可）。直前の現在点があると円弧の始点まで直線でつなぎます。独立した円は別のpathにします。図枠内で変更した色・線幅・破線は図枠終了後も保持し、次のページで初期化します。

1辺1〜2000 mm、1〜256ページ、命令と輪郭要素の合計20万まで。失敗時はnullと `エラー()`、同名ファイルは上書きしません。これは図面の描画機能で、3D形状の投影、寸法や幾何公差の計算、SVGの取り込み、印刷機の精度保証は扱いません。

### 同じ図面命令からSVGを生成する

`SVG図面作成 / drawing_svg(新規SVGパス,[幅mm,高さmm],ページ命令配列)` は
`drawing_mm` と同じ紙面寸法・図枠・ベクトル命令を1ページのSVGへ出力します。
SVGの物理サイズはポイント単位（1 pt = 25.4/72 mm）、viewBoxは対応する座標空間です。
Cairoが文字をグリフ輪郭として出力する場合があります。外部SVGの読み込みは行いません。
新規ファイルのみ保存可能です。

両形式に次の追加命令を使えます。

| 命令 | 内容 |
|---|---|
| `["hatch",輪郭,紙上ピッチmm,角度度数]` | 断面の偶奇輪郭にクリップした平行なハッチ。不透明の線。紙面で間隔一定。 |
| `["dimension",x1,y1,x2,y2,紙上オフセットmm,紙上矢印長mm,文字サイズmm,ラベル]` | 補助線・両端矢印・文字ラベル付きの直線寸法。両点は現在の座標系。符号付きオフセットで側を選ぶ。 |

寸法値・公差ラベルは呼び出し元が計算したものを渡します。自動寸法測定、規格上の妥当性、
注記の重なり解消は行いません。ハッチは最大2万本、全要素予算にも含みます。
Cairoの選択フォントに文字グリフがない場合はnullを返します。日本語の字形や印刷機の
精度は環境に依存します。
