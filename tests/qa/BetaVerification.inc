extern bool CollectionVerifying();
// Verification reads only the game's D3D9 render target, before Present.
#include "crossplatform.h"
#include "CollectionModMenu.h"
#include "PlayerPed.h"
#include "Darkel.h"
#include "Pools.h"
#include "Radar.h"
#include "Horizon.h"
#include "DistanceControls.h"
#include "PlayerInfo.h"
#include "CollectionFeatures.h"
#include <d3d9.h>
namespace rw { namespace d3d { extern IDirect3DDevice9 *d3ddevice; } }


static bool BetaCapture(const char* path, FILE* stream = nullptr)
{
    auto* device=rw::d3d::d3ddevice;
    IDirect3DSurface9* target=nullptr;
    IDirect3DSurface9* readback=nullptr;
    D3DSURFACE_DESC desc{};
    if (!device || FAILED(device->GetRenderTarget(0,&target))) return false;
    bool ok=false;
    if (SUCCEEDED(target->GetDesc(&desc)) &&
        SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&readback,nullptr)) &&
        SUCCEEDED(device->GetRenderTargetData(target,readback))) {
        D3DLOCKED_RECT bits{};
        if (SUCCEEDED(readback->LockRect(&bits,nullptr,D3DLOCK_READONLY))) {
            if (desc.Width <= 8192 && (desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8)) {
                if (FILE* output = stream ? stream : fopen(path, "wb")) {
                    fprintf(output,"P6\n%u %u\n255\n",desc.Width,desc.Height);
                    for (unsigned y=0;y<desc.Height;++y) {
                        auto* row=static_cast<unsigned char*>(bits.pBits)+y*bits.Pitch;
                        static unsigned char pixels[8192*3];
                        for(unsigned x=0;x<desc.Width;++x) {
                            pixels[3*x]=row[4*x+2];pixels[3*x+1]=row[4*x+1];pixels[3*x+2]=row[4*x];
                        }
                        fwrite(pixels,3,desc.Width,output);
                    }
                    ok = !ferror(output);
                    if (!stream && fclose(output)) ok = false;
                }
            }
            readback->UnlockRect();
        }
    }
    if(readback)readback->Release();
    target->Release();
    return ok;
}

bool BetaLiveCapture(const char* path)
{
    return BetaCapture(path);
}
static unsigned betaPlayFrames;
static bool betaComplete;
static uint32 betaStartMs;
bool BetaSkipIntro()
{
    static unsigned frames;
    // Test a single Cross tap at the start of loading. The ordinary repeating
    // input would mask a lost edge by skipping the scene on a later tick.
    static unsigned waiting;
    static bool tested;
    if (!tested && CollectionFeatures::Enabled("RNC_VERIFY_EARLY_CROSS")) {
        if (waiting) {
            if (!CCutsceneMgr::IsCutsceneProcessing() || CCutsceneMgr::HasCutsceneFinished() ||
                ++waiting >= 90) {
                tested = true;
                if (FILE* f = fopen("scene-cross.csv", "w")) {
                    fprintf(f, "pid,ticks,skipped\n%lu,%u,%d\n", GetCurrentProcessId(), waiting, waiting < 90);
                    fclose(f);
                }
            }
            return false;
        }
        if (CCutsceneMgr::IsCutsceneProcessing() && CCutsceneMgr::ms_cutsceneLoadStatus == 1) {
            waiting = 1;
            return true;
        }
    }
    if (betaPlayFrames || !CCutsceneMgr::IsCutsceneProcessing()) { frames = 0; return false; }
    if (CollectionFeatures::Enabled("BETA_BORDER_CHECK") &&
        CCutsceneMgr::GetCutsceneTimeInMilleseconds() < 4500 && ++frames < 1200) return false;
    // Send a rising edge through the same controller path as a player's Cross press.
    return ++frames % 45 == 0;
}

bool BetaVerified() { return betaComplete; }

// Entirely local controller state. Never synthesize desktop input.
bool BetaWalk()
{
    return betaPlayFrames > 0 && !CollectionFeatures::Enabled("BETA_CREDITS_CHECK") && CTimer::GetTimeInMilliseconds() - betaStartMs < 1200;
}

