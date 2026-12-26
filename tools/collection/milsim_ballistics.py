"""Move instant firearm hits into the engine's existing sniper pool on opt-in."""

from pathlib import Path
from tools.collection.prepare_re3 import replace_once


def _pool(folder):
    header = folder / "BulletInfo.h"
    text = header.read_text(encoding="latin-1")
    text = replace_once(text, "int16 m_nDamage;", """int16 m_nDamage;
    CVector m_origin;
    float m_flightLeft;
    int32 m_ownerRef, m_mountedDamage;
    bool m_vehicleOwner;
    bool AdvanceRound();
    static int ms_active, ms_shots, ms_hits;""")
    text = replace_once(text, "CVector vecSpeed);", """CVector vecSpeed, float seconds = 0, int mountedDamage = 0);
    static int MilsimActive() { return ms_active; }
    static int MilsimShots() { return ms_shots; }
    static int MilsimHits() { return ms_hits; }""")
    header.write_bytes(text.encode("latin-1"))

    cpp = folder / "BulletInfo.cpp"
    text = cpp.read_text(encoding="latin-1")
    text = replace_once(text, '#include "World.h"', '''#include "World.h"
#include "Pools.h"
int CBulletInfo::ms_active, CBulletInfo::ms_shots, CBulletInfo::ms_hits;''')
    text = replace_once(text, "void CBulletInfo::Initialise(void)\n{", """void CBulletInfo::Initialise(void)
{
    ms_active = ms_shots = ms_hits = 0;
    bPlayerSniperBullet = false;""")
    text = replace_once(text, "CVector vecSpeed)\n{", "CVector vecSpeed, float seconds, int mountedDamage)\n{")
    text = replace_once(text, "gaBulletInfo[i].m_pSource = pSource;", """CBulletInfo &slot = gaBulletInfo[i];
    slot.m_flightLeft = seconds;
    if (seconds > 0) {
        slot.m_origin = vecPosition;
        slot.m_vehicleOwner = pSource->IsVehicle();
        slot.m_ownerRef = slot.m_vehicleOwner ? CPools::GetVehicleRef(static_cast<CVehicle *>(pSource))
                                             : CPools::GetPedRef(static_cast<CPed *>(pSource));
        slot.m_mountedDamage = mountedDamage;
        ++ms_active;
        ++ms_shots;
    }
    slot.m_pSource = seconds > 0 ? nil : pSource;""")
    # The stock path dereferences a stale owner even on inactive slots.
    text = replace_once(text, "\t\tif (!pBullet->m_bInUse)\n\t\t\tcontinue;\n", "")
    marker = "CBulletInfo* pBullet = &gaBulletInfo[i];"
    text = replace_once(text, marker, marker + """
        if (!pBullet->m_bInUse) continue;
        if (pBullet->m_flightLeft > 0.0f) {
            if (!pBullet->AdvanceRound()) {
                pBullet->m_bInUse = false;
                --ms_active;
#ifdef SQUEEZE_PERFORMANCE
                --bulletInfoInUse;
#endif
            }
            continue;
        }""")
    text = replace_once(text, "void CBulletInfo::Update(void)\n{", """void CBulletInfo::Update(void)
{
    bPlayerSniperBullet = false;""")
    text = replace_once(text, "bool bAddSound = true;\n\tbPlayerSniperBullet = false;", "bool bAddSound = true;")
    cpp.write_bytes(text.encode("latin-1"))


def _guard(text, old, condition="!ballistic"):
    """Keep the original single-statement operation on the stock path."""
    if old not in text:
        raise ValueError(f"Unknown firearm operation {old!r}")
    return text.replace(old, f"if ({condition}) {old}")


def _posed_muzzle(text):
    marker = "CWeaponInfo *info = GetInfo();"
    return replace_once(text, marker, marker + """
    CVector posedMuzzle;
    if (RncMilsimEnabled() && shooter == FindPlayerPed() &&
        RncMilsimMuzzle(static_cast<CPed *>(shooter), posedMuzzle))
        fireSource = &posedMuzzle;""")


