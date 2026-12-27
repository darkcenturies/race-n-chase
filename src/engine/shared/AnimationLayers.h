#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace gta2k_animation {
using Bytes = std::vector<unsigned char>;
constexpr std::size_t MaxBytes = 16 * 1024 * 1024;
inline const std::set<std::string>& VehicleClips() {
    static const std::set<std::string> names = {"car_sit", "car_lsit", "car_sitp", "car_sitplo",
        "drive_l", "drive_r", "drive_lo_l", "drive_lo_r", "driveby_l", "driveby_r", "car_lb"};
    return names;
}
inline void Require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
inline std::uint32_t U32(const Bytes& data, std::size_t at) {
    Require(at <= data.size() && data.size() - at >= 4, "Truncated animation integer");
    return std::uint32_t(data[at]) | (std::uint32_t(data[at+1]) << 8) |
        (std::uint32_t(data[at+2]) << 16) | (std::uint32_t(data[at+3]) << 24);
}
inline void Put32(Bytes& data, std::size_t at, std::uint32_t value) {
    Require(at <= data.size() && data.size() - at >= 4, "Animation integer outside output");
    for (unsigned i = 0; i < 4; ++i) data[at+i] = static_cast<unsigned char>(value >> (8*i));
}
struct Chunk { std::size_t start, body, size, end; };
inline Chunk ReadChunk(const Bytes& data, std::size_t at, std::size_t limit, const char* tag) {
    Require(limit <= data.size() && at <= limit && limit - at >= 8, "Truncated animation chunk");
    Require(std::memcmp(data.data()+at, tag, 4) == 0, "Unexpected animation chunk");
    const std::size_t size = U32(data, at+4), padded = (size+3) & ~std::size_t(3);
    Require(padded <= limit-at-8, "Animation chunk exceeds its parent");
    return {at, at+8, size, at+8+padded};
}
inline std::string Name(const Bytes& data, std::size_t at, std::size_t count) {
    Require(count && count <= 256 && at <= data.size() && count <= data.size()-at, "Invalid animation name size");
    std::string name;
    for (std::size_t i=0; i<count && data[at+i]; ++i) {
        const auto c = data[at+i];
        Require(c >= 32 && c <= 126, "Invalid animation name");
        name += static_cast<char>(c >= 'A' && c <= 'Z' ? c+('a'-'A') : c);
    }
    Require(!name.empty() && name.size() < count, "Unterminated animation name");
    return name;
}
struct Track { std::string format; std::uint32_t frames; };
using Tracks = std::map<std::string, Track>;
inline Tracks ReadTracks(const Bytes& bytes, const Chunk& dgan, bool validateMotion) {
    const auto info = ReadChunk(bytes, dgan.body, dgan.body+dgan.size, "INFO");
    Require(info.size >= 4 && info.size <= 256, "Invalid animation sequence header");
    const auto count = U32(bytes, info.body);
    Require(count <= 64, "Animation sequence count exceeds rig capacity");
    Tracks tracks;
    auto at = info.end;
    for (std::uint32_t i=0; i<count; ++i) {
        const auto cpan = ReadChunk(bytes, at, dgan.body+dgan.size, "CPAN");
        const auto anim = ReadChunk(bytes, cpan.body, cpan.body+cpan.size, "ANIM");
        // Native III accepts the retained 48-byte headers as well as the
        // 44-byte bone-tag form; only bounded name/frame fields are required.
        Require(anim.size >= 32 && anim.size <= 256, "Invalid animation track header");
        const auto name = Name(bytes, anim.body, 28);
        const auto frames = U32(bytes, anim.body+28);
        Require(!tracks.count(name), "Duplicate animation bone");
        Track track{"", frames};
        if (frames) {
            Require(anim.end+8 <= cpan.body+cpan.size, "Missing animation keyframes");
            track.format.assign(reinterpret_cast<const char*>(bytes.data()+anim.end), 4);
            const std::size_t width = track.format == "KR00" ? 20 : track.format == "KRT0" ? 32 : track.format == "KRTS" ? 44 : 0;
            Require(width != 0, "Unsupported animation keyframes");
            const auto keys = ReadChunk(bytes, anim.end, cpan.body+cpan.size, track.format.c_str());
            Require(keys.size / width == frames && keys.size % width == 0 && keys.end == cpan.end,
                "Animation keyframe count differs");
            if (validateMotion) {
                float previous = -1.0f;
                for (std::uint32_t frame=0; frame<frames; ++frame) {
                    float values[11]{};
                    std::memcpy(values, bytes.data()+keys.body+frame*width, width);
                    for (std::size_t value=0; value<width/4; ++value)
                        Require(std::isfinite(values[value]), "Nonfinite animation motion");
                    const float norm = values[0]*values[0]+values[1]*values[1]+values[2]*values[2]+values[3]*values[3];
                    Require(norm > 0.25f && norm < 2.25f, "Invalid animation quaternion");
                    const float time = values[width/4-1];
                    Require(time >= 0 && time >= previous, "Invalid animation clock");
                    previous = time;
                }
            }
        } else Require(anim.end == cpan.end, "Unexpected empty animation track data");
        tracks.emplace(name, track);
        at = cpan.end;
    }
    Require(at == dgan.end, "Unexpected animation sequence data");
    return tracks;
}
struct Clip { std::string name; Chunk nameChunk, motion; Tracks tracks; };
struct Dictionary { Chunk root, info; std::string block; std::vector<Clip> clips; };
inline Dictionary Parse(const Bytes& bytes, bool validateMotion=false) {
    Require(bytes.size() <= MaxBytes, "Animation dictionary exceeds size limit");
    Dictionary result;
    result.root = ReadChunk(bytes, 0, bytes.size(), "ANPK");
    Require(result.root.end == bytes.size(), "Unexpected animation blocks or trailing bytes");
    result.info = ReadChunk(bytes, result.root.body, result.root.body+result.root.size, "INFO");
    Require(result.info.size >= 5 && result.info.size <= 256, "Invalid animation block header");
    result.block = Name(bytes, result.info.body+4, result.info.size-4);
    const auto count = U32(bytes, result.info.body);
    Require(count <= 2048, "Invalid animation slot count");
    std::set<std::string> names;
    auto at = result.info.end;
    for (std::uint32_t i=0; i<count; ++i) {
        const auto name = ReadChunk(bytes, at, result.root.body+result.root.size, "NAME");
        const auto key = Name(bytes, name.body, name.size);
        Require(names.insert(key).second, "Duplicate animation slot");
        const auto motion = ReadChunk(bytes, name.end, result.root.body+result.root.size, "DGAN");
        result.clips.push_back({key, name, motion, ReadTracks(bytes, motion, validateMotion)});
        at = motion.end;
    }
    Require(at == result.root.end, "Animation slot count differs");
    return result;
}
inline Bytes MergeVehicleClips(const Bytes& base, const Bytes& overlay) {
    const auto original = Parse(base), layer = Parse(overlay, true);
    Require(original.block == "ped" && layer.block == original.block, "Vehicle layer block differs");
    Require(layer.clips.size() == VehicleClips().size(), "Vehicle layer must contain exactly eleven clips");
    std::map<std::string, const Clip*> replacements;
    for (const auto& clip : layer.clips) {
        Require(VehicleClips().count(clip.name) != 0, "Vehicle layer includes unrelated motion");
        replacements.emplace(clip.name, &clip);
    }
    Bytes merged(base.begin(), base.begin()+original.info.end);
    for (const auto& clip : original.clips) {
        merged.insert(merged.end(), base.begin()+clip.nameChunk.start, base.begin()+clip.nameChunk.end);
        const auto found = replacements.find(clip.name);
        if (found == replacements.end()) {
            merged.insert(merged.end(), base.begin()+clip.motion.start, base.begin()+clip.motion.end);
            continue;
        }
        const auto& replacement = *found->second;
        Require(clip.tracks.size() == replacement.tracks.size(), "Vehicle layer rig mask differs");
        for (const auto& track : clip.tracks) {
            const auto other = replacement.tracks.find(track.first);
            Require(other != replacement.tracks.end(), "Vehicle layer bone differs");
            const bool promoted = clip.name == "driveby_l" && track.first == "swaist" &&
                track.second.format == "KR00" && other->second.format == "KRT0";
            Require(promoted || track.second.format == other->second.format, "Vehicle layer track type differs");
        }
        merged.insert(merged.end(), overlay.begin()+replacement.motion.start, overlay.begin()+replacement.motion.end);
        replacements.erase(found);
    }
    Require(replacements.empty(), "Active world is missing vehicle animation slots");
    Require(merged.size() <= MaxBytes, "Merged animation dictionary exceeds size limit");
    Put32(merged, 4, static_cast<std::uint32_t>(merged.size()-8));
    return merged;
}
class Input {
    const unsigned char* bytes;
    std::size_t size, position=0;
public:
    Input(const unsigned char* data, std::size_t count):bytes(data),size(count) {}
    bool IsMemory() const { return bytes != nullptr; }
    std::size_t Read(const char* destination, std::size_t count) {
        Require(position <= size && count <= size-position, "Animation read exceeds merged dictionary");
        std::memcpy(const_cast<char*>(destination), bytes+position, count);
        position += count;
        return count;
    }
    bool Seek(int offset, int whence) {
        const auto next = static_cast<std::int64_t>(whence == 0 ? 0 : whence == 1 ? position : size)+offset;
        Require(whence >= 0 && whence <= 2 && next >= 0 && static_cast<std::uint64_t>(next) <= size,
            "Animation seek exceeds merged dictionary");
        position = static_cast<std::size_t>(next);
        return false; // CFileMgr returns false for a successful seek.
    }
};
}
