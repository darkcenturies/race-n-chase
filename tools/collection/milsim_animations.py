"""Native body layers, first-person draw scope and firearm animation clocks."""
from pathlib import Path

from .prepare_re3 import replace_once


def apply(engine: Path):
    src = engine / "src"
    for name in ("RncMilsimAnimations.h", "RncMilsimStance.inc", "RncMilsimArms.inc"):
        (src / "peds" / name).write_bytes(Path(__file__).with_name(name).read_bytes())

    def patch(name, *edits):
        path = src / name
        code = path.read_text(encoding="latin-1")
        for old, new in edits:
            code = replace_once(code, old, new)
        path.write_bytes(code.encode("latin-1"))

    # Keep C free of its usual look-behind effect while using the stance.
    pad = "bool CPad::GetLookBehindForPed(void)\n{"
    patch("core/Pad.cpp", (pad, '#include "RncMilsim.h"\n' + pad +
                           "\n\tif (RncMilsimEnabled() && GetChar('C')) return false;"))

    beta = "static bool BetaWalkHeld(CPad *pad)\n{"
    manual = "if (!CollectionFeatures::IiiBeta() || CollectionFeatures::ManualReload()) {"
    timer = "weapon->m_nTimer = CTimer::GetTimeInMilliseconds() + weapon->GetInfo()->m_nReload;"
    patch("peds/PlayerPed.cpp",
          (beta, '#include "RncMilsimStance.inc"\n' + beta +
           "\n    if (RncMilsimCrouched()) return true;"),
          ("\tProcessAnimGroups();\n\tif (padUsed) {",
           "\tRncMilsimStance(this);\n\tProcessAnimGroups();\n\tif (padUsed) {"),
          (manual, manual.replace("if (", "if (RncMilsimEnabled() || ")),
          ("if (CollectionFeatures::ManualReload() && CPad::GetPad(0)->WeaponReloadJustDown())",
           "if ((RncMilsimEnabled() || CollectionFeatures::ManualReload()) && CPad::GetPad(0)->WeaponReloadJustDown())"),
          (timer, timer + "\n\t\t\t\tRncMilsimReload(weapon, newReloadAssoc);"))

    # The unmodified fire loop discards the frame fraction beyond its end.
    # Preserve it and mark the first tick of the restarted association. On
    # AK/M16 the trigger is precisely at loop start and could otherwise be
    # skipped. One tick can still fire at most once after a long hitch.
    carry = "ASSOC_RNC_LOOP_CARRY"
    patch("animation/AnimBlendAssociation.h",
          ("ASSOC_HAS_X_TRANSLATION = 0x1000,", carry + " = 0x2000,\n\tASSOC_HAS_X_TRANSLATION = 0x1000,"))
    before = ("if (weaponAnimTime <= delayBetweenAnimAndFire || weaponAnimTime - "
              "weaponAnimAssoc->timeStep > delayBetweenAnimAndFire || !weaponAnimAssoc->IsRunning()) {")
    after = """const bool cycle = IsPlayer() && RncMilsimEnabled() && !crouchClip &&
        ourWeapon->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT &&
        GetWeapon()->m_eWeaponType >= WEAPONTYPE_COLT45 && GetWeapon()->m_eWeaponType <= WEAPONTYPE_M16 &&
        weaponAnimAssoc->animId == ourWeapon->m_AnimToPlay;
    const bool wrapped = cycle && (weaponAnimAssoc->flags & ASSOC_RNC_LOOP_CARRY);
    if (wrapped) weaponAnimAssoc->flags &= ~ASSOC_RNC_LOOP_CARRY;
    const float previous = wrapped ? animStart : weaponAnimTime - weaponAnimAssoc->timeStep;
    if (weaponAnimTime <= delayBetweenAnimAndFire || previous > delayBetweenAnimAndFire || !weaponAnimAssoc->IsRunning()) {"""
    patch("peds/PedFight.cpp",
          ("uint16 nPlayerInComboMove;", '#include "RncMilsim.h"\n#include "RncMilsimAnimations.h"\n\nuint16 nPlayerInComboMove;'),
          ("&& (pointBlankStatus = CheckForPointBlankPeds(victimPed))",
           "&& !(IsPlayer() && RncMilsimEnabled() && curWeapon->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT)\n"
           "\t\t\t&& (pointBlankStatus = CheckForPointBlankPeds(victimPed))"),
          ("CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, reloadAnim, 8.0f);",
           "auto *reloading = CAnimManager::BlendAnimation(GetClump(), ASSOCGRP_STD, reloadAnim, 8.0f);\n"
           "\t\t\t\tif (IsPlayer()) RncMilsimReload(GetWeapon(), reloading);"),
          ("\t\t\tanimAssoc->SetRun();\n\t\t\tif (animAssoc->currentTime == animAssoc->hierarchy->totalLength)",
           """            // The first-person rig is already shouldered. Skip the initial
            // raise, keeping the event on its authored frame. Never rewind
            // an active attack to accelerate the following shot.
            if (IsPlayer() && RncMilsimEnabled() &&
                TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON &&
                curWeapon->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT &&
                animAssoc->animId == curWeapon->m_AnimToPlay &&
                curWeapon->m_fAnimFrameFire < animAssoc->hierarchy->totalLength) {
                animAssoc->flags &= ~ASSOC_RNC_LOOP_CARRY;
                animAssoc->SetCurrentTime(Max(0.0f, curWeapon->m_fAnimFrameFire - .015f));
            }
            animAssoc->SetRun();
            if (animAssoc->currentTime == animAssoc->hierarchy->totalLength)"""),
          (before, after),
          ("animLoopEnd = crouchEnd;", """animLoopEnd = crouchEnd;
    if (cycle) {
        // Preserve longer custom loops. The original M16 loop is one 30 Hz frame.
        if (GetWeapon()->m_eWeaponType == WEAPONTYPE_AK47)
            animLoopEnd = Max(animLoopEnd, animStart + .100f);
        if (GetWeapon()->m_eWeaponType == WEAPONTYPE_M16)
            animLoopEnd = Max(animLoopEnd, animStart + .080f);
    }"""),
          ("weaponAnimAssoc->Start(animStart);", """if (cycle && animLoopEnd > animStart) {
                        float carry = Max(0.0f, weaponAnimTime - animLoopEnd);
                        if (carry >= animLoopEnd - animStart) carry = 0.0f;
                        weaponAnimAssoc->Start(animStart + carry);
                        weaponAnimAssoc->flags |= ASSOC_RNC_LOOP_CARRY;
                    } else {
                        weaponAnimAssoc->Start(animStart);
                    }"""))

    # Use the existing draw-scoped head transform even without the optional
    # first-person plugin. Avoid mutating the skeleton in PreRender.
    patch("peds/Ped.cpp",
          ('#include "FirstPersonRender.h"', '#include "FirstPersonRender.h"\n#include "RncMilsim.h"'),
          ("if (!re3mod::FirstPerson() && IsPlayer()) {",
           "if (!RncMilsimEnabled() && !re3mod::FirstPerson() && IsPlayer()) {"),
          ('#include "BetaArm.inc"', '#include "BetaArm.inc"\n#include "RncMilsimArms.inc"'),
          ("BetaArmPose betaArm(this);", "BetaArmPose betaArm(this);\n    RncMilsimArms arms(this);"))
    patch("extras/FirstPersonRender.cpp",
          ('#include "FirstPersonRender.h"', '#include "FirstPersonRender.h"\n#include "RncMilsim.h"'),
          ("if(!api || !ped || !ped->GetClump())return;",
           "if((!api && !RncMilsimEnabled()) || !ped || !ped->GetClump())return;"),
          ("if(!api->hide_head(api->user,flags))return;",
           """if (RncMilsimEnabled()) {
        if (flags != (RE3_FP_PLAYER | RE3_FP_MAIN_CAMERA | RE3_FP_VIEW)) return;
    } else if (!api->hide_head(api->user,flags)) return;"""))
