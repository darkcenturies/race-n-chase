#pragma once

#include <array>

namespace gta2k {

// Reuse the original stream slots so scripts and saved vehicle bytes keep
// their layout. The local broadcast pack supplies the new audio for each slot.
inline constexpr int LibertyFM = 0;
inline constexpr int LibertySoulFM = 1;
inline constexpr int CountryWestern = 2;
inline constexpr int OrbitFM = 3;
inline constexpr int Lips106 = 4;
inline constexpr int GameRadio = 5;
inline constexpr int MsxFM = 6;
inline constexpr int WllcFM = 7;
inline constexpr int CampaignRadioOff = 11;
inline constexpr std::array<int, 9> CampaignDial{
    Lips106, GameRadio, LibertyFM, LibertySoulFM, OrbitFM, CountryWestern,
    WllcFM, MsxFM, CampaignRadioOff,
};
inline constexpr std::array<const char*, 8> CampaignRadioAssets{
    "liberty-fm", "liberty-soul-fm", "country-western", "or-bit",
    "lips-106", "game-radio", "msx-fm", "wllc-the-zone",
};
inline constexpr std::array<const char16_t*, 8> CampaignRadioNames{
    u"Liberty FM", u"Liberty Soul FM", u"Country & Western", u"OR-Bit",
    u"Lips 106", u"Game Radio", u"MSX FM", u"WLLC The Zone",
};

inline int CampaignMusicCount(bool staunton, bool shoreside) {
    return shoreside ? 8 : staunton ? 7 : 6;
}

// Keep stream IDs stable while omitting uninstalled and story-locked broadcasts.
struct AvailableRadioStations {
    std::array<int, 9> order{};
    int count = 0;

    AvailableRadioStations(int unlocked, unsigned installed) {
        for (int i = 0; i < unlocked && i < 8; ++i) {
            const int station = CampaignDial[i];
            if (installed & (1u << station)) order[count++] = station;
        }
        order[count++] = CampaignRadioOff;
    }

    int Index(int station) const {
        for (int i = 0; i < count; ++i)
            if (order[i] == station) return i;
        return -1;
    }

    int Cycle(int current, int delta) const {
        int index = Index(current);
        if (index < 0) {
            if (!delta) return order[0];
            index = count - 1;
        }
        return order[(index + delta % count + count) % count];
    }
};

inline int CycleCampaignRadio(int current, int delta, int musicCount) {
    return AvailableRadioStations(musicCount, 0xff).Cycle(current, delta);
}

}
