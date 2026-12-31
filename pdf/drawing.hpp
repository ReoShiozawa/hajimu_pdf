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
    void path(const Value& segments, const string& paint) {
        check(paint == "stroke" || paint == "fill" || paint == "both", "描画方法はstroke/fill/bothです");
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
        if (paint == "both") cairo_fill_preserve(cr);
        if (paint == "fill") cairo_fill(cr);
        else { strokeStyle(); cairo_stroke(cr); }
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
        } else if (op == "text" && n == 5) {
            double x=v(1,-1000000,1000000), y=v(2,-1000000,1000000), size=v(3,0.1,100);
            auto text = str(at(cmd,4));
            check(text.size() <= 4096 && text.find_first_of("\r\n") == string::npos,
                  "文字列は改行なし4096バイト以内です");
            cairo_set_font_size(cr,size/ratio);
            cairo_move_to(cr,x,y);
            cairo_show_text(cr,text.c_str());
            cairo_new_path(cr);
        } else throw runtime_error("未知の図面命令、引数または図枠の対応が不正です");
        check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "ベクトル描画に失敗しました");
    }
    double red=0, green=0, blue=0;
    Sheet(cairo_t* c, double w, double h, size_t& limit): cr(c), pageW(w), pageH(h), budget(limit) {}
};

static Value write(int, Args a) {
    const auto& paper = a[1];
    check(len(paper)==2,"[用紙幅mm, 用紙高さmm]が必要です");
    double w=bounded(at(paper,0),1,2000),h=bounded(at(paper,1),1,2000);
    const auto& pages = a[2];
    int n=len(pages);
    check(n>=1 && n<=256,"1〜256ページを指定してください");
    Output out(str(a[0]));
    unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface(
        cairo_pdf_surface_create_for_stream(emit,&out,w*pointsPerMM,h*pointsPerMM),cairo_surface_destroy);
    size_t remaining=200000;
    for (int i=0; i<n; ++i) {
        const auto& ops=at(pages,i);
        int m=len(ops);
        check(m > 0, "ページに命令がありません");
        unique_ptr<cairo_t,decltype(&cairo_destroy)> ctx(cairo_create(surface.get()),cairo_destroy);
        auto* cr=ctx.get();
        cairo_scale(cr,pointsPerMM,pointsPerMM);
        cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
#ifdef __APPLE__
        cairo_select_font_face(cr,"Hiragino Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#else
        cairo_select_font_face(cr,"Noto Sans CJK JP",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
#endif
        Sheet sheet(cr,w,h,remaining);
        for(int j=0;j<m;++j) sheet.command(at(ops,j));
        check(!sheet.inView,"end_viewがありません");
        cairo_show_page(cr);
        check(cairo_status(cr)==CAIRO_STATUS_SUCCESS,"ページ保存に失敗しました");
    }
    cairo_surface_finish(surface.get());
    check(cairo_surface_status(surface.get())==CAIRO_STATUS_SUCCESS,"PDF保存に失敗しました");
    return out.finish(false); // 失敗時や名前の衝突時に既存の成果物を変更しない
}
}