// Only in the hidden verification session. Resume The Exchange at the
// fade before LOAD_SPECIAL_CHARACTER MARIA. Let the original mission run
// END, start its music, release the cutscene and drive the credit cameras.
#include "sampman.h"
#include "Collision.h"
#include "Streaming.h"
static bool BetaStartFinale()
{
    constexpr int base = 597179, length = 606553 - base, entry = 602567 - base;
    static_assert(length <= SIZE_MISSION_SCRIPT, "mission too large");
    if (!CTheScripts::NumberOfMissionScripts ||
        CTheScripts::MultiScriptArray[CTheScripts::NumberOfMissionScripts-1] != base) return false;
    FILE* file = fopen("data/main.scm", "rb");
    if (!file) return false;
    auto mission = CTheScripts::ScriptSpace + SIZE_MAIN_SCRIPT;
    const bool read = fseek(file, base, SEEK_SET) == 0 && fread(mission, 1, length, file) == length;
    fclose(file);
    if (!read) return false;
    uint32 fingerprint = 2166136261u;
    for (int i = 0; i < length; ++i) fingerprint = (fingerprint ^ mission[i]) * 16777619u;
    if (fingerprint != 0x839636aeu) return false;

    for (auto script = CTheScripts::pActiveScripts; script; script = script->next)
        script->m_nWakeTime = CTimer::GetTimeInMilliseconds() + 300000;
    CTimer::Stop();
    CGame::currLevel = LEVEL_SUBURBAN;
    CCollision::SortOutCollisionAfterLoad();
    const CVector dam(-1031.75f, 451.75f, 24.f);
    // A fresh game is still wearing playerp. END.ifp binds to player.
    auto player = FindPlayerPed();
    player->DeleteRwObject();
    CWorld::Remove(player);
    CStreaming::RequestSpecialModel(0, "player", STREAMFLAGS_DEPENDENCY | STREAMFLAGS_SCRIPTOWNED);
    CStreaming::LoadAllRequestedModels(false);
    player->m_modelIndex = -1;
    player->SetModelIndex(0);
    CWorld::Add(player);
    player->Teleport(dam);
    CStreaming::LoadScene(dam);
    CTimer::Update();
    auto script = CTheScripts::StartNewScript(SIZE_MAIN_SCRIPT + entry);
    if (!script) return false;
    script->m_bIsMissionScript = script->m_bMissionFlag = true;
    CTheScripts::bAlreadyRunningAMissionScript = true;
    return true;
}

// Optional 24 fps PPM stream for a local verification recording. No desktop capture.
static void BetaRecordFinale(int pos)
{
    static FILE* pipe;
    static DWORD start;
    static unsigned frames;
    if (pos < 55000 || pos >= 94500 || !CollectionFeatures::Enabled("BETA_CREDITS_CAPTURE")) return;
    if (!pipe) {
        char name[80];
        snprintf(name, sizeof(name), "\\\\.\\pipe\\BetaFinale-%lu", GetCurrentProcessId());
        pipe = fopen(name, "wb");
        if (!pipe) return;
        start = GetTickCount();
        if (FILE* f = fopen("credits-recording.txt", "w")) {
            fprintf(f, "stream=%d\n", pos);
            fclose(f);
        }
    }
    const unsigned due = (GetTickCount() - start) * 24 / 1000;
    while (frames <= due) {
        if (!BetaCapture(nullptr, pipe)) {
            RsGlobal.quit = true;
            return;
        }
        ++frames;
    }
}

