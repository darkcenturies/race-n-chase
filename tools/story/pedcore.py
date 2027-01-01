"""Bind native pedestrian decisions and navigation on disposable chapter copies."""
from pathlib import Path
import re
from textwrap import dedent, indent

import pedtasks

_HEADER = '#include "PedCore.h"'


def _sort(text, sa):
    func = text.index("CPed::SortPeds(")
    start = text.index("\n{", func) + 2
    end = text.index("\n}", start)
    if text[start:end].count("SortPeds(") != 2 or text[start:end].count(".Magnitude()") != 3:
        raise ValueError("Unrecognized pedestrian distance ordering")
    body = """
    struct Nearby { CPed* origin; CPed** items; } nearby = {this, ITEMS};
    static const RncPedList ops = {
        [](void* state, int i) -> float {
            auto& scan = *static_cast<Nearby*>(state);
            return (scan.origin->GetPosition() - scan.items[i]->GetPosition()).Magnitude();
        },
        [](void* state, int i, int j) {
            CPed** items = static_cast<Nearby*>(state)->items;
            CPed* saved = items[i];
            items[i] = items[j];
            items[j] = saved;
        }
    };
    RncPedSort(&ops, &nearby, RANGE);"""
    return (text[:start] + body.replace("ITEMS", "apPeds" if sa else "list")
            .replace("RANGE", "nStartIndex, nEndIndex" if sa else "min, max") + text[end:])


def _classic(text, _sa):
    func = text.index("CPed::CalculateNewVelocity(")
    start = text.index("\t\tif (m_fRotationCur - PI > limitedRotDest)", func)
    end = text.index("\n\t\t}", text.index("limitedRotDest -= 2 * PI;", start)) + len("\n\t\t}")
    turn = text.index("\t\tfloat neededTurn = limitedRotDest - m_fRotationCur;", end)
    finish = text.index("\n\t}", turn)
    if "limitedRotDest -= 2 * PI;" not in text[start:end] or "m_fRotationCur -= headAmount;" not in text[turn:finish]:
        raise ValueError("Unrecognized pedestrian steering")
    # Keep any camera, attack and input adjustments to headAmount.
    return text[:start] + text[end:turn].strip("\n") + """
        const float delta = RncPedHeadingDelta(m_fRotationCur, limitedRotDest);
        RncPedSteer(&m_fRotationCur, delta, headAmount, 1.0f);""" + text[finish:]


def _accelerated(text, _sa):
    func = text.index("static bool StepPedHeading(")
    start = text.index("    if (fCurrentHeading + PI < fBestHeading)", func)
    end = text.index("    if (bIsPlayer)", start)
    turn = text.index("    if (fHeadingDiff > fMaxHeadingChange", end)
    finish = text.index("    return false;", turn)
    slow = text.index("    if (!bIsPlayer && CMaths::Abs(fHeadingDiff)", turn)
    condition = text[slow + len("    if ("):text.index(")\n", slow)]
    section = text[turn:finish]
    if section.count("PED_HEADING_RATE_ACCEL_ADD") != 2 or "fCurrentHeading += fHeadingDiff * 0.5f;" not in section:
        raise ValueError("Unrecognized accelerated steering")
    # Native acceleration, player policy and fixed-step scheduling remain local.
    def replace_once(old, new):
        nonlocal section
        if section.count(old) != 1:
            raise ValueError(f"Unrecognized steering statement: {old}")
        section = section.replace(old, new)

    replace_once("    if (fHeadingDiff > fMaxHeadingChange * CMaths::Abs(fAccel))",
                 f"""    const bool slowTurn = {condition};
    const int direction = RncPedSteer(&fCurrentHeading, fHeadingDiff,
        fMaxHeadingChange * CMaths::Abs(fAccel), slowTurn ? 0.5f : 1.0f);
    if (direction > 0)""")
    replace_once("    if (fHeadingDiff < -1.0f * (fMaxHeadingChange * CMaths::Abs(fAccel)))", "    if (direction < 0)")
    replace_once(f"    if ({condition})", "    if (slowTurn)")
    for step in ("+= fMaxHeadingChange * CMaths::Abs(fAccel)", "-= fMaxHeadingChange * CMaths::Abs(fAccel)",
                 "+= fHeadingDiff * 0.5f", "+= fHeadingDiff"):
        replace_once(f"        fCurrentHeading {step};\n", "")
    return (text[:start] + "    fHeadingDiff = RncPedHeadingDelta(fCurrentHeading, fBestHeading);\n\n"
            + text[end:turn] + section + text[finish:])


