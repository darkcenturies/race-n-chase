"""Connect the classic script interpreters in extracted build trees to Chapters.

RncStorySize(-1) and RncStorySize(-2) return the validated main and maximum
mission sizes in host byte order. RncStoryRead(-1) omits any file prefix.
Nonnegative indices are individual overlays, never absolute file offsets.
"""
from pathlib import Path


_MARKER = "// Chapters: mounted mission source"
_EVENTS = 'extern "C" void RncStoryEvent(const char* type, int value);'
_READ = '''#include <stdlib.h>
extern "C" int RncStoryRead(int index, void* dest, unsigned capacity);
extern "C" unsigned RncStorySize(int index);
'''
_FAIL = '''static void RncStoryFailure(int index)
{
	RncStoryEvent("script_error", index);
	exit(EXIT_FAILURE);
}
'''


def _once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise ValueError(f"Unexpected script source: expected one {old!r}")
    return text.replace(old, new)


def _between(text: str, first: str, after: str, new: str) -> str:
    start = text.index(first)
    end = text.index(after, start + len(first))
    return text[:start] + new + text[end:]


def _init(text: str, stories: bool) -> str:
    # Preserve the debug frontend's ScriptToLoad field. The disconnected
    # alternate SCM opener must not provide a second route around the mount.
    text = _between(text, "int CTheScripts::OpenScript()", "#endif", "")
    begin = "#ifdef USE_DEBUG_SCRIPT_LOADER\n\t// glfwGetKey"
    if stories:
        # Keep the original small-heap allocator and endian conversion of
        # globals. The two file-prefix words are already decoded by Missions.
        text = _between(text, begin, "\tif (!cSmallHeap::msInstance.IsLocked())", """\
	MainScriptSize = RncStorySize(-1);
	const unsigned nLargestMissionSize = RncStorySize(-2);
	if (!MainScriptSize || !nLargestMissionSize || MainScriptSize > 0x7fffffffu ||
	    nLargestMissionSize > 0x7fffffffu - MainScriptSize)
		RncStoryFailure(-1);
""")
        text = _once(text, "\tmemset(ScriptSpace, 0, MainScriptSize + nLargestMissionSize);",
                     "\tif (!ScriptSpace) RncStoryFailure(-1);\n"
                     "\tmemset(ScriptSpace, 0, MainScriptSize + nLargestMissionSize);")
        text = _once(text, "\tCFileMgr::Read(mainf, (char*)ScriptSpace, MainScriptSize);",
                     "\tif (RncStoryRead(-1, ScriptSpace, MainScriptSize) != (int)MainScriptSize)\n"
                     "\t\tRncStoryFailure(-1);")
        text = _once(text, "\tgScriptsFile = mainf;\n", "")
    else:
        text = _between(text, begin, '\tCFileMgr::SetDir("");', """\
	const unsigned rncMain = RncStorySize(-1);
	if (!rncMain || rncMain > SIZE_MAIN_SCRIPT || RncStorySize(-2) > SIZE_MISSION_SCRIPT ||
	    RncStoryRead(-1, ScriptSpace, SIZE_MAIN_SCRIPT) != (int)rncMain)
		RncStoryFailure(-1);
""")
    marker = "\t\tCPlayerPed::ReactivatePlayerPed(index);"
    return _once(text, marker, marker + '\n\t\tRncStoryEvent("player_created", index);')


def _overlay(text: str, stories: bool, debug: bool) -> str:
    index = "mission" if debug else ("GET_INTEGER_PARAM(0)" if stories else "ScriptParams[0]")
    base = "CTheScripts::MainScriptSize" if stories else "SIZE_MAIN_SCRIPT"
    capacity = "CTheScripts::LargestMissionScriptSize" if stories else "SIZE_MISSION_SCRIPT"
    indent = "\t" if debug else "\t\t"
    # The last overlay has no following offset. Use the same validated size
    # as the loader, and never index MultiScriptArray[mission + 1].
    code = f"""const int rncMission = {index};
const unsigned rncSize = rncMission >= 0 && rncMission < CTheScripts::NumberOfMissionScripts
	? RncStorySize(rncMission) : 0;
if (!rncSize || rncSize > {capacity} ||
    RncStoryRead(rncMission, &CTheScripts::ScriptSpace[{base}], {capacity}) != (int)rncSize)
	RncStoryFailure(rncMission);
"""
    text = _between(text, indent + "int offset = CTheScripts::MultiScriptArray[",
                    indent + "CRunningScript* pMissionScript = CTheScripts::StartNewScript(",
                    "".join(indent + line for line in code.splitlines(True)))
    if stories and debug:
        text = _once(text, 'mission, offset, size);',
                     'mission, CTheScripts::MultiScriptArray[mission] + 8, (int)rncSize);')
    marker = indent + "CTheScripts::bAlreadyRunningAMissionScript = true;"
    return _once(text, marker, marker + '\n' + indent + 'RncStoryEvent("mission_started", rncMission);')


