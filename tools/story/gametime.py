"""Route the clocks and sky interpolation in a disposable chapter source tree."""
from pathlib import Path
import re
import textwrap


def _once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Expected one game-time anchor: {old}")
    return text.replace(old, new)


def _body(text, name):
    hits = re.findall(r"CClock::" + name + r"\([^\n]*\)\n\{\n(.*?)^\}", text, re.M | re.S)
    if len(hits) != 1:
        raise ValueError(f"Expected one CClock::{name} body")
    return hits[0]


def _clock(text, sa):
    old = _body(text, "Update")
    if sa:
        # Keep calendar policy and the stats callback in the owning chapter.
        calendar = re.search(r"^ +ms_nGameClockDays\+\+;.*?^ {20}\}\n", old, re.M | re.S)
        if not calendar or "daysInMonth" not in calendar[0] or "CurrentDay" not in calendar[0]:
            raise ValueError("Missing calendar update")
        rollover = textwrap.dedent(calendar[0])
        inputs = """    uint32_t flags = RNC_TIME_SIGNED;
    const uint32_t quick = 0;
    if (CCheat::IsCheatActive(CCheat::FASTWEATHER_CHEAT)) {
        flags |= RNC_TIME_FAST;
        if (CTimer::IsNewStep(CLOCK_TIME_LAPSE_FRAME_MS)) flags |= RNC_TIME_FAST_STEP;
    }
    if (CCheat::IsCheatActive(CCheat::MIDNIGHT_CHEAT) || CCheat::IsCheatActive(CCheat::DUSK_CHEAT))
        flags |= RNC_TIME_HOLD;
"""
    else:
        manual = re.search(r"(?:ms_nGameClockMinutes \+= |GetRightShoulder1\(\) \? )(\d+)", old)
        if not manual or "gbFastTime" not in old or "CStats::DaysPassed++" not in old:
            raise ValueError("Missing classic clock controls")
        inputs = f"""    uint32_t flags = RNC_TIME_FAST_STEP;
    const uint32_t quick = CPad::GetPad(1)->GetRightShoulder1() ? {manual[1]}u : 0u;
    if (gbFastTime) flags |= RNC_TIME_FAST;
"""
        if "gbFreezeTime" in old:
            inputs += """#ifndef MASTER
    if (gbFreezeTime) flags |= RNC_TIME_FROZEN;
#endif
"""
        rollover = "CStats::DaysPassed++;\n"
        text = text.replace('#include "sim/Simulation.h"\n', '')
    step = inputs + """    RncGameTimeState state;
    state.tick = ms_nLastClockTick;
    state.hours = ms_nGameClockHours;
    state.minutes = ms_nGameClockMinutes;
    state.seconds = ms_nGameClockSeconds;
    const uint32_t newDay = RncGameTimeAdvance(&state, CTimer::GetTimeInMilliseconds(),
                                               ms_nMillisecondsPerGameMinute, quick, flags);
    ms_nLastClockTick = state.tick;
    ms_nGameClockHours = state.hours;
    ms_nGameClockMinutes = state.minutes;
    if (newDay) {
""" + textwrap.indent(rollover, "        ") + """    }
    ms_nGameClockSeconds = state.seconds;
"""
    text = _once(text, old, step)
    target = "nHours, nMinutes" if sa else "h, m"
    limits = "nStartHour, nEndHour" if sa else "h1, h2"
    text = _once(text, _body(text, "GetGameClockMinutesUntil"),
                 f"    return RncGameTimeMinutesUntil(ms_nGameClockHours, ms_nGameClockMinutes, {target});\n")
    return _once(text, _body(text, "GetIsTimeInRange"),
                 f"    return RncGameTimeInRange(ms_nGameClockHours, {limits}) != 0;\n")


_SMOOTH = "(CClock::GetMinutes() + CClock::GetSeconds()/60.0f)/60.0f"
_PHASE = "RncGameTimePhase(CClock::GetMinutes(), CClock::GetSeconds())"


def _weather(text, key):
    if key == "sa":
        return _once(text, "(CClock::GetGameClockMinutes() + CClock::GetGameClockSeconds() / 60.0f) / 60.0f",
                     "RncGameTimePhase(CClock::GetGameClockMinutes(), CClock::GetGameClockSeconds())")
    if key == "iii":
        return _once(text, "CClock::GetMinutes() * 1.0f / 60", "RncGameTimePhase(CClock::GetMinutes(), 0)")
    return _once(text, _SMOOTH, _PHASE)


def _cycle(text, key):
    if key == "sa":
        # Preserve irregular sample positions and two-pass colour rounding.
        text = _once(text, "    TimeInt = 1.0f - TimeInt2;\n\n    WInt = CWeather::InterpolationValue;",
                     """    RncGameTimeWeights weights;
    RncGameTimeBlend(TimeInt2, CWeather::InterpolationValue, &weights);
    TimeInt = weights.first;
    WInt = weights.next;""")
        return _once(text, "WInt2 = 1.0f - WInt;", "WInt2 = weights.previous;")
    text = _once(text, _SMOOTH, _PHASE)
    if key == "iii":
        text = _once(text, "CClock::GetMinutes()/60.0f", "RncGameTimePhase(CClock::GetMinutes(), 0)")
    prefix = "float c" if key == "iii" else "interp_c"
    coeffs = [
        "(1.0f-timeInterp) * (1.0f-CWeather::InterpolationValue)",
        "timeInterp * (1.0f-CWeather::InterpolationValue)",
        "(1.0f-timeInterp) * CWeather::InterpolationValue",
        "timeInterp * CWeather::InterpolationValue",
    ]
    old = "\n".join(f"\t{prefix}{i} = {expr};" for i, expr in enumerate(coeffs))
    new = "\tRncGameTimeWeights weights;\n\tRncGameTimeBlend(timeInterp, CWeather::InterpolationValue, &weights);\n"
    return _once(text, old, new + "\n".join(f"\t{prefix}{i} = weights.joint[{i}];" for i in range(4)))


def patch(key, root):
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported chapter {key}")
    src = Path(root) / "src"
    sa = key == "sa"
    core = src / "Game/Core" if sa else src / "core"
    changes = {}
    for file, edit in (
        (core / "Clock.cpp", lambda text: _clock(text, sa)),
        (src / ("Game/Renderer/weather.cpp" if sa else "renderer/Weather.cpp"), lambda text: _weather(text, key)),
        (core / "TimeCycle.cpp" if sa else src / "renderer/Timecycle.cpp", lambda text: _cycle(text, key)),
    ):
        # Keep original encodings and line endings, including non-UTF8 comments.
        raw = file.read_bytes()
        bom = b"\xef\xbb\xbf" if raw.startswith(b"\xef\xbb\xbf") else b""
        text = raw[len(bom):].decode("latin1")
        newline = "\r\n" if "\r\n" in text else "\n"
        result = '#include "GameTime.h"\n' + edit(text.replace("\r\n", "\n"))
        changes[file] = bom + result.replace("\n", newline).encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