def _scanner(text, _sa):
    func = text.index("void CEntityScanner::ScanForEntitiesInRange(")
    start = text.index("                        for (int nTestDist", func)
    end = text.index("\n                    }", start)
    if "fDistSqr < fDistanceSqr[nTestDist]" not in text[start:end]:
        raise ValueError("Unrecognized proximity scan")
    return text[:start] + """                        const int slot = RncPedInsert(fDistanceSqr, iNoOfEntities, MAX_NUM_ENTITIES, fDistSqr);
                        if (slot >= 0)
                        {
                            for (int i = CMaths::Min(iNoOfEntities, MAX_NUM_ENTITIES - 1); i > slot; --i)
                                m_entities[i] = m_entities[i - 1];
                            m_entities[slot] = pEntity;
                            if (iNoOfEntities < MAX_NUM_ENTITIES)
                                ++iNoOfEntities;
                        }""" + text[end:]


def _section(text, function, first, after):
    """Match only inside one native function, including after earlier transforms."""
    begin = text.index(function + "(")
    end = text.index("\n}", begin)
    start = text.index(first, begin, end)
    finish = text.index(after, start, end + 2)
    return text[:start], text[start:finish], text[finish:]


def _view(text, sa):
    before, body, after = _section(text, "CPed::CanSeeEntity",
                                   "    if (fViewAngle >" if sa else "\tif (neededAngle <", "\n}")
    if body.count("TWOPI") != 7:
        raise ValueError("Unrecognized field of view")
    if sa:
        before = before.replace("float fViewAngle, fHeadingAngle, AngleDiff;", "float fViewAngle;")
        return before + "    return RncPedInView(fViewAngle, m_fCurrentHeading, viewAngle) != 0;" + after
    return before + "\treturn RncPedInView(neededAngle, m_fRotationCur, threshold) != 0;" + after


def _sight(text, sa):
    if sa:
        before, body, after = _section(text, "CPed::OurPedCanSeeThisEntity",
                                       "    if (bForTargetingPurposes ||", "\n    {")
        limit = re.search(r"vec2DTargetEntity.Magnitude\(\) < ([\d.]+f)", body)
        if not limit or "(fDotProduct >= 0.0f)" not in body:
            raise ValueError("Unrecognized targeting override")
        return before + f"""    if (RncPedSight(fDotProduct, bForTargetingPurposes ? 0.0f : vec2DTargetEntity.Magnitude(),
                    {limit[1]}, bForTargetingPurposes))""" + after
    before, body, after = _section(text, "CPed::OurPedCanSeeThisOne",
                                   "\t// Check if target is behind ped", "\t// Check line of sight")
    limit = re.search(r"dist.Magnitude\(\) >= ([\d.]+f)", body)
    if not limit or "DotProduct2D(dist, CVector2D(GetForward())) < 0.0f" not in body:
        raise ValueError("Unrecognized visibility gate")
    return before + f"""\tconst float forwardDot = DotProduct2D(dist, CVector2D(GetForward()));
\tif (!RncPedSight(forwardDot, forwardDot < 0.0f ? 0.0f : dist.Magnitude(), {limit[1]}, false))
\t\treturn false;

""" + after


