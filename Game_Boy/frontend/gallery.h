#pragma once

namespace gallery {
struct Album {
    fs::path folder;
    std::wstring name;
    std::vector<fs::path> photos;
};
enum class View { closed, games, grid, photo };
static View view=View::closed;
static std::vector<Album> albums;
static int game=0, photo=0;
static bool failed=false;
static bool open() { return view!=View::closed; }

static fs::path root() { return dataDirectory()/"screenshots"; }

static bool capture(const SaveSlots& saves, const fs::path& rom, const uint32_t* pixels, int player) {
    auto id=saves.front().parent_path().filename();
    if (id.empty()) return false;
    auto dir=root()/id;
    auto name=rom.stem().u8string();
    if (!writeAtomic(dir/"title.txt",{name.begin(),name.end()})) return false;
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    auto stamp=(uint64_t(time.dwHighDateTime)<<32)|time.dwLowDateTime;
    std::error_code error;
    for (int i=0;i<100;++i) {
        auto file=dir/(std::to_string(stamp+i)+(player==0 ? ".bmp" : player==1 ? "-P1.bmp" : "-P2.bmp"));
        if (fs::exists(file,error)) continue;
        return !error && writeBitmap(file,pixels,144);
    }
    return false;
}

static void show() {
    albums.clear();
    game=photo=0;
    view=View::games;
    failed=false;
    try {
        if (!fs::exists(root())) return;
        for (const auto& folder : fs::directory_iterator(root())) {
            if (folder.is_symlink() || !folder.is_directory()) continue;
            Album album{folder.path(),folder.path().filename().wstring(),{}};
            std::ifstream file(folder.path()/"title.txt");
            std::string name;
            if (std::getline(file,name) && !name.empty()) {
                album.name=fs::u8path(name).wstring();
                std::replace(album.name.begin(),album.name.end(),L'_',L' ');
            }
            for (auto& image : fs::directory_iterator(folder.path())) {
                if (!image.is_symlink() && image.is_regular_file() && image.path().extension()==".bmp")
                    album.photos.push_back(image.path());
            }
            if (album.photos.empty()) continue;
            std::sort(album.photos.rbegin(),album.photos.rend());
            albums.push_back(std::move(album));
        }
        std::sort(albums.begin(),albums.end(),[](const Album& a,const Album& b){
            return a.photos.front().filename()>b.photos.front().filename();
        });
    } catch (const std::exception&) { failed=true; }
}

struct Layout {
    int left,right,bottom,columns,rows,capacity,first;
    explicit Layout(RECT area) {
        left=std::max(20,(int(area.right)-900)/2);
        right=area.right-left;
        bottom=area.bottom-64;
        columns=view==View::games ? 1 : std::max(1,(right-left)/188);
        rows=std::max(1,(bottom-100)/(view==View::games ? 82 : 192));
        capacity=columns*rows;
        first=(view==View::games ? game : photo)/capacity*capacity;
    }
    RECT tile(int n) const {
        int width=(right-left+10)/columns, height=view==View::games ? 82 : 192;
        int x=left+(n%columns)*width, y=96+(n/columns)*height;
        return {x,y,x+width-10,y+height-10};
    }
    RECT back() const { return {left,22,left+86,62}; }
    RECT folder() const { return {right-112,22,right,62}; }
    RECT prev() const { return {left,bottom+6,left+100,bottom+44}; }
    RECT next() const { return {right-100,bottom+6,right,bottom+44}; }
};

static void drawImage(HDC dc, const fs::path& path, RECT bounds) {
    constexpr int size=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    std::array<uint32_t,160*144> image;
    if (!file || file.tellg()!=std::streamoff(size+sizeof(image)) ||
        !file.seekg(size).read(reinterpret_cast<char*>(image.data()),sizeof(image))) {
        theme::label(dc,bounds,L"Unavailable",theme::muted,14,false,DT_CENTER);
        return;
    }
    int scale=std::min((bounds.right-bounds.left)/10,(bounds.bottom-bounds.top)/9);
    int w=10*scale,h=9*scale;
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=160;
    info.bmiHeader.biHeight=-144;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,(bounds.left+bounds.right-w)/2,(bounds.top+bounds.bottom-h)/2,w,h,
                  0,0,160,144,image.data(),&info,DIB_RGB_COLORS,SRCCOPY);
}

static int count() { return albums.empty() || view==View::games ? int(albums.size()) : int(albums[game].photos.size()); }
static int& selection() { return view==View::games ? game : photo; }
static int step(const Layout& layout) { return view==View::photo ? 1 : layout.capacity; }

