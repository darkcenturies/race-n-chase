#ifndef GTA2K_FRONTEND_VIEWPORT_H
#define GTA2K_FRONTEND_VIEWPORT_H
#include <algorithm>
#include <cmath>
#include <cwchar>

namespace gta2k {
inline constexpr float DefaultMenuConstraint=0.f; // Fit the current display width.
// First amber footer row in the pinned lower panel tiles. The panel samples
// texel centers (0.5..255.5), so use the same inverse mapping as the tab band.
struct PS2PanelBand {
    static constexpr float FooterTop = 240.0f+(149.0f-0.5f)/255.0f*240.0f;
    static constexpr float ArtworkTop = 50.0f;
    static constexpr float ArtworkBottom = 385.0f;
    static constexpr float ArtworkVisibleV = (FooterTop-ArtworkTop)/(ArtworkBottom-ArtworkTop);
};
// Inverse of the panel's texel-center UV span (0.5..255.5 in each tile).
// The seven baked cells occupy combined pixels 70..442, below row 210;
// pixels outside them form the native rounded end caps. Row 232 is transparent.
struct PS2TabBand {
    static constexpr float Left = (70.0f-0.5f)/255.0f*320.0f;
    static constexpr float Right = 320.0f+(442.0f-256.0f-0.5f)/255.0f*320.0f;
    static constexpr float Top = 240.0f+(210.0f-0.5f)/255.0f*240.0f;
    static constexpr float Bottom = 240.0f+(232.0f-0.5f)/255.0f*240.0f;
    static constexpr float ActiveBottom = 240.0f+(230.0f-0.5f)/255.0f*240.0f;
    static constexpr float FrameFraction = 1.0f/54.0f;
};
// Native implementation of WidescreenFixesPack's centered menu-canvas concept.
// PS2 artwork is authored at 640x480; do not inherit PC/HUD's 448-line units.
struct FrontendViewport {
    float width, height, constraint;
    float originX=0,contentWidth=0;
    float CanvasWidth() const {
        return contentWidth>0?contentWidth:constraint > 0 ? (std::min)(width, height * constraint) : width;
    }
    float Left() const { return contentWidth>0?originX:(width - CanvasWidth()) * 0.5f; }
    float ReferenceX(float x) const { return Left() + x * CanvasWidth() / 640.0f; }
    float SizeX(float x) const { return x * (std::min)(width / 640.0f, height / 480.0f); }
    float ReferenceY(float y) const { return y * height / 480.0f; }
};
inline float MenuConstraint(const wchar_t* text) {
    if (!text || !*text) return 4.0f / 3.0f;
    if (std::wcscmp(text,L"Auto")==0 || std::wcscmp(text,L"auto")==0) return 0;
    wchar_t* end=nullptr;
    float ratio=std::wcstof(text,&end);
    if(end==text) return 4.0f/3.0f;
    if(*end==':') {
        const wchar_t* denominator=end+1;
        const float value=std::wcstof(denominator,&end);
        if(end==denominator || value<=0) return 4.0f/3.0f;
        ratio/=value;
    }
    if(*end || !std::isfinite(ratio) || ratio<1.0f || ratio>32.0f/9.0f)
        return 4.0f/3.0f;
    return ratio;
}
}

#endif
