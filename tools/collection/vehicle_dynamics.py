"""Bind the optional mod to the integrated re3 player only."""
from pathlib import Path


def patch(engine):
    root = engine / "src"
    for name in ("VehicleDynamics.h", "VehicleDynamics.inc", "VehiclePhysics.h",
                 "VehicleSettings.inc", "VehicleMotion.inc", "VehiclePanels.inc"):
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
         ("// BUG: using statics here is probably a bad idea",
          "VehicleDynamics::Wheel(*this,wheelId,thrust,brake,adhesion,wheelStatus);\n"
          "\t// BUG: using statics here is probably a bad idea"),
         ("m_nLastWeaponDamage = weaponType;", "VehicleDynamics::Hit(*this,pos,damage,bFrightensDriver && "
          "weaponType != WEAPONTYPE_EXPLOSION && weaponType != WEAPONTYPE_GRENADE && "
          "weaponType != WEAPONTYPE_MOLOTOV && weaponType != WEAPONTYPE_ROCKETLAUNCHER);\n"
          "\t\tm_nLastWeaponDamage = weaponType;"),
         ("CVehicle::~CVehicle()\n{", "CVehicle::~CVehicle()\n{\n\tVehicleDynamics::Reset(this);"),
         ("CVehicle::RemoveDriver(void)\n{", "CVehicle::RemoveDriver(void)\n{\n\tVehicleDynamics::Leave(this);"),
         ("CVehicle::SetDriver(CPed *driver)\n{",
          "CVehicle::SetDriver(CPed *driver)\n{\n\tif(driver == FindPlayerPed()) VehicleDynamics::Enter(this);"))
    edit("entities/Entity.cpp", ("    Re3VehicleShapeReset(this);",
                                "    VehicleDynamics::Reset(this);\n    Re3VehicleShapeReset(this);"))
    edit("vehicles/Automobile.cpp",
         ("CAutomobile::ProcessControl(void)\n{", "CAutomobile::ProcessControl(void)\n{\n\tVehicleDynamics::Tick(*this);"),
         ("Doors[door].Process(this);", "Doors[door].Process(this);\n\tVehicleDynamics::DoorDetent(*this,door);"),
         ("CAutomobile::PreRender(void)\n{", "CAutomobile::PreRender(void)\n{\n\tVehicleDynamics::Effects(*this);"),
         ("// wheel more bumpy the faster we are",
          """if(VehicleDynamics::Deflated(*this)){
                    float drop = .32f*VehicleDynamics::Track(*this).tyres[i].flat;
                    m_aSuspensionSpringRatio[i] = Min(1.f,m_aSuspensionSpringRatio[i] +
                        drop*(m_aSuspensionLineLength[i]-m_aSuspensionSpringLength[i])/Max(.01f,m_aSuspensionSpringLength[i]));
                }else"""),
         ("ApplySpringCollision(pHandling->fSuspensionForceLevel,",
          "ApplySpringCollision(VehicleDynamics::Spring(*this,i,pHandling->fSuspensionForceLevel),"),
         ("float traction;\n\t\tif(GetStatus() == STATUS_PHYSICS)",
          "VehicleDynamics::Motion(*this);\n\t\tfloat traction;\n\t\tif(GetStatus() == STATUS_PHYSICS)"),
         ("if(applyForces){", "if(applyForces && !VehicleDynamics::Burst(*this,wheel)){"),
         ("m_fHealth -= 4.0f*CTimer::GetTimeStep();",
          "if(!VehicleDynamics::Active(*this)) m_fHealth -= 4.0f*CTimer::GetTimeStep();"),
         ("DotProduct(m_vecDamageNormal, GetUp()) > 0.6f)\n\t\t\t\treturn;",
          """DotProduct(m_vecDamageNormal, GetUp()) > 0.6f) {
                if(VehicleDynamics::Active(*this) && VehicleDynamics::Severe(impulse,m_fMass,.3f))
                    VehicleDynamics::Crash(*this,VehicleDynamics::Track(*this),damagedPiece,impulse);
                return;
            }"""),
         ("// m_aSuspensionSpringRatio are now set to the point where the tyre touches ground.",
          """numCollisions = VehicleDynamics::PanelContacts(this,ent,*ent->GetColModel(),colpoints,numCollisions,false);
    numCollisions = VehicleDynamics::PanelContacts(ent,this,*colModel,colpoints,numCollisions,true);
    // m_aSuspensionSpringRatio are now set to the point where the tyre touches ground."""),

         ("bool bAllCarCheat;", '#include "VehicleDynamics.inc"\n\nbool bAllCarCheat;'),
         ("    Re3VehicleShapeReset(this);", "    VehicleDynamics::Reset(this);\n    Re3VehicleShapeReset(this);"),
         ("\t\t\tPruneReferences();\n\n\t\t\tif(GetStatus() == STATUS_PLAYER",
          "\t\t\tif(!playerRemote) { VehicleDynamics::Pedals(*this); VehicleDynamics::Control(*this, m_fBrakePedal > 0.f); }\n"
          "\t\t\tPruneReferences();\n\n\t\t\tif(GetStatus() == STATUS_PLAYER"),
         ("if(!noFlyingComponents)\n\t\t\tSpawnFlyingComponent(component, COMPGROUP_PANEL);",
          "if(panel == VEHPANEL_WINDSCREEN && VehicleDynamics::FrontDebris(*this)) {\n"
          "\t\t\tSetComponentVisibility(m_aCarNodes[component], ATOMIC_FLAG_NONE);\n"
          "\t\t\treturn;\n"
          "\t\t}\n\t\tif(!noFlyingComponents)\n\t\t\tSpawnFlyingComponent(component, COMPGROUP_PANEL);"),
         ("int oldHealth = m_fHealth;", "int oldHealth = m_fHealth;\n"
          "\t\t\tVehicleDynamics::Impact(*this, damagedPiece, impulse, damageMultiplier);\n"
          "\t\t\tdamage *= VehicleDynamics::Region(*this,damagedPiece);"))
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

    edit("audio/AudioCollision.cpp",
         ("m_sQueue.m_fIntensity1 = collisionPower;",
          "m_sQueue.m_fIntensity1 = VehicleDynamics::Sound(entity1,entity2,collisionPower);"))
    edit("entities/Physical.cpp",
         ("if(Bobj->m_nCollisionDamageEffect && impulseA > 20.0f){",
          "const bool lightProp = VehicleDynamics::Breakable(A,B);\n"
          "\t\t\t\t\tif(Bobj->m_nCollisionDamageEffect && impulseA > 20.0f){"),
         ("Bobj->ObjectDamage(impulseA);", "Bobj->ObjectDamage(impulseA*(lightProp ? 3.f : 1.f));"),
         ("if((impulseA > Bobj->m_fUprootLimit || A->bIsStuck)",
          "if((impulseA > Bobj->m_fUprootLimit*(lightProp ? .24f : 1.f) || A->bIsStuck)"),
         ("}else if(B->IsObject() && !IsExplosiveThingModel(model))\n\t\t\t\t\t\t\tBobj->bHasBeenDamaged = true;",
          """}else if(B->IsObject() && !IsExplosiveThingModel(model))
                            Bobj->bHasBeenDamaged = true;
                        if(lightProp && !B->GetIsStatic()){
                            B->AddToMovingList();
                            B->ApplyMoveForce((A->m_vecMoveSpeed*.8f + CVector(0,0,.045f))*B->m_fMass);
                            B->ApplyTurnForce(A->m_vecMoveSpeed*(.24f*B->m_fMass), colpoint.point-B->GetPosition());
                            A->ApplyMoveForce(colpoint.normal*(.06f*impulseA));
                            return false;
                        }"""))
    edit("peds/Ped.cpp",
         ("Re3SteeringSeat(this,seatPos);",
          "Re3SteeringSeat(this,seatPos);\n\tVehicleDynamics::Jolt(m_pMyVehicle,this,seatPos);"),
         ("if (ourCollidedSpheres > 0 || belowTorsoCollided) {",
          "ourCollidedSpheres = VehicleDynamics::PanelContacts(collidingEnt,this,*ourCol,collidingPoints,ourCollidedSpheres,true);\n"
          "\tif (ourCollidedSpheres > 0 || belowTorsoCollided) {"),
         ("if (veh && veh->IsCar() && !veh->IsRoomForPedToLeaveCar(ped->m_vehDoor, nil)) {",
          "const bool throughGlass = VehicleDynamics::FinishEscape(veh,ped);\n"
          "\tif (!throughGlass && veh && veh->IsCar() && !veh->IsRoomForPedToLeaveCar(ped->m_vehDoor, nil)) {"),
         ("CVector posFromZ = ped->GetPosition();\n\tCPedPlacement::FindZCoorForPed(&posFromZ);",
          "CVector posFromZ = ped->GetPosition();\n\tif(!throughGlass) CPedPlacement::FindZCoorForPed(&posFromZ);"))
    edit("peds/PedAI.cpp",
         ("(Pads[0].GetAccelerate() >= 255.0f || Pads[0].GetBrake() >= 255.0f)",
          "(VehicleDynamics::SkipClose(veh,ped) || Pads[0].GetAccelerate() >= 255.0f || Pads[0].GetBrake() >= 255.0f)"),
         ("if (teleportNeeded) {\n\t\t\tPedSetOutCarCB(nil, this);",
          """if (teleportNeeded && VehicleDynamics::BeginEscape(veh,this)) {
            m_pVehicleAnim = CAnimManager::AddAnimation(GetClump(), ASSOCGRP_STD, ANIM_STD_GET_UP_FRONT);
            m_pVehicleAnim->SetFinishCallback(PedSetOutCarCB,this);
        } else if (teleportNeeded) {
            PedSetOutCarCB(nil, this);"""),
         ("m_pMyVehicle->ProcessOpenDoor(m_vehDoor, exitAnim, animTime);",
          "if(VehicleDynamics::Escape(m_pMyVehicle,this,animTime / Max(.01f,m_pVehicleAnim->hierarchy->totalLength))) return;\n"
          "\tm_pMyVehicle->ProcessOpenDoor(m_vehDoor, exitAnim, animTime);"))
    condition = "padUsed && (padUsed->GetAccelerate() != 0.0f || padUsed->GetSteeringLeftRight() != 0.0f || padUsed->GetBrake() != 0.0f)"
    edit("peds/PlayerPed.cpp", (condition,"VehicleDynamics::WaitForDoor(m_pMyVehicle,"+condition+")"))
    edit("peds/PedFight.cpp",
         ("if ((carFrontAndDistDotProd <= 0.1 || randVal == 1) && randVal != 0) {",
          "const bool overHood = VehicleDynamics::OverHood(car,distVec);\n"
          "\t\t\t\tif (!overHood && (carFrontAndDistDotProd <= 0.1 || randVal == 1) && randVal != 0) {"),
         ("m_vecMoveSpeed = distVec;\n\t\t\t\t\tdamageDir += 2;",
          """m_vecMoveSpeed = distVec;
                    if(overHood) {
                        m_vecMoveSpeed = car->m_vecMoveSpeed*.33f;
                        m_vecMoveSpeed.z = Min(.39f, .14f + car->m_vecMoveSpeed.Magnitude()*.24f);
                    }
                    damageDir += 2;"""))

    # Flatten in vehicle vertical space after rotation, including dual axles and the excluded Dodo.
    import re
    path = root / "vehicles/Automobile.cpp"
    text = path.read_text(encoding="latin-1")
    wheels = re.compile(r"(pos.z = m_aWheelPosition\[(CARWHEEL_\w+)\];\n\s*if\(Damage.GetWheelStatus\(\2\) == WHEEL_STATUS_BURST)\)(.{1,640}?mat.Scale\(mi->m_wheelScale\);)", re.S)
    text, count = wheels.subn(r"\1 && !VehicleDynamics::Deflated(*this))\3\n\tVehicleDynamics::WheelPose(*this,\2,mat);",text)
    if count != 7:
        raise ValueError(f"Expected seven wheel matrices, got {count}")
    path.write_bytes(text.encode("latin-1"))

    # Stock III discards the impact position on these calls. Preserve the
    # original default vector when the target opts out of regional damage.
    hits = (
        ("weapons/Weapon.cpp","((CVehicle *)victim)->InflictDamage(shooter, m_eWeaponType, info->m_nDamage);",
         "victim",["point->point","point->point","point.point","point.point"]),
        ("weapons/Weapon.cpp","((CVehicle *)victim)->InflictDamage(FindPlayerPed(), WEAPONTYPE_UZI_DRIVEBY, info->m_nDamage);",
         "victim",["point.point"]),
        ("weapons/Weapon.cpp","((CVehicle *)victim)->InflictDamage(nil, WEAPONTYPE_UZI, damage);",
         "victim",["point.point"]),
        ("weapons/BulletInfo.cpp","pVehicle->InflictDamage(pBullet->m_pSource, pBullet->m_eWeaponType, pBullet->m_nDamage);",
         "pHitEntity",["point.point","point.point"]),
    )
    for file, call, entity, positions in hits:
        path = root / file
        text = path.read_text(encoding="latin-1")
        if text.count(call) != len(positions):
            raise ValueError(f"{file}: changed damage sites for {call}")
        for pos in positions:
            text = text.replace(call,call[:-2]+f", VehicleDynamics::HitPoint({entity},{pos}));",1)
        path.write_bytes(text.encode("latin-1"))


def tyre_profile(engine):
    """Run after the optional pack's independent tyre gate."""
    root = engine / "src"
    for file, count in (("weapons/Weapon.cpp",3),("weapons/BulletInfo.cpp",1),
                        ("vehicles/Automobile.cpp",1)):
        path = root / file
        lines = path.read_text(encoding="latin-1").splitlines(keepends=True)
        changed = 0
        for i, line in enumerate(lines):
            if ("bIncludeCarTyres =" in line or "IiiBeta()) return;" in line) and "CollectionFeatures::IiiBeta()" in line:
                lines[i] = line.replace("CollectionFeatures::IiiBeta()",
                    "(CollectionFeatures::IiiBeta() && !VehicleDynamics::DemoTyres())")
                changed += 1
        if changed != count:
            raise ValueError(f"{file}: expected {count} tyre gates, got {changed}")
        path.write_bytes("".join(lines).encode("latin-1"))
