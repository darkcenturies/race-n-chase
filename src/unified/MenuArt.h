#pragma once
// Classic PC D3D8 front-end dictionaries. Only uncompressed textures
// are usable here, before any of the player renderers have started.
namespace rnc::unified::startup {
using namespace Gdiplus;
using ImagePtr = std::unique_ptr<Bitmap>;
inline ImagePtr texture(const std::filesystem::path& file, const std::string& key) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file,ec) || std::filesystem::file_size(file,ec)>32*1024*1024)
        return {};
    std::ifstream in(file, std::ios::binary);
    auto read = [&](void* dest,size_t size) {return bool(in.read(static_cast<char*>(dest),size));};
    DWORD header[7]{};
    if (!read(header,sizeof header) || header[0]!=22 || header[3]!=1 || header[4]!=4) return {};
    for (unsigned n=0;n<std::min<DWORD>(header[6]&65535u,256u);++n) {
        BYTE h[112]{};
        if (!read(h,sizeof h)) return {};
        auto dword = [&](int pos) {DWORD v; memcpy(&v,h+pos,4);return v;};
        if (dword(0)!=21 || dword(4)<100 || dword(4)>32*1024*1024) return {};
        if (std::string_view(reinterpret_cast<char*>(h+32),strnlen(reinterpret_cast<char*>(h+32),32))!=key) {
            in.seekg(dword(4)-100,std::ios::cur);
            continue;
        }
        int width=h[104]+256*h[105],height=h[106]+256*h[107];
        if (dword(24)!=8 || h[111] || width<1 || height<1 || width>2048 || height>2048 ||
            (h[108]!=32 && h[108]!=8)) return {};
        DWORD palette[256]{},size=0;
        if (h[108]==8 && (!(h[97]&32) || !read(palette,sizeof palette))) return {};
        if (!read(&size,4) || size!=unsigned(width*height*h[108]/8)) return {};
        std::vector<BYTE> data(size);
        if (!read(data.data(),size)) return {};
        auto result=std::make_unique<Bitmap>(width,height,PixelFormat32bppARGB);
        Rect area(0,0,width,height);
        BitmapData dst{};
        if (result->LockBits(&area,ImageLockModeWrite,PixelFormat32bppARGB,&dst)!=Ok) return {};
        for(int y=0;y<height;++y) {
            auto row=reinterpret_cast<DWORD*>(static_cast<BYTE*>(dst.Scan0)+dst.Stride*y);
            if(h[108]==32) memcpy(row,data.data()+y*width*4,width*4);
            else for(int x=0;x<width;++x) {
                auto p=palette[data[y*width+x]];
                row[x]=(p&0xff00ff00u)|((p&255)<<16)|((p>>16)&255);
            }
            if ((h[97]&15)==6) for(int x=0;x<width;++x) row[x]|=0xff000000u;
        }
        result->UnlockBits(&dst);
        return result;
    }
    return {};
}