def _face(text, sa):
    before, body, after = _section(text, "CPed::TurnBody",
                                   "    if (fCurrentHeadingDegrees +" if sa else "\tif (currentRot -", "\n}")
    current, desired, dest, done = (("fCurrentHeadingDegrees", "fDesiredHeading", "m_fDesiredHeading", "rt")
                                     if sa else ("currentRot", "limitedLookDir", "m_fRotationDest", "turnDone"))
    tolerance = re.search(r"(?:Abs|ABS)\(\w+\) > ([\d.]+f)", body)
    response = re.search(rf"{current} -= \w+ \* ([\d.]+f);", body)
    if not tolerance or not response or f"{dest} = {desired};" not in body:
        raise ValueError("Unrecognized body turn")
    tail = body[body.index("    m_fCurrentHeading =" if sa else "\tm_fRotationCur ="):]
    return before + f"""    {done} = RncPedFace(&{current}, &{desired}, {tolerance[1]}, {response[1]}) != 0;
    {dest} = {desired};
""" + tail + after


def _target(text, sa):
    before, body, after = _section(text, "CPlayerPed::EvaluateNeighbouringTarget",
                                   "                if (bDirection)" if sa else "\t\t\tfloat closeness;",
                                   "\n            }" if sa else "\n\t\t}")
    penalties = re.findall(r"-\d+\.0f", body)
    if len(penalties) != 2 or penalties[0] != penalties[1]:
        raise ValueError("Unrecognized target rejection")
    if sa:
        before = before.replace("float fPedDistance, TestTargetValue;", "float fPedDistance;")
        return before + f"""                if (RncPedTargetSide(OrientationDiff, bDirection, false, {penalties[0]}, pOldTargetValue))
                    *ppOldTarget = pTarget;""" + after
    return before + f"""            if (RncPedTargetSide(angleBetweenUs, lookToLeft, true, {penalties[0]}, lastCloseness))
                *targetPtr = candidate;""" + after


def _wander(text, sa):
    before, body, after = _section(text, "CPathFind::FindNextNodeWandering",
                                   "                    DotProd =" if sa else "\t\tfloat dot =",
                                   "\n                }" if sa else "\n\t}")
    if sa:
        if "DotProd >= HighestDotProd" not in body or body.count("*pDirectionFound =") != 10:
            raise ValueError("Unrecognized path octants")
        before = before.replace("float DotProd, HighestDotProd;", "float HighestDotProd;")
        return before + """                    const int dir = RncPedWanderLink(DiffX, DiffY, DirX, DirY, &HighestDotProd);
                    if (dir >= 0)
                    {
                        *pResultNode = AdjNode;
                        *pDirectionFound = static_cast<UInt8>(dir);
                    }""" + after
    if "dot >= bestDot" not in body or body.count("*nextDir =") != 10:
        raise ValueError("Unrecognized path octants")
    return before + """        const int dir = RncPedWanderLink(nodeDir.x, nodeDir.y, vCurDir.x, vCurDir.y, &bestDot);
        if (dir >= 0) {
            *nextNode = &m_pathNodes[next];
            *nextDir = static_cast<uint8>(dir);
        }""" + after


def _walk(text, sa):
    if sa:
        function = "CTaskComplexWander::CreateNextSubTask"
        start = "            if (m_NextNode == lastNode)"
        last, following = "m_LastNode", "m_NextNode"
        flags = "m_NextNode == lastNode, ValidNodes(), m_bWanderSensibly, false"
    else:
        function = "CPed::WanderPath"
        start = "\tif (m_pLastPathNode == m_pNextPathNode)"
        last, following = "m_pLastPathNode", "m_pNextPathNode"
        flags = "m_pLastPathNode == m_pNextPathNode, true, true, m_pNextPathNode == previousLastNode"
    before, body, after = _section(text, function, start, "\n        }" if sa else "\n}")
    signal = f"ThePaths.TestForPedTrafficLight({last}, {following})"
    cross = f"ThePaths.TestCrossesRoad({last}, {following})"
    prefix = "m_bWanderSensibly && " if sa else ""
    if not all(name in body for name in (signal, cross)):
        raise ValueError("Unrecognized road crossing task")
    query = f"""    auto queryRoad = [&](int signal) -> int {{
        return signal ? {signal} : {cross};
    }};
    const int walkTask = RncPedWalkTask({flags},
        &queryRoad, [](void* state, int signal) -> int {{
            return (*static_cast<decltype(queryRoad)*>(state))(signal);
        }});
"""
    body = body.replace(prefix + signal, "walkTask == RNC_PED_SIGNAL").replace(prefix + cross, "walkTask == RNC_PED_CROSS")
    if sa:
        query = indent(query, " " * 8)
        body = body.replace("if (m_NextNode == lastNode)", "if (walkTask == RNC_PED_REVERSE)")
        body = body.replace("else if (!ValidNodes())", "else if (walkTask == RNC_PED_RETRY)")
    else:
        # A reversal after a crossing check must not replace the next node.
        body = body.replace("else if (m_pNextPathNode == previousLastNode)", "else if (walkTask == RNC_PED_REVERSE)")
    return before + query + body + after


