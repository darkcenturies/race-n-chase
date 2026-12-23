"""Independent, reversible gameplay choices for the linked III editions."""
import argparse
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

from .components import linked_hud_default
from .prepare_re3 import replace_once

DETAILS = {
    "beta-manana-horn": ("Manana Horn", True),
    "beta-gold-bullion": ("Gold Bullion", True),
    "beta-yakuza-trim": ("Yakuza Stinger Trim", True),
    "beta-bagels": ("Big Ass Bagels", True),
    "beta-space-paint": ("E3 Space Paint", True),
    "beta-lc-plates": ("Liberty City Plates", True),
    "beta-donkey-magazine": ("Donkey Does Dallas", True),
}

MODS = {
    "beta-door-cover": ("Police Door Cover", True),
    "beta-blast-light": ("Explosion Lighting", True),
    "beta-impact-blood": ("Blood Splatter", True),
    "beta-detached-heads": ("Detached Heads", True),
    **DETAILS,
    "beta-shot-kick": ("Weapon Recoil", False),
}


def missing_combat_mods(root):
    """Report partial upgrades without treating a paused mod as missing."""
    folders = Path(root) / "modloader/GTA III Beta"
    names = [name for key, (name, _) in MODS.items() if key not in DETAILS]
    missing = [name for name in names if not (folders / name / "mod.xml").is_file()]
    return missing if len(missing) < len(names) else []


def install(root, *, details_only=False):
    root = Path(root)
    ini = root / "profiles/Beta.ini"
    original = updated = ini.read_bytes()
    folders = root / "modloader/GTA III Beta"
    with TemporaryDirectory(dir=ini.parent) as tmp:
        pending = Path(tmp)
        new = []
        for key, (name, enabled) in (DETAILS if details_only else MODS).items():
            entry = ET.Element("mod", schema="1", id=key, name=name, engines="re3",
                               feature=key, defaultEnabled=str(enabled).lower())
            target = folders / name
            if target.exists():
                if ET.parse(target / "mod.xml").getroot().attrib != entry.attrib:
                    raise ValueError(f"Unrelated mod at {target}")
                continue
            if enabled:
                updated = linked_hud_default(updated, key.encode())
            (pending / name).mkdir()
            (pending / name / "mod.xml").write_bytes(ET.tostring(entry) + b"\n")
            new.append(target)
        staged = pending / "Beta.ini"
        staged.write_bytes(updated)
        moved = []
        try:
            for target in new:
                (pending / target.name).rename(target)
                moved.append(target)
            if ini.read_bytes() != original:
                raise RuntimeError("The Beta profile changed during installation")
            if updated != original:
                staged.replace(ini)
        except Exception:
            for target in moved:
                target.rename(pending / target.name)
            raise


def patch_walk(unit):
    """Use the ordinary movement controller, never change the input axes."""
    text = unit.read_text(encoding="latin-1")
    text = replace_once(text, '#include "BetaPress.h"',
                        '#include "BetaPress.h"\n#include "Timer.h"\n#include "Replay.h"\n#include "CutsceneMgr.h"')
    marker = "void\nCPlayerPed::PlayerControl1stPersonRunAround(CPad *padUsed)"
    text = replace_once(text, marker, """static bool BetaWalkHeld(CPad *pad)
{
    return pad == CPad::GetPad(0) && pad->GetLeftAlt() && BetaPress::Walk() &&
        !pad->ArePlayerControlsDisabled() && !CTimer::GetIsPaused() &&
        !FrontEndMenuManager.m_bMenuActive && !CReplay::IsPlayingBack() &&
        !CCutsceneMgr::IsRunning();
}

""" + marker)

    for name in ("PlayerControl1stPersonRunAround", "PlayerControlZelda"):
        start = text.index("CPlayerPed::" + name + "(CPad *padUsed)\n{")
        end = text.index("\n}", start)
        body = text[start:end]
        body = replace_once(body, "\n{", "\n{\n\tconst bool altWalk = !bInVehicle && BetaWalkHeld(padUsed);")
        body = replace_once(body, "Min(padMoveInGameUnit,",
                            "Min(BetaPress::WalkTarget(padMoveInGameUnit, altWalk),")
        body = replace_once(body, "&& padUsed->GetSprint())", "&& !altWalk && padUsed->GetSprint())")
        body = replace_once(body, "m_nMoveState = PEDMOVE_SPRINT;\n\t}",
                            "m_nMoveState = PEDMOVE_SPRINT;\n\t} else if (altWalk && m_nMoveState == PEDMOVE_SPRINT) {\n"
                            "\t\tm_nMoveState = PEDMOVE_WALK;\n\t}")
        if name == "PlayerControlZelda":
            body = replace_once(body, "if (CPad::GetPad(0)->GetPedWalk())",
                                "if (!altWalk && CPad::GetPad(0)->GetPedWalk())")
        text = text[:start] + body + text[end:]
    unit.write_bytes(text.encode("latin-1"))


