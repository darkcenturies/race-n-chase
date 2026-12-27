"""Upload the initial PC menu keycaps before the rest of the keyboard."""
from pathlib import Path


KEYS = r'''
#ifdef EX_PC_KEY_ICONS
extern RwTexture* RwTextureGtaStreamRead(RwStream*);
static bool startupKeysOnly;

// Tab, Enter, Control, Escape, Space, four arrows and L. The PC dictionary
// is ordered by virtual key. Other layouts keep the normal full TXD reader.
static bool MenuKey(unsigned key)
{
    return key==9 || key==13 || key==17 || key==27 || key==32 ||
           (key>=37 && key<=40) || key=='L';
}

static bool ReadMenuKeys(RwStream* stream, RwTexDictionary* dict)
{
    RwUInt32 length, count;
    if (!RwStreamFindChunk(stream, rwID_TEXDICTIONARY, &length, nil) ||
        length!=4260124 || !RwStreamFindChunk(stream, rwID_STRUCT, &length, nil) ||
        length!=sizeof(count) || RwStreamRead(stream,&count,sizeof(count))!=sizeof(count) ||
        count!=258) return false;
    for (unsigned key=1; key<='L'; ++key) {
        if (!MenuKey(key)) {
            if (!RwStreamFindChunk(stream, rwID_TEXTURENATIVE, &length, nil) ||
                length!=16500 || !RwStreamSkip(stream,length)) return false;
            continue;
        }
        auto* texture=RwTextureGtaStreamRead(stream);
        if (!texture) return false;
        RwTexDictionaryAddTexture(dict,texture);
        const auto expected=key=='L' ? std::string("L") : std::to_string(key);
        if (std::strncmp(expected.c_str(),RwTextureGetName(texture),expected.size()+1)!=0) return false;
    }
    return true;
}

static bool LoadMenuKeys(const char* path)
{
    if (CFont::PCKeySlot!=-1) return false;
    const auto selected=Gta2kUpstateFile(CollectionControllerArt::Resolve(path));
    auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,selected.c_str());
    if (!stream) return false;
    auto* dict=RwTexDictionaryCreate();
    const bool ready=dict && ReadMenuKeys(stream,dict);
    RwStreamClose(stream,nil);
    if (!ready) {
        if (dict) RwTexDictionaryDestroy(dict);
        return false;
    }
    CFont::PCKeySlot=CTxdStore::AddTxdSlot("pckeys");
    CTxdStore::GetSlot(CFont::PCKeySlot)->texDict=dict;
    CTxdStore::AddRef(CFont::PCKeySlot);
    auto* previous=RwTexDictionaryGetCurrent();
    RwTexDictionarySetCurrent(dict);
    for (unsigned key=1; key<='L'; ++key)
        if (MenuKey(key))
            CFont::PCKeySprite[key-1].SetTexture(key=='L' ? "L" : std::to_string(key).c_str());
    RwTexDictionarySetCurrent(previous);
    startupKeysOnly=true;
    return true;
}
#endif

void Re3EnsureGameplayKeys()
{
#ifdef EX_PC_KEY_ICONS
    if (startupKeysOnly) CFont::LoadPCKeys("MODELS/PCBTNS.TXD");
#endif
}
'''


def patch(src: Path):
    font = src / "renderer/Font.cpp"
    win = src / "skel/win/win.cpp"
    code = font.read_text("latin1")
    changes = (
        ("#include \"CollectionControllerArt.h\"", '#include "CollectionControllerArt.h"\n#include "Upstate.h"'),
        ("void\nCFont::Initialise(void)", KEYS + "\nvoid\nCFont::Initialise(void)"),
        ('\tLoadPCKeys("MODELS/PCBTNS.TXD");',
         '\tif (!LoadMenuKeys("MODELS/PCBTNS.TXD")) LoadPCKeys("MODELS/PCBTNS.TXD");'),
        ("void CFont::LoadPCKeys(const char* txdPath)\n{", """void CFont::LoadPCKeys(const char* txdPath)
{
    if (startupKeysOnly && PCKeySlot!=-1) CTxdStore::RemoveRefWithoutDelete(PCKeySlot);
    startupKeysOnly=false;"""),
        ("#ifdef EX_PC_KEY_ICONS // Shutdown", "#ifdef EX_PC_KEY_ICONS // Shutdown\n    startupKeysOnly=false;"),
        ("auto* texture = keys[index].m_pTexture;", """if (startupKeysOnly && !MenuKey(unsigned(index)+1)) Re3EnsureGameplayKeys();
    auto* texture = keys[index].m_pTexture;"""),
    )
    for before, after in changes:
        if code.count(before) != 1:
            raise ValueError(f"Unexpected Font.cpp keycap marker: {before}")
        code = code.replace(before, after)
    startup = win.read_text("latin1")
    begin = "ModLoader_InitialiseGame();"
    if startup.count(begin) != 2:
        raise ValueError("Expected new-game and load-save entry points")
    startup = startup.replace(begin, """extern void Re3EnsureGameplayKeys();
                        Re3EnsureGameplayKeys();
                        ModLoader_InitialiseGame();""")
    font.write_bytes(code.encode("latin1"))
    win.write_bytes(startup.encode("latin1"))
