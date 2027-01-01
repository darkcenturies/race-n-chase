"""Adapt the two pinned direct librw builds. The hosted renderer keeps its own path."""
from functools import lru_cache
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def one(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected Vulkan source at {old!r}")
    return text.replace(old, new)


def shader_sources(src):
    # Keep upstream clip space, lighting, fog and alpha calculations. Move
    # their original std140 fields intact into an array indexed by firstInstance.
    common = (src / "common.glsl").read_text()
    fields = re.findall(r"uniform (?:Scene|Object|Draw)\s*\{([^}]+)\};", common)
    if len(fields) != 3:
        raise ValueError("Unexpected direct uniform ABI")
    body = "".join(fields)
    names = re.findall(r"\b(u_\w+)\b", body)
    macros = "".join(f"#define {name} data[drawId].{name}\n" for name in names)
    storage = f"""
#define MAX_LIGHTS 8
struct Model {{ {body}
    uvec4 extra;
}};
layout(std140,set=0,binding=0) readonly buffer Models {{ Model data[]; }};
{macros}
{common[common.index('#define u_fogStart'):]}
"""
    def vertex(filename, anchor):
        text = (src / filename).read_text()
        text = one(text, '#include "common.glsl"', """
#define DIRECTIONALS
#define POINTLIGHTS
#define SPOTLIGHTS
layout(location=3) flat out uint drawId;
""" + storage)
        text = one(text, anchor, "drawId = uint(gl_InstanceIndex);\n    " + anchor)
        return one(text, "v_color.rgb += DoDynamicLight",
                   "if(data[drawId].extra.y!=0u) v_color.rgb += DoDynamicLight")

    vert = vertex("default.vert", "vec4 Vertex =")
    skin = vertex("skin.vert", "vec3 SkinVertex =")
    skin = one(skin, """layout(set = 0, binding = 3, std140) uniform Bones
{
	mat4 u_boneMatrices[64];
};""", """struct Pose { mat4 bones[64]; };
layout(set=0,binding=2,std140) readonly buffer Poses { Pose poses[]; };
#define u_boneMatrices poses[data[drawId].extra.w].bones""")
    frag = (src / "simple.frag").read_text()
    frag = one(frag, '#include "common.glsl"', """
#extension GL_EXT_nonuniform_qualifier : require
layout(location=3) flat in uint drawId;
""" + storage)
    frag = one(frag, "layout(set = 1, binding = 0) uniform sampler2D tex0;",
               "layout(set=0,binding=1) uniform sampler2D images[2048];")
    frag = one(frag, "texture(tex0,", "texture(images[nonuniformEXT(data[drawId].extra.x)],")
    frag = one(frag, "DoAlphaTest(color.a);", "if(data[drawId].extra.z!=0u) DoAlphaTest(color.a);")
    return {"vert": vert, "skin": skin, "frag": frag}


@lru_cache(maxsize=2)
def shaders(src):
    compiler = os.environ.get("GLSLANG_VALIDATOR") or shutil.which("glslangValidator") or (
        ROOT / "build/unified-sa/compiler/bin/glslang.exe")
    headers = []
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="vk-batch-") as directory:
        for stage, source in shader_sources(src).items():
            file = Path(directory) / (stage + (".frag" if stage == "frag" else ".vert"))
            out = file.with_suffix(".inc")
            file.write_text(source)
            subprocess.run([compiler, "-V", "--target-env", "vulkan1.1", "-I"+str(src),
                            "--vn", "rnc_"+stage, "-o", out, file], check=True)
            headers.append(out.read_text())
    return "\n".join(headers)


def adapt(name, text, source=None):
    name = Path(name).name.lower()
    if name == "vkshader.cpp":
        anchor = "Shader*\nShader::create(const char **vsrc, const char **fsrc)"
        text = one(text, anchor, '#include "VkBatchShader.inc"\n' + anchor)
        text = one(text, "vkPrewarmPipelines(sd);", "rncCompileBatch(*sd, vsrc, fsrc);\n    vkPrewarmPipelines(sd);")
        text = one(text, "vkFreeShaderId(sd->id);", "RncGpuRegisterProgram(sd->vs, nullptr);\n    vkFreeShaderId(sd->id);")
        return '#include <algorithm>\n#include "VkBatch.h"\n' + text
    if name == "vkpipe.cpp":
        text = one(text, "void\nsetupVertexInput(InstanceDataHeader *header)",
                   "void rncSelectMesh(InstanceDataHeader*);\nvoid\nsetupVertexInput(InstanceDataHeader *header)")
        text = one(text, "vkSetVertexBuffers(header->vk->vbuf, 0, header->vk->ibuf, 0);",
                   "rncSelectMesh(header);")
        text = one(text, "teardownVertexInput(InstanceDataHeader *header)\n{",
                   "teardownVertexInput(InstanceDataHeader *header)\n{\n    rncSelectMesh(nil);")
        defer = "vkDeferDestroyBuffer(header->vk->vbuf, header->vk->valloc);"
        if text.count(defer) != 3:
            raise ValueError("Review direct geometry retirement")
        return '#include "VkBatch.h"\n' + text.replace(defer,
            "{ RncGpuForgetMesh(header->vk->vbuf); " + defer + " }")
    if name == "vkraster.cpp":
        anchor = "static VkDescriptorSet whiteSet;"
        return one(text, anchor, anchor + """
bool rncSampledImage(Raster* raster, uint32 key, VkDescriptorImageInfo* out) {
    VkRasterData* r = raster ? GETGL3RASTEREXT(raster)->vk : nil;
    if(!r) {
        r = whiteTex;
        key = Texture::NEAREST | Texture::WRAP<<4 | Texture::WRAP<<8;
    }
    if(!r || !r->view || r->renderable) return false;
    *out = {getSampler(key, r->numLevels > 1), r->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    return true;
}
""")
    if name != "vkdraw.cpp":
        return text
    if source is None:
        source, = (ROOT / "build/unified-vc").glob("librw-vulkan-*/src/vulkan")
    source = Path(source)
    if source.suffix.lower() == ".cpp":
        source = source.parent
    text = one(text, "static VkViewport curViewport;", """static VkViewport curViewport;
static InstanceDataHeader* rncMesh;
void rncSelectMesh(InstanceDataHeader* mesh) { rncMesh = mesh; }
""")
    text = one(text, "void\nvkSetVertexBuffers(", "static void\nrncBindBuffers(")
    text = one(text, "static int32 lastDrawLayout = -1;", """
#include "VkBatchAdapter.inc"
static int32 lastDrawLayout = -1;""")
    text = one(text, "PipeKey k;\n\tmemset(&k, 0, sizeof(k));", """
    if (rncMesh && indexed && rncQueueMesh(cmd, sh, topo, layout, first, count)) return;
    rncRestoreDraw(cmd);
    if (rncMesh) rncBindBuffers(rncMesh->vk->vbuf, 0, rncMesh->vk->ibuf, 0);
    PipeKey k;
    memset(&k, 0, sizeof(k));""")
    return '#include "VkBatch.h"\n' + shaders(source / "shaders") + "\n" + text