def _handguns(text):
    text = _posed_muzzle(text)
    marker = "#ifdef EX_CONTROL // Autoaim"
    text = replace_once(text, marker, """    const bool ballistic = RncMilsimEnabled();
    CVector origin = *fireSource;
    if (ballistic && shooter == FindPlayerPed()) {
        auto aim = RncBallistics::Aim((CPed *)shooter, *fireSource, info->m_fRange);
        origin = aim.origin;
        target = aim.target;
        ahead = CVector2D(target.x - origin.x, target.y - origin.y);
        ahead.Normalise();
    } else
""" + marker)
    text = _guard(text, "ProcessLineOfSight(*fireSource, target, point, victim,")
    text = text.replace("if ( CHeli::TestBulletCollision(", "if ( !ballistic && CHeli::TestBulletCollision(")
    marker = "if ( victim && shooter->IsPed() && victim == ((CPed*)shooter)->m_leader )"
    text = replace_once(text, marker, """if (ballistic && !RncBallistics::Fire(shooter, m_eWeaponType, {origin, target}))
        return false;
    """ + marker)
    return _guard(text, "DoBulletImpact(shooter, victim, fireSource, &target, &point, ahead);")


def _shotgun(text):
    text = _posed_muzzle(text)
    marker = "for ( int32 i = 0; i < 5; i++ ) // five shoots at once\n\t{"
    text = replace_once(text, marker, """const bool ballistic = RncMilsimEnabled();
    RncBallistics::Sight aim;
    const bool playerAim = ballistic && shooter == FindPlayerPed();
    if (playerAim) aim = RncBallistics::Aim((CPed *)shooter, *fireSource, info->m_fRange);
    int pellets = 0;
    """ + marker + """
        if (playerAim) {
            // Centre plus four offsets in the sight plane, sharing one aim query.
            CVector forward = aim.target - aim.origin;
            forward.Normalise();
            CCam &cam = TheCamera.Cams[TheCamera.ActiveCam];
            CVector lateral = CrossProduct(cam.Front, cam.Up);
            CVector offset = i == 0 ? CVector(0,0,0) : (i < 3 ? lateral : cam.Up);
            offset *= (i & 1) ? 0.045f : -0.045f;
            pellets += RncBallistics::Fire(shooter, m_eWeaponType, {aim.origin, aim.origin + forward + offset});
            continue;
        }""")
    marker = "ProcessLineOfSight(*fireSource, target, point, victim,"
    text = replace_once(text, marker, """if (ballistic) {
                pellets += RncBallistics::Fire(shooter, m_eWeaponType, {*fireSource, target});
                continue;
            }
            """ + marker)
    text = replace_once(text, "return true;", "return !ballistic || pellets > 0;")
    return text


def _scope(text):
    marker = "CBulletInfo::AddBullet(shooter, m_eWeaponType, source, dir);"
    text = replace_once(text, marker, """if (RncMilsimEnabled()) {
        CPed *ped = (CPed *)shooter;
        const CVector muzzle = RncBallistics::HandMuzzle(ped, GetInfo());
        if (!RncBallistics::Fire(shooter, m_eWeaponType,
            RncBallistics::Aim(ped, muzzle, GetInfo()->m_fRange, true))) return false;
    } else """ + marker)
    marker = "CWorld::bIncludeCarTyres = !CollectionFeatures::IiiBeta();"
    text = replace_once(text, marker, """if (RncMilsimEnabled()) {
        CPed *ped = (CPed *)shooter;
        const CVector muzzle = RncBallistics::HandMuzzle(ped, info);
        if (!RncBallistics::Fire(shooter, m_eWeaponType,
            RncBallistics::Aim(ped, muzzle, info->m_fRange, true))) return false;
    } else {
    """ + marker)
    return replace_once(text, "\n\tif ( shooter == FindPlayerPed() )\n\t{\n#ifdef FIX_BUGS",
                        "\n    }\n\tif ( shooter == FindPlayerPed() )\n\t{\n#ifdef FIX_BUGS")


def _extract(text, name, args, call, indent, stop):
    """Reuse the pinned profile's damage, FX and audio code for both paths."""
    begin = text.index(indent + "if ( victim )")
    end = text.index(stop, begin) if stop else len(text)
    body = text[begin:end]
    helper = f"static void {name}({args}, CEntity *victim, CColPoint &point)\n{{\n{body}\n}}\n\n"
    return helper, text[:begin] + indent + call + "\n" + text[end:]


