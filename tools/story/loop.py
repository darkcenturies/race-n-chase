"""Extract service bindings from disposable native sources for a single tick loop.

Only the Windows targets are linked. The original source supplies the native
calls, data layout and any extra work between phases. No game code is written
to the installed data. Fail on missing anchors rather than link a second loop.
"""
from pathlib import Path
import re


def frame(text):
    start = text.index("CClock::Update();", text.index("void CGame::Process("))
    end = text.index("\n}", start)
    # Remove port-specific debug markers from the extracted Windows body.
    source = re.sub(r'(?m)^[ \t]*PS3_GAME_STEP\(.*?;\s*$', '', text[start:end])
    services = []
    budget = next((name for name in ("millisecondTimer", "processTime")
                   if re.search(r"(?m)^\s*if \(" + name, source)), None)

    def bind(name, body, result="void", timed=False):
        arg = "void* state" if timed else ""
        if timed and budget:
            body = "uint32& " + budget + " = *static_cast<uint32*>(state);\n" + body
        services.append((name, f"static {result} {name}({arg}) {{\n{body.strip()}\n}}"))

    def take(marker):
        nonlocal source
        at = source.index(marker)
        segment, source = source[:at], source[at:]
        return segment

    bind("advanceClock", take("CWeather::Update();"))
    bind("weather", take("PUSH_MEMID(MEMID_SCRIPT);" if "PUSH_MEMID(MEMID_SCRIPT);" in source
                         else "CTheScripts::Process();"))
    scripts = take("CCollision::Update();")
    if scripts.count("CTheScripts::Process();") != 1:
        raise ValueError("Unexpected script phase")
    bind("scripts", scripts.replace("return;", "return 0;") + "\nreturn 1;", "int")
    bind("collision", take("CTrain::UpdateTrains();"))
    bind("trains", take("CHeli::UpdateHelis();"))
    bind("airTraffic", take("CDarkel::Update();"))
    bind("events", take("CSkidmarks::Update();"))
    bind("effects", take("gFireManager.Update();"))
    fire = "gFireManager.Update();"
    bind("fire", fire)
    source = source[len(fire):]
    bind("population", take("CWeapon::UpdateWeapons();"), timed=True)
    bind("weapons", take("if (!CCutsceneMgr::"))
    gates = take("CClouds::Update();")
    match = re.fullmatch(r'if \(!(CCutsceneMgr::\w+\(\))\)\s*CTheCarGenerators::Process\(\);'
                         r'\s*if \((.*?)\)\s*CCranes::UpdateCranes\(\);\s*', gates)
    if not match:
        raise ValueError("Unrecognized cutscene or replay gate")
    cutscene, allowed = match.groups()
    bind("inCutscene", f"return {cutscene};", "int")
    bind("parkedCars", "CTheCarGenerators::Process();")
    bind("inReplay", f"return !({allowed});", "int")
    bind("cranes", "CCranes::UpdateCranes();")
    bind("clouds", take("CWaterCannons::Update();"))
    bind("waterCannons", take("CUserDisplay::Process();"))
    bind("hud", take("CReplay::Update();"))
    bind("replay", take("PUSH_MEMID(MEMID_WORLD);" if "PUSH_MEMID(MEMID_WORLD);" in source
                        else "CWorld::Process();"))
    world = take("g_LoadMonitor.EndFrame();" if "g_LoadMonitor.EndFrame();" in source
                 else "gAccidentManager.Update();")
    if world.count("CWorld::Process();") != 1:
        raise ValueError("Unexpected world phase")
    bind("world", world)
    bind("afterWorld", take("CTimeCycle::Update();"))
    bind("timeAndCamera", take("CCullZones::Update();"))
    gate = f"if ({allowed})"
    bind("cullZones", take(gate))
    source = source[len(gate):].lstrip()
    if source.startswith("{"):
        bind("gameLogic", take("}") + "}")
        source = source[1:]
    else:
        bind("gameLogic", take("CBridge::Update();"))
    bind("bridge", take("CCoronas::DoSunAndMoon();"))
    bind("sunAndMoon", take("CCoronas::Update();"))
    bind("coronas", take("CShadows::"))
    bind("shadows", take(gate))
    source = source[len(gate):].lstrip()
    traffic = take("}") + "}"
    if not traffic.startswith("{") or traffic.count("CCarCtrl::RemoveDistantCars();") != 1:
        raise ValueError("Traffic block changed")
    bind("traffic", traffic, timed=True)
    table = "struct FrameBindings {\n" + "\n".join(fn for _, fn in services) + "\n};\n"
    table += "static const RncFrameOps ops = {\n"
    table += ",\n".join("    FrameBindings::" + name for name, _ in services) + "\n};\n"
    table += "if (!RncSimulate(&ops, " + ("&" + budget if budget else "0") + ")) return;\n"
    return text[:start] + table + source[1:] + text[end:]


