"""Keep per-opcode diagnostics off the normal script path in release builds."""
from pathlib import Path


_CALLS = ("LogAfterScriptInitializing()", "LogBeforeScriptProcessing()",
          "LogAfterScriptProcessing()", "LogOnStartProcessing()",
          "LogBeforeProcessingCommand(command)", "LogAfterProcessingCommand(command)")

_GUARD = """#include <stdlib.h>
static inline bool RncScriptLogging()
{
    static const bool enabled = []() {
        const char* setting = getenv("RNC_SCRIPT_LOG");
        return setting && setting[0] == '1' && setting[1] == 0;
    }();
    return enabled;
}
"""


def adapt(text: str) -> str:
    if "static inline bool RncScriptLogging()" in text:
        return text
    for call in _CALLS:
        if text.count(call + ";") != 1:
            raise ValueError(f"Unexpected script logging call {call}")
        text = text.replace(call + ";", "if (RncScriptLogging()) " + call + ";")
    mark = "#elif defined USE_BASIC_SCRIPT_DEBUG_OUTPUT"
    if text.count(mark) != 1:
        raise ValueError("Unexpected mission diagnostics")
    start = text.index(mark)
    end = text.index("#endif", start)
    body = text[start:end]
    if body.count("if (m_bMissionFlag)") != 1 or "DebugAddText" not in body:
        raise ValueError("Unknown mission diagnostic body")
    return _GUARD + text[:start] + body.replace("if (m_bMissionFlag)",
        "if (m_bMissionFlag && RncScriptLogging())") + text[end:]


def patch(key: str, root: Path) -> None:
    script = root / "src/control/Script.cpp"
    if not script.exists():
        return  # The hosted VM uses a different diagnostic mechanism.
    data = script.read_bytes()
    out = adapt(data.decode("latin1").replace("\r\n", "\n"))
    if b"\r\n" in data:
        out = out.replace("\n", "\r\n")
    script.write_bytes(out.encode("latin1"))
