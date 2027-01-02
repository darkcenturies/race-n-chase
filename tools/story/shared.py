"""Build the common simulation object set and the native service bindings."""
from pathlib import Path
import re
import shutil
import subprocess

import display
import liveinput
import particles
import shadowslots
import contactcore
import pedcore
import occlusioncore
import sectorcore
import scenecore
import routecore
import vehiclecore
import rendercore
import streamingcore
import modcore
import gametime
import loop
import motion
import visibility
import campaigncore
import moderncpu
import fixedplay
import scriptlogging
import scripts_classic
import scripts_sa

core = Path(__file__).resolve().parents[2] / "src/chapters/core"
systems = ("SimulationLoop", "GameTime", "Motion", "Visibility", "RenderCore", "StreamingCore", "RouteCore", "VehicleCore",
           "ContactCore", "PedCore", "OcclusionCore", "SceneCore", "ModernCpu",
           "Display", "RawMouse", "ParticleReplay", "VulkanCommands", "ModCore", "../../unified/mods/Profile", "../../unified/mods/PluginHost")


def prepare(key, source, scratch):
    # Every transform works on pristine copies, never the source installation.
    pairs = []
    for path in (source / "src").rglob("*.cpp"):
        dest = scratch / path.relative_to(source)
        dest.parent.mkdir(exist_ok=True, parents=True)
        if not dest.is_file() or dest.read_bytes() != path.read_bytes():
            shutil.copyfile(path, dest)
        pairs.append((path, dest))
    if key != "iii":
        (scripts_sa if key == "sa" else scripts_classic).patch(scratch)
    for system in (loop, gametime, visibility, rendercore, streamingcore, modcore, routecore, vehiclecore,
                   contactcore, pedcore, occlusioncore, scenecore, sectorcore, campaigncore, moderncpu, fixedplay, motion, scriptlogging, display, liveinput, particles, shadowslots):
        system.patch(key, scratch)
    return {path: dest for path, dest in pairs if path.read_bytes() != dest.read_bytes()}


def build_msvc(base, work, inputs):
    folder = base / "engine/src"
    source = base / "source/engine"
    scratch = work / "iii/source"
    changed = prepare("iii", source, scratch)
    log = folder / "re3.dir/Release/re3.tlog/CL.command.1.tlog"
    records = log.read_text(encoding="utf-16").splitlines()
    flags = {Path(s[1:]): records[i+1] for i, s in enumerate(records) if s.startswith("^")}
    inputs = inputs.copy()
    for old, new in changed.items():
        cmd = flags[old]
        if not cmd.upper().endswith(str(old).upper()):
            raise ValueError(f"Unexpected compiler command for {old}")
        obj = old.stem + ".obj"
        slot, = [i for i, arg in enumerate(inputs) if Path(arg.strip('"')).name.lower() == obj.lower()]
        out = work / "iii" / obj
        cmd, count = re.subn(r'/Fo"[^"]+"', '', cmd[:-len(str(old))])
        if count != 1:
            raise ValueError(f"Missing output flag for {old}")
        rsp = out.with_suffix(".rsp")
        rsp.write_text(f'{cmd} /I"{old.parent}" /I"{core}" /I"{core.parents[1] / "unified"}" /Fo"{out}" "{new}"\n', encoding="utf-16")
        subprocess.run(["cl.exe", "@" + str(rsp)], cwd=folder, check=True)
        inputs[slot] = f'"{out}"'
    return inputs


def compile_core(work, vulkan, sdl):
    objects = []
    for module in systems:
        output = work / (Path(module).name + ".obj")
        subprocess.run(["cl.exe", "/nologo", "/c", "/MT", "/EHsc", "/utf-8", "/std:c++20",
                        "/O2", "/fp:precise", "/DNDEBUG", "/DRNC_CORE_TRACE", "/DRNC_STORY_RUNTIME",
                        "/Zc:char8_t-", "/I" + str(vulkan), "/I" + str(sdl),
                        "/Fo" + str(output), core / (module + ".cpp")], check=True)
        objects.append(output)
    return objects