def patch_head_impacts(src):
    # The independent shotgun and sniper paths both bypass DoBulletImpact.
    # Keep object impulses, including the code that wakes a stationary object.
    def patch_unit(name, *operations):
        path = src / name
        text = path.read_text(encoding="latin-1")
        for old, new in operations:
            text = replace_once(text, old, new)
        path.write_bytes(text.encode("latin-1"))

    include = ('#include "World.h"', '#include "World.h"\n#include "BetaHeadImpact.h"')
    # Append the internal one-shot ID without changing any existing script ID.
    patch_unit("audio/soundlist.h",
               ("SCRIPT_SOUND_INVALID,", "SCRIPT_SOUND_INVALID,\n\tSCRIPT_SOUND_BETA_HEAD_HIT,"))
    ground = "case SCRIPT_SOUND_BULLET_HIT_GROUND_1:"
    sample = "m_anRandomTable[iSound % 5] % 3 + SFX_BULLET_WALL_1;"
    patch_unit("audio/AudioLogic.cpp",
               (ground, "case SCRIPT_SOUND_BETA_HEAD_HIT:\n\t" + ground),
               (sample, "sound == SCRIPT_SOUND_BETA_HEAD_HIT ? SFX_BULLET_PED : " + sample))

    sparks = "for ( int32 i = 0; i < 8; i++ )\n\t\t\t\t\t\tCParticle::AddParticle(PARTICLE_SPARK, point->point, point->normal*0.05f);"
    shotgun = "case ENTITY_TYPE_BUILDING:\n\t\t\t\t\tcase ENTITY_TYPE_OBJECT:\n\t\t\t\t\t{\n\t\t\t\t\t\tfor ( int32 i = 0; i < 16; i++ )"
    end_smoke = "if ( victim->IsObject() )\n\t\t\t\t\t\t{\n\t\t\t\t\t\t\tCObject *victimObject"
    patch_unit("weapons/Weapon.cpp", include,
               (sparks, "if (!BetaDetachedHead(victim)) {\n\t\t\t\t\t" + sparks + "\n\t\t\t\t\t}"),
               (shotgun, shotgun.replace("for (", "if (!BetaDetachedHead(victim)) {\n\t\t\t\t\t\tfor (")),
               (end_smoke, "}\n\t\t\t\t\t\t" + end_smoke),
               ("SCRIPT_SOUND_BULLET_HIT_GROUND_2, point->point",
                "BetaHeadImpact::sound(victim, *point, m_eWeaponType == WEAPONTYPE_HELICANNON ? 32 : 8), point->point"),
               ("\t\t\t\t\tPlayOneShotScriptObject(SCRIPT_SOUND_BULLET_HIT_GROUND_2, point.point);",
                "\t\t\t\t\tPlayOneShotScriptObject(BetaHeadImpact::sound(victim, point, 32), point.point);"))
    # The two remaining calls are the drive-by and scripted round.
    weapon = src / "weapons/Weapon.cpp"
    text = weapon.read_text(encoding="latin-1")
    other = "SCRIPT_SOUND_BULLET_HIT_GROUND_2, point.point"
    if text.count(other) != 2:
        raise ValueError("Unexpected drive-by or scripted impact sites")
    weapon.write_bytes(text.replace(other, "BetaHeadImpact::sound(victim, point, 8), point.point").encode("latin-1"))

    patch_unit("weapons/BulletInfo.cpp", include,
               ("for (int j = 0; j < NUM_OTHER_SPARKS; j++)",
                """if (BetaDetachedHead(pHitEntity))
                    BetaHeadImpact::spray(pHitEntity, point, NUM_PED_BLOOD_PARTICLES);
                else for (int j = 0; j < NUM_OTHER_SPARKS; j++)"""),
               ("pAudio->AudioId = SCRIPT_SOUND_BULLET_HIT_GROUND_2;",
                "pAudio->AudioId = BetaDetachedHead(pHitEntity) ? SCRIPT_SOUND_BETA_HEAD_HIT : SCRIPT_SOUND_BULLET_HIT_GROUND_2;"))


