"""Share mip validation and opt-in adaptive sampling in both Vulkan interfaces."""
from pathlib import Path
import shlex
import subprocess


def one(text, key, new):
    if text.count(key) != 1:
        raise ValueError(f"Check Vulkan texture adapter: {key}")
    return text.replace(key, new)


def direct(name, text):
    if name not in ("vkdevice.cpp", "vkraster.cpp"):
        return text
    text = one(text, '#include "rwvkimpl.h"', '#include "rwvkimpl.h"\n#include "TextureDevice.h"')
    if name == "vkdevice.cpp":
        text = one(text, "VkGlobals vkGlobals;", """VkGlobals vkGlobals;
rnc::texture::Filter rncTextureFilter;
static rnc::texture::Timing<VK_NUM_FRAMES> rncTextureTiming;
static unsigned rncTextureBits;""")
        text = one(text, "vkGlobals.queueFamily = i;",
                   "vkGlobals.queueFamily = i;\n                rncTextureBits=qs[i].timestampValidBits;")
        key = "vkGetDeviceQueue(vkGlobals.device, vkGlobals.queueFamily, 0, &vkGlobals.queue);"
        text = one(text, key, key + """
    rnc::texture::configure(rncTextureFilter, vkGlobals.physDevice, vkGlobals.props, feats.samplerAnisotropy!=0);
    rncTextureTiming.open(vkGlobals.device, rncTextureBits, rncTextureFilter);""")
        key = "VKCHECK(core.begin(curFrame));"
        text = one(text, key, key + """
    rncTextureTiming.read(vkGlobals.device,curFrame,vkGlobals.props.limits.timestampPeriod,rncTextureFilter);""")
        key = "VKCHECK(core.beginCmd(core.frame->cmd));"
        text = one(text, key, key + "\n        rncTextureTiming.begin(core.frame->cmd,curFrame);")
        key = "VKCHECK(vkEndCommandBuffer(f->cmd));"
        text = one(text, key, "rncTextureTiming.end(f->cmd,curFrame,endOfFrame && present);\n        " + key)
        return one(text, "core.close();", "core.close();\n    rncTextureTiming.close(dev);")

    # Key both normal descriptors and retained materials with the effective
    # sampler. Previously submitted descriptors stay immutable until retired.
    key = "static std::unordered_map<uint32, VkSampler> samplers;"
    text = one(text, key, key + """
extern rnc::texture::Filter rncTextureFilter;
static uint32 rncTextureKey(uint32 key, VkRasterData* r) {
    const uint32 filter = key & 15;
    return rnc::texture::directKey(key, !r->renderable && r->numLevels>1 &&
        (filter==Texture::MIPLINEAR || filter==Texture::LINEARMIPLINEAR), rncTextureFilter.value());
}""")
    key = "if(vr == nil)\n\t\treturn vkGetWhiteSet();"
    text = one(text, key, key + "\n    key = rncTextureKey(key,vr);")
    text = one(text, "getSampler(key, r->numLevels > 1)", "getSampler(rncTextureKey(key,r), r->numLevels > 1)")
    key = "if(raster->flags & Raster::DONTALLOCATE)\n\t\tgoto ret;"
    text = one(text, key, """if(!rnc::texture::validImage(raster->width,raster->height,vkGlobals.props.limits.maxImageDimension2D) ||
       uint64_t(raster->width)*raster->height*4 > INT32_MAX){
        RWERROR((ERR_INVRASTER));
        return nil;
    }
    """ + key)
    # Native data is serialized with getLevelSize(), including RW's DXT
    # padding. Validate the serialized count against the locked layout.
    key = "int32 compression = stream->readI32();"
    text = one(text, key, key + """
    if(!rnc::texture::validImage(width,height,vkGlobals.props.limits.maxImageDimension2D) ||
       numLevels<=0 || !rnc::texture::validLevel(width,height,numLevels-1) ||
       ((flags & 2) && compression!=1 && compression!=3 && compression!=5)){
        tex->destroy();
        RWERROR((ERR_INVRASTER));
        return nil;
    }""")
    key = "allocateDXT(raster, compression, numLevels, flags & 1);"
    text = one(text, key, "if(!raster){ tex->destroy(); return nil; }\n        " + key)
    text = one(text, "assert(raster);\n\ttex->raster = raster;", """if(!raster){ tex->destroy(); return nil; }
    tex->raster = raster;
    if(!GETGL3RASTEREXT(raster)->vk || numLevels>GETGL3RASTEREXT(raster)->vk->numLevels){
        tex->destroy();
        return nil;
    }""")
    key = "size = stream->readU32();\n\t\tdata = raster->lock(i, Raster::LOCKWRITE|Raster::LOCKNOFETCH);\n\t\tstream->read8(data, size);"
    return one(text, key, """size = stream->readU32();
        if(!size || size!=getLevelSize(raster,i)){ tex->destroy(); return nil; }
        data = raster->lock(i, Raster::LOCKWRITE|Raster::LOCKNOFETCH);
        if(!data){ tex->destroy(); return nil; }
        if(stream->read8(data,size)!=size){
            raster->privateFlags &= ~Raster::LOCKWRITE;
            raster->unlock(i);
            tex->destroy();
            return nil;
        }""")


