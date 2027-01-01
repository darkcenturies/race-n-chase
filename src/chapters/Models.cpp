#include "Models.h"
#include "Campaign.h"
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace rnc::chapters {
namespace {
namespace fs = std::filesystem;
using Text = std::string_view;
using Error = std::runtime_error;

Text trim(Text line) {
    const auto first = line.find_first_not_of(" \t\r");
    if (first == Text::npos) return {};
    return line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
}

std::string lowercase(Text token) {
    std::string key(token);
    for (auto& ch : key)
        if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    return key;
}

template<class F> void lines(const Mount& source, const fs::path& name, F process) {
    const auto path = source.asset(name);
    const auto size = fs::file_size(path);
    if (!size || size > 64 * 1024 * 1024) throw Error("Empty or oversized model file");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw Error("Cannot read model file");
    std::string line;
    unsigned n = 0;
    while (std::getline(input, line)) {
        ++n;
        if (n == 1 && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        if (line.find('\0') != line.npos) throw Error("Binary input in model file");
        const auto text = trim(Text(line).substr(0, line.find_first_of("#;")));
        if (text.empty()) continue;
        try {
            if (!process(text)) return;
        } catch (const Error& e) {
            throw Error(name.string() + ":" + std::to_string(n) + ": " + e.what());
        }
    }
    if (input.bad()) throw Error("Failed reading model file");
}

template<class T> T number(Text token) {
    if (token.starts_with('+')) token.remove_prefix(1);
    T value{};
    const auto end = token.data() + token.size();
    const auto result = std::from_chars(token.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
        throw Error("Invalid model number");
    return value;
}

std::string stem(Text name) {
    if (name.empty() || name.size() > 20 || name.find_first_of("/\\:") != Text::npos ||
        name == "." || name == "..") throw Error("Invalid archive name");
    return lowercase(name);
}

enum class Section { Ignore, Object, Timed, Animated };

void add(Models& models, Section section, Text row) {
    std::array<Text, 10> fields{};
    size_t count = 0;
    while (!row.empty()) {
        const auto field = row.substr(0, row.find_first_of(", \t"));
        if (field.empty() || count == fields.size()) throw Error("Malformed model row");
        fields[count++] = field;
        row = trim(row.substr(field.size()));
        if (row.starts_with(',')) row = trim(row.substr(1));
    }
    const bool timed = section == Section::Timed;
    if (count < (timed ? 7u : 5u)) throw Error("Short model row");
    const auto id = number<unsigned>(fields[0]);
    Model model{stem(fields[1]), stem(fields[2])};
    const auto end = count - (timed ? 2 : 0);
    model.flags = number<unsigned>(fields[end - 1]);
    if (timed) {
        model.timeOn = number<unsigned>(fields[end]);
        model.timeOff = number<unsigned>(fields[end + 1]);
        if (model.timeOn > 24 || model.timeOff > 24) throw Error("Invalid model hours");
    }

    // Compact rows omit the mesh count. ANIM inserts the animation name.
    // Classic rows can also appear alongside compact ones in a single install.
    size_t first = 3;
    if (section == Section::Animated) {
        if (end != 6) throw Error("Invalid animated object");
        first = 4;
    } else if (end != 5) {
        if (end > 8 || number<unsigned>(fields[3]) != end - 5)
            throw Error("Invalid model mesh count");
        first = 4;
    }
    bool damaged = false;
    for (auto i = first; i < end - 1; ++i) {
        const auto distance = number<float>(fields[i]);
        if (distance < 0) throw Error("Negative model distance");
        // A non-increasing distance starts the damaged variant's LODs.
        if (i != first && distance <= model.distance) damaged = true;
        if (!damaged) model.distance = distance;
    }
    models.insert_or_assign(id, std::move(model));
    if (models.size() > 262144) throw Error("Model index limit exceeded");
}

void definitions(const Mount& source, const fs::path& name, Models& models) {
    Section section = Section::Ignore;
    lines(source, name, [&](Text line) {
        if (line.find_first_of(", \t") == Text::npos) {
            const auto key = lowercase(line);
            if (key == "objs") section = Section::Object;
            else if (key == "tobj") section = Section::Timed;
            else if (key == "anim") section = Section::Animated;
            else if (key == "end") section = Section::Ignore;
            else if (section != Section::Ignore) throw Error("Malformed model row");
        } else if (section != Section::Ignore) add(models, section, line);
        return true;
    });
    if (section != Section::Ignore) throw Error("Unterminated model section");
}
} // namespace

Models readModels(const Campaign& campaign) {
    const auto& source = campaign.source;
    Models models;
    auto manifest = [&](const fs::path& name) {
        lines(source, name, [&](Text line) {
            const auto word = line.substr(0, line.find_first_of(" \t"));
            const auto key = lowercase(word);
            if (key == "exit") return false;
            if (key == "ide") {
                const auto path = trim(line.substr(word.size()));
                if (path.empty()) throw Error("Missing IDE path");
                definitions(source, fs::u8path(path), models);
            }
            return true;
        });
    };
    if (source.chapter.manifest.empty()) throw Error("This layout has no text model manifest");
    const fs::path base = "data/default.dat";
    if (fs::exists(source.data / base) && source.chapter.manifest != base) manifest(base);
    manifest(source.chapter.manifest);
    if (models.empty()) throw Error("No model definitions found");
    return models;
}
} // namespace rnc::chapters
