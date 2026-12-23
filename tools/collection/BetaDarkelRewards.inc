// Included inside DarkelMissionHost's private namespace. The completion mask
// owns the unlocks. The regular pickup pool owns collection and respawn.
namespace StoryRewards {
struct Site {
    int job;
    eWeaponType item;
    unsigned amount;
    Point location;
    int32 handle = -1;
};
Site sites[] = {
    {1, WEAPONTYPE_MAGNUM, 18, {1317.5f,-370.f,15.f}},
    {0, WEAPONTYPE_MINIGUN, 200, {1322.5f,-370.f,15.f}},
};
uint32 nextScan = 0;
int pendingPage = -1;

// Reward runs once per first clear. The pager and brief history retain the
// text pointer, so each unlock needs its own buffer after the pass banner.
void queuePage(int job) {
    if (job == 0 || job == 1) pendingPage = job;
}

void deliverPage(uint32 completed) {
    if (pendingPage < 0) return;
    // CPager resets its scroll while the pass banner is visible. Starting
    // it then leaves a blank device on screen for the whole banner.
    if (CMessages::BIGMessages[0].m_Stack[0].m_pText || CHud::m_BigMessage[0][0]) return;
    const int job = pendingPage;
    pendingPage = -1;
    if (!(completed & (1u << job))) return;
    static wchar notices[2][80]{};
    auto* text = notices[job];
    if (!text[0])
        AsciiToUnicode(job == 1 ?
            "Magnum unlocked. Collect refills at Darkel's tunnel." :
            "Minigun unlocked. Collect refills at Darkel's tunnel.", text);
    CUserDisplay::Pager.AddMessage(text, 140, 100, 1);
}

bool ready(const Site& site) {
    const int model = CPickups::ModelForWeapon(site.item);
    return CWeaponInfo::GetWeaponInfo(site.item)->m_nModelId == model &&
        CModelInfo::GetModelInfo(model) && LoadModel(nullptr,model);
}

void grant(int job) {
    auto* player = FindPlayerPed();
    if (!player) return;
    for (const auto& site : sites)
        if (job == site.job && ready(site))
            player->GiveWeapon(site.item,site.amount);
}

bool exists(const Site& site) {
    const int i = CPickups::GetActualPickupIndex(site.handle);
    if (i < 0) return false;
    const auto& pickup = CPickups::aPickUps[i];
    return pickup.m_eType == PICKUP_ON_STREET &&
        pickup.m_eModelIndex == CPickups::ModelForWeapon(site.item) &&
        pickup.m_vecPos.x == site.location.x && pickup.m_vecPos.y == site.location.y;
}

void clear(Site& site) {
    if (exists(site)) CPickups::RemovePickUp(site.handle);
    site.handle = -1;
}

void reset() {
    pendingPage = -1;
    for (auto& site : sites) clear(site);
    nextScan = 0;
}

void update(uint32 completed, bool busy) {
    if (!CollectionFeatures::StoryDarkel() || CReplay::IsPlayingBack()) return;
    deliverPage(completed);
    const auto now = CTimer::GetTimeInMilliseconds();
    if (int32(now-nextScan) < 0) return;
    nextScan = now + 1000;
    auto* player = FindPlayerPed();
    for (auto& site : sites) {
        if (!(completed & (1u << site.job))) {
            clear(site);
            continue;
        }
        // A collected pickup remains in its slot until the street timer expires.
        if (exists(site) || busy || !player || player->DyingOrDead() ||
            (player->GetPosition()-Native(site.location)).MagnitudeSqr() > 70.f*70.f) continue;
        Point ground{};
        float normal = 0, water = 0;
        if (!Surface(nullptr,&site.location,2,6,&ground,&normal,&water) ||
            normal < .7f || water > ground.z) continue;
        ground.z += .65f;
        if (!Sphere(nullptr,&ground,.4f,0)) continue;
        // Don't displace an existing mission pickup if the normal pool is full.
        int freeSlot = 0;
        while (freeSlot < 320 && CPickups::aPickUps[freeSlot].m_eType != PICKUP_NONE) ++freeSlot;
        auto* pool = CPools::GetObjectPool();
        if (freeSlot == 320 || !pool) continue;
        int object = 0;
        while (object < pool->GetSize() && pool->GetSlot(object)) ++object;
        if (object == pool->GetSize() || !ready(site)) continue;
        site.handle = CPickups::GenerateNewOne(Native(ground),
            CPickups::ModelForWeapon(site.item), PICKUP_ON_STREET, site.amount);
        if (exists(site) && !CPickups::aPickUps[CPickups::GetActualPickupIndex(site.handle)].m_pObject)
            clear(site);
    }
}
} // namespace StoryRewards
