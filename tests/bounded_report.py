"""Bounded PDF report path: independent page/text/font checks, no partial/overwrite."""
import json,re,subprocess,sys,tempfile
from pathlib import Path
from result_channel import observe_lines
runtime=Path(sys.argv[1]).resolve()
plugin=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else Path(__file__).resolve().parents[1]/'hajimu_pdf.hjp'
with tempfile.TemporaryDirectory() as td:
    d=Path(td);script=d/'fixture.jp'
    def run(expr):
        lines=observe_lines(runtime,script,f'import "{plugin.as_posix()}" as P\n'+expr,d,40)
        return [json.loads(line) for line in lines]
    # Use function to generate explicit 100 pages; last page label checks prove complete output.
    assert run('''
var blocks=[["text","部品表 1"]]
for i in range(2,101):
    append(blocks,["page"])
    append(blocks,["text","部品表 "+to_string(i)])
end
print(json_encode(P.bounded_layout_report("complete.pdf","部品明細",[["paper","A4"]],blocks,100,4194304)))
''')==[True]
    complete=d/'complete.pdf';before=complete.read_bytes()
    info=subprocess.check_output(['pdfinfo',complete],text=True)
    assert re.search(r'Pages:\s+100\b',info)
    text=subprocess.check_output(['pdftotext','-layout',complete,'-'],text=True)
    pages=[p for p in text.split('\f') if p.strip()]
    assert len(pages)==100 and all('部品明細' in p and f'部品表 {i}' in p and f'Page {i}' in p for i,p in enumerate(pages,1))
    fonts=subprocess.check_output(['pdffonts',complete],text=True)
    assert any(re.search(r'\byes\s+yes\s+yes\b',line) for line in fonts.splitlines()[2:]),fonts
    # A later page fails: neither a new partial file nor changes to a prior good file.
    bad_cases=[
        ('[["text","第一頁"],["page"],["text","次頁"]]',1,1048576),
        ('[["text","日本語"]]',1,1024),
        ('[["text","第一頁"],["page"],["text","􏿿"]]',3,1048576),
        ('[["text","第一頁"],["page"],["at",20,50,"􏿿"]]',3,1048576),
        ('[["table",["部品"],[["􏿿"]]]]',3,1048576),
        ('[["table",["部品","個数"],[["部品1"]]]]',3,1048576),
        ('[["text","'+'x'*65537+'"]]',100,1048576),
    ]
    for body,limit,bytes_ in bad_cases:
        out=run(f'print(json_encode(P.bounded_layout_report("partial.pdf","部品",[["paper","A4"]],{body},{limit},{bytes_})))\n'
                f'print(json_encode(P.bounded_layout_report("complete.pdf","部品",[["paper","A4"]],{body},{limit},{bytes_})))\n')
        assert out==[None,None] and not(d/'partial.pdf').exists() and complete.read_bytes()==before,out
        assert not list(d.glob('.hjp-*'))
    assert run('print(json_encode(P.bounded_layout_report("complete.pdf","変更",[],[["text","成功する内容"]],1,1048576)))')==[None]
    assert complete.read_bytes()==before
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
    assert "Measured plate" in subprocess.check_output(["pdftotext",d/"text.pdf","-"],text=True)
    assert not (d/"overflow.pdf").exists() and not (d/"outside-view.pdf").exists()
    print('Native bounded report: all 100 pages and embedded searchable Japanese, size/page/glyph/row limits, late atomic refusal PASS')
