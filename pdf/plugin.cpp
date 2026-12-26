#include "common.hpp"
#include "output.hpp"
#include <cairo-pdf.h>
static cairo_status_t emit(void* out,const unsigned char* data,unsigned int count){
    try { static_cast<Output*>(out)->append(reinterpret_cast<const char*>(data),count); }
    catch(...){ return CAIRO_STATUS_WRITE_ERROR; }
    return CAIRO_STATUS_SUCCESS;
}
static Value writePdf(int,Args a){
    string path=str(a[0]);
    vector<string> lines;
    for(int i=0;i<len(a[1]);i++) lines.push_back(str(at(a[1],i)));
    check(!lines.empty(),"本文が空です");
    Output out(path);
    shared_ptr<cairo_surface_t> page(cairo_pdf_surface_create_for_stream(emit,&out,595,842),cairo_surface_destroy);
    shared_ptr<cairo_t> ctx(cairo_create(page.get()),cairo_destroy);
    auto cr=ctx.get();
#ifdef __APPLE__
    cairo_select_font_face(cr,"Hiragino Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#else
    cairo_select_font_face(cr,"Noto Sans CJK JP",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#endif
    cairo_set_font_size(cr,12);
    int y=54;
    for(auto& line:lines){
        if(y>800 || line=="\f"){cairo_show_page(cr);y=54;}
        if(line=="\f") continue;
        cairo_text_extents_t box{};
        cairo_text_extents(cr,line.c_str(),&box);
        check(box.width<=505,"行が長すぎます。改行してください");
        cairo_move_to(cr,45,y);
        cairo_show_text(cr,line.c_str());
        y+=20;
    }
    cairo_show_page(cr);
    cairo_surface_finish(page.get());
    check(!cairo_status(cr) && !cairo_surface_status(page.get()),"PDF保存失敗");
    return out.finish();
}
PLUGIN("hajimu_pdf",API("作成","write",writePdf,2))
