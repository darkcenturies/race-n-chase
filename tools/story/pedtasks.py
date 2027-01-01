"""Bind shared walking and vehicle transitions without moving task ownership."""
import re
from textwrap import dedent, indent


def _replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unrecognized pedestrian task: {old!r}")
    return text.replace(old, new)


def _body(text, function, anchor, stop="\n}"):
    start = text.index(function + "(")
    end = text.index("\n}", start)
    first = text.index(anchor, start, end)
    last = text.index(stop, first, end + 2)
    return text[:first], text[first:last], text[last:]


def _passenger(text, sa):
    if sa:
        before, body, after = _body(text, "CCarEnterExit::GetNearestCarPassengerDoor",
                                    "    vDoorPos = vDoorPositionFrontRight;", "    return bFreeDoor;")
        before = _replace(before, "    CVector2D v2DToNearestDoor;\n", "")
        vectors = ("v2DToFrontRight", "v2DToBackLeft", "v2DToBackRight")
        positions = ("vDoorPositionFrontRight", "vDoorPositionBackLeft", "vDoorPositionBackRight")
        door, position = "iDoor", "vDoorPos"
    else:
        before, body, after = _body(text, "CPed::GetNearestPassengerDoor",
                                    "\tCVector2D nextToCompare =", "\treturn canEnter;")
        vectors = ("rfPosDist", "lrPosDist", "rrPosDist")
        positions = ("rfPos", "lrPos", "rrPos")
        door, position = "m_vehDoor", "posToOpen"
    if body.count("MagnitudeSqr() <") != 2 or not all(v in body for v in vectors):
        raise ValueError("Unrecognized passenger door priority")
    # Keep upstream sentinels, seat/door availability, shuffle and special
    # vehicle branches. Read only the winning position (others may be unset).
    distances = ", ".join(f"{v}.MagnitudeSqr()" for v in vectors)
    return before + f"""    const float costs[] = {{{distances}}};
    switch (RncPedPassengerDoor(costs, sizeof(costs) / sizeof(costs[0]))) {{
    case 1: {door} = CAR_DOOR_LR; {position} = {positions[1]}; break;
    case 2: {door} = CAR_DOOR_RR; {position} = {positions[2]}; break;
    default: {door} = CAR_DOOR_RF; {position} = {positions[0]}; break;
    }}
""" + after


def _driver(text, sa):
    if sa:
        before, body, after = _body(text, "CCarEnterExit::GetNearestCarDoor",
                                    "    if (vehicle.m_nVehicleFlags.bIsBus || vec2DToLeft.")
        distance = "vec2DToLeft.MagnitudeSqr(), vec2DToRight.MagnitudeSqr(), vehicle.m_nVehicleFlags.bIsBus"
        left = "IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF, pvecJackingDriverDoor)"
        right = "IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF, pvecJackingPassengerDoor)"
        reserved = "vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RF"
        start = body.index("        if (vehicle.pPassengers[0] &&")
        stop = body.index("                if (IsRoomForPedToLeaveCar", start)
        protected = body[start:stop] + """                return 1;
            }
            return 0;
        }
        return 0;"""
        result = """    if (choice == RNC_PED_NO_DOOR) return false;
    iDoor = choice == RNC_PED_LEFT ? CAR_DOOR_LF : CAR_DOOR_RF;
    vDoorPos = choice == RNC_PED_LEFT ? vecDoorPositionLeft : vecDoorPositionRight;
    return true;"""
    else:
        before, body, after = _body(text, "CPed::GetNearestDoor", "\t// Left front door is closer")
        distance = "(lfPos - GetPosition()).MagnitudeSqr2D(), (rfPos - GetPosition()).MagnitudeSqr2D(), false"
        left = "veh->IsRoomForPedToLeaveCar(CAR_DOOR_LF, enterOffset)"
        right = "veh->IsRoomForPedToLeaveCar(CAR_DOOR_RF, enterOffset)"
        reserved = "veh->m_nGettingInFlags & CAR_DOOR_FLAG_RF"
        start = body.index("if (rfPassenger &&") + len("if (")
        stop = body.index("&& " + left, start)
        protected = "CPed* rfPassenger = veh->pPassengers[0];\nreturn " + body[start:stop].strip() + ";"
        result = """    if (choice != RNC_PED_NO_DOOR) {
        m_vehDoor = choice == RNC_PED_LEFT ? CAR_DOOR_LF : CAR_DOOR_RF;
        posToOpen = choice == RNC_PED_LEFT ? lfPos : rfPos;
    }"""
    if body.count(left) != 4 or body.count(right) != 2 or reserved not in body or "bDontDragMeOutCar" not in protected:
        raise ValueError("Unrecognized driver door policy")
    return before + f"""    auto queryDoor = [&](int query) -> int {{
        if (query == RNC_PED_LEFT_CLEAR) return {left};
        if (query == RNC_PED_RIGHT_CLEAR) return {right};
        if (query == RNC_PED_RIGHT_RESERVED) return ({reserved}) != 0;
{indent(dedent(protected), " " * 8)}
    }};
    const int choice = RncPedDriverDoor({distance},
        &queryDoor, [](void* state, int query) -> int {{
            return (*static_cast<decltype(queryDoor)*>(state))(query);
        }});
""" + result + after