struct Face {
    ImagePtr atlas;
    int cell=0, height=0;
    float ratio=0, span=0, pad=0;
    std::wstring chars;
    std::vector<float> advance;
    void load(ImagePtr bitmap,const winrt::Windows::Data::Json::JsonObject& info) {
        if (!bitmap || (bitmap->GetWidth()!=512 && bitmap->GetWidth()!=1024)) return;
        cell=bitmap->GetWidth()/16;
        height=cell*5/4;
        chars=info.GetNamedString(L"chars");
        ratio=float(info.GetNamedNumber(L"ratio"));
        span=float(info.GetNamedNumber(L"width"));
        pad=float(info.GetNamedNumber(L"pad"));
        for(auto v:info.GetNamedArray(L"advance")) {
            auto a=float(v.GetNumber());
            if(!(a>0 && a<=cell)) return;
            advance.push_back(a);
        }
        if (chars.size()!=advance.size() || chars.empty() ||
            ((chars.size()+15)/16)*height>bitmap->GetHeight() ||
            !(ratio>0 && ratio<=1 && span>=0 && span<=cell && pad>=0 && pad<height/2)) return;
        atlas=std::move(bitmap);
    }
    bool draw(Graphics& g,const std::wstring& text,RectF r,Color color,float size,const std::wstring& align) const {
        if(!atlas || text.empty() || !(size>0)) return false;
        auto glyph=[&](wchar_t c) {
            auto i=chars.find(c);
            if(i==chars.npos && c>=L'a' && c<=L'z') i=chars.find(wchar_t(c-32));
            return i;
        };
        float total=0;
        for(auto c:text) {
            auto i=glyph(c);
            if(i==chars.npos)return false;
            total+=advance[i];
        }
        if(align==L"wrap") {
            std::vector<std::wstring> lines;
            float width=0;
            size_t start=0,space=0;
            for(size_t k=0;k<text.size();++k) {
                if(text[k]==L' ') space=k;
                width+=advance[glyph(text[k])]*size*ratio;
                if(width>r.Width && space>start) {
                    lines.push_back(text.substr(start,space-start));
                    k=space;start=k+1;width=0;
                }
            }
            lines.push_back(text.substr(start));
            size=std::min(size,r.Height/float(lines.size()));
            r.Y+=(r.Height-size*float(lines.size()))/2;
            r.Height=size;
            for(auto& line:lines) {draw(g,line,r,color,size,L"center");r.Y+=size;}
            return true;
        }
        float sx=std::min(r.Width/total,size*ratio);
        float x=r.X;
        if(align==L"right") x+=r.Width-total*sx;
        if(align==L"center") x+=(r.Width-total*sx)*.5f;
        const float y=r.Y+(r.Height-size)*.5f;
        ColorMatrix tint{};
        tint.m[3][3]=color.GetA()/255.f;
        tint.m[0][0]=color.GetR()/255.f;
        tint.m[1][1]=color.GetG()/255.f;
        tint.m[2][2]=color.GetB()/255.f;
        tint.m[4][4]=1;
        ImageAttributes attrs;
        attrs.SetColorMatrix(&tint);
        auto state=g.Save();
        g.SetInterpolationMode(InterpolationModeBilinear);
        for(auto c:text) {
            auto i=glyph(c);
            float width=span?span:advance[i];
            if(c==L'_') {
                SolidBrush line(color);
                g.FillRectangle(&line,x,y+size*.81f,advance[i]*sx,size*.06f);
            } else if(i) g.DrawImage(atlas.get(),RectF(x,y,width*sx,size),
                float((i%16)*cell)+.5f,float((i/16)*height)+.5f+pad,
                (span?cell:width)-1,height-1-2*pad,UnitPixel,&attrs);
            x+=advance[i]*sx;
        }
        g.Restore(state);
        return true;
    }
};

struct Pointer {
    ImagePtr image;
    HCURSOR cursor{};
    bool visible=false;

    ~Pointer() { reset(); }
    void reset() {
        if (!cursor) return;
        if (GetCursor()==cursor) SetCursor(nullptr);
        DestroyCursor(cursor);
        cursor=nullptr;
    }

    // Keep the original sprite, hotspot and shadow, but let the desktop move
    // them as a single cursor independently of painting the menu.
    void prepare(float size, PointF offset) {
        reset();
        if (!image || !(size>0)) return;
        const int left=int(std::floor(std::min(0.f,offset.X)));
        const int top=int(std::floor(std::min(0.f,offset.Y)));
        const float width=size+std::abs(offset.X), height=size+std::abs(offset.Y);
        if (width>2048 || height>2048) return;
        const int w=int(std::ceil(size+std::max(0.f,offset.X)))-left;
        const int h=int(std::ceil(size+std::max(0.f,offset.Y)))-top;
        std::vector<ARGB> pixels(size_t(w)*h);
        {
            Bitmap surface(w,h,w*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
            Graphics g(&surface);
            draw(g,RectF(float(-left),float(-top),size,size),offset);
        }
        // Large transparent atlas margins can force a software cursor.
        int right=0,bottom=0;
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) if(pixels[y*w+x]>>24) {
            right=std::max(right,x+1);
            bottom=y+1;
        }
        if(right<=-left || bottom<=-top) return;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),right,-bottom,1,32,BI_RGB};
        void* bits=nullptr;
        ICONINFO icon{};
        icon.xHotspot=DWORD(-left);
        icon.yHotspot=DWORD(-top);
        icon.hbmColor=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        icon.hbmMask=CreateBitmap(right,bottom,1,1,nullptr);
        if(icon.hbmColor && icon.hbmMask) {
            for(int y=0;y<bottom;++y)
                std::copy_n(pixels.data()+y*w,right,static_cast<ARGB*>(bits)+y*right);
            cursor=CreateIconIndirect(&icon);
        }
        if(icon.hbmMask) DeleteObject(icon.hbmMask);
        if(icon.hbmColor) DeleteObject(icon.hbmColor);
    }
    void draw(Graphics& g, RectF dest, PointF offset) const {
        auto shade=dest;
        shade.Offset(offset);
        ColorMatrix shadow{};
        shadow.m[0][0]=shadow.m[1][1]=shadow.m[2][2]=100.f/255.f;
        shadow.m[3][3]=50.f/255.f;
        shadow.m[4][4]=1;
        ImageAttributes attrs;
        attrs.SetColorMatrix(&shadow);
        g.DrawImage(image.get(),shade,0,0,float(image->GetWidth()),float(image->GetHeight()),UnitPixel,&attrs);
        g.DrawImage(image.get(),dest);
    }
};
}
