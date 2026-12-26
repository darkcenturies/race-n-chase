"""Replace integrated effects with calls into the selected folder's ASI."""
from tools.collection.prepare_re3 import replace_once


def edit(path, *changes):
    code = path.read_text("latin-1")
    for old, new in changes:
        if isinstance(old, tuple):
            start = code.index(old[0])
            old = code[start:code.index(old[1], start)]
        code = replace_once(code, old, new)
    path.write_bytes(code.encode("latin-1"))


def geometry(src, native):
    model = src / "modelinfo"
    # Compile the original model converters in the plugin. Route engine-owned
    # resources through the same instance of RenderWare as the streaming code.
    (src / "core/ModelServices.h").write_bytes((native / "ModelServices.h").read_bytes())
    (native / "ModelServices.h").unlink()
    stands = (model / "BetaStands.inc").read_text()
    stands = stands[:stands.index("    if (g->numVertices == 312")] + stands[stands.index("    if (g->numVertices != 227"):]
    stands = stands.replace(' || !BetaPress::Enabled("beta-bagels")', '')
    magazine = (model / "BetaMagazine.inc").read_text()
    magazine = magazine.replace('!BetaPress::Enabled("beta-donkey-magazine") ||', '')
    magazine = magazine.replace('!BetaStands::uses(cover, "donkeymag")',
                                '!cover || !cover->texture || _stricmp(cover->texture->name,"donkeymag")')
    magazine = magazine[:magazine.index("    auto *texture = RwTextureCreate")] + (
        '    api->setImage(cover,raster,"beta_donkey");\n#endif\n}\n}\n')
    plates = (model / "BetaPlates.inc").read_text()
    donor = plates[plates.index("static RwTexture *source()"):plates.index("struct Tile")]
    plates = plates[:plates.index("static RwTexture *source()")] + plates[plates.index("struct Tile"):]
    for name, code in {
        "Cart": stands, "Magazine": magazine, "Plates": plates,
        "Paint": (model / "BetaSpace.inc").read_text(), "Trim": (model / "BetaYakuza.inc").read_text(),
    }.items():
        for old, new in {
            "CGeneral::faststricmp": "_stricmp",
            "RwTextureGetName(m->texture)": "m->texture->name",
            "RwTextureGetName(texture)": "texture->name",
            "GetFrameNodeName(RpAtomicGetFrame(a))": "api->name(a)",
            "GetFrameNodeName(RpAtomicGetFrame(atomic))": "api->name(atomic)",
            "RpAtomicGetGeometry": "api->geometry", "RpGeometryCreate": "api->createGeometry",
            "RpAtomicSetGeometry": "api->attach", "RpClumpForAllAtomics": "api->visit",
            "RpMaterialSetTexture": "api->assign", "RpMaterialSetColor": "api->colour",
            "rw::Material::create()": "api->createMaterial()",
            "m->clone()": "api->cloneMaterial(m)", "mat->clone()": "api->cloneMaterial(mat)",
            "g->matList.appendMaterial(": "api->append(g,",
            "g->destroy()": "api->dropGeometry(g)", "plain->destroy()": "api->dropMaterial(plain)",
            "copy->destroy()": "api->dropMaterial(copy)", "trim->destroy()": "api->dropMaterial(trim)",
            "g->calculateBoundingSphere()": "api->bounds(g)", "g->lock(": "api->lock(g,",
            "g->unlock()": "api->unlock(g)", "source->toImage()": "api->readImage(source)",
            "image->convertTo32();": "", "rw::Image::create(": "api->createImage(",
            "if (out) out->allocate();": "", "rw::Raster::createFromImage(": "api->createRaster(",
            "out->destroy()": "api->dropImage(out)", "image->destroy()": "api->dropImage(image)",
            "NUM_FIRST_MATERIALS": "api->primaryLimit", "NUM_SECOND_MATERIALS": "api->secondaryLimit"
        }.items():
            code = code.replace(old, new)
        (native / (name + ".inc")).write_text(code)
    edit(model / "SimpleModelInfo.cpp",
         ('#include "BetaStands.inc"\n#include "BetaMagazine.inc"', '#include "ModelServices.h"'),
         (('    BetaStands::apply(', '\tm_atomics[n] = atomic;'), '''    auto applyModel = [&](const char* id,const char* stem) {
        if (BetaPress::Enabled(id))
            if (auto fn=RncPlugin::resolve<ModelHook>(stem,"Apply"))
                fn(modelServices(),GetModelName(),atomic,n);
    };
    applyModel("beta-bagels","Bagels");
    applyModel("beta-gold-bullion","GoldBullion");
    applyModel("beta-donkey-magazine","Magazine");
'''))
    edit(model / "VehicleModelInfo.cpp",
         ('#include "BetaYakuza.inc"\n#include "BetaPlates.inc"\n#include "BetaSpace.inc"',
          '#include "ModelServices.h"\nnamespace PlateSource {\n' + donor + '}'),
         (('    if (!CGeneral::faststricmp(GetModelName(), "yakuza") && BetaPress::Enabled(', '\tSetAtomicRenderCallbacks();'),
          '''    auto applyVehicle = [&](const char* id,const char* stem) {
        if (BetaPress::Enabled(id))
            if (auto fn=RncPlugin::resolve<VehicleHook>(stem,"Apply"))
                fn(modelServices(),GetModelName(),clump,PlateSource::source);
    };
    applyVehicle("beta-yakuza-trim","YakuzaTrim");
    applyVehicle("beta-lc-plates","LibertyPlates");
    applyVehicle("beta-space-paint","SpacePaint");
'''))


