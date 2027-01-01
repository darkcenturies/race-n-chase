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
#include <list>
#include <memory>
#include "MenuArt.h"
#include "MenuAudio.h"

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
    float pointerSize{}, volume{};
    PointF pointerShadow{};
    Text bank;
    std::map<Text,unsigned> sounds;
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
        if(doc.HasKey(L"cursor")) {
            auto pointer=doc.GetNamedArray(L"cursor");
            pointerSize=number(pointer,0);
            pointerShadow=PointF(number(pointer,1),number(pointer,2));
        }
        if(doc.HasKey(L"sounds")) {
            auto audio=doc.GetNamedObject(L"sounds");
            bank=audio.GetNamedString(L"source");
            volume=float(audio.GetNamedNumber(L"volume"));
            for(auto item:audio.GetNamedObject(L"events")) {
                double id=item.Value().GetNumber();
                if(id>=0 && id<=65535 && std::floor(id)==id) sounds.emplace(Text(item.Key()),unsigned(id));
            }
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
    startup::MenuAudio audio;
    std::vector<ARGB> pixels;
    Cover frame;
    struct Layer {
        const Element* element;
        const Bitmap* source;
        Text value;
        ARGB color;
        RectF dest;
        Cover bitmap;
        size_t bytes;
    };
    std::list<Layer> layers;
    size_t cachedBytes=0;
    void clearLayers() {layers.clear();cachedBytes=0;}
    void showPointer(bool visible) {
        pointer.visible=visible;
        if (pointer.cursor) SetCursor(visible?pointer.cursor:nullptr);
    }
    bool dirty=true;
    void refresh() {dirty=true;InvalidateRect(hwnd,nullptr,FALSE);}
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
        // Collapse the space for an optional profile row in a vertical menu.
        if(profiles.empty()) {
            for(const auto& row:theme.page) if(row.action==L"profile") {
                for(auto& next:theme.page)
                    if(!next.action.empty() && next.rect.X==row.rect.X && next.rect.Y>=row.rect.GetBottom())
                        next.rect.Y-=row.rect.Height;
            }
        }
        for (size_t i=0; i<slots.size(); ++i) {
            art.push_back(artwork(root,ui.titles[i]));
            if (slots[i].data.empty()) continue;
            if(theme.bank==ui.titles[i].key)
                audio.load(slots[i].data/"audio",theme.volume,theme.sounds);
            for (auto& [role,ref]:theme.sprites) {
                if (theme.sources.at(role)!=ui.titles[i].key) continue;
                auto img=startup::texture(slots[i].data/"models"/ref.first,ref.second);
                if (role==L"pointer") {
                    if(theme.pointerSize>0) pointer.image=std::move(img);
                }
                else faces[role].load(std::move(img),theme.metrics.at(role));
            }
        }
    }
    float scale(int w,int h) const { return std::min(w/theme.width,h/theme.height); }
    RectF card(size_t i,bool selected) const {
        float step = theme.row.Width / static_cast<float>(slots.size());
        float factor = std::min(1.f,step/theme.cw) * (selected ? theme.lift : 1.f);
        float w=theme.cw*factor, h=theme.ch*factor;
        return {theme.row.X+(static_cast<float>(i)+.5f)*step-w/2,
                theme.row.Y+(theme.row.Height-h)/2,w,h};
    }
    // Cache cover sizes and complete text runs. Moving between options
    // should not rescale the artwork or tint each glyph all over again.
    template<class Draw>
    bool layer(Graphics& g,const Element& e,RectF r,const Bitmap* source,
               const Text& value,Color ink,Draw draw) {
        PointF points[]={{r.X,r.Y},{r.GetRight(),r.GetBottom()}};
        Matrix transform;
        g.GetTransform(&transform);
        transform.TransformPoints(points,2);
        RectF d(points[0].X,points[0].Y,points[1].X-points[0].X,points[1].Y-points[0].Y);
        const int x=int(std::floor(d.X)), y=int(std::floor(d.Y));
        const int w=int(std::ceil(d.GetRight()))-x,h=int(std::ceil(d.GetBottom()))-y;
        constexpr size_t budget=64*1024*1024;
        const size_t bytes=size_t(w)*h*4;
        if(w<=0 || h<=0 || bytes>budget) return draw(g);
        auto hit=std::find_if(layers.begin(),layers.end(),[&](const Layer& item) {
            return item.element==&e && item.source==source && item.color==ink.GetValue() &&
                   item.value==value && item.dest.Equals(d);
        });
        if(hit==layers.end()) {
            while(cachedBytes+bytes>budget) {
                cachedBytes-=layers.back().bytes;
                layers.pop_back();
            }
            auto bitmap=std::make_unique<Bitmap>(w,h,PixelFormat32bppPARGB);
            if(bitmap->GetLastStatus()!=Ok) return draw(g);
            Graphics tile(bitmap.get());
            tile.Clear(Color(0,0,0,0));
            tile.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            tile.SetPixelOffsetMode(PixelOffsetModeHalf);
            transform.Translate(float(-x),float(-y),MatrixOrderAppend);
            tile.SetTransform(&transform);
            if(!draw(tile)) return false;
            layers.push_front({&e,source,value,ink.GetValue(),d,std::move(bitmap),bytes});
            cachedBytes+=bytes;
        } else layers.splice(layers.begin(),layers,hit);
        auto state=g.Save();
        g.ResetTransform();
        g.SetPixelOffsetMode(PixelOffsetModeDefault);
        g.DrawImage(layers.front().bitmap.get(),x,y,w,h);
        g.Restore(state);
        return true;
    }
    void render(Graphics& g, const std::vector<Element>& group, size_t i, bool selected, bool alternate=false) {
        auto& t=ui.titles[i]; auto& slot=slots[i];
        const auto color = [&](Text key) {
            if (key==L"$rim") key=selected ? L"accent" : L"edge";
            return theme.colors.at(key);
        };
        for (const auto& e:group) {
            if (e.action==L"profile" && profiles.empty()) continue;
            auto r=e.rect;
            Color ink=color(e.color);
            if (e.type==L"text" && e.color==L"paper" && !e.action.empty() &&
                (e.action==(hover.empty()?L"accept":hover))!=alternate) ink=color(L"accent");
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
                layer(g,e,r,&img,{},ink,[&](Graphics& target) {
                    return target.DrawImage(&img,r,0,0,float(img.GetWidth()),float(img.GetHeight()),UnitPixel,&attr)==Ok;
                });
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
                auto bounds=r;
                bounds.Inflate(e.size*.5f,e.size*.25f);
                if (layer(g,e,bounds,nullptr,value,ink,[&](Graphics& target) {
                    if (ink.GetR()>0) {
                        auto offset=r;
                        offset.Offset(e.size/20,e.size/16);
                        face.draw(target,value,offset,color(L"black"),e.size,e.align);
                    }
                    return face.draw(target,value,r,ink,e.size,e.align);
                })) continue;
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
    void paint(HDC dc) {
        RECT client; GetClientRect(hwnd,&client);
        int w=client.right,h=client.bottom;
        if (!w || !h) return;
        bool resized=!frame || frame->GetWidth()!=UINT(w) || frame->GetHeight()!=UINT(h);
        if(resized) {
            frame.reset();
            pixels.resize(size_t(w)*h);
            frame=std::make_unique<Bitmap>(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
            clearLayers();
            float s=scale(w,h);
            pointer.prepare(theme.pointerSize*s,PointF(theme.pointerShadow.X*s,theme.pointerShadow.Y*s));
            dirty=true;
        }
        if(dirty) {
            dirty=false;
            Graphics g(frame.get());
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            float s=scale(w,h);
            g.TranslateTransform((w-theme.width*s)/2,(h-theme.height*s)/2);
            g.ScaleTransform(s,s);
            auto drawCard=[&](size_t i,bool selected) {
                auto save=g.Save(); auto r=card(i,selected);
                g.TranslateTransform(r.X,r.Y); g.ScaleTransform(r.Width/theme.cw,r.Height/theme.ch);
                render(g,theme.card,i,selected); g.Restore(save);
            };
            // Prime the enlarged covers and alternate label colours before
            // first display. Bound startup work even for a large custom list.
            if(resized && !slots.empty()) {
                const auto deadline=GetTickCount64()+250;
                render(g,theme.page,index,true,true);
                for(size_t i=0;i<slots.size() && GetTickCount64()<deadline;++i) {
                    if(i!=index) render(g,theme.page,i,true);
                    drawCard(i,i!=index);
                }
            }
            g.Clear(theme.colors.at(L"ink"));
            render(g,theme.page,index,true);
            for(size_t i=0;i<slots.size();++i) drawCard(i,i==index);
            if (dialog) render(g,theme.dialog,index,true);
        }
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        SetDIBitsToDevice(dc,0,0,w,h,0,0,0,h,pixels.data(),&info,DIB_RGB_COLORS);
    }
    bool enabled(const Element& e) const {
        if(e.action.empty() || (e.action==L"profile" && profiles.empty())) return false;
        return e.value!=L"$select" || slots[index].data.empty() || !error.empty();
    }
    void focus(const Text& target) {
        if(hover==target) return;
        hover=target;
        if(!target.empty()) audio.play(L"move");
        refresh();
    }
    void action(Text name) {
        if(busy || done || name.empty()) return;
        if(name==L"confirm") name=hover.empty()?L"accept":hover;
        if(name==L"up" || name==L"down") {
            std::vector<Text> actions;
            for(auto& e:dialog?theme.dialog:theme.page)
                if(enabled(e) && std::find(actions.begin(),actions.end(),e.action)==actions.end())
                    actions.push_back(e.action);
            if(actions.empty()) return;
            auto current=std::find(actions.begin(),actions.end(),hover.empty()?L"accept":hover);
            size_t i=current==actions.end()?0:size_t(current-actions.begin());
            focus(actions[(i+(name==L"down"?1:actions.size()-1))%actions.size()]);
            return;
        }
        if(name==L"back" || (dialog && name==L"accept" && !slots[index].data.empty() && error.empty())) {
            if (!dialog) done=true;
            else audio.play(L"back");
            dialog=false; error.clear(); hover.clear();
        } else if (name==L"folder" || (dialog && name==L"accept")) {
            audio.play(L"page");
            busy=true;
            error.clear();
            try {
                locate(hwnd,index);
                art[index]=artwork(root,ui.titles[index]);
                clearLayers();
                dialog=!slots[index].ready();
            } catch (const std::exception& e) { error=winrt::to_hstring(e.what()); dialog=true; }
            hover.clear(); busy=false;
        } else if (!dialog) {
            if (name==L"accept") {
                if (!slots[index].ready()) {dialog=true;hover.clear();audio.play(L"page");}
                else {choice=Choice{index,profile};done=true;}
            } else if (name==L"left" || name==L"right") {
                index=(index+(name==L"left"?slots.size()-1:1))%slots.size();
                hover.clear();
                audio.play(L"move");
            } else if (!profiles.empty() && (name==L"profile" || name==L"previous")) {
                profile=(profile+(name==L"profile"?1:profiles.size()-1))%profiles.size();
                audio.play(L"change");
            }
        }
        refresh();
    }
    void mouse(LPARAM pos,bool click) {
        RECT r; GetClientRect(hwnd,&r);
        float s=scale(r.right,r.bottom);
        if (!s || busy) return;
        PointF p((GET_X_LPARAM(pos)-r.right/2.f)/s+theme.width/2,(GET_Y_LPARAM(pos)-r.bottom/2.f)/s+theme.height/2);
        if(!pointer.visible) showPointer(true);
        Text over;
        for(auto& e:dialog?theme.dialog:theme.page)
            if (enabled(e) && e.rect.Contains(p)) {over=e.action;break;}
        focus(over);
        if (!dialog) for(size_t i=0;i<slots.size();++i) if(card(i,i==index).Contains(p)) {
            if(index!=i) {index=i;audio.play(L"move");refresh();}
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
        if(pushed) showPointer(false);
        if (pushed&XINPUT_GAMEPAD_DPAD_UP) action(L"up");
        else if (pushed&XINPUT_GAMEPAD_DPAD_DOWN) action(L"down");
        else if (pushed&XINPUT_GAMEPAD_DPAD_LEFT) action(L"left");
        else if (pushed&XINPUT_GAMEPAD_DPAD_RIGHT) action(L"right");
        else if (pushed&XINPUT_GAMEPAD_RIGHT_SHOULDER) action(L"profile");
        else if (pushed&XINPUT_GAMEPAD_LEFT_SHOULDER) action(L"previous");
        else if (pushed&XINPUT_GAMEPAD_A) action(L"confirm");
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
            case WM_SETCURSOR:
                if(LOWORD(pos)==HTCLIENT) {
                    if(self->pointer.cursor) self->showPointer(self->pointer.visible);
                    else SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
                    return TRUE;
                }
                break;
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
                self->showPointer(false);
                switch(key) {
                case VK_UP:self->action(L"up");break;
                case VK_DOWN:self->action(L"down");break;
                case VK_ESCAPE:self->action(L"back");break;
                case VK_LEFT:self->action(L"left");break;
                case VK_RIGHT:self->action(L"right");break;
                case VK_TAB:self->action(GetKeyState(VK_SHIFT)<0?L"previous":L"profile");break;
                case 'F':self->action(L"folder");break;
                case VK_RETURN:self->action(GetKeyState(VK_SHIFT)<0?L"folder":L"confirm");break;
                }
                return 0;
            }
        } catch (...) {self->failure=std::current_exception();self->done=true;return 0;}
        return DefWindowProcW(window,msg,key,pos);
    }
    std::optional<Choice> run() {
        WNDCLASSW wc{};
        wc.lpfnWndProc=proc; wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"RncShelf";
        if (!RegisterClassW(&wc)) throw std::runtime_error("Cannot register shelf");
        if (!CreateWindowExW(0,wc.lpszClassName,ui.window.c_str(),WS_POPUP,0,0,
                GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),nullptr,nullptr,wc.hInstance,this))
            throw std::runtime_error("Cannot open shelf");
        SetTimer(hwnd,1,16,nullptr);
        ShowWindow(hwnd,SW_SHOW);
        UpdateWindow(hwnd);
        MSG msg{};
        while (!done && GetMessageW(&msg,nullptr,0,0)>0) DispatchMessageW(&msg);
        if(!failure) audio.finish(choice?L"start":L"back");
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
