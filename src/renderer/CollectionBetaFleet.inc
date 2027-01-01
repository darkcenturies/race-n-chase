#include "VehicleRules.h"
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
    if (color.alpha != 255 || !VehicleRules::Matches(model)) return false;
    char rgb[8];
    if (!map[0]) {
        std::snprintf(rgb,sizeof(rgb),"#%02x%02x%02x",unsigned(color.red),unsigned(color.green),unsigned(color.blue));
        map=rgb;
    }
    for (const auto& row:ModData::Rows("vehicles"))
        if (row.size()==3 && row[0]=="panel" && VehicleRules::Same(model,row[1].c_str()) &&
            VehicleRules::Same(map,row[2].c_str())) return true;
    return false;
}

RpMaterial *BetaMaterial(RpMaterial *mat, void *data)
{
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    const RwRGBA &color = *RpMaterialGetColor(mat);
    RwTexture *texture = RpMaterialGetTexture(mat);
    const char *name = texture ? RwTextureGetName(texture) : "";
    if (VehicleRules::PaintEnabled()) {
        // A zero coefficient skips MatFX creation, even for shared window,
        // lettering and rotor textures and editable paint on the Escape.
        if (finish.matte)
            mat->surfaceProps.specular = 0.f;
        else if (BetaFixedPanel(finish.modelName, name, color))
            mat->surfaceProps.specular = VehicleRules::Paint().specular;
    }
    return mat;
}

RpAtomic *BetaAtomic(RpAtomic *atomic, void *data)
{
    const BetaFinish &finish = *static_cast<BetaFinish *>(data);
    if(VehicleRules::PaintEnabled())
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
    if(!finish.tint && !finish.lighting && !VehicleRules::PaintEnabled())return;
    RpClumpForAllAtomics(model->m_clump, BetaAtomic, &finish);
    for (int i = 0; i < model->m_numComps; ++i)
        BetaAtomic(model->m_comps[i], &finish);
}
}
