#include "Placements.h"
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace rnc::chapters {
namespace {
using Text = std::string_view;
using Error = std::runtime_error;
namespace fs = std::filesystem;

Text trim(Text text) {
    auto first = text.find_first_not_of(" \r\t");
    if (first == Text::npos) return {};
    return text.substr(first, text.find_last_not_of(" \r\t") - first + 1);
}

bool keyword(Text token, Text word) {
    if (token.size() != word.size()) return false;
    for (size_t i = 0; i < word.size(); ++i) {
        char c = token[i];
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c != word[i]) return false;
    }
    return true;
}

template<class F> void lines(const Mount& mount, const fs::path& name, F process) {
    const auto path = mount.asset(name);
    if (!fs::file_size(path) || fs::file_size(path) > 64 * 1024 * 1024)
        throw Error("Empty or oversized placement file: " + name.u8string());
    std::ifstream input(path, std::ios::binary);
    if (!input) throw Error("Cannot read placement file: " + name.u8string());
    std::string line;
    unsigned n = 0;
    while (std::getline(input, line)) {
        ++n;
        if (n == 1 && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        if ((n == 1 && line.starts_with("bnry")) || line.find('\0') != line.npos)
            throw Error("Binary input in text placement list: " + name.u8string());
        auto text = trim(Text(line).substr(0, line.find_first_of("#;")));
        if (text.empty()) continue;
        try {
            if (!process(text)) return;
        } catch (const Error& e) {
            throw Error(name.u8string() + ":" + std::to_string(n) + ": " + e.what());
        }
    }
    if (input.bad()) throw Error("Failed reading placements: " + name.u8string());
}

template<class T> T number(Text token) {
    T value{};
    if (token.starts_with('+')) token.remove_prefix(1);
    auto end = token.data() + token.size();
    auto result = std::from_chars(token.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
        throw Error("Invalid placement number");
    return value;
}

Placement instance(Text line, size_t count) {
    std::array<Text, 13> fields{};
    size_t used = 0;
    while (!line.empty() && used < fields.size()) {
        auto word = line.substr(0, line.find_first_of(", \t"));
        if (word.empty()) throw Error("Missing instance field");
        fields[used++] = word;
        line = trim(line.substr(word.size()));
        if (line.starts_with(',')) line = trim(line.substr(1));
    }
    if (used != count || !line.empty()) throw Error("Unsupported instance layout");
    // III stores XYZ after the model name. VC, SA and OpenLCS insert an area ID.
    const size_t xyz = count == 12 ? 2 : 3;
    Placement item{};
    item.model = number<uint32_t>(fields[0]);
    for (unsigned i=0; i<3; ++i) {
        item.position[i] = number<float>(fields[xyz+i]);
        if (count != 11) item.scale[i] = number<float>(fields[xyz+3+i]);
    }
    const size_t rotation = count == 11 ? xyz+3 : xyz+6;
    for (unsigned i=0; i<4; ++i) item.rotation[i] = number<float>(fields[rotation+i]);
    item.hasRotation = true;
    return item;
}
} // namespace

Placement parsePlacement(const Mount& mount, std::string_view line) {
    const auto& format = mount.chapter.format;
    size_t count;
    if (format == L"iii-pc") count = 12;
    else if (format == L"sa-pc") count = 11;
    else if (format == L"vc-pc" || format == L"lcs-pc") count = 13;
    else throw Error("Chapter does not use a supported text IPL format");

    return instance(trim(line.substr(0,line.find('#'))),count);
}

std::vector<Placement> readPlacements(const Mount& mount, const fs::path& manifest) {
    std::vector<Placement> objects;
    lines(mount, manifest, [&](Text line) {
        auto key = line.substr(0, line.find_first_of(" \t"));
        if (keyword(key, "exit")) return false;
        if (!keyword(key, "ipl")) return true;
        auto name = trim(line.substr(key.size()));
        if (name.empty()) throw Error("Missing IPL path");
        bool inst = false;
        lines(mount, fs::u8path(name), [&](Text row) {
            if (keyword(row, "end")) inst = false;
            else if (!inst) inst = keyword(row, "inst");
            else {
                if (objects.size() >= 4000000) throw Error("Placement limit exceeded");
                objects.push_back(parsePlacement(mount,row));
            }
            return true;
        });
        if (inst) throw Error("Unterminated instance section");
        return true;
    });
    return objects;
}
} // namespace rnc::chapters