def _weapon(text):
    text = replace_once(text, '#include "SaveBuf.h"', '#include "SaveBuf.h"\n#include "RncMilsim.h"')
    text = replace_once(text, "uint16 gReloadSampleTime", '#include "RncBallistics.inc"\n\nuint16 gReloadSampleTime')
    a = text.index("CWeapon::FireInstantHit(")
    b = text.index("CWeapon::AddGunshell(")
    c = text.index("bool\nCWeapon::FireShotgun(")
    d = text.index("CWeapon::FireProjectile(")
    e = text.index("CWeapon::FireSniper(")
    f = text.index("bool\nCWeapon::FireInstantHitFromCar(")
    g = text.index("CWeapon::DoDoomAiming(")
    h = text.index("void\nFireOneInstantHitRound(")
    i = text.index("\n}\n\nbool\nCWeapon::IsTypeMelee", h)
    # Keep controller feedback at trigger time rather than repeating on impact.
    feedback = text.index("\tif ( shooter == FindPlayerPed() )\n#ifdef EX_VIBRATION // DoBulletImpact", b)
    feedback_end = text.index("\n#endif", feedback) + len("\n#endif")
    instant = _handguns(text[a:b])
    instant = replace_once(instant, "return true;", "else {\n" + text[feedback:feedback_end] + "\n    }\n    return true;")
    impact = text[b:feedback] + text[feedback:feedback_end].replace("if ( shooter", "if ( !RncMilsimEnabled() && shooter") + text[feedback_end:c]

    pellet_hit, pellets = _extract(_shotgun(text[c:d]), "RncPelletImpact",
        "CEntity *shooter, CVector *fireSource, CVector target, CVector2D shootRot, eWeaponType m_eWeaponType, CWeaponInfo *info",
        "RncPelletImpact(shooter, fireSource, target, shootRot, m_eWeaponType, info, victim, point);",
        "\t\t", "\n\t}\n\n\tif ( shooter == FindPlayerPed() )")
    pellet_hit = replace_once(pellet_hit, "ReactToAttack(FindPlayerPed());",
                              "ReactToAttack(RncMilsimEnabled() ? (CPed *)shooter : FindPlayerPed());")

    car_hit, car = _extract(text[f:g], "RncDriveByImpact",
        "CAutomobile *shooter, CVector source, CVector target, CWeaponInfo *info",
        "if (!ballistic) RncDriveByImpact(shooter, source, target, info, victim, point);",
        "\t", "\n\tif ( shooter == FindPlayerVehicle() )")
    marker = "ProcessLineOfSight(source, target, point, victim,"
    car = replace_once(car, marker, """const bool ballistic = RncMilsimEnabled();
    if (ballistic) {
        if (!RncBallistics::Fire(shooter, m_eWeaponType, {source, target})) return false;
    } else """ + marker)

    mounted_hit, mounted = _mounted(text[h:i])
    return (text[:a] + instant + impact + pellet_hit + pellets + text[d:e] + _scope(text[e:f])
            + car_hit + car + text[g:h] + mounted_hit + mounted + text[i:]
            + '\n#include "RncBallisticImpact.inc"\n')


def _mounted(text):
    helper, function = _extract(text, "RncMountedImpact", "CVector *source, CVector *target, int32 damage",
        "if (!ballistic) RncMountedImpact(source, target, damage, victim, point);", "\t", None)
    function = replace_once(function, "int32 damage)", "int32 damage, CEntity *owner)")
    marker = "CWorld::ProcessLineOfSight(*source, *target,"
    function = replace_once(function, marker, """const bool ballistic = RncMilsimEnabled();
    if (ballistic) {
        RncBallistics::Fire(owner, WEAPONTYPE_UZI, {*source, *target}, damage);
    } else """ + marker)
    return helper, function


def apply(engine: Path):
    src = engine / "src"
    folder = src / "weapons"
    _pool(folder)
    for name in ("RncBallistics.inc", "RncBallisticImpact.inc"):
        (folder / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    weapon = folder / "Weapon.cpp"
    weapon.write_bytes(_weapon(weapon.read_text(encoding="latin-1")).encode("latin-1"))
    header = folder / "Weapon.h"
    header.write_bytes(replace_once(header.read_text(encoding="latin-1"),
        "CVector *target, int32 damage);", "CVector *target, int32 damage, CEntity *owner);").encode("latin-1"))
    for name, old, count in (("Heli", "FireOneInstantHitRound(&shotSource, &shotTarget, 20);", 1),
                             ("Vehicle", "FireOneInstantHitRound(&source, &target, 15);", 2)):
        unit = src / "vehicles" / (name + ".cpp")
        text = unit.read_text(encoding="latin-1")
        if text.count(old) != count:
            raise ValueError(f"Unexpected mounted weapons in {name}")
        unit.write_bytes(text.replace(old, old[:-2] + ", this);").encode("latin-1"))
