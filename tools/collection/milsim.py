"""Install the Military Simulation gameplay option in the integrated III host."""
from pathlib import Path
from .prepare_re3 import replace_once
from . import milsim_camera, milsim_ballistics, milsim_animations, milsim_audio, milsim_verify


def apply(engine: Path):
    src = engine / "src"
    for name in ("RncMilsim.h", "RncMilsim.inc", "MilsimHandling.h"):
        (src / "core" / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    milsim_camera.apply(engine)
    milsim_ballistics.apply(engine)
    milsim_animations.apply(engine)
    handling(src)
    milsim_audio.apply(engine)
    milsim_verify.apply(engine)


def handling(src):
    def edit(file, *changes):
        path = src / file
        code = path.read_text("latin-1")
        for before, after in changes:
            code = replace_once(code, before, after)
        if '#include "RncMilsim.h"' not in code:
            code = '#include "RncMilsim.h"\n' + code
        path.write_bytes(code.encode("latin-1"))

    weapon = "weapons/Weapon.cpp"
    edit(weapon,
         ("uint16 gReloadSampleTime[", '#include "RncMilsim.inc"\n\nuint16 gReloadSampleTime['),
         ("CWeapon::InitialiseWeapons(void)\n{", "CWeapon::InitialiseWeapons(void)\n{\n\tRncMilsimReset();"),
         ("if ( m_nAmmoInClip <= 0 )\n\t\t\treturn false;",
          "if (m_nAmmoInClip <= 0 || (RncMilsimEnabled() && shooter == player && !RncMilsimCanFire()))\n\t\t\treturn false;"),
         ("if(shooter==FindPlayerPed()){\n                if (m_eWeaponType == WEAPONTYPE_COLT45",
          "if (RncMilsimEnabled() && shooter == player) MilsimShot(m_eWeaponType);\n"
          "            else if(shooter==FindPlayerPed()){\n                if (m_eWeaponType == WEAPONTYPE_COLT45"),
         ("CamShakeNoPos(&TheCamera, 0.2f);", "if (!RncMilsimEnabled()) CamShakeNoPos(&TheCamera, 0.2f);"),
         ("if ( m_eWeaponType == WEAPONTYPE_M16 )\n\t\t{\n\t\t\tTheCamera.Cams",
          "if (!RncMilsimEnabled() && m_eWeaponType == WEAPONTYPE_M16)\n\t\t{\n\t\t\tTheCamera.Cams"),
         ("\t\t\t\tReload();\n\t\t\t\tm_eWeaponState", "\t\t\t\tif (!RncMilsimEnabled() || !MilsimExchange(*this)) Reload();\n\t\t\t\tm_eWeaponState"))
    edit("core/Pad.h", ("int32 GetWeapon(void);", "int32 GetWeapon(void);\n\tint32 RncRawFire(void);"))
    edit("core/Pad.cpp", ("int32 CPad::GetWeapon(void)\n{", """int32 CPad::GetWeapon(void)
{
    if (RncMilsimEnabled() && this == GetPad(0) && !RncMilsimCanFire()) return 0;
    return RncRawFire();
}

int32 CPad::RncRawFire(void)
{"""))
    edit("peds/PlayerPed.cpp",
         ("CPlayerPed::ProcessControl(void)\n{", "CPlayerPed::ProcessControl(void)\n{\n\tif (RncMilsimEnabled()) RncMilsimControl(*this);"),
         ("GetWeapon()->m_nAmmoInClip = Min(", "if (!RncMilsimEnabled() || !RncMilsimMagazine(weapon))\n\t\tGetWeapon()->m_nAmmoInClip = Min("))
    edit("peds/Ped.cpp",
         ("if (bHealthRegenerationUpToHalf && IsPlayer()", "if (!RncMilsimEnabled() && bHealthRegenerationUpToHalf && IsPlayer()"),
         ("weapon.Reload();", "if (!RncMilsimEnabled() || !IsPlayer() || !RncMilsimMagazine(weaponType) || !weapon.m_nAmmoInClip)\n\t\t\tweapon.Reload();"))
    # The Collection's minigun substitution also affects pickups, scripts
    # and old save conversion. Keep the rifle for this independent campaign.
    for file in ("peds/Ped.cpp", "control/Darkel.cpp", "control/Pickups.cpp",
                 "control/Script2.cpp", "control/Script3.cpp", "control/Script6.cpp"):
        path = src / file
        code = path.read_text("latin-1")
        key = "CollectionFeatures::StoryDarkel()"
        if key not in code:
            raise ValueError(f"Missing rifle substitution in {file}")
        code = code.replace(key, "(RncMilsimEnabled() || CollectionFeatures::StoryDarkel())")
        path.write_bytes(('#include "RncMilsim.h"\n' + code).encode("latin-1"))

    edit("renderer/Hud.cpp", ('sprintf(sTemp, "%d-%d", Ammo, Clip);', '''if (RncMilsimEnabled() && *RncMilsimMode(WeaponType))
                    snprintf(sTemp, sizeof(sTemp), "%s %d-%d", RncMilsimMode(WeaponType), Ammo, Clip);
                else
                    sprintf(sTemp, "%d-%d", Ammo, Clip);'''))
    cam = src / "core/Cam.cpp"
    code = cam.read_text("latin-1")
    code = replace_once(code, "re3mod::FirstPersonReset();",
                        "if (milsim) RncMilsimResetAim(); else re3mod::FirstPersonReset();")
    code = replace_once(code, "Alpha += AlphaOffset + re3mod::FirstPersonStep(CTimer::GetTimeStep()/50.f);",
                        """if (milsim) RncMilsimStep(AlphaOffset, BetaOffset, CTimer::GetTimeStepInSeconds());
    else AlphaOffset += re3mod::FirstPersonStep(CTimer::GetTimeStep()/50.f);
    Alpha += AlphaOffset;""")
    for mode in ("Sniper", "M16_1stPerson"):
        start = code.index(f"CCam::Process_{mode}(")
        end = code.index("\nvoid\nCCam::", start)
        part = replace_once(code[start:end], "if(ResetStatics){",
                            "if(ResetStatics){\n\t\tif (RncMilsimEnabled()) RncMilsimResetAim();")
        part = replace_once(part, "while(Beta >= PI)", """if (RncMilsimEnabled() && this == &TheCamera.Cams[TheCamera.ActiveCam])
        RncMilsimStep(Alpha, Beta, CTimer::GetTimeStepInSeconds());
    while(Beta >= PI)""")
        code = code[:start] + part + code[end:]
    cam.write_bytes(code.encode("latin-1"))
