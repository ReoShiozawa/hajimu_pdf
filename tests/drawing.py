"""Hajimuで作成したPDFの単位・図枠・線幅・ページを独立したPopplerで測る。"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

runtime = Path(sys.argv[1]).resolve()
plugin = Path(__file__).resolve().parents[1] / "hajimu_pdf.hjp"

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    output = root / "drawing.pdf"

    def draw(pages, dest="drawing.pdf", paper=(120,80)):
        args = ",".join(json.dumps(a,ensure_ascii=False) for a in (dest,paper,pages))
        src = root / "draw.jp"
        src.write_text(f'取り込む "{plugin}" として PDF\n表示(PDF["図面作成"]({args}))\n表示(PDF["エラー"]())\n',encoding="utf8")
        result = subprocess.run([runtime,src],cwd=root,check=True,capture_output=True,text=True,timeout=30)
        return result.stdout.splitlines()

    # 用紙: 120x80mm、原寸と1:2で同じ20mmの線。帯や円・文字・破線は別の領域に置く。
    line = ["path",[["M",0,10],["L",20,10]],"stroke"]
    pages = [[["width",1], ["view",10,10,40,20,1], line, ["end_view"],
              ["view",60,15,30,15,0.5], line, ["end_view"],
              ["view",10,35,10,5,1], ["path",[["M",-5,-5],["L",20,-5],["L",20,20],["L",-5,20],["Z"]],"fill"], ["end_view"],
              ["rgb",0.2,0.4,0.6], ["path",[["A",70,42,4,0,360]],"stroke"],
              ["path",[["M",80,42],["C",80,35,85,35,85,42]],"stroke"],
              ["dash",[2,2],0], ["path",[["M",10,50],["L",35,50]],"stroke"],
              ["text",10,68,4,"Plate 01"]],
             [["text",10,30,4,"Page 02"]]]
    assert draw(pages)==["真",""]
    info = subprocess.check_output(["pdfinfo",output],text=True)
    assert re.search(r"Pages:\s+2\b",info)
    w,h=map(float,re.search(r"Page size:\s+([\d.]+) x ([\d.]+) pts",info).groups())
    assert abs(w*25.4/72-120)<0.005 and abs(h*25.4/72-80)<0.005
    extracted = subprocess.check_output(["pdftotext",output,"-"],text=True)
    assert "Plate 01" in extracted and "Page 02" in extracted
    # 画像がゼロであることを確認してから描画結果の実際の寸法も測る。
    assert not re.search(r"^\s*\d+\s+\d+\s",subprocess.check_output(["pdfimages","-list",output],text=True),re.M)
    prefix=root/"render"
    subprocess.run(["pdftoppm","-f","1","-l","1","-singlefile","-r","254","-gray",output,prefix],check=True)
    with prefix.with_suffix(".pgm").open("rb") as f:
        assert f.readline().strip()==b"P5"
        width,height=map(int,f.readline().split())
        assert f.readline().strip()==b"255"
        image=f.read()
    def ink(x,y): return image[y*width+x]<170
    def span_x(lo,hi,y): return [x for x in range(lo,hi) if ink(x,y)]
    def span_y(lo,hi,x): return [y for y in range(lo,hi) if ink(x,y)]
    a=span_x(50,450,200); b=span_x(550,950,200)
    assert abs(len(a)-200)<=2 and abs(min(a)-100)<=1 and abs(len(b)-100)<=2 and abs(min(b)-600)<=1
    for x in (150,650): assert abs(len(span_y(170,230,x))-10)<=2
    clip=span_x(50,300,370)
    assert abs(len(clip)-100)<=2 and abs(min(clip)-100)<=1
    assert not ink(150,341) and not ink(150,403)
    assert ink(703,380) and not ink(700,420) and ink(740,420)
    assert ink(110,500) and not ink(130,500)
    # 不正な入力で既存の成果物は変更されず、未完成ファイルも残らない。
    original=output.read_bytes()
    for commands in [
        [["view",0,0,1,1,1]], [["end_view"]], [["view",119,0,5,5,1],["end_view"]],
        [["path",[["L",10,10]],"stroke"]], [["path",[["A",10,10,-2,0,90]],"stroke"]],
        [["dash",[2,0],0]], [["width",0]]
    ]:
        result=draw([commands],"reject.pdf")
        assert result[0]=="null" and result[1] and not (root/"reject.pdf").exists(),result
    assert draw(pages)[0]=="null" and output.read_bytes()==original and not list(root.glob(".hjp-*"))
print("PASS vector CAD PDF: paper mm, 1:1 / 1:2 line lengths, invariant 1mm weight, clipping, dash, arc, text and two pages")
