#define PACKAGE_VERSION "0.4.0"
#include "common.hpp"
#include "output.hpp"
#include <cairo-pdf.h>
#include <cairo-svg.h>
#include <climits>
static cairo_status_t emit(void* out,const unsigned char* data,unsigned int count){
    try { static_cast<Output*>(out)->append(reinterpret_cast<const char*>(data),count); }
    catch(...){ return CAIRO_STATUS_WRITE_ERROR; }
    return CAIRO_STATUS_SUCCESS;
}
// Cairoの書き込みcallbackで予算を監視する。上限を超えても一時ファイルだけが消える。
struct ReportOutput {
    Output& file;
    size_t written=0,limit;
    bool limitExceeded=false;
};
static cairo_status_t emitBoundedReport(void* ptr,const unsigned char* bytes,unsigned int count){
    auto& state=*static_cast<ReportOutput*>(ptr);
    if(state.written>state.limit||count>state.limit-state.written){
        state.limitExceeded=true;
        return CAIRO_STATUS_WRITE_ERROR;
    }
    try{
        state.file.append(reinterpret_cast<const char*>(bytes),count);
        state.written+=count;
        return CAIRO_STATUS_SUCCESS;
    }catch(...){return CAIRO_STATUS_WRITE_ERROR;}
}
// glyph index 0は欠落字。選択されたフォントで描けない字を代替記号にしない。
static void requireReportGlyphs(cairo_t* cr,const string& text){
    if(text.empty())return;
    check(text.size()<=65536,"1行のUTF-8予算超過");
    cairo_glyph_t* raw=nullptr;int count=0;
    auto status=cairo_scaled_font_text_to_glyphs(cairo_get_scaled_font(cr),0,0,text.data(),
                                                   int(text.size()),&raw,&count,nullptr,nullptr,nullptr);
    unique_ptr<cairo_glyph_t,decltype(&cairo_glyph_free)> glyphs(raw,cairo_glyph_free);
    check(status==CAIRO_STATUS_SUCCESS,"本文をグリフに変換できません");
    for(int i=0;i<count;++i)check(raw[i].index!=0,"選択フォントに対応文字がありません");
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
static cairo_status_t readPng(void* input,unsigned char* data,unsigned count){
    return static_cast<ifstream*>(input)->read(reinterpret_cast<char*>(data),count)
        ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_READ_ERROR;
}
static shared_ptr<cairo_surface_t> loadImage(const string& path){
    ifstream file(fs::u8path(path),ios::binary);
    unsigned char header[24];
    check(file.read(reinterpret_cast<char*>(header),24) &&
          !memcmp(header,"\x89PNG\r\n\x1a\n\0\0\0\rIHDR",16),"PNGを確認してください / invalid PNG");
    auto dimension=[&](int i){
        unsigned v=0;
        for(int j=0;j<4;j++) v=(v<<8)|header[i+j];
        return v;
    };
    unsigned w=dimension(16),h=dimension(20);
    check(w && h && w<=8192 && h<=8192 && w*h<=20000000,"画像サイズ超過 / PNG dimensions");
    file.seekg(0);
    shared_ptr<cairo_surface_t> image(cairo_image_surface_create_from_png_stream(readPng,&file),cairo_surface_destroy);
    check(!cairo_surface_status(image.get()),"PNG読込失敗 / PNG decode failed");
    return image;
}
template<bool rich=false,bool bounded=false> static Value writePdf(int argc,Args a){
    string path=str(a[0]);
    bool report=argc>=3,configured=argc==4||bounded;
    int pageLimit=bounded?integer(a[4],1,256):INT_MAX;
    size_t byteLimit=bounded?size_t(integer(a[5],1024,64*1024*1024)):SIZE_MAX;
    size_t textBudget=16*1024*1024;
    int paperW=595,paperH=842,left=45,right=45,top=36,bottom=32,size=12;
    bool landscape=false;
#ifdef __APPLE__
    string font="Hiragino Sans";
#else
    string font="Noto Sans CJK JP";
#endif
#ifdef _WIN32
    // 厳密な帳票だけ、Windowsの標準日本語フォントを既定にする。
    // 既存の帳票・図面の文字幅は変更しない。明示指定も上書きしない。
    if constexpr(bounded) font="Yu Gothic";
#endif
    if(configured){
        auto& opts=a[2];
        for(int i=0;i<len(opts);i++){
            auto& p=at(opts,i);
            check(len(p)==2,"[key,value]");
            string k=str(at(p,0));
            auto& v=at(p,1);
            if(k=="paper" || k=="用紙"){
                if(v.type==VALUE_ARRAY){
                    check(len(v)==2,"[width,height]");
                    paperW=integer(at(v,0),200,3000);
                    paperH=integer(at(v,1),200,3000);
                } else {
                    static const map<string,pair<int,int>> sizes={
                        {"A3",{842,1191}},{"A4",{595,842}},{"A5",{420,595}},{"Letter",{612,792}},{"Legal",{612,1008}}};
                    auto it=sizes.find(str(v));
                    check(it!=sizes.end(),"用紙不正 / unknown paper");
                    paperW=it->second.first; paperH=it->second.second;
                }
            } else if(k=="orientation" || k=="向き"){
                string s=str(v);
                landscape=s=="landscape" || s=="横";
                check(landscape || s=="portrait" || s=="縦","向き不正 / orientation");
            } else if(k=="margin" || k=="余白"){
                if(v.type==VALUE_ARRAY){
                    check(len(v)==4,"[top,right,bottom,left]");
                    top=integer(at(v,0),0,3000);
                    right=integer(at(v,1),0,3000);
                    bottom=integer(at(v,2),0,3000);
                    left=integer(at(v,3),0,3000);
                } else top=right=bottom=left=integer(v,0,3000);
            } else if(k=="size" || k=="文字サイズ") size=integer(v,6,48);
            else if(k=="font" || k=="フォント"){
                font=str(v);
                check(!font.empty() && font.size()<=128 && font.find_first_of("\r\n")==string::npos,"フォント名不正 / invalid font");
            } else throw runtime_error("未知の設定 / unknown layout option");
        }
        if(landscape) swap(paperW,paperH);
    }
    const int usable=paperW-left-right;
    const int start=top+46+size,limit=paperH-bottom-20;
    const int cellSize=configured?size:10,cellStep=cellSize+6;
    check(usable>=max(100,size*2) && limit-start>=max(64,2*size+16),"余白過大 / insufficient page area");
    string title=report?str(a[1]):"";
    const auto& body=a[bounded?3:argc-1];
    int bodySize=len(body);
    check(bodySize>0&&(!bounded||bodySize<=100000),"本文が空または件数上限超過");
    auto forEachLine=[&](auto f){
        for(int i=0;i<bodySize;i++) eachLogicalLine(str(at(body,i)),f);
    };
    Output out(path);
    ReportOutput reportOutput{out,0,byteLimit};
    shared_ptr<cairo_surface_t> page(cairo_pdf_surface_create_for_stream(bounded?emitBoundedReport:emit,
        bounded?static_cast<void*>(&reportOutput):static_cast<void*>(&out),paperW,paperH),cairo_surface_destroy);
    shared_ptr<cairo_t> ctx(cairo_create(page.get()),cairo_destroy);
    auto cr=ctx.get();
    cairo_select_font_face(cr,font.c_str(),CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
    if(report){
        check(!title.empty(),"表題が空です");
        cairo_pdf_surface_set_metadata(page.get(),CAIRO_PDF_METADATA_TITLE,title.c_str());
        int number=0,y=0;
        auto startPage=[&]{
            check(number<pageLimit,"帳票のページ数上限");
            if(number){
                cairo_show_page(cr);
                if constexpr(bounded) check(!reportOutput.limitExceeded,"PDF出力バイト数上限");
                check(!cairo_status(cr)&&!cairo_surface_status(page.get()),"途中ページの保存失敗");
            }
            ++number;
            cairo_set_font_size(cr,18);
            if constexpr(bounded) requireReportGlyphs(cr,title);
            cairo_text_extents_t ext{};
            cairo_text_extents(cr,title.c_str(),&ext);
            check(ext.width<=usable-5,"表題が長すぎます");
            cairo_move_to(cr,left,top+18);
            cairo_show_text(cr,title.c_str());
            cairo_move_to(cr,left,top+32);
            cairo_line_to(cr,paperW-right,top+32);
            cairo_set_line_width(cr,0.5);
            cairo_stroke(cr);
            cairo_set_font_size(cr,10);
            cairo_move_to(cr,left+usable/2-17,paperH-bottom-(configured?4:0));
            cairo_show_text(cr,("Page "+to_string(number)).c_str());
            cairo_set_font_size(cr,size);
            y=start;
        };
        auto emitLine=[&](const string& text){
            if(y>limit-size) startPage();
            if constexpr(bounded) requireReportGlyphs(cr,text);
            cairo_move_to(cr,left,y);
            cairo_show_text(cr,text.c_str());
            y+=size+8;
        };
        startPage();
        auto wrap=[&](const string& line,double width,auto emitPart){
            if constexpr(bounded){
                check(line.size()<=65536&&line.size()<=textBudget,"本文の文字量上限");
                textBudget-=line.size();
                requireReportGlyphs(cr,line);
            }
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
                if(ext.x_advance>width && !part.empty()){
                    // 行頭の句読点を避け、直前の文字と一緒に次の行へ送る。
                    size_t split=part.size();
                    if(glyph=="。" || glyph=="、" || glyph=="」" || glyph=="）"){
                        --split;
                        while(split>0 && (part[split]&0xc0)==0x80) --split;
                    }
                    emitPart(part.substr(0,split));
                    part.erase(0,split);
                }
                part+=glyph;
            }
            emitPart(part);
        };
        auto paragraph=[&](const string& line){wrap(line,usable-5,emitLine);};
        if(!rich) forEachLine(paragraph);
        else for(int i=0;i<bodySize;i++){
            auto& block=at(body,i);
            int count=len(block);
            string kind=str(at(block,0));
            if(kind=="text" || kind=="本文"){
                check(count==2,"[text, string]");
                eachLogicalLine(str(at(block,1)),paragraph);
            } else if(kind=="at" || kind=="座標文字"){
                check(count==4 || count==5,"[at,x,baseline,text,size?]");
                double px=num(at(block,1)),py=num(at(block,2));
                string text=str(at(block,3));
                check(!text.empty() && text.find_first_of("\r\n")==string::npos,"単一行 / single line");
                cairo_save(cr);
                cairo_set_font_size(cr,count==5?integer(at(block,4),6,96):size);
                if constexpr(bounded){
                    check(text.size()<=textBudget,"本文の文字量上限");textBudget-=text.size();
                    requireReportGlyphs(cr,text);
                }
                cairo_text_extents_t ext{};
                cairo_text_extents(cr,text.c_str(),&ext);
                check(px>=0 && py>=0 && px<=paperW && py<=paperH &&
                      px+ext.x_bearing>=0 && py+ext.y_bearing>=0 &&
                      px+ext.x_bearing+ext.width<=paperW && py+ext.y_bearing+ext.height<=paperH,
                      "文字が用紙外 / text outside page");
                cairo_move_to(cr,px,py);
                cairo_show_text(cr,text.c_str());
                cairo_restore(cr);
            } else if(kind=="rule" || kind=="罫線"){
                check(count==5 || count==6,"[rule,x1,y1,x2,y2,width?]");
                double x1=num(at(block,1)),y1=num(at(block,2)),x2=num(at(block,3)),y2=num(at(block,4));
                double weight=count==6?num(at(block,5)):1;
                check(weight>=.1 && weight<=24 && (x1!=x2 || y1!=y2),"罫線不正 / invalid rule");
                cairo_save(cr);
                cairo_set_line_width(cr,weight);
                check(min(x1,x2)>=0 && min(y1,y2)>=0 && max(x1,x2)<=paperW && max(y1,y2)<=paperH,
                      "罫線が用紙外 / rule outside page");
                cairo_move_to(cr,x1,y1);
                cairo_line_to(cr,x2,y2);
                double l,t,r,b;
                cairo_stroke_extents(cr,&l,&t,&r,&b);
                check(l>=0 && t>=0 && r<=paperW && b<=paperH,"罫線が用紙外 / stroke outside page");
                cairo_stroke(cr);
                cairo_restore(cr);
            } else if(kind=="page" || kind=="改ページ"){
                check(count==1,"[page]");
                startPage();
            } else if(kind=="image" || kind=="画像"){
                check(count==2 || count==3,"[image, path, optional width]");
                int width=count==3?integer(at(block,2),1,usable):usable;
                auto image=loadImage(str(at(block,1)));
                double w=cairo_image_surface_get_width(image.get()),h=cairo_image_surface_get_height(image.get());
                double scale=min(width/w,(limit-start-16)/h);
                if(y+ceil(h*scale)>limit) startPage();
                cairo_save(cr);
                cairo_translate(cr,left+(usable-w*scale)/2,y-size);
                cairo_scale(cr,scale,scale);
                cairo_set_source_surface(cr,image.get(),0,0);
                cairo_paint(cr);
                cairo_restore(cr);
                y+=int(ceil(h*scale))+14;
            } else if(kind=="table" || kind=="表"){
                check(count==3,"[table, headers, rows]");
                auto& headers=at(block,1);
                auto& rows=at(block,2);
                int columns=len(headers);
                check(columns>=1 && columns<=12 && len(rows)>0&&(!bounded||len(rows)<=100000),"表は1〜12列、行数予算あり");
                double width=double(usable)/columns;
                check(width>=cellSize*2+10,"セル幅不足 / narrow columns");
                struct Row {
                    vector<vector<string>> cells;
                    int height=0;
                };
                auto layout=[&](const Value& values){
                    check(len(values)==columns,"列数不一致 / column count mismatch");
                    Row row;
                    for(int col=0;col<columns;col++){
                        row.cells.emplace_back();
                        eachLogicalLine(scalar(at(values,col)),[&](const string& line){
                            wrap(line,width-10,[&](const string& part){
                                auto& cell=row.cells.back();
                                check(cell.size()<42,"セルが長すぎます / oversized cell");
                                cell.push_back(part);
                                row.height=max(row.height,int(cell.size())*cellStep+8);
                            });
                        });
                    }
                    return row;
                };
                auto draw=[&](const Row& row,bool header){
                    cairo_save(cr);
                    for(int col=0;col<columns;col++){
                        double x=left+width*col;
                        cairo_rectangle(cr,x,y-size,width,row.height);
                        if(header){
                            cairo_set_source_rgb(cr,.86,.92,.94);
                            cairo_fill_preserve(cr);
                        }
                        cairo_set_source_rgb(cr,.47,.56,.61);
                        cairo_stroke(cr);
                        cairo_set_source_rgb(cr,.08,.12,.16);
                        int baseline=y-size+cellSize+6;
                        for(auto& part:row.cells[col]){
                            cairo_move_to(cr,x+5,baseline);
                            cairo_show_text(cr,part.c_str());
                            baseline+=cellStep;
                        }
                    }
                    cairo_restore(cr);
                    y+=row.height;
                };
                cairo_set_font_size(cr,cellSize);
                auto header=layout(headers);
                for(int r=0;r<len(rows);r++){
                    auto row=layout(at(rows,r));
                    int pairHeight=header.height+row.height;
                    check(pairHeight<=limit-start,"表の行が長すぎます / row exceeds page");
                    if(!r || y+row.height>limit){
                        if(y+pairHeight>limit) startPage();
                        cairo_set_font_size(cr,cellSize);
                        draw(header,true);
                    }
                    draw(row,false);
                }
                cairo_set_font_size(cr,size);
                y+=12;
            } else throw runtime_error("未知のブロック / unknown block");
        }
    }else{
        cairo_set_font_size(cr,size);
        int y=54;
        forEachLine([&](const string& line){
            if(y>800 || line=="\f"){cairo_show_page(cr);y=54;}
            if(line=="\f") return;
            cairo_text_extents_t box{};
            cairo_text_extents(cr,line.c_str(),&box);
            check(box.width<=505,"行が長すぎます。改行してください");
            cairo_move_to(cr,left,y);
            cairo_show_text(cr,line.c_str());
            y+=size+8;
        });
    }
    cairo_show_page(cr);
    cairo_surface_finish(page.get());
    if constexpr(bounded) check(!reportOutput.limitExceeded,"PDF出力バイト数上限");
    check(!cairo_status(cr) && !cairo_surface_status(page.get()),"PDF保存失敗");
    return out.finish(!bounded);
}
#include "drawing.hpp"
PLUGIN("hajimu_pdf",API("図面文字計測","measure_text_mm",drawing::measureText,2),API("図面作成","drawing_mm",drawing::write<false>,3),
       API("SVG図面作成","drawing_svg",drawing::write<true>,3),API("帳票","report",writePdf<>,3),API("作成","write",writePdf<>,2),
       API("複合帳票","rich_report",writePdf<true>,3),
       API("配置帳票","layout_report",writePdf<true>,4),
       API("予算付き帳票","bounded_layout_report",(writePdf<true,true>),6))
