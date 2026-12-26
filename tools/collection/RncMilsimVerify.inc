// Reached only from the internal --verify-beta controller and frame reader.
#include "RncMilsim.h"
#include "RncMilsimCamera.h"
#include "RncMilsimAnimations.h"
#include "BulletInfo.h"

static bool milsimPassed;
static unsigned milsimTrialStart;
static int milsimPlayerRounds;

void RncMilsimCountRound(CEntity *source)
{
    if (betaPlayFrames && source == FindPlayerPed()) ++milsimPlayerRounds;
}

void RncMilsimTestInput(CPad& pad)
{
    if (!RncMilsimEnabled() || !betaPlayFrames) return;
    const unsigned t = CTimer::GetTimeInMilliseconds() - betaStartMs;
    pad.IsAffectedByController = false;
    pad.OldKeyState = pad.NewKeyState;
    pad.NewKeyState.Clear();
    if (milsimTrialStart) {
        const unsigned trial = t - milsimTrialStart;
        if (trial >= 300 && trial < 1450) pad.NewState.RightShoulder1 = 255;
        if (trial >= 810 && trial < 1280) pad.NewState.LeftShoulder1 = 255;
        return;
    }
    if ((t >= 2050 && t < 3350) || (t >= 6150 && t < 12000))
        pad.NewState.RightShoulder1 = 255;
    if ((t >= 2600 && t < 3200) || (t >= 6700 && t < 7800) || (t >= 8500 && t < 9700))
        pad.NewState.LeftShoulder1 = 255;
    if (t >= 3650 && t < 3850) pad.NewState.Circle = 255;
    if ((t >= 6350 && t < 6500) || (t >= 8050 && t < 8200))
        pad.NewKeyState.VK_KEYS['B'] = 1;
    if (t >= 9900 && t < 10500) pad.NewKeyState.VK_KEYS['Q'] = 1;
    if (t >= 10550 && t < 11200) pad.NewKeyState.VK_KEYS['E'] = 1;
    if (t >= 11300 && t < 12000) pad.NewKeyState.VK_KEYS['C'] = 1;
}

// Optional per-weapon checks run after the AK test. Capture the sight
// before firing, then check ammo expenditure and the actual pool entries.
static bool VerifyMilsimWeapons(unsigned t)
{
    static const struct { eWeaponType type; const char *name; } guns[] = {
        {WEAPONTYPE_COLT45, "colt"}, {WEAPONTYPE_UZI, "uzi"},
        {WEAPONTYPE_SHOTGUN, "shotgun"}, {WEAPONTYPE_M16, "m16"},
        {WEAPONTYPE_SNIPERRIFLE, "sniper"}
    };
    static unsigned i;
    static int initial, rounds, hits, active;
    static float peak, zoom;
    static bool aimed, firing, expectedView;
    if (i == ARRAY_SIZE(guns)) return true;
    const auto& test = guns[i];
    auto *player = FindPlayerPed();
    if (!milsimTrialStart) {
        player->MakeChangesForNewWeapon(player->m_nSelectedWepSlot = test.type);
        initial = int(player->GetWeapon()->m_nAmmoTotal);
        milsimTrialStart = t;
        rounds = milsimPlayerRounds;
        hits = CBulletInfo::MilsimHits();
        active = 0;
        peak = zoom = 0.0f;
        aimed = firing = expectedView = false;
        return false;
    }
    const unsigned elapsed = t - milsimTrialStart;
    const auto& cam = TheCamera.Cams[TheCamera.ActiveCam];
    const bool sniper = test.type == WEAPONTYPE_SNIPERRIFLE;
    peak = Max(peak, RncMilsimLift());
    active = Max(active, CBulletInfo::MilsimActive());
    if (elapsed >= 690 && !aimed) {
        char file[80];
        snprintf(file, sizeof(file), "verify-milsim-%s-aim.ppm", test.name);
        aimed = BetaCapture(file);
        zoom = cam.FOV;
        expectedView = cam.Mode == (sniper ? CCam::MODE_SNIPER : CCam::MODE_REAL_1ST_PERSON);
    }
    if (elapsed >= 810 && !firing && milsimPlayerRounds > rounds) {
        char file[80];
        snprintf(file, sizeof(file), "verify-milsim-%s-fire.ppm", test.name);
        firing = BetaCapture(file);
    }
    if (elapsed < 2100) return false;
    auto *gun = player->GetWeapon();
    const int spent = initial - int(gun->m_nAmmoTotal);
    const int projectiles = milsimPlayerRounds - rounds;
    const bool reset = cam.Mode == CCam::MODE_REAL_1ST_PERSON && cam.FOV > 75.0f;
    const bool ok = gun->m_eWeaponType == test.type && spent > 0 && peak > 0.001f &&
        aimed && firing && expectedView && reset && zoom <= (sniper ? 71.0f : 57.0f) &&
        projectiles == spent * (test.type == WEAPONTYPE_SHOTGUN ? 5 : 1);
    milsimPassed &= ok;
    milsimTrialStart = 0;
    ++i;
    if (FILE *f = fopen("verify-milsim.txt", "a")) {
        fprintf(f, "weapon=%s ok=%d spent=%d player_rounds=%d peak_active=%d world_hits=%d "
            "aim_mode_ok=%d zoom=%.2f peak=%.5f restored=%d fov=%.2f captured=%d\\n",
            test.name, ok, spent, projectiles, active, CBulletInfo::MilsimHits() - hits,
            expectedView, zoom, peak, reset, cam.FOV, aimed && firing);
        if (i == ARRAY_SIZE(guns)) fprintf(f, "all_weapons_pass=%d\\n", milsimPassed);
        fclose(f);
    } else milsimPassed = false;
    return i == ARRAY_SIZE(guns);
}