def _directory(text: str, stories: bool) -> str:
    marker = "\tNumberOfExclusiveMissionScripts = Read2BytesFromScript(&ip);"
    text = _once(text, marker, marker + """
	if (NumberOfMissionScripts > MAX_NUM_MISSION_SCRIPTS ||
	    MainScriptSize != RncStorySize(-1) || LargestMissionScriptSize != RncStorySize(-2))
		RncStoryFailure(-1);""")
    if not stories:
        return text
    # Save recovery validates world-door creation opcodes against the original
    # bytes after their overlay has been evicted. Never disturb the live VM.
    text = _once(text, "from the unchanged SCM file once", "from the mounted script once")
    return _between(text, '\t\tint32 file = CFileMgr::OpenFile("DATA/main.scm", "rb");',
                    "\t\tchecked = true;", """\
		const unsigned span = 24;
		uint8* overlay = (uint8*)malloc(LargestMissionScriptSize);
		if (!overlay) return;
		int cached = -1;
		for (uint32 i = 0; i < ARRAY_SIZE(bindings); ++i) {
			const uint32 ip = bindings[i].createIp;
			for (int index = NumberOfMissionScripts - 1; index >= 0; --index) {
				const uint32 start = MultiScriptArray[index];
				if (start > ip) continue;
				const unsigned size = RncStorySize(index);
				if (size < span || size > LargestMissionScriptSize || ip - start > size - span)
					break;
				if (cached != index) {
					if (RncStoryRead(index, overlay, LargestMissionScriptSize) != (int)size)
						RncStoryFailure(index);
					cached = index;
				}
				matches[i] = MatchesWorldDoorBinding(bindings[i], overlay + (ip - start));
				break;
			}
		}
		free(overlay);
""")


def _transform(name: str, text: str, stories: bool) -> str:
    if _MARKER in text:
        return text
    declarations = _EVENTS + "\n"
    if name == "Script2.cpp":
        text = _once(text, "\t\t\tpPlayer->MakePlayerSafe(false);", """\
			const bool wasDisabled = CPad::GetPad(0)->ArePlayerControlsDisabled();
			pPlayer->MakePlayerSafe(false);
			if (wasDisabled && pPlayer->m_pPed && !CPad::GetPad(0)->ArePlayerControlsDisabled())
				RncStoryEvent("player_control", (int)(pPlayer - CWorld::Players));""")
    elif name == "Script3.cpp":
        text = _once(text, "\t\t++CStats::MissionsPassed;",
                     '\t\t++CStats::MissionsPassed;\n\t\tRncStoryEvent("mission_passed", CStats::MissionsPassed);')
    elif name == "Ped.cpp":
        marker = "\tped->AddInCarAnims(veh, veh->pDriver == ped);"
        text = _once(text, marker, marker + """
	if (veh->pDriver == ped && ped == FindPlayerPed() && ped->bInVehicle &&
	    !CPad::GetPad(0)->ArePlayerControlsDisabled())
		RncStoryEvent("driver_entered", veh->GetModelIndex());""")
    else:
        declarations += _READ + _FAIL
        if name == "Script.cpp":
            text = _init(text, stories)
        elif name == "Script5.cpp":
            text = _directory(text, stories)
        else:
            text = _overlay(text, stories, name == "ScriptDebug.cpp")
    include = '#include "common.h"\n'
    return _once(text, include, include + _MARKER + "\n" + declarations)


def patch(root: Path) -> None:
    """Patch one disposable upstream checkout, validating all anchors before writing."""
    control = root / "src" / "control"
    paths = [control / f"Script{suffix}.cpp" for suffix in ("", "2", "3", "5", "6", "Debug")]
    ped = root / "src" / "peds" / "Ped.cpp"
    if ped.is_file():
        paths.append(ped)
    source = {path: path.read_bytes() for path in paths}
    stories = b"bool CTheScripts::Init(bool loaddata)" in source[paths[0]]
    if not stories and b"void CTheScripts::Init()" not in source[paths[0]]:
        raise ValueError("Unsupported script interpreter")
    changes = {}
    for path, data in source.items():
        # Preserve non-UTF8 comments and upstream line endings.
        old = data.decode("latin1").replace("\r\n", "\n")
        new = _transform(path.name, old, stories)
        if new != old:
            changes[path] = new.replace("\n", "\r\n" if b"\r\n" in data else "\n").encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
