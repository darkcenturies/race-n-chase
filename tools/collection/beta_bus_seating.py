"""Bind the E3 school bus interior to Beta Story's existing bus slots."""
from pathlib import Path


def install(source, edit):
    folder = source / "src/peds"
    (folder / "BetaSchoolBus.inc").write_bytes(Path(__file__).with_name("BetaSchoolBus.inc").read_bytes())
    ped, ai = "peds/Ped.cpp", "peds/PedAI.cpp"
    hook = "void\nCPed::PedSetInCarCB(CAnimBlendAssociation *animAssoc, void *arg)"
    edit(ped, hook, '#include "BetaSchoolBus.inc"\n\n' + hook)
    edit(ped, "if (veh->bIsBus)\n\t\tped->bRenderPedInCar = false;",
         "if (veh->bIsBus)\n\t\tped->bRenderPedInCar = BetaSchoolBus::Enter(ped, veh, true);")
    edit(ped, "if (car->bIsBus)\n\t\tbRenderPedInCar = false;",
         "if (car->bIsBus)\n\t\tbRenderPedInCar = BetaSchoolBus::Enter(this, car, false);")
    hook = "CPed::SetPedPositionInCar(void)\n{\n\tif (CReplay::IsPlayingBack())\n\t\treturn;"
    edit(ped, hook, hook + "\n\tif (BetaSchoolBus::Position(this, m_pMyVehicle)) return;")
    hook = "CVector vecPedCarDoorAnimOffset;"
    edit(ai, hook, """namespace BetaSchoolBus {
    bool Active(CVehicle *);
    bool ApproachExit(CPed *, CVehicle *);
    void ClearSteps(CPed *, CVehicle *);
    bool ReleasedSteps(CPed *, CVehicle *);
    CVector Steps();
}

""" + hook)
    # Keep the existing seat reservation and callbacks. Only the stair
    # lock transfers to the next passenger before the aisle turn finishes.
    hook = "veh->m_nGettingInFlags &= ~GetCarDoorFlag(ped->m_vehDoor);"
    edit(ped, hook, "if (!BetaSchoolBus::ReleasedSteps(ped, veh))\n\t\t" + hook)
    hook = "veh->m_nGettingInFlags &= ~GetCarDoorFlag(m_vehDoor);"
    edit(ai, hook, "if (!BetaSchoolBus::ReleasedSteps(this, veh))\n\t\t\t" + hook)
    hook = "CAutomobile::ProcessAutoBusDoors(void)\n{"
    edit("vehicles/Automobile.cpp", hook, hook + """
    if (m_nBusDoorTimerStart && BetaSchoolBus::HoldDoor(this)) {
        // Defer closing, including gaps between queued exit animations.
        // On cancellation the normal timer can finish without a callback.
        SetBusDoorTimer(1250, 1);
        return;
    }""")
    hook = "void\nCAutomobile::ProcessAutoBusDoors(void)"
    edit("vehicles/Automobile.cpp", hook, "namespace BetaSchoolBus { bool Active(CVehicle *); bool HoldDoor(CVehicle *); }\n\n" + hook)
    # The closed driver-side dummy otherwise expires the shared timer on
    # the first frame and snaps the stair door shut.
    hook = "if(!IsDoorMissing(DOOR_FRONT_LEFT) && (m_nGettingInFlags & CAR_DOOR_FLAG_LF) == 0){"
    edit("vehicles/Automobile.cpp", hook, hook.replace("if(", "if(!BetaSchoolBus::Active(this) && "))
    hook = "CVector vehDoorOffset;\n\tfloat seatOffset;"
    edit(ai, hook, hook + "\n\tif (component == CAR_DOOR_RF && BetaSchoolBus::Active(veh)) return BetaSchoolBus::Steps();")
    hook = "bool someoneExitsFromOurExitDoor = false;"
    edit(ai, hook, """const bool schoolBus = BetaSchoolBus::Active(veh) && veh->GetUp().z > 0.5f;
    if (schoolBus) optedDoorNode = CAR_DOOR_RF;
    """ + hook)
    hook = "if (!someoneExitsFromOurExitDoor || m_nPedType == PEDTYPE_COP && veh->bIsBus) {"
    edit(ai, hook, """if (schoolBus && veh->pDriver != this) {
        // Queue one walker while the previous passenger descends. Never
        // fall back to the driver's dummy door if the steps are blocked.
        if (someoneEntersFromOurExitDoor || !BetaSchoolBus::ApproachExit(this, veh)) return;
    }
    """ + hook)
    hook = "m_pVehicleAnim->SetFinishCallback(PedAnimStepOutCarCB, this);"
    edit(ai, hook, """if (schoolBus && m_pVehicleAnim->animId == ANIM_STD_COACH_GET_OUT_LHS)
                    m_pVehicleAnim->SetCurrentTime(1.05f);
                """ + hook)
    hook = "bool closeDoor = !veh->IsDoorMissing(door);"
    edit(ai, hook, hook + """
    if (BetaSchoolBus::Active(veh)) {
        // Allow the last rider to clear the swinging panel.
        ((CAutomobile*)veh)->SetBusDoorTimer(1450, 1);
        closeDoor = false;
    }""")
    hook = "CPed::GetNearestDoor(CVehicle *veh, CVector &posToOpen)\n{"
    edit(ai, hook, hook + """
    if (BetaSchoolBus::Active(veh)) {
        m_vehDoor = CAR_DOOR_RF;
        posToOpen = GetPositionToOpenCarDoor(veh, CAR_DOOR_RF);
        return;
    }""")
    hook = "if (seatPosMult > 0.2f || vehIsUpsideDown) {"
    edit(ai, hook, """if (m_pVehicleAnim && m_pVehicleAnim->animId == ANIM_STD_COACH_GET_IN_RHS && BetaSchoolBus::Active(veh)) {
        BetaSchoolBus::ClearSteps(this, veh);
        // The coach clip turns down a wider aisle at the end of the climb.
        float turn = Clamp((m_pVehicleAnim->currentTime - 1.05f) / 0.65f, 0.0f, 1.0f);
        neededPos -= veh->GetRight() * (0.28f * turn);
        neededPos += veh->GetForward() * (0.32f * Clamp((m_pVehicleAnim->currentTime - 2.0f) / 0.4f, 0.0f, 1.0f));
    } else if (m_pVehicleAnim && m_pVehicleAnim->animId == ANIM_STD_COACH_GET_OUT_LHS && BetaSchoolBus::Active(veh)) {
        // This clip contains the full stair descent. Anchor at pavement
        // height even when the previous frame was walking on the deck.
        float step = Clamp((2.30f - m_pVehicleAnim->currentTime) / 0.60f, 0.0f, 1.0f);
        neededPos.z = autoZPos.z + (veh->GetPosition().z - 0.06f - autoZPos.z) * step;
        float start = Clamp((1.56f - m_pVehicleAnim->currentTime) / 0.51f, 0.0f, 1.0f);
        neededPos -= (0.30f * veh->GetRight() + 0.56f * veh->GetForward()) * start;
    }
    """ + hook)
    # Lighten only the E3 bus glazing. The stock material masks the riders
    # almost completely even in daylight. Leave the body and other cars alone.
    hook = "col = RpMaterialGetColor(material);"
    edit("modelinfo/VehicleModelInfo.cpp", hook, hook + """
    if (col->red == 58 && col->green == 54 && col->blue == 76 && col->alpha == 142 &&
        CollectionFeatures::BetaStory() && !CGeneral::faststricmp(cbdata->vehicle->GetModelName(), "bus")) {
        RwRGBA glass = {58, 54, 76, 93};
        RpMaterialSetColor(material, &glass);
    }""")
