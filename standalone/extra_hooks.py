"""Adapt game events to the standalone native module ABI."""
import re
from . import redux


def vehicle_callbacks(src):
    # Compile the tested equations once in the mod. Generate matching typed
    # adapters for the engine from those same declarations.
    plugin = src.parent / "plugins"
    policies = []
    for name in ("VehiclePhysics.h", "VehicleDynamics.h"):
        path = src / "core" / name
        text = path.read_text()
        policies.append(text.replace('#include "VehiclePhysics.h"', '').replace('#pragma once', ''))
        exports = []
        def bridge(match):
            result, fn, args, body = match.groups()
            types = ", ".join(a.rsplit(" ", 1)[0] for a in args.split(", "))
            values = ", ".join(a.rsplit(" ", 1)[1] for a in args.split(", "))
            symbol = "Rnc" + fn
            exports.append(f'extern "C" __declspec(dllexport) {result} {symbol}({args}) '
                           f'{{ return {fn}({values}); }}')
            return f'''inline {result} {fn}({args})
{{
    static const auto policy = RncPlugin::resolve<{result}(*)({types})>("VehicleDynamics","{symbol}");
    if (!policy) return {{}};
    return policy({values});
}}'''
        host, count = re.subn(r"inline (\w+) (\w+)\(([^)]*)\)\n(\{.*?\n\})", bridge, text, flags=re.S)
        if count != (9 if name == "VehiclePhysics.h" else 3):
            raise ValueError(f"Unexpected vehicle policies in {name}: {count}")
        if name == "VehiclePhysics.h":
            # Keep the four simulation values in the host's per-car storage.
            # Every operation on them lives with the behaviour provider.
            def tyre(match):
                result, fn, args, const = match.groups()
                inputs = args.split(", ") if args else []
                types = [arg.rsplit(" ", 1)[0] for arg in inputs]
                values = [arg.rsplit(" ", 1)[1] for arg in inputs]
                state = ("const " if const else "") + "Tyre&"
                symbol = "RncTyre_" + fn
                signature = ", ".join([state + " tyre", *inputs])
                exports.append(f'RNC_EXPORT {result} {symbol}({signature}) '
                               f'{{ return tyre.{fn}({", ".join(values)}); }}')
                return f'''    {result} {fn}({args}){const or ""} {{
        using Function = {result}(*)({", ".join([state, *types])});
        static auto policy = RncPlugin::resolve<Function>("VehicleDynamics","{symbol}");
        return policy ? policy({", ".join(["*this", *values])}) : {result}();
    }}'''
            host, methods = re.subn(
                r"^    (float|int|bool) (\w+)\(([^)]*)\)( const)?\s*\{(?:[^\n]*?\}|\n[\s\S]*?^    \})",
                tyre, host, flags=re.M)
            if methods != 6:
                raise ValueError(f"Unexpected tyre method count: {methods}")
        path.write_text('#include "RncPlugin.h"\n' + host)
        policies.append("namespace VehicleDynamics {\n" + "\n".join(exports) + "\n}")
    (plugin / "VehiclePolicies.inc").write_text("\n".join(policies))
    vehicle_state(src, plugin)


