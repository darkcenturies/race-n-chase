#include "RwHelper.h"
#include "CollectionFeatures.h"
#include <cstring>
#include <string>

static std::string collectionFontFile;
static bool collectionLatinFonts;

#ifndef COLLECTION_MENU_VICE
#include "Frontend.h"
#include "CollectionLanguage.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
static bool collectionAlphaFonts = CollectionFeatures::Component("alpha-fonts",false);
static bool collectionOwnsWidths;
static std::array<int16,3*193> collectionOriginalWidths;

static bool CollectionAlphaWidths(bool enable)
{
    std::array<int16,3*193> widths{};
    if(enable){
        const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if(!root || !*root)return false;
        std::ifstream input(std::filesystem::path(root)/"collection-live/alpha-fonts/widths.dat");
        size_t used=0;
        std::string line;
        while(std::getline(input,line)){
            std::istringstream row(line.substr(0,line.find('#')));
            int value;
            while(row>>value){
                if(used==widths.size() || value<1 || value>64)return false;
                widths[used++]=int16(value);
            }
            if(!row.eof())return false;
        }
        if(used!=widths.size())return false;
    }
    if(!collectionLatinFonts)return true;
    if(enable){
        if(!collectionOwnsWidths && !CFont::ModMetrics(collectionOriginalWidths.data(),false))return true;
        collectionOwnsWidths=CFont::ModMetrics(widths.data(),true);
    }else if(collectionOwnsWidths){
        widths=collectionOriginalWidths;
        if(CFont::ModMetrics(widths.data(),true))collectionOwnsWidths=false;
    }
    return true;
}
#endif

static bool CollectionLoadFontDictionary(int slot, const char* file)
{
    collectionLatinFonts = std::strcmp(file, "MODELS/FONTS.TXD") == 0;
    if (collectionLatinFonts && !collectionFontFile.empty())
        return CTxdStore::LoadTxd(slot, collectionFontFile.c_str());
#ifndef COLLECTION_MENU_VICE
    if (!collectionLatinFonts) {
        const auto translated = CollectionLanguage::File(CollectionLanguage::Variant(),
            std::filesystem::path(file).filename().string());
        if (!translated.empty()) return CTxdStore::LoadTxd(slot, translated.c_str());
    }
#endif
    return ModLoader_FontsTxd(slot, file);
}

bool CollectionReloadFonts(const char* filename, bool campaignFonts, bool enabled, bool alphaFonts)
{
    const int slot = CTxdStore::FindTxdSlot("fonts");
    if (slot < 0) return false;
    auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
    if (!stream) return false;
    auto* atlas = RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil)
        ? RwTexDictionaryGtaStreamRead(stream) : nil;
    RwStreamClose(stream, nil);
    if (!atlas) return false;
    if (!RwTexDictionaryFindNamedTexture(atlas, "font1") ||
        !RwTexDictionaryFindNamedTexture(atlas, "font2")
#ifndef COLLECTION_MENU_VICE
        || !RwTexDictionaryFindNamedTexture(atlas, "pager")
#endif
    ) {
        RwTexDictionaryDestroy(atlas);
        return false;
    }
#ifndef COLLECTION_MENU_VICE
    if(alphaFonts){
        if(!CollectionAlphaWidths(enabled)){RwTexDictionaryDestroy(atlas);return false;}
        collectionAlphaFonts=enabled;
    }
#endif
    collectionFontFile = filename;
    if (!collectionLatinFonts) {
        RwTexDictionaryDestroy(atlas);
#if !defined(COLLECTION_MENU_VICE) && __has_include("FontHost.h")
        if (campaignFonts) {
            Re3ReleaseCampaignFonts(nullptr);
            CollectionFeatures::GtaFonts() = enabled;
        }
#endif
        return true;
    }

    auto* bank = CTxdStore::GetSlot(slot);
    auto* previous = bank->texDict;
    auto* current = RwTexDictionaryGetCurrent();
#if !defined(COLLECTION_MENU_VICE) && __has_include("FontHost.h")
    int16 widths[3][193];
    if (campaignFonts) {
        CFont::ModMetrics(widths[0], false);
        Re3ReleaseCampaignFonts(widths);
        CollectionFeatures::GtaFonts() = enabled;
    }
#endif
    bank->texDict = atlas;
    CTxdStore::SetCurrentTxd(slot);
#ifdef COLLECTION_MENU_VICE
    CFont::Sprite[0].SetTexture("font2", "font2m");
    CFont::Sprite[1].SetTexture("font1", "font1m");
#else
    CFont::Sprite[0].SetTexture("font2", "font2_mask");
    CFont::Sprite[1].SetTexture("pager", "pager_mask");
    CFont::Sprite[2].SetTexture("font1", "font1_mask");
#if __has_include("FontHost.h")
    if (campaignFonts) {
        Re3InitialiseCampaignFonts(widths);
        CFont::ModMetrics(widths[0], true);
    }
#endif
#endif
    RwTexDictionarySetCurrent(current == previous ? atlas : current);
    if (previous) RwTexDictionaryDestroy(previous);
    return true;
}