def _blocked_exit(text, sa):
    if sa:
        before, body, after = _body(text, "CTaskComplexLeaveCar::CreateNextSubTask",
                                    "                int iNewTargetDoor = 0;", "                if (bPassengerBlocking ||")
        vehicle = "m_pTargetVehicle"
        bypass = """const bool ignoreSeats = (m_iTargetDoor == CAR_DOOR_LF || m_iTargetDoor == CAR_DOOR_LR) &&
    (m_pTargetVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BIKE || m_pTargetVehicle->UsesTandemSeating());"""
        select = """const int iNewTargetDoor = RncPedAlternateExit(doors, sizeof(doors) / sizeof(doors[0]),
    m_iTargetDoor, m_pTargetVehicle->m_nGettingInFlags, ignoreSeats, false, 0);
const bool bPassengerBlocking = iNewTargetDoor == RNC_PED_NO_DOOR;"""
        padding = " " * 16
    else:
        before, body, after = _body(text, "CPed::SetExitCar", "\t\t\tbool trySideSeat = false;", "\t\t\t// ...")
        vehicle = "veh"
        bypass = ("int firstOptedDoor = optedDoorNode;\nconst bool ignoreSeats = veh->IsBike();"
                  if "firstOptedDoor" in body else "const bool ignoreSeats = false;")
        select = """const int alternate = RncPedAlternateExit(doors, sizeof(doors) / sizeof(doors[0]),
    optedDoorNode, veh->m_nGettingInFlags, ignoreSeats, IsPlayer() || CharCreatedBy == MISSION_CHAR, optedDoorNode);
if (alternate == RNC_PED_NO_DOOR) return;
optedDoorNode = alternate;"""
        padding = "\t\t\t"
    if body.count("m_nGettingInFlags") != 4 or "CAR_DOOR_FLAG_RR" not in body:
        raise ValueError("Unrecognized alternate exit policy")
    seats = """const RncPedDoor doors[] = {
    {CAR_DOOR_LF, CAR_DOOR_FLAG_LF, VEH->pDriver != nullptr},
    {CAR_DOOR_RF, CAR_DOOR_FLAG_RF, VEH->pPassengers[0] != nullptr},
    {CAR_DOOR_LR, CAR_DOOR_FLAG_LR, VEH->pPassengers[1] != nullptr},
    {CAR_DOOR_RR, CAR_DOOR_FLAG_RR, VEH->pPassengers[2] != nullptr}
};""".replace("VEH", vehicle)
    return before + indent("\n".join((bypass, seats, select)), padding) + "\n" + after


def vehicle_doors(text, sa):
    return _driver(_passenger(text, sa), sa)


