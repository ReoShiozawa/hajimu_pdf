// 帳票の自動余白やヘッダを入れず、紙面上のmm座標からベクトルPDFを作る。
// ユーザー空間は左上原点・右下正。図枠内では形だけを縮尺変換する。
#pragma once
namespace drawing {
constexpr double pointsPerMM = 72.0 / 25.4;
constexpr double radiansPerDegree = 3.14159265358979323846 / 180.0;
static double bounded(const Value& value, double low, double high) {
    double n = num(value);
    check(n >= low && n <= high, "数値が図面の範囲外です");
    return n;
}
struct Sheet {
    cairo_t* cr;
    double pageW, pageH;
    size_t& budget;
    double ratio = 1, weight = 0.25, phase = 0;
    double viewW=0,viewH=0;
    vector<double> dashes;
    bool inView = false;

    void count() {
        check(budget > 0, "図面の要素数制限を超えました");
        --budget;
    }
    // 座標とは別に、線幅・破線・文字高は印刷後の紙面寸法を保つ。
    void strokeStyle() {
        cairo_set_line_width(cr, weight / ratio);
        vector<double> scaled = dashes;
        for (auto& length : scaled) length /= ratio;
        cairo_set_dash(cr, scaled.data(), static_cast<int>(scaled.size()), phase / ratio);
    }
    void trace(const Value& segments) {
        int n = len(segments);
        check(n > 0, "空の輪郭です");
        cairo_new_path(cr);
        bool cursor = false, drawable = false;
        for (int i = 0; i < n; ++i) {
            count();
            const auto& cmd = at(segments, i);
            auto kind = str(at(cmd, 0));
            int arity = len(cmd);
            auto pos = [&](int k) { return bounded(at(cmd,k), -1000000, 1000000); };
            if (kind == "M" && arity == 3) {
                cairo_move_to(cr, pos(1), pos(2));
                cursor = true;
            } else if (kind == "L" && arity == 3 && cursor) {
                cairo_line_to(cr, pos(1), pos(2));
                drawable = true;
            } else if (kind == "C" && arity == 7 && cursor) {
                cairo_curve_to(cr, pos(1), pos(2), pos(3), pos(4), pos(5), pos(6));
                drawable = true;
            } else if (kind == "A" && arity == 6) {
                double cx=pos(1), cy=pos(2), radius=bounded(at(cmd,3),0.000001,1000000);
                double start = bounded(at(cmd,4), -36000, 36000) * radiansPerDegree;
                double sweep = bounded(at(cmd,5), -360, 360) * radiansPerDegree;
                check(sweep != 0, "円弧の角度がゼロです");
                if (sweep > 0) cairo_arc(cr, cx, cy, radius, start, start+sweep);
                else cairo_arc_negative(cr, cx, cy, radius, start, start+sweep);
                cursor = drawable = true;
            } else if (kind == "Z" && arity == 1 && cursor) {
                cairo_close_path(cr);
            } else throw runtime_error("輪郭の要素・引数・開始点を確認してください");
        }
        check(drawable, "輪郭に描く辺がありません");
    }
    void path(const Value& segments,const string& paint) {
        check(paint=="stroke"||paint=="fill"||paint=="both","描画方法はstroke/fill/bothです");
        trace(segments);
        if (paint == "both") cairo_fill_preserve(cr);
        if (paint == "fill") cairo_fill(cr);
        else { strokeStyle(); cairo_stroke(cr); }
    }
    // Cairoの選択フォントにない文字を、黙って豆腐にせず明示的に拒否する。
    void checkGlyphs(const string& text){
        cairo_glyph_t* raw=nullptr;int n=0;
        auto status=cairo_scaled_font_text_to_glyphs(cairo_get_scaled_font(cr),0,0,text.c_str(),
            static_cast<int>(text.size()),&raw,&n,nullptr,nullptr,nullptr);
        unique_ptr<cairo_glyph_t,decltype(&cairo_glyph_free)> glyphs(raw,cairo_glyph_free);
        check(status==CAIRO_STATUS_SUCCESS,"図面文字の変換に失敗しました");
        for(int i=0;i<n;++i)check(raw[i].index!=0,"選択フォントに図面文字がありません");
    }
    void hatch(const Value& segments,double pitch,double angle){
        // 断面輪郭の偶奇クリップ。モデル縮尺とは独立に紙面上の間隔を保つ。
        cairo_save(cr);
        trace(segments);
        cairo_clip(cr);
        cairo_rotate(cr,angle*radiansPerDegree);
        double l,t,r,b;
        cairo_clip_extents(cr,&l,&t,&r,&b);
        double gap=pitch/ratio;
        double first=ceil(t/gap)*gap,count=floor((b-first)/gap)+1;
        check(isfinite(count)&&count<=20000,"ハッチの本数制限");
        strokeStyle();
        cairo_set_dash(cr,nullptr,0,0);
        for(int i=0;i<count;++i){
            this->count();double y=first+i*gap;
            cairo_move_to(cr,l,y);cairo_line_to(cr,r,y);
        }
        cairo_stroke(cr);cairo_restore(cr);
    }
    void dimension(double x1,double y1,double x2,double y2,double offset,double arrow,double size,const string& label){
        check(abs(offset)>0.001&&label.size()<=256&&!label.empty()&&label.find_first_of("\r\n")==string::npos,"寸法ラベル・オフセット不正");
        double length=hypot(x2-x1,y2-y1),a=arrow/ratio;
        check(length>=a*4,"寸法線が矢印に対して短すぎます");
        double angle=atan2(y2-y1,x2-x1),gap=1.0/ratio,off=offset/ratio;
        cairo_save(cr);cairo_translate(cr,x1,y1);cairo_rotate(cr,angle);strokeStyle();
        cairo_set_dash(cr,nullptr,0,0);
        double direction=off>0?1.0:-1.0;
        // 補助線は輪郭に重ならないよう紙面1mmを離し、寸法線を1mm越える。
        check(abs(off)>2*gap,"補助線の余白不足");
        for(double x:{0.0,length}){
            cairo_move_to(cr,x,direction*gap);cairo_line_to(cr,x,off+direction*gap);
        }
        cairo_move_to(cr,0,off);cairo_line_to(cr,length,off);cairo_stroke(cr);
        for(double x:{0.0,length}){
            double sign=x==0?1:-1;
            cairo_move_to(cr,x,off);cairo_line_to(cr,x+sign*a,off-a*0.25);cairo_line_to(cr,x+sign*a,off+a*0.25);
            cairo_close_path(cr);cairo_fill(cr);
        }
        cairo_translate(cr,length/2,off);if(angle>3.141592653589793/2||angle< -3.141592653589793/2)cairo_rotate(cr,3.141592653589793);
        cairo_set_font_size(cr,size/ratio);
        checkGlyphs(label);
        cairo_text_extents_t ext{};cairo_text_extents(cr,label.c_str(),&ext);
        check(ext.width+2*a<=length,"寸法ラベルが寸法線に対して長すぎます");
        cairo_move_to(cr,-ext.x_bearing-ext.width/2,-gap-ext.y_bearing-ext.height);cairo_show_text(cr,label.c_str());
        cairo_new_path(cr);cairo_restore(cr);
    }
    void command(const Value& cmd) {
        count();
        const auto op = str(at(cmd,0));
        const int n = len(cmd);
        auto v = [&](int k, double low, double high) { return bounded(at(cmd,k),low,high); };
        if (op == "view" && n == 6 && !inView) {
            double x=v(1,0,pageW), y=v(2,0,pageH), w=v(3,0.001,pageW), h=v(4,0.001,pageH);
            check(x+w <= pageW+1e-9 && y+h <= pageH+1e-9, "図枠が用紙を越えています");
            ratio = v(5,0.0001,1000);
            cairo_save(cr);
            cairo_rectangle(cr,x,y,w,h);
            cairo_clip(cr);
            cairo_translate(cr,x,y);
            cairo_scale(cr,ratio,ratio);
            viewW=w/ratio;viewH=h/ratio;
            inView = true;
        } else if (op == "end_view" && n == 1 && inView) {
            cairo_restore(cr);
            ratio=1;
            inView=false;
            // スタイルはページ内で持続。色はCairoの保存状態に含まれるため再設定する。
            cairo_set_source_rgb(cr,red,green,blue);
        } else if (op == "width" && n == 2) {
            weight = v(1,0.01,50);
        } else if (op == "rgb" && n == 4) {
            red = v(1,0,1); green = v(2,0,1); blue = v(3,0,1);
            cairo_set_source_rgb(cr,red,green,blue);
        } else if (op == "dash" && n == 3) {
            const auto& lengths = at(cmd,1);
            int k = len(lengths);
            check(k <= 32, "破線パターンが長すぎます");
            dashes.clear();
            for (int i=0;i<k;++i) dashes.push_back(bounded(at(lengths,i),0.01,1000));
            phase = v(2,-1000,1000);
        } else if (op == "path" && n == 3) {
            path(at(cmd,1),str(at(cmd,2)));
        } else if (op == "hatch" && n == 4) {
            hatch(at(cmd,1),v(2,0.1,1000),v(3,-360,360));
        } else if (op == "dimension" && n == 9) {
            dimension(v(1,-1000000,1000000),v(2,-1000000,1000000),v(3,-1000000,1000000),v(4,-1000000,1000000),
                v(5,-1000,1000),v(6,0.1,50),v(7,0.1,100),str(at(cmd,8)));
        } else if ((op == "text" || op == "text_checked") && n == 5) {
            double x=v(1,-1000000,1000000), y=v(2,-1000000,1000000), size=v(3,0.1,100);
            auto text = str(at(cmd,4));
            check(text.size() <= 4096 && text.find_first_of("\r\n") == string::npos,
                  "文字列は改行なし4096バイト以内です");
            cairo_set_font_size(cr,size/ratio);
            checkGlyphs(text);
            if(op=="text_checked"){
                cairo_text_extents_t ext{};cairo_text_extents(cr,text.c_str(),&ext);
                const double w=inView?viewW:pageW,h=inView?viewH:pageH;
                check(x+ext.x_bearing>=-1e-9&&y+ext.y_bearing>=-1e-9&&
                      x+ext.x_bearing+ext.width<=w+1e-9&&y+ext.y_bearing+ext.height<=h+1e-9,
                      "文字が紙面または図枠外です");
            }
            cairo_move_to(cr,x,y);
            cairo_show_text(cr,text.c_str());
            cairo_new_path(cr);
        } else throw runtime_error("未知の図面命令、引数または図枠の対応が不正です");
        check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "ベクトル描画に失敗しました");
    }
    double red=0, green=0, blue=0;
    Sheet(cairo_t* c, double w, double h, size_t& limit): cr(c), pageW(w), pageH(h), budget(limit) {}
};

