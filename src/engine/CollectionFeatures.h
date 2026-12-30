extern bool BetaSessionDemo(bool);
#pragma once
#include "RncPlugin.h"

#include <cstdlib>
#include <cstring>


#ifdef INTEGRATED_BETA
#include <atomic>
#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#endif

namespace CollectionFeatures {
inline bool ReadFlag(const char* key)
{
    const char* value = std::getenv(key);
    return value && value[0] == '1' && value[1] == '\0';
}

#ifdef INTEGRATED_BETA
// The profile composer and live menu publish to the CRT on the game
// thread. Never retain getenv pointers or cache the running script state.
inline std::atomic<unsigned> profileRevision{1};
inline void InvalidateProfile() { ++profileRevision; }

struct ProfileSnapshot {
    unsigned revision = 0;
    bool configured = false;
    std::string active;
    std::unordered_set<std::string_view> components;
    std::map<std::string, bool, std::less<>> flags;
};

inline ProfileSnapshot& CurrentProfile()
{
    static thread_local ProfileSnapshot state;
    const unsigned revision = profileRevision.load();
    if (state.revision != revision) {
        const char* active = std::getenv("GTA_COLLECTION_ACTIVE");
        // Index complete |id| tokens once per publication. Views are owned
        // by this thread's stable snapshot, never by the CRT.
        state.components.clear();
        state.active = active ? active : "";
        const std::string_view list(state.active);
        for (auto start = list.find('|'); start != list.npos; ) {
            const auto end = list.find('|', start + 1);
            if (end == list.npos) break;
            if (end > start + 1) state.components.emplace(list.substr(start + 1, end - start - 1));
            start = end;
        }
        state.configured = ReadFlag("GTA_COLLECTION_COMPONENTS");
        state.flags.clear();
        state.revision = revision;
    }
    return state;
}
#endif

inline bool Enabled(const char* key)
{
#ifdef INTEGRATED_BETA
    if (!std::strncmp(key, "GTA_COLLECTION_", 15)) {
        auto& flags = CurrentProfile().flags;
        const auto found = flags.find(key);
        if (found != flags.end()) return found->second;
        return flags.emplace(key, ReadFlag(key)).first->second;
    }
#endif
    return ReadFlag(key);
}

inline bool ForeverCampaign()
{
    static const bool enabled = Enabled("GTA_COLLECTION_FOREVER");
    return enabled;
}

inline bool Component(const char* id, bool legacy)
{
#ifdef INTEGRATED_BETA
    const auto& state = CurrentProfile();
    if (!state.configured) return legacy;
    return !state.components.empty() && state.components.count(id) != 0;
#else
    static const bool configured = Enabled("GTA_COLLECTION_COMPONENTS");
    if (!configured) return legacy;
    const char* active = std::getenv("GTA_COLLECTION_ACTIVE");
    if (!active) return false;
    const size_t size = std::strlen(id);
    for (const char* p = active; (p = std::strstr(p, id)) != nullptr; ++p)
        if (p > active && p[-1] == '|' && p[size] == '|') return true;
    return false;
#endif
}

inline bool& WorldMaterials()
{
#ifdef PORTABLE_BETA
    // Do not let saved Neo options activate shaders without their resource mod.
    static bool enabled = Component("beta-neo-graphics", false);
#else
    static bool enabled = !Enabled("GTA_COLLECTION_NATIVE_GTA2000") ||
        !Enabled("GTA_COLLECTION_WORLD_MATERIALS") || Component("world-materials", false);
#endif
    return enabled;
}

inline bool LegacyMasks()
{
    static const bool enabled = Enabled("GTA_COLLECTION_LEGACY_MASKS");
    return enabled;
}

// Only a host that registered the optional provider supplies its settings path.
// Neither an old selection nor a leftover INI is enough to enable vehicle physics.
inline bool VehicleDynamicsAvailable()
{
    static const bool available = [] {
        const auto* path = std::getenv("GTA_COLLECTION_DYNAMICS_INI");
        return path && *path && RncPlugin::procedure("VehicleDynamics", "RncSettings") &&
               RncPlugin::procedure("VehicleDynamics", "RncTune");
    }();
    return available;
}

inline bool& VehicleDynamicsEnabled()
{
    static bool enabled = VehicleDynamicsAvailable() && Enabled("GTA_COLLECTION_VEHICLE_DYNAMICS");
    return enabled;
}

inline bool& ManualReload()
{
    static bool enabled = Enabled("GTA_COLLECTION_MANUAL_RELOAD");
    return enabled;
}

inline bool& FusionFixes()
{
    static bool enabled = Enabled("GTA_COLLECTION_FUSION_FIXES");
    return enabled;
}

inline bool& VehicleAntennas()
{
    static bool enabled = Enabled("GTA_COLLECTION_VEHICLE_ANTENNAS");
    return enabled;
}

inline bool BetaStory()
{
    static const bool enabled = Enabled("GTA_COLLECTION_BETA_STORY");
    return enabled;
}

inline bool StoryDarkel()
{
    const bool enabled = BetaStory() && Component("beta-darkel", false);
    return enabled;
}

inline bool LinkedBeta()
{
    static const bool linked = Enabled("GTA_COLLECTION_LINKED_BETA");
    return linked;
}

inline bool IiiBeta()
{
    const bool enabled = Enabled("GTA_COLLECTION_III_BETA");
    return ::BetaSessionDemo(enabled);
}

// The launcher supplies the initial choices. The two linked profiles share
// these switches across the camera, game loop and HUD translation units.
inline bool& BetaNoCameraShake()
{
    static bool enabled = Component("beta-no-camera-shake", false);
    return enabled;
}

inline bool& BetaPagerHelpEnabled()
{
    static bool enabled = LinkedBeta() && Component("beta-pager-help", false);
    return enabled;
}

inline bool& BetaPager()
{
    static bool enabled = LinkedBeta() && Component("beta-pager", false);
    return enabled;
}

inline bool& BetaCredits()
{
    static bool enabled = Component("beta-credits", false);
    return enabled;
}

inline bool& BetaSceneSkip()
{
    static bool enabled = Component("beta-scene-skip", false);
    return enabled;
}

inline bool& BetaAmbientOcclusion()
{
    static bool enabled = Component("e3-ambient-occlusion", false);
    return enabled;
}

// A null override keeps the launcher's normal load order. Once a switch
// succeeds, subsequent reads in this process use its staged variant.
inline const char*& BetaHandlingFile()
{
    static const char* file = nullptr;
    return file;
}

inline const char*& BetaMenuFile()
{
    static const char* file = nullptr;
    return file;
}

inline bool BedfordAvenue()
{
    const bool enabled = LinkedBeta() &&
        Component("beta-bedford-avenue-e3", false);
    return enabled;
}

inline bool KeepPlayerOutfit()
{
    const bool enabled = LinkedBeta() && Component("beta-keep-outfit", false);
    return enabled;
}

inline const char* PlayerOutfit(const char* name)
{
    // Keep the logical playerp label for the script and animation lookup.
    #ifdef RNC_PLUGIN_NAME
    return name;
#else
    if (!KeepPlayerOutfit()) return name;
    static const auto select = RncPlugin::resolve<const char*(*)(const char*)>("KeepOutfit","Select");
    return select ? select(name) : name;
#endif
}

inline bool BetaVehicleLighting()
{
    const bool enabled = Component("beta-vehicle-lighting", false);
    return enabled;
}

inline bool BetaPackPaint()
{
    // Same switch as Collection.E3Paint. The older lighting override is independent.
    const bool enabled = LinkedBeta() && !BetaVehicleLighting() &&
        Component("loose-vehicle-571f18525be589544f1a", false);
    return enabled;
}

inline bool BetaFireTruck()
{
    const bool enabled = LinkedBeta() &&
        Component("loose-vehicle-35b9a5891bb2f4781bb6", false);
    return enabled;
}

inline bool IiiAlpha()
{
    static const bool enabled = Enabled("GTA_COLLECTION_III_ALPHA");
    return enabled;
}

inline bool& LibertyTraffic()
{
    static bool enabled = Component("forever-traffic", ForeverCampaign());
    return enabled;
}

inline bool& LibertyPedestrians()
{
    static bool enabled = Component("forever-pedestrians", ForeverCampaign());
    return enabled;
}

inline bool& Travel()
{
    static bool enabled=Component("forever-travel",ForeverCampaign());
    return enabled;
}

inline bool& Cabin()
{
    static bool enabled=Component("forever-cabin",ForeverCampaign());
    return enabled;
}

inline bool& ViceBetaHud()
{
    static bool enabled = Component("vc-beta-hud", false);
    return enabled;
}

inline bool& ViceBetaSkins()
{
    static bool enabled = Component("vc-beta-skins", false);
    return enabled;
}

inline bool& ForeverMenu()
{
    static bool enabled = Component("forever-menu", ForeverCampaign());
    return enabled;
}

inline bool& ForeverRadar()
{
    static bool enabled = Component("forever-radar", ForeverCampaign());
    return enabled;
}

inline bool& WorldPedBehaviour()
{
    static bool enabled = Component("world-behaviour", false);
    return enabled;
}

inline bool& WorldPedTablesSelected()
{
    static bool selected = false;
    return selected;
}

inline const char* WorldPedTable(const char* enabled, const char* disabled)
{
    if (!WorldPedTablesSelected()) return nullptr;
    return WorldPedBehaviour() ? enabled : disabled;
}

inline const char*& WorldWeaponTable()
{
    static const char* path = nullptr;
    return path;
}

inline int& PedDataVariant()
{
    static int variant=-1;
    return variant;
}

inline const char* PedDataFile(const char* on,const char* off)
{
    return PedDataVariant()<0 ? nullptr : (PedDataVariant() ? on : off);
}

inline int& FlashVariant()
{
    // At startup use native audio priority. A live switch selects a staged ADF.
    static int variant = -1;
    return variant;
}

inline bool& Industry()
{
    static bool enabled = Component("valkyrie-portland-industry", true);
    return enabled;
}

inline bool& FirstPersonPack()
{
    static bool enabled=Component("valkyrie-first-person",true);
    return enabled;
}

inline bool& DeformationPack()
{
    static bool enabled=Component("valkyrie-vehicle-deformation",true);
    return enabled;
}

inline bool& Portraits()
{
    static bool enabled = Component("valkyrie-talking-heads", true);
    return enabled;
}

inline bool& GtaRadar()
{
    static bool enabled=Component("g2k-radar",false);
    return enabled;
}

// Mission, reward and save services observe one effective choice. The menu
// may request a different choice while a Darkel job is finishing.
inline bool& DarkelActive()
{
    static bool active = BetaStory() ? StoryDarkel() : Component("valkyrie-darkel-missions", true);
    return active;
}
inline bool& DarkelRequested()
{
    static bool requested = DarkelActive();
    return requested;
}

inline bool& GenericPack(bool wheels)
{
    static bool wheelPack=Component("vc-beta-wheels",false);
    static bool weaponPack=Component("alpha-weapons",false);
    return wheels ? wheelPack : weaponPack;
}

inline bool& GtaMenu()
{
    static bool active=Component("g2k-menu",true);
    return active;
}
inline bool& GtaMenuRequested()
{
    static bool desired=GtaMenu();
    return desired;
}

inline bool& BetaPlayer()
{
    static bool enabled=Component("e3-player",IiiBeta());
    return enabled;
}

inline bool& ReclinedPoses()
{
    static bool enabled=Component("valkyrie-reclined-occupants",true);
    return enabled;
}
inline bool& WeaponEffects()
{
    static bool enabled=Component("g2k-weapon-effects",true);
    return enabled;
}

inline const char*& ParticleDictionary()
{
    static const char* path=nullptr;
    return path;
}

inline const char*& ParticleConfig()
{
    static const char* path = nullptr;
    return path;
}

inline bool& AlphaMap()
{
    static bool enabled=Component("alpha-radar",false);
    return enabled;
}

inline bool& LongerLoadingScreens()
{
    static bool enabled = Component("e3-loading-hold", false);
    return enabled;
}

inline bool& BetaPause()
{
    static bool enabled = Component("e3-startup", IiiBeta());
    return enabled;
}

// Latch the keyboard shortcut for one pause session, including its submenus.
inline bool& FullBetaPause()
{
    static bool full = false;
    return full;
}

inline bool UseBetaPauseOverlay()
{
    return BetaPause() && !FullBetaPause();
}


inline bool& GtaHud()
{
    static bool enabled = Component("g2k-hud", true);
    return enabled;
}

inline bool& GtaFonts()
{
    static bool enabled = Component("g2k-fonts", true);
    return enabled;
}

inline bool& BetaWeaponHud()
{
    static bool enabled = Enabled("GTA_COLLECTION_BETA_WEAPON_HUD") &&
        Component("e3-weapon-icons", false);
    return enabled;
}

inline bool& BetaHud()
{
    static bool enabled = Component("e3-hud", false);
    return enabled;
}

inline bool& BetaBlips()
{
    static bool enabled = Component("beta-blips", false);
    return enabled;
}

inline bool& BetaFonts()
{
    static bool enabled = Component("e3-fonts", false);
    return enabled;
}

inline bool& PosterLoading()
{
    static bool enabled = Component("valkyrie-poster-loading", true);
    return enabled;
}

inline bool& BetaLogo()
{
    static bool enabled = Component("e3-logo", false);
    return enabled;
}

inline bool& BetaLoading()
{
    static bool enabled = Component("e3-loading", IiiBeta());
    return enabled;
}

inline bool IiiDemo()
{
    return Component("alpha-free-roam", IiiAlpha()) || Component("e3-startup", IiiBeta());
}

// The Demo shortcut stages the delivery mission with Story's mod selections.
// Skip the front end without changing those selections or the running script.
inline bool StartInGame()
{
    return Enabled("GTA_COLLECTION_DELIVERY") || IiiDemo();
}
}
