"""Build the callbacks that belong to components inside a grouped menu row."""


def patch(src):
    from .scenery_hooks import install
    install(src)
    from .view_settings import install_view_settings
    install_view_settings(src)
    native = src.parent / "plugins"

    def edit(file, before, after):
        path = src / file
        text = path.read_text(encoding="latin1")
        if isinstance(before, tuple):
            start = text.index(before[0])
            before = text[start:text.index(before[1], start)]
        if text.count(before) != 1:
            raise ValueError(f"Unexpected {file} callback: {before[:60]}")
        path.write_bytes(text.replace(before, after).encode("latin1"))

    features = "core/CollectionFeatures.h"
    edit(features, "#pragma once", '#pragma once\n#include "RncPlugin.h"')
    edit(features, 'return name && KeepPlayerOutfit() && !_stricmp(name, "playerp") ? "player" : name;',
         '''#ifdef RNC_PLUGIN_NAME
    return name;
#else
    if (!KeepPlayerOutfit()) return name;
    static const auto select = RncPlugin::resolve<const char*(*)(const char*)>("KeepOutfit","Select");
    return select ? select(name) : name;
#endif''')
    edit("control/Script4.cpp", '(CollectionFeatures::KeepPlayerOutfit()?0:1)',
         '(!strcmp(CollectionFeatures::PlayerOutfit("playerp"),"playerp")?1:0)')
    edit("renderer/Hud.cpp", ('const bool grayRim = ', '#ifdef EX_GPS'), '''CRGBA rim=RADARDISC_COLOR;
            if(CollectionFeatures::Component("e3-gray-radar-rim",false)){
                static const auto colour=RncPlugin::resolve<unsigned(*)()>("GrayRim","Colour");
                if(colour){
                    const unsigned rgba=colour();
                    rim=CRGBA(rgba>>24,(rgba>>16)&255,(rgba>>8)&255,rgba&255);
                }
            }
            Sprites[HUD_RADARDISC].Draw(rect,rim);
''')

    anim = "animation/BetaLiveAnimation.inc"
    edit(anim, "namespace BetaAnimation {", '''static const char* GangRunClip()
{
    static const auto name=RncPlugin::resolve<const char*(*)()>("GangSprint","Run");
    return name ? name() : "run_gang1";
}
namespace BetaAnimation {''')
    edit(anim, 'GetAnimation("sprint_civi", block)', 'GetAnimation(GangRunClip(), block)')
    edit(anim, 'GetAnimation(sprint ? "sprint_civi" : "run_gang1", block)',
         'GetAnimation(sprint ? GangRunClip() : "run_gang1", block)')
    edit(anim, 'fromRun = choice.sprint ? normal : fast;', 'fromRun = fast==normal ? nullptr : choice.sprint ? normal : fast;')
    edit("animation/AnimManager.cpp", 'BetaLiveSprint() ? aPlayerAnimations[ANIM_STD_RUNFAST] : "run_gang1"',
         'BetaLiveSprint() ? GangRunClip() : "run_gang1"')
    edit("animation/RpAnimBlend.cpp", ('const bool betaGangSprint = BetaLiveSprint();', 'totalLength += cycle'),
         '''float cycle = assoc->hierarchy->totalLength;
                if (BetaLiveSprint() && assoc->animId == ANIM_STD_RUN) {
                    static const auto adjust=RncPlugin::resolve<float(*)(const char*,float)>("GangSprint","Cycle");
                    if(adjust)cycle=adjust(assoc->hierarchy->name,cycle);
                }
                ''')
    edit("animation/RpAnimBlend.cpp", '#include "common.h"', '#include "common.h"\n#include "RncPlugin.h"')

    # Share the reviewed mesh converters with the Collection source build.
    # Only the owning ASI compiles these algorithms in the standalone build.
    fleet = "modelinfo/CollectionBetaFleet.inc"
    code = (src / fleet).read_text()
    glass = code[code.index("// The PC renderer"):code.index("RpAtomic *BetaAtomic")]
    glass = glass.replace("bool tint, bool esperanto)", "bool tint, bool esperanto, void (*setup)(rw::MeshHeader*))")
    (native / "GlassOrder.inc").write_text(glass.replace("header->setupIndices();", "setup(header);"))
    livery = code[code.index("bool BetaLivery"):code.index("// Handle painted")]
    (native / "VehicleLivery.inc").write_text(livery.replace("CGeneral::faststricmp", "_stricmp"))
    shell = (src / "modelinfo/BetaCarNormals.inc").read_text()
    shell = shell.replace("RpAtomicGetGeometry(atomic)", "api->geometry(atomic)")
    shell = shell.replace("GetFrameNodeName(RpAtomicGetFrame(atomic))", "api->name(atomic)")
    shell = shell.replace("CrossProduct(", "ShellCross(").replace("sum.Normalise();", "sum = sum * (1.f/sum.Magnitude());")
    (native / "ShellNormals.inc").write_text(shell)
    edit("modelinfo/VehicleModelInfo.cpp", '#include "BetaCarNormals.inc"', '#include "ModelServices.h"')
    edit(fleet, ("struct BetaFinish {", "// Handle painted"), '''struct BetaFinish {
    bool tint, lighting, body, matte;
    const char* modelName;
};

''')
    edit(fleet, ("    if (finish.lighting)", "    RpClumpForAllAtomics(model->m_clump, BetaAtomic"), '''    return mat;
}

RpAtomic *BetaAtomic(RpAtomic *atomic, void *data)
{
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    if(CollectionFeatures::BetaPackPaint())
        RpGeometryForAllMaterials(RpAtomicGetGeometry(atomic),BetaMaterial,data);
    if(finish.lighting){
        using Light = void(*)(const ModelServices&,RpAtomic*,const char*,bool);
        static const auto light=RncPlugin::resolve<Light>("VehicleLighting","Apply");
        if(light)light(modelServices(),atomic,finish.modelName,finish.body);
    }
    if(finish.tint){
        using Glass = void(*)(const ModelServices&,RpAtomic*,const char*,void(*)(rw::MeshHeader*));
        static const auto glass=RncPlugin::resolve<Glass>("DarkGlass","Apply");
        if(glass)glass(modelServices(),atomic,finish.modelName,[](rw::MeshHeader* h){h->setupIndices();});
    }
    return atomic;
}

void ApplyBetaFinish(CVehicleModelInfo *model)
{
    const bool car=model->m_vehicleType==VEHICLE_TYPE_CAR;
    const bool aircraft=model->m_vehicleType==VEHICLE_TYPE_HELI || model->m_vehicleType==VEHICLE_TYPE_PLANE ||
                        (car && model->m_handlingId==HANDLING_DODO);
    BetaFinish finish={CollectionFeatures::Component("beta-dark-glass",false),CollectionFeatures::BetaVehicleLighting(),
                       car,aircraft,model->GetModelName()};
    if(!finish.tint && !finish.lighting && !CollectionFeatures::BetaPackPaint())return;
''')
    edit("vehicles/Automobile.cpp", 'const int roadScale = CollectionFeatures::BetaVehicleLighting() ? 2 : 1;',
         '''static const auto scale=RncPlugin::resolve<int(*)()>("VehicleLighting","RoadScale");
            const int roadScale=CollectionFeatures::BetaVehicleLighting() && scale ? scale() : 1;''')
    edit("vehicles/Vehicle.cpp", ("const bool flashing = m_bSirenOrAlarm", "float lighting = CPointLights"),
         '''static const auto source=RncPlugin::resolve<float(*)(bool,bool)>("VehicleLighting","Beacon");
        const float height=source && CollectionFeatures::BetaVehicleLighting() ?
            source(m_bSirenOrAlarm,GetModelIndex()==MI_POLICE || GetModelIndex()==MI_ENFORCER) : 0.f;
        const bool flashing=height!=0.f;
        const CVector beacon=coors+GetUp()*height;
        ''')
    edit("renderer/Renderer.cpp", ("    auto up = vehicle->GetUp();", "    rw::d3d::setCarLightPlane(plane,"),
         '''    using Plane = void(*)(const CVector&,const CVector&,const CVector&,const CVector&,float,const RwRGBA&,float*);
    static const auto setup=RncPlugin::resolve<Plane>("VehicleLighting","Plane");
    if(!setup)return;
    auto& box=vehicle->GetColModel()->boundingBox;
    float plane[12];
    setup(vehicle->GetUp(),vehicle->GetRight(),vehicle->GetPosition(),box.GetSize(),box.min.z,
          CVehicleModelInfo::ms_vehicleColourTable[vehicle->m_currentColour1],plane);
''')

    # A model's light response and its D3D shader live in the same provider.
    # The renderer retains ownership of its device and shader handles.
    point = "renderer/PointLights.cpp"
    edit(point, '#include "PointLights.h"', '#include "PointLights.h"\n#include "RncPlugin.h"')
    edit(point, ("    int emitter = -1;", "for(i = 0; i < NumLights; i++){"),
         '''    using Match = int(*)(const CRegisteredPointLight*,int,const CVector&,float&);
    using Adjust = void(*)(bool,float,float&,float&,float&);
    static const auto match=RncPlugin::resolve<Match>("VehicleLighting","Emitter");
    static const auto adjust=RncPlugin::resolve<Adjust>("VehicleLighting","Adjust");
    float fill=1.f;
    const int emitter=beacon && match ? match(aLights,NumLights,*beacon,fill) : -1;
    ''')
    edit(point, ("                            if (i == emitter) {", "                            AddAnExtraDirectionalLight"),
         '                            if(emitter>=0 && adjust)adjust(i==emitter,fill,r,b,intensity);\n')

    d3d = (src.parent / "vendor/librw/src/d3d").resolve()
    (native / "VehicleShaders.inc").write_bytes((d3d / "BetaCarShaders.inc").read_bytes())
    edit(d3d / "d3drender.cpp", '''    bodyShader = createVertexShader((void*)carCode);
    bodyEnvShader = createVertexShader((void*)carEnvCode);''', '')
    pipeline = d3d / "BetaCarPipeline.inc"
    edit(pipeline, '#include "BetaCarShaders.inc"', 'static bool (*acceptBody)(const char*);')
    edit(pipeline, 'const float *params, Texture *texture)\n{', '''const float *params, Texture *texture,
                      const void* (*shader)(bool), bool (*accept)(const char*))
{
    acceptBody=accept;
    if (shader) {
        if (!bodyShader) bodyShader=createVertexShader((void*)shader(false));
        if (!bodyEnvShader) bodyEnvShader=createVertexShader((void*)shader(true));
    }''')
    edit(pipeline, ('    if (!_strnicmp(name, "wheel", 5)', '    // Untextured primary'),
         '    if (!acceptBody || !acceptBody(name)) return normal;\n')
    edit("renderer/Renderer.cpp", "void setCarLightPlane(const float*, Texture*);",
         "void setCarLightPlane(const float*, Texture*, const void*(*)(bool)=nullptr, bool(*)(const char*)=nullptr);")
    edit("renderer/Renderer.cpp",
         '    rw::d3d::setCarLightPlane(plane, CVehicleModelInfo::ms_colourTextureTable[vehicle->m_currentColour1]);',
         '''    static const auto code=RncPlugin::resolve<const void*(*)(bool)>("VehicleLighting","Shader");
    static const auto use=RncPlugin::resolve<bool(*)(const char*)>("VehicleLighting","Body");
    rw::d3d::setCarLightPlane(plane,CVehicleModelInfo::ms_colourTextureTable[vehicle->m_currentColour1],code,use);''')