def _arrival(text, sa):
    if not sa:
        start = "\tif (nextNode || seekPosDist >=" if "\tif (nextNode || seekPosDist >=" in text else "\tif (seekPosDist >="
        before, body, after = _section(text, "CPed::Seek", start, " {")
        if "seekPosDist >= distanceToCountItDone" not in body:
            raise ValueError("Unrecognized seek threshold")
        defer = "nextNode != nullptr" if "nextNode" in body else "false"
        return before + f"\tif (!RncPedArrived(seekPosDist, distanceToCountItDone, {defer}, true, false, false, false))" + after
    before, body, after = _section(text, "CTaskSimpleGoToPoint::ProcessPed",
                                   "        if (bInRange &&", "        if (m_bAborting)")
    if "d1 <= 0.0f" not in body or "(!m_bMustOverShootTarget || bHasOverShotTarget)" not in body:
        raise ValueError("Unrecognized go-to completion")
    before = before.replace("        const bool bInRange = fDistSqr < m_fTargetRadius * m_fTargetRadius;\n", "")
    return before + """        const bool heightOk = pPed->m_nPedFlags.bIgnoreHeightCheckOnGotoPointTask ||
                              dz < GOTO_TARGET_HEIGHT_TOLERANCE;
        bool projected = false;
        if (!m_bMustOverShootTarget && !(fDistSqr < m_fTargetRadius * m_fTargetRadius && heightOk))
        {
            CVector projDiff;
            projDiff.FromAdd(vPedPos, pPed->m_vecMoveSpeed * CTimer::GetTimeStep());
            projDiff.FromSubtract(vTarget, projDiff);
            projected = vDiff.x * projDiff.x + vDiff.y * projDiff.y <= 0.0f;
        }
        if (RncPedArrived(fDistSqr, m_fTargetRadius * m_fTargetRadius, m_bDontCompleteThisFrame,
                          heightOk, m_bMustOverShootTarget, bHasOverShotTarget, projected))
        {
            m_bSuccessful = true;
            QuitIK(pPed);
            return true;
        }
""" + after


def _blocker(text, sa):
    if sa:
        before, body, after = _section(text, "CPedPotentialCollisionScanner::ScanForPedPotentialCollisionEvents",
                                       "    for (i = 0; i < N;", "\n    // PC passes")
        if "if (f2 < fClosestPedDist2)" not in body or "sphere.IntersectEdge" not in body:
            raise ValueError("Unrecognized blocker search")
        probe = body[body.index("        CPed *pClosePed"):body.index("                    const float f2")]
        index = before.index("    int i;\n", before.index("CPedPotentialCollisionScanner::ScanForPedPotentialCollisionEvents("))
        before = before[:index] + before[index + len("    int i;\n"):]
        return before + """    auto probe = [&](int i, float* distance) -> int {
""" + probe + """                    *distance = vDiff.MagnitudeSqr();
                    return 1;
                }
            }
        }
        return 0;
    };
    const int blocker = RncPedBlocker(N, &fClosestPedDist2, false, &probe,
        [](void* state, int i, float* distance) -> int {
            return (*static_cast<decltype(probe)*>(state))(i, distance);
        });
    if (blocker >= 0)
        pClosestBlockingPed = static_cast<CPed*>(ppEntities[blocker]);
""" + after
    before, body, after = _section(text, "CPed::Avoid", "\t\t\t\t\tif (distToPed.Magnitude()", " && OurPedCanSeeThisOne")
    limit = re.fullmatch(r"\s*if \(distToPed.Magnitude\(\) <= ([\d.]+f)", body)
    if not limit:
        raise ValueError("Unrecognized projected avoidance radius")
    return before + f"""                    float limit = {limit[1]};
                    if (RncPedBlocker(1, &limit, true, &distToPed,
                            [](void* state, int, float* distance) -> int {{
                                *distance = static_cast<CVector2D*>(state)->Magnitude();
                                return 1;
                            }}) >= 0""" + after


