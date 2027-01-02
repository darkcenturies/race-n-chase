"""Bind changed uniform and texture descriptors together in direct librw."""
from pathlib import Path
import re
import shlex
import subprocess

import display
import drawbounds
import particlegpu
import frametree
import hudcache
import textures
import VkBatch
import occlusioncore


def adapt(text):
    def change(src, new):
        nonlocal text
        if text.count(src) != 1:
            raise ValueError(f"Unexpected librw material layout: {src}")
        text = text.replace(src, new)
    if 'VkDescriptorSet boundTexSet[2];' not in text:
        raise ValueError("Check texture slot count")
    for func, arg in [("flushUniforms", "VkShaderData *sd"), ("flushTextures", "int numStages")]:
        change(f"{func}(VkCommandBuffer cmd, {arg})", f"{func}(RncMaterialBatch<VkDescriptorSet>& changes, {arg})")
    bind = "vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vkGlobals.pipeLayout,\n\t\t\t\t"
    change(bind+"0, 1, &set, UB_NUM_BINDINGS, uboOffsets);", "changes.change(0, set);")
    change(bind+"1+i, 1, &set, 0, nil);", "changes.change(1+i, set);")
    change("flushUniforms(cmd, sh);", "RncMaterialBatch<VkDescriptorSet> changedSets;\n\tflushUniforms(changedSets, sh);")
    change("flushTextures(cmd, sh->numTexStages);", """flushTextures(changedSets, sh->numTexStages);
    changedSets.flush([&](unsigned firstSet, unsigned numSets, const VkDescriptorSet* sets) {
        if(numSets > 1) RncMaterialCombined();
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vkGlobals.pipeLayout,
            firstSet, numSets, sets, firstSet ? 0 : UB_NUM_BINDINGS, firstSet ? nullptr : uboOffsets);
    });""")
    return '#include "MaterialBatch.h"\nextern "C" void RncMaterialCombined();\n' + text


def compile_member(llvm, core, folder, out, native, name):
    src = out / name
    if native:
        log = folder / "librw.dir/Release/librw.tlog/CL.command.1.tlog"
        lines = log.read_text(encoding="utf-16").splitlines()
        i, = (i for i,line in enumerate(lines) if line.startswith("^") and line.endswith("\\" + name.upper()))
        orig = Path(lines[i][1:])
        flags = lines[i+1]
        if not flags.endswith(str(orig)):
            raise ValueError(orig)
        flags, count = re.subn(r'/Fo"[^"]+"', '', flags[:-len(str(orig))])
        if count != 1:
            raise ValueError("MSVC output path")
        obj = src.with_suffix(".obj")
        rsp = src.with_suffix(".rsp")
        rsp.write_text(f'{flags} /I"{orig.parent}" /I"{core}" /I"{out}" /Fo"{obj}" "{src}"\n',encoding="utf-16")
        compile_cmd = ["cl.exe","@"+str(rsp)]
    else:
        lines = (folder/"build.ninja").read_text().splitlines()
        i, = (i for i,line in enumerate(lines) if line.startswith("build librw/") and "/"+name+".obj: CXX_" in line)
        orig = Path(lines[i].split()[3].replace("$:",":"))
        flags = []
        for field in lines[i+1:i+10]:
            if not field.startswith("  "): break
            key, _, value = field.strip().partition(" = ")
            if key == "INCLUDES": value = value.replace(chr(92), "/")
            if key in ("DEFINES", "FLAGS", "INCLUDES"): flags.extend(shlex.split(value))
        obj = out / (name+".obj")
        compile_cmd = [llvm/"bin/clang++.exe",*flags,"-iquote",orig.parent,"-I",core,"-I",out,"-c",src,"-o",obj]
    text = orig.read_text(encoding="latin1")
    if name == "frame.cpp":
        text = frametree.adapt(text)
    if name == "vkdraw.cpp":
        text = adapt(text)
    if name not in ("vkraster.cpp", "vkshader.cpp", "frame.cpp", "vkimmed.cpp"):
        text = occlusioncore.adapt(name, text)
    if name == "vkdevice.cpp":
        text = display.direct(text, native)
    else:
        text = VkBatch.adapt(name, text, orig.parent)
    text = textures.direct(name, text)
    text = hudcache.direct(name, text)
    text = drawbounds.direct(name, text)
    text = particlegpu.direct(name, text)
    src.write_bytes(text.encode("latin1"))
    subprocess.run(compile_cmd, check=True, cwd=folder)
    return obj


def prepare(llvm, work, core, folder, archive, native):
    # Apply all transforms to the same source, then replace each archive member
    # once. The native and MinGW RenderWare archives need their own ABI.
    out = work / ("material-msvc" if native else "material-llvm")
    out.mkdir(exist_ok=True)
    occlusioncore.shaders(core, out)
    objects = [compile_member(llvm, core, folder, out, native, name)
               for name in ("frame.cpp", "vkdevice.cpp", "vkpipe.cpp", "vkdraw.cpp", "vkraster.cpp", "vkshader.cpp", "vkimmed.cpp")]
    ar = llvm/"bin/llvm-ar.exe"
    def members(lib):
        return subprocess.check_output([ar,"t",lib],text=True).splitlines()
    initial = members(archive)
    retired = []
    for obj in objects:
        member, = (p for p in initial if Path(p).name.lower() == obj.name.lower())
        retired.append(member)
    dest = out / archive.name
    dest.write_bytes(archive.read_bytes())
    subprocess.run([ar, "d", dest, *retired], check=True)
    if len(members(dest)) != len(initial) - len(retired):
        raise ValueError("librw member removal")
    subprocess.run([ar, "r", dest, *objects], check=True)
    if sorted(Path(m).name.lower() for m in members(dest)) != sorted(Path(m).name.lower() for m in initial):
        raise ValueError("librw member replacement")
    return dest