def _follow(text, sa):
    if sa:
        before, body, after = _body(text, "CTaskComplexFollowPedFootsteps::ControlSubTask",
                                    "        if (d2 < ms_fKeepWithinRadius", "\n        else\n        {")
        if "m_bLastLosClear" not in body or "m_PointRoute->Clear()" not in body:
            raise ValueError("Unrecognized follow pause")
        separated = body[body.index("(d2d <"):body.index(")\n        {\n            newTaskType")]
        return before + f"""        const int follow = RncPedFollow(d2, ms_fKeepWithinRadius * ms_fKeepWithinRadius,
            ms_fSeekEntityRadius * ms_fSeekEntityRadius, false,
            m_pSubTask->GetTaskType() == CTaskTypes::TASK_SIMPLE_STAND_STILL,
            m_bLastLosClear, {separated});
        if (follow == RNC_PED_CLOSE)
        {{
            m_PointRoute->Clear();
            newTaskType = CTaskTypes::TASK_SIMPLE_STAND_STILL;
        }}
        else if (follow == RNC_PED_CATCH_UP)
        {{
            newTaskType = CTaskTypes::TASK_COMPLEX_SEEK_ENTITY;
        }}""" + after.replace("        else\n", "        else if (follow == RNC_PED_TRACK)\n", 1)
    before, body, after = _body(text, "CPed::ProcessObjective", "\t\t\t\t\t\tif (distWithTargetSc <= safeDistance)",
                                "\n\t\t\t\t\t}")
    catch = re.search(r"if \(distWithTargetSc >= ([\d.]+f)\) \{", body)
    if not catch or "bScriptObjectiveCompleted = true;" not in body:
        raise ValueError("Unrecognized follow threshold")
    body = _replace(body, "if (distWithTargetSc <= safeDistance)", f"""const int follow = RncPedFollow(distWithTargetSc, safeDistance, {catch[1]}, true, false, true, false);
                        if (follow == RNC_PED_CLOSE)""")
    return before + _replace(body, catch[0], "if (follow == RNC_PED_CATCH_UP) {") + after


def classic_tasks(text, sa):
    text = _follow(_blocked_exit(vehicle_doors(text, sa), sa), sa)
    # The on-foot area objectives include the boundary. Ordinary seek and
    # route waypoints require a strict crossing. Keep the existing objective
    # guard for scripts that permit either driving or walking to the area.
    before, body, after = _body(text, "CPed::ProcessObjective", "\t\t\tcase OBJECTIVE_RUN_TO_AREA:",
                                "\t\t\t\t\t\tbObjectiveCompleted = true;")
    body = _replace(body, "InVehicle()", "RncPedTravel(InVehicle(), false, false, false, true) == RNC_PED_LEAVE")
    body = _replace(body, "if (sq(m_distanceToCountSeekDone) >= distWithTarget.MagnitudeSqr()) {",
                    """const float distance2 = distWithTarget.MagnitudeSqr();
                    const float radius2 = sq(m_distanceToCountSeekDone);
                    if (distance2 == radius2 || RncPedArrived(distance2, radius2, false, true, false, false, false)) {""")
    text = before + body + after
    # Keep objective callbacks and mission completion in exactly their old order.
    text = _replace(text, """if (InVehicle()) {
					if (m_nPedState == PED_DRIVING)
						SetObjective(OBJECTIVE_LEAVE_CAR, m_pMyVehicle);
				} else if (m_nPedState != PED_FLEE_ENTITY) {""",
                    """const int travel = RncPedTravel(InVehicle(), false, false, false, m_nPedState == PED_DRIVING);
				if (travel == RNC_PED_LEAVE) {
					SetObjective(OBJECTIVE_LEAVE_CAR, m_pMyVehicle);
				} else if (travel == RNC_PED_ON_FOOT && m_nPedState != PED_FLEE_ENTITY) {""")
    text = _replace(text, "if (bInVehicle && m_pMyVehicle != m_carInObjective) {",
                    "if (RncPedTravel(bInVehicle, true, bInVehicle && m_pMyVehicle == m_carInObjective, false, true) == RNC_PED_LEAVE) {")
    text = _replace(text, "if (!bInVehicle && m_carInObjective->m_nNumPassengers >= m_carInObjective->m_nNumMaxPassengers) {",
                    """if (RncPedTravel(bInVehicle, true, true,
                        !bInVehicle && m_carInObjective->m_nNumPassengers < m_carInObjective->m_nNumMaxPassengers,
                        true) == RNC_PED_WAIT) {""")
    text = _replace(text, "if (m_leader->m_pMyVehicle->m_nNumPassengers < m_leader->m_pMyVehicle->m_nNumMaxPassengers)",
                    """if (RncPedTravel(false, true, false,
                    m_leader->m_pMyVehicle->m_nNumPassengers < m_leader->m_pMyVehicle->m_nNumMaxPassengers,
                    true) == RNC_PED_BOARD)""")
    before, body, after = _body(text, "CPed::HaveReachedNextPointOnRoute", "\tif (")
    distance = "(m_nextRoutePointPos - GetPosition()).Magnitude2D()"
    compare = f"RncPedArrived({distance}, distToCountReached, false, true, false, false, false)"
    if f"{distance} >=" in body:
        body = _replace(body, f"{distance} >= distToCountReached", "!" + compare)
    else:
        body = _replace(body, f"{distance} < distToCountReached", compare)
    return before + body + after


