// Detached heads use the engine's temporary wheel slot. Keep the shared
// wheel model intact. Its two large spheres hold a small head in mid-air.
// The existing ped model reference lives until the object is destroyed.
bool BetaDetachedHead(CEntity *entity)
{
    if (!entity->IsObject() || entity->GetModelIndex() != MI_CAR_WHEEL) return false;
    auto *object = static_cast<CObject *>(entity);
    const int source = object->m_nRefModelIndex;
    return object->ObjectCreatedBy == TEMP_OBJECT && source >= 0 &&
        CModelInfo::GetModelInfo(source)->GetModelType() == MITYPE_PED &&
#ifdef INTEGRATED_BETA
        BetaPress::Heads();
#else
        (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory());
#endif
}

CColModel *CEntity::BetaWheelCollision()
{
    if (BetaDetachedHead(this)) {
        struct HeadCollision {
            CColSphere sphere;
            CColModel model;
            HeadCollision()
            {
                static auto radius=RncPlugin::resolve<float(*)()>("DetachedHeads","CollisionRadius");
                const float r=radius ? radius() : 0.f;
                sphere.Set(r, CVector(0,0,0), SURFACE_PED);
                model.boundingSphere = sphere;
                model.boundingBox.Set(CVector(-r,-r,-r), CVector(r,r,r));
                model.numSpheres = 1;
                model.spheres = &sphere;
                model.level = LEVEL_GENERIC;
                model.ownsCollisionVolumes = false;
            }
        };
        static HeadCollision head;
        return &head.model;
    }
    return CModelInfo::GetModelInfo(m_modelIndex)->GetColModel();
}
