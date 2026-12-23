// Included next to the native limb helpers in PedFight.cpp. The frame flags
// already record removal, even when a later limb replaces m_bodyPartBleeding.
namespace BetaHeads {
static RwObject *checkAtomic(RwObject *object, void *data)
{
    if (RpAtomicGetFlags((RpAtomic *)object) & rpATOMICRENDER)
        *static_cast<bool *>(data) = true;
    return object;
}

static RwFrame *checkFrame(RwFrame *frame, void *data)
{
    RwFrameForAllObjects(frame, checkAtomic, data);
    RwFrameForAllChildren(frame, checkFrame, data);
    return frame;
}

static bool eligible(CPed *ped, RwFrame *frame)
{
    if (!frame || ped->IsPlayer() || !BetaPress::Heads()) return false;
#ifdef PED_SKIN
    if (IsClumpSkinned(ped->GetClump())) return false;
#endif
    bool visible = false;
    checkFrame(frame, &visible);
    return visible;
}
}
