#define PACKAGE_VERSION "0.2.1"
#include "common.hpp"
#include "output.hpp"
#include <cairo-pdf.h>
static cairo_status_t emit(void* out,const unsigned char* data,unsigned int count){
    try { static_cast<Output*>(out)->append(reinterpret_cast<const char*>(data),count); }
    catch(...){ return CAIRO_STATUS_WRITE_ERROR; }
    return CAIRO_STATUS_SUCCESS;
}
// LF・CRLF・CRは同じ論理改行。空行と末尾の改行は意図どおり残す。
template<class Fn> static void eachLogicalLine(const string& text,Fn emitLine){
    size_t begin=0;
    for(size_t pos=0;pos<text.size();++pos){
        if(text[pos]!='\r' && text[pos]!='\n') continue;
        emitLine(text.substr(begin,pos-begin));
        if(text[pos]=='\r' && pos+1<text.size() && text[pos+1]=='\n') ++pos;
        begin=pos+1;
    }
    emitLine(text.substr(begin));
}
static Value writePdf(int argc,Args a){
    string path=str(a[0]);
    bool report=argc==3;
    string title=report?str(a[1]):"";
    const auto& body=a[argc-1];
    int bodySize=len(body);
    check(bodySize>0,"本文が空です");
    auto forEachLine=[&](auto f){
        for(int i=0;i<bodySize;i++) eachLogicalLine(str(at(body,i)),f);
    };
    Output out(path);
    shared_ptr<cairo_surface_t> page(cairo_pdf_surface_create_for_stream(emit,&out,595,842),cairo_surface_destroy);
    shared_ptr<cairo_t> ctx(cairo_create(page.get()),cairo_destroy);
    auto cr=ctx.get();
#ifdef __APPLE__
    cairo_select_font_face(cr,"Hiragino Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#else
    cairo_select_font_face(cr,"Noto Sans CJK JP",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#endif
    if(report){
        check(!title.empty(),"表題が空です");
        cairo_pdf_surface_set_metadata(page.get(),CAIRO_PDF_METADATA_TITLE,title.c_str());
        int number=0,y=0;
        auto startPage=[&]{
            if(number) cairo_show_page(cr);
            ++number;
            cairo_set_font_size(cr,18);
            cairo_text_extents_t ext{};
            cairo_text_extents(cr,title.c_str(),&ext);
            check(ext.width<=500,"表題が長すぎます");
            cairo_move_to(cr,45,54);
            cairo_show_text(cr,title.c_str());
            cairo_move_to(cr,45,68);
            cairo_line_to(cr,550,68);
            cairo_set_line_width(cr,0.5);
            cairo_stroke(cr);
            cairo_set_font_size(cr,10);
            cairo_move_to(cr,280,810);
            cairo_show_text(cr,("Page "+to_string(number)).c_str());
            cairo_set_font_size(cr,12);
            y=94;
        };
        auto emitLine=[&](const string& text){
            if(y>778) startPage();
            cairo_move_to(cr,45,y);
            cairo_show_text(cr,text.c_str());
            y+=20;
        };
        startPage();
        forEachLine([&](const string& line){
            string part;
            // UTF-8の継続バイトでは分割せず、フォントの実際の幅で折り返す。
            for(size_t i=0;i<line.size();){
                size_t end=i+1;
                while(end<line.size() && (line[end]&0xc0)==0x80) ++end;
                string glyph=line.substr(i,end-i);
                i=end;
                cairo_text_extents_t ext{};
                cairo_text_extents(cr,(part+glyph).c_str(),&ext);
                check(!cairo_status(cr),"本文の文字を描画できません");
                if(ext.x_advance>500 && !part.empty()){
                    // 行頭の句読点を避け、直前の文字と一緒に次の行へ送る。
                    size_t split=part.size();
                    if(glyph=="。" || glyph=="、" || glyph=="」" || glyph=="）"){
                        --split;
                        while(split>0 && (part[split]&0xc0)==0x80) --split;
                    }
                    emitLine(part.substr(0,split));
                    part.erase(0,split);
                }
                part+=glyph;
            }
            emitLine(part);
        });
    }else{
        cairo_set_font_size(cr,12);
        int y=54;
        forEachLine([&](const string& line){
            if(y>800 || line=="\f"){cairo_show_page(cr);y=54;}
            if(line=="\f") return;
            cairo_text_extents_t box{};
            cairo_text_extents(cr,line.c_str(),&box);
            check(box.width<=505,"行が長すぎます。改行してください");
            cairo_move_to(cr,45,y);
            cairo_show_text(cr,line.c_str());
            y+=20;
        });
    }
    cairo_show_page(cr);
    cairo_surface_finish(page.get());
    check(!cairo_status(cr) && !cairo_surface_status(page.get()),"PDF保存失敗");
    return out.finish();
}
PLUGIN("hajimu_pdf",API("帳票","report",writePdf,3),API("作成","write",writePdf,2))