def patch(engine):
    src = engine / "src"
    for name in ("BetaPress.h", "BetaCover.inc", "BetaArm.inc", "BetaHeads.inc", "BetaHeadCollision.inc", "BetaHeadImpact.h"):
        (src / "core" / name).write_bytes(Path(__file__).with_name(name).read_bytes())

    def edit(path, *operations):
        unit = src / path
        text = unit.read_text(encoding="latin-1")
        text = replace_once(text, '#include "common.h"', '#include "common.h"\n#include "BetaPress.h"')
        for old, new in operations:
            text = replace_once(text, old, new)
        unit.write_bytes(text.encode("latin-1"))

    patch_head_impacts(src)
    # Keep the broad-phase bounds conservative and change just the collision
    # shape returned for temporary wheel objects referencing a ped model.
    header = src / "entities/Entity.h"
    text = header.read_text(encoding="latin-1")
    text = replace_once(text, '#include "ModelInfo.h"', '#include "ModelInfo.h"\n#include "ModelIndices.h"')
    text = replace_once(text, "CColModel *GetColModel(void) { return CModelInfo::GetModelInfo(m_modelIndex)->GetColModel(); }",
                        """CColModel *BetaWheelCollision();
    CColModel *GetColModel(void) {
        if (m_modelIndex == MI_CAR_WHEEL && IsObject()) return BetaWheelCollision();
        return CModelInfo::GetModelInfo(m_modelIndex)->GetColModel();
    }""")
    header.write_bytes(text.encode("latin-1"))
    edit("entities/Entity.cpp",
         ("CEntity::CEntity(void)", '#include "BetaHeadCollision.inc"\n\nCEntity::CEntity(void)'))
    # Bullet traces must hit the same sphere as the road, not the wheel proxy.
    edit("core/World.cpp",
         ("} else if(e->bUsesCollision)\n\t\t\t\tcolmodel = CModelInfo::GetColModel(e->GetModelIndex());",
          "} else if(e->bUsesCollision)\n\t\t\t\tcolmodel = e->GetColModel();"))
    # Use the same flying-component allocator as limbs. Preserve the legacy
    # debug switch, and keep the SCRIPT headshot's own particles and timing.
    edit("peds/PedFight.cpp",
         ("void\nCPed::RemoveBodyPart(", '#include "BetaHeads.inc"\n\nvoid\nCPed::RemoveBodyPart('),
         ("if (bPopHeadsOnHeadshot || nodeId != PED_HEAD)",
          "if (bPopHeadsOnHeadshot || nodeId != PED_HEAD || BetaHeads::eligible(this, frame))"),
         ("if (nodeId != PED_HEAD)\n#endif\n\t\t\t\t\tSpawnFlyingComponent",
          "if (nodeId != PED_HEAD || BetaHeads::eligible(this, frame))\n#endif\n\t\t\t\t\tSpawnFlyingComponent"),
         ("obj->ApplyTurnForce(forceDir, localForcePos);", """obj->ApplyTurnForce(forceDir, localForcePos);
    if (pedNode == PED_HEAD && BetaPress::Heads()) {
        obj->m_vecTurnSpeed = (direction == 2 ? -.075f : .075f) * GetRight();
        obj->m_vecTurnSpeed.z = .025f;
    }"""),
         ("++CStats::HeadsPopped;", """++CStats::HeadsPopped;
        if (CGame::nastyGame && m_pFrames[PED_HEAD]) {
            RwFrame *head = m_pFrames[PED_HEAD]->frame;
            if (BetaHeads::eligible(this, head) && SpawnFlyingComponent(PED_HEAD, 0))
                RecurseFrameChildrenVisibilityCB(head, nil);
        }"""))
    stay = "if (!bKindaStayInSamePlace && !bStopAndShoot && m_nPedState != PED_ATTACK && !killPlayerInNoPoliceZone)"
    edit("peds/PedAI.cpp",
         ("namespace BetaSchoolBus {", '#include "BetaCover.inc"\n\nnamespace BetaSchoolBus {'),
         ("bool closeDoor = !veh->IsDoorMissing(door);",
          "bool closeDoor = !veh->IsDoorMissing(door) && !BetaCover::begin(ped, veh, door);"),
         ("if (!bNotAllowedToDuck || killPlayerInNoPoliceZone) {", """const bool doorCover = !killPlayerInNoPoliceZone && BetaCover::hold(this);
                if (doorCover) {
                    SetMoveState(PEDMOVE_STILL);
                    if (m_nPedState != PED_ATTACK) SetPointGunAt(m_pedInObjective);
                } else if (!bNotAllowedToDuck || killPlayerInNoPoliceZone) {"""),
         (stay, stay.replace("if (", "if (!doorCover && ")),
         ("if (distWithTargetSc <= maxDistToKeep) {\n\t\t\t\t\t\t\tSetMoveState(PEDMOVE_STILL);",
          "if (doorCover || distWithTargetSc <= maxDistToKeep) {\n\t\t\t\t\t\t\tSetMoveState(PEDMOVE_STILL);"))

    fire = "if(shooter==FindPlayerPed()){"
    edit("weapons/Weapon.cpp", (fire, fire + """
                if (m_eWeaponType == WEAPONTYPE_COLT45 && !FindPlayerVehicle() && BetaPress::Recoil()
#ifdef EX_FIRST_PERSON
                    && TheCamera.Cams[TheCamera.ActiveCam].Mode != CCam::MODE_REAL_1ST_PERSON
#endif
                ) {
                    BetaPress::kick.fire(CTimer::GetTimeInMilliseconds());
                }"""))
    edit("peds/Ped.cpp",
         ("void\nCPed::Render(void)", '#include "BetaArm.inc"\nvoid\nCPed::Render(void)'),
         ("Re3MinigunGripScope minigunGrip(*this);",
          "Re3MinigunGripScope minigunGrip(*this);\n    BetaArmPose betaArm(this);"))
    # Select only the unarmed player's walk. Keep the native run, start and idle.
    edit("peds/PlayerPed.cpp",
         ("void\nCPlayerPed::ReApplyMoveAnims(void)", """static AssocGroupId BetaWalkGroup(AssocGroupId group)
{
    return group == ASSOCGRP_PLAYER && BetaPress::Walk() ? ASSOCGRP_GANG1 : group;
}

void
CPlayerPed::ReApplyMoveAnims(void)"""),
         ("if (CGeneral::faststrcmp(CAnimManager::GetAnimAssociation(m_animGroup, moveAnims[i])",
          """const auto group = moveAnims[i] == ANIM_STD_WALK ? BetaWalkGroup(m_animGroup) : m_animGroup;
            if (CGeneral::faststrcmp(CAnimManager::GetAnimAssociation(group, moveAnims[i])"""),
         ("CAnimManager::AddAnimation(GetClump(), m_animGroup, moveAnims[i])",
          "CAnimManager::AddAnimation(GetClump(), group, moveAnims[i])"),
         ("CAnimManager::AddAnimation(GetClump(), m_animGroup, ANIM_STD_WALK)",
          "CAnimManager::AddAnimation(GetClump(), BetaWalkGroup(m_animGroup), ANIM_STD_WALK)"))
    patch_walk(src / "peds/PlayerPed.cpp")
    edit("renderer/Particle.cpp",
         ("if ( CParticleSourceScope::ms_bActive )\n\t{\n\t\tpParticle->m_vecPrevPosition",
          """if ((type==PARTICLE_BLOOD || type==PARTICLE_BLOOD_SMALL || type==PARTICLE_BLOOD_SPURT)
        && BetaPress::Blood()) {
        pParticle->m_fSize *= type==PARTICLE_BLOOD ? 1.45f : 1.95f;
        pParticle->m_vecVelocity *= 1.18f;
    }
    if ( CParticleSourceScope::ms_bActive )
    {
        pParticle->m_vecPrevPosition"""),
         ("if ( randVal == 5 )\n\t\t\t\t\t\t\t\t\t{", """const bool splash = BetaPress::Blood();
                                    if (randVal == 5 || (splash && (randVal==4 || randVal==7)))
                                    {"""),
         ("gpBloodPoolTex, &vecPosn,\n\t\t\t\t\t\t\t\t\t\t\t\t0.1f, 0.0f, 0.0f, -0.1f,",
          """gpBloodPoolTex, &vecPosn,
                                                splash ? .155f : .1f, 0.f, 0.f, splash ? -.12f : -.1f,"""))
    # Carry light sources, never entity pointers, across the update/render boundary.
    timer = "int32 someTime = explosion.m_fStopTime - CTimer::GetTimeInMilliseconds();"
    edit("weapons/Explosion.cpp",
         ("CExplosion::Initialise()\n{", "CExplosion::Initialise()\n{\n    BetaPress::count = 0;"),
         ("Gta2kUpdateReferenceExplosionFlares();", """Gta2kUpdateReferenceExplosionFlares();
    BetaPress::count = 0;"""),
         (timer, timer + """
            if (explosion.m_ExplosionType!=EXPLOSION_MOLOTOV && BetaPress::Blast()) {
                const auto &p = explosion.m_vecPosition;
                const int duration = (explosion.m_ExplosionType==EXPLOSION_CAR || explosion.m_ExplosionType==EXPLOSION_CAR_QUICK) ? 4250 : 750;
                const float fade = Clamp(1.f-(duration-someTime)/680.f,0.f,1.f);
                if (fade>0 && (p-TheCamera.GetPosition()).MagnitudeSqr()<100.f*100.f) {
                    const float power = fade*fade;
                    BetaPress::submit(p.x,p.y,p.z+1.25f,power);
                    CPointLights::AddLight(CPointLights::LIGHT_POINT,p+CVector(0,0,1.25f),
                        CVector(0,0,0),14.f,power,.54f*power,.19f*power,CPointLights::FOG_NONE,false);
                }
            }"""))
    pixel = src / "extras/PixelHost.cpp"
    pixel.write_bytes(replace_once(pixel.read_text("latin-1"), '#ifdef RW_D3D9\n#define WITHD3D\n#include "common.h"',
                                  '#ifdef RW_D3D9\n#define WITHD3D\n#include "common.h"\n#include "BetaPress.h"').encode("latin-1"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    parser.add_argument("--details-only", action="store_true", help="Install only the vehicle and prop changes")
    args = parser.parse_args()
    install(args.collection, details_only=args.details_only)
    if args.details_only:
        missing = missing_combat_mods(args.collection)
        if missing:
            print("Incomplete Beta combat installation. Missing " + ", ".join(missing) +
                  ". Run beta_press without --details-only to install the missing entries.",
                  file=sys.stderr)