def patch_extra(src):
    def edit(file, before, after, count=1):
        target = src / file
        text = target.read_text(encoding="latin1")
        if text.count(before) != count:
            raise ValueError(f"Expected {count} copies of {before[:60]!r} in {file}")
        target.write_bytes(text.replace(before, after).encode("latin1"))

    def replace_body(file, start, end, body):
        text = (src / file).read_text(encoding="latin1")
        pos = text.index(start)
        edit(file, text[pos:text.index(end, pos)], body)

    for unit in ("core/main.cpp", "extras/PauseBackdrop.cpp", "core/Camera.cpp",
                 "renderer/Coronas.cpp", "core/Radar.cpp", "extras/BuskerHost.cpp"):
        path = src / unit
        path.write_bytes(b'#include "RncPlugin.h"\n' + path.read_bytes())

    for key in ("beta-scene-skip", "beta-credits"):
        edit("core/CollectionFeatures.h", f'BetaStory() && Component("{key}", false)',
             f'Component("{key}", false)')
    # Always deliver cancellation to the ASI, including a queued first-tick tap.
    edit("core/main.cpp", "if (StorySceneSkip::Enabled()) StorySceneSkip::Tick();",
         "StorySceneSkip::Tick();")
    replace_body("core/main.cpp", "    static bool armed = false;", "} // namespace StorySceneSkip",
                 '''    static const auto advance = RncPlugin::resolve<bool(*)(bool,bool,bool)>("SceneSkip","Advance");
    const bool ready = CollectionFeatures::BetaSceneSkip() && ScriptCameraLocked();
    CPad* pad = CPad::GetPad(0);
    const bool pressed = ready && !active && (pad->GetCrossJustDown() || pad->GetLeftMouseJustDown() ||
                                                pad->GetEnterJustDown() || pad->GetCharJustDown(' '));
    const bool next = advance && advance(active,ready,pressed);
    if (next != active) Re3DialogueReset();
    active = next;
}
''')
    edit("core/Camera.cpp", "float shakeOffset = noCameraShake ? 0.0f : shakeStrength*0.1f;",
         '''float shakeOffset = shakeStrength*0.1f;
    if (noCameraShake) {
        static const auto adjust = RncPlugin::resolve<float(*)(float)>("NoCameraShake","CameraOffset");
        if (adjust) shakeOffset = adjust(shakeOffset);
    }''')
    edit("core/Radar.cpp", "if (blink && !gta2k::ObjectiveBlipOn(CTimer::GetTimeInMillisecondsPauseMode())) return;",
         '''if (blink) {
        static const auto draw = RncPlugin::resolve<bool(*)(unsigned)>("BlinkingBlips","DrawObjective");
        if (draw && !draw(CTimer::GetTimeInMillisecondsPauseMode())) return;
    }''', 2)
    unit = "renderer/Coronas.cpp"
    edit(unit, "for(i = 0; !noLightStreaks && i < NUMCORONAS; i++){", '''int trailCount = NUMCORONAS;
    if (noLightStreaks) {
        static const auto trails = RncPlugin::resolve<int(*)(int)>("NoLightStreaks","TrailCount");
        if (trails) trailCount = trails(trailCount);
    }
    for(i = 0; i < trailCount; i++){''')
    # The extended pool has 2,000 slots. Keep stable indices and original
    # first-free allocation, but never scan the empty tail for live lights.
    edit(unit, "static uint32 lastPositionFrame[NUMCORONAS];",
         "static uint32 lastPositionFrame[NUMCORONAS];\nstatic int coronaEnd;")
    edit(unit, "CCoronas::Init(void)\n{", "CCoronas::Init(void)\n{\n\tcoronaEnd = 0;")
    edit(unit, "aCoronas[i].id = id;", "aCoronas[i].id = id;\n\tif(i >= coronaEnd) coronaEnd = i + 1;")
    edit(unit, "aCoronas[i].Update();",
         "aCoronas[i].Update();\n\twhile(coronaEnd && !aCoronas[coronaEnd-1].id) --coronaEnd;")
    # Keep zero-ID sentinel behavior for both lookup callers.
    lookup = "for(i = 0; i < NUMCORONAS; i++)\n\t\tif(aCoronas[i].id == id)\n\t\t\tbreak;\n\n\tif(i == NUMCORONAS)"
    edit(unit, lookup, "const int searchEnd = id ? coronaEnd : NUMCORONAS;\n\t" +
         lookup.replace("NUMCORONAS", "searchEnd"), 2)
    for scan in ("for(i = 0; i < NUMCORONAS; i++)\n\t\tif(aCoronas[i].id != 0)",
                 "for(int i = 0; i < NUMCORONAS; ++i){", "for(j = 0; j < NUMCORONAS; ++j){",
                 "if(j == NUMCORONAS)", "for(i = 0; i < NUMCORONAS; i++)\n\t\t\taCoronas[i].renderReflection"):
        edit(unit, scan, scan.replace("NUMCORONAS", "coronaEnd"))
    edit(unit, "for(i = 0; i < NUMCORONAS; i++){", "for(i = 0; i < coronaEnd; i++){", 2)
    edit(unit, "i < trailCount;", "i < trailCount && i < coronaEnd;")
    edit(unit, "flareFade = BetaHeadlightFade(totalFade, lamp.someAngle, distance,",
         '''static const auto fade = RncPlugin::resolve<int(*)(int,float,float,float,float)>("HeadlightFlares","Fade");
                    flareFade = !fade ? 0 : fade(totalFade, lamp.someAngle, distance,''')
    replace_body(unit, "    switch(fixtureModel[i]){", '#include "BetaHeadlightFlares.h"', '''    using Fixture = void(*)(int,bool,bool,bool,float&,float&,bool&,bool&,bool&);
    static const auto fixture = RncPlugin::resolve<Fixture>("LightGlows","Fixture");
    BetaGlow glow = unchanged;
    const auto kind = alphaCoronaClasses[i];
    if (fixture) fixture(fixtureModel[i], CinemaEvening(), kind == Re3LightKind::Traffic,
        kind == Re3LightKind::Vehicle || kind == Re3LightKind::Rear,
        glow.size,glow.intensity,glow.blue,glow.warm,glow.billboard);
    return glow;
}

''')
    unit = "extras/PauseBackdrop.cpp"
    replace_body(unit, "    const int limits[]", "namespace PauseBackdrop {", '''    if (!CollectionFeatures::FusionFixes()) return 0;
    static const auto limit = RncPlugin::resolve<int(*)(unsigned)>("FusionFix","FrameLimit");
    return limit ? limit(menuRate) : 0;
}

float Scale(signed char value)
{
    if (!CollectionFeatures::FusionFixes()) return 1.f;
    static const auto scale = RncPlugin::resolve<float(*)(int)>("FusionFix","UiScale");
    return scale ? scale(value) : 1.f;
}
}

''')
    replace_body(unit, "    const int w = raster->width", "void CopyScene", '''    using Fn = void(*)(const unsigned char*,int,unsigned char*,int,int,int);
    static const auto filter = RncPlugin::resolve<Fn>("FusionFix","Filter");
    if (filter) filter(static_cast<const unsigned char*>(input.pBits),input.Pitch,output,
                       raster->stride,raster->width,raster->height);
}

''')
    unit = "extras/BuskerHost.cpp"
    replace_body(unit, "        CampaignBuskerStart(", "    }();", '''        using Start = const Re3BuskerService*(*)(const wchar_t*,bool);
        const auto start = RncPlugin::resolve<Start>("StreetMusicians","Start");
        return start ? start(std::filesystem::current_path().c_str(),CollectionFeatures::LinkedBeta()) : nullptr;
''')
    # Keep the borrowed service interface in the host, move its implementation
    # outside the engine source glob. Resolve includes relative to the original.
    module = src / "extras/collection-buskers/val/BuskerModule.cpp"
    module.rename(module.with_name("StreetPerformance.inc"))
    vehicle_callbacks(src)
    fusion_callbacks(src)
    redux.patch(src)


