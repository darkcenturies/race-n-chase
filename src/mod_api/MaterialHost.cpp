#include "common.h"
#include "MaterialService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "VehicleMaterials.h"
#include "VehicleModelInfo.h"
#include "ModelInfo.h"
#include "SimpleModelInfo.h"
#include "RwHelper.h"
#include <cstring>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3MaterialService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(materials) || !campaign->materials)return nullptr;
    const auto* api=campaign->materials;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
Re3VehicleSurface Surface(RpMaterial* material){
    const auto& c=material->color;
    Re3VehicleSurface out{};out.size=sizeof(out);out.rgba=(uint32_t(c.red)<<24)|(uint32_t(c.green)<<16)|(uint32_t(c.blue)<<8)|c.alpha;out.coefficient=material->surfaceProps.specular;
    if(material->texture){std::memcpy(out.texture,material->texture->name,32);std::memcpy(out.mask,material->texture->mask,32);}return out;
}
int Variant(RpGeometry* geometry,RpMaterial* source,float coefficient){
    for(int i=0;i<geometry->matList.numMaterials;++i){auto* m=geometry->matList.materials[i];
        if(m->texture==source->texture && !std::memcmp(&m->color,&source->color,sizeof(m->color)) && m->surfaceProps.ambient==source->surfaceProps.ambient && m->surfaceProps.diffuse==source->surfaceProps.diffuse && m->surfaceProps.specular==coefficient)return i;
    }
    auto* material=source->clone();if(!material)return -1;
    material->surfaceProps.specular=coefficient;const int index=geometry->matList.appendMaterial(material);RpMaterialDestroy(material);return index;
}
bool Uv(RpGeometry* geometry,const rw::Triangle& triangle,float& u,float& v){
    if(!geometry->texCoords[0] || triangle.v[0]>=geometry->numVertices || triangle.v[1]>=geometry->numVertices || triangle.v[2]>=geometry->numVertices)return false;
    u=v=0;for(int i=0;i<3;++i){const auto& point=geometry->texCoords[0][triangle.v[i]];u+=point.u/3;v+=point.v/3;}return true;
}
RpAtomic* Configure(RpAtomic* atomic,void* context){
    auto* geometry=RpAtomicGetGeometry(atomic);if(!geometry)return atomic;
    const auto& api=*static_cast<const Re3MaterialService*>(context);const int count=geometry->matList.numMaterials;
    for(int i=0;i<count;++i){auto* material=geometry->matList.materials[i];const auto surface=Surface(material);
        if(!api.split(api.user,&surface)){material->surfaceProps.specular=api.coefficient(api.user,&surface,0,0,0);continue;}
        float coefficient=0;
        if(geometry->triangles)for(int j=0;j<geometry->numTriangles;++j){const auto& triangle=geometry->triangles[j];float u=0,v=0;
            if(triangle.matId==i && Uv(geometry,triangle,u,v)){coefficient=api.coefficient(api.user,&surface,1,u,v);break;}
        }
        material->surfaceProps.specular=coefficient;
    }
    bool changed=false;
    if(geometry->triangles)for(int i=0;i<geometry->numTriangles;++i){auto& triangle=geometry->triangles[i];
        if(triangle.matId>=geometry->matList.numMaterials)continue;
        auto* material=geometry->matList.materials[triangle.matId];const auto surface=Surface(material);float u=0,v=0;
        if(!api.split(api.user,&surface) || !Uv(geometry,triangle,u,v))continue;
        const int replacement=Variant(geometry,material,api.coefficient(api.user,&surface,1,u,v));
        if(replacement>=0 && replacement!=triangle.matId){if(!changed){geometry->lock(rw::Geometry::LOCKPOLYGONS);changed=true;}triangle.matId=uint16(replacement);}
    }
    // Only material references change. Preserve vertex/normal/UV/colour arrays,
    // triangle winding, texture references, hierarchy and existing MatFX data.
    if(changed){geometry->flags&=~rw::Geometry::TRISTRIP;geometry->unlock();geometry->removeUnusedMaterials();}
    return atomic;
}
}
void Gta2kVehicleMaterials(CVehicleModelInfo* model){
    const auto* api=Service();if(!model || !api)return;
    auto* context=const_cast<Re3MaterialService*>(api);
    RpClumpForAllAtomics(model->m_clump,Configure,context);
    for(int i=0;i<model->m_numComps;++i)Configure(model->m_comps[i],context);
    // 89 is the pinned native model-info sentinel for an embedded wheel.
    if(model->m_wheelId>=0 && model->m_wheelId!=89){auto* wheel=CModelInfo::GetModelInfo(model->m_wheelId);
        if(wheel && wheel->IsSimple()){auto* simple=static_cast<CSimpleModelInfo*>(wheel);for(int i=0;i<simple->m_numAtomics;++i)if(simple->m_atomics[i])Configure(simple->m_atomics[i],context);}
    }
}
