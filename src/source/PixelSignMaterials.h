#pragma once
#include <cstring>

namespace gta2k_pixel {
// Reviewed sign materials from the selected campaign TXDs. Negative values
// describe luminous tubes (dark backing is masked); positive values describe
// backlit printed faces. Windows have their separate native overlay policy.
enum class SignType : unsigned char { None, WhiteTube, Tube, Face, Floodlight, Squid, Poster, Burger };
inline SignType ClassifySign(const char* texture)
{
    if (!texture) return SignType::None;
    if (!_stricmp(texture, "Floodlight")) return SignType::Floodlight;
    if (!_stricmp(texture, "Squid128lit")) return SignType::Squid;
    if (!_stricmp(texture, "poster7") || !_stricmp(texture, "poster5_64")) return SignType::Poster;
    if (!_stricmp(texture, "Fbk64")) return SignType::Burger;
    if (!_stricmp(texture, "neonwhite64")) return SignType::WhiteTube;
    const char* tubes[]={"neon_yellowstrip02_64","neon_bluestrip_64_luigi",
        "neon_yellowstrip_alt1_64","neon_yellowstrip_alt2_64","neon_redstrip_64","casinosign","kenjissign_128","sexclub7"};
    for(const auto* name:tubes)if(!_stricmp(texture,name))return SignType::Tube;
    const char* faces[]={"DoG128lit","Funcola128lit","ITE128lit","YFBC128lit",
        "doghouse128lit","Fbk64lit","SUMO_128lit","convenience01_64lit","convenience02_64lit",
        "convenience04_64lit","cut_128lit","poster2_128lit","poster4_128lit","flashback",
        "libertysoulfm128","virg128","girls_64a","bunny_128","decoclok_64",
        "noodle_128","headlit","lipslit","msxfm","ZIP_128lit","cinemaboard_64hv"};
    for(const auto* name:faces)if(!_stricmp(texture,name))return SignType::Face;
    return SignType::None;
}

inline float SignEmission(SignType type, int model)
{
    const bool floodlit = model == 1630 || model == 1631 || model == 1720;
    switch (type) {
    case SignType::WhiteTube:
    case SignType::Tube: return -5.f;
    case SignType::Face: return 1.8f;
    case SignType::Floodlight: return model == 1952 ? -4.5f : 0.f;
    case SignType::Squid: return floodlit ? 0.f : 1.8f;
    case SignType::Poster: return floodlit ? 1.8f : 0.f;
    case SignType::Burger: return model == 1720 ? 1.8f : 0.f;
    default: return 0.f;
    }
}

inline float SignEmission(const char* texture, int model)
{
    // Both detail meshes of lamppost1 put the lens alone on white64.
    // The pole uses Metal1_128. Other white64 surfaces must remain unlit.
    if (model == 1393 && texture && !_stricmp(texture, "white64")) return -5.f;
    return SignEmission(ClassifySign(texture), model);
}
}
