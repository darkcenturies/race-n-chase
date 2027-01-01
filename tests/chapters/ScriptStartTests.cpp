#include "ScriptStart.h"
#include <iostream>
#include <stdexcept>
using namespace rnc::chapters;
using Data = std::vector<std::uint8_t>;

namespace {
Data fixture(std::wstring_view format) {
    bool sa = format == L"sa-pc", lcs = format == L"lcs-pc";
    Data bytes;
    for (unsigned i = 0; i < (sa ? 6u : 3u); ++i) {
        std::uint8_t marker = i ? std::uint8_t(sa ? i - 1 : 0) :
            format == L"iii-pc" ? 0 : sa ? 's' : 'm';
        bytes.insert(bytes.end(), {2, 0, std::uint8_t(lcs ? 6 : 1), std::uint8_t(bytes.size()+16), 0, 0, 0, marker});
        bytes.resize(bytes.size()+8);
    }
    bytes.insert(bytes.end(), {std::uint8_t(lcs ? 0xa9 : 0xa4), 3});
    if (sa) bytes.push_back(9);
    bytes.insert(bytes.end(), {'T','E','S','T',0,1,2,3});
    return bytes;
}
bool rejects(const Data& bytes, std::wstring_view format) {
    try { (void)decodeScriptStart(bytes, format); }
    catch (const std::runtime_error&) { return true; }
    return false;
}
int synthetic() {
    for (auto format : {L"iii-pc", L"vc-pc", L"sa-pc", L"lcs-pc"}) {
        auto bytes = fixture(format);
        const auto stop = bytes.size();
        bytes.insert(bytes.end(), {0xff, 0xff});
        auto start = decodeScriptStart(bytes, format);
        if (start.name != "TEST" || start.handled != 1 || start.opcode != 0xffff ||
            start.stop != stop || start.instructions.at(0).offset != start.entry) return 1;
        auto broken = bytes;
        broken[3] = 0;
        if (!rejects(broken, format)) return 2;
        while (!bytes.empty()) {
            bytes.pop_back();
            if (!rejects(bytes, format)) return 3;
        }
    }
    auto lcs = fixture(L"lcs-pc");
    lcs.insert(lcs.end(), {0x31,4,7,0xff,0x6f,1,7,1,1,0xa4,3});
    auto start = decodeScriptStart(lcs, L"lcs-pc");
    if (start.opcode != 0x03a4 || start.handled != 3 ||
        std::get<std::int32_t>(start.instructions[1].args[0]) != -1 ||
        std::get<std::int32_t>(start.instructions[2].args[1]) != 0) return 4;
    if (!rejects(lcs, L"vcs-disc")) return 5;
    auto iii = fixture(L"iii-pc");
    iii.insert(iii.end(), {5,0,2,8,0,6,0xe8,0xff,2,0});
    start = decodeScriptStart(iii, L"iii-pc");
    if (start.handled != 2 || start.opcode != 2 ||
        std::get<float>(start.instructions[1].args[1]) != -1.5f) return 6;
    iii[iii.size()-8] = 3;
    if (!rejects(iii, L"iii-pc")) return 7;
    auto sa = fixture(L"sa-pc");
    sa.insert(sa.end(), {0xc0,0,4,13,4,45,2,0,1,122,0,0,0,0,0,0xff,0xff});
    start = decodeScriptStart(sa, L"sa-pc");
    if (start.entry != 96 || start.instructions[1].command != StartCommand::SetTimeOfDay ||
        start.handled != 3 || start.stop != 122 || start.opcode != 0xffff) return 8;
    sa[98] = 0;
    if (!rejects(sa, L"sa-pc")) return 9;
    auto branch = fixture(L"lcs-pc");
    branch.insert(branch.end(), {
        0x18,0x86, 0x4d,0,6,76,0,0,0, // !E3: continue
        0x21,6, 0x4d,0,6,78,0,0,0,    // single player: jump
        0xff,0xff,
        0xd2,2,6,92,0,0,0,6,92,0,0,0,
        0x1c,4, // stop before launch
        5,0,204,2,4,0x80,0x3f, // compressed 1.0 at global byte 8
        0x51,0
    });
    start = decodeScriptStart(branch, L"lcs-pc");
    if (start.handled != 8 || start.stop != 90 || start.opcode != 0x041c ||
        std::get<float>(start.instructions.at(6).args[1]) != 1.f) return 13;
    branch[63] = 0xff;
    if (!rejects(branch, L"lcs-pc")) return 14;
    auto cycle = fixture(L"sa-pc");
    cycle.insert(cycle.end(), {2,0,1,107,0,0,0});
    if (!rejects(cycle, L"sa-pc")) return 15;
    return 0;
}
} // namespace

int main(int argc, char** argv) try {
    if (argc == 1) return synthetic();
    if (argc != 3) return 10;
    const std::string key = argv[1];
    auto type = key == "lcs-pc" ? ScriptFormat::Stories :
                key == "sa-pc" ? ScriptFormat::Extended : ScriptFormat::Classic;
    const auto scripts = Missions::open(argv[2], type);
    const auto start = decodeScriptStart(scripts.main(), std::wstring(key.begin(), key.end()));
    std::cout << key << ' ' << start.name << " entry=" << start.entry << " handled=" << start.handled
              << " stop=" << start.stop << " opcode=" << std::hex << start.opcode << '\n';
    return start.handled && !start.name.empty() ? 0 : 11;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 12;
}
