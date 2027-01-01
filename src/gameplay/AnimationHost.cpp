#include "common.h"
#include "CollectionFeatures.h"
#include "AnimationService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "VehiclePoseLayers.h"
#include "AnimationHost.h"
#include "FileMgr.h"
#include "Vehicle.h"
#include "Upstate.h"
#include <filesystem>
#include <fstream>
extern bool BetaDarkelInstalled();
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
bool SwitchablePoses(){
    const auto& owner=WeaponBindings::Get().poseOwner;
    return !owner.empty() && CollectionFeatures::Component(owner.c_str(),false);
}
const Re3AnimationService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(animation) || !campaign->animation)return nullptr;
    const auto* api=campaign->animation;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
uint32_t Read(void* user,uint8_t* buffer,uint32_t capacity){return CFileMgr::Read(*static_cast<int*>(user),reinterpret_cast<const char*>(buffer),capacity);}
uint32_t Rewind(void* user){return CFileMgr::Seek(*static_cast<int*>(user),0,0)?0u:1u;}
struct Lease {
    const Re3AnimationService* api;uint64_t token;
    ~Lease(){api->release(api->user,token);}
};
}
gta2k_animation::Bytes Gta2kVehiclePoseAnimations(int file){
    if(SwitchablePoses()) return {};
    const auto* api=Service();if(!api)return {};
    const Re3AnimationStream stream{sizeof(Re3AnimationStream),&file,Read,Rewind};
    Re3AnimationResult result{};result.size=sizeof(result);
    if(!api->merge(api->user,&stream,&result))return {};
    const Lease lease{api,result.lease};
    if(!result.bytes || !result.count || result.count>gta2k_animation::MaxBytes)return {};
    // A native vector owns the parser's copy. The DLL's allocation is released
    // inside that DLL even if this allocation throws; no CRT ownership crosses.
    return {result.bytes,result.bytes+result.count};
}
namespace {
const gta2k_animation::Clip* FindClip(const gta2k_animation::Dictionary& bank, const char* name) {
    for (const auto& clip : bank.clips)
        if (clip.name == name) return &clip;
    return nullptr;
}

gta2k_animation::Bytes ReadWeaponLayer(bool story) {
    using namespace gta2k_animation;
    std::filesystem::path path;
    if (story) {
        // Story reserves the reward slots at startup, even when the missions
        // are toggled on later. Its own bank contains no mine animations.
        const auto* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
        if (!root || !*root || !BetaDarkelInstalled()) return {};
        const auto* bank=WeaponBindings::Asset("rewardBank");
        if (!bank) return {};
        path = std::filesystem::path(root) / bank;
    } else {
        const auto* bank=WeaponBindings::Asset("arsenalBank");
        if (!bank || !CollectionFeatures::ExtendedArsenal()) return {};
        path = Gta2kUpstateFile(bank);
    }
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0 || size > std::streamoff(MaxBytes)) return {};
    Bytes bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return {};
    return bytes;
}

#include "CollectionPoseClips.inc"

// A pack may rotate a specific bind track. Leave reauthored and custom keys intact.
void RotateTrack(gta2k_animation::Bytes& bytes, const gta2k_animation::Dictionary& bank,
                 const WeaponBindings::TrackRotation& rotation) {
    using namespace gta2k_animation;
    const auto* clip = FindClip(bank, rotation.clip.c_str());
    if (!clip) return;
    const auto track = clip->tracks.find(rotation.bone);
    if (track == clip->tracks.end() || track->second.format != "KR00") return;
    const auto& motion = clip->motion;
    const auto info = ReadChunk(bytes, motion.body, motion.end, "INFO");
    for (auto at = info.end; at < motion.end;) {
        const auto part = ReadChunk(bytes, at, motion.end, "CPAN");
        const auto bone = ReadChunk(bytes, part.body, part.end, "ANIM");
        at = part.end;
        if (Name(bytes, bone.body, 28) != rotation.bone) continue;
        const auto keys = ReadChunk(bytes, bone.end, part.end, "KR00");
        std::uint32_t fingerprint = 2166136261u;
        for (auto i = keys.body; i < keys.end; ++i)
            fingerprint = (fingerprint ^ bytes[i]) * 16777619u;
        if (fingerprint != rotation.fingerprint || keys.size % (5*sizeof(float)) != 0) return;

        // The IFP stores inverse rotations. Apply the bind change on
        // the right in file space and leave the fifth float (time) intact.
        const float x=rotation.x, y=rotation.y, z=rotation.z, w=rotation.w;
        for (auto i = keys.body; i < keys.end; i += 5 * sizeof(float)) {
            float q[4];
            std::memcpy(q, bytes.data() + i, sizeof(q));
            const float corrected[] = {
                q[3]*x + q[1]*z - q[2]*y + q[0]*w, q[3]*y + q[2]*x - q[0]*z + q[1]*w,
                q[3]*z + q[0]*y - q[1]*x + q[2]*w, q[3]*w - q[0]*x - q[1]*y - q[2]*z
            };
            std::memcpy(bytes.data() + i, corrected, sizeof(corrected));
        }
        return;
    }
}