def fusion_callbacks(src):
    from .plugin_hooks import edit
    for name in ("renderer/Draw.cpp", "renderer/Renderer.cpp", "core/Timer.cpp", "core/IntroMovie.cpp"):
        path = src / name
        path.write_bytes(b'#include "RncPlugin.h"\n' + path.read_bytes())
    edit(src / "core/Camera.cpp",
         (('\t\tGenerationDistMultiplier = Min(70.0f / CDraw::GetFOV()', '\n\t}'),
          '''        using Lod=void(*)(float,float,float&,float&);
        static auto adjust=RncPlugin::resolve<Lod>("FusionFix","Lod");
        if(adjust)adjust(CDraw::GetFOV(),CDraw::GetAspectRatio(),GenerationDistMultiplier,LODDistMultiplier);'''))
    edit(src / "renderer/Draw.cpp",
         (('\t// Original aperture:', '\n}'), '''    CutsceneFrame result{1,0,0,0};
    using Fit=void(*)(float,float&,float&,float&,float&);
    static auto fit=RncPlugin::resolve<Fit>("FusionFix","Fit");
    if (fit)fit(aspect,result.zoom,result.side,result.top,result.bottom);
    return result;'''))
    edit(src / "core/IntroMovie.cpp",
         ('if (pixelAspect > 0) displayWidth /= float(pixelAspect);',
          '''static auto width=RncPlugin::resolve<float(*)(float,double)>("FusionFix","MovieWidth");
        if(width)displayWidth=width(displayWidth,pixelAspect);'''))
    edit(src / "core/Timer.cpp",
         (('\thudTimeFraction += ms_fRenderTimeStep', '\n\thudTimeFraction -= hudFrameMs;'),
          '''    static auto step=RncPlugin::resolve<unsigned(*)(double&,float)>("FusionFix","HudStep");
    hudFrameMs=step ? step(hudTimeFraction,ms_fRenderTimeStep) : 0;'''),
         ('\thudTimeFraction -= hudFrameMs;', ''),
         ('    return CollectionFeatures::FusionFixes() ? GetTimeInMilliseconds() - GetPreviousTimeInMilliseconds() : GetTimeStepInMilliseconds();',
          '''    if(CollectionFeatures::FusionFixes()) {
        static auto delta=RncPlugin::resolve<unsigned(*)(unsigned,unsigned)>("FusionFix","ScriptStep");
        if(delta)return delta(GetTimeInMilliseconds(),GetPreviousTimeInMilliseconds());
    }
    return GetTimeStepInMilliseconds();'''))
    # The host projects the camera into its own sector coordinates. Pass the
    # resulting five positions by value to the provider for hull construction.
    render = src / "renderer/Renderer.cpp"
    code = render.read_text("latin1")
    body = code[code.index('\t// A cutscene camera can have an invalid basis'):code.index('\n}\n\nvoid\nCRenderer::ScanWorld(void)')]
    body_asi = body.replace("RwV2d", "Point").replace("std::copy(hull, hull+n, poly);",
                                                     "std::memcpy(output,hull,sizeof(Point)*n);")
    (src.parent / "plugins/SectorHull.inc").write_text(body_asi)
    edit(render, (body, '''    using Hull=int(*)(const void*,void*);
    static auto hull=RncPlugin::resolve<Hull>("FusionFix","SectorHull");
    return hull && sizeof(RwV2d)==2*sizeof(float) ? hull(points,poly) : 3;'''))


