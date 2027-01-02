"""Link the local x64 chapter sources. No game executables or modules are inputs.

Optimization reference for the native CPU, input, traversal, replay, texture
and pacing implementations: ModernCore by Softik Inquisitor
https://github.com/xKumorio/ModernCore/tree/b1cdce83f73170d929cbd6026470e92dedb84d4b
Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor)
CC BY-NC-SA 4.0 https://creativecommons.org/licenses/by-nc-sa/4.0/
The x64 paths use chapter source bindings and Vulkan in place of ASI hooks
and Direct3D. stage.py carries the upstream notice with the runtime.
"""
from pathlib import Path
import argparse, shlex, subprocess, struct
import display
import liveinput
import textures
import shared
import gpu
import materialbatch
import occlusioncore
from check_core import verify_inputs
from concurrent.futures import ThreadPoolExecutor

root=Path(__file__).resolve().parents[2]
build=root/'build'
work=build/'story-link'
games=('vc','openlcs','sa')

def run(*args, cwd=None):
    subprocess.run(args,cwd=cwd,check=True)

def symbols(buf):
    # LLVM-MinGW emits standard AMD64 COFF here, with 18-byte symbol records.
    machine,sections,_,offset,count,extra,_=struct.unpack_from('<HHIIIHH',buf)
    if machine!=0x8664 or extra: raise ValueError('Expected an x64 object file')
    table=offset+18*count
    if not offset or table+4>len(buf): raise ValueError('Missing COFF symbols')
    end=table+struct.unpack_from('<I',buf,table)[0]
    if end!=len(buf) and not (table+4==len(buf) and end==table): raise ValueError('Unexpected trailing COFF data')
    pos=offset
    while pos<table:
        storage,aux=buf[pos+16:pos+18]
        if storage in (2,105):
            section=struct.unpack_from('<h',buf,pos+12)[0]
            key=buf[pos:pos+8]
            if key[:4]==bytes(4):
                first=table+struct.unpack_from('<I',key,4)[0]
                name=buf[first:buf.index(0,first)]
            else: name=key.rstrip(b'\0')
            yield pos,section,name
        pos+=18*(1+aux)

def scoped(src,target,mapping,tag):
    # Give colliding C++ globals (including COMDAT reference pointers) the
    # chapter namespace. Relocations continue to refer to the same indices.
    data=src.read_bytes()
    out=bytearray(data)
    table=struct.unpack_from('<I',data,8)[0]+18*struct.unpack_from('<I',data,12)[0]
    for pos,_,key in symbols(data):
        name=mapping.get(key)
        if name:
            struct.pack_into('<II',out,pos,0,len(out)-table)
            out.extend(name+b'\0')
    struct.pack_into('<I',out,table,len(out)-table)
    # MSVC starts .CRT$XCU. Keep the port-specific global initializers
    # separate so an unselected chapter never allocates a world.
    for i in range(struct.unpack_from('<H',out,2)[0]):
        pos=20+i*40
        name=data[pos:pos+8].rstrip(b'\0')
        if name==b'.ctors':
            out[pos:pos+8]=(b'.'+tag+b'$M').ljust(8,b'\0')
    target.write_bytes(out)

def objects(key):
    folder=build/('unified-'+key)/'build'
    lines=(folder/'build.ninja').read_text().splitlines()
    info=next(s for s in lines if s.startswith(('build src/player.dll ','build player.dll: CXX_')))
    inputs=info.split(' | ',1)[0].split()[3 if key=='sa' else 4:]
    objs=[folder/f for f in inputs if f.endswith('.obj') and not f.endswith(('VcPlayer.cpp.obj','SaPlayer.cpp.obj','.rc.obj'))]
    if len(objs)<200 or not all(p.is_file() for p in objs): raise RuntimeError('Incomplete native objects '+key)
    return folder,lines,objs