static void drawingFont(cairo_t* cr){
#ifdef __APPLE__
    cairo_select_font_face(cr,"Hiragino Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#else
    cairo_select_font_face(cr,"Noto Sans CJK JP",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#endif
}
// 紙面mmでの実フォントink boundsとadvance。描画と同じCairoフォントを使用する。
static Value measureText(int,Args a){
    auto text=str(a[0]);
    check(text.size()<=4096&&text.find_first_of("\r\n")==string::npos,"文字列は単一行4096バイト以内");
    double size=bounded(a[1],0.1,100);
    unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface(
        cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,nullptr),cairo_surface_destroy);
    unique_ptr<cairo_t,decltype(&cairo_destroy)> ctx(cairo_create(surface.get()),cairo_destroy);
    cairo_scale(ctx.get(),pointsPerMM,pointsPerMM);drawingFont(ctx.get());cairo_set_font_size(ctx.get(),size);
    size_t budget=0;Sheet sheet(ctx.get(),0,0,budget);sheet.checkGlyphs(text);
    cairo_text_extents_t ext{};cairo_text_extents(ctx.get(),text.c_str(),&ext);
    check(cairo_status(ctx.get())==CAIRO_STATUS_SUCCESS,"フォント計測失敗");
    auto result=hajimu_array();
    for(double val:{ext.x_bearing,ext.y_bearing,ext.width,ext.height,ext.x_advance})hajimu_array_push(&result,hajimu_number(val));
    return result;
}
static void renderSheet(cairo_surface_t* surface,double w,double h,const Value& ops,size_t& remaining){
    int m=len(ops);
    check(m>0,"ページに命令がありません");
    unique_ptr<cairo_t,decltype(&cairo_destroy)> ctx(cairo_create(surface),cairo_destroy);
    auto* cr=ctx.get();
    cairo_scale(cr,pointsPerMM,pointsPerMM);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    drawingFont(cr);
    Sheet sheet(cr,w,h,remaining);
    for(int j=0;j<m;++j) sheet.command(at(ops,j));
    check(!sheet.inView,"end_viewがありません");
    cairo_show_page(cr);
    check(cairo_status(cr)==CAIRO_STATUS_SUCCESS,"ページ保存に失敗しました");
}
template<bool svg=false> static Value write(int, Args a) {
    const auto& paper = a[1];
    check(len(paper)==2,"[用紙幅mm, 用紙高さmm]が必要です");
    double w=bounded(at(paper,0),1,2000),h=bounded(at(paper,1),1,2000);
    int n=svg?1:len(a[2]);
    check(n>=1 && n<=256,"1〜256ページを指定してください");
    Output out(str(a[0]));
    unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface(
        svg?cairo_svg_surface_create_for_stream(emit,&out,w*pointsPerMM,h*pointsPerMM):
        cairo_pdf_surface_create_for_stream(emit,&out,w*pointsPerMM,h*pointsPerMM),cairo_surface_destroy);
    size_t remaining=200000;
    for(int i=0;i<n;++i)renderSheet(surface.get(),w,h,svg?a[2]:at(a[2],i),remaining);
    cairo_surface_finish(surface.get());
    check(cairo_surface_status(surface.get())==CAIRO_STATUS_SUCCESS,"図面保存に失敗しました");
    return out.finish(false);
}
}