def vehicle_state(src, plugin):
    from .plugin_hooks import edit
    core = src / "core"
    # The host and plugin share the POD layout, never an allocator or CRT
    # environment. Pass the selected settings path into the plugin explicitly.
    options = (core / "VehicleSettings.inc").read_text()
    layout = options[options.index("struct Options {"):options.index("static const Options& Config")]
    layout = re.sub(r", (\w+) = Level\(", r";\n    float \1 = Level(", layout)
    fields = re.sub(r"\s*=\s*[^;]+;", ";", layout)
    if fields.count(";") != 36:
        raise ValueError("Unexpected vehicle configuration layout")
    (core / "VehicleSettings.inc").write_text(fields + '''
static const Options& Config() {
    using Read=const Options*(*)(const char*);
    static auto read=RncPlugin::resolve<Read>("VehicleDynamics","RncSettings");
    static const Options off{};
    static const std::string ini=[] { auto p=getenv("GTA_COLLECTION_DYNAMICS_INI"); return std::string(p ? p : ""); }();
    const auto* settings=read ? read(ini.c_str()) : nullptr;
    return settings ? *settings : off;
}
''')
    options = options.replace('static const char* Settings() { return getenv("GTA_COLLECTION_DYNAMICS_INI"); }',
                              'static std::string ini;\nstatic const char* Settings() { return ini.empty() ? nullptr : ini.c_str(); }')
    options = options.replace("Max(0,", "std::max(0,")
    options = options.replace("// Read once for this player process. ", "// ")
    options = options.replace("static const Options opts;", "static Options opts;\n    ReloadOptions(opts);")
    options = options.replace("static const Options& Config()", "static void ReloadOptions(Options&);\nstatic const Options& Config()")
    path = core / "VehicleDynamics.inc"
    code = path.read_text()
    tune = code[code.index("static Class Category"):code.index("struct Mesh")]
    handling = (src / "vehicles/HandlingMgr.h").read_text("latin1")
    enum = handling[handling.index("enum tVehicleType"):handling.index("enum tField")]
    tune = (tune.replace("static Class Category(CVehicle& car)", "static Class Category(int identifier,float mass,bool van)")
                .replace("car.pHandling->nIdentifier", "identifier")
                .replace("car.pHandling->Flags & HANDLING_IS_VAN", "van")
                .replace("car.m_fMass", "mass")
                .replace("static Tune Tuning(CVehicle& car, Class& type)",
                         "RNC_EXPORT Tune RncTune(int identifier,float mass,bool van,int model,const char* name,Class& type)")
                .replace("type = Category(car);", "type = Category(identifier,mass,van);")
                .replace("auto name = CModelInfo::GetModelInfo(car.GetModelIndex())->GetModelName();", "")
                .replace("int(car.GetModelIndex())", "model").replace("ARRAY_SIZE(names)", "std::size(names)"))
    (plugin / "VehicleConfiguration.inc").write_text(enum + options + "\n" + tune)
    edit(path, (("static Class Category", "struct Mesh"), '''static Tune Tuning(CVehicle& car,Class& type)
{
    using Choose=Tune(*)(int,float,bool,int,const char*,Class&);
    static auto choose=RncPlugin::resolve<Choose>("VehicleDynamics","RncTune");
    if(!choose){type=Off;return {};}
    Config();
    const auto model=car.GetModelIndex();
    return choose(car.pHandling->nIdentifier,car.m_fMass,(car.pHandling->Flags&HANDLING_IS_VAN)!=0,
                  model,CModelInfo::GetModelInfo(model)->GetModelName(),type);
}

'''),
         (('    const auto alpha = RpMaterialGetColor(mat)->alpha;', '\n}'), '''    static auto glazing=RncPlugin::resolve<bool(*)(unsigned,const char*)>("VehicleDynamics","RncGlazing");
    auto* tex=RpMaterialGetTexture(mat);
    return glazing && glazing(RpMaterialGetColor(mat)->alpha,tex ? RwTextureGetName(tex) : nullptr);'''))
    motion = core / "VehicleMotion.inc"
    edit(motion, (('    if(status == WHEEL_STATUS_BURST && Config().flat)', '\n}'),
                  '''    using Apply=bool(*)(const Tyre&,Class,int,bool,bool,bool,char,float,int,bool,float,float&,float&,float&);
    static auto apply=RncPlugin::resolve<Apply>("VehicleDynamics","RncWheel");
    if(apply && apply(s.tyres[i],s.type,i,status==WHEEL_STATUS_BURST,s.broken[i],PlayerCar(car),
        car.pHandling->Transmission.nDriveType,s.spin,s.slippingSide,s.burnout,CTimer::GetTimeStep(),thrust,brake,grip))
        status=WHEEL_STATUS_OK;'''),
         (('    buffer.copy->lock(rw::Geometry::LOCKVERTICES);', '    buffer.copy->unlock();'),
          '''    using Deform=void(*)(const Tyre&,const void*,void*,int,float,float);
    static auto deform=RncPlugin::resolve<Deform>("VehicleDynamics","RncDeform");
    if(!deform || sizeof(*src)!=3*sizeof(float))return original;
    buffer.copy->lock(rw::Geometry::LOCKVERTICES);
    deform(tyre,src,dst,original->numVertices,up.y,up.z);
'''),
         (('    char name[48];', '\n}'), '''    static auto allowed=RncPlugin::resolve<bool(*)(const char*)>("VehicleDynamics","RncBreakable");
    return allowed && allowed(CModelInfo::GetModelInfo(obj.GetModelIndex())->GetModelName());'''))
