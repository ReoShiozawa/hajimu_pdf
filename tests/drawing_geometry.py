"""同じ命令をPDF/SVGへ出力。紙面寸法・ハッチ間隔・穴・日本語寸法を独立検証する。"""
import json
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

runtime=Path(sys.argv[1]).resolve()
plugin=Path(__file__).resolve().parents[1]/"hajimu_pdf.hjp"
outer=[["M",0,0],["L",40,0],["L",40,20],["L",0,20],["Z"]]
hole=[["M",15,5],["L",25,5],["L",25,15],["L",15,15],["Z"]]
# 非クリップの背景上で、左右の図枠のハッチピッチと穴を個別に測る。
ops=[["width",0.4],["view",10,10,40,20,1],["hatch",outer+hole,2,0],["end_view"],
     ["view",60,10,20,10,0.5],["hatch",outer,2,0],["end_view"],
     ["width",0.3],["dimension",10,45,50,45,10,2,3,"全長 40"],
     ["text",10,75,4,"断面図"]]
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);p=root/"draw.jp"
    def run(src):
        p.write_text(f'取り込む "{plugin}" として P\n'+src,encoding="utf8")
        r=subprocess.run([runtime,p],cwd=root,check=True,capture_output=True,text=True,timeout=20)
        assert not r.stderr,r
        return r.stdout.splitlines()
    literal=json.dumps(ops,ensure_ascii=False)
    assert run(f'''print(P["drawing_mm"]("drawing.pdf",[100,80],[{literal}]))
print(P["SVG図面作成"]("drawing.svg",[100,80],{literal}))
''')==["真","真"]
    svg=root/"drawing.svg"
    dom=ET.parse(svg).getroot()
    w,h=[float(v) for v in dom.attrib["viewBox"].split()[2:]]
    assert abs(w*25.4/72-100)<0.005 and abs(h*25.4/72-80)<0.005
    assert not any(e.tag.endswith("image") and e.attrib.get("width")!="0" for e in dom.iter())
    assert not any(e.tag.endswith("script") for e in dom.iter())
    assert any(e.tag.endswith("path") for e in dom.iter())
    txt=subprocess.check_output(["pdftotext",root/"drawing.pdf","-"],text=True)
    assert "全長" in txt and "40" in txt and "断面図" in txt,txt
    if shutil.which("pdffonts"):
        font=subprocess.check_output(["pdffonts",root/"drawing.pdf"],text=True)
        assert any(re.search(r"\byes\s+yes\s+yes\b",line)for line in font.splitlines()[2:]),font
    subprocess.run(["pdftoppm","-f","1","-singlefile","-r","254","-gray",root/"drawing.pdf",root/"r"],check=True)
    with (root/"r.pgm").open("rb") as f:
        assert f.readline().strip()==b"P5";width,height=map(int,f.readline().split());assert f.readline().strip()==b"255";pixels=f.read()
    def runs(data,w,h,x,lo,hi):
        ink=[y for y in range(lo,min(hi,h)) if data[y*w+x]<200]
        return [y for y in ink if y-1 not in ink]
    left=runs(pixels,width,height,130,100,300);right=runs(pixels,width,height,630,100,200)
    assert len(left)>=9 and len(right)>=4 and all(abs(a-b-20)<=2 for a,b in zip(left[2:-1],left[1:-2])) and all(abs(a-b-20)<=2 for a,b in zip(right[2:-1],right[1:-2])),(left,right)
    assert all(pixels[y*width+300]>240 for y in range(155,245)) # 中央の穴は白
    assert pixels[550*width+300]<170 # 寸法線（紙面55mm）
    # ImageMagickでSVGを独立にレンダリングできる環境は同じ物理パターンを確認。
    if shutil.which("magick"):
        subprocess.run(["magick","-background","white","-density","254",svg,"-alpha","remove","-resize",f"{width}x{height}!","-colorspace","Gray","-depth","8",root/"svg.pgm"],check=True,timeout=20)
        with (root/"svg.pgm").open("rb") as f:
            assert f.readline().strip()==b"P5"; sw,sh=map(int,f.readline().split()); assert f.readline().strip()==b"255"; sp=f.read()
        assert abs(sw-width)<=3 and abs(sh-height)<=3,(sw,sh,width,height)
        a=runs(sp,sw,sh,130,100,300);b=runs(sp,sw,sh,630,100,200)
        assert len(a)>=8 and len(b)>=4 and all(abs(a1-a0-20)<=3 for a1,a0 in zip(a[2:-1],a[1:-2])),(a,b)
        assert all(sp[y*sw+300]>240 for y in range(155,245))
        print("PASS independent ImageMagick SVG raster vs Poppler PDF hatch and clipping")
    original=svg.read_bytes()
    for bad in [[["hatch",outer,0,0]], [["dimension",0,0,2,0,10,2,3,"too short"]], [["dimension",0,0,30,0,1,2,3,"clearance"]], [["text",2,5,3,"􏿿"]]]:
        assert run(f'print(P["drawing_svg"]("bad.svg",[100,80],{json.dumps(bad,ensure_ascii=False)}))')==["null"]
        assert not(root/"bad.svg").exists()
    assert run(f'print(P["drawing_svg"]("drawing.svg",[100,80],{literal}))')==["null"]
    assert svg.read_bytes()==original and not list(root.glob(".hjp-*"))
print("PASS shared PDF/SVG drawing model, hatching, dimension label and Japanese glyph extraction")
