"""Bind the integrated Beta's script selection to re3's VM and native Story jobs."""
from pathlib import Path


def patch(engine: Path):
    src = engine / "src"

    def edit(file, before, after):
        path = src / file
        text = path.read_text(encoding="latin1")
        if text.count(before) != 1:
            raise ValueError(f"{file}: expected one {before!r}")
        path.write_bytes(text.replace(before, after).encode("latin1"))

    # New Game replaces the world. The short Demo script registers fewer
    # garages than the campaign, while the updater scans all slots and the
    # interpolator visits both doors. Drop every reference to the old pools.
    anchor = "void CGarages::Init(void)\n{"
    edit("control/Garages.cpp", anchor, anchor + """
    for (auto &garage : aGarages) {
        garage.m_eGarageType = GARAGE_NONE;
        garage.m_pDoor1 = garage.m_pDoor2 = nil;
        garage.m_pTarget = nil;
    }
    bCamShouldBeOutisde = false;""")
    anchor = "CGarage &garage = CGarages::aGarages[i];"
    edit("core/main.cpp", anchor, anchor + """
        if (uint32(i) >= CGarages::NumGarages || !garage.IsUsed()) continue;""")

    name = "BetaLiveScript.inc"
    (src / "control" / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    # Keep headers after the script class declarations. The game verifier and
    # native menu can query armed and currently executing states separately.
    anchor = "void CTheScripts::Init()\n{"
    edit("control/Script.cpp", anchor, '#include "BetaLiveScript.inc"\n\n' + anchor)
    anchor = "\tReadMultiScriptFileOffsetsFromScript();"
    edit("control/Script.cpp", anchor, anchor + "\n    BetaLiveScriptStarted();")
    if (src / "core/BetaVerification.inc").is_file():
        # The retail interval has no E3 startup flag and did not visit a title
        # screen. The verifier still checks all the regular gameplay/controls gates.
        anchor = "const bool ready = CollectionFeatures::IiiDemo() || menuFrames >= 30;"
        edit("core/BetaVerification.inc", anchor, """const bool checkNewGame = CollectionFeatures::Enabled("BETA_LIVE_NEWGAME_CHECK");
        const bool ready = CollectionFeatures::IiiDemo() || menuFrames >= 30 || checkNewGame;""")
        anchor = "    static CVector start;\n    if (++betaPlayFrames == 1) {"
        edit("core/BetaVerification.inc", anchor, """    if (checkNewGame) {
            extern int BetaLiveVerifyNewGame(unsigned long);
            const int result = BetaLiveVerifyNewGame(GetCurrentProcessId());
            if (result < 0) RsGlobal.quit = true;
            if (result != 1) return;
        }
    """ + anchor)
    anchor = "CFileMgr::Read(mainf, (char*)ScriptSpace, SIZE_MAIN_SCRIPT);"
    edit("control/Script.cpp", anchor, """if (BetaScript::current.empty()) {
        """ + anchor + """
    } else {
        const auto& script = BetaScript::current;
        std::memset(ScriptSpace, 0, SIZE_MAIN_SCRIPT);
        std::memcpy(ScriptSpace, script.data(), script.size() < SIZE_MAIN_SCRIPT ? script.size() : SIZE_MAIN_SCRIPT);
    }""")
    # Keep the currently running mission window unchanged. Only the next mission
    # request consumes a new slice from the selected script.
    for file in ("control/Script6.cpp", "control/ScriptDebug.cpp"):
        anchor = "CFileMgr::Read(handle, (const char*)&CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT], SIZE_MISSION_SCRIPT);"
        edit(file, anchor, """extern bool BetaLiveMissionBytes(int, uint8*);
        if (!BetaLiveMissionBytes(offset, &CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT]))
            """ + anchor)
    anchor = "bool CGame::Initialise(const char* datFile)\n#endif\n{\n    if(!Re3ModHostValidateRequired())return false;"
    edit("core/Game.cpp", anchor, anchor + "\n    extern void BetaLiveBeginGame();\n    BetaLiveBeginGame();")
    anchor = "return const_cast<wchar*>(Re3ModTextFallback(key,keyArray.Search(key, data.chars),WideErrorString));"
    edit("text/Text.cpp", anchor, """extern wchar* BetaLiveTranslation(const char*, wchar*);
    return const_cast<wchar*>(Re3ModTextFallback(key, BetaLiveTranslation(key, keyArray.Search(key, data.chars)), WideErrorString));""")

    # The file is already staged by Collection.cs for an installed Darkel pack.
    # Reserve its model slots during normal world construction. Gameplay uses
    # the existing deferred mission switch and can finish an active job first.
    edit("core/CollectionFeatures.h", 'static bool active = Component("valkyrie-darkel-missions", true);',
         'static bool active = BetaStory() ? StoryDarkel() : Component("valkyrie-darkel-missions", true);')
    host = "extras/DarkelHost.cpp"
    anchor = 'const Re3DarkelService* Re3CampaignDarkel(){'
    edit(host, anchor, '''bool BetaDarkelInstalled(){
    if (!CollectionFeatures::BetaStory()) return false;
    static const bool installed = []{
        std::error_code ec;
        const auto* base = std::getenv("GTA_COLLECTION_MOD_MENU");
        if (!base) return false;
        for (auto file : {"betadk.dat","betadk.ide","betadk.img","betadk.dir","betadk.col","betadk.tbl"})
            if (!std::filesystem::is_regular_file(std::filesystem::path(base)/"models"/file,ec)) return false;
        return true;
    }();
    return installed;
}
''' + anchor)
    edit(host, 'static const bool story=CollectionFeatures::BetaStory() && CollectionFeatures::Component("beta-darkel",false);',
         'const bool story = CollectionFeatures::DarkelActive() && BetaDarkelInstalled();')
    edit("core/Game.cpp", 'if (CollectionFeatures::StoryDarkel())\n        CFileLoader::LoadLevel("MODELS\\\\BETADK.DAT");',
         'extern bool BetaDarkelInstalled();\n    if (BetaDarkelInstalled())\n        CFileLoader::LoadLevel("MODELS\\\\BETADK.DAT");')
    edit("weapons/WeaponInfo.cpp", "if (!worldTable && CollectionFeatures::StoryDarkel()) {",
         "extern bool BetaDarkelInstalled();\n    if (!worldTable && BetaDarkelInstalled()) {")
    anchor = "void Re3DarkelUpdate(){"
    edit("extras/DarkelMissionHost.cpp", anchor, '''bool BetaSwitchDarkel(bool enabled){
    extern bool BetaDarkelInstalled();
    if (!BetaDarkelInstalled()) return false;
    CollectionFeatures::DarkelRequested() = enabled;
    UpdateCollectionDarkel();
    return CollectionFeatures::DarkelRequested() == enabled;
}
''' + anchor)
