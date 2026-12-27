#include <algorithm>
#include <array>
#include <set>

// Run on streamed models before paint substitution and environment maps.
namespace {
struct BetaFinish {
    bool tint, lighting, body, matte;
    const char* modelName;
};

// Handle painted surfaces that have no primary/secondary paint marker.
// This runs before stock MatFX creation, including on previously matte meshes.
// Match both the model and its identifiable panel, never all unmarked materials.
bool BetaFixedPanel(const char *model, const char *map, const RwRGBA &color)
{
    if (color.alpha != 255)
        return false;
    auto is = [model](const char *id) { return !CGeneral::faststricmp(model, id); };
    auto uses = [map](const char *id) { return !CGeneral::faststricmp(map, id); };
    const unsigned rgb = (color.red << 16) | (color.green << 8) | color.blue;
    if (!map[0]) {
        if (is("blista")) return rgb == 0x2d1680;
        if (is("securica")) return rgb == 0x363c4e;
        if (is("rhino")) return rgb == 0x2f402e;
        if (is("barracks")) return rgb == 0x494e36;
        if (is("flatbed")) return rgb == 0x544f3f;
        if (is("trash")) return rgb == 0x354333;
        if (is("rcbandit")) return rgb == 0x584ac2 || rgb == 0xb34141 ||
                                  rgb == 0xdcd156 || rgb == 0xffffff;
        return false;
    }
    if (is("rcbandit"))
        return uses("rcbanditbody64") || uses("rcbanditbodyb64") ||
               uses("rcbanditbodyc64") || uses("rcbanditbodyd64");
    if (is("train"))
        return uses("subexteriora64") || uses("subexteriorb64") || uses("subextfront64") ||
               uses("subroof") || uses("subdoor");
    if (is("blista")) return uses("allcolor");
    if (is("diablos")) return uses("diablos4bit64");
    if (is("reefer")) return uses("reeferbodyc64");
    if (is("bus")) return uses("busbodyd64");
    if (is("hoods")) return uses("hoodsbodyc64") || uses("hoodsbodyd64");
    return false;
}

RpMaterial *BetaMaterial(RpMaterial *mat, void *data)
{
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    const RwRGBA &color = *RpMaterialGetColor(mat);
    RwTexture *texture = RpMaterialGetTexture(mat);
    const char *name = texture ? RwTextureGetName(texture) : "";
    if (CollectionFeatures::BetaPackPaint()) {
        // A zero coefficient skips MatFX creation, even for shared window,
        // lettering and rotor textures and editable paint on the Escape.
        if (finish.matte)
            mat->surfaceProps.specular = 0.f;
        else if (BetaFixedPanel(finish.modelName, name, color))
            mat->surfaceProps.specular = 0.35f;
    }
    return mat;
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
    RpClumpForAllAtomics(model->m_clump, BetaAtomic, &finish);
    for (int i = 0; i < model->m_numComps; ++i)
        BetaAtomic(model->m_comps[i], &finish);
}
}
