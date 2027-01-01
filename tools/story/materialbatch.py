"""Bind changed uniform and texture descriptors together in direct librw."""
from pathlib import Path
import re
import shlex
import subprocess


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


def prepare(llvm, work, core, folder, archive, native):
    # Recompile exactly one library member with its original build flags.
    out = work / ("material-msvc" if native else "material-llvm")
    out.mkdir(exist_ok=True)
    src = out / "vkdraw.cpp"
    if native:
        log = folder / "librw.dir/Release/librw.tlog/CL.command.1.tlog"
        lines = log.read_text(encoding="utf-16").splitlines()
        i, = (i for i,line in enumerate(lines) if line.startswith("^") and line.endswith("\\VKDRAW.CPP"))
        orig = Path(lines[i][1:])
        flags = lines[i+1]
        if not flags.endswith(str(orig)):
            raise ValueError(orig)
        flags, count = re.subn(r'/Fo"[^"]+"', '', flags[:-len(str(orig))])
        if count != 1:
            raise ValueError("MSVC output path")
        obj = out / "vkdraw.obj"
        rsp = out / "build.rsp"
        rsp.write_text(f'{flags} /I"{orig.parent}" /I"{core}" /Fo"{obj}" "{src}"\n',encoding="utf-16")
        compile_cmd = ["cl.exe","@"+str(rsp)]
    else:
        lines = (folder/"build.ninja").read_text().splitlines()
        i, = (i for i,line in enumerate(lines) if line.startswith("build librw/") and "vkdraw.cpp.obj: CXX_" in line)
        orig = Path(lines[i].split()[3].replace("$:",":"))
        flags = []
        for field in lines[i+1:i+10]:
            if not field.startswith("  "): break
            key, _, value = field.strip().partition(" = ")
            if key in ("DEFINES", "FLAGS", "INCLUDES"): flags.extend(shlex.split(value))
        obj = out / "vkdraw.cpp.obj"
        compile_cmd = [llvm/"bin/clang++.exe",*flags,"-iquote",orig.parent,"-I",core,"-c",src,"-o",obj]
    src.write_bytes(adapt(orig.read_text(encoding="latin1")).encode("latin1"))
    subprocess.run(compile_cmd,check=True,cwd=folder)
    ar = llvm/"bin/llvm-ar.exe"
    def members(lib):
        return subprocess.check_output([ar,"t",lib],text=True).splitlines()
    initial = members(archive)
    member, = (p for p in initial if Path(p).name.lower()==obj.name)
    dest = out / archive.name
    dest.write_bytes(archive.read_bytes())
    subprocess.run([ar,"d",dest,member],check=True)
    if len(members(dest)) != len(initial)-1:
        raise ValueError("librw member removal")
    subprocess.run([ar,"r",dest,obj],check=True)
    if len(members(dest)) != len(initial):
        raise ValueError("librw member replacement")
    return dest
