"""Bounded PDF report path: independent page/text/font checks, no partial/overwrite."""
import json
import os
import platform
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from result_channel import observe_lines
# Windows CIの標準出力がCP1252でも、日本語エラーのログはUTF-8にする。
sys.stdout.reconfigure(encoding="utf-8")
sys.stderr.reconfigure(encoding="utf-8")
runtime=Path(sys.argv[1]).resolve()
plugin=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else Path(__file__).resolve().parents[1]/'hajimu_pdf.hjp'
with tempfile.TemporaryDirectory() as td:
    d=Path(td);script=d/'fixture.jp'
    def run(expr):
        lines=observe_lines(runtime,script,f'import "{plugin.as_posix()}" as P\n'+expr,d,40)
        return [json.loads(line) for line in lines]
    # 明示フォントと実際の既定値を別々に検証する。
    # Windowsでも、UTF-8の抽出結果をロケールで誤読しない。
    default_face = ("Yu Gothic" if os.name == "nt" else
                    "Hiragino Sans" if sys.platform == "darwin" else "Noto Sans CJK JP")
    explicit = [["paper", "A4"], ["font", default_face]]
    default = [["paper", "A4"]]

    def call(path, title, opts, body, limit, budget):
        args = ",".join(json.dumps(x, ensure_ascii=False)
                        for x in (path, title, opts))
        return (f"print(json_encode(P.bounded_layout_report({args},{body},{limit},{budget})))\n"
                "print(json_encode(P.last_error()))\n")

    def extract(path):
        return subprocess.check_output(
            ["pdftotext", "-enc", "UTF-8", "-layout", path, "-"], encoding="utf-8")

    def report_100(path, opts, label):
        prelude = """
var blocks=[["text","部品表 1"]]
for i in range(2,101):
    append(blocks,["page"])
    append(blocks,["text","部品表 "+to_string(i)])
end
"""
        result = run(prelude + call(path.name, "部品明細", opts, "blocks", 100, 4194304))
        assert result == [True, ""], (label, result)
        info = subprocess.check_output(["pdfinfo", path], encoding="utf-8")
        assert re.search(r"Pages:\s+100\b", info), (label, info)
        pages = [p for p in extract(path).split("\f") if p.strip()]
        assert len(pages) == 100, (label, len(pages))
        for i, page in enumerate(pages, 1):
            lines = [line.strip() for line in page.splitlines()]
            assert all(x in lines for x in ("部品明細", f"部品表 {i}", f"Page {i}")), (label, i, lines)
        fonts = subprocess.check_output(["pdffonts", path], encoding="utf-8")
        rows = [line for line in fonts.splitlines()[2:] if line.strip()]
        assert rows and all(re.search(r"\byes\s+(?:yes|no)\s+yes\b", line) for line in rows), (label, fonts)
        # 実際のPDFに埋め込まれたフォントも記録する（指定名だけでは不十分）。
        print(label, "resolved PDF fonts:", fonts, flush=True)
        if os.name == "nt":
            assert any("yugothic" in re.sub(r"[^a-z0-9]", "", line.lower()) for line in rows), (label, fonts)

    complete = d / "complete.pdf"
    report_100(complete, explicit, "explicit")
    report_100(d / "default.pdf", default, "default")
    before = complete.read_bytes()

    if os.name == "nt":
        # 実際に出力したファイルと同じ親に作る一時ファイルのボリュームを記録。
        # hosted Server の結果を Windows デスクトップの結果と混同しない。
        import ctypes
        from ctypes import wintypes
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetVolumePathNameW.argtypes = [
            wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD]
        kernel.GetVolumePathNameW.restype = wintypes.BOOL
        kernel.GetVolumeInformationW.argtypes = [
            wintypes.LPCWSTR, wintypes.LPWSTR, wintypes.DWORD,
            ctypes.POINTER(wintypes.DWORD), ctypes.POINTER(wintypes.DWORD),
            ctypes.POINTER(wintypes.DWORD), wintypes.LPWSTR, wintypes.DWORD]
        kernel.GetVolumeInformationW.restype = wintypes.BOOL
        def volume(path):
            root = ctypes.create_unicode_buffer(1024)
            assert kernel.GetVolumePathNameW(str(path.resolve()), root, len(root)), ctypes.get_last_error()
            fs_name = ctypes.create_unicode_buffer(256)
            assert kernel.GetVolumeInformationW(root, None, 0, None, None, None,
                                                fs_name, len(fs_name)), ctypes.get_last_error()
            return root.value, fs_name.value
        probe = d / ".volume-probe"
        probe.write_bytes(b"test")
        assert volume(complete) == volume(probe)
        print("Windows image/build:", os.environ.get("ImageOS"), os.environ.get("ImageVersion"),
              platform.version(), "output/staging:", volume(complete), volume(probe), flush=True)
        probe.unlink()

    # すべて同じ確認済みのフォントで負のケースを試し、エラー理由を照合。
    # タイトルの欠落字で先に失敗して偶然合格することを防ぐ。
    bad_cases = [
        ('[["text","第一頁"],["page"],["text","次頁"]]', 1, 1048576, "帳票のページ数上限"),
        ('[["text","日本語"]]', 1, 1024, "PDF出力バイト数上限"),
        ('[["text","第一頁"],["page"],["text","\U0010ffff"]]', 3, 1048576, "選択フォントに対応文字がありません"),
        ('[["text","第一頁"],["page"],["at",20,50,"\U0010ffff"]]', 3, 1048576, "選択フォントに対応文字がありません"),
        ('[["table",["部品"],[["\U0010ffff"]]]]', 3, 1048576, "選択フォントに対応文字がありません"),
        ('[["table",["部品","個数"],[["部品1"]]]]', 3, 1048576, "列数不一致 / column count mismatch"),
        ('[["text","' + 'x' * 65537 + '"]]', 100, 1048576, "本文の文字量上限"),
    ]
    for body, limit, budget, reason in bad_cases:
        out = run(call("partial.pdf", "部品", explicit, body, limit, budget) +
                  call("complete.pdf", "部品", explicit, body, limit, budget))
        assert out == [None, reason, None, reason], (reason, out)
        assert not (d / "partial.pdf").exists() and complete.read_bytes() == before
        assert not list(d.glob(".hjp-*"))
        print("Verified refusal:", reason)
    out = run(call("default-missing.pdf", "部品", default,
                   '[["text","\U0010ffff"]]', 1, 1048576))
    assert out == [None, "選択フォントに対応文字がありません"], out
    assert not (d / "default-missing.pdf").exists()
    out = run(call("complete.pdf", "変更", explicit, '[["text","成功する内容"]]', 1, 1048576))
    assert out == [None, "保存先を確認してください"], out
    assert complete.read_bytes() == before and not list(d.glob(".hjp-*"))
    # Measure the same font/size used for paper-space text. Check the actual
    # selected text and dimensions, and refuse both page and scaled view overflow.
    results=run('''print(json_encode(P.measure_text_mm("Measured plate",3)))
print(json_encode(P.drawing_mm("text.pdf",[100,80],[[["text_checked",10,20,3,"Measured plate"]]])))
print(json_encode(P.drawing_mm("overflow.pdf",[100,80],[[["text_checked",99,20,3,"Measured plate"]]])))
print(json_encode(P.drawing_mm("outside-view.pdf",[100,80],[[["view",10,10,10,10,0.5],["text_checked",19,10,3,"Measured plate"],["end_view"]]])))
''')
    ext=results[0]
    assert len(ext)==5 and all(type(x) in (float,int) for x in ext) and ext[2]>0 and ext[3]>0 and ext[4]>0
    assert results[1:]==[True,None,None],results
    assert "Measured plate" in extract(d/"text.pdf")
    assert not (d/"overflow.pdf").exists() and not (d/"outside-view.pdf").exists()
    print('Native bounded report: explicit and default 100 pages each and embedded searchable Japanese, size/page/glyph/row limits, late atomic refusal PASS')
