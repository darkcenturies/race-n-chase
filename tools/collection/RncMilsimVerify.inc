// Reached only from the internal --verify-beta controller and frame reader.
#include "RncMilsim.h"
#include "RncMilsimCamera.h"
#include "RncMilsimAnimations.h"
#include "BulletInfo.h"

static bool milsimPassed;

void RncMilsimTestInput(CPad& pad)
{
    if (!RncMilsimEnabled() || !betaPlayFrames) return;
    const unsigned t = CTimer::GetTimeInMilliseconds() - betaStartMs;
    pad.IsAffectedByController = false;
    pad.OldKeyState = pad.NewKeyState;
    pad.NewKeyState.Clear();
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
        rounds = CBulletInfo::MilsimShots();
        return false;
    }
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
    if (sample >= ARRAY_SIZE(checks)) return true;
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
            crouch && CBulletInfo::MilsimShots() - rounds >= used && gun->m_eWeaponType == WEAPONTYPE_AK47;
        fprintf(f, "pass=%d auto=%d single=%d burst=%d reload=%d refilled=%d peak=%.5f captured=%d\n",
            milsimPassed, automatic, single, burst, reload, refilled, peak, captured);
    }
    fclose(f);
    return sample == ARRAY_SIZE(checks);
}