static bool VerifyMilsimFrame()
{
    const unsigned t = CTimer::GetTimeInMilliseconds() - betaStartMs;
    if (t < 1400) return false;
    static bool equipped, reload, captured = true, fps = true;
    static int initial, loaded, automatic, single, burst, rounds;
    static float peak, zoom;
    static unsigned sample;
    auto* player = FindPlayerPed();
    if (!equipped) {
        RncMilsimLoadout(*player);
        equipped = true;
        initial = player->GetWeapon()->m_nAmmoTotal;
        loaded = player->GetWeapon()->m_nAmmoInClip;
        rounds = milsimPlayerRounds;
        return false;
    }
    static const bool extended = CollectionFeatures::Enabled("RNC_VERIFY_WEAPONS");
    auto* gun = player->GetWeapon();
    auto& cam = TheCamera.Cams[TheCamera.ActiveCam];
    fps &= cam.Mode == CCam::MODE_REAL_1ST_PERSON;
    reload |= gun->m_eWeaponState == WEAPONSTATE_RELOADING;
    peak = Max(peak, RncMilsimLift());
    static const struct { unsigned time; const char *name; } checks[] = {
        {1900,"hip"}, {2450,"aim"}, {2970,"automatic"}, {3520,"released"},
        {3990,"reload"}, {6100,"refilled"}, {6600,"single-ready"}, {7600,"single"},
        {8380,"burst-ready"}, {9490,"burst"}, {10300,"left"}, {11000,"right"},
        {11750,"crouch"}, {12400,"rest"}
    };
    if (sample >= ARRAY_SIZE(checks)) return !extended || VerifyMilsimWeapons(t);
    if (t < checks[sample].time) return false;
    const char* name = checks[sample].name;
    char path[80];
    snprintf(path, sizeof(path), "verify-milsim-%s.ppm", name);
    captured &= BetaCapture(path);
    const int used = initial - int(gun->m_nAmmoTotal);
    static bool refilled, singleMode, burstMode, crouch;
    if (!strcmp(name, "aim")) zoom = cam.FOV;
    if (!strcmp(name, "refilled")) {
        automatic = used;
        refilled = reload && int(gun->m_nAmmoInClip) == loaded && used > 0;
    }
    if (!strcmp(name, "single")) {
        single = used - automatic;
        singleMode = !strcmp(RncMilsimMode(gun->m_eWeaponType), "S");
    }
    if (!strcmp(name, "burst")) {
        burst = used - automatic - single;
        burstMode = !strcmp(RncMilsimMode(gun->m_eWeaponType), "3");
    }
    if (!strcmp(name, "crouch")) crouch = RncMilsimCrouched();
    FILE *f = fopen("verify-milsim.txt", sample ? "a" : "w");
    if (!f) { RsGlobal.quit = true; return false; }
    fprintf(f, "%s t=%u gun=%d mode=%s aim=%.3f fov=%.2f pitch=%.5f lift=%.5f eye=%.3f,%.3f,%.3f "
        "roll=%.4f crouch=%d clip=%d total=%d state=%d raw=%d shots=%d active=%d hits=%d fps=%d\n",
        name, t, int(gun->m_eWeaponType), RncMilsimMode(gun->m_eWeaponType), RncMilsimAimBlend(), cam.FOV,
        cam.Alpha, RncMilsimLift(), cam.Source.x, cam.Source.y, cam.Source.z,
        DotProduct(cam.Up, player->GetRight()), RncMilsimCrouched(), int(gun->m_nAmmoInClip),
        int(gun->m_nAmmoTotal), int(gun->m_eWeaponState), int(CPad::GetPad(0)->RncRawFire()),
        CBulletInfo::MilsimShots(), CBulletInfo::MilsimActive(), CBulletInfo::MilsimHits(), fps);
    if (++sample == ARRAY_SIZE(checks)) {
        milsimPassed = captured && fps && zoom >= 54.0f && zoom < 57.0f && peak > 0.001f &&
            automatic >= 2 && refilled && singleMode && single == 1 && burstMode && burst == 3 &&
            crouch && milsimPlayerRounds - rounds == used && gun->m_eWeaponType == WEAPONTYPE_AK47;
        fprintf(f, "pass=%d auto=%d single=%d burst=%d reload=%d refilled=%d peak=%.5f captured=%d\n",
            milsimPassed, automatic, single, burst, reload, refilled, peak, captured);
    }
    fclose(f);
    return sample == ARRAY_SIZE(checks) && !extended;
}