def device(text):
    text = one(text, '#include "hosted.h"', '#include "hosted.h"\n#include "TextureDevice.h"')
    text = one(text, "static unsigned timestampBits;", """static unsigned timestampBits;
rnc::texture::Filter rncTextureFilter;""")
    key = "vkGetDeviceQueue(device, queueFamily, 0, &queue);"
    text = one(text, key, key + """
    rnc::texture::configure(rncTextureFilter, physicalDevice, properties, enabled.samplerAnisotropy!=0);""")
    text = one(text, "if (!host.rate || !timestampBits) return;",
               "if ((!host.rate && !rncTextureFilter.needsTiming()) || !timestampBits) return;")
    text = one(text, "            static unsigned n;\n            static double total;",
               """            rncTextureFilter.sample(us/1000.);
            if (host.rate) {
            static unsigned n;
            static double total;""")
    return one(text, "                total=0;", "                total=0;\n            }")


def texture(text):
    text = one(text, '#include "hosted.h"', '''#include "hosted.h"
#include "TexturePolicy.h"
namespace rwvk { namespace hosted { extern rnc::texture::Filter rncTextureFilter; } }
extern "C" uint32_t RncTextureSide() { return rwvk::hosted::properties.limits.maxImageDimension2D; }''')
    text = one(text, """    if (format < RWVK_DXT1) return width * height * 4;
    return (width + 3) / 4 * ((height + 3) / 4) * (format <= RWVK_DXT1A ? 8 : 16);""",
               """    return rnc::texture::levelBytes(width,height,format<RWVK_DXT1 ? 0u : (format<=RWVK_DXT1A ? 8u : 16u));""")
    key = "    const uint32_t width = t->width >> level, height = t->height >> level;"
    text = one(text, key, """    if (!t || !pixels || !rnc::texture::validLevel(t->width,t->height,level)) return;
""" + key)
    key = "    out.sampler = VK_NULL_HANDLE;"
    return one(text, key, """    const unsigned af = rncTextureFilter.value();
    if (af && t && t->image.mips>1 && info.maxLod>0.f && info.minFilter==VK_FILTER_LINEAR &&
        info.magFilter==VK_FILTER_LINEAR && t->format!=RWVK_TARGET_COLOR) {
        info.anisotropyEnable = af>1 ? VK_TRUE : VK_FALSE;
        info.maxAnisotropy = float(af);
        // Low six bits are the stream's wrap, filter and anisotropy bits.
        key = (key & 15u) | (af << 8);
    }
""" + key)


def uploads(name, text):
    text = '#include "TexturePolicy.h"\nextern "C" uint32_t RncTextureSide();\n' + text
    if name == "raster_backend.cpp":
        return one(text, "if ((unsigned)w > UINT32_MAX / 4 / (unsigned)h) return NULL;",
                   "if (!rnc::texture::validImage(w,h,RncTextureSide())) return NULL;")
    key = "    RwvkTarget *target = rwvkCreateTarget(width, height);"
    text = one(text, key, """    if (!rnc::texture::validImage(width,height,RncTextureSide())) {
        *borrowed = NULL;
        return NULL;
    }
""" + key)
    key = "    if (!texture || texture->format != RWVK_RGBA8"
    text = one(text, key, """    if (!rgba || !rnc::texture::validImage(width,height,RncTextureSide()) ||
        !rnc::texture::validLevel(width,height,level)) return NULL;
""" + key)
    key = "    RwvkTextureFormat format;"
    return one(text, key, """    if (!mip || !mip->pixels || !mip->bytes || !mip->levels || mip->level>=mip->levels ||
        !rnc::texture::validImage(mip->width,mip->height,RncTextureSide()) ||
        !rnc::texture::validLevel(mip->width,mip->height,mip->levels-1-mip->level)) return NULL;
""" + key)


def hosted(llvm, work, core, folder, objs):
    out = work / "texture-hosted"
    out.mkdir(exist_ok=True)
    lines = (folder / "build.ninja").read_text().splitlines()
    for path in ("vulkan/hosted/device.cpp", "vulkan/hosted/texture.cpp",
                 "renderer/device.cpp", "renderer/raster_backend.cpp"):
        i, = (i for i,line in enumerate(lines) if line.startswith(("build librw/","build CMakeFiles/gtasa_renderer.dir/")) and
              "/"+path+".obj: CXX_" in line)
        words = lines[i].split()
        slot = objs.index(folder / words[1][:-1])
        original = Path(words[3].replace("$:",":"))
        flags = []
        for field in lines[i+1:i+10]:
            if not field.startswith("  "):
                break
            key, _, value = field.strip().partition(" = ")
            if key in ("DEFINES", "FLAGS", "INCLUDES"):
                flags.extend(shlex.split(value.replace("\\", "/") if key=="INCLUDES" else value))
        source = out / path.replace("/", "-")
        obj = source.with_suffix(".cpp.obj")
        text = original.read_text(encoding="latin1")
        if path.startswith("renderer/"):
            text = uploads(original.name, text)
        else:
            text = device(text) if original.name=="device.cpp" else texture(text)
        source.write_bytes(text.encode("latin1"))
        subprocess.run([llvm/"bin/clang++.exe", *flags, "-iquote", original.parent, "-I",core,
                        "-c", source, "-o",obj], check=True, cwd=folder)
        objs[slot] = obj
