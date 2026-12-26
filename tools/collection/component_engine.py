"""Bind collection switches to the final, pinned engine integration points."""
from pathlib import Path


def harbor_windows(edit):
    pixel = "extras/PixelHost.cpp"
    # The shared DX9 route normally selects unqualified apartment panes only.
    # Harbor also has the original GTA III office model IDs and their LODs.
    edit(pixel, '#include "FacadeWindowLayouts.h"',
         '#include "FacadeWindowLayouts.h"\n#include "../../vendor/librw/src/PixelBuildingSurface.h"')
    edit(pixel, "void Re3PixelFacadeMaterial(", """static bool harborWindows=false;
bool CollectionReplacesWindow(CEntity* entity){
    if(!harborWindows || !entity || !entity->IsBuilding())return false;
    auto* model=CModelInfo::GetModelInfo(entity->GetModelIndex());
    return model && gta2k::pixel::HasMeasuredWindowReplacement(model->GetModelName());
}
void Re3PixelFacadeMaterial(""")
    edit(pixel, "collectingMaterials=Re3PixelUsesSurface();", """collectingMaterials=Re3PixelUsesSurface();
        static const bool offices=CollectionFeatures::Enabled("GTA_COLLECTION_HARBOR_WINDOWS");
        harborWindows=offices && collectingMaterials && NightFixtureIntensity()>0.f &&
            rw::d3d::d3ddevice && MakeFacadeAtlas(rw::d3d::d3ddevice);""")
    edit(pixel, "submittedMaterials.clear();submittedMaterialSet.clear();collectingMaterials=false;",
         "submittedMaterials.clear();submittedMaterialSet.clear();collectingMaterials=false;harborWindows=false;")
    edit(pixel, "SelectFacadeWindow(texture->name,texture->raster->width,texture->raster->height,",
         """const auto tile=FindFacadeTile(texture->name,texture->raster->width,texture->raster->height,harborWindows);
        if(tile && boundFacadePage!=(tile-1)/TilesPerPage){
            boundFacadePage=(tile-1)/TilesPerPage;
            rw::d3d::d3ddevice->SetTexture(FacadeAtlasSlot,facadePages[boundFacadePage]);
        }
        if(tile)ApplyFacadeTile(tile,FacadeLayouts[tile-1].warmPercent*.01f,""")
    edit(pixel, "night,gta2k::pixel::FacadeSeed(entity->GetPosition()),layout);",
         """night,gta2k::pixel::FacadeSeed(entity->GetPosition()),layout,harborWindows?entity->GetModelIndex():-1);
        if(harborWindows && layout[2]>0.f){
            const auto& p=entity->GetPosition();
            const float hour=CClock::GetHours()+CClock::GetMinutes()/60.f;
            const float late=hour>=18.f?hour-22.f:hour+2.f;
            room[0]=.43f-.29f*std::clamp(late/5.f,0.f,1.f);
            // Only two placed Hepburn Heights blocks, on their brick glass.
            if(entity->GetModelIndex()==334 && !_stricmp(texture->name,"indmidbrwnten128")){
                if(std::abs(p.x-872.909f)<.1f && std::abs(p.y+225.791f)<.1f)room[1]=1.f;
                if(std::abs(p.x-949.731f)<.1f && std::abs(p.y+138.980f)<.1f)room[1]=-1.f;
            }
            room[2]=(CTimer::GetTimeInMilliseconds()%8000)*.001f;
            room[3]=2001.f;
        }""")
    # Skip the original geometry before depth, fading, material and bloom passes.
    edit("extras/PixelHost.h", "bool Re3PixelReplaceBeam(CEntity*);",
         "bool Re3PixelReplaceBeam(CEntity*);\nbool CollectionReplacesWindow(CEntity*);")
    for path, arg in (("entities/Entity.cpp", "this"), ("renderer/Renderer.cpp", "ent"),
                      ("rw/VisibilityPlugins.cpp", "e"), (pixel, "entity")):
        old = f"Re3PixelReplaceBeam({arg})"
        edit(path, old, f"{old} || CollectionReplacesWindow({arg})")
    edit(pixel, "if(Re3PixelIsWindowOverlay(e))Draw", "if(Re3PixelIsWindowOverlay(e) && !CollectionReplacesWindow(e))Draw")
    edit("extras/PipelineD3D9.h", "waterWindowOverlay=Re3PixelIsWindowOverlay(entity);",
         "if(CollectionReplacesWindow(entity))continue;\n            waterWindowOverlay=Re3PixelIsWindowOverlay(entity);")


def beta_ao(source, edit):
    pixel = "extras/PixelHost.cpp"
    for part in ("BetaAO.h", "BetaAO.inc"):
        (source / "src/extras" / part).write_bytes(Path(__file__).with_name(part).read_bytes())
    anchor = "void* Depth(rw::Camera* camera,void* native){"
    edit(pixel, anchor, '#include "BetaAO.h"\n' + anchor)
    edit(pixel, "if(!api)return native;uint64_t id=", "if(!api)return BetaAO::Depth(camera,native);uint64_t id=")
    edit(pixel, "return api->depth(api->user,id,native);",
         """void* selected=api->depth(api->user,id,native);
    return id==1 ? BetaAO::Depth(camera,native,selected) : selected;""")
    edit(pixel, "void Release(){if(const auto* api=Service())",
         "void Release(){BetaAO::Release();if(const auto* api=Service())")
    edit(pixel, "void Re3PixelRender(){WeatherPass(false,false);if(const auto* api=Bind())api->render(api->user);}",
         """void Re3PixelRender(){WeatherPass(false,false);if(const auto* api=Bind())api->render(api->user);BetaAO::Render();}
unsigned CollectionBetaAoFrames(){return BetaAO::frames;}
bool CollectionBetaAoSupported(){
    return BetaAO::Supported();
}""")


def beta_live_sources(edit):
    """Keep live selections independent of read-locked session files."""
    frontend = "core/Frontend.cpp"
    begin = "#ifdef LIBERTY_EX // LibertyExtended folder - menu.txd"
    edit(frontend, begin, """    if (const char* chosen = CollectionFeatures::BetaMenuFile()) {
        CTxdStore::LoadTxd(menuTxdSlot, chosen);
    } else {
""" + begin)
    end = "CTxdStore::AddRef(menuTxdSlot);"
    edit(frontend, end, "}\n\t" + end)

    handling = "vehicles/HandlingMgr.cpp"
    edit(handling, '#include "HandlingMgr.h"', '#include "HandlingMgr.h"\n#include "CollectionFeatures.h"')
    begin = 'CFileMgr::SetDir("DATA");'
    edit(handling, begin, r"""if (const char* chosen = CollectionFeatures::BetaHandlingFile()) {
        CFileMgr::SetDir("");
        const auto size = CFileMgr::LoadFile(chosen, work_buff, sizeof(work_buff), "r");
        if (size <= 0 || !std::strstr(reinterpret_cast<const char*>(work_buff), ";the end\n")) {
            CollectionFeatures::BetaHandlingFile() = nullptr;
            return;
        }
    } else {
        """ + begin)
    end = 'CFileMgr::SetDir("");\n\n\tstart = (char*)work_buff;'
    edit(handling, end, 'CFileMgr::SetDir("");\n    }\n\n\tstart = (char*)work_buff;')
    anchor = "bool CollectionBetaAoSupported(){"
    edit("extras/PixelHost.cpp", anchor, """bool CollectionPixelMatches(bool enabled){
    if(pixelSuspended==enabled)return false;
    const auto* api=Service();
    return enabled ? api && api->setting(api->user,0)!=0 : !api;
}
""" + anchor)


def bedford_sign(edit):
    # The only SCROLL_STORE is attached to the original Broadway office.
    # Leave message updates, timing and the other ten displays alone.
    file = "renderer/Fluff.cpp"
    edit(file, '#include "Fluff.h"', '#include "Fluff.h"\n#include "CollectionFeatures.h"')
    render = "void CScrollBar::Render()\n{"
    edit(file, render, render + """
	if (m_Type == SCROLL_STORE && CollectionFeatures::BedfordAvenue())
		return;
""")


def beta_vegetation(source, edit):
    loader = "core/FileLoader.cpp"
    # Expose the pinned tree and shadow lists without enabling extra model flags.
    edit(loader, "char *TreeNames[] = {", "#endif\nchar *TreeNames[] = {")
    anchor = "#endif\n\nRpAtomic*\nCFileLoader::SetRelatedModelInfoCB"
    edit(loader, anchor, '#include "CollectionBetaVegetation.inc"\n\nRpAtomic*\nCFileLoader::SetRelatedModelInfoCB')
    part = "CollectionBetaVegetation.inc"
    (source / "src/core" / part).write_bytes(Path(__file__).with_name(part).read_bytes())
    anchor = "gpRelatedModelInfo->SetAtomic(n, atomic);"
    edit(loader, anchor, "FilterBetaPlantMeshes(gpRelatedModelInfo->GetModelName(), atomic);\n\t" + anchor)
    anchor = "CollectionPropScene scene(filename);"
    edit(loader, anchor, anchor + "\n    const bool betaVegetation = BetaVegetationScene(filename);")
    anchor = "if (scene.skipInstance(line)) break;"
    edit(loader, anchor, anchor + "\n            if (betaVegetation && OmitBetaVegetation(line)) break;")


