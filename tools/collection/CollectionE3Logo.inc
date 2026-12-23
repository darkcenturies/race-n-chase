#include "CollectionFeatures.h"
#include "RwHelper.h"

namespace {
CSprite2d e3Logo;
bool e3LogoLoaded = false;

void ReleaseCollectionE3Logo()
{
    e3Logo.Delete();
    e3LogoLoaded = false;
}

void DrawCollectionE3Logo()
{
    if ((!CollectionFeatures::IiiBeta() && !CollectionFeatures::BetaStory()) || !CollectionFeatures::BetaLogo())
        return;
    // Help and the sliding pager both occupy the top-left logo rectangle.
    if ((CHud::m_HelpMessage[0] && CHud::m_HelpMessageState) ||
        CHud::m_PagerMessage[0] || PagerOn)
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

    // Approximate bounds in the visible 4:3 image on the PSXNation show-floor tape.
    const float height = SCREEN_HEIGHT;
    const float frameWidth = Min(float(SCREEN_WIDTH), height * (4.0f / 3.0f));
    const float left = frameWidth * 0.077f;
    const float top = height * 0.073f;
    const auto alpha = rw::GetRenderState(rw::VERTEXALPHA);
    const auto raster = rw::GetRenderStatePtr(rw::TEXTURERASTER);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
    e3Logo.Draw(CRect(left, top, left + frameWidth * 0.110f, top + height * 0.115f),
                CRGBA(255, 255, 255, 255));
    rw::SetRenderState(rw::VERTEXALPHA, alpha);
    rw::SetRenderStatePtr(rw::TEXTURERASTER, raster);
}
}
