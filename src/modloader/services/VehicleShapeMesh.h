#pragma once
#include <cstring>

// Copy the already-rendered topology rather than asking librw to regenerate
// triangle strips from legacy CPU triangles. The two representations can
// differ in imported vehicles, and strip regeneration can terminate the game.
inline bool Re3VehicleCopyMeshes(rw::Geometry* src, rw::Geometry* dst){
    if(!src || !dst || !src->meshHeader || dst->meshHeader)return false;
    auto* source=src->meshHeader;
    if(source->flags!=0 && source->flags!=rw::MeshHeader::TRISTRIP)return false;
    if(source->totalIndices>3000000)return false;
    auto* meshes=source->getMeshes();
    uint32_t total=0;
    for(unsigned i=0;i<source->numMeshes;++i){
        const auto& mesh=meshes[i];
        if(mesh.numIndices>source->totalIndices-total || (mesh.numIndices && !mesh.indices) ||
           src->matList.findIndex(mesh.material)<0)return false;
        for(uint32_t j=0;j<mesh.numIndices;++j)if(mesh.indices[j]>=src->numVertices)return false;
        total+=mesh.numIndices;
    }
    if(total!=source->totalIndices)return false;
    auto* header=dst->allocateMeshes(source->numMeshes,total,0);
    if(!header)return false;
    header->flags=source->flags;
    auto* copies=header->getMeshes();
    for(unsigned i=0;i<source->numMeshes;++i){
        copies[i].material=meshes[i].material;
        copies[i].numIndices=meshes[i].numIndices;
    }
    header->setupIndices();
    for(unsigned i=0;i<source->numMeshes;++i)
        if(meshes[i].numIndices)std::memcpy(copies[i].indices,meshes[i].indices,meshes[i].numIndices*sizeof(*meshes[i].indices));
    return true;
}
