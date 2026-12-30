#include "CollectionFeatures.h"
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
    if ((!CollectionFeatures::IiiBeta() && !CollectionFeatures::BetaStory()) || !CollectionFeatures::BetaLogo()) {
        e3LogoFade = {};
        return;
    }
    // Approximate bounds in the visible 4:3 image on the PSXNation show-floor tape.
    const float height = SCREEN_HEIGHT;
    const float frameWidth = Min(float(SCREEN_WIDTH), height * (4.0f / 3.0f));
    const float left = frameWidth * 0.077f;
    const float top = height * 0.073f;
    const float right = left + frameWidth * 0.110f;
    const float bottom = top + height * 0.115f;
    const auto opacity = e3LogoFade.update(E3LogoCovered(right, top, bottom), CTimer::GetHudFrameMilliseconds());
    if (!opacity)
        return;
    if (!e3LogoLoaded) {
        e3LogoLoaded = true;
        auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, "collection-live/e3-logo/logo.txd");
        if (!stream)
            return;
        auto* dictionary = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nullptr, nullptr)
            ? RwTexDictionaryGtaStreamRead(stream) : nullptr;
        RwStreamClose(stream, nullptr);
        if (!dictionary)
            return;
        auto* texture = RwTexDictionaryFindNamedTexture(dictionary, "e3logo");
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
