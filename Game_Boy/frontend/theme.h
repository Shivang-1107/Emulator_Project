#pragma once

namespace theme {
constexpr COLORREF canvas=RGB(15,23,25), panel=RGB(28,41,43), hover=RGB(39,56,57);
constexpr COLORREF accent=RGB(179,234,148), ink=RGB(23,45,32), text=RGB(240,245,242);
constexpr COLORREF muted=RGB(168,188,186), line=RGB(50,69,70);

struct Fonts {
    HFONT cache[2][40]{};
    HFONT get(int size, bool bold) {
        auto& font=cache[bold][std::clamp(size,1,39)];
        if (!font) font=CreateFontW(-size,0,0,0,bold ? FW_SEMIBOLD : FW_NORMAL,
            FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        return font;
    }
    ~Fonts() {
        for (auto& group:cache) for (auto font:group) if (font) DeleteObject(font);
    }
};

inline void box(HDC dc, RECT r, COLORREF color, int radius=0) {
    SetDCBrushColor(dc,color);
    auto brush=GetStockObject(DC_BRUSH);
    if (!radius) {
        FillRect(dc,&r,static_cast<HBRUSH>(brush));
        return;
    }
    auto old=SelectObject(dc,brush);
    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
    RoundRect(dc,r.left,r.top,r.right,r.bottom,radius*2,radius*2);
    SelectObject(dc,pen);
    SelectObject(dc,old);
}

inline void label(HDC dc, RECT rect, const std::wstring& value, COLORREF color,
                  int height, bool bold=false, UINT align=DT_LEFT) {
    static Fonts fonts;
    auto previous=SelectObject(dc,fonts.get(height,bold));
    SetTextColor(dc,color);
    DrawTextW(dc,value.c_str(),-1,&rect,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,previous);
}

inline POINT pointer{-1,-1};

inline void button(HDC dc, RECT rect, const std::wstring& value, bool primary=false) {
    bool over=PtInRect(&rect,pointer);
    box(dc,rect,primary ? (over ? RGB(205,250,180) : accent) : (over ? hover : panel),7);
    label(dc,rect,value,primary ? ink : text,15,true,DT_CENTER);
}

inline std::wstring title(const std::filesystem::path& path) {
    auto name=path.stem().wstring();
    std::replace(name.begin(),name.end(),L'_',L' ');
    return name;
}

inline void cartridge(HDC dc, int x, int y, COLORREF color, COLORREF back) {
    box(dc,{x,y,x+30,y+33},color,4);
    box(dc,{x+5,y+4,x+25,y+8},back,2);
    box(dc,{x+5,y+12,x+25,y+25},back,2);
    for (int i=7;i<=22;i+=5) box(dc,{x+i,y+28,x+i+2,y+33},back);
}

struct GameBar {
    int width,height;
    RECT item(int i) const {
        int stride=(width-32)/6;
        return {18+i*stride,height-52,12+(i+1)*stride,height-14};
    }
    int hit(POINT p) const {
        for (int i=0;i<6;i++) {
            auto r=item(i);
            if (PtInRect(&r,p)) return i;
        }
        return -1;
    }
};
}