def _escape(text, sa):
    if not sa:
        before, body, after = _section(text, "CPed::Flee", "\tif (CTimer::GetTimeInMilliseconds() > m_fleeTimer",
                                       "\t\tif (mayFinishFleeing)")
        if "mayFinishFleeing = false" not in body:
            raise ValueError("Unrecognized flee timer")
        unsafe = body[body.index("(CVector2D"):body.index(")\n\t\t\t\tmayFinishFleeing")]
        return before + f"""    const bool expired = CTimer::GetTimeInMilliseconds() > m_fleeTimer && m_fleeTimer;
    const bool unsafe = expired && m_nPedState == PED_FLEE_ENTITY && {unsafe};
    const int escape = RncPedEscape(false, expired, unsafe, false);
    if (escape != RNC_PED_CONTINUE) {{
""" + after.replace("if (mayFinishFleeing)", "if (escape == RNC_PED_FINISH)", 1)
    before, body, after = _section(text, "CTaskComplexSmartFleePoint::ControlSubTask",
                                   "        if (m_bNewFleePoint)", "        if (m_iMoveState == PEDMOVE_RUN")
    if body.count("vDiff.MagnitudeSqr() > m_fSafeDistance * m_fSafeDistance") != 2:
        raise ValueError("Unrecognized safe-distance tests")
    replan = body[body.index("        {\n"):body.index("        else if (m_timer.IsSet()")]
    return before + """        const bool expired = !m_bNewFleePoint && m_timer.IsSet() && m_timer.IsOutOfTime();
        bool clearedBoth = false;
        if (!m_bNewFleePoint && !expired)
        {
            CVector vDiff;
            vDiff.FromSubtract(m_vFleePos, pPed->GetPosition());
            if (vDiff.MagnitudeSqr() > m_fSafeDistance * m_fSafeDistance)
            {
                vDiff.FromSubtract(m_vStartPos, pPed->GetPosition());
                clearedBoth = vDiff.MagnitudeSqr() > m_fSafeDistance * m_fSafeDistance;
            }
        }
        const int escape = RncPedEscape(m_bNewFleePoint, expired, false, clearedBoth);
        if (escape == RNC_PED_REPLAN)
""" + replan + """        else if (escape == RNC_PED_FINISH)
            pReturnTask = CreateSubTask(CTaskTypes::TASK_SIMPLE_STAND_STILL, pPed);
""" + after


def _threat(text, _sa):
    before, body, after = _section(text, "CPed::ScanForThreats", "\t\tbool weSawOurEnemy = false;",
                                   "\n\t\t}\n")
    # Keep search cadence, mission exclusions, faction flags, line-of-sight
    # flags and native driver arbitration. The original unported branch in
    # older sources is separately guarded by its own preprocessor condition.
    initial = re.search(r"float closestEnemyDist = ([\d.]+f);", body)
    visible = re.search(r"if \((OurPedCanSeeThisOne\(m_nearPeds\[i\].*?\))\) \{", body)
    ray = re.search(r"if \(!(CWorld::ProcessLineOfSight\(ourPos, nearPed->GetPosition\(\).*?\))\) \{", body, re.S)
    if not initial or not visible or not ray or body.count("pedToFearFrom =") != 4:
        raise ValueError("Unrecognized threat priorities")
    checks = body[body.index("\t\tif ((CTimer"):body.index("\t\t\t\t\t\tif (OurPedCanSeeThisOne")]
    return before + f"""        RncPedThreats threats = {{closestPedDist, {initial[1]}, 0, 0}};
""" + checks + f"""                        CPed* nearPed = m_nearPeds[i];
                        const bool visible = {visible[1]};
                        const bool attacking = nearPed->m_nPedState == PED_ATTACK;
                        if (!visible) {{
                            if (threats.confirmed || !attacking)
                                continue;
                            CColPoint foundCol;
                            CEntity* foundEnt;
                            if ({ray[1]})
                                continue;
                        }}
                        const bool direct = attacking && nearPed->m_pedInObjective == this;
                        const bool ranged = !visible && !direct && !nearPed->GetWeapon()->IsTypeMelee();
                        if (RncPedThreat(&threats, (nearPed->GetPosition() - ourPos).MagnitudeSqr2D(),
                                         visible, attacking, direct, ranged))
                            pedToFearFrom = nearPed;
                    }}
                }}
            }}
            closestPedDist = threats.nearest;""" + after


