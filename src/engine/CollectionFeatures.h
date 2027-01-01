#pragma once
#include "RncPlugin.h"
#include "TitleFeatures.h"
#include "WeaponBindings.h"
#include <cctype>

extern bool BetaSessionDemo(bool);
namespace CollectionFeatures {
inline bool ForeverCampaign()
{
    static const bool enabled = Enabled("GTA_COLLECTION_FOREVER");
    return enabled;
}

inline bool IiiAlpha();
inline bool IiiBeta();

inline bool FeatureEnabled(const char* role)
{
    return Component(FeatureOwner(role), false);
}

// Supplied only after the launcher has validated the selected native world.
inline bool MountedWorld()
{
    return Enabled("GTA_COLLECTION_MOUNTED_WORLD");
}

inline bool& WorldMaterials()
{
    static bool enabled = !MountedWorld() ||
        !Enabled("GTA_COLLECTION_WORLD_MATERIALS") || FeatureEnabled("WorldMaterials");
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
    const bool enabled = BetaStory() && FeatureEnabled("StoryDarkel");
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

inline bool SessionPolicy(const char* role)
{
    using Rules = std::map<std::string,std::string,std::less<>>;
    static const Rules rules = [] {
        Rules result;
        for (const auto& row : ModData::Rows("features")) {
            if (row[0] != "session") continue;
            if (row.size() != 3 || !result.emplace(row[1],row[2]).second) return Rules{};
        }
        return result;
    }();
    const auto it = rules.find(role);
    if (it == rules.end()) return false;
    return (it->second == "demo" && IiiBeta()) || (it->second == "story" && BetaStory());
}

struct FollowCamera {
    float distance, offset, pitch, zoom;
};

inline const FollowCamera* FollowCameraReset()
{
    if (!SessionPolicy("ResetFollowCamera")) return nullptr;
    static const auto camera = [] {
        FollowCamera value{};
        for (const auto& row : ModData::Rows("features")) {
            if (row[0] != "camera") continue;
            if (row.size()!=5 || value.distance || !ModData::Number(row[1],value.distance) ||
                !ModData::Number(row[2],value.offset) || !ModData::Number(row[3],value.pitch) ||
                !ModData::Number(row[4],value.zoom) || value.distance<=0 || value.distance>100 ||
                std::abs(value.offset)>100 || std::abs(value.pitch)>90 || value.zoom<=0 || value.zoom>100)
                return FollowCamera{};
        }
        return value;
    }();
    return camera.distance ? &camera : nullptr;
}

// The launcher supplies the initial choices. The two linked profiles share
// these switches across the camera, game loop and HUD translation units.
inline bool& BetaNoCameraShake()
{
    static bool enabled = FeatureEnabled("BetaNoCameraShake");
    return enabled;
}

inline bool& BetaPagerHelpEnabled()
{
    static bool enabled = LinkedBeta() && FeatureEnabled("BetaPagerHelpEnabled");
    return enabled;
}

inline bool& BetaPager()
{
    static bool enabled = LinkedBeta() && FeatureEnabled("BetaPager");
    return enabled;
}

inline bool& BetaCredits()
{
    static bool enabled = FeatureEnabled("BetaCredits");
    return enabled;
}

inline bool& BetaSceneSkip()
{
    static bool enabled = FeatureEnabled("BetaSceneSkip");
    return enabled;
}

inline bool& BetaAmbientOcclusion()
{
    static bool enabled = FeatureEnabled("BetaAmbientOcclusion");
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
        FeatureEnabled("BedfordAvenue");
    return enabled;
}

inline bool KeepPlayerOutfit()
{
    const bool enabled = LinkedBeta() && FeatureEnabled("KeepPlayerOutfit");
    return enabled;
}

inline const char* PlayerOutfit(const char* name)
{
    // The logical model name stays available to the VM and animation lookup.
    #ifdef RNC_PLUGIN_NAME
    return name;
#else
    if (!KeepPlayerOutfit()) return name;
    static const auto select = RncPlugin::resolve<const char*(*)(const char*)>("KeepOutfit","Select");
    return select ? select(name) : name;
#endif
}

inline bool MatchesLabel(const std::string& value,const char* label,size_t capacity)
{
    if (!label || value.empty() || value.size()>capacity) return false;
    for (size_t i=0;i<value.size();++i)
        if (!label[i] || std::tolower(static_cast<unsigned char>(value[i]))!=
                         std::tolower(static_cast<unsigned char>(label[i]))) return false;
    return value.size()==capacity || label[value.size()]==0;
}

inline bool ScenePolicy(const char* role,const char* scene)
{
    for (const auto& row:ModData::Rows("features"))
        if (row.size()==3 && row[0]=="scene" && row[1]==role && MatchesLabel(row[2],scene,32)) return true;
    return false;
}

inline bool SelectPlayerSkin(const char* model)
{
    for (const auto& row:ModData::Rows("outfits"))
        if (row.size()==4 && row[0]=="dress" && MatchesLabel(row[1],model,32))
            return row[2]=="always" || (row[2]=="scripted" && SessionPolicy("ScriptedBodies"));
    return false;
}

// A null result keeps the game model. An empty key reapplies the user selection.
// The returned pointer is backed by the immutable table across the two VM calls.
inline const char* ScriptOutfit(const char* name,size_t capacity)
{
    if (SessionPolicy("ScriptedBodies")) return nullptr;
    for (const auto& row:ModData::Rows("outfits")) {
        if (row.size()!=4 || row[0]!="dress" || !MatchesLabel(row[1],name,capacity)) continue;
        if (row[3]=="@selected" || !MatchesLabel(row[1],PlayerOutfit(row[1].c_str()),capacity)) return "";
        if (row[3].size()>2 && row[3].size()<=31 && row[3].compare(0,2,"$$")==0 &&
            row[3].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-",2)==std::string::npos)
            return row[3].c_str();
    }
    return nullptr;
}

inline bool BetaVehicleLighting()
{
    const bool enabled = FeatureEnabled("BetaVehicleLighting");
    return enabled;
}

inline bool IiiAlpha()
{
    static const bool enabled = Enabled("GTA_COLLECTION_III_ALPHA");
    return enabled;
}

inline bool& LibertyTraffic()
{
    static bool enabled = FeatureEnabled("LibertyTraffic");
    return enabled;
}

inline bool& LibertyPedestrians()
{
    static bool enabled = FeatureEnabled("LibertyPedestrians");
    return enabled;
}

inline bool& Travel()
{
    static bool enabled=FeatureEnabled("Travel");
    return enabled;
}

inline bool& Cabin()
{
    static bool enabled=FeatureEnabled("Cabin");
    return enabled;
}

inline bool& ViceBetaHud()
{
    static bool enabled = FeatureEnabled("ViceBetaHud");
    return enabled;
}

inline bool& ViceBetaSkins()
{
    static bool enabled = FeatureEnabled("ViceBetaSkins");
    return enabled;
}

inline bool& ForeverMenu()
{
    static bool enabled = FeatureEnabled("ForeverMenu");
    return enabled;
}

inline bool& ForeverRadar()
{
    static bool enabled = FeatureEnabled("ForeverRadar");
    return enabled;
}

inline bool& WorldPedBehaviour()
{
    static bool enabled = FeatureEnabled("WorldPedBehaviour");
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
    static bool enabled = FeatureEnabled("Industry");
    return enabled;
}

inline bool& FirstPersonPack()
{
    static bool enabled=FeatureEnabled("FirstPersonPack");
    return enabled;
}

inline bool& DeformationPack()
{
    static bool enabled=FeatureEnabled("DeformationPack");
    return enabled;
}

inline bool& Portraits()
{
    static bool enabled = FeatureEnabled("Portraits");
    return enabled;
}

inline bool& GtaRadar()
{
    static bool enabled=FeatureEnabled("GtaRadar");
    return enabled;
}

// Mission, reward and save services observe one effective choice. The menu
// may request a different choice while a Darkel job is finishing.
inline bool& DarkelActive()
{
    static bool active = BetaStory() ? StoryDarkel() : FeatureEnabled("DarkelActive");
    return active;
}
inline bool& DarkelRequested()
{
    static bool requested = DarkelActive();
    return requested;
}

inline bool& GenericPack(bool wheels)
{
    static bool wheelPack=FeatureEnabled("ExtraWheels");
    static bool weaponPack=FeatureEnabled("ExtraWeapons");
    return wheels ? wheelPack : weaponPack;
}

inline bool& GtaMenu()
{
    static bool active=FeatureEnabled("GtaMenu");
    return active;
}
inline bool& GtaMenuRequested()
{
    static bool desired=GtaMenu();
    return desired;
}

inline bool& BetaPlayer()
{
    static bool enabled=FeatureEnabled("BetaPlayer");
    return enabled;
}

inline bool& ReclinedPoses()
{
    static bool enabled=FeatureEnabled("ReclinedPoses");
    return enabled;
}
inline bool& WeaponEffects()
{
    static bool enabled=FeatureEnabled("WeaponEffects");
    return enabled;
}

// Never convert an inventory slot just because another campaign is absent.
inline bool ExtendedArsenal() {
    return !StoryDarkel() && (GenericPack(false) || WeaponEffects());
}
int ArsenalSlot(int weapon);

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
    static bool enabled=FeatureEnabled("AlphaMap");
    return enabled;
}

inline bool& LongerLoadingScreens()
{
    static bool enabled = FeatureEnabled("LongerLoadingScreens");
    return enabled;
}

inline bool& BetaPause()
{
    static bool enabled = FeatureEnabled("BetaPause");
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
    static bool enabled = FeatureEnabled("GtaHud");
    return enabled;
}

inline bool& GtaFonts()
{
    static bool enabled = FeatureEnabled("GtaFonts");
    return enabled;
}

inline bool& BetaWeaponHud()
{
    static bool enabled = Enabled("GTA_COLLECTION_BETA_WEAPON_HUD") &&
        FeatureEnabled("BetaWeaponHud");
    return enabled;
}

inline bool& BetaHud()
{
    static bool enabled = FeatureEnabled("BetaHud");
    return enabled;
}

inline bool& BetaBlips()
{
    static bool enabled = FeatureEnabled("BetaBlips");
    return enabled;
}

inline bool& BetaFonts()
{
    static bool enabled = FeatureEnabled("BetaFonts");
    return enabled;
}

inline bool& PosterLoading()
{
    static bool enabled = FeatureEnabled("PosterLoading");
    return enabled;
}

inline bool& BetaLogo()
{
    static bool enabled = FeatureEnabled("BetaLogo");
    return enabled;
}

inline bool& BetaLoading()
{
    static bool enabled = FeatureEnabled("BetaLoading");
    return enabled;
}

inline bool IiiDemo()
{
    return FeatureEnabled("FreeRoam") || FeatureEnabled("BetaPause");
}

// The Demo shortcut stages the delivery mission with Story's mod selections.
// Skip the front end without changing those selections or the running script.
inline bool StartInGame()
{
    return Enabled("GTA_COLLECTION_DELIVERY") || IiiDemo();
}
}
