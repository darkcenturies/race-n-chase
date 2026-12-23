#include "RwHelper.h"

bool CollectionReloadHud(const char* filename, bool foreverColours)
{
    const int slot = CTxdStore::FindTxdSlot("hud");
    if (slot < 0) return false;
    auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
    if (!stream) return false;
    auto* replacement = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)
        ? RwTexDictionaryGtaStreamRead(stream) : nil;
    RwStreamClose(stream, nil);
    if (!replacement) return false;

    auto* previous = CTxdStore::GetSlot(slot)->texDict;
    auto* current = RwTexDictionaryGetCurrent();
    CTxdStore::GetSlot(slot)->texDict = replacement;
    CTxdStore::SetCurrentTxd(slot);
    for (int i = 0; i < NUM_HUD_SPRITES; ++i)
        CHud::Sprites[i].SetTexture(WeaponFilenames[i].name, WeaponFilenames[i].mask);
    auto sight = [](RwTexture*& texture, const char* name, const char* mask) {
        if (texture) RwTextureDestroy(texture);
        texture = RwTextureRead(name, mask);
    };
    sight(gpSniperSightTex, "sitesniper", nil);
    sight(gpRocketSightTex, "siterocket", nil);
    // Vice City sights
    // Forever colours
    if (!FrontEndMenuManager.m_bGameNotLoaded) CRadar::LoadTextures();
    RwTexDictionarySetCurrent(current == previous ? replacement : current);
    collectionHudFile = filename;
    if (previous) RwTexDictionaryDestroy(previous);
    return true;
}