static void VerifyCredits()
{
    extern bool CollectionVerifyCreditsToggle();
    static unsigned step;
    static const struct { int ms; const char* file; bool roll, toggle; } checks[] = {
        {12000, "credits-dam.ppm", false, false}, {53000, "credits-scene.ppm", false, false},
        {65000, "credits-end.ppm", false, false}, {76400, "credits-speech.ppm", true, false},
        {78900, "credits-team.ppm", true, false}, {81000, "credits-spacing.ppm", true, false},
        {94800, "credits-on.ppm", true, true},
        {94950, "credits-off.ppm", true, true}, {95100, "credits-restored.ppm", true, false}
    };
    if (!step) {
        if (!CollectionFeatures::BetaStory() || !std::getenv("GTA_COLLECTION_CREDITS_VOICE") ||
            (!CollectionFeatures::BetaCredits() && !CollectionVerifyCreditsToggle()) || !BetaStartFinale()) {
            RsGlobal.quit = true;
            return;
        }
        if (CollectionFeatures::Enabled("BETA_CREDITS_WAVE")) DMAudio.SetEffectsMasterVolume(90);
        step = 1;
        return;
    }
    const auto& check = checks[step-1];
    const int pos = SampleManager.GetStreamedFilePosition();
    const bool roll = !CCredits::AreCreditsDone();
    const bool scene = CCutsceneMgr::IsCutsceneProcessing();
    if (!scene && !roll) return;
    if (step > 1) BetaRecordFinale(pos);
    if (pos < check.ms) return;
    const bool ok = scene != check.roll && roll == check.roll && SampleManager.IsStreamPlaying() &&
        BetaCapture(check.file) && (!check.toggle || CollectionVerifyCreditsToggle());
    if (FILE* f = fopen("credits-check.txt", step == 1 ? "w" : "a")) {
        fprintf(f, "%s stream=%d scene=%d roll=%d ok=%d next=%d\n", check.file, pos, scene,
                roll, ok, CollectionFeatures::BetaCredits());
        fclose(f);
    }
    if (!ok || step == ARRAY_SIZE(checks)) {
        betaComplete = ok && CollectionFeatures::BetaCredits();
        RsGlobal.quit = true;
    } else ++step;
}

static bool verifyPhotoForward;
bool VerifyPhotoForward(){ return verifyPhotoForward; }

// Optional, bounded readback from the isolated verification player. Sample
// the moving camera, the scripted hand-off and the first controllable frames.
static bool CaptureStoryTransition()
{
    static unsigned samples;
    static uint32 previous;
    if (samples >= 300 || gGameState != GS_PLAYING_GAME ||
        FrontEndMenuManager.m_bMenuActive || FrontEndMenuManager.m_bGameNotLoaded ||
        !Scene.camera || !FindPlayerPed()) return true;
    const uint32 now = CTimer::GetTimeInMilliseconds();
    if (samples && now - previous < 100) return true;
    previous = now;
    const CVector eye = RwFrameGetMatrix(RwCameraGetFrame(Scene.camera))->pos;
    FILE* frames = fopen("scene-frames.ppm", samples ? "ab" : "wb");
    if (!frames) return false;
    const bool captured = BetaCapture(nullptr, frames);
    if (fclose(frames) || !captured) return false;
    FILE* log = fopen("scene-frames.csv", samples ? "a" : "w");
    if (!log) return false;
    if (!samples) fprintf(log, "pid,index,ms,cutscene,wide,controls,fade,x,y,z\n");
    fprintf(log, "%lu,%u,%u,%d,%d,%d,%d,%.3f,%.3f,%.3f\n", GetCurrentProcessId(),
            samples++, unsigned(now), int(CCutsceneMgr::IsCutsceneProcessing()),
            int(TheCamera.m_WideScreenOn), int(!CPad::GetPad(0)->ArePlayerControlsDisabled()),
            int(TheCamera.GetScreenFadeStatus()), eye.x, eye.y, eye.z);
    return fclose(log) == 0;
}