def _react(text, _sa):
    before, body, after = _section(text, "CPedAcquaintanceScanner::ScanAcquaintanceTypes",
                                   "    int iAcquaintanceScanType =", "\n}")
    if "iAcquaintanceScanType != iAddedType" not in body or "fLightLevel != 0.0f" not in body:
        raise ValueError("Unrecognized acquaintance priorities")
    checks = body[body.index("            bool bIsAcquaintance"):body.index("            if (bIsAcquaintance &&")]
    action = body[body.index("                pAcquaintancePed ="):body.index("\n            }\n        }\n        iAcquaintanceScanType--;")]
    for result in ("iAcquaintanceScanTypeExclusive", "iAcquaintancePedScanType"):
        if action.count(f"return {result};") != 1:
            raise ValueError("Unrecognized response result")
        # A successful rank zero must still terminate the search.
        action = action.replace(f"return {result};", "return 1;")
    action = indent(dedent(action), " " * 12)
    return before + """    auto attempt = [&](int iAcquaintanceScanType) -> int {
""" + checks + """            if (!bIsAcquaintance)
                return 0;
""" + action + """
            return 0;
    };
    return RncPedReact(ACQUAINTANCE_TYPE_PED_HATE, iAddedType, iAcquaintanceScanTypeExclusive,
        fLightLevel, &attempt, [](void* state, int rank) -> int {
            return (*static_cast<decltype(attempt)*>(state))(rank);
        });""" + after


def patch(key: str, root: Path) -> None:
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(key)
    sa = key == "sa"
    folder = root / "src" / ("Game" if sa else "")
    bindings = {
        "Peds/Ped.cpp": (_sort, _face, _view, _sight, _accelerated),
        "Peds/PedIntelligence.cpp": (_scanner, _blocker, _react),
        "Peds/PlayerPed.cpp": (_target,),
        "Task/TaskGoTo.cpp": (_arrival, _walk, pedtasks.walking),
        "Task/TaskFlee.cpp": (_escape, pedtasks.fleeing),
        "Task/TaskSeekEntity.cpp": (pedtasks.formation,),
        "Task/TaskCar.cpp": (pedtasks.vehicle_tasks,),
        "Task/TaskCarUtils.cpp": (pedtasks.vehicle_doors,),
        "Control/pathfind.cpp": (_wander,),
    } if sa else {
        "peds/Ped.cpp": (_sort, _face, _sight, _classic, _arrival, _walk, _blocker, _escape, _threat),
        "peds/PedAI.cpp": (_view, pedtasks.classic_tasks),
        "peds/PlayerPed.cpp": (_target,),
        "control/PathFind.cpp": (_wander,),
    }
    changes = {}
    for name, transforms in bindings.items():
        path = folder / name
        raw = path.read_bytes()
        text = raw.decode("latin1").replace("\r\n", "\n")
        if _HEADER in text:
            continue
        for transform in transforms:
            text = transform(text, sa)
        start = text.index("#include")
        text = text[:start] + _HEADER + "\n" + text[start:]
        changes[path] = text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