def shaders(src, native):
    extras = src / "extras"
    pre, blast = (extras / "BetaAO.inc").read_text().split("const DWORD blastCode")
    (native / "OcclusionCode.inc").write_text(pre)
    (native / "BlastCode.inc").write_text("const DWORD blastCode" + blast)
    edit(extras / "BetaAO.h",
         ('#include "BetaAO.inc"', ''),
         ('    auto* device = rw::d3d::d3ddevice;\n    if (!device || desc.',
          '''    static auto shaderCode = RncPlugin::resolve<const DWORD*(*)(bool)>("AmbientOcclusion","Shader");
    auto* device = rw::d3d::d3ddevice;
    if (!device || desc.'''),
         ('    if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET,',
          '''    // A standalone explosion light still needs depth when the AO plugin is absent.
    if (!shaderCode) return !CollectionFeatures::BetaAmbientOcclusion();
    if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET,'''),
         ('bool Supported()\n{', 'bool Supported()\n{\n    if (!RncPlugin::available("e3-ambient-occlusion")) return false;'),
         ('CreatePixelShader(occlusionCode,', 'CreatePixelShader(shaderCode(false),'),
         ('CreatePixelShader(resolveCode,', 'CreatePixelShader(shaderCode(true),'),
         ('if (!blastShader) d->CreatePixelShader(blastCode, &blastShader);',
          '''static auto blastCode=RncPlugin::resolve<const DWORD*(*)()>("BlastLight","Shader");
            if (!blastShader && blastCode) d->CreatePixelShader(blastCode(), &blastShader);'''))
    edit(extras / "BetaVisuals.inc",
         ('#include "BetaGrade.inc"', ''), ('#include "BetaTiles.inc"', ''),
         ('if (!betaGrade) betaGrade =', '''static auto grade=RncPlugin::resolve<const BYTE*(*)(bool)>("ColorFilter","Shader");
            if(!grade) return false;
            if (!betaGrade) betaGrade ='''),
         ('const_cast<BYTE*>(e3Code)', 'const_cast<BYTE*>(grade(false))'),
         ('const_cast<BYTE*>(cloudCode)', 'const_cast<BYTE*>(grade(true))'),
         ('if (enabled && !betaTileShader)\n', '''static auto tiles=RncPlugin::resolve<const BYTE*(*)()>("LitTiles","Shader");
        if(enabled && !tiles)return false;
        if (enabled && !betaTileShader)
'''), ('const_cast<BYTE*>(tileCode)', 'const_cast<BYTE*>(tiles())'))