def generate(key, folder, lines, objs):
    sources=folder.parent
    source=sources/'source' if key=='sa' else next(sources.glob('reVC-*' if key=='vc' else 'reLCS-*'))
    scratch=work/key/'source'
    scratch.mkdir(exist_ok=True,parents=True)
    jobs=[]
    changes=shared.prepare(key,source,scratch)
    if key=='sa':
        changes.update(display.platform(source, scratch))
        liveinput.platform(scratch)
    for i,s in enumerate(lines):
        if not s.startswith('build ') or '.obj: CXX_' not in s: continue
        fields=s.split()
        obj=folder/fields[1][:-1]
        if obj not in objs: continue
        old=Path(fields[3].replace('$:',':'))
        if not old.is_relative_to(source):continue
        new=scratch/old.relative_to(source)
        changed = old in changes
        if changed: changes.pop(old)
        if not changed:
            if key!='openlcs':continue
            new=old
        flags=[]
        for field in lines[i+1:i+10]:
            if not field.startswith('  '): break
            label,_,value=field.strip().partition(' = ')
            if label=='INCLUDES':
                value=value.replace(chr(92), '/')
            if label in ('DEFINES','INCLUDES','FLAGS'):flags.extend(shlex.split(value,posix=True))
        if key=='openlcs':
            # Recompile against the same headers as VC, including the
            # platform enumeration. The legacy fork adds a PS3 backend.
            rw=next((build/'unified-vc').glob('librw-vulkan-*'))
            flags=['-I'+rw.as_posix() if f=='-I'+(source/'vendor/librw').as_posix() else f for f in flags]
        path=work/key/('changed'+str(i)+'.obj')
        jobs.append((args.llvm/'bin/clang++.exe',*flags,'-Wno-unknown-pragmas','-iquote',old.parent,'-I',shared.core,'-c',new,'-o',path))
        objs[objs.index(obj)]=path
        print('Source',key,old.name,flush=True)
    if changes: raise RuntimeError(f"Uncompiled bindings {list(changes)}")
    if not jobs:raise RuntimeError('Missing story source edits')
    with ThreadPoolExecutor(max_workers=5) as pool:
        list(pool.map(lambda job:run(*job,cwd=folder),jobs))
    if key=='sa':
        # The SA port implements the original C graphics API on hosted Vulkan.
        # Its compatibility layer is RW_NULL and cannot be used as a GL3 device.
        for lib in ['librw/libgtasa_librw_ui.a','libgtasa_glad.a','gtasamf/core/libgtasamf_embed.a']:
            rule=next(s for s in lines if s.startswith('build '+lib+': '))
            objs += [folder/f for f in rule.split(' |')[0].split()[3:] if f.endswith('.obj')]
        occlusioncore.hosted(args.llvm, work, shared.core, folder, objs)
        textures.hosted(args.llvm, work, shared.core, folder, objs)
        slot, = (i for i, obj in enumerate(objs) if obj.name=="frame.cpp.obj" and
                 obj.is_relative_to(folder/"librw"))
        target=work/"hosted-frames"
        target.mkdir(exist_ok=True)
        objs[slot]=materialbatch.compile_member(args.llvm,shared.core,folder,target,False,"frame.cpp")
    return objs

def prepare():
    groups={}
    for key in games:
        folder,lines,objs=objects(key)
        groups[key]=generate(key,folder,lines,objs)
        print(key,len(objs),flush=True)
    inputs=[]
    for key,tag in zip(games,[b'vc',b'lc',b'sa']):
        objs=groups[key]
        defs=set()
        for obj in objs:
            for _,section,name in symbols(obj.read_bytes()):
                if section>0:defs.add(name)
        # Keep standard C++ and compiler support routines in their native ABI.
        names={k:tag+b'_'+k for k in defs if k!=b'gtasamf_embed_note_entrypoint' and not k.startswith((b'_ZSt',b'_ZNSt',b'_ZNKSt',b'_ZNSa',b'_ZTVSt',b'_ZTISt',b'_ZTSSt',b'__mingw',b'__gnu_',b'__clang_',b'__emutls_',b'__xmm@',b'__real@'))}

        names.update(gpu.renames)
        out=work/key
        for i,obj in enumerate(objs):
            target=out/(str(i)+'.obj')
            scoped(obj,target,names,tag)
            inputs.append(target)
    (work/'inputs.rsp').write_text(''.join(f'"{p}"\n' for p in inputs))