#include "VerifySlots.inc"
static void VerifyBetaFrame()
{
    static unsigned menuFrames, totalFrames;
    static DWORD started = GetTickCount();
    ++totalFrames;
    if (CollectionFeatures::Enabled("RNC_VERIFY_SCENES") && !CaptureStoryTransition()) {
        RsGlobal.quit = true;
        return;
    }
    if (CollectionFeatures::Enabled("BETA_BORDER_CHECK") && !betaPlayFrames &&
        CCutsceneMgr::IsRunning() && CCutsceneMgr::GetCutsceneTimeInMilleseconds() > 3200 &&
        TheCamera.GetScreenFadeStatus() == FADE_0) {
        static char last[9]{};
        const char* scene = CCutsceneMgr::GetCutsceneName();
        if (strncmp(last, scene, 8)) {
            static unsigned index;
            memcpy(last, scene, 8);
            char file[48];
            snprintf(file, sizeof(file), "verify-border-%u.ppm", ++index);
            if (!BetaCapture(file)) RsGlobal.quit = true;
        }
    }
    if (totalFrames == 1 || totalFrames % 1200 == 0) {
        if (FILE* f = fopen("verify-progress.txt", totalFrames == 1 ? "w" : "a")) {
            fprintf(f, "frame=%u state=%d menu=%d unloaded=%d cutscene=%d fade=%d controls=%d\n",
                totalFrames, int(gGameState), int(FrontEndMenuManager.m_bMenuActive),
                int(FrontEndMenuManager.m_bGameNotLoaded), int(CCutsceneMgr::IsCutsceneProcessing()),
                int(TheCamera.GetScreenFadeStatus()), int(!CPad::GetPad(0)->ArePlayerControlsDisabled()));
            fclose(f);
        }
        if (totalFrames > 1) BetaCapture("verify-progress.ppm");
    }
    if (GetTickCount() - started > 240000) { RsGlobal.quit = true; return; }
    static bool launched;
    auto& menu = FrontEndMenuManager;
    if (!launched && menu.m_bGameNotLoaded && menu.m_bMenuActive && ++menuFrames >= 30) {
        if (menuFrames == 30 && CollectionFeatures::Enabled("RNC_VERIFY_SCROLL")) {
            extern bool CollectionVerifyScroll();
            if (!CollectionVerifyScroll()) { RsGlobal.quit = true; return; }
        }
        if (menuFrames == 30 && !BetaCapture("verify-menu.ppm")) { RsGlobal.quit = true; return; }
#ifdef CUSTOM_FRONTEND_OPTIONS
        extern bool CollectionVerifyLiveSwitches(bool frontend);
        if (menuFrames == 30 && CollectionFeatures::Enabled("BETA_LIVE_CHECK") &&
            !CollectionVerifyLiveSwitches(true)) {
            RsGlobal.quit = true;
            return;
        }
#endif
        // Exercise the real front-end renderer without activating menu actions.
        if (CollectionFeatures::Enabled("BETA_VERIFY_MENUS")) {
            static const struct { int page; const char* file; } pages[] = {
                { MENUPAGE_OPTIONS, "verify-options.ppm" },
                { CollectionModMenu::ConfigurationPage(), "verify-modloader.ppm" },
                { MENUPAGE_DISPLAY_SETTINGS, "verify-display.ppm" },
                { MENUPAGE_SOUND_SETTINGS, "verify-sound.ppm" },
                { MENUPAGE_CONTROLLER_PC, "verify-input.ppm" },
#ifdef EX_CONTROL
                { MENUPAGE_GAMEPAD_SETTINGS, "verify-gamepad.ppm" },
                { MENUPAGE_KEYBOARD_CONTROLS, "verify-redefine.ppm" },
                { MENUPAGE_PC_FOOT_CONTROLS, "verify-foot.ppm" },
                { MENUPAGE_PC_VEHICLE_CONTROLS, "verify-vehicle.ppm" },
#endif
#ifdef EX_FIRST_PERSON
                { MENUPAGE_FIRST_PERSON, "verify-firstperson.ppm" },
#endif
                { MENUPAGE_CONTROLLER_SETTINGS, "verify-controller.ppm" },
                { MENUPAGE_MOUSE_CONTROLS, "verify-mouse.ppm" },
#ifdef GRAPHICS_MENU_OPTIONS
                { MENUPAGE_GRAPHICS_SETTINGS, "verify-graphics.ppm" },
#endif
                { MENUPAGE_LANGUAGE_SETTINGS, "verify-language.ppm" },
                { MENUPAGE_NEW_GAME, "verify-newgame.ppm" },
            };
            const unsigned step = menuFrames - 30;
            if (step % 4) return;
            const unsigned index = step / 4;
            if (index && !BetaCapture(pages[index-1].file)) { RsGlobal.quit = true; return; }
            const bool more = index < sizeof(pages)/sizeof(pages[0]);
            menu.m_nCurrScreen = menu.m_nPrevScreen = more ? pages[index].page : MENUPAGE_START_MENU;
            menu.m_nCurrOption = 0;
            menu.m_nMenuFadeAlpha = 255;
            if (more) return;
        }
        launched = true;
        if (VerifySlotNumber() && CollectionFeatures::Enabled("RNC_SLOT_LOAD")) {
            PcSaveHelper.PopulateSlotInfo();
            menu.m_nCurrSaveSlot = VerifySlotNumber()-1;
            menu.m_nCurrScreen = MENUPAGE_LOADING_IN_PROGRESS;
            return;
        }
        menu.DoSettingsBeforeStartingAGame();
        return;
    }
    if (betaPlayFrames && CollectionFeatures::Enabled("BETA_CREDITS_CHECK")) {
        VerifyCredits();
        return;
    }
    if (verifyPhotoForward) {
        static unsigned samples;
        static CVector origin;
        const CVector eye = RwFrameGetMatrix(RwCameraGetFrame(Scene.camera))->pos;
        if (++samples == 5) origin = eye;
        if (samples < 45) return;
        const float travel = (eye-origin).Magnitude();
        int radios = 0;
        for (int i=0; i<9; ++i) {
            auto* texture = FrontEndMenuManager.m_aFrontEndRadioSprites[i].m_pTexture;
            if (texture && RwTextureGetRaster(texture)) ++radios;
        }
        if (FILE* f = fopen("verify-photo-radio.txt","w")) {
            fprintf(f,"photo=%d travel=%.3f radios=%d\n", CPhotoMode::IsPhotoModeEnabled(),travel,radios);
            fclose(f);
        }
        betaComplete = betaComplete && CPhotoMode::IsPhotoModeEnabled() && travel > .05f && radios == 9;
        verifyPhotoForward = false;
        CPad::NewKeyState.VK_KEYS['W'] = 0;
        CPhotoMode::DisablePhotoMode();
        RsGlobal.quit = true;
        return;
    }
    // With E3 startup enabled the normal engine enters gameplay directly.
    const bool checkNewGame = CollectionFeatures::Enabled("BETA_LIVE_NEWGAME_CHECK");
        extern bool CollectionLiveStillVerifying();
    const bool ready = CollectionLiveStillVerifying() || CollectionFeatures::IiiDemo() || menuFrames >= 30 || checkNewGame;
    if (!ready || gGameState != GS_PLAYING_GAME || FrontEndMenuManager.m_bWantToLoad ||
        FrontEndMenuManager.m_bWantToRestart || FrontEndMenuManager.m_bGameNotLoaded ||
        FrontEndMenuManager.m_bMenuActive || !FindPlayerPed() ||
        CCutsceneMgr::IsCutsceneProcessing() || CPad::GetPad(0)->ArePlayerControlsDisabled() ||
        TheCamera.GetScreenFadeStatus() != FADE_0) return;
    if (checkNewGame) {
            extern int BetaLiveVerifyNewGame(unsigned long);
            const int result = BetaLiveVerifyNewGame(GetCurrentProcessId());
            if (result < 0) RsGlobal.quit = true;
            if (result != 1) return;
        }
        static CVector start;
    if (++betaPlayFrames == 1) {
#ifdef CUSTOM_FRONTEND_OPTIONS
        extern bool CollectionVerifyLiveSwitches(bool frontend);
        if (CollectionFeatures::Enabled("BETA_LIVE_CHECK") && !CollectionVerifyLiveSwitches(false)) {
            RsGlobal.quit = true;
            return;
        }
#endif
        extern bool CollectionLiveStillVerifying();
        if (CollectionLiveStillVerifying()) { betaPlayFrames=0; return; }
        betaStartMs = CTimer::GetTimeInMilliseconds();
        start = FindPlayerCoors();
        if (const char* armour = std::getenv("BETA_VERIFY_ARMOUR"))
            if (!strcmp(armour, "1")) FindPlayerPed()->m_fArmour = 87.f;
        if (!BetaCapture("verify-start.ppm")) RsGlobal.quit = true;
        if (CollectionFeatures::Enabled("BETA_VERIFY_TIMER"))
            CDarkel::StartFrenzy(WEAPONTYPE_UZI, 90000, 8, -1, nullptr, -1, -1, -1, false, false);
    }
    if (VerifySlotNumber()) { VerifySlotFrame(VerifySlotNumber()); return; }
    if (CollectionFeatures::Enabled("BETA_CREDITS_CHECK")) {
        VerifyCredits();
        return;
    }
    // Exercise the real GXT, message queue, numeric substitution and fades.
    // Only the hidden --verify-beta controller ever enters this function.
    if (const char* key = std::getenv("BETA_RESULT_CHECK")) {
        const auto elapsed = CTimer::GetTimeInMilliseconds() - betaStartMs;
        if (elapsed < 5500) return;
        static bool queued;
        if (!queued) {
            if (!strcmp(key,"M_PASS"))
                CMessages::AddBigMessageWithNumber(TheText.Get("M_PASS"),5000,0,1000,-1,-1,-1,-1,-1);
            else if (!strcmp(key,"M_FAIL"))
                CMessages::AddBigMessage(TheText.Get("M_FAIL"),5000,0);
            else if (!strcmp(key,"DEAD") || !strcmp(key,"BUSTED"))
                CMessages::AddBigMessage(TheText.Get(key),5000,2);
            if (CollectionFeatures::Enabled("BETA_HUD_CHECK")) {
                // Both profiles include this fare with a white destination between green words.
                const char* caption = !strcmp(key, "FARE10") ? "FARE10" : "UPSIDE";
                CMessages::AddMessageJumpQ(TheText.Get(caption), 5000, 0);
                for (int i = -1; i <= 1; ++i) {
                    const CVector pos = FindPlayerCoors() + CVector(30.f * i, 26.f, 12.f * i);
                    const int marker = CRadar::SetCoordBlip(BLIP_COORD, pos, RADAR_TRACE_GREEN, BLIP_DISPLAY_BLIP_ONLY);
                    if (marker == -1) { RsGlobal.quit = true; return; }
                    CRadar::ChangeBlipScale(marker, 4);
                }
            }
            queued = true;
        }
        if (CollectionFeatures::Enabled("BETA_HUD_CHECK")) {
            if (elapsed < 6800) return;
            static unsigned phase;
            const unsigned stamp = CTimer::GetTimeInMillisecondsPauseMode();
            // Sample well inside each half-cycle to avoid a frame boundary.
            const unsigned ms = stamp % 1200;
            if (phase < 3 && ms >= (phase % 2)*600 + 150 && ms < (phase % 2)*600 + 350) {
                const char* names[] = {"verify-lit.ppm", "verify-dark.ppm", "verify-relit.ppm"};
                if (!BetaCapture(names[phase++])) { RsGlobal.quit = true; return; }
                if (FILE* f = fopen("verify-blips.txt", phase == 1 ? "w" : "a")) {
                    fprintf(f, "enabled=%d ms=%u\n", CollectionFeatures::BetaBlips(), stamp);
                    fclose(f);
                }
            }
            if (phase < 3) return;
        }
        if (elapsed < 6800) return;
    }
    if (betaPlayFrames >= 75 && CTimer::GetTimeInMilliseconds() - betaStartMs >= 3200) {
        CVector end = FindPlayerCoors();
        float moved = (end - start).Magnitude();
        bool frame = BetaCapture("verify-play.ppm");
        if (FILE *f = fopen("verify-result.txt", "w")) {
            fprintf(f, "pid=%lu frames=%u gameplay=%u start=%.2f,%.2f,%.2f end=%.2f,%.2f,%.2f distance=%.2f capture=%d\n",
                GetCurrentProcessId(), totalFrames, betaPlayFrames, start.x,start.y,start.z,end.x,end.y,end.z,moved,frame);
            fprintf(f, "far_clip=%.0f detail_clip=%.0f island_lod=%d ped_range=%.1f vehicle_range=%.1f peds=%d/%d vehicles=%d/%d\n",
                RwCameraGetFarClipPlane(Scene.camera),Gta2kDetailScanClip(RwCameraGetFarClipPlane(Scene.camera),LOD_DISTANCE+STREAM_DISTANCE),
                Gta2kHorizonIslandLoading(0),Gta2kPedDistance(1),Gta2kVehicleDistance(1),
                CPools::GetPedPool()->GetNoOfUsedSpaces(),CPools::GetPedPool()->GetSize(),
                CPools::GetVehiclePool()->GetNoOfUsedSpaces(),CPools::GetVehiclePool()->GetSize());
            const bool story = CollectionFeatures::BetaStory();
            const bool demo = CollectionFeatures::IiiBeta();
            const bool outfit = CollectionFeatures::KeepPlayerOutfit();
            const bool font = CollectionFeatures::BetaFonts();
            const bool hud = CollectionFeatures::BetaHud();
            const char *selected = std::getenv("GTA_COLLECTION_ACTIVE");
            const bool valid = story == CollectionFeatures::Enabled("GTA_COLLECTION_BETA_STORY") &&
                demo == CollectionFeatures::Enabled("GTA_COLLECTION_III_BETA") &&
                selected && font == (std::strstr(selected, "|e3-fonts|") != nullptr) &&
                hud == (std::strstr(selected, "|e3-hud|") != nullptr) &&
                outfit == ((story || demo) && std::strstr(selected, "|beta-keep-outfit|") != nullptr);
            fprintf(f, "story=%d beta=%d keep_outfit=%d fonts=%d settings_match=%d direct_start=%d\n",
                    story, demo, outfit, font, valid, CollectionFeatures::IiiDemo());
            fprintf(f, "hud=%d\n", hud);
            fprintf(f, "delivery=%d missions=%d reload=%d\nactive=%s\n",
                    CollectionFeatures::Enabled("GTA_COLLECTION_DELIVERY"),
                    int(CTheScripts::NumberOfMissionScripts), CollectionFeatures::ManualReload(),
                    selected ? selected : "");
            fclose(f);
            extern bool CollectionPixelMatches(bool);
            const bool wantsPixel = CollectionFeatures::Enabled("GTA_COLLECTION_PIXEL");
            const bool pixelReady = wantsPixel && CollectionPixelMatches(true);
            extern bool CollectionVerifyPixelSwitch();
            const bool toggled = !CollectionFeatures::Enabled("RNC_VERIFY_SCROLL") || CollectionVerifyPixelSwitch();
            if (FILE* status = fopen("verify-pixel.txt","w")) {
                fprintf(status,"switch_check=%d\n",toggled);
                fprintf(status,"requested=%d ready=%d\n",wantsPixel,pixelReady);
                fclose(status);
            }
            betaComplete = valid && frame && ready && moved > 0.5f && (!wantsPixel || pixelReady) && toggled;
        }
        if (CollectionFeatures::Enabled("RNC_VERIFY_PHOTO_RADIO")) {
            CPhotoMode::EnablePhotoMode();
            verifyPhotoForward = true;
            return;
        }
        RsGlobal.quit = true;
    }
}