def vice_beta_display(source, edit):
    # Keep the engine's fade/flash state and Forever's independent palette.
    # In the early HUD the heart uses its own ink, distinct from the digits.
    hud = "renderer/Hud.cpp"
    aqua = (118, 230, 219)
    palette = {
        "MONEY_COLOR": aqua, "CLOCK_COLOR": aqua, "HEALTH_COLOR": aqua, "ARMOUR_COLOR": aqua,
        "AMMO_COLOR": (245, 33, 187), "NOTWANTED_COLOR": (44, 58, 103),
        "WANTED_COLOR": (111, 199, 255), "WANTED_COLOR_FLASH": (84, 125, 193),
    }
    for name, rgb in palette.items():
        color = ", ".join(map(str, rgb))
        edit(hud, f"\tCFont::SetColor({name});",
             f"\tCFont::SetColor(CollectionFeatures::ViceBetaHud() ? CRGBA({color}, {name}.a) : {name});")
    edit(hud, "// CFont::SetColor(HEALTH_COLOR);",
         "if (CollectionFeatures::ViceBetaHud()) CFont::SetColor(CRGBA(245, 0, 183, HEALTH_COLOR.a));")

    # A fresh process has no player skin name yet, even if the frontend
    # read a selection from the profile. Accept only staged Beta choices.
    game = "core/Game.cpp"
    edit(game, '#include "common.h"', '#include "common.h"\n#include "CollectionModMenu.h"')
    edit(game, "CWorld::Players[0].LoadPlayerSkin();", """{
        auto& player = CWorld::Players[0];
        const char* saved = FrontEndMenuManager.m_PrefsSkinFile;
        const char* bitmap = nullptr;
        if (CollectionFeatures::ViceBetaSkins() && !player.m_aSkinName[0] &&
            saved[0] && strlen(saved) < sizeof(player.m_aSkinName)) {
            char leaf[sizeof(player.m_aSkinName) + 4];
            snprintf(leaf, sizeof(leaf), "%s.bmp", saved);
            bitmap = CollectionModMenu::SkinBitmap(leaf, false);
        }
        if (bitmap && *bitmap) player.SetPlayerSkin(saved);
        else player.LoadPlayerSkin();
    }""")

    for name in ("ViceBetaSkin.hlsl", "ViceBetaSkin.inc", "ViceBetaSkin.cmake"):
        (source / "src/extras" / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    with (source / "src/CMakeLists.txt").open("a", encoding="ascii") as cmake:
        cmake.write("\ninclude(extras/ViceBetaSkin.cmake)\n")
    pipes = "extras/custompipes_d3d9.cpp"
    edit(pipes, "namespace CustomPipes {", '#include "ViceBetaSkin.inc"\n\nnamespace CustomPipes {')
    edit(pipes, "CreateRimLightPipes(void)\n{", """CreateRimLightPipes(void)
{
    if (CollectionFeatures::Component("vc-beta-demo", false))
        viceBetaSkinPS = rw::d3d::createPixelShader((void*)ViceBetaSkinPS);""")
    edit(pipes, "DestroyRimLightPipes(void)\n{", """DestroyRimLightPipes(void)
{
    if (viceBetaSkinPS) rw::d3d::destroyPixelShader(viceBetaSkinPS);
    viceBetaSkinPS = nil;""")
    stock = "setPixelShader(default_tex_PS);"
    selected = "setPixelShader(CollectionViceSkinShader(m->texture));"
    anchor = "if(inst->material->texture){\n\t\t\td3d::setTexture(0, m->texture);\n\t\t\t"
    edit(pipes, anchor + stock, anchor + selected)
    regular = "../vendor/librw/src/d3d/d3d9skin.cpp"
    edit(regular, '#include "rwd3d9.h"', '#include "rwd3d9.h"\nextern void* CollectionViceSkinShader(const rw::Texture*);')
    edit(regular, stock, selected)


def vice_intro_upload(edit):
    """Lock the managed movie texture directly, without a temporary surface."""
    movie = "core/IntroMovie.cpp"
    edit(movie, '#include "IntroMovie.h"', '#include "IntroMovie.h"\n#ifdef RW_D3D9\n#include <d3d9.h>\n#endif')
    edit(movie, "static bool hasNewFrame;", """static bool hasNewFrame;
static unsigned failedUploads;

#ifdef RW_D3D9
static bool
UploadMovieFrame(RwRaster *raster, plm_frame_t *frame)
{
    if (!raster || raster->type != rw::Raster::TEXTURE || raster->privateFlags ||
        raster->width <= 0 || raster->height <= 0 || frame->width != unsigned(raster->width) ||
        frame->height != unsigned(raster->height))
        return false;
    auto *native = GETD3DRASTEREXT(raster);
    auto *texture = static_cast<IDirect3DTexture9 *>(native->texture);
    if (!texture || native->lockedSurf || native->format != D3DFMT_X8R8G8B8)
        return false;

    D3DLOCKED_RECT rect{};
    if (FAILED(texture->LockRect(0, &rect, nullptr, D3DLOCK_NOSYSLOCK)))
        return false;
    const bool writable = rect.pBits && rect.Pitch >= raster->width * 4;
    if (writable)
        plm_frame_to_bgra(frame, static_cast<uint8_t *>(rect.pBits), rect.Pitch);
    const HRESULT result = texture->UnlockRect(0);
    return writable && SUCCEEDED(result);
}
#endif""")
    anchor = "RwUInt8 *pixels = RwRasterLock(raster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH);"
    edit(movie, anchor, """#ifdef RW_D3D9
    hasNewFrame = UploadMovieFrame(raster, frame);
    failedUploads = hasNewFrame ? 0 : failedUploads + 1;
#else
    """ + anchor + "\n    if (!pixels) { ++failedUploads; return; }\n    failedUploads = 0;")
    edit(movie, "RwRasterUnlock(raster);\n\thasNewFrame = true;",
         "RwRasterUnlock(raster);\n\thasNewFrame = true;\n#endif")
    edit(movie, "frameSprite.m_pTexture = RwTextureCreate(raster);", """hasNewFrame = false;
    failedUploads = 0;
    if (!raster) {
        CIntroMovie::Close();
        return false;
    }
    frameSprite.m_pTexture = RwTextureCreate(raster);
    if (!frameSprite.m_pTexture) {
        RwRasterDestroy(raster);
        CIntroMovie::Close();
        return false;
    }""")
    # Never destroy the decoder inside its own video callback.
    edit(movie, "plm_decode(movie, elapsed);", """plm_decode(movie, elapsed);
    if (failedUploads >= 3) {
        debug("Intro movie skipped after repeated texture upload failures\\n");
        return false;
    }""")


def vice_heads(source, edit):
    """Use the existing VC skin list and save key for local head choices."""
    for part in ("ViceHeads.inc", "ViceHeads.h"):
        (source / "src/renderer" / part).write_bytes(Path(__file__).with_name(part).read_bytes())
    skin = "renderer/PlayerSkin.cpp"
    edit(skin, "RpClump *gpPlayerClump;", '#include "ViceHeads.inc"\n\nRpClump *gpPlayerClump;')
    edit(skin, "CTxdStore::RemoveTxdSlot(m_txdSlot);",
         "ViceHeads::Shutdown();\n\tCTxdStore::RemoveTxdSlot(m_txdSlot);")
    edit(skin, "const bool generic=strcmp(DEFAULT_SKIN_NAME,texName)==0 || !texName[0];",
         """if (ViceHeads::Choice(texName)>0 && ViceHeads::Available()) texName=DEFAULT_SKIN_NAME;
    const bool generic=strcmp(DEFAULT_SKIN_NAME,texName)==0 || !texName[0];""")
    # Keep the preview in its own viewport above the Apply button.
    edit(skin, "const RwV3d pos = { 1.35f, 0.35f, 7.725f };", """RwV3d pos = { 1.35f, 0.35f, 7.725f };
    D3DVIEWPORT9 oldView{};
    RwBool zTest=0,zWrite=0;
    RwCullMode cull=rwCULLMODECULLNONE;
    auto* device=rw::d3d::d3ddevice;
    bool portrait=ViceHeads::Available() && device && SUCCEEDED(device->GetViewport(&oldView));
    if (portrait) {
        auto view=oldView;
        view.Width=DWORD(oldView.Height*.322f);
        view.Height=DWORD(oldView.Height*.398f);
        view.X=oldView.X+(oldView.Width-view.Width)/2-DWORD(oldView.Height*.421f);
        view.Y=oldView.Y+DWORD(oldView.Height*.36f)-view.Height/2;
        portrait=SUCCEEDED(device->SetViewport(&view));
        if (portrait) {
            pos={0.0f,-.89f*.322f/.398f*(9.f/16.f),1.52f};
            RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&zTest);
            RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&zWrite);
            RwRenderStateGet(rwRENDERSTATECULLMODE,&cull);
            device->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1.0f,0);
            RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)TRUE);
            RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)TRUE);
            RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLBACK);
        }
    }""")
    edit(skin, "RwFrameRotate(frame, &axis, rotation, rwCOMBINEPRECONCAT);",
         """if (portrait) {
        const float scale=1.7f*(9.f/16.f);
        const RwV3d zoom={scale*oldView.Width/oldView.Height,scale*.322f/.398f,1.7f};
        RwFrameScale(frame,&zoom,rwCOMBINEPRECONCAT);
    }
    const bool posed=portrait && ViceHeads::portraitIdle.Apply(GetFirstAtomic(gpPlayerClump));
    const float turn=portrait ? (posed ? 0.f : 180.f)+17.0f*sinf(CTimer::GetTimeInMillisecondsPauseMode()*.00085f) : rotation;
    RwFrameRotate(frame, &axis, turn, rwCOMBINEPRECONCAT);""")
    edit(skin, "RpClumpRender(gpPlayerClump);",
         """RpClumpRender(gpPlayerClump);
    if (portrait) {
        device->SetViewport(&oldView);
        RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)(uintptr_t)cull);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)(uintptr_t)zTest);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)(uintptr_t)zWrite);
    }""")
    menu = "core/Frontend.cpp"
    edit(menu, 'MENU_Y(220.0f), TheText.Get("FET_APP")',
         'MENU_Y((ViceHeads::Available() ? 270.0f : 220.0f)), TheText.Get("FET_APP")')
    for file in (menu, "core/Game.cpp", "rw/VisibilityPlugins.cpp", "peds/Ped.cpp",
                 "objects/CutsceneObject.cpp", "core/Streaming.cpp"):
        edit(file, '#include "common.h"', '#include "common.h"\n#include "ViceHeads.h"')
    edit(menu, "m_pSkinListHead.nextSkin = nil;", """while (m_pSkinListHead.nextSkin) {
            auto* old=m_pSkinListHead.nextSkin;
            m_pSkinListHead.nextSkin=old->nextSkin;
            delete old;
        }""")
    edit(menu, "m_nSkinsTotal = 0;", "m_pSkinListHead.nextSkin=nullptr;\n\tm_nSkinsTotal = 0;")
    edit(menu, "bool SkinFound = false;",
         "bool SkinFound = ViceHeads::Choice(m_PrefsSkinFile)>0 && ViceHeads::Available();")
    anchor = 'OutputDebugString("Finished enumerating skin files.");'
    edit(menu, anchor, """if (ViceHeads::Available()) {
            auto* row=m_pSkinListHead.nextSkin;
            auto* rest=row->nextSkin;
            strcpy(row->skinNameDisplayed,ViceHeads::Label(0));
            for (int i=1;i<7;++i) {
                row->nextSkin=new tSkinInfo{};
                row=row->nextSkin;
                row->skinId=i;
                strcpy(row->skinNameOriginal,ViceHeads::Key(i));
                strcpy(row->skinNameDisplayed,ViceHeads::Label(i));
            }
            row->nextSkin=rest;
            for (;rest;rest=rest->nextSkin) rest->skinId+=6;
            m_nSkinsTotal+=6;
            for (row=m_pSkinListHead.nextSkin;row;row=row->nextSkin)
                if (!strcmp(m_PrefsSkinFile,row->skinNameOriginal)) {
                    m_nSelectedListRow=row->skinId;
                    m_nFirstVisibleRowOnList=Max(0,row->skinId-MAX_VISIBLE_LIST_ROW+1);
                    break;
                }
        }
        """ + anchor)
    edit(menu, "if (m_nSelectedListRow != lastSelectedSkin) {",
         """if (m_nSelectedListRow != lastSelectedSkin || (ViceHeads::Available() &&
                    (strcmp(m_aSkinName,m_pSelectedSkin->skinNameOriginal) ||
                     strcmp(CWorld::Players[0].m_aSkinName,m_pSelectedSkin->skinNameOriginal)))) {""")
    edit("core/Game.cpp", "if (bitmap && *bitmap) player.SetPlayerSkin(saved);",
         """if (ViceHeads::Available() && ViceHeads::Choice(saved)>=0)
            player.SetPlayerSkin(saved[0] ? saved : DEFAULT_SKIN_NAME);
        else if (bitmap && *bitmap) player.SetPlayerSkin(saved);""")
    # RenderPlayerCB is used by the starter outfit and the frontend preview.
    anchor = "RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic), SetTextureCB, CWorld::Players[0].m_pSkinTexture);"
    edit("rw/VisibilityPlugins.cpp", anchor, anchor + """
    extern RpClump *gpPlayerClump;
    ViceHeads::Draw head(atomic,RpAtomicGetClump(atomic)==gpPlayerClump ? nullptr : "player");""")
    edit("peds/Ped.cpp", "CEntity::Render();", """{
        const char* outfit=IsPlayer() ? CModelInfo::GetModelInfo(GetModelIndex())->GetModelName() : nullptr;
        ViceHeads::Draw head(outfit && GetClump() && stricmp(outfit,"player") ? GetFirstAtomic(GetClump()) : nullptr, outfit);
        CEntity::Render();
    }""")
    edit("objects/CutsceneObject.cpp", '#include "CutsceneObject.h"',
         '#include "CutsceneObject.h"\n#include "ModelInfo.h"')
    edit("objects/CutsceneObject.cpp", "CObject::Render();", """{
        const char* model=CModelInfo::GetModelInfo(GetModelIndex())->GetModelName();
        ViceHeads::Draw head(!strnicmp(model,"csplay",6) && GetClump() ? GetFirstAtomic(GetClump()) : nullptr,model);
        CObject::Render();
    }""")
    # There is no CSPLAY12 in either archive. Keep the script's CSPLAY
    # fallback for the completion shirt. The Beta biker slot has its own rig.
    anchor = 'char *curname = CModelInfo::GetModelInfo(MI_PLAYER)->GetModelName();'
    edit("core/Streaming.cpp", anchor, anchor + """
        if (!stricmp(curname,"play13") && ViceHeads::Available() && ms_pExtraObjectsDir->FindItem("csplay13",pos,size))
            modelName="csplay13";""")


def vice_drop_off(edit):
    # Both the mission component and the otherwise uncalled scene must match.
    manager = "animation/CutsceneMgr.cpp"
    edit(manager, '#include "Pools.h"', '''#include "Pools.h"
#include "CollectionFeatures.h"
#include "Shadows.h"
#include "Automobile.h"
#include "CarCtrl.h"

static bool BetaDropOff(const char* scene)
{
    return !CGeneral::faststricmp(scene, "INT_M2") &&
        CollectionFeatures::Component("vc-beta-missions", false);
}''' + "\n\n" + Path(__file__).with_name("vice_arrival.inc").read_text(encoding="utf-8-sig"))
    objects = "objects/CutsceneObject.cpp"
    edit(objects, '#include "CutsceneObject.h"', '''#include "CutsceneObject.h"
extern void PlaceBetaArrival(CCutsceneObject &);''')
    # Bind the interpolated root before the engine builds the skin matrices.
    anchor = "if ( RwObjectGetType(m_rwObject) == rpCLUMP )\n\t\tUpdateRpHAnim();"
    edit(objects, anchor, '''extern void DrawBetaArrival(CCutsceneObject &);
    DrawBetaArrival(*this);
    ''' + anchor)
    anchor = "WorldPreview::OrientLibertyHead(*this);"
    edit(objects, anchor, anchor + "\n\t\tPlaceBetaArrival(*this);", multiple=True)
    edit(objects, "ApplyMoveSpeed();", "ApplyMoveSpeed();\n\t\tPlaceBetaArrival(*this);")
    anchor = "ms_cutsceneTimer += CTimer::GetTimeStepNonClippedInSeconds();"
    edit(manager, anchor, anchor + '''
    if (BetaDropOff(ms_cutsceneName)) TickBetaArrival();''')
    anchor = "CCarAI::UpdateCarAI(this);\n\t\tCCarCtrl::SteerAICarWithPhysics(this);"
    edit("vehicles/Automobile.cpp", anchor, '''extern bool DriveBetaArrival(CAutomobile *);
        if (!DriveBetaArrival(this)) {
            CCarAI::UpdateCarAI(this);
            CCarCtrl::SteerAICarWithPhysics(this);
        }''')
    anchor = "ms_running = true;"
    edit(manager, anchor, anchor + '''
    if (BetaDropOff(ms_cutsceneName)) StartBetaArrival();''')
    anchor = "if (!ms_loaded) return;\n\tCTimer::Suspend();"
    edit(manager, anchor, anchor + '''
    StopBetaArrival();''')
    edit("core/Cam.cpp", "*out += TheCamera.m_vecCutSceneOffset;", '''extern bool BetaArrivalCamera(CVector &);
    if (!BetaArrivalCamera(*out))
        *out += TheCamera.m_vecCutSceneOffset;''')
    anchor = "TheCamera.DeleteCutSceneCamDataMemory();"
    edit(manager, anchor, anchor + '''
        if (BetaDropOff(ms_cutsceneName))
            TheCamera.Cams[TheCamera.ActiveCam].Alpha = 0.0f;''')
    anchor = "pNewAnim->SetCurrentTime(0.0f);"
    edit(manager, anchor, '''// Delay the parked car's rear door through the passenger exit.
    if (BetaDropOff(ms_cutsceneName) && !CGeneral::faststricmp(animName, "MERCED"))
        pNewAnim->speed = 0.86f;
    ''' + anchor)
    # Slot one borrows a stream ID, leaving the stock recording available
    # in slot two. Never replace a game WAV or alter the stream directory.
    anchor = "OpenStreamedSound(stream, nFile);\n\t\tif ( !stream->Setup() )"
    edit("audio/sampman_oal.cpp", anchor, r'''extern bool BetaArrivalAudio();
        if (!(nStream == 1 && nFile == STREAMED_SOUND_MISSION_INTRO1 && BetaArrivalAudio() &&
              stream->Open("AUDIO\\INT_M2.WAV", GetStreamedSampleRate(nFile))))
            OpenStreamedSound(stream, nFile);
        if ( !stream->Setup() )''')
    # INT_M2 has no cutscene track. Use stream zero for the same station
    # selected by INTRO at handoff. Leave both mission streams alone.
    music = "audio/MusicManager.cpp"
    anchor = "case MUSICMODE_CUTSCENE: SampleManager.SetStreamedVolumeAndPan(MAX_VOLUME, 63, TRUE); break;"
    edit(music, anchor, '''case MUSICMODE_CUTSCENE:
                extern bool BetaArrivalAudio();
                if (m_nPlayingTrack == STREAMED_SOUND_RADIO_FLASH && BetaArrivalAudio())
                    SampleManager.SetStreamedVolumeAndPan(12, 63, FALSE);
                else
                    SampleManager.SetStreamedVolumeAndPan(MAX_VOLUME, 63, TRUE);
                break;''')
    anchor = "SampleManager.StartPreloadedStreamedFile();"
    edit(music, anchor, '''{
            extern bool BetaArrivalAudio();
            if (BetaArrivalAudio()) {
                if (SampleManager.StartStreamedFile(STREAMED_SOUND_RADIO_FLASH, GetTrackStartPos(STREAMED_SOUND_RADIO_FLASH))) {
                    m_nPlayingTrack = STREAMED_SOUND_RADIO_FLASH;
                    SampleManager.SetStreamedVolumeAndPan(12, 63, FALSE);
                }
            } else {
                SampleManager.StartPreloadedStreamedFile();
            }
        }''')


def patch_beta_navigation(source, edit):
    extras = source / "src/extras"
    target = extras / "beta-navigation"
    target.mkdir(exist_ok=True)
    root = Path(__file__).resolve().parents[2] / "src"
    for path in ("NavigationColour.hpp", "source/UiPalette.h", "source/ObjectiveColour.h"):
        (target / Path(path).name).write_bytes((root / path).read_bytes())
    header = Path(__file__).with_name("BetaNavigation.h")
    (extras / header.name).write_bytes(header.read_bytes())
    host = "extras/HudHost.cpp"
    edit(host, '#include "HudService.h"', '#include "HudService.h"\n#include "BetaNavigation.h"')
    anchor = 'uint32 Colour(uint32 role,uint32 original){'
    edit(host, anchor, """bool BetaNavigation(){
    return CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory();
}
uint32 Colour(uint32 role,uint32 original){
    if(BetaNavigation())return BetaNavigationColour(role,original);
    """)
    # Entity markers otherwise bypass the colour adapter when the Masks HUD is absent.
    anchor = 'if(!Service()){C3dMarkers::PlaceMarker(id,type,pos,size,r,g,b,a,period,fraction,rotate);return;}'
    edit(host, anchor, anchor.replace('!Service()', '!BetaNavigation() && !Service()'))
    # The native waypoint has a coral fill (R=255) with a black border.
    anchor = 'void Gta2kDrawObjectiveWaypoint(CSprite2d& original,const CRect& bounds,uint8 alpha){'
    edit(host, anchor, anchor + """
    if(BetaNavigation()){
        original.Draw(bounds,Unpack(Colour(RE3_HUD_WAYPOINT,0xffffff00u|alpha)));
        return;
    }
    """)


def patch(source: Path, vice: bool):
    def edit(file, old, new, multiple=False):
        target = source / "src" / file
        text = target.read_bytes().decode("latin1").replace("\r\n", "\n")
        if new in text and old not in text.replace(new, ""):
            return
        if not text.count(old) or (not multiple and text.count(old) != 1):
            raise ValueError(f"{target}: missing or ambiguous component anchor {old[:48]}")
        target.write_bytes(text.replace(old, new).encode("latin1"))

    if not vice:
        from tools.collection.beta_darkel import bind
        bind(source, edit)
        bedford_sign(edit)
        girls = source / "src/extras/GirlsHost.cpp"
        if girls.is_file():
            root = Path(__file__).resolve().parents[2] / "src"
            for name in ("val/GirlsModule.h", "val/GirlsModule.cpp", "source/OpeningScenePolicy.h",
                         "mod_api/GirlsService.h", "mod_api/CharacterService.h"):
                target = girls.parent / "collection-girls" / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((root / name).read_bytes())
            edit("extras/GirlsHost.cpp", '#include "GirlsHost.h"',
                 '#include "GirlsHost.h"\n#include "CollectionFeatures.h"\n#include "collection-girls/val/GirlsModule.h"')
            anchor = 'const Re3GirlsService* Service(){'
            edit("extras/GirlsHost.cpp", anchor, anchor + """
    static const bool betaGirls = CollectionFeatures::BetaStory() &&
        CollectionFeatures::Component("beta-luigis-girls", false);
    if (betaGirls) {
        static const auto* shared = [] { CampaignGirlsStart(true); return CampaignGirlsApi(); }();
        return shared;
    }
    """)
        scene = "animation/CutsceneMgr.cpp"
        edit(scene, '#include "TempColModels.h"', '#include "TempColModels.h"\n#include "CollectionFeatures.h"')
        anchor = 'ms_running = true;\n\tms_cutsceneTimer = 0.0f;'
        edit(scene, anchor, Path(__file__).with_name("beta_butler.inc").read_text(encoding="utf-8") + '\t' + anchor)
        busker_source = source / "src/extras/BuskerHost.cpp"
        if busker_source.is_file():
            root = Path(__file__).resolve().parents[2] / "src"
            bundled = busker_source.parent / "collection-buskers"
            for name in ("val/BuskerModule.cpp", "val/BuskerModule.h", "val/CharacterMath.h", "val/OptionalMod.h",
                         "mod_api/BuskerService.h", "mod_api/CharacterService.h", "ExtendedGripMath.h",
                         "source/BuskerMotion.h", "source/BuskerTiming.h"):
                target = bundled / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes((root / name).read_bytes())
            edit("extras/BuskerHost.cpp", '#include "BuskerHost.h"',
                 '#include "BuskerHost.h"\n#include "CollectionFeatures.h"\n'
                 '#include "collection-buskers/val/BuskerModule.h"\n'
                 '#include "collection-buskers/val/OptionalMod.h"')
            anchor = 'if(!campaign||campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(buskers)||!campaign->buskers)return nullptr;'
            edit("extras/BuskerHost.cpp", anchor, """if(!campaign||campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(buskers)||!campaign->buskers){
    if (CampaignCollectionState("valkyrie-buskers") < 0) return nullptr;
    static const auto* shared = [] {
        CampaignBuskerStart(std::filesystem::current_path(), true, CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory());
        return CampaignBuskerApi();
    }();
    return shared;
}""")
        # In exclusive DX9 the selected video mode owns the camera dimensions.
        # Reset can synchronously dispatch window messages while surfaces are released.
        for message in ("WM_SIZE", "WM_SIZING"):
            entry = f"case {message}:\n\t\t{{"
            edit("skel/win/win.cpp", entry, entry +
                 "\n#ifdef RW_D3D9\n\t\t\tif (RwInitialised && PSGLOBAL(fullScreen)) return 0L;\n#endif")
        # Yield to the existing Win32 message loop while the extra splash is visible.
        # Both a new demo and Restart Demo enter GS_INIT_PLAYING_GAME.
        load_case = "case GS_INIT_PLAYING_GAME:\n\t\t\t\t\t{"
        edit("skel/win/win.cpp", load_case, load_case + """
                        static bool holdingSplash = false;
                        static DWORD splashStart = 0;
                        if (CollectionFeatures::LongerLoadingScreens()) {
                            if (!holdingSplash) {
                                LoadingScreen(nil, nil, GetRandomSplashScreen());
                                splashStart = GetTickCount();
                                holdingSplash = true;
                            }
                            const DWORD elapsed = GetTickCount() - splashStart;
                            if (elapsed < 2000) {
                                MsgWaitForMultipleObjects(0, NULL, FALSE, 2000 - elapsed, QS_ALLINPUT);
                                break;
                            }
                        }
                        holdingSplash = false;""")
        e3_logo = Path(__file__).with_name("CollectionE3Logo.inc")
        (source / "src/renderer" / e3_logo.name).write_bytes(e3_logo.read_bytes())
        hud = "renderer/Hud.cpp"
        edit(hud, "void CHud::Draw()\n{", '#include "CollectionE3Logo.inc"\n\nvoid CHud::Draw()\n{')
        anchor = "if (m_Wants_To_Draw_Hud && !TheCamera.m_WideScreenOn) {"
        edit(hud, anchor, anchor + "\n        DrawCollectionE3Logo();\n"
             "        const bool betaHudColours = CollectionFeatures::BetaHud();")
        # Use one flat gold for the clock, weapon, ammunition and active stars.
        # Health keeps its warm orange and countdowns use a brighter red.
        weapon_gold = (254, 201, 121)
        # The retail atlas attenuates the sampled #DBD26B armour ink.
        health_orange = (242, 107, 51)
        timer_red = (255, 0, 0)
        hud_source = (source / "src" / hud).read_text(encoding="latin1")
        for field, rgb in (
            ("CLOCK", weapon_gold), ("MONEY", (206, 66, 40)),
            ("ARMOUR", (226, 218, 111)), ("HEALTH", health_orange),
            ("WANTED", weapon_gold), ("TIMER", timer_red),
            ("COUNTER", timer_red),
        ):
            previous = f"{field}_COLOR"
            extended = f"Re3HudAvailable()?Gta2kMoneyClockRGBA():{previous}"
            if f"CFont::SetColor({extended});" in hud_source:
                previous = extended
            rgb_args = ", ".join(str(channel) for channel in rgb)
            edit(hud, f"CFont::SetColor({previous});",
                 f"CFont::SetColor(betaHudColours ? CRGBA({rgb_args}, 255) : ({previous}));", True)
        frenzy = "control/Darkel.cpp"
        edit(frenzy, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        timer = "CRGBA(150, 100, 255, 255)"
        timer_rgb = ", ".join(str(channel) for channel in timer_red)
        edit(frenzy, f"CFont::SetColor({timer});",
             f"CFont::SetColor(CollectionFeatures::BetaHud() ? CRGBA({timer_rgb}, 255) : {timer});")
        edit(frenzy, "CFont::SetColor(CRGBA(255, 128, 128, 255));",
             "CFont::SetColor(CollectionFeatures::BetaHud() ? CRGBA(255, 0, 0, 255) : CRGBA(255, 128, 128, 255));")
        anchor = "void CHud::Shutdown()\n{"
        edit(hud, anchor, "namespace { void ReleaseCollectionE3Logo(); }\n" + anchor +
             "\n    ReleaseCollectionE3Logo();")
        anchor = "\t\tint32 AmmoAmount = CWeaponInfo::GetWeaponInfo"
        edit(hud, anchor, "\t\tconst bool betaWeaponHud = CollectionFeatures::BetaWeaponHud();\n" + anchor)
        edit(hud, '\t\t\tsprintf(sTemp, "%d-%d", Ammo, Clip);',
             '\t\t\tif (betaWeaponHud)\n\t\t\t\tsprintf(sTemp, "%d", Ammo + Clip);\n'
             '\t\t\telse\n\t\t\t\tsprintf(sTemp, "%d-%d", Ammo, Clip);')
        anchor = "\t\t\tDrawWeaponIcon\n\t\t*/"
        # The opaque lower band of the Beta frame ends beside the health digits.
        # Stock font batches leave linear filtering on. The sprite UVs extend
        # past 1, so wrapping leaks the gold top edge into the bottom shadow.
        # Keep the Beta icon pixel sharp, then restore both axes and filtering.
        edit(hud, anchor, anchor + """
        const float weaponHeight = SCREEN_SCALE_Y(betaWeaponHud ? 62.0f : 64.0f);
        uint32 iconFilter = 0, iconU = 0, iconV = 0;
        if (betaWeaponHud) {
            RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &iconFilter);
            RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSU, &iconU);
            RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSV, &iconV);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
            RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSCLAMP);
        }""")
        edit(hud, "SCREEN_SCALE_Y(27.0f)+SCREEN_SCALE_Y(64.0f)", "SCREEN_SCALE_Y(27.0f)+weaponHeight", True)
        edit(hud, "CFont::SetScale(SCREEN_SCALE_X(0.4f), SCREEN_SCALE_Y(0.6f));",
             """if (betaWeaponHud) {
            RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)(uintptr_t)iconU);
            RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)(uintptr_t)iconV);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)(uintptr_t)iconFilter);
        }
        CFont::SetScale(SCREEN_SCALE_X(0.4f) * (betaWeaponHud ? .8f : 1.0f),
                        SCREEN_SCALE_Y(0.6f) * (betaWeaponHud ? .82f : 1.0f));""")
        ammo_x = "CHud::Layout().ammoX" if "CHud::Layout().ammoX" in hud_source else "AMMO_X"
        weapon_x = "CHud::Layout().weaponX" if "CHud::Layout().weaponX" in hud_source else "WEAPON_X"
        anchor = f"CFont::SetColor(AMMO_COLOR);\n\t\t\tCFont::PrintString(SCREEN_SCALE_FROM_RIGHT({ammo_x}), SCREEN_SCALE_Y(73.0f), sPrint);"
        ammo_draw = """if (betaWeaponHud) {
                const auto shadow = CFont::Details.dropShadowPosition;
                const auto shadowColor = CFont::Details.dropColor;
                CFont::SetColor(CRGBA(BETA_WEAPON_RGB, 255));
                CFont::SetDropShadowPosition(1);
                CFont::SetDropColor(CRGBA(0, 0, 0, 255));
                CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(WEAPON_X) + SCREEN_SCALE_X(32.0f),
                                   SCREEN_SCALE_Y(27.0f) + weaponHeight * .68f, sPrint);
                CFont::SetDropShadowPosition(shadow);
                CFont::Details.dropColor = shadowColor;
            } else {
                CFont::SetColor(betaHudColours ? CRGBA(BETA_WEAPON_RGB, 255) : AMMO_COLOR);
                CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(AMMO_X), SCREEN_SCALE_Y(73.0f), sPrint);
            }"""
        weapon_rgb = ", ".join(str(channel) for channel in weapon_gold)
        edit(hud, anchor, ammo_draw.replace("AMMO_X", ammo_x).replace("WEAPON_X", weapon_x)
             .replace("BETA_WEAPON_RGB", weapon_rgb))
        controller_art = Path(__file__).with_name("CollectionControllerArt.h")
        (source / "src/core" / controller_art.name).write_bytes(controller_art.read_bytes())
        for file in ("renderer/Font.cpp", "core/Frontend.cpp"):
            edit(file, '#include "common.h"', '#include "common.h"\n#include "CollectionControllerArt.h"')
        for method in ("LoadButtons", "LoadPCKeys"):
            anchor = f'CFont::{method}(const char* txdPath)\n{{'
            edit("renderer/Font.cpp", anchor, anchor + '\n    txdPath = CollectionControllerArt::Resolve(txdPath);')
        anchor = 'if (controllerTypesPaths[type])'
        edit("core/Frontend.cpp", anchor, 'const char* controllerArt = CollectionControllerArt::Resolve(controllerTypesPaths[type]);\n\tif (controllerArt)')
        for method in ('CFileMgr::OpenFile(', 'CTxdStore::LoadTxd(txdSlot, '):
            edit("core/Frontend.cpp", method + 'controllerTypesPaths[type])', method + 'controllerArt)')

        vehicle = "modelinfo/VehicleModelInfo.cpp"
        variants = Path(__file__).with_name("CollectionVehicleVariants.inc")
        (source / "src/modelinfo" / variants.name).write_bytes(variants.read_bytes())
        anchor = "void\nCVehicleModelInfo::DeleteRwObject(void)\n{"
        edit(vehicle, anchor, '#include "CollectionVehicleVariants.inc"\n\n' + anchor +
             '\n    CollectionRestoreVehicle(*this);')
        anchor = "CVehicleModelInfo::CreateInstance(void)\n{"
        edit(vehicle, anchor, anchor + "\n    CollectionPrepareVehicle(*this);")

        language = Path(__file__).with_name("CollectionLanguage.h")
        (source / "src/core" / language.name).write_bytes(language.read_bytes())
        for file in ("text/Text.cpp", "core/Frontend.cpp"):
            edit(file, '#include "Frontend.h"', '#include "Frontend.h"\n#include "CollectionLanguage.h"')
        anchor = "void\nCText::Load(void)\n{"
        edit("text/Text.cpp", anchor, anchor +
             "\n    CMenuManager::m_PrefsLanguage = CollectionLanguage::Locale(CMenuManager::m_PrefsLanguage);")
        anchor = 'length = CFileMgr::LoadFile(ModLoader_RegisterAndGetGxtFile_Unsafe(filename), filedata, 0x40000, "rb");'
        edit("text/Text.cpp", anchor, """const auto translated = CollectionLanguage::TextFile(filename);
    if (!translated.empty()) {
        CFileMgr::SetDir("");
        length = CFileMgr::LoadFile(translated.c_str(), filedata, 0x40000, "rb");
    } else """ + anchor)
        anchor = "if (m_bFrontEnd_ReloadObrTxtGxt) {"
        edit("core/Frontend.cpp", anchor, anchor + "\n        m_PrefsLanguage = CollectionLanguage::Locale(m_PrefsLanguage);")

        peds = Path(__file__).with_name("CollectionPedVariants.inc")
        (source / "src/modelinfo" / peds.name).write_bytes(peds.read_bytes())
        anchor = "void\nCPedModelInfo::DeleteRwObject(void)\n{"
        edit("modelinfo/PedModelInfo.cpp", anchor, '#include "CollectionPedVariants.inc"\n\n' + anchor +
             '\n    CollectionRestorePed(*this);')
        anchor = "RwObject*\nCClumpModelInfo::CreateInstance(void)\n{"
        edit("modelinfo/ClumpModelInfo.cpp", anchor, "extern void CollectionPreparePed(CPedModelInfo&);\n\n" +
             anchor + "\n    if(GetModelType() == MITYPE_PED) CollectionPreparePed(*static_cast<CPedModelInfo*>(this));")

        sound = "audio/sampman_oal.cpp"
        banks = Path(__file__).with_name("CollectionSoundBanks.inc")
        (source / "src/audio" / banks.name).write_bytes(banks.read_bytes())
        edit("audio/sampman.h", "public:\n", "public:\n\tbool ReloadCollectionSoundBanks(bool enabled);\n")
        edit(sound, "CChannel aChannel[NUM_CHANNELS];", """CChannel aChannel[NUM_CHANNELS];
static std::vector<uint8> collectionTyreSamples;
static bool collectionSoundBanksChanged;
#include "CollectionSoundBanks.inc"
""")
        edit(sound, "Re3SampleBankRelease();", "Re3SampleBankRelease();\n    collectionTyreSamples.clear();\n    collectionSoundBanksChanged = false;")
        anchor = "if(nSfx>=NEW_SAMPLEBANK_START && nSfx<TOTAL_AUDIO_SAMPLES){addr=Re3SampleBankAddress(nSfx);if(!addr)return FALSE;}"
        edit(sound, anchor, """if (collectionSoundBanksChanged && nSfx >= NEW_SAMPLEBANK_START && nSfx < NEW_SAMPLEBANK_START + 3) {
        const auto& sample = m_aSamples[nSfx];
        if (!sample.nSize || uint64(sample.nOffset) + sample.nSize > collectionTyreSamples.size()) return FALSE;
        addr = reinterpret_cast<uintptr>(collectionTyreSamples.data() + sample.nOffset);
    } else """ + anchor)

        neo = "extras/custompipes_d3d9.cpp"
        edit(neo, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        edit(neo, "if(VehiclePipeSwitch == VEHICLEPIPE_MATFX){",
             "if(!CollectionFeatures::WorldMaterials() || VehiclePipeSwitch == VEHICLEPIPE_MATFX){")
        for guard in ("!LightmapEnable", "!GlossEnable", "!RimlightEnable"):
            edit(neo, f"if({guard})", f"if(!CollectionFeatures::WorldMaterials() || {guard})", True)

    font = "renderer/Font.cpp"
    for slot in ("slot", "Slot"):
        edit(font, f'ModLoader_FontsTxd({slot}, "MODELS/FONTS',
             f'CollectionLoadFontDictionary({slot}, "MODELS/FONTS', True)
    fonts = Path(__file__).with_name("CollectionFontReload.inc").read_text()
    edit(font, "void\nCFont::Initialise(void)", fonts + "\nvoid\nCFont::Initialise(void)")
    if not vice:
        edit(font, "\tSetScale(1.0f, 1.0f);\n\tSetSlantRefPoint", "\tCollectionAlphaWidths(collectionAlphaFonts);\n\tSetScale(1.0f, 1.0f);\n\tSetSlantRefPoint")
    # Keep the loaded HUD slot and gameplay counters. Replace its dictionary
    # only after RenderWare successfully decodes the new one.
    hud = source / "src/renderer/Hud.cpp"
    snippet = Path(__file__).with_name("CollectionHudReload.inc").read_text()
    particles="core/Game.cpp"
    anchor='int particleTxdSlot = CTxdStore::AddTxdSlot("particle");'
    edit(particles,anchor,anchor+'\n    if(CollectionFeatures::ParticleDictionary()) CTxdStore::LoadTxd(particleTxdSlot,CollectionFeatures::ParticleDictionary());\n    else {')
    anchor='CTxdStore::AddRef(particleTxdSlot);'
    edit(particles,anchor,'}\n    '+anchor)
    loader = "core/FileLoader.cpp"
    edit(loader,'#include "FileLoader.h"','#include "FileLoader.h"\nstatic bool CollectionGenericName(const char*,const char*);')
    (source / "src/core/CollectionGenericModels.inc").write_text(Path(__file__).with_name("CollectionGenericModels.inc").read_text())
    anchor="void\nCFileLoader::LoadModelFile(const char *filename)\n{"
    variant="wheels" if vice else "weapons"
    edit(loader,anchor,'#include <vector>\nextern const char* CollectionGenericFile(bool,const char*);\n#include "CollectionGenericModels.inc"\n'+anchor+
         '\n    if(CollectionGenericName(filename,"MODELS\\\\GENERIC\\\\'+variant.upper()+'.DFF"))\n        if(const char* selected=CollectionGenericFile('+str(vice).lower()+',"'+variant+'.dff"))filename=selected;')
    if vice:
        vehicle="modelinfo/VehicleModelInfo.cpp"
        anchor='fd = ModLoader_CarcolsDat(CollectionFeatures::ForeverCampaign() ? "FOREVER_CARCOLS.DAT" : "CARCOLS.DAT", "r");'
        edit(vehicle,anchor,'extern const char* CollectionGenericFile(bool,const char*);\n    if(const char* file=CollectionGenericFile(true,"carcols.dat"))fd=CFileMgr::OpenFile(file,"r");\n    else '+anchor)
        anchor='clump = (RpClump*)CClumpModelInfo::CreateInstance();'
        edit(vehicle,anchor,anchor+'\n    if (m_wheelId>=0 && m_vehicleType==VEHICLE_TYPE_CAR) {\n        auto* wheel=static_cast<CSimpleModelInfo*>(CModelInfo::GetModelInfo(m_wheelId));\n        if(wheel && wheel->m_atomics[0])RpClumpForAllAtomics(clump,[](RpAtomic* part,void* data){\n            if(RpAtomicGetRenderCallBack(part)==CVisibilityPlugins::RenderWheelAtomicCB)RpAtomicSetGeometry(part,(RpGeometry*)data,0);\n            return part;\n        },RpAtomicGetGeometry(wheel->m_atomics[0]));\n    }')
        anchor='strcpy(txdname, line+11);'
        edit(loader,anchor,anchor+'\n            extern const char* CollectionGenericFile(bool,const char*);\n            if(CollectionGenericName(txdname,"MODELS\\\\GENERIC\\\\WHEELS.TXD")){if(const char* selected=CollectionGenericFile(true,"wheels.txd")){\n                auto* chosen=LoadTexDictionary(selected);\n                AddTexDictionaries(savedTxd,chosen);RwTexDictionaryDestroy(chosen);POP_MEMID();continue;\n            }}')
    else:
        weapon="weapons/WeaponInfo.cpp"
        anchor='CWeaponInfo::LoadWeaponData(void)\n{'
        edit(weapon, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"\n#include <cstring>')
        edit(weapon,anchor,anchor+"""
    extern const char* CollectionGenericFile(bool,const char*);
    const char* worldTable = CollectionFeatures::WorldWeaponTable();
    const char* variant = worldTable ? worldTable : CollectionGenericFile(false,"weapon.dat");""")
        edit(weapon,'Gta2kUpstateFile("data/weapon.dat").c_str()', '(variant ? variant : Gta2kUpstateFile("data/weapon.dat").c_str())',multiple=True)
        for fn in ("ModLoader_WeaponDat", "CFileMgr::LoadFile"):
            original = f'buflen = {fn}((variant ? variant : Gta2kUpstateFile("data/weapon.dat").c_str()), work_buff, sizeof(work_buff), "r");'
            edit(weapon, original, 'if(worldTable) {\n        CFileMgr::SetDir("");\n'
                 '        buflen = CFileMgr::LoadFile(worldTable, work_buff, sizeof(work_buff), "r");\n'
                 '    } else ' + original, True)
        anchor = 'weaponType = FindWeaponType(weaponName);'
        edit(weapon, anchor, anchor + """
        if (worldTable) {
            if (weaponType < 0 || weaponType >= WEAPONTYPE_TOTALWEAPONS ||
                (weaponType == WEAPONTYPE_UNARMED && _stricmp(weaponName, "Unarmed")) ||
                !CAnimManager::GetAnimAssociation(ASSOCGRP_STD, animToPlay) ||
                (std::strcmp(anim2ToPlay, "null") && !CAnimManager::GetAnimAssociation(ASSOCGRP_STD, anim2ToPlay)))
                continue;
            // Inventory, pickups and script objects keep their registered models.
            if (weaponType >= WEAPONTYPE_GOLFCLUB && aWeaponInfo[weaponType].m_nModelId < 0)
                continue;
            modelId = aWeaponInfo[weaponType].m_nModelId;
        }""")

    if vice:
        skin = "renderer/PlayerSkin.cpp"
        edit(skin,'#include "PlayerSkin.h"','#include "PlayerSkin.h"\n#include "CollectionFeatures.h"\n#include "CollectionModMenu.h"\n#include <functional>\n#include <string>')
        anchor="int32 width, height, depth, format;"
        edit(skin,anchor,anchor+"""
    const bool generic=strcmp(DEFAULT_SKIN_NAME,texName)==0 || !texName[0];
    const auto leaf=std::string(texName)+".bmp";
    const char* file=CollectionModMenu::SkinBitmap(leaf.c_str(),generic);
    if(file && !*file){
        if(!generic)return GetSkinTexture(DEFAULT_SKIN_NAME);
        return nullptr;
    }
    // A material may retain a reference to the previous texture. Distinct
    // dictionary names allow that texture to live until its final release.
    char bankName[32];
    const char* textureName=texName;
    if (file) {
        const bool blue = CollectionFeatures::ViceBetaSkins() && (generic || !stricmp(texName, "player"));
        snprintf(bankName, sizeof(bankName), "%s%016llx", blue ? "vcblue_" : "collection",
                 (unsigned long long)std::hash<std::string>{}(file));
        textureName = bankName;
    }""")
        edit(skin,"tex = RwTextureRead(texName, NULL);","tex = RwTextureRead(textureName, NULL);")
        edit(skin,"RtBMPImageRead(gString)","RtBMPImageRead(file ? file : gString)")
        edit(skin,"RwTextureSetName(tex, texName);","RwTextureSetName(tex, textureName);")
        menu="core/Frontend.cpp"
        edit(menu,'if (strcmp(FindFileData.cFileName, DEFAULT_SKIN_NAME) != 0) {','const char* bitmap=CollectionModMenu::SkinBitmap(FindFileData.cFileName,false);\n\t\t\tif ((!bitmap || *bitmap) && strcmp(FindFileData.cFileName, DEFAULT_SKIN_NAME) != 0) {')
        audio = "audio/sampman_oal.cpp"
        edit(audio, '#include "sampman.h"', '#include "sampman.h"\n#include "CollectionFeatures.h"')
        edit(audio, "OpenStreamedSound(CStream *stream, uint32 nFile)\n{\n\ttStreamedPath paths[MAX_STREAMED_PATHS];\n\tint32 count = GetStreamedPaths(nFile, paths);\n\tfor", """OpenStreamedSound(CStream *stream, uint32 nFile)\n{\n\ttStreamedPath paths[MAX_STREAMED_PATHS];\n\tint32 count = GetStreamedPaths(nFile, paths);
    if (nFile == STREAMED_SOUND_RADIO_FLASH && CollectionFeatures::FlashVariant() >= 0) {
        const char* file = CollectionFeatures::FlashVariant() ? "collection-live/vc-beta-flash/on.adf" : "collection-live/vc-beta-flash/off.adf";
        if (stream->Open(file, GetStreamedSampleRate(nFile))) {
            nStreamLength[nFile] = stream->GetLengthMS();
            return true;
        }
    }
\tfor""")
        edit(audio, "OpenStreamedSound(stream, nFile);\n\t\n\tif ( stream->Setup() )", """OpenStreamedSound(stream, nFile);
    if (nFile == STREAMED_SOUND_RADIO_FLASH && CollectionFeatures::FlashVariant() >= 0 && nStreamLength[nFile])
        position %= nStreamLength[nFile];
\t
\tif ( stream->Setup() )""")
    if vice:
        sights = [("gpLaserSightTex", "sitelaser", None), ("gpLaserDotTex", "laserdot", "laserdotm"),
                  ("gpViewFinderTex", "viewfinder_128", "viewfinder_128m")]
        snippet = snippet.replace("// Vice City sights", "\n".join(
            f'    sight({var}, "{name}", ' + (f'"{mask}");' if mask else 'nil);') for var, name, mask in sights))
        import re
        colours = re.findall(r'^CRGBA (\w+) = CollectionFeatures::(?:Component\("forever-hud", CollectionFeatures::ForeverCampaign\(\)\)|ForeverCampaign\(\)) \? ([^;]+);', hud.read_text(encoding="latin1"), re.M)
        snippet = snippet.replace("// Forever colours", "\n".join(f"    {var} = foreverColours ? {colours};" for var, colours in colours))
    edit("renderer/Hud.cpp", '#include "common.h"', '#include "common.h"\n#include <string>\nstatic std::string collectionHudFile;')
    edit("renderer/Hud.cpp", "void CHud::Initialise()", snippet + "\nvoid CHud::Initialise()")

    edit("renderer/Hud.cpp", 'ModLoader_HudTxd(HudTXD, "MODELS/HUD.TXD");',
         'if (!collectionHudFile.empty()) CTxdStore::LoadTxd(HudTXD, collectionHudFile.c_str());\n'
         '\telse ModLoader_HudTxd(HudTXD, "MODELS/HUD.TXD");', True)

    menu = "core/Frontend.cpp"
    key = "aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName"
    if vice:
        x = "MENU_X_LEFT_ALIGNED(aScreens[m_nCurrScreen].m_aEntries[i].m_X)"
        y = "MENU_Y(aScreens[m_nCurrScreen].m_aEntries[i].m_Y MINUS_SCROLL_OFFSET)"
        anchor = "if (leftText) {\n"
        draw = f"CollectionModMenu::DrawMarks({key}, leftText, {x} - SCREEN_SCALE_X(2), {y} + SCREEN_SCALE_Y(4));"
        # Only the foreground pass contains the muted-row branch.
        anchor = "CFont::SetColor(CRGBA(gray, gray, gray, FadeIn(255)));\n\t\t\t\t\t}\n\t\t\t\t\t" + anchor
        edit(menu, anchor, anchor + "\t\t\t\t\t\t" + draw + "\n")
    else:
        # Format the resolved text after settings callbacks supply their labels.
        # Both shadow and foreground passes and the line count use these copies.
        edit(menu, "if(!campaignRow){", f"""const wchar* originalModLabel = leftText;
            if(!campaignRow){{
                leftText = CollectionModMenu::NativeCaption({key}, leftText);
                rightText = CollectionModMenu::NativeCaption({key}, rightText, true);""")
        title_key = "aScreens[m_nCurrScreen].m_ScreenName"
        edit(menu, f"TheText.Get({title_key})",
             f"CollectionModMenu::NativeCaption({title_key}, TheText.Get({title_key}))", True)
        call = "CFont::PrintString(itemX, itemY, leftText);"
        edit(menu, call, f"if (textLayer == 1) CollectionModMenu::DrawMarks({key}, originalModLabel, itemX - SCREEN_SCALE_X(2), itemY + SCREEN_SCALE_Y(4));\n\t\t\t\t" + call)
        edit("core/main.cpp", 'if (CollectionFeatures::IiiBeta())\n\t\tname = "loadsc0";',
             'if (CollectionFeatures::BetaLoading())\n\t\tname = "loadsc0";')
        from tools.collection.story_loading_switch import install as install_story_loading
        install_story_loading(source, edit)
        edit("core/Game.cpp", "if (CollectionFeatures::IiiDemo()) {",
             'if (CollectionFeatures::Component("alpha-free-roam", CollectionFeatures::IiiAlpha()) && !CollectionFeatures::BetaPause()) {')
        # Keep the native quit action and Escape handling. Draw the paused world
        # through the same scene path used by the save overlay, without entering its UI.
        main = "core/main.cpp"
        scene_gate = "if((!FrontEndMenuManager.m_bMenuActive || FrontEndMenuManager.m_bRenderGameInMenu) &&"
        edit(main, scene_gate, """const bool betaPauseScene = FrontEndMenuManager.m_bMenuActive &&
           !FrontEndMenuManager.m_bGameNotLoaded && CollectionFeatures::UseBetaPauseOverlay() &&
           (FrontEndMenuManager.m_nCurrScreen == MENUPAGE_NONE || FrontEndMenuManager.m_nCurrScreen == MENUPAGE_PAUSE_MENU);
        if((!FrontEndMenuManager.m_bMenuActive || FrontEndMenuManager.m_bRenderGameInMenu || betaPauseScene) &&""")
        edit(main, "if (!FrontEndMenuManager.m_bRenderGameInMenu) {",
             "if (!FrontEndMenuManager.m_bRenderGameInMenu && !betaPauseScene) {")
        # Idle polls the active frontend once per rendered frame. Logical ticks
        # must not consume key or mouse edges before the menu sees them.
        edit("core/Game.cpp", "\tCPad::UpdatePads();",
             "\tif (!FrontEndMenuManager.m_bMenuActive) CPad::UpdatePads();")
        # Lift the logo only on pause to make room for eight full-height rows.
        for logo, x, y, right, bottom in (("GTA3LOGO", 205, 70, 435, 180), ("GTALOGO", 225, 40, 415, 210)):
            anchor = (f"MENUSPRITE_{logo}].Draw(CRect(MENU_X_LEFT_ALIGNED({x}.0f), MENU_Y({y}.0f), "
                      f"MENU_X_LEFT_ALIGNED({right}.0f), MENU_Y({bottom}.0f))")
            offset = "(m_nCurrScreen == MENUPAGE_PAUSE_MENU ? 44.0f : 0.0f)"
            edit(menu, anchor, anchor.replace(f"MENU_Y({y}.0f)", f"MENU_Y({y}.0f - {offset})")
                                     .replace(f"MENU_Y({bottom}.0f)", f"MENU_Y({bottom}.0f - {offset})"))
        process = "CMenuManager::Process(void)\n{"
        edit(menu, process, process + """
	if (CollectionFeatures::BetaPause() && !m_bGameNotLoaded) {
		CPad *pad = CPad::GetPad(0);
		const bool fullPause = pad->GetEscapeJustDown() &&
			(pad->GetLeftShift() || pad->GetRightShift() || pad->GetShift());
		if (!m_bMenuActive)
			CollectionFeatures::FullBetaPause() = fullPause;
		else if (fullPause && CollectionFeatures::UseBetaPauseOverlay() && m_nCurrScreen == MENUPAGE_PAUSE_MENU) {
			CollectionFeatures::FullBetaPause() = true;
			m_nCurrOption = 0;
			return; // Consume the chord before Escape can also resume play.
		}
	} else {
		CollectionFeatures::FullBetaPause() = false;
	}
""")
        pause_rows = """namespace {
class BetaPauseRows {
    using Screen = std::remove_reference_t<decltype(aScreens[0])>;
    Screen& page = aScreens[MENUPAGE_PAUSE_MENU];
    Screen saved;
    bool active;
public:
    explicit BetaPauseRows(bool enabled) : active(enabled)
    {
        if (!active)
            return;
        saved = page;
        for (auto& row : page.m_aEntries)
            row = {};
        page.m_aEntries[0] = saved.m_aEntries[0];
        page.m_aEntries[0].m_Action = MENUACTION_CANCELGAME;
        strcpy(page.m_aEntries[0].m_EntryName, "ML_E3QT");
    }

    ~BetaPauseRows()
    {
        if (active)
            page = saved;
    }
};
} // namespace

"""
        edit(menu, "void\nCMenuManager::DrawFrontEnd()",
             pause_rows + "void\nCMenuManager::DrawFrontEnd()")
        for anchor in (
            '\tif (m_nCurrOption == 0 && aScreens[m_nCurrScreen].m_aEntries[0].m_Action == MENUACTION_LABEL)',
            'CMenuManager::ProcessButtonPresses(void)\n{',
        ):
            scope = '\tBetaPauseRows betaRows(CollectionFeatures::UseBetaPauseOverlay() && m_nCurrScreen == MENUPAGE_PAUSE_MENU);'
            replacement = anchor + '\n' + scope if anchor.endswith('{') else scope + '\n' + anchor
            edit(menu, anchor, replacement)

        frontend_text = (source / "src" / menu).read_text(encoding="latin1")
        pc_draw_start = frontend_text.rindex('#else\nvoid\nCMenuManager::DrawFrontEndNormal()')
        pc_draw_end = frontend_text.index('void\nCMenuManager::DrawPlayerSetupScreen()', pc_draw_start)
        pc_draw = frontend_text[pc_draw_start:pc_draw_end]
        background = ('\tif(!Re3CampaignMenuBackground(*this)){'
                      if '\tif(!Re3CampaignMenuBackground(*this)){' in pc_draw else '\tLoadSplash(nil);')
        content = pc_draw.index(background)
        after_logo = pc_draw.index('\tRwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);',
                                  pc_draw.index('// GTA LOGO'))
        pause_background = """\tconst bool betaPause = CollectionFeatures::UseBetaPauseOverlay() && m_nCurrScreen == MENUPAGE_PAUSE_MENU;
    if (betaPause) {
        m_nMenuFadeAlpha = 255;
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
    } else {
"""
        patched_draw = pc_draw[:content] + pause_background + pc_draw[content:after_logo] + '\t}\n' + pc_draw[after_logo:]
        patched_draw = patched_draw.replace('Re3CampaignMenuFrame(*this);', 'if (!betaPause) Re3CampaignMenuFrame(*this);')
        edit(menu, pc_draw, patched_draw)
        edit("renderer/Hud.cpp", "CollectionFeatures::IiiBeta() ? nil : name",
             'CollectionFeatures::BetaHud() ? nil : name')
        # The independent rim switch uses the original disc's gray edge without the black tint.
        edit("renderer/Hud.cpp", "Sprites[HUD_RADARDISC].Draw(rect, RADARDISC_COLOR);",
             """static const bool grayRim = (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
                CollectionFeatures::Component("e3-gray-radar-rim", false);
            Sprites[HUD_RADARDISC].Draw(rect, grayRim ? CRGBA(255,255,255,255) : RADARDISC_COLOR);""")
        # The district caption uses the sloped mixed-case bank in the HUD atlas.
        zone_shadow = "CFont::SetColor(CRGBA(0, 0, 0, fZoneAlpha));"
        edit("renderer/Hud.cpp", zone_shadow,
             "const bool betaDistrict = CollectionFeatures::BetaHud();\n"
             "\t\t\t\t\tconst float districtY = ZONE_Y + (betaDistrict ? 20.0f : 0.0f);\n"
             "\t\t\t\t\tif (betaDistrict) {\n"
             "\t\t\t\t\t\tconst bool spanish = FrontEndMenuManager.m_PrefsLanguage == CMenuManager::LANGUAGE_SPANISH;\n"
             "\t\t\t\t\t\tCFont::SetScale(SCREEN_SCALE_X(spanish ? 0.64f : 0.8f), SCREEN_SCALE_Y(1.05f));\n"
             "\t\t\t\t\t}\n\t\t\t\t\t" + zone_shadow)
        edit("renderer/Hud.cpp", "SCREEN_SCALE_FROM_BOTTOM(ZONE_Y)", "SCREEN_SCALE_FROM_BOTTOM(districtY)", True)
        edit("renderer/Hud.cpp", "CRGBA(ZONE_COLOR.r, ZONE_COLOR.g, ZONE_COLOR.b, fZoneAlpha)",
             "betaDistrict ? CRGBA(255, 255, 255, fZoneAlpha) : CRGBA(ZONE_COLOR.r, ZONE_COLOR.g, ZONE_COLOR.b, fZoneAlpha)")
        # Tint the time of day only while a countdown owns the HUD timer.
        edit("control/Darkel.h", "static bool FrenzyOnGoing();",
             "static bool FrenzyOnGoing();\n\tstatic bool HasCountdown() { return FrenzyOnGoing() && TimeLimit >= 0; }")
        clock_shadow = "CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(CLOCK_X) + SCREEN_SCALE_X_FIX(2.0f), SCREEN_SCALE_Y(22.0f) + SCREEN_SCALE_Y_FIX(2.0f), sPrint);"
        edit("renderer/Hud.cpp", clock_shadow,
             "const bool blackClock = CollectionFeatures::BetaHud() && (CUserDisplay::OnscnTimer.m_sEntries[0].m_nTimerOffset || "
             "(CUserDisplay::OnscnTimer.m_bProcessed && CUserDisplay::OnscnTimer.m_sEntries[0].m_bTimerProcessed) || "
             "CDarkel::HasCountdown());\n"
             "\t\tif (!blackClock)\n\t\t\t" + clock_shadow)
        clock_draw = "CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(CLOCK_X), SCREEN_SCALE_Y(22.0f), sPrint);"
        edit("renderer/Hud.cpp", clock_draw,
             "if (blackClock)\n\t\t\tCFont::SetColor(CRGBA(0, 0, 0, 255));\n\t\t" + clock_draw)
        from tools.collection.beta_counters import install as install_beta_counters
        install_beta_counters(source)
        from tools.collection.beta_blips import patch as patch_beta_blips
        patch_beta_blips(source)
        # Classic Bus has a driver and the same eight passenger slots as the
        # Coach in Beta Story. Use bus boarding so all slots can be assigned.
        bus_flag = "bIsBus = !!(pHandling->Flags & HANDLING_IS_BUS);"
        edit("vehicles/Automobile.cpp", bus_flag, bus_flag + """
    if (id == MI_BUS && CollectionFeatures::BetaStory()) {
        bIsBus = true;
        m_nNumMaxPassengers = ARRAY_SIZE(pPassengers);
    }""")
        from tools.collection.beta_bus_seating import install as install_school_bus
        install_school_bus(source, edit)
        from tools.collection.beta_scene_skip import bind as bind_scene_skip
        bind_scene_skip(edit)
        from tools.collection.beta_credits import bind as bind_credits
        bind_credits(edit)
        # Retain the old explicit red car cue outside the two Beta editions.
        car_arrow = "Gta2kPlaceEntityObjectiveMarker(i | (ms_RadarTrace[i].m_BlipIndex << 16), MARKERTYPE_ARROW, pos, 2.5f, 0, 128, 255, 255, 1024, 0.2f, 5);"
        edit("core/Radar.cpp", car_arrow,
             "const bool red = uint32(ms_RadarTrace[i].m_nColor) == 0xFF0000FFu;\n\t\t\t\t\t" +
             car_arrow.replace("0, 128, 255, 255", "red ? 255 : 0, red ? 0 : 128, red ? 0 : 255, 255"))
        # Pin the stream source across both halves of a vehicle or large TXD read.
        stream = "core/Streaming.cpp"
        edit(stream, '#include "common.h"', '#include "common.h"\n#include "CollectionModMenu.h"\n#include <map>')
        start = "bool\nCStreaming::ConvertBufferToObject(int8 *buf, int32 streamId)"
        edit(stream, start, "static std::map<int,const char*> collectionPendingStreams;\n\n" + start)
        target = "mem.length = cdsize * CDSTREAM_SECTOR_SIZE;\n\tstream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);"
        edit(stream, target, """mem.length = cdsize * CDSTREAM_SECTOR_SIZE;
    const bool isTxd = streamId >= STREAM_OFFSET_TXD;
    auto* model = isTxd ? nullptr : CModelInfo::GetModelInfo(streamId);
    const char* name = isTxd ? CTxdStore::GetTxdName(streamId-STREAM_OFFSET_TXD) : (model ? model->GetModelName() : nullptr);
    const char* replacement = CollectionModMenu::StreamFile(name,isTxd);
    stream = replacement ? RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,replacement) : nullptr;
    collectionPendingStreams.erase(streamId);
    if(stream)collectionPendingStreams.emplace(streamId,replacement);
    else stream=RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&mem);""")
        target = "mem.length = ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;\n\tstream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);"
        edit(stream, target, """mem.length = ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;
    const auto pending=collectionPendingStreams.find(streamId);
    stream=pending==collectionPendingStreams.end() ? RwStreamOpen(rwSTREAMMEMORY,rwSTREAMREAD,&mem)
                                                   : RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,pending->second);
    if(pending!=collectionPendingStreams.end())collectionPendingStreams.erase(pending);
    if(!stream)return false;""")
        # These readers run from DATA. Existing CPed objects keep their stats pointers.
        for file in ("peds/PedType.cpp", "peds/Population.cpp"):
            edit(file, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        for label, fn in (("PED.DAT","PedDat"),("PEDSTATS.DAT","PedStatsDat"),("PEDGRP.DAT","PedGrpDat")):
            group = fn == "PedGrpDat"
            file = "peds/Population.cpp" if group else "peds/PedType.cpp"
            args = '"r"' if group else '(uint8*)buf, 16 * 1024, "r"'
            original = f'ModLoader_{fn}("{label}", {args})'
            leaf = label.lower()
            choose = f'CollectionFeatures::PedDataFile("../collection-live/alpha-ped-behaviour/on-{leaf}","../collection-live/alpha-ped-behaviour/off-{leaf}")'
            api = "OpenFile" if group else "LoadFile"
            campaign = f'CollectionFeatures::WorldPedTable("../collection-live/world-behaviour/on-{leaf}","../collection-live/world-behaviour/off-{leaf}")'
            edit(file, original, f'{campaign} ? CFileMgr::{api}({campaign}, {args}) : '
                 f'CollectionFeatures::PedDataVariant() >= 0 ? CFileMgr::{api}({choose}, {args}) : {original}')
        fight = "peds/PedFight.cpp"
        edit(fight, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        anchor = r'buflen = ModLoader_FistfiteDat("DATA\\fistfite.dat", work_buff, sizeof(work_buff), "r");'
        edit(fight, anchor, """if(const char* file = CollectionFeatures::WorldPedTable("collection-live/world-behaviour/on-fistfite.dat",
        "collection-live/world-behaviour/off-fistfite.dat"))
        buflen = CFileMgr::LoadFile(file, work_buff, sizeof(work_buff), "r");
    else """ + anchor)
        edit(fight, 'tFightMoves[moveId].startFireTime = startFireTime / 30.0f;',
             'if(moveId >= NUM_FIGHTMOVES) return;\n        tFightMoves[moveId].startFireTime = startFireTime / 30.0f;')
        edit(fight, 'tFightMoves[moveId].animId = (AnimationId)animAssoc->animId;',
             'if(animAssoc) tFightMoves[moveId].animId = (AnimationId)animAssoc->animId;')
        frontend="core/Frontend.cpp"
        edit(frontend, '#include "common.h"', '#include "common.h"\n#include <type_traits>\n#include "CollectionFeatures.h"')
        edit(frontend, "for (int i = 0; i < ARRAY_SIZE(MapFilenames); i++) {", """RwTexDictionary* mapAtlas=nullptr;
    auto* previousMapBank=RwTexDictionaryGetCurrent();
    if(CollectionFeatures::AlphaMap() || CollectionFeatures::GtaRadar()){
        auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,CollectionFeatures::GtaRadar() ? "collection-live/g2k-radar/on" : "collection-live/alpha-radar/on");
        if(stream){
            if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil))mapAtlas=RwTexDictionaryGtaStreamRead(stream);
            RwStreamClose(stream,nil);
        }
        if(mapAtlas)RwTexDictionarySetCurrent(mapAtlas);
    }
    for (int i = 0; i < ARRAY_SIZE(MapFilenames); i++) {""")
        edit(frontend,"m_aMapSprites[i].SetAddressing(rwTEXTUREADDRESSBORDER);\n\t}",
             "m_aMapSprites[i].SetAddressing(rwTEXTUREADDRESSBORDER);\n\t}\n    if(mapAtlas){RwTexDictionarySetCurrent(previousMapBank);RwTexDictionaryDestroy(mapAtlas);}")
        mgr = "renderer/ParticleMgr.cpp"
        edit(mgr, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        for filename, prefix in ((r'"data\\particle.cfg"', ""), ("ParticleFilename", "../")):
            call = f'ModLoader_ParticleCfg({filename}, work_buff, ARRAY_SIZE(work_buff), "r");'
            replacement = (f'if (const char* chosen = CollectionFeatures::ParticleConfig()) {{\n'
                           f'        CFileMgr::SetDir("");\n'
                           f'        CFileMgr::LoadFile(chosen,work_buff,ARRAY_SIZE(work_buff),"r");\n'
                           f'    }} else {call}')
            edit(mgr, call, replacement)
        # Classic carcols can refer to stock vehicles absent from an alternate world's IDEs.
        edit("modelinfo/VehicleModelInfo.cpp",
             "CVehicleModelInfo *mi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(name, nil);\n\t\t\tassert(mi);",
             "auto *base = CModelInfo::GetModelInfo(name, nil);\n\t\t\tif (!base || base->GetModelType() != MITYPE_VEHICLE) continue;\n\t\t\tauto *mi = static_cast<CVehicleModelInfo*>(base);")
        if not (source / "src/extras/MenuPresentationHost.cpp").exists():
            return
        edit("extras/DialogueHost.cpp", '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        edit("extras/DialogueHost.cpp", "bool Init(){if(camera)", 'bool Init(){if(!CollectionFeatures::Portraits())return false;if(camera)')
        edit("extras/DialogueHost.cpp", "const Re3DialogueService* Service(){", "const Re3DialogueService* Service(){if(!CollectionFeatures::Portraits())return nullptr;")


        harbor_windows(edit)
        loader = "core/FileLoader.cpp"
        (source / "src/core/ExtraLights.h").write_bytes(Path(__file__).with_name("ExtraLights.h").read_bytes())
        edit(loader, "void\nCFileLoader::Load2dEffect", '#include "ExtraLights.h"\n\nvoid\nCFileLoader::Load2dEffect')
        edit(loader, "effect->light.flags = flags;", """effect->light.flags = flags;
        if(effect->light.range==0.f && effect->light.size>0.f && !(flags & LIGHTFLAG_FOG_ALWAYS))
            effect->light.range=ExtraLights::Range(id,mi->GetModelName());""")
        beta_ao(source, edit)
        beta_live_sources(edit)
        pixel = "extras/PixelHost.cpp"
        edit(pixel, '#include "PixelHost.h"', '#include "PixelHost.h"\n#include "CollectionFeatures.h"', True)
        edit(pixel, 'bool pixelSuspended=false;',
             'bool pixelSuspended=std::getenv("GTA_COLLECTION_PIXEL") && !CollectionFeatures::Enabled("GTA_COLLECTION_PIXEL");')
        edit(pixel, "void Re3PixelSuspend(bool value){", """bool CollectionPixelToggle(bool enabled){
    const bool before=pixelSuspended;
    pixelSuspended=false;
    const auto* api=Service();
    if(!api || !api->set_setting(api->user,0,enabled?1.f:0.f)){pixelSuspended=before;return false;}
    Re3PixelSuspend(!enabled);
    return true;
}
void Re3PixelSuspend(bool value){""")
        file = "extras/AppearanceHost.cpp"
        edit(file, '#include "AppearanceHost.h"', '#include "AppearanceHost.h"\n#include "CollectionModMenu.h"')
        edit(file, 'if(asset.kind!=RE3_APPEARANCE_FILE)return false;',
             'if(asset.kind!=RE3_APPEARANCE_FILE || !CollectionModMenu::AppearanceFileEnabled(asset.path))return false;')
        edit(file, 'if(asset->kind==RE3_APPEARANCE_FILE){std::error_code error;',
             'if(asset->kind==RE3_APPEARANCE_FILE){if(!CollectionModMenu::AppearanceFileEnabled(asset->path))return 0;std::error_code error;')
        edit(file, 'if(plan.bitmap)return Bitmap(plan.skin_texture.path,logical);',
             'if(plan.bitmap)return CollectionModMenu::AppearanceFileEnabled(plan.skin_texture.path) ? Bitmap(plan.skin_texture.path,logical) : nil;')
        file = "extras/LoadingHost.cpp"
        edit(file, '#include "LoadingHost.h"', '#include "LoadingHost.h"\n#include "CollectionFeatures.h"')
        edit(file, 'Re3LoadingNextScreen(){', 'Re3LoadingNextScreen(){if (!CollectionFeatures::PosterLoading()) return nullptr;')
        edit(file, 'Re3LoadingSplash(const char* selected){',
             'Re3LoadingSplash(const char* selected){if (!CollectionFeatures::PosterLoading() && selected && '
             'std::filesystem::path(selected).stem() != "news") return selected;')
        edit(file, '#include "CollectionFeatures.h"', '#include "CollectionFeatures.h"\n#include <filesystem>')
        edit("audio/oal/stream.cpp", "filename=station;\n    }",
             "filename=station;\n    } else if (const auto* cut=Re3CampaignCutBroadcast(filename)) {\n        filename=cut;\n    }")
        # A newly tuned replacement may be a different length from the previous
        # broadcast in the same slot. Update the audio and music clocks together.
        file = "audio/sampman_oal.cpp"
        anchor = "if (stream->Open(paths[i], GetStreamedSampleRate(nFile)))\n\t\t\treturn true;"
        edit(file, anchor, """if (stream->Open(paths[i], GetStreamedSampleRate(nFile))) {
            if (nFile < 8 && CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000")) {
                nStreamLength[nFile] = stream->GetLengthMS();
                auto &track = MusicManager.m_aTracks[nFile];
                track.m_nLength = nStreamLength[nFile];
                track.m_nPosition = track.WrapPosition(track.m_nPosition);
            }
            return true;
        }""")
        edit(file, '#include "RadioHost.h"', '#include "RadioHost.h"\n#include "CollectionFeatures.h"')
        anchor = "OpenStreamedSound(stream, nFile);\n\t\n\tif ( stream->Setup() )"
        edit(file, anchor, """OpenStreamedSound(stream, nFile);
    if (nFile < 8 && CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000"))
        position = MusicManager.m_aTracks[nFile].WrapPosition(position);

    if ( stream->Setup() )""")
        # Optional artwork follows the normal native fallback when its TXD is absent.
        anchor = "const auto filename=path.string();auto* stream=RwStreamOpen"
        edit("extras/MenuHost.cpp", anchor, "if (!std::filesystem::is_regular_file(path)) return 0;\n        " + anchor)
        # Latin metrics can still hold an older selection when returning from another alphabet.
        edit("extras/FontHost.cpp", "if(!service)return;std::array<int16_t,579> copy=original;",
             "if(!service){std::copy(original.begin(),original.end(),&widths[0][0]);return;}std::array<int16_t,579> copy=original;")
        # The collection HUD carries its numeric sheet even when the Fonts mod is off.
        edit("extras/HudHost.cpp", 'const auto slot=CTxdStore::FindTxdSlot("fonts");if(slot<0)return 0;auto* dictionary=CTxdStore::GetSlot(slot);if(dictionary && dictionary->texDict)texture=RwTexDictionaryFindNamedTexture(dictionary->texDict,"font3");',
             'for (const char* bank : {"hud", "fonts"}) {\n'
             '    const int slot = CTxdStore::FindTxdSlot(bank);\n'
             '    if (slot < 0) continue;\n'
             '    auto* dictionary = CTxdStore::GetSlot(slot)->texDict;\n'
             '    if (dictionary) texture = RwTexDictionaryFindNamedTexture(dictionary, "font3");\n'
             '    if (texture) break;\n'
             '}')
        audio="audio/sampman_oal.cpp"
        edit(audio,'if(const auto* path=Re3CampaignRadioFile()){', """const char* iron=Re3CampaignRadioFile();
        if(!iron && std::getenv("GTA_COLLECTION_COMPONENTS")){
            for(const char* candidate:{"modloader/valkyrie-iron-radio/audio/IRON.mp3","modloader/valkyrie-iron-radio/fallback/IRON.mp3"})
                if(FILE* available=fopen(candidate,"rb")){fclose(available);iron=candidate;break;}
        }
        if(const auto* path=iron){""")
        particle = source / "src/renderer/Particle.cpp"
        code = particle.read_text(encoding="latin1")
        if "void CollectionReloadParticleTextures()" not in code:
            import re
            start=code.index('int32 slot = CTxdStore::FindTxdSlot("particle");',code.index("void CParticle::Initialise()"))
            end=code.index("CTxdStore::PopCurrentTxd();",start)+len("CTxdStore::PopCurrentTxd();")
            original=code[start:end]
            block,count=re.subn(r'(gp\w+Tex\d*(?:\[i\])?) = Gta2kEditionParticleTexture\(([^;]+)\);',r'read(\1, \2);',original)
            if count<20 or "Gta2kEditionParticleTexture(" in block:raise ValueError("Unrecognised particle texture bindings")
            helper="""static void CollectionParticleTextures(bool replace)
{
    auto read=[replace](RwTexture*& texture,const char* name,const char* mask){
        auto* next=Gta2kEditionParticleTexture(name,mask);
        if(!next && replace)return;
        if(replace && texture)RwTextureDestroy(texture);
        texture=next;
    };
    """ + block + """
}
void CollectionReloadParticleTextures(){CollectionParticleTextures(true);}

"""
            code=code[:start]+"CollectionParticleTextures(false);"+code[end:]
            code=code.replace("void CParticle::Initialise()",helper+"void CParticle::Initialise()",1)
            particle.write_bytes(code.encode("latin1"))
        scene = "animation/CutsceneMgr.cpp"
        edit(scene, '#include "common.h"', '#include "common.h"\n#include "CollectionModMenu.h"')
        edit(scene, 'CCutsceneMgr::LoadCutsceneData(const char *szCutsceneName)\n{',
             'CCutsceneMgr::LoadCutsceneData(const char *szCutsceneName)\n{\n    CollectionModMenu::SelectSceneAssets(true);')
        edit(scene, 'CCutsceneMgr::DeleteCutsceneData(void)\n{',
             'CCutsceneMgr::DeleteCutsceneData(void)\n{\n    CollectionModMenu::SelectSceneAssets(false);')
        host = "extras/CharacterHost.cpp"
        edit(host, '#include "CharacterHost.h"', '#include "CharacterHost.h"\n#include "CollectionModMenu.h"')
        edit(host, 'if(path.empty() || path.size()>=capacity',
             'if(!CollectionModMenu::AppearanceFileEnabled(std::filesystem::absolute(path.empty() ? "." : path).string().c_str()) || path.empty() || path.size()>=capacity')
        from tools.collection.player_appearances import bind as bind_player_appearances
        bind_player_appearances(source, edit)
        mission = "extras/DarkelMissionHost.cpp"
        edit(mission, '#include "DarkelMissionHost.h"', '#include "DarkelMissionHost.h"\n#include "CollectionFeatures.h"')
        (source / "src/extras/CollectionDarkelSwitch.inc").write_text(Path(__file__).with_name("CollectionDarkelSwitch.inc").read_text())
        anchor = "void Re3DarkelRegisterModel(){"
        edit(mission, anchor, '#include "CollectionDarkelSwitch.inc"\n'+anchor+'\n CollectionDarkelAccess scope;')
        edit(mission, "void Re3DarkelUpdate(){Re3DarkelGasUpdate();", "void Re3DarkelUpdate(){UpdateCollectionDarkel();Re3DarkelGasUpdate();")
        for fn in ("Re3DarkelSaveProgress","Re3DarkelLoadProgress"):
            anchor="void "+fn+"(const char*filename){"
            edit(mission,anchor,anchor+"CollectionDarkelAccess scope;")
        edit(mission,"void Re3DarkelReset(){Re3DarkelSceneStop();","void Re3DarkelReset(){CollectionDarkelAccess scope;Re3DarkelSceneStop();")
        edit(mission,"d->save_progress(d->user,filename,&progress);","auto snapshot=progress;\n if(!scope.previous || !Re3DarkelWeapons()){snapshot.jars=suspendedDarkelInventory.jars;snapshot.rockets=suspendedDarkelInventory.rockets;snapshot.selection=suspendedDarkelInventory.selection;}\n d->save_progress(d->user,filename,&snapshot);")
        edit(mission,"Re3DarkelLoadWeaponAmmo(progress.jars,progress.rockets,progress.selection);","if(scope.previous && Re3DarkelWeapons())Re3DarkelLoadWeaponAmmo(progress.jars,progress.rockets,progress.selection);else suspendedDarkelInventory={progress.jars,progress.rockets,uint32_t(progress.selection)};")
        edit(mission,"while(!owned.empty()){const auto token=owned.back();Remove(nullptr,&token);}","suspendedDarkelInventory={};while(!owned.empty()){const auto token=owned.back();Remove(nullptr,&token);}")
        from tools.collection.beta_darkel_rewards import bind_rewards
        bind_rewards(source, edit)
        from tools.collection.beta_story_fixes import bind_story_fixes
        bind_story_fixes(edit)
        from tools.collection.beta_story_cameras import bind_story_cameras
        bind_story_cameras(edit)
        # These two optional IPLs contain placements. Track only entities spawned
        # while reading those files, including dummy/physical object conversions.
        fileloader = "core/FileLoader.cpp"
        props = Path(__file__).with_name("CollectionPortlandProps.inc").read_text()
        anchor = "void\nCFileLoader::LoadScene(const char *filename)"
        (source / "src/core/CollectionPortlandProps.inc").write_text(props,encoding="utf-8")
        edit(fileloader, anchor, '#include "CollectionPortlandProps.inc"\n\n' + anchor)
        edit(fileloader, anchor + "\n{\n\tenum", anchor + "\n{\n    CollectionPropScene scene(filename);\n\tenum")
        edit(fileloader, "RwMatrixDestroy(xform);\n}\n\nvoid\nCFileLoader::LoadZone",
             "if (collectPortlandProps) {\n        portlandEntities.insert(entity);\n        if (!respawningPortlandProps && entity->GetType()==ENTITY_TYPE_BUILDING && ThePaths.IsPathObject(id)) portlandHasPaths=true;\n    }\n\tRwMatrixDestroy(xform);\n}\n\nvoid\nCFileLoader::LoadZone")
        edit(fileloader, "case INST:\n\t\t\tLoadObjectInstance(line);",
             "case INST:\n            if (scene.skipInstance(line)) break;\n\t\t\tLoadObjectInstance(line);")
        beta_vegetation(source, edit)
        edit(fileloader, "if(ThePaths.IsPathObject(id)){",
             "if(!respawningPortlandProps && ThePaths.IsPathObject(id)){")
        entity = "entities/Entity.cpp"
        edit(entity, "CEntity::~CEntity(void)\n{", "CEntity::~CEntity(void)\n{\n    extern void CollectionForgetPortlandEntity(CEntity*);\n    CollectionForgetPortlandEntity(this);")
        pop = "peds/Population.cpp"
        for old, new in (("dummy", "obj"), ("obj", "dummy")):
            anchor = f"CWorld::Remove({old});\n\tdelete {old};\n\tCWorld::Add({new});"
            edit(pop, anchor, f"extern void CollectionTransferPortlandEntity(CEntity*,CEntity*);\n    CollectionTransferPortlandEntity({old},{new});\n\t" + anchor)
        anim = "extras/AnimationHost.cpp"
        for path in (anim, "extras/AlphaWeaponHost.cpp", "extras/SampleBankHost.cpp"):
            edit(path,'#include "common.h"','#include "common.h"\n#include "CollectionFeatures.h"')
        edit(anim, "gta2k_animation::Bytes Gta2kVehiclePoseAnimations(int file){",
             'gta2k_animation::Bytes Gta2kVehiclePoseAnimations(int file){\n    if(CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000")) return {};')
        edit(anim, 'bool usingWeaponLayer = false;', '#include "CollectionPoseClips.inc"\n\nbool usingWeaponLayer = false;')
        (source / "src/extras/CollectionPoseClips.inc").write_text(Path(__file__).with_name("CollectionPoseClips.inc").read_text())
        edit(anim, "    Require(base.size() <= MaxBytes,", "    if(CollectionFeatures::Enabled(\"GTA_COLLECTION_NATIVE_GTA2000\")) AddCollectionPoseClips(base,stock,count,usingWeaponLayer);\n    Require(base.size() <= MaxBytes,")
        edit(anim, "return usingWeaponLayer;", "return usingWeaponLayer && CollectionFeatures::WeaponEffects();")
        manager = "animation/AnimManager.cpp"
        (source / "src/animation/CollectionPoseTemplates.inc").write_text(Path(__file__).with_name("CollectionPoseTemplates.inc").read_text())
        anchor = "void\nCAnimManager::Shutdown(void)"
        edit(manager, anchor, '#include "CollectionPoseTemplates.inc"\n\n'+anchor)
        edit(manager, "delete[] ms_aAnimAssocGroups;", "collectionPoseTemplates.clear();\n    collectionMovementTemplates.clear();\n\tdelete[] ms_aAnimAssocGroups;")
        anchor = "group->GetAnimation(j)->flags |= def->animDescs[j].flags;"
        edit(manager, anchor, anchor + "\n        PrepareCollectionPoseTemplates(group,clump,def->blockName);")
        anchor = "const auto merged = Gta2kWeaponPoseAnimations(fd, Gta2kVehiclePoseAnimations(fd));"
        edit(manager, anchor, "auto merged = Gta2kWeaponPoseAnimations(fd, Gta2kVehiclePoseAnimations(fd));\n" +
            "    PrepareCollectionMovementBank(merged, NUMANIMATIONS - ms_numAnimations);")
        edit("core/config.h", "NUMANIMATIONS = 250 + 8,", "NUMANIMATIONS = 250 + 8 + 19 + 64,")

        assoc = "animation/AnimBlendAssocGroup.cpp"
        edit(assoc, "return &assocList[id];", "extern CAnimBlendAssociation* CollectionPoseTemplate(CAnimBlendAssociation*);\n    return CollectionPoseTemplate(&assocList[id]);")
        edit(assoc, "return &assocList[i];", "return GetAnimation(i);")
        edit("extras/AlphaWeaponHost.cpp",'static std::string file;\n    file = Gta2kUpstateFile("models/alpha-weapon-icons.txd");',
             'if(!CollectionFeatures::WeaponEffects())return nullptr;\n    static std::string file;\n    file = Gta2kUpstateFile("models/alpha-weapon-icons.txd");')
        edit("extras/SampleBankHost.cpp","if (sample < NEW_SAMPLEBANK_START ||", "if (sample >= SFX_ALPHA_MINIGUN && !CollectionFeatures::WeaponEffects()) return 0;\n    if (sample < NEW_SAMPLEBANK_START ||")
        fp="extras/FirstPersonClient.h"
        edit(fp, '#include "FirstPersonService.h"', '#include "FirstPersonService.h"\n#include "CollectionFeatures.h"')
        edit(fp, 'inline const Re3FirstPersonService* FirstPerson(){', 'inline const Re3FirstPersonService* FirstPerson(){\n    if(!CollectionFeatures::FirstPersonPack())return nullptr;')
        deform="extras/VehicleShapeHost.cpp"
        edit(deform, '#include "VehicleShapeHost.h"', '#include "VehicleShapeHost.h"\n#include "CollectionFeatures.h"')
        edit(deform, 'const Re3VehicleShapeService* Service(){', 'const Re3VehicleShapeService* Service(){\n    if(!CollectionFeatures::DeformationPack())return nullptr;')
        for file, result, switch in (
            ("IndustryHost.cpp", "Re3IndustryService", "valkyrie-portland-industry"),
            ("MenuPresentationHost.cpp", "Re3MenuService", "g2k-menu"),
            ("MenuHost.cpp", "Re3MenuService", "g2k-menu"),
            ("SettingsHost.cpp", "Re3SettingsService", "g2k-menu"),
            ("HudHost.cpp", "Re3HudService", "g2k-hud"),
            ("FontHost.cpp", "Re3FontService", "g2k-fonts"),
        ):
            file = "extras/" + file
            edit(file, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
            anchor = f"const {result}* Service(){{"
            if switch == "g2k-fonts":
                edit(file, anchor, anchor + '\n if (!CollectionFeatures::GtaFonts()) return nullptr;\n')
            elif switch == "valkyrie-portland-industry":
                edit(file, anchor, anchor + '\n if (!CollectionFeatures::Industry()) return nullptr;\n')
            elif switch == "g2k-menu":
                edit(file,anchor,anchor+'\n if (!CollectionFeatures::GtaMenu()) return nullptr;\n')
            elif switch == "g2k-hud":
                edit(file, anchor, anchor + '\n if (!CollectionFeatures::GtaHud()) return nullptr;\n')
            else:
                edit(file, anchor, anchor + f'\n static const bool enabled = CollectionFeatures::Component("{switch}", true);\n if (!enabled) return nullptr;\n')
        patch_beta_navigation(source, edit)
        from tools.collection.beta_pager_help import patch as patch_pager_help
        patch_pager_help(source, edit)
        edit("renderer/Hud.cpp", "CFont::SetColor(PAGER_COLOR);", """const bool betaPager = CollectionFeatures::BetaPager();
            if (betaPager) CFont::SetScale(SCREEN_SCALE_X(0.91f), SCREEN_SCALE_Y(1.25f));
            CFont::SetColor(betaPager ? CRGBA(45, 255, 65, 255) : PAGER_COLOR);""")
        edit("renderer/Hud.cpp",
             "CFont::PrintString(SCREEN_SCALE_X(52.0f) - SCREEN_SCALE_X_FIX(PagerXOffset), SCREEN_SCALE_Y(54.0f), m_PagerMessage);",
             """CFont::PrintString(SCREEN_SCALE_X((betaPager ? 47.0f : 52.0f)) - SCREEN_SCALE_X_FIX(PagerXOffset),
                                SCREEN_SCALE_Y((betaPager ? 47.0f : 54.0f)), m_PagerMessage);""")
        flow = "extras/MenuFlowHost.cpp"
        edit(flow, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
        # MenuFlowModule::Label supplies its own fallback for absent GXT keys.
        # The pinned CText::Get returns a diagnostic buffer on lookup failure.
        edit(flow, 'extern "C" const Re3ModApi* Re3GetModApi', 'extern wchar WideErrorString[25];\nextern "C" const Re3ModApi* Re3GetModApi')
        edit(flow, 'return key?reinterpret_cast<const uint16_t*>(TheText.Get(key)):nullptr;',
             'const auto* label=key?TheText.Get(key):nullptr;'
             'return label==WideErrorString?nullptr:reinterpret_cast<const uint16_t*>(label);')
        anchor = "bool Re3CampaignMenuInput(CMenuManager& menu){"
        edit(flow, anchor, anchor + '\n    if (!CollectionFeatures::GtaMenu()) return false;')
        anchor = "if(api->prepare(api->user,&host,&facts,&model,&command)){Apply(menu,command);"
        edit(flow, anchor, 'if (!CollectionFeatures::GtaMenu()) {\n        // Binding the active save profile belongs to the campaign even with the standard frontend.\n        static bool bound = false;\n        if (!bound && facts.game_not_loaded) {\n            bound = api->prepare(api->user,&host,&facts,&model,&command) != 0;\n            if (command.refresh_slots) PcSaveHelper.PopulateSlotInfo();\n        }\n        return;\n    }\n    ' + anchor)
        settings="extras/SettingsHost.cpp"
        edit(settings,'#include "SettingsHost.h"','#include "SettingsHost.h"\n#include "MenuHost.h"')
        # The campaign has its own graphics controls. Signal a successful
        # edit just like the standard frontend so shared settings survive exit.
        edit(settings, 'return p->set_setting(p->user,id-RE3_SETTING_PIXEL_ENABLE,value);',
             'const auto changed=p->set_setting(p->user,id-RE3_SETTING_PIXEL_ENABLE,value);'
             'if(changed && id!=RE3_SETTING_PIXEL_ENABLE && _wgetenv(L"GTA_COLLECTION_MOD_MENU")){'
             'if(auto* f=fopen("collection-pixel-edited","w"))fclose(f);}return changed;')
        anchor="void Re3SettingsPrepare(){"
        edit(settings,anchor,anchor+"""
 if(CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000")){
     // Snapshot all native page metadata and callbacks before either frontend changes them.
     static std::array<CMenuScreenCustom,MENUPAGES> base;
     static bool captured=false;
     if(!captured){std::copy_n(aScreens,MENUPAGES,base.begin());captured=true;}
     auto& menu=FrontEndMenuManager;
     const int page=menu.m_nCurrScreen;
     if(CollectionFeatures::GtaMenu()!=CollectionFeatures::GtaMenuRequested() &&
        (page==MENUPAGE_PAUSE_MENU || page==MENUPAGE_START_MENU || !menu.GetIsMenuActive())){
         Re3CampaignMenuArtRelease();
         std::copy(base.begin(),base.end(),aScreens);
         installed=false;
         CollectionFeatures::GtaMenu()=CollectionFeatures::GtaMenuRequested();
         menu.m_nCurrOption=0;
         menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;
         pixelModState=-1;
         modSelected.clear();modSearch.clear();modFirst=0;
         ScanMods();
     }
 }""")
        # Replace the fallback link with the rich Mod Loader link in Options.
        anchor='// Insert the original Mod Loader entry directly before Options'
        edit(settings,anchor,'auto& options=aScreens[MENUPAGE_OPTIONS];\n for(int i=0;i<NUM_MENUROWS;++i){auto& row=options.m_aEntries[i];if(row.m_Action==MENUACTION_CHANGEMENU && !strcmp(row.m_EntryName,"ML_FEO")){\n     for(int j=i;j<NUM_MENUROWS-1;++j){options.m_aEntries[j]=options.m_aEntries[j+1];rowIds[MENUPAGE_OPTIONS][j]=rowIds[MENUPAGE_OPTIONS][j+1];}\n     options.m_aEntries[NUM_MENUROWS-1]={};rowIds[MENUPAGE_OPTIONS][NUM_MENUROWS-1]=-1;break;\n }}\n '+anchor)
        host = "extras/MenuPresentationHost.cpp"
        for file in (host, "extras/SettingsHost.cpp"):
            edit(file, '#include "CollectionFeatures.h"', '#include "CollectionFeatures.h"\n#include "CollectionModMenu.h"')
        anchor = "if(result.mouse_hover && result.hover_row==index"
        edit(host, anchor, "CollectionModMenu::DrawMarks(native.m_EntryName, label, Re3CampaignMenuX(-2), Re3CampaignMenuY(y+3));\n    " + anchor)
        # Campaign SettingsHost supplies its own scrolling menu. Read
        # through the shared display order, never change the bridge's ID order.
        edit(settings, 'ModEntry entry;if(!ReadMod(i,entry))continue;',
             'const int index=CollectionModMenu::ListIndex(i);if(index<0)break;'
             'ModEntry entry;if(!ReadMod(index,entry))continue;')
        edit("extras/SettingsHost.cpp", "if(ChangeMod(*m,enabled,priority)){",
             "if(ChangeMod(*m,enabled,priority)){\n    CollectionModMenu::ChangeMark(m->name.c_str(), enabled != 0);")
        edit("extras/SettingsHost.cpp", '"Scroll to browse. Type to search."', '"Arrow: restart to apply a changed switch. Type to search."')
        edit("extras/SettingsHost.cpp", 'modSearch;row.help=help.c_str();}',
             'modSearch;const int n = int(b->row.setting) - int(RE3_SETTING_MOD_0) + modFirst;'
             'if(b->row.setting>=RE3_SETTING_MOD_0 && b->row.setting<=RE3_SETTING_MOD_8 && n>=0 && n<int(modEntries.size())) {'
             'const char* hint = CollectionModMenu::DependencyHint(modEntries[n].name.c_str());'
             'if(std::strncmp(hint,"Waiting for ",12)==0)help=hint;}row.help=help.c_str();}')
        anchor = "row.help=help.c_str();}}"
        edit("extras/SettingsHost.cpp", anchor,
             'if(m->restart==3)help=CollectionModMenu::DependencyHint(m->name.c_str());'
             'if(m->name=="GTA 2000 City Map")help="Relaunch to load the selected city layout.";'
             + anchor)
        return
    if not (source / "src/forever/WorldCharacter.cpp").exists():
        return
    from tools.collection.vice_keys import patch as patch_keys
    patch_keys(edit)
    vice_beta_display(source, edit)
    vice_intro_upload(edit)
    vice_heads(source, edit)
    vice_drop_off(edit)
    edit("audio/audio_enums.h", "return CollectionFeatures::ForeverCampaign() ? TOTAL_STREAMED_SOUNDS : STREAMED_SOUND_LIBERTY_BET;",
         'static const bool voice = CollectionFeatures::Component("forever-claude", CollectionFeatures::ForeverCampaign());\n\treturn voice ? TOTAL_STREAMED_SOUNDS : STREAMED_SOUND_LIBERTY_BET;')
    # Parking counters and the dedicated Liberty ped groups initialize with the
    # world. Gate only the runtime selection so a toggle preserves existing actors.
    for file, text, getter in (
        ("forever/WorldRoadTraffic.h", "if (!CollectionFeatures::ForeverCampaign()) return false;", "LibertyTraffic"),
        ("vehicles/CarGen.cpp", "if (CollectionFeatures::ForeverCampaign()) WorldPreview::ProcessLibertyParking", "LibertyTraffic"),
        ("core/Zones.cpp", "if (CollectionFeatures::ForeverCampaign()) info->pedGroup", "LibertyPedestrians"),
    ):
        edit(file, text, text.replace("CollectionFeatures::ForeverCampaign()", f"CollectionFeatures::{getter}()"))
    file = "core/re3.cpp"
    old = '''if (!CollectionFeatures::ForeverCampaign() && strcmp(entries[0].m_EntryName, "FEF_TMY") == 0) {
        strcpy(entries[0].m_EntryName, "FES_NGA");
        for (size_t i = 1; i + 2 < ARRAY_SIZE(entries); ++i) entries[i] = entries[i + 2];
        entries[ARRAY_SIZE(entries) - 2] = {};
        entries[ARRAY_SIZE(entries) - 1] = {};
    }'''
    new = '''if (strcmp(entries[0].m_EntryName, "FEF_TMY") == 0) {
        const char* modes[] = {"forever-tommy", "forever-claude", "forever-duo"};
        size_t used = 0;
        for (size_t i = 0; i < ARRAY_SIZE(modes); ++i)
            if (CollectionFeatures::Component(modes[i], CollectionFeatures::ForeverCampaign()))
                entries[used++] = entries[i];
        if (!used) {
            strcpy(entries[0].m_EntryName, "FES_NGA");
            used = 1;
        }
        entries[0].m_X = 320;
        entries[0].m_Y = 155;
        for (size_t i = 3; i < ARRAY_SIZE(entries); ++i) entries[used++] = entries[i];
        while (used < ARRAY_SIZE(entries)) entries[used++] = {};
    }'''
    edit(file, old, new)
    edit("renderer/Hud.cpp", "CollectionFeatures::ForeverCampaign() ? CRGBA", 'CollectionFeatures::Component("forever-hud", CollectionFeatures::ForeverCampaign()) ? CRGBA', True)
    # Both textures are private to the edition. Keep a live selection across
    # graphics resets and use the exact staged file when enabled after launch.
    for module, name, getter in (("WorldUi", "forever-menu", "ForeverMenu"), ("WorldRadar", "forever-radar", "ForeverRadar")):
        file = f"forever/{module}.cpp"
        edit("core/Game.cpp", f'if (CollectionFeatures::ForeverCampaign()) {module}::',
             f'if (CollectionFeatures::{getter}()) {module}::', True)
        edit(f"forever/{module}.h", "void Load();", "bool Load(const char* overrideFile = nullptr);")
        edit(file, '#include "common.h"', '#include "common.h"\n#include <string>')
        edit(file, "void Load()\n{", "bool Load(const char* overrideFile)\n{\n    static std::string file;\n    if (overrideFile) file = overrideFile;")
        edit(file, 'if (slot < 0) return;\n    if (!CTxdStore::LoadTxd(slot, "', 'if (slot < 0) return false;\n    if (!CTxdStore::LoadTxd(slot, !file.empty() ? file.c_str() : "')
        edit(file, 'Shutdown();\n        return;', 'Shutdown();\n        return false;')
        ready = "title.m_pTexture && pause.m_pTexture && brand.m_pTexture && letters.m_pTexture" if module == "WorldUi" else "HasMap()"
        edit(file, "CTxdStore::PopCurrentTxd();\n}", f"CTxdStore::PopCurrentTxd();\n    if ({ready}) return true;\n    Shutdown();\n    return false;\n}}")
    import re
    frontend = (source / "src" / menu).read_text(encoding="latin1")
    for colour, a, b in re.findall(r'const CRGBA (\w+) = CollectionFeatures::ForeverCampaign\(\) \? (CRGBA\([^;]+?\)) : (CRGBA\([^;]+?\));', frontend):
        edit(menu, f'const CRGBA {colour} = CollectionFeatures::ForeverCampaign() ? {a} : {b};',
             f'#define {colour} (CollectionFeatures::ForeverMenu() ? {a} : {b})')
    edit("core/Game.cpp", "if (CollectionFeatures::ForeverCampaign()) WorldPreview::LoadPartnerRideAnimations();",
         'if (CollectionFeatures::Component("forever-duo", CollectionFeatures::ForeverCampaign())) WorldPreview::LoadPartnerRideAnimations();')
    edit("forever/WorldCharacter.cpp", '''const auto next = current == Campaign::Tommy ? Campaign::Claude :
        current == Campaign::Claude && ModelExists("foreverduo") ? Campaign::Duo : Campaign::Tommy;''',
         '''const char* ids[] = {"forever-tommy", "forever-claude", "forever-duo"};
    auto next = current;
    for (unsigned offset = 1; offset <= 2; ++offset) {
        const unsigned index = (unsigned(current) + offset) % 3;
        if (CollectionFeatures::Component(ids[index], true) && (index != 2 || ModelExists("foreverduo"))) {
            next = Campaign(index);
            break;
        }
    }
    if (next == current) return false;''')
    file = "forever/WorldFlight.cpp"
    edit(file, '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
    # Finish a journey already under way, including its skip key and arrival.
    for signature in ("bool FlightKey(unsigned key)", "void StepFlight()", "void DrawFlightHud()"):
        ret = "return false;" if signature.startswith("bool") else "return;"
        anchor = signature + "\n{"
        edit(file, anchor, anchor + "\n    if (!CollectionFeatures::Travel() && !forever::FlightPresentationActive()) { departureRequested=false; " + ret + " }")
    edit("forever/Flight.cpp", '#include "common.h"', '#include "common.h"\n#include "CollectionFeatures.h"')
    edit("forever/Flight.cpp", "bool LoadCabin()\n{", "bool LoadCabin()\n{\n    if (!CollectionFeatures::Cabin()) return false;")
