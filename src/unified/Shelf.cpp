#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <objidl.h>
#include <gdiplus.h>
#include <xinput.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "Shelf.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include "MenuArt.h"

namespace rnc::unified {
namespace {
namespace fs = std::filesystem;
using namespace Gdiplus;
using namespace winrt::Windows::Data::Json;
using Text = std::wstring;
using Cover = std::unique_ptr<Bitmap>;

struct Element {
    Text type, color, font, value, action, align;
    RectF rect;
    float size = 0;
};
float number(const JsonArray& a, unsigned i) {
    double n = a.GetNumberAt(i);
    if (!std::isfinite(n) || n < -8192 || n > 8192) throw std::runtime_error("Invalid menu coordinate");
    return static_cast<float>(n);
}
Text word(const JsonArray& a, unsigned i) { return Text(a.GetStringAt(i)); }

struct Theme {
    std::map<Text, Color> colors;
    std::map<Text, Text> fonts;
    std::vector<Element> page, card, dialog;
    Text play, setup, select, noPlayer;
    std::map<Text,Text> sources;
    std::map<Text,JsonObject> metrics;
    std::map<Text,std::pair<fs::path,std::string>> sprites;
    float width, height, cw, ch, lift;
    RectF row;
    explicit Theme(const fs::path& path) {
        if (!fs::is_regular_file(path) || fs::file_size(path) > 65536)
            throw std::runtime_error("Missing or oversized shelf.json");
        std::ifstream stream(path, std::ios::binary);
        std::string bytes{std::istreambuf_iterator<char>(stream), {}};
        if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0, 3);
        auto doc = JsonObject::Parse(winrt::to_hstring(bytes));
        for (auto v : doc.GetNamedObject(L"colors"))
            colors.emplace(Text(v.Key()), Color(std::stoul(Text(v.Value().GetString()), nullptr, 16)));
        for (auto v : doc.GetNamedObject(L"fonts"))
            fonts.emplace(Text(v.Key()), Text(v.Value().GetString()));
        auto canvas = doc.GetNamedArray(L"canvas"), r = doc.GetNamedArray(L"shelf"), c = doc.GetNamedArray(L"case");
        width = number(canvas,0); height = number(canvas,1);
        row = RectF(number(r,0),number(r,1),number(r,2),number(r,3));
        cw = number(c,0); ch = number(c,1); lift = number(c,2);
        if (std::min({width,height,row.Width,row.Height,cw,ch,lift}) <= 0 || lift > 2)
            throw std::runtime_error("Invalid shelf dimensions");
        for (auto v:doc.GetNamedObject(L"metrics")) metrics.emplace(Text(v.Key()),v.Value().GetObject());
        for (auto v : doc.GetNamedObject(L"sprites")) {
            auto a=v.Value().GetArray();
            sources[Text(v.Key())]=word(a,2);
            auto file=word(a,0);
            if (file.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")!=Text::npos ||
                fs::path(file).extension()!=L".txd") throw std::runtime_error("Invalid menu dictionary");
            sprites[Text(v.Key())]={file,winrt::to_string(a.GetStringAt(1))};
        }
        play = doc.GetNamedString(L"launch"); setup = doc.GetNamedString(L"setup");
        select = doc.GetNamedString(L"select"); noPlayer = doc.GetNamedString(L"noPlayer");
        auto read = [&](const wchar_t* name, auto& list) {
            for (auto item : doc.GetNamedArray(name)) {
                auto a = item.GetArray();
                Element e;
                e.type = word(a,0); e.color = word(a,1);
                e.rect = RectF(number(a,2),number(a,3),number(a,4),number(a,5));
                unsigned next = 6;
                if (e.type == L"text") {
                    e.font = word(a,6); e.size = number(a,7); e.value = word(a,8);
                    next = 9;
                } else if (e.type != L"box" && e.type != L"image")
                    throw std::runtime_error("Invalid menu element");
                if (a.Size() > next) e.action = word(a,next);
                if (a.Size() > next+1) e.align = word(a,next+1);
                list.push_back(std::move(e));
            }
        };
        read(L"page",page); read(L"card",card); read(L"dialog",dialog);
    }
};

Cover artwork(const fs::path& root, const Title& t) {
    auto load = [](const fs::path& path) -> Cover {
        std::error_code ec;
        if (!fs::is_regular_file(path,ec) || fs::file_size(path,ec) > 32*1024*1024) return {};
        auto image = std::make_unique<Bitmap>(path.c_str());
        if (image->GetLastStatus() != Ok || !image->GetWidth() || !image->GetHeight() ||
            image->GetWidth() > 8192 || image->GetHeight() > 8192) return {};
        return image;
    };
    for (auto ext : {L".png",L".jpg",L".jpeg"})
        if (auto img = load(root / "covers" / (t.key+ext))) return img;
    if (!t.artId.empty()) {
        wchar_t steam[32768]; DWORD size = sizeof steam;
        if (RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath",RRF_RT_REG_SZ,
                         nullptr,steam,&size) == ERROR_SUCCESS)
            if (auto img = load(fs::path(steam)/"appcache/librarycache"/t.artId/"library_600x900.jpg")) return img;
    }
    return {};
}