// Compare the same press with the Story switch on and off. Early mode
// gives the script one Space edge on the first locked tick, before fade-in.
// Called exclusively by the hidden --verify-beta controller harness.
static void VerifyStorySkip(bool locked, bool active)
{
    static unsigned seen;
    static uint32 start;
    static bool accelerated, done, sent;
    if (done || !CollectionFeatures::Enabled("STORY_SKIP_CHECK")) return;
    static const bool early = CollectionFeatures::Enabled("STORY_SKIP_EARLY");
    if (!sent && locked && (early || (TheCamera.GetScreenFadeStatus() == FADE_0 && ++seen == 10))) {
        start = RsTimer();
        sent = true;
        if (early) CPad::NewKeyState.VK_KEYS[' '] = 1;
        else CPad::GetPad(0)->NewState.Cross = 255;
    } else if (sent) {
        if (early) CPad::NewKeyState.VK_KEYS[' '] = 0;
        accelerated |= active;
        if (active || CPad::GetPad(0)->ArePlayerControlsDisabled()) return;
        done = true;
        if (FILE* f = fopen("scene-smoke.txt", "w")) {
            fprintf(f, "accelerated=%d elapsed_ms=%u control=1 wide=%d camera=%d input=%s\n",
                    accelerated, unsigned(RsTimer()-start), TheCamera.m_WideScreenOn,
                    TheCamera.WhoIsInControlOfTheCamera, early ? "first-space" : "cross");
            fclose(f);
        }
    }
}