static void draw(HDC dc, RECT area) {
    using namespace theme;
    Layout layout(area);
    int x=layout.left,end=layout.right,y=layout.bottom;
    box(dc,area,canvas);
    button(dc,layout.back(),L"‹  Back");
    button(dc,layout.folder(),L"Open folder");
    label(dc,{x+98,18,end-122,66},view==View::games ? L"Gallery" : albums[game].name,text,22,true,DT_CENTER);
    box(dc,{x,80,end,81},line);
    if (albums.empty()) {
        int mid=area.bottom/2;
        label(dc,{x,mid-34,end,mid},failed ? L"Could not read gallery" : L"No screenshots yet",text,22,true,DT_CENTER);
        label(dc,{x,mid,end,mid+40},L"Press F12 during a game to save a screenshot.",muted,16,false,DT_CENTER);
        return;
    }
    if (view==View::photo) {
        drawImage(dc,albums[game].photos[photo],{x,96,end,y-12});
    } else for (int i=layout.first;i<std::min(count(),layout.first+layout.capacity);++i) {
        auto rect=layout.tile(i-layout.first);
        bool selected=i==selection();
        box(dc,rect,selected ? accent : PtInRect(&rect,pointer) ? hover : panel,8);
        auto color=selected ? ink : text;
        if (view==View::games) {
            auto& album=albums[i];
            drawImage(dc,album.photos.front(),{rect.left+10,rect.top+7,rect.left+76,rect.bottom-7});
            label(dc,{rect.left+90,rect.top,rect.right-98,rect.bottom},album.name,color,18,true);
            label(dc,{rect.right-98,rect.top,rect.right-18,rect.bottom},std::to_wstring(album.photos.size())+L"   ›",color,16,true,DT_RIGHT);
        } else {
            auto& file=albums[game].photos[i];
            drawImage(dc,file,{rect.left+6,rect.top+6,rect.right-6,rect.bottom-30});
            auto stem=file.stem().wstring();
            auto suffix=stem.find(L"-P");
            auto caption=L"Screenshot "+std::to_wstring(count()-i);
            if (suffix!=std::wstring::npos) caption+=L"  ·  "+stem.substr(suffix+1);
            label(dc,{rect.left,rect.bottom-30,rect.right,rect.bottom-2},caption,color,14,true,DT_CENTER);
        }
    }
    int page=step(layout);
    if (selection()>=page) button(dc,layout.prev(),L"‹  Previous");
    if (selection()/page<(count()-1)/page) button(dc,layout.next(),L"Next  ›");
    label(dc,{x+102,y+6,end-102,y+44},std::to_wstring(selection()+1)+L"  /  "+std::to_wstring(count()),muted,16,false,DT_CENTER);
}

static void back() {
    view=view==View::photo ? View::grid : view==View::grid ? View::games : View::closed;
}
static void enter() {
    if (albums.empty()) return;
    if (view==View::games) { view=View::grid; photo=0; }
    else if (view==View::grid) view=View::photo;
}
static void handle(HWND window,UINT message,WPARAM key,LPARAM data) {
    RECT area{};
    GetClientRect(window,&area);
    Layout layout(area);
    int amount=0;
    if (message==WM_LBUTTONDOWN || message==WM_MOUSEMOVE) {
        POINT p{LOWORD(data),HIWORD(data)};
        bool click=message==WM_LBUTTONDOWN;
        bool hot=true;
        auto inside=[&](RECT r){return PtInRect(&r,p)!=0;};
        if (inside(layout.back())) { if (click) back(); }
        else if (inside(layout.folder())) {
            if (click) {
                auto folder=view==View::games ? root() : albums[game].folder;
                std::error_code error;
                fs::create_directories(folder,error);
                if (error || reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",folder.c_str(),nullptr,nullptr,SW_SHOW))<=32)
                    MessageBoxW(window,L"Could not open the screenshot folder.",L"Gallery",MB_ICONERROR);
            }
        } else if (selection()>=step(layout) && inside(layout.prev())) amount=-step(layout);
        else if (count() && selection()/step(layout)<(count()-1)/step(layout) && inside(layout.next())) amount=step(layout);
        else {
            hot=false;
            if (view!=View::photo) for (int i=layout.first;i<std::min(count(),layout.first+layout.capacity);++i) {
                if (!inside(layout.tile(i-layout.first))) continue;
                hot=true;
                if (click) { selection()=i; enter(); }
                break;
            }
        }
        if (!click) {
            if (theme::pointer.x==p.x && theme::pointer.y==p.y) return;
            theme::pointer=p;
            SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(hot ? 32649 : 32512)));
            amount=0;
        }
    } else if (message==WM_MOUSEWHEEL) amount=GET_WHEEL_DELTA_WPARAM(key)>0 ? -1 : 1;
    else if (message==WM_KEYDOWN) {
        switch(key) {
            case VK_ESCAPE: case VK_BACK: if (!(data&(1LL<<30))) back(); break;
            case VK_RETURN: if (!(data&(1LL<<30))) enter(); break;
            case VK_LEFT: amount=-1; break;
            case VK_RIGHT: amount=1; break;
            case VK_UP: amount=view==View::grid ? -layout.columns : -1; break;
            case VK_DOWN: amount=view==View::grid ? layout.columns : 1; break;
            case VK_PRIOR: amount=-step(layout); break;
            case VK_NEXT: amount=step(layout); break;
            case 'G': if ((GetKeyState(VK_CONTROL)&0x8000) && !(data&(1LL<<30))) view=View::closed; break;
        }
    }
    if (amount && count()) selection()=std::clamp(selection()+amount,0,count()-1);
    InvalidateRect(window,nullptr,FALSE);
}
}
