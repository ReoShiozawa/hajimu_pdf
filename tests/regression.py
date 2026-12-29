"""Run with nihongo and optionally the built plot plugin. Requires Poppler."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

runtime = Path(sys.argv[1]).resolve()
plugin = Path(__file__).resolve().parents[1] / "hajimu_pdf.hjp"


def run(source, expected):
    script = work / "report.jp"
    script.write_text(f'取り込む "{plugin.as_posix()}" として P\n' + source + "\n", encoding="utf8")
    result = subprocess.run([runtime, script], cwd=work, capture_output=True,
                            encoding="utf8", timeout=60)
    assert result.returncode == 0 and result.stdout.splitlines() == expected, result


def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    png = work / "図.png"
    if len(sys.argv) > 2:
        plot = Path(sys.argv[2]).resolve()
        run(f'''取り込む "{plot.as_posix()}" として G
print(G["chart"]("bar",[["West",[3,2]],["East",[2,4]]],[["title","Sales"],["項目",["Jan","Feb"]]],"図.png"))''', ["真"])
    else:
        header = struct.pack(">IIBBBBB", 920, 460, 8, 2, 0, 0, 0)
        data = zlib.compress((b"\0" + b"\x10\x80\x90"*920)*460)
        png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                        chunk(b"IDAT", data) + chunk(b"IEND", b""))
    rows = ",".join(f'["ID{i:03}",{i}]' for i in range(70))
    run(f'''print(P["複合帳票"]("out.pdf","Sales 集計",[["本文","売上"],["画像","図.png",400],["表",["Code","Units"],[{rows}]],["改ページ"],["本文","End"]]))
print(P["rich_report"]("en.pdf","Test",[["text","Start"],["image","図.png"],["page"],["table",["A","B"],[["{"abc "*30}","line1\\r\\nline2"]]]]))''', ["真", "真"])

    def pages(name):
        raw = subprocess.check_output(["pdftotext", "-layout", work/name, "-"]).decode()
        return [p for p in raw.split("\f") if p.strip()]

    result = pages("out.pdf")
    assert len(result) == 4 and "売上" in result[0] and "End" in result[-1], result
    assert all("Code" in p and "Units" in p for p in result[:-1])
    assert all(f"Page {i}" in p and "集計" in p for i,p in enumerate(result, 1))
    assert [s for p in result for s in p.split() if s.startswith("ID")] == [f"ID{i:03}" for i in range(70)]
    english = pages("en.pdf")
    assert len(english)==2 and "line1" in english[1] and "line2" in english[1]
    images = subprocess.check_output(["pdfimages", "-list", work/"out.pdf"]).decode()
    assert any(row.split()[2:5]==["image","920","460"] for row in images.splitlines()), images

    before = (work/"out.pdf").read_bytes()
    (work/"bad.png").write_bytes(png.read_bytes()[:24])
    for block in ['["image","bad.png"]','["画像","missing.png"]','["image","図.png",506]',
                  '["table",["a","b"],[[1]]]','["表",[],[]]','["unknown"]',
                  '["table",["a"],[["' + "x"*5000 + '"]]]']:
        run(f'P["rich_report"]("out.pdf","Test",[["text","partial"],{block}])\nprint(P["エラー"]() != "")', ["真"])
        assert (work/"out.pdf").read_bytes()==before
    run(f'''
print(P["配置帳票"]("custom.pdf","研究",[["用紙",[420,600]],["向き","横"],["余白",[24,30,28,50]],["文字サイズ",15]],[["座標文字",70,200,"Label",20],["罫線",50,225,550,225,4],["本文","本文"]]))
print(P["layout_report"]("wide.pdf","Test",[["paper","Letter"],["orientation","landscape"],["margin",36],["font","serif"],["size",16]],[["at",50,110,"A"],["rule",50,115,500,115],["image","図.png"],["table",["Code","Units"],[{rows}]]]))
''', ["真","真"])
    wide = pages("wide.pdf")
    assert len(wide)>2 and "ID069" in wide[-1]
    assert all("Code" in p for p in wide if "ID" in p)
    def render(name):
        return subprocess.check_output(["pdftoppm","-r","72","-singlefile","-gray",work/name])

    image = render("custom.pdf")
    assert image.startswith(b"P5\n600 420\n255\n")
    gray = image.split(b"\n",3)[3]
    assert max(gray[225*600+51:225*600+549])<32
    assert gray[225*600+45]==255 and gray[225*600+555]==255
    assert any(gray[y*600+x]<128 for x in range(70,130) for y in range(180,201))
    assert render("wide.pdf").startswith(b"P5\n792 612\n255\n")
    for options, block in [
            ('["paper","bad"]','["text","ok"]'), ('["margin",300]','["text","ok"]'),
            ('["size",0]','["text","ok"]'), ('["font",""]','["text","ok"]'),
            ('["orientation","bad"]','["text","ok"]'), ('','["at",590,120,"outside"]'),
            ('','["rule",0,0,595,0,2]'), ('','["rule",1,1,2,2,-1]'),
            ('','["rule",1,1,1,1]'), ('','["at",1,2,"A",200]')]:
        run(f'P["layout_report"]("out.pdf","Test",[{options}],[{block}])\nprint(P["last_error"]() != "")', ["真"])
        assert (work/"out.pdf").read_bytes()==before
    assert not list(work.glob(".hjp-*"))
print("PASS rich_report" + (" + plot" if len(sys.argv)>2 else ""))
