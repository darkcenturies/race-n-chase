// Installed only on the two rearranged pages. The original callbacks remain
// available to profiles using the original menu layout.
void RncRestoreDisplay(int8 action)
{
    if (action != FEOPTION_ACTION_SELECT) return;

    for (const auto& row : aScreens[MENUPAGE_DISPLAY_SETTINGS].m_aEntries) {
        if (row.m_Action == MENUACTION_NOTHING) break;
        const char* key = row.m_EntryName;
        if (!strcmp(key, "FED_BRI")) CMenuManager::m_PrefsBrightness = 256;
        else if (!strcmp(key, "FEM_LOD")) {
            // The profile preset also initializes the separate City settings.
            const auto city = Re3View;
            CMenuManager::m_PrefsLOD = CRenderer::ms_lodDistScale = Re3ResetDisplayRanges();
            Re3View = city;
        }
        else if (!strcmp(key, "FEM_VSC")) CMenuManager::m_PrefsVsyncDisp = CMenuManager::m_PrefsVsync = true;
        else if (!strcmp(key, "FEM_FRM")) CMenuManager::m_PrefsFrameLimiter = 0;
#ifdef EXTENDED_COLOURFILTER
        else if (!strcmp(key, "FED_MBL")) CPostFX::MotionBlurOn = true;
#else
        else if (!strcmp(key, "FED_TRA") && !CMBlur::BlurOn) {
            CMBlur::BlurOn = true;
            CMBlur::MotionBlurOpen(Scene.camera);
        }
#endif
        else if (!strcmp(key, "FED_SUB")) CMenuManager::m_PrefsShowSubtitles = true;
        else if (!strcmp(key, "FED_WIS")) CMenuManager::m_PrefsUseWideScreen = AR_AUTO;
        else if (!strcmp(key, "FED_RES")) FrontEndMenuManager.m_nDisplayVideoMode = FrontEndMenuManager.m_nPrefsVideoMode;
    }
    FrontEndMenuManager.SaveSettings();
}

void RncRestoreGraphics(int8 action)
{
    if (action != FEOPTION_ACTION_SELECT) return;

    for (const auto& row : aScreens[MENUPAGE_GRAPHICS_SETTINGS].m_aEntries) {
        if (row.m_Action == MENUACTION_NOTHING) break;
        const char* key = row.m_EntryName;
        // Keep the active window mode. MSAA is locked during gameplay.
#ifdef MULTISAMPLING
        if (!strcmp(key, "FED_AAS") && FrontEndMenuManager.m_bGameNotLoaded)
            FrontEndMenuManager.m_nPrefsMSAALevel = FrontEndMenuManager.m_nDisplayMSAALevel = 0;
#endif
#ifdef NO_ISLAND_LOADING
        if (!strcmp(key, "FEM_ISL") && row.m_Action == MENUACTION_CFO_SELECT) {
#ifdef EX_MISC
            constexpr int8 mode = CMenuManager::ISLAND_LOADING_HIGH;
#else
            constexpr int8 mode = CMenuManager::ISLAND_LOADING_LOW;
#endif
            const int8 before = CMenuManager::m_PrefsIslandLoading;
            CMenuManager::m_PrefsIslandLoading = mode;
            if (before != mode && row.m_CFOSelect->changeFunc)
                row.m_CFOSelect->changeFunc(before, mode);
        }
#endif
#ifdef PS2_ALPHA_TEST
        if (!strcmp(key, "FEM_2PR")) gPS2alphaTest = false;
#endif
#ifdef EXTENDED_COLOURFILTER
        if (!strcmp(key, "FED_CLF")) CPostFX::EffectSwitch = CPostFX::POSTFX_NORMAL;
#endif
#ifdef EXTENDED_PIPELINES
        if (!strcmp(key, "FED_VPL")) CustomPipes::VehiclePipeSwitch = CustomPipes::VEHICLEPIPE_MATFX;
        if (!strcmp(key, "FED_PRM")) CustomPipes::RimlightEnable = true;
        if (!strcmp(key, "FED_WLM")) CustomPipes::LightmapEnable = true;
        if (!strcmp(key, "FED_RGL")) CustomPipes::GlossEnable = true;
#endif
    }
    FrontEndMenuManager.SaveSettings();
}