def patch(src):
    native = src.parent / "plugins"
    geometry(src, native)
    shaders(src, native)
    gameplay(src)
    hud(src, native)
    services(src, native)


def gameplay(src):
    core = src / "core"
    edit(core / "BetaPress.h",
         ('#include "CollectionFeatures.h"', '#include "CollectionFeatures.h"\n#include "RncPlugin.h"'),
         ('CollectionFeatures::LinkedBeta() && CollectionFeatures::Component(id, false);',
          'CollectionFeatures::LinkedBeta() && CollectionFeatures::Component(id, false) && RncPlugin::available(id);'),
         ('return held && speed > .95f ? .95f : speed;', '''if(!held)return speed;
    static auto walk=RncPlugin::resolve<float(*)(float,bool)>("PlayerWalk","WalkTarget");
    return walk ? walk(speed,held) : speed;'''),
         (('    return speed2 <', '\n}'), '''    static auto eligible=RncPlugin::resolve<bool(*)(float,float,float)>("PoliceDoorCover","Eligible");
    return eligible && eligible(speed2,forward,distance2);'''),
         (('        const unsigned age =', '\n    }'), '''        static auto sample=RncPlugin::resolve<float(*)(unsigned)>("WeaponRecoil","Sample");
        return active && sample ? sample(now-when) : 0.f;'''))
    edit(core / "BetaArm.inc",
         ('const float motion[] = {.073f, .141f, .105f};',
          '''static auto angle=RncPlugin::resolve<float(*)(int,float)>("WeaponRecoil","Angle");
        if (!angle) return;'''),
         ('motion[j] * strength', 'angle(j,strength)'))
    edit(core / "BetaCover.inc", (('struct Stop {', 'static bool suitable'), ''),
         (('    stops[next++', '    return true;'), '''    static auto start=RncPlugin::resolve<void(*)(int,int,int,unsigned)>("PoliceDoorCover","Begin");
    if (!start) return false;
    start(CPools::GetPedRef(ped),CPools::GetVehicleRef(car),door,CTimer::GetTimeInMilliseconds());
'''),
         (('    for (auto &s:', '\n}'), '''    if (!BetaPress::Doors()) return false;
    using Query=bool(*)(void*,int,int,float&,float&,float&);
    static auto hold=RncPlugin::resolve<bool(*)(int,unsigned,void*,Query)>("PoliceDoorCover","Hold");
    return hold && hold(CPools::GetPedRef(ped),CTimer::GetTimeInMilliseconds(),ped,
        [](void* context,int ref,int door,float& side,float& forward,float& z) {
            auto* ped=static_cast<CPed*>(context);
            auto* car=CPools::GetVehicle(ref);
            if(!suitable(ped,car,eDoors(door)))return false;
            const auto v=ped->GetPosition()-car->GetPosition();
            side=DotProduct(v,car->GetRight())*(door==DOOR_FRONT_LEFT?-1.f:1.f);
            forward=DotProduct(v,car->GetForward());
            z=v.z;
            return true;
        });'''))
    edit(src / "peds/PlayerPed.cpp",
         ('return group == ASSOCGRP_PLAYER && BetaPress::Walk() ? ASSOCGRP_GANG1 : group;',
          '''if (!BetaPress::Walk()) return group;
    static auto walk=RncPlugin::resolve<int(*)(int,int,int)>("PlayerWalk","WalkGroup");
    return walk ? AssocGroupId(walk(group,ASSOCGRP_PLAYER,ASSOCGRP_GANG1)) : group;'''),
         (('if (weapon->m_eWeaponState != WEAPONSTATE_RELOADING && weapon->m_nAmmoInClip > 0 &&',
           'CAnimBlendAssociation* newReloadAssoc ='), '''using Choose=int(*)(bool,unsigned,unsigned,unsigned,int,int,int,int,int,int);
        static auto choose=RncPlugin::resolve<Choose>("ManualReload","ReloadAnimation");
        if(choose) {
            const int anim=choose(weapon->m_eWeaponState==WEAPONSTATE_RELOADING,
                weapon->m_nAmmoInClip,weaponInfo->m_nAmountofAmmunition,weapon->m_nAmmoTotal,
                weaponInfo->m_AnimToPlay,ANIM_STD_WEAPON_HGUN_BODY,ANIM_STD_WEAPON_AK_BODY,
                ANIM_STD_HGUN_RELOAD,ANIM_STD_AK_RELOAD,Re3ViceCityGunReload(weaponInfo->m_AnimToPlay));
            if(anim>=0 && anim!=ANIM_STD_NUM) {
                const auto reloadAnim=AnimationId(anim);
                '''))
    edit(src / "audio/AudioLogic.cpp",
         (('const auto hornIndex = params.m_nIndex', 'm_sQueueSample.m_nCounter = 4;'),
          '''auto hornIndex = params.m_nIndex;
                if(BetaPress::Enabled("beta-manana-horn")) {
                    static auto horn=RncPlugin::resolve<int(*)(int,int,int)>("MananaHorn","HornIndex");
                    if(horn)hornIndex=horn(hornIndex,MI_MANANA-MI_FIRST_VEHICLE,MI_CORPSE-MI_FIRST_VEHICLE);
                }
                '''))
    edit(src / "renderer/Particle.cpp",
         (('        pParticle->m_fSize *= type==PARTICLE_BLOOD', '\n    }'),
          '''        static auto particle=RncPlugin::resolve<void(*)(bool,float&,float&)>("BloodSplatter","Particle");
        float velocity=1.f;
        if(particle)particle(type==PARTICLE_BLOOD,pParticle->m_fSize,velocity);
        pParticle->m_vecVelocity*=velocity;'''),
         (('const bool splash = BetaPress::Blood();', '\n                                    {'),
          '''float width=.1f,length=-.1f;
                                    bool splash=randVal==5;
                                    if(BetaPress::Blood()) {
                                        static auto pool=RncPlugin::resolve<bool(*)(int,float&,float&)>("BloodSplatter","Pool");
                                        if(pool)splash=pool(randVal,width,length);
                                    }
                                    if(splash)'''),
         ('splash ? .155f : .1f, 0.f, 0.f, splash ? -.12f : -.1f,', 'width,0.f,0.f,length,'))
    edit(src / "weapons/Explosion.cpp",
         (('const int duration = (explosion.m_ExplosionType==EXPLOSION_CAR', 'BetaPress::submit('),
          '''static auto flash=RncPlugin::resolve<float(*)(bool,int,float)>("BlastLight","Power");
                const float power=flash ? flash(explosion.m_ExplosionType==EXPLOSION_CAR ||
                    explosion.m_ExplosionType==EXPLOSION_CAR_QUICK,someTime,
                    (p-TheCamera.GetPosition()).MagnitudeSqr()) : 0.f;
                if (power>0.f) {
                    '''))
    edit(core / "BetaHeads.inc",
         (('    if (!frame || ped->IsPlayer()', '\n}'), '''    if (!frame || !BetaPress::Heads()) return false;
    static auto eligible=RncPlugin::resolve<bool(*)(bool,bool,bool)>("DetachedHeads","Eligible");
    bool visible=false,skinned=false;
#ifdef PED_SKIN
    skinned=IsClumpSkinned(ped->GetClump());
#endif
    checkFrame(frame,&visible);
    return eligible && eligible(ped->IsPlayer(),skinned,visible);'''))
    edit(core / "BetaHeadCollision.inc",
         ('CollectionFeatures::LinkedBeta();', 'BetaPress::Heads();'),
         ('const float r = .135f;', '''static auto radius=RncPlugin::resolve<float(*)()>("DetachedHeads","CollisionRadius");
                const float r=radius ? radius() : 0.f;'''))
    edit(src / "peds/PedFight.cpp",
         (('        obj->m_vecTurnSpeed = (direction == 2 ?', '\n    }'),
          '''        static auto turn=RncPlugin::resolve<void(*)(int,float&,float&)>("DetachedHeads","Turn");
        if (turn) {
            float scale,z;
            turn(direction,scale,z);
            obj->m_vecTurnSpeed=scale*GetRight();
            obj->m_vecTurnSpeed.z=z;
        }'''))


