// Included inside DarkelMissionHost's private namespace. The completion mask
// owns the unlocks. The regular pickup pool owns collection and respawn.
namespace StoryRewards {
struct Site {
    int job;
    eWeaponType item;
    unsigned amount;
    Point location;
    int32 handle = -1;
    wchar notice[80]{};
};

static eWeaponType weapon(std::string name)
{
    if (name.empty() || name.size() >= 32) return WEAPONTYPE_UNARMED;
    return CWeaponInfo::FindWeaponType(name.data());
}

static void alternateGrant(int job)
{
    if (!CollectionFeatures::DarkelActive() || CollectionFeatures::SessionPolicy("StoryJobs")) return;
    auto* player = FindPlayerPed();
    if (!player) return;
    eWeaponType item = WEAPONTYPE_UNARMED;
    int amount = 0;
    for (const auto& row : ModData::Rows("rewards")) {
        if (row[0] != "grant") continue;
        int id;
        if (row.size() != 4 || !ModData::Integer(row[1],id) || id<0 || id>=32) return;
        if (id != job) continue;
        if (amount || !ModData::Integer(row[3],amount) || amount<1 || amount>9999) return;
        item = weapon(row[2]);
    }
    if (item != WEAPONTYPE_UNARMED && CWeaponInfo::GetWeaponInfo(item)->m_nModelId > 0)
        player->GiveWeapon(item,amount);
}

static std::vector<Site>& Sites()
{
    static std::vector<Site> sites = [] {
        std::vector<Site> result;
        uint32 seen = 0;
        for (const auto& row : ModData::Rows("rewards")) {
            if (row.size()!=8 || row[0]!="reward") continue;
            Site site{};
            int amount;
            if (!ModData::Integer(row[1],site.job) || site.job<0 || site.job>=32 ||
                (seen & (1u<<site.job)) || !ModData::Integer(row[3],amount) ||
                amount<1 || amount>9999 || !ModData::Number(row[4],site.location.x) ||
                !ModData::Number(row[5],site.location.y) || !ModData::Number(row[6],site.location.z) ||
                !Finite(&site.location) || row[7].empty() || row[7].size()>=std::size(site.notice)) continue;
            site.item = weapon(row[2]);
            if (site.item == WEAPONTYPE_UNARMED || CPickups::ModelForWeapon(site.item) <= 0) continue;
            site.amount=unsigned(amount);
            AsciiToUnicode(row[7].c_str(),site.notice);
            result.push_back(site);
            seen |= 1u<<site.job;
        }
        return result;
    }();
    return sites;
}
uint32 nextScan = 0;
int pendingPage = -1;

// Reward runs once per first clear. The pager and brief history retain the
// text pointer, so each unlock needs its own buffer after the pass banner.
void queuePage(int job) {
    for (const auto& site : Sites()) if (site.job == job) pendingPage = job;
}

void deliverPage(uint32 completed) {
    if (pendingPage < 0) return;
    // CPager resets its scroll while the pass banner is visible. Starting
    // it then leaves a blank device on screen for the whole banner.
    if (CMessages::BIGMessages[0].m_Stack[0].m_pText || CHud::m_BigMessage[0][0]) return;
    const int job = pendingPage;
    pendingPage = -1;
    if (!(completed & (1u << job))) return;
    for (auto& site : Sites())
        if (site.job == job) CUserDisplay::Pager.AddMessage(site.notice, 140, 100, 1);

}

bool ready(const Site& site) {
    const int model = CPickups::ModelForWeapon(site.item);
    return CWeaponInfo::GetWeaponInfo(site.item)->m_nModelId == model &&
        CModelInfo::GetModelInfo(model) && LoadModel(nullptr,model);
}

void grant(int job) {
    auto* player = FindPlayerPed();
    if (!player) return;
    for (const auto& site : Sites())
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
    for (auto& site : Sites()) clear(site);
    nextScan = 0;
}

void update(uint32 completed, bool busy) {
    if (!CollectionFeatures::StoryDarkel() || CReplay::IsPlayingBack()) return;
    deliverPage(completed);
    const auto now = CTimer::GetTimeInMilliseconds();
    if (int32(now-nextScan) < 0) return;
    nextScan = now + 1000;
    auto* player = FindPlayerPed();
    for (auto& site : Sites()) {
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