struct Shelf {
    fs::path root;
    const Selector& ui;
    const std::vector<Slot>& slots;
    const std::vector<Text>& profiles;
    const Locate& locate;
    Theme theme;
    std::vector<Cover> art;
    startup::Pointer pointer;
    std::map<Text,startup::Face> faces;
    Text hover;
    HWND hwnd{};
    size_t index = 0, profile = 0;
    bool dialog = false, done = false, busy = false;
    WORD buttons = 0;
    Text error;
    std::optional<Choice> choice;
    std::exception_ptr failure;
    Shelf(const fs::path& dir, const Selector& menu, const std::vector<Slot>& files,
          const std::vector<Text>& options, const Locate& picker)
        : root(dir), ui(menu), slots(files), profiles(options), locate(picker), theme(dir/"shelf.json") {
        for (size_t i=0; i<slots.size(); ++i) {
            art.push_back(artwork(root,ui.titles[i]));
            if (slots[i].data.empty()) continue;
            for (auto& [role,ref]:theme.sprites) {
                if (theme.sources.at(role)!=ui.titles[i].key) continue;
                auto img=startup::texture(slots[i].data/"models"/ref.first,ref.second);
                if (role==L"pointer") pointer.load(std::move(img));
                else faces[role].load(std::move(img),theme.metrics.at(role));
            }
        }
    }
    float scale(int w,int h) const { return std::min(w/theme.width,h/theme.height); }
    RectF card(size_t i) const {
        float step = theme.row.Width / static_cast<float>(slots.size());
        float factor = std::min(1.f,step/theme.cw) * (i == index ? theme.lift : 1.f);
        float w=theme.cw*factor, h=theme.ch*factor;
        return {theme.row.X+(static_cast<float>(i)+.5f)*step-w/2,
                theme.row.Y+(theme.row.Height-h)/2,w,h};
    }
    void render(Graphics& g, const std::vector<Element>& group, size_t i) const {
        auto& t=ui.titles[i]; auto& slot=slots[i];
        const bool selected=i==index;
        const auto color = [&](Text key) {
            if (key==L"$rim") key=selected ? L"accent" : L"edge";
            return theme.colors.at(key);
        };
        for (const auto& e:group) {
            if (e.action==L"profile" && profiles.empty()) continue;
            auto r=e.rect;
            Color ink=color(e.color);
            if (e.type==L"text" && e.color==L"paper" && !e.action.empty() && e.action==hover) ink=color(L"accent");
            SolidBrush brush(ink);
            if (e.type==L"box") { g.FillRectangle(&brush,r); continue; }
            if (e.type==L"image" && art[i]) {
                auto& img=*art[i];
                ImageAttributes attr;
                ColorMatrix gray = {{{.21f,.21f,.21f,0,0},{.60f,.60f,.60f,0,0},
                                     {.07f,.07f,.07f,0,0},{0,0,0,1,0},{0,0,0,0,1}}};
                if (!slot.ready()) attr.SetColorMatrix(&gray);
                attr.SetWrapMode(WrapModeTileFlipXY);
                float aspect=static_cast<float>(img.GetWidth())/img.GetHeight();
                float w=std::min(r.Width,r.Height*aspect),h=w/aspect;
                r=RectF(r.X+(r.Width-w)/2,r.Y+(r.Height-h)/2,w,h);
                g.DrawImage(&img,r,0,0,static_cast<float>(img.GetWidth()),static_cast<float>(img.GetHeight()),UnitPixel,&attr);
                continue;
            }
            Text value=e.value;
            bool absent=e.type==L"image";
            if (absent) {value=t.label; brush.SetColor(color(L"muted"));}
            else if (value==L"$title") value=t.label;
            else if (value==L"$profile") value=profiles[profile];
            else if (value==L"$heading") value=ui.heading;
            else if (value==L"$hint") value=slot.data.empty()?ui.hint:L"";
            else if (value==L"$status") value=slot.status(ui);
            else if (value==L"$error") value=error;
            else if (value==L"$select") value=slot.data.empty() || !error.empty()?theme.select:L"";
            else if (value==L"$action") value=slot.ready()?(slot.action.empty()?theme.play:slot.action):theme.setup;
            else if (value==L"$instructions")
                value=!slot.data.empty() && !slot.player ? (slot.pending.empty()?theme.noPlayer:slot.pending) : t.instructions;
            if (value.empty()) continue;
            if (!absent && faces.contains(e.font)) {
                const auto& face=faces.at(e.font);
                if (ink.GetR()>0) {
                    auto offset=r;
                    offset.Offset(e.size/20,e.size/16);
                    face.draw(g,value,offset,color(L"black"),e.size,e.align);
                }
                if (face.draw(g,value,r,ink,e.size,e.align)) continue;
            }
            Font font(absent?theme.fonts.at(L"display").c_str():theme.fonts.at(e.font).c_str(),absent?e.rect.Width/7:e.size*.68f,FontStyleRegular,UnitPixel);
            StringFormat fmt;
            fmt.SetAlignment(absent || e.align==L"center"?StringAlignmentCenter:e.align==L"right"?StringAlignmentFar:StringAlignmentNear);
            fmt.SetLineAlignment(StringAlignmentCenter);
            if (!absent && e.align!=L"wrap") fmt.SetFormatFlags(StringFormatFlagsNoWrap);
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            g.DrawString(value.c_str(),-1,&font,r,&fmt,&brush);
        }
    }
    void paint(HDC dc) const {
        RECT client; GetClientRect(hwnd,&client);
        int w=client.right,h=client.bottom;
        if (!w || !h) return;
        Bitmap frame(w,h,PixelFormat32bppPARGB);
        {
            Graphics g(&frame);
            g.Clear(theme.colors.at(L"ink"));
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            float s=scale(w,h);
            g.TranslateTransform((w-theme.width*s)/2,(h-theme.height*s)/2);
            g.ScaleTransform(s,s);
            render(g,theme.page,index);
            for(size_t i=0;i<slots.size();++i) {
                auto save=g.Save(); auto r=card(i);
                g.TranslateTransform(r.X,r.Y); g.ScaleTransform(r.Width/theme.cw,r.Height/theme.ch);
                render(g,theme.card,i); g.Restore(save);
            }
            if (dialog) render(g,theme.dialog,index);
        }
        Graphics screen(dc); screen.DrawImage(&frame,0,0,w,h);
    }
    void action(const Text& name) {
        if (busy || done || name.empty()) return;
        if (name==L"back" || (dialog && name==L"accept" && !slots[index].data.empty() && error.empty())) {
            if (!dialog) done=true;
            dialog=false; error.clear();
        } else if (name==L"folder" || (dialog && name==L"accept")) {
            busy=true;
            error.clear();
            try {
                locate(hwnd,index);
                art[index]=artwork(root,ui.titles[index]);
                dialog=!slots[index].ready();
            } catch (const std::exception& e) { error=winrt::to_hstring(e.what()); dialog=true; }
            busy=false;
        } else if (!dialog) {
            if (name==L"accept") {
                if (!slots[index].ready()) dialog=true;
                else {choice=Choice{index,profile};done=true;}
            } else if (name==L"left") index=(index+slots.size()-1)%slots.size();
            else if (name==L"right") index=(index+1)%slots.size();
            else if (!profiles.empty() && name==L"profile") profile=(profile+1)%profiles.size();
            else if (!profiles.empty() && name==L"previous") profile=(profile+profiles.size()-1)%profiles.size();
        }
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    void mouse(LPARAM pos,bool click) {
        RECT r; GetClientRect(hwnd,&r);
        float s=scale(r.right,r.bottom);
        if (!s || busy) return;
        PointF p((GET_X_LPARAM(pos)-r.right/2.f)/s+theme.width/2,(GET_Y_LPARAM(pos)-r.bottom/2.f)/s+theme.height/2);
        Text over;
        for(auto& e:dialog?theme.dialog:theme.page)
            if (!(e.action==L"profile" && profiles.empty()) && !e.action.empty() && e.rect.Contains(p)) {over=e.action;break;}
        if (hover!=over) {hover=over;InvalidateRect(hwnd,nullptr,FALSE);}
        if (!dialog) for(size_t i=0;i<slots.size();++i) if(card(i).Contains(p)) {
            if(index!=i) {index=i;InvalidateRect(hwnd,nullptr,FALSE);}
            if(click) action(GetKeyState(VK_SHIFT)<0?L"folder":L"accept");
            return;
        }
        if(click) action(over);
    }
    void pad() {
        if (busy || GetForegroundWindow()!=hwnd) return;
        XINPUT_STATE state{};
        if (XInputGetState(0,&state)!=ERROR_SUCCESS) {buttons=0;return;}
        WORD pushed=state.Gamepad.wButtons & ~buttons;
        buttons=state.Gamepad.wButtons;
        if (pushed&XINPUT_GAMEPAD_DPAD_LEFT) action(L"left");
        else if (pushed&XINPUT_GAMEPAD_DPAD_RIGHT) action(L"right");
        else if (pushed&XINPUT_GAMEPAD_RIGHT_SHOULDER) action(L"profile");
        else if (pushed&XINPUT_GAMEPAD_LEFT_SHOULDER) action(L"previous");
        else if (pushed&XINPUT_GAMEPAD_A) action(L"accept");
        else if (pushed&XINPUT_GAMEPAD_B) action(L"back");
        else if (pushed&XINPUT_GAMEPAD_Y) action(L"folder");
    }
    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM key,LPARAM pos) {
        auto self=reinterpret_cast<Shelf*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self=static_cast<Shelf*>(reinterpret_cast<CREATESTRUCTW*>(pos)->lpCreateParams);
            self->hwnd=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (self) try {
            switch(msg) {
            case WM_CLOSE: self->done=true;return 0;
            case WM_TIMER: self->pad();return 0;
            case WM_ERASEBKGND:return 1;
            case WM_PRINTCLIENT:self->paint(reinterpret_cast<HDC>(key));return 0;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                auto dc=BeginPaint(window,&ps);
                self->paint(dc); EndPaint(window,&ps); return 0;
            }
            case WM_MOUSEWHEEL:self->action(GET_WHEEL_DELTA_WPARAM(key)>0?L"left":L"right");return 0;
            case WM_MOUSEMOVE:case WM_LBUTTONUP:self->mouse(pos,msg==WM_LBUTTONUP);return 0;
            case WM_RBUTTONUP:self->action(L"back");return 0;
            case WM_KEYDOWN:
                if ((pos & (1L<<30)) && key!=VK_LEFT && key!=VK_RIGHT) return 0;
                switch(key) {
                case VK_ESCAPE:self->action(L"back");break;
                case VK_LEFT:self->action(L"left");break;
                case VK_RIGHT:self->action(L"right");break;
                case VK_TAB:self->action(GetKeyState(VK_SHIFT)<0?L"previous":L"profile");break;
                case 'F':self->action(L"folder");break;
                case VK_RETURN:self->action(GetKeyState(VK_SHIFT)<0?L"folder":L"accept");break;
                }
                return 0;
            }
        } catch (...) {self->failure=std::current_exception();self->done=true;return 0;}
        return DefWindowProcW(window,msg,key,pos);
    }
    std::optional<Choice> run() {
        WNDCLASSW wc{};
        wc.lpfnWndProc=proc; wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=pointer.handle?pointer.handle:LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.lpszClassName=L"RncShelf";
        if (!RegisterClassW(&wc)) throw std::runtime_error("Cannot register shelf");
        if (!CreateWindowExW(0,wc.lpszClassName,ui.window.c_str(),WS_POPUP,0,0,
                GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),nullptr,nullptr,wc.hInstance,this))
            throw std::runtime_error("Cannot open shelf");
        SetTimer(hwnd,1,50,nullptr);
        ShowWindow(hwnd,SW_SHOW);
        MSG msg{};
        while (!done && GetMessageW(&msg,nullptr,0,0)>0) DispatchMessageW(&msg);
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName,wc.hInstance);
        if(failure) std::rethrow_exception(failure);
        return choice;
    }
};
}
fs::path pickFolder(HWND owner) {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        throw std::runtime_error("Could not open folder picker.");
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    fs::path path;
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR dir = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &dir))) {
            path = dir;
            CoTaskMemFree(dir);
        }
        item->Release();
    }
    dialog->Release();
    return path;
}
void saveFolder(const fs::path& root, const Text& key, const fs::path& selection) {
    auto parent=root/"userfiles"/key;
    fs::create_directories(parent);
    auto dest=parent/"data-root.txt";
    auto tmp=parent/(L"data-root-"+std::to_wstring(GetCurrentProcessId())+L".tmp");
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create folder preference");
    auto line=selection.u8string()+"\n";
    DWORD count=0;
    bool ok=WriteFile(f,line.data(),static_cast<DWORD>(line.size()),&count,nullptr) && count==line.size();
    if (!CloseHandle(f) || !ok || !MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        throw std::runtime_error("Cannot save the game folder. Use a writable installation.");
    }
}
std::optional<Choice> showShelf(const fs::path& dir,const Selector& ui,const std::vector<Slot>& slots,
                                const std::vector<Text>& profiles,const Locate& locate) try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    struct Session {
        ULONG_PTR token{};
        ~Session() {if (token) GdiplusShutdown(token);winrt::uninit_apartment();}
    } session;
    GdiplusStartupInput input;
    if (GdiplusStartup(&session.token,&input,nullptr)!=Ok) throw std::runtime_error("Cannot initialize menu graphics");
    return Shelf(dir,ui,slots,profiles,locate).run();
} catch (const winrt::hresult_error&) {throw std::runtime_error("Cannot initialize shelf. Check shelf.json.");}
}