def vehicle_tasks(text, sa):
    text = _blocked_exit(text, sa)
    before, body, after = _body(text, "CTaskComplexEnterCar::CreateFirstSubTask",
                                "        if (pPed->m_nPedFlags.bInVehicle)", "\n        if (m_pTargetVehicle->GetBaseVehicleType()")
    if "TASK_SIMPLE_CAR_DRIVE_TIMED" not in body or "TASK_COMPLEX_LEAVE_CAR" not in body:
        raise ValueError("Unrecognized vehicle transfer")
    return before + """        const int travel = RncPedTravel(pPed->m_nPedFlags.bInVehicle, true,
            pPed->m_nPedFlags.bInVehicle && pPed->m_pMyVehicle == m_pTargetVehicle, true, true);
        if (travel == RNC_PED_RIDE)
            return CreateSubTask(CTaskTypes::TASK_SIMPLE_CAR_DRIVE_TIMED, pPed);
        if (travel == RNC_PED_LEAVE)
            return CreateSubTask(CTaskTypes::TASK_COMPLEX_LEAVE_CAR, pPed);
""" + after


def formation(text, sa):
    text = _follow(text, sa)
    before, body, after = _body(text, "CTaskComplexFollowLeaderInFormation::CreateFirstSubTask",
                                "    if (pPed->m_nPedFlags.bInVehicle")
    if "TASK_SIMPLE_CAR_DRIVE" not in body or "TASK_COMPLEX_SEEK_ENTITY" not in body:
        raise ValueError("Unrecognized group vehicle task")
    text = before + """    const bool aboard = pPed->m_nPedFlags.bInVehicle && pPed->m_pMyVehicle;
    const bool ridingTogether = aboard && m_pLeader->m_nPedFlags.bInVehicle &&
                                m_pLeader->m_pMyVehicle == pPed->m_pMyVehicle;
    const int travel = RncPedTravel(aboard, ridingTogether, ridingTogether, false, true);
    if (travel == RNC_PED_RIDE)
        return CreateSubTask(CTaskTypes::TASK_SIMPLE_CAR_DRIVE, pPed);
    if (travel == RNC_PED_LEAVE)
        return CreateSubTask(CTaskTypes::TASK_COMPLEX_LEAVE_CAR, pPed);
    return CreateSubTask(CTaskTypes::TASK_COMPLEX_SEEK_ENTITY, pPed);""" + after
    return _replace(text, "if (m_pLeader->m_pMyVehicle->m_nNumPassengers < m_pLeader->m_pMyVehicle->m_nMaxPassengers)",
                    """if (RncPedTravel(false, true, false,
                            m_pLeader->m_pMyVehicle->m_nNumPassengers < m_pLeader->m_pMyVehicle->m_nMaxPassengers,
                            true) == RNC_PED_BOARD)""")


def _start_on_foot(text, function, condition):
    before, body, after = _body(text, function, f"    if ({condition})")
    if "TASK_COMPLEX_LEAVE" not in body:
        raise ValueError("Unrecognized on-foot prerequisite")
    return before + _replace(body, f"if ({condition})", f"if (RncPedTravel({condition}, false, false, false, true) == RNC_PED_LEAVE)") + after


def walking(text, _sa):
    return _start_on_foot(text, "CTaskComplexGoToPointAndStandStill::CreateFirstSubTask", "pPed->m_nPedFlags.bInVehicle")


def fleeing(text, _sa):
    text = _start_on_foot(text, "CTaskComplexFleePoint::CreateFirstSubTask",
                          "pPed->m_nPedFlags.bInVehicle && pPed->m_pMyVehicle")
    before, body, after = _body(text, "CTaskComplexFleePoint::ControlSubTask",
                                "        if (m_bNewFleePoint)", "        if (!g_ikChainMan")
    body = _replace(body, "if (m_bNewFleePoint)", """const bool expired = !m_bNewFleePoint && m_timer.IsSet() && m_timer.IsOutOfTime();
        const int escape = RncPedEscape(m_bNewFleePoint, expired, false, false);
        if (escape == RNC_PED_REPLAN)""")
    return before + _replace(body, "else if (m_timer.IsSet() && m_timer.IsOutOfTime())",
                             "else if (escape == RNC_PED_FINISH)") + after