def threads(text):
    start = text.index("void CTheScripts::Process()")
    end = text.index("\n}", start)
    part = text[start:end]
    if "while (pCurrent && !bBreakOutDueToSingleStep)" in part:
        current, time, typ = "pCurrent", "TimeStep", "UInt32"
        stop, link, active = "0", "pNext", "self->bActive"
        step = """self->Locals[SCRIPT_TIMERA] += elapsed;
            self->Locals[SCRIPT_TIMERB] += elapsed;"""
        part = part.replace("*pCurrent, *pNextOne;", "*pCurrent;")
        begin = part.index("\n    while (pCurrent && !bBreakOutDueToSingleStep)") + 5
        finish = part.index("CLoadingScreen::NewChunkLoaded();", begin)
    else:
        current, time, typ = "script", "timeStep", "float"
        begin = part.index("while (script != nil){", part.index("script = pActiveScripts;"))
        finish = part.index("\n\t}", begin) + 3
        stop, link = "0", "GetNext()"
        active = "self->m_bIsActive" if "!script->m_bIsActive" in part[begin:finish] else "1"
        step = "self->UpdateTimers(elapsed);"
    if part[begin:finish].count("->Process();") != 1 or "ScriptsUpdated" not in part[begin:finish]:
        raise ValueError("Unexpected VM scheduler")
    common = f"""struct ScriptBindings {{
        static int stopped() {{ return {stop}; }}
        static void* next(void* node) {{ return static_cast<CRunningScript*>(node)->{link}; }}
        static void step(void* node, void* dt) {{
            CRunningScript* self = static_cast<CRunningScript*>(node);
            const {typ} elapsed = *static_cast<{typ}*>(dt);
            ++ScriptsUpdated;
            {step}
            self->Process();
        }}
        static int active(void* node) {{
            CRunningScript* self = static_cast<CRunningScript*>(node);
            (void)self;
            return {active};
        }}
    }};
    static const RncScriptOps ops = {{ ScriptBindings::stopped, ScriptBindings::next,
                                      ScriptBindings::step, ScriptBindings::active }};
    RncRunScripts(&ops, {current}, &{time});
    """
    if current == "pCurrent":
        common = common.replace("RncRunScripts(&ops,", "if (!bBreakOutDueToSingleStep) RncRunScripts(&ops,")
    text = text[:start] + part[:begin] + common + part[finish:] + text[end:]
    start = text.index("CRunningScript::Process()")
    finish = text.index("\n}", start)
    body = text[start:finish]
    condition = "ActivateTime == 0 || CTimer::HasReached(ActivateTime)" if current == "pCurrent" else "CTimer::GetTimeInMilliseconds() >= m_nWakeTime"
    wake = "ActivateTime" if current == "pCurrent" else "m_nWakeTime"
    if body.count(condition) != 1:
        raise ValueError("Script wake condition changed")
    body = body.replace(condition, "RncScriptReady(CTimer::GetTimeInMilliseconds(), " + wake + ")")
    body, hits = re.subn(r"while \(!ProcessOneCommand\(\)\)\s*;", """struct CommandBinding {
            static int step(void* node) {
                return static_cast<CRunningScript*>(node)->ProcessOneCommand() != 0;
            }
        };
        RncRunUntilYield(this, CommandBinding::step);""", body)
    if hits != 1:
        raise ValueError("Command loop changed")
    return text[:start] + body + text[finish:]


def wheels(text):
    start = text.index("{", text.index("CVehicle::ProcessWheelRotation(")) + 1
    end = text.index("\n}", start)
    body = text[start:end]
    if "WS_LOCKED" in body:
        spin, lock = "WheelState == WS_SPINNING", "WheelState == WS_LOCKED"
        params = "DotProduct(WheelSpeed, vecForward), fRadius, 1.0f"
    elif "WHEEL_STATE_FIXED" in body:
        spin, lock = "state == WHEEL_STATE_SPINNING", "state == WHEEL_STATE_FIXED"
        params = "DotProduct(fwd, speed), radius, CTimer::GetTimeStep()"
    else:
        raise ValueError("Unknown wheel integration")
    return text[:start] + f"""
    const bool spin = {spin};
    const bool locked = {lock};
    return RncWheelStep(spin, locked, spin || locked ? 0.0f : {params});""" + text[end:]


def patch(key, root: Path):
    for name, transform in (("Game.cpp", frame), ("Script.cpp", threads), ("Vehicle.cpp", wheels)):
        path, = (root / "src").rglob(name)
        original = path.read_bytes()
        source = original.decode("latin1").replace("\r\n", "\n")
        if '#include "SimulationLoop.h"' in source:
            continue
        result = '#include "SimulationLoop.h"\n' + transform(source)
        if b'\r\n' in original:
            result = result.replace('\n','\r\n')
        path.write_bytes(result.encode("latin1"))