bool usingWeaponLayer = false;
}

bool Gta2kHasWeaponPoseAnimations() {
    return usingWeaponLayer && (CollectionFeatures::SessionPolicy("WeaponPoseLayer") || CollectionFeatures::WeaponEffects());
}

gta2k_animation::Bytes Gta2kWeaponPoseAnimations(int file, gta2k_animation::Bytes base) {
    using namespace gta2k_animation;
    usingWeaponLayer = false;
    WeaponBindings::ClipsBound()=false;
    if (base.empty()) {
        if (!Rewind(&file)) return {};
        unsigned char header[8];
        if (Read(&file, header, sizeof(header)) != sizeof(header)) {
            Rewind(&file);
            return {};
        }
        const Bytes first(header, header + sizeof(header));
        const auto size = U32(first, 4);
        if (std::memcmp(header, "ANPK", 4) != 0 || size > MaxBytes - sizeof(header)) {
            Rewind(&file);
            return {};
        }
        base = first;
        base.resize(sizeof(header) + size);
        const auto count = Read(&file, base.data() + sizeof(header), size);
        Rewind(&file);
        if (count != size) return {};
    }

    const auto stock = Parse(base);
    const bool story = CollectionFeatures::SessionPolicy("WeaponPoseLayer");
    const auto& weaponClips=WeaponBindings::Get().clips;
    auto layer = weaponClips.empty() ? Bytes{} : ReadWeaponLayer(story);
    Dictionary donor;
    if (!layer.empty()) {
        try {
            donor = Parse(layer, true);
            for (const auto& rotation:WeaponBindings::Get().rotations) RotateTrack(layer,donor,rotation);
            usingWeaponLayer = donor.block == stock.block;
            for (const auto& alias : weaponClips) {
                if (story && !alias.storyReward) continue;
                const auto* clip = FindClip(donor, alias.target);
                usingWeaponLayer = usingWeaponLayer && clip && !clip->tracks.empty();
            }
        } catch (const std::runtime_error&) {
            usingWeaponLayer = false;
        }
    }
    for (const auto& alias : weaponClips) {
        if (FindClip(stock,alias.target) || (usingWeaponLayer && (!story || alias.storyReward))) continue;
        if (!FindClip(stock,alias.original)) {
            usingWeaponLayer = false;
            return base;
        }
    }
    auto count = static_cast<uint32_t>(stock.clips.size());
    for (const auto& alias : weaponClips) {
        if (FindClip(stock, alias.target)) continue;
        const bool authored = usingWeaponLayer && (!story || alias.storyReward);
        const auto* clip = authored ? FindClip(donor, alias.target) : FindClip(stock, alias.original);
        Require(clip != nullptr, "Missing equivalent animation in the pedestrian dictionary");
        const auto& input = authored ? layer : base;
        const Bytes motion(input.begin() + clip->motion.start, input.begin() + clip->motion.end);
        const auto length = std::strlen(alias.target) + 1;
        const auto nameAt = base.size();
        base.resize(nameAt + 8 + ((length + 3) & ~std::size_t(3)));
        std::memcpy(base.data() + nameAt, "NAME", 4);
        Put32(base, nameAt + 4, static_cast<uint32_t>(length));
        std::memcpy(base.data() + nameAt + 8, alias.target, length);
        base.insert(base.end(), motion.begin(), motion.end());
        ++count;
    }
    if(SwitchablePoses()) AddCollectionPoseClips(base,stock,count,usingWeaponLayer);
    Require(base.size() <= MaxBytes, "Merged animation dictionary exceeds size limit");
    Put32(base, 4, static_cast<uint32_t>(base.size() - 8));
    Put32(base, stock.info.body, count);
    WeaponBindings::ClipsBound()=!weaponClips.empty();
    return base;
}

int Re3PassengerAnimation(CVehicle* car){
    const auto* api=Service();if(!api || !car)return car?car->GetDriverAnim():ANIM_STD_CAR_SIT;
    const uint32_t flags=(car->IsCar()?RE3_OCCUPANT_CAR:0)|(car->bLowVehicle?RE3_OCCUPANT_LOW:0);
    switch(api->passenger(api->user,flags)){
    case RE3_OCCUPANT_PASSENGER:return ANIM_STD_CAR_SIT_P;
    case RE3_OCCUPANT_PASSENGER_LOW:return ANIM_STD_CAR_SIT_P_LO;
    default:return car->GetDriverAnim();
    }
}
int Re3VehicleLookBack(bool firstPerson,bool left,bool association,float blend,float delta,float* resume){
    const auto* api=Service();
    if(api)return int(api->look_back(api->user,firstPerson?1u:0u,left?1u:0u,association?1u:0u,blend,delta,resume));
    if((!firstPerson || !left) && (!association || blend<1)){if(resume)*resume=4;return RE3_LOOK_BACK_BEGIN;}return RE3_LOOK_BACK_KEEP;
}
