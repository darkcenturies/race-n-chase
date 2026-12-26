"""Bind the optional mod to the integrated re3 player only."""
from pathlib import Path


def patch(engine):
    root = engine / "src"
    for name in ("VehicleDynamics.h", "VehicleDynamics.inc"):
        (root / "core" / name).write_bytes(Path(__file__).with_name(name).read_bytes())

    def edit(file, *changes):
        path = root / file
        text = path.read_text(encoding="latin-1")
        for before, after in changes:
            if text.count(before) != 1:
                raise ValueError(f"{file}: expected one {before!r}")
            text = text.replace(before, after)
        path.write_text('#include "VehicleDynamics.h"\n' + text, encoding="latin-1", newline="\n")

    edit("vehicles/Vehicle.cpp",
         ("CVehicle::~CVehicle()\n{", "CVehicle::~CVehicle()\n{\n\tVehicleDynamics::Reset(this);"),
         ("CVehicle::RemoveDriver(void)\n{", "CVehicle::RemoveDriver(void)\n{\n\tVehicleDynamics::Leave(this);"),
         ("CVehicle::SetDriver(CPed *driver)\n{",
          "CVehicle::SetDriver(CPed *driver)\n{\n\tif(driver == FindPlayerPed()) VehicleDynamics::Enter(this);"))
    edit("entities/Entity.cpp", ("    Re3VehicleShapeReset(this);",
                                "    VehicleDynamics::Reset(this);\n    Re3VehicleShapeReset(this);"))
    edit("vehicles/Automobile.cpp",
         ("bool bAllCarCheat;", '#include "VehicleDynamics.inc"\n\nbool bAllCarCheat;'),
         ("    Re3VehicleShapeReset(this);", "    VehicleDynamics::Reset(this);\n    Re3VehicleShapeReset(this);"),
         ("\t\t\tPruneReferences();\n\n\t\t\tif(GetStatus() == STATUS_PLAYER",
          "\t\t\tif(!playerRemote) VehicleDynamics::Control(*this, m_fBrakePedal > 0.f);\n"
          "\t\t\tPruneReferences();\n\n\t\t\tif(GetStatus() == STATUS_PLAYER"),
         ("if(!noFlyingComponents)\n\t\t\tSpawnFlyingComponent(component, COMPGROUP_PANEL);",
          "if(panel == VEHPANEL_WINDSCREEN && VehicleDynamics::FrontDebris(*this)) {\n"
          "\t\t\tSetComponentVisibility(m_aCarNodes[component], ATOMIC_FLAG_NONE);\n"
          "\t\t\treturn;\n"
          "\t\t}\n\t\tif(!noFlyingComponents)\n\t\t\tSpawnFlyingComponent(component, COMPGROUP_PANEL);"),
         ("int oldHealth = m_fHealth;", "int oldHealth = m_fHealth;\n"
          "\t\t\tVehicleDynamics::Impact(*this, damagedPiece, impulse, damageMultiplier);"))
    # The weapon ray covers normal fire, pellets and drive-bys. Sniper bullets
    # use a separate world trace. Never process the stock windshield twice.
    trace = "return CWorld::ProcessLineOfSight(point1, point2, point, entity, checkBuildings, checkVehicles, checkPeds, checkObjects, checkDummies, ignoreSeeThrough, ignoreSomeObjects);"
    edit("weapons/Weapon.cpp",
         (trace, "bool hit = " + trace[7:] + "\n\tif(hit) VehicleDynamics::Shot(entity, point1, point2);\n\treturn hit;"),
         ("if (CollectionFeatures::IiiBeta() || !(*victim)->IsVehicle())",
          "if (VehicleDynamics::HandlesGlass(*victim) || CollectionFeatures::IiiBeta() || !(*victim)->IsVehicle())"))
    edit("weapons/BulletInfo.cpp",
         ("CWeapon::CheckForShootingVehicleOccupant(",
          "VehicleDynamics::Shot(pHitEntity, vecOldPos, vecNewPos);\n\t\t\tCWeapon::CheckForShootingVehicleOccupant("))
