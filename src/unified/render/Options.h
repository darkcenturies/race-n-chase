#pragma once
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace rnc::render {
struct Options {
    uint32_t width = 0, height = 0, bgra = 0;
    float saturation = 1, contrast = 1, brightness = 0, glow = 0, glowSaturation = 1;
    bool enabled() const {
        return saturation != 1 || contrast != 1 || brightness != 0 || glow != 0;
    }
};
static_assert(sizeof(Options) == 32);

inline bool number(std::string_view& text, float& out, float min, float max, bool last) {
    if (text.empty()) return false;
    auto parsed = std::from_chars(text.data(), text.data()+text.size(), out);
    if (parsed.ec != std::errc{} || !std::isfinite(out) || out < min || out > max) return false;
    text.remove_prefix(parsed.ptr-text.data());
    if (last) return text.empty();
    if (text.empty() || text.front() != ',') return false;
    text.remove_prefix(1);
    return true;
}

inline Options settings(std::string_view grade, std::string_view glow, bool* valid = nullptr) {
    if (valid) *valid = false;
    Options out;
    if (!grade.empty() && (!number(grade,out.saturation,0,2,false) ||
        !number(grade,out.contrast,0,2,false) || !number(grade,out.brightness,-1,1,true))) return {};
    if (!glow.empty() && (!number(glow,out.glow,0,2,false) ||
        !number(glow,out.glowSaturation,0,2,true))) return {};
    if (valid) *valid = true;
    return out;
}
}