def hud(src, native):
    renderer = src / "renderer"
    for name in ("BetaHud.h", "BetaResults.h"):
        (renderer / name).replace(native / name)
        (renderer / name).write_text('#pragma once\n#include "HudBridge.h"\n')
    (native / "HudBridge.h").replace(renderer / "HudBridge.h")
    edit(renderer / "CollectionBetaHud.inc",
         (('    if (inMission && rgb == mission.middle)', '\n}'),
          '    return ramp(rgb,inMission,inCounters && CollectionFeatures::BetaFonts());'))
    font = renderer / "Font.cpp"
    code = font.read_text("latin-1")
    for idx, key in enumerate(("objective", "face"),5):
        code = code.replace("constexpr unsigned ink = BetaResults::" + key + ";",
                            f"const unsigned ink = BetaHud::colour({idx});")
    font.write_bytes(code.encode("latin-1"))
    for path in (renderer / "Hud.cpp", src / "control/Darkel.cpp"):
        code = path.read_text("latin-1")
        for idx,rgb in enumerate(("206, 66, 40", "254, 201, 121", "242, 107, 51", "226, 218, 111", "255, 0, 0")):
            for flag in ("betaHudColours", "CollectionFeatures::BetaHud()"):
                code = code.replace(flag + " ? CRGBA(" + rgb + ", 255)", flag + f" ? ModHudColour({idx},255)")
        code = code.replace("CollectionFeatures::BetaHud() ? CRGBA(80, 155, 255, BigMessageAlpha[0])",
                            "CollectionFeatures::BetaHud() ? ModHudColour(7,BigMessageAlpha[0])")
        code = replace_once(code, '#include "common.h"', '''#include "common.h"
#include "HudBridge.h"
static CRGBA ModHudColour(unsigned index,uint8 alpha) {
    const unsigned rgb=BetaHud::colour(index);
    return CRGBA(rgb>>16,(rgb>>8)&255,rgb&255,alpha);
}''')
        path.write_bytes(code.encode("latin-1"))