def link():
    run(args.llvm/'bin/clang++.exe','-std=c++17','-O2','-c',root/'src/chapters/NativeStory.cpp','-o',work/'NativeStory.obj')
    classic=build/'unified-vc'
    platform=args.llvm/'x86_64-w64-mingw32/lib'
    # Reuse the native target's dependency list and resource without
    # embedding any host binary or adding startup code from a second CRT.
    src=args.base/'engine/src'
    cmds=(src/'re3.dir/Release/re3.tlog/link.command.1.tlog').read_text(encoding='utf-16').splitlines()[1:]
    libs=cmds[0].split('/NOLOGO ',1)[1].split(' /MANIFEST',1)[0]
    clanglib=next((args.llvm/'lib/clang').glob('*/lib/windows/libclang_rt.builtins-x86_64.a'))
    msvc=args.base/'native-librw/src'
    direct=materialbatch.prepare(args.llvm,work,shared.core,msvc,msvc/'Release/librw.lib',True)
    native=gpu.archive(args.llvm,direct,work/'gpu-native.lib')
    ninja=classic/'build'
    direct=materialbatch.prepare(args.llvm,work,shared.core,ninja,ninja/'librw/src/librw.a',False)
    classic_rw=gpu.archive(args.llvm,direct,work/'gpu-classic.a')
    original=r'"..\..\NATIVE-LIBRW\SRC\RELEASE\LIBRW.LIB"'
    if original not in libs: raise ValueError("Unexpected librw link input")
    libs=libs.replace(original,f'"{native}"')
    folder=root/'src/chapters'
    run('cl.exe','/nologo','/c','/MT','/EHsc','/utf-8','/std:c++20','/O2','/Ob2','/Zc:char8_t-',
        '/DNDEBUG','/DWIN32','/D_WINDOWS','/Fo'+str(work/'Shelf.obj'),root/'src/unified/Shelf.cpp')
    libs=f'"{work/"Shelf.obj"}" '+libs
    run('cl.exe','/nologo','/c','/MT','/EHsc','/utf-8','/std:c++20','/O2','/Zc:char8_t-','/DRNC_STORY_RUNTIME',
        '/DNDEBUG','/I'+str(folder/'stories'),'/I'+str(folder/'stream'),'/Fo'+str(work/'Entry.obj'),folder/'Entry.cpp')
    libs='\x22'+str(work/'Entry.obj')+'\x22 '+libs
    additions=[work/'NativeStory.obj',classic_rw,classic/'build/librw/src/librwastcenc.a',
        *(classic/'clang64/lib'/('lib'+s+'.a') for s in ['glslang-default-resource-limits','glslang','SPIRV','SPIRV-Tools-opt','SPIRV-Tools']),
        *(platform/('lib'+s+'.a') for s in ['c++','c++abi','unwind','winpthread','mingwex','moldname','mingw32']),clanglib]
    for lib, names in [
        ('libglslang.a', 'ShInitialize ShFinalize ShConstructCompiler ShConstructLinker ShConstructUniformMap ShDestruct ShCompile ShLinkExt ShSetEncryptionMethod ShGetInfoLog ShGetExecutable ShSetVirtualAttributeBindings ShSetFixedAttributeBindings ShExcludeAttributes ShGetUniformLocation StageName'),
        ('libmingwex.a','btowc wctob strtold _fpreset')]:
        rules=work/(lib+'.txt')
        rules.write_bytes(''.join(f'{name} rnc_mingw_{name}\n' for name in names.split()).encode())
        index=next(i for i,p in enumerate(additions) if p.name==lib)
        run(args.llvm/'bin/llvm-objcopy.exe','--redefine-syms='+str(rules),additions[index],work/lib)
        additions[index]=work/lib
    for path in additions:
        if not path.is_file():raise RuntimeError(path)
    inputs=shared.build_msvc(args.base,work,cmds[1:])
    rw, = (args.base/'deps/rnc-librw-vulkan').glob('*/src/vulkan/ext/include')
    sdl, = (args.base/'deps/rnc-sdl').glob('*/include')
    run('cl.exe','/nologo','/c','/MT','/EHsc','/utf-8','/std:c++20','/O2','/Zc:char8_t-','/DRNC_STORY_RUNTIME',
        '/DNDEBUG','/DRW_GL3','/DRW_VULKAN','/DLIBRW_SDL2','/I'+str(rw.parents[3]),'/I'+str(sdl),
        '/I'+str(folder/'stories'),'/I'+str(folder/'stream'),'/Fo'+str(work/'Explore.obj'),folder/'Explore.cpp')
    libs=f'"{work/"Explore.obj"}" '+libs
    additions.extend(shared.compile_core(work, rw, sdl))
    rsp=work/'native.rsp'
    rsp.write_text('/errorlimit:0 /subsystem:windows /machine:x64 /opt:ref /opt:icf /manifest:embed /nologo /out:"'+str(work/'reGTA.exe')+'"\n'+
       '\n'.join(inputs)+'\nbcrypt.lib LIBCMT.LIB LIBCPMT.LIB /nodefaultlib:libvcruntime.lib VCRUNTIME.LIB /nodefaultlib:libucrt.lib UCRT.LIB OLDNAMES.LIB legacy_stdio_definitions.lib /alternatename:__imp__setjmp=__imp___intrinsic_setjmp /alternatename:strcasecmp=_stricmp /alternatename:strncasecmp=_strnicmp /alternatename:stat64i32=_stat64i32 /alternatename:stat64=_stat64 /alternatename:fstat64=_fstat64 /alternatename:lseek64=_lseeki64 /alternatename:__ms_fwprintf=fwprintf\nRE3.DIR\\RELEASE\\WIN.RES\n'+libs+'\n'+
       '\n'.join(f'"{p}"' for p in additions)+'\n')
    verify_inputs(work, ('iii', *games), symbols)
    run(args.llvm/'bin/ld.lld.exe','-flavor','link','@'+str(rsp),'@'+str(work/'inputs.rsp'),cwd=src)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--base',type=Path,required=True)
    parser.add_argument('--llvm',type=Path,required=True)
    parser.add_argument('--work',type=Path,default=work)
    parser.add_argument('--relink',action='store_true')
    args=parser.parse_args()
    args.base=args.base.resolve()
    work=args.work.resolve()
    work.mkdir(parents=True,exist_ok=True)
    if not args.relink:prepare()
    link()
