// An immutable, shared intermediate pose for the topology-preserving
// clusters produced by the Scenery LODs provider. Never edit the original
// geometry or a mesh used by another placement of the model.
static RpAtomic* halfway(RpAtomic* detail, RpAtomic* reduced) {
    auto* a=RpAtomicGetGeometry(detail);
    auto* b=RpAtomicGetGeometry(reduced);
    if (!a || !b || a==b || a->numVertices!=b->numVertices ||
        a->numMorphTargets!=1 || b->numMorphTargets!=1 ||
        a->numTriangles<=b->numTriangles || a->numTexCoordSets>2 ||
        !a->morphTargets || !b->morphTargets || !a->triangles ||
        !a->morphTargets[0].vertices || !b->morphTargets[0].vertices ||
        (a->flags&0x3000000)) return nullptr;
    auto& from=a->morphTargets[0];
    auto& to=b->morphTargets[0];
    for (int i=0;i<a->numVertices;++i) {
        const auto& p=from.vertices[i];
        const auto& q=to.vertices[i];
        // An unknown provider may have reordered its vertices.
        if (!(sq(p.x-q.x)+sq(p.y-q.y)+sq(p.z-q.z)<20.f)) return nullptr;
    }
    const auto& host=modelServices();
    auto* out=host.createGeometry(a->numVertices,a->numTriangles,
                                  (a->flags&~1u)|(a->numTexCoordSets<<16));
    if (!out) return nullptr;
    for (int i=0;i<a->matList.numMaterials;++i) {
        if (host.append(out,a->matList.materials[i])!=i) {
            host.dropGeometry(out);
            return nullptr;
        }
    }
    auto& dst=out->morphTargets[0];
    for (int i=0;i<a->numVertices;++i) {
        const auto& p=from.vertices[i];
        const auto& q=to.vertices[i];
        dst.vertices[i]={(p.x+q.x)*.5f,(p.y+q.y)*.5f,(p.z+q.z)*.5f};
        if (dst.normals) dst.normals[i]=from.normals[i];
        if (out->colors) out->colors[i]=a->colors[i];
        for (int t=0;t<a->numTexCoordSets;++t) out->texCoords[t][i]=a->texCoords[t][i];
    }
    for (int i=0;i<a->numTriangles;++i) out->triangles[i]=a->triangles[i];
    host.bounds(out);
    host.unlock(out);
    auto* atomic=RpAtomicCreate();
    if (atomic) RpAtomicSetGeometry(atomic,out,0);
    host.dropGeometry(out);
    return atomic;
}

static RpAtomic* handoff(Entry& e,RpAtomic* nearMesh,RpAtomic* farMesh,
                         float distance,float nativeRange,float extension,CEntity* entity) {
    if (!nearMesh || !farMesh || nearMesh==farMesh) return farMesh;
    if (e.middle.source && e.middle.source!=nearMesh) e.middle.release();
    // Read the placement's current geometry instead of a shared model
    // switch. Two buildings at different distances can use the same mesh.
    auto previous=SceneryPolicy::Detail;
    if (entity && entity->m_rwObject && RwObjectGetType(entity->m_rwObject)==rpATOMIC) {
        auto* current=RpAtomicGetGeometry((RpAtomic*)entity->m_rwObject);
        if (current==RpAtomicGetGeometry(farMesh)) previous=SceneryPolicy::Distant;
        else if (e.middle.variant && current==RpAtomicGetGeometry(e.middle.variant))
            previous=SceneryPolicy::Middle;
    }
    auto stage=SceneryPolicy::select(distance,nativeRange,extension,previous);
    if (stage==SceneryPolicy::Detail) return nearMesh;
    if (stage==SceneryPolicy::Distant) return farMesh;
    if (!e.middle.source) {
        e.middle.source=nearMesh;
        e.middle.variant=halfway(nearMesh,farMesh);
    }
    return e.middle.variant ? e.middle.variant : nearMesh;
}
