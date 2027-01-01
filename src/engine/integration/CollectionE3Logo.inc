#include "CollectionFeatures.h"
#include "ModData.h"
#include "E3LogoFade.h"
#include "RwHelper.h"

namespace {
CSprite2d e3Logo;
bool e3LogoLoaded = false;
E3LogoFade e3LogoFade;

void ReleaseCollectionE3Logo()
{
    e3Logo.Delete();
    e3LogoLoaded = false;
    e3LogoFade = {};
}

bool E3LogoCovered(float right, float top, float bottom)
{
    // Help text stays in the buffer after its timer expires. The last-message
    // buffer is cleared on arrival, one draw before the help state changes.
    if (CHud::m_PagerMessage[0] || PagerOn ||
        (CHud::m_HelpMessage[0] && (CHud::m_HelpMessageState || !CHud::m_LastHelpMessage[0])))
        return true;

    // Match the script text coordinates in both HUD passes. Subtitles and
    // mission text elsewhere on the screen should leave the corner alone.
    for (const auto& line : CTheScripts::IntroTextLines) {
        if (!line.m_Text[0]) continue;
#if defined(PS2_HUD) && !defined(FIX_BUGS)
        const float x = line.m_fAtX, y = line.m_fAtY;
#else
        const float x = SCALE_AND_CENTER_X(DEFAULT_SCREEN_WIDTH - line.m_fAtX);
        const float y = SCREEN_SCALE_Y(DEFAULT_SCREEN_HEIGHT - line.m_fAtY);
#endif
        if (x <= right && y <= bottom && y + SCREEN_SCALE_Y(20.0f * line.m_fScaleY) >= top)
            return true;
    }
    return false;
}

void DrawCollectionE3Logo()
{
    if (!CollectionFeatures::SessionPolicy("CornerLogo") || !CollectionFeatures::BetaLogo()) {
        e3LogoFade = {};
        return;
    }
    struct Logo { float x, y, w, h; std::string texture; };
    static const Logo logo = [] {
        Logo result{};
        for (const auto& row : ModData::Rows("interface")) {
            if (row[0] != "logo") continue;
            if (!result.texture.empty() || row.size() != 6 ||
                !ModData::Number(row[1], result.x) || !ModData::Number(row[2], result.y) ||
                !ModData::Number(row[3], result.w) || !ModData::Number(row[4], result.h) ||
                result.x < 0 || result.y < 0 || result.w <= 0 || result.h <= 0 ||
                result.x + result.w > 1 || result.y + result.h > 1 ||
                row[5].empty() || row[5].size() > 31) return Logo{};
            result.texture = row[5];
        }
        return result;
    }();
    if (logo.texture.empty()) return;
    const float height = SCREEN_HEIGHT;
    const float frameWidth = Min(float(SCREEN_WIDTH), height * (4.0f / 3.0f));
    const float left = frameWidth * logo.x;
    const float top = height * logo.y;
    const float right = left + frameWidth * logo.w;
    const float bottom = top + height * logo.h;
    static const E3LogoFade::Timing timing{ModData::InterfaceDelay("logo-hold"),
        ModData::InterfaceDelay("logo-out"), ModData::InterfaceDelay("logo-in")};
    const auto opacity = e3LogoFade.update(E3LogoCovered(right, top, bottom), CTimer::GetHudFrameMilliseconds(), timing);
    if (!opacity)
        return;
    if (!e3LogoLoaded) {
        e3LogoLoaded = true;
        const auto& owner = ModData::MenuOwner("logo");
        if (owner.empty()) return;
        const auto source = "collection-live/" + owner + "/logo.txd";
        auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, source.c_str());
        if (!stream)
            return;
        auto* dictionary = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nullptr, nullptr)
            ? RwTexDictionaryGtaStreamRead(stream) : nullptr;
        RwStreamClose(stream, nullptr);
        if (!dictionary)
            return;
        auto* texture = RwTexDictionaryFindNamedTexture(dictionary, logo.texture.c_str());
        if (texture)
            e3Logo.m_pTexture = RwTextureAddRef(texture);
        RwTexDictionaryDestroy(dictionary);
    }
    if (!e3Logo.m_pTexture)
        return;

    const auto alpha = rw::GetRenderState(rw::VERTEXALPHA);
    const auto raster = rw::GetRenderStatePtr(rw::TEXTURERASTER);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
    e3Logo.Draw(CRect(left, top, right, bottom), CRGBA(255, 255, 255, opacity));
    rw::SetRenderState(rw::VERTEXALPHA, alpha);
    rw::SetRenderStatePtr(rw::TEXTURERASTER, raster);
}
}