def services(src, native):
    extras = src / "extras"
    # Preserve the shared sources' relative includes but remove them from
    # the executable's *.cpp glob. Only the matching plugin compiles them.
    for family, modules in {
        "darkel": {"Darkel": "Darkel", "DarkelMission": "Mission", "DarkelScene": "Scene"},
        "girls": {"Girls": "Girls"},
        "appearance": {"Appearance": "Appearance", "Preview": "Preview"},
        "shadows": {"Shadow": "Shadow"},
    }.items():
        folder = extras / ("collection-" + family) / "val"
        for module, policy in modules.items():
            (folder / (module + "Module.cpp")).replace(folder / (policy + "Policy.inc"))

    (native / "MissionEvents.h").replace(src / "core/MissionEvents.h")
    edit(src / "animation/CutsceneMgr.cpp",
         ('#include "TempColModels.h"', '#include "TempColModels.h"\n#include "RncPlugin.h"'),
         (('// D2_KK contains only Love', '\tms_running = true;'), '''    if (CollectionFeatures::BetaStory() && CollectionFeatures::Component("beta-love-butler",false) &&
        ms_numCutsceneObjs < NUMCUTSCENEOBJECTS) {
        using Extra=const char*(*)(const char*,int&,float&,float&,float&,float&);
        static auto extra=RncPlugin::resolve<Extra>("Butler","Extra");
        int index=-1;
        CVector position;
        float heading=0.f;
        const char* name=extra ? extra(ms_cutsceneName,index,position.x,position.y,position.z,heading) : nullptr;
        if(name && index>=0 && index<=MI_SPECIAL04-MI_SPECIAL01) {
            const int model=MI_SPECIAL01+index;
            uint32 pos,size;
            auto* slot=CModelInfo::GetModelInfo(model);
            if(slot && !slot->GetNumRefs() && CStreaming::CanRemoveModel(model) &&
               CStreaming::ms_pExtraObjectsDir && CStreaming::ms_pExtraObjectsDir->FindItem(name,pos,size)) {
                CStreaming::RequestSpecialChar(index,name,STREAMFLAGS_SCRIPTOWNED);
                CStreaming::LoadAllRequestedModels(false);
                if(CStreaming::HasSpecialCharLoaded(index)) {
                    if(auto* actor=CreateCutsceneObject(model)) {
                        actor->SetPosition(ms_cutsceneOffset+position);
                        actor->SetHeading(heading);
                        CAnimManager::AddAnimation(actor->GetClump(),ASSOCGRP_STD,ANIM_STD_IDLE);
                        CWorld::Add(actor);
                    }
                }
                CStreaming::SetMissionDoesntRequireSpecialChar(index);
            }
        }
    }
'''))
    edit(extras / "DarkelHost.cpp",
         ('#include "collection-darkel/val/DarkelModule.h"', '''#include "RncPlugin.h"
#include "MissionEvents.h"
extern bool BetaVanBegin();
extern int BetaVanTick(uint32_t);
extern void BetaVanEnd();
extern bool BetaDarkelStory();
extern void BetaEndShot();
extern bool BetaShotActive();
extern bool BetaHoldShot(uint32_t);
extern void BetaStartShot(int,Re3DarkelPoint,uint32_t);'''),
         ('if (!CollectionFeatures::BetaStory()) return false;',
          'if (!CollectionFeatures::BetaStory() || !RncPlugin::available("beta-darkel")) return false;'),
         (('        CampaignDarkelStart(', '    }();'), '''        using Start=const Re3DarkelService*(*)(const wchar_t*,const MissionEvents&);
        const auto start=RncPlugin::resolve<Start>("DarkelMissions","Start");
        const MissionEvents events{BetaVanBegin,BetaVanTick,BetaVanEnd,BetaDarkelStory,
                                   BetaEndShot,BetaShotActive,BetaHoldShot,BetaStartShot};
        return start ? start(std::filesystem::current_path().c_str(),events) : nullptr;
'''))
    edit(extras / "GirlsHost.cpp",
         ('#include "collection-girls/val/GirlsModule.h"', '#include "RncPlugin.h"'),
         ('const Re3GirlsService* Service(){', '''extern const Re3GirlsHost host;
const Re3GirlsService* Service(){
    static const Re3GirlsService* running=nullptr;'''),
         ('    if (betaGirls) {', '''    if (!betaGirls && running) {
        const auto* previous=running;
        running=nullptr;
        previous->clear(previous->user,&host);
    }
    if (betaGirls) {'''),
         ('        return shared;', '        return running=shared;'),
         ('[] { CampaignGirlsStart(true); return CampaignGirlsApi(); }();', '''[] {
            const auto start=RncPlugin::resolve<const Re3GirlsService*(*)()>("LuigisGirls","Start");
            return start ? start() : nullptr;
        }();'''))
    edit(extras / "ShadowHost.cpp",
         ('#include "collection-shadows/val/ShadowModule.h"', '#include "RncPlugin.h"'),
         ('if(CollectionShadows::Active())return CampaignShadowApi();', '''if(CollectionShadows::Active()) {
    static const auto start=RncPlugin::resolve<const Re3ShadowService*(*)()>("ProjectedShadows","Start");
    if(start)return start();
 }'''))
    # The catalogue is also used to restore the stock skin when switching
    # off a custom outfit. Availability must remain independent of selection.
    appearance = extras / "collection-appearance/val/AppearancePolicy.inc"
    code = appearance.read_text("latin-1")
    appearance.write_bytes(code[:code.index("const Re3AppearanceService* CollectionAppearanceService()")].encode("latin-1"))
    edit(extras / "AppearanceHost.cpp",
         ('extern const Re3AppearanceService* CollectionAppearanceService();', '''#include "RncPlugin.h"
const Re3AppearanceService* CollectionAppearanceService() {
    const auto* path=_wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!path || !*path) return nullptr;
    static const auto* catalogue = [path] {
        const auto start=RncPlugin::resolve<const Re3AppearanceService*(*)(const wchar_t*)>("Appearance","Start");
        return start ? start(path) : nullptr;
    }();
    return catalogue;
}'''))
