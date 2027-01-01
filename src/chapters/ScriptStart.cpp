#include "ScriptStart.h"
#include <bit>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace rnc::chapters {
namespace {
using Command = StartCommand;
enum class Dialect { III, VC, SA, LCS };
Dialect dialect(std::wstring_view key) {
    if (key == L"iii-pc") return Dialect::III;
    if (key == L"vc-pc") return Dialect::VC;
    if (key == L"sa-pc") return Dialect::SA;
    if (key == L"lcs-pc") return Dialect::LCS;
    throw std::runtime_error("Unsupported startup script format");
}

// Signatures describe encoded arguments (i integer, f float, g global
// reference, s fixed label). Identical IDs can mean different things in
// Stories. Keep the two opcode sets separate after the early common range.
struct Spec { Command command; const char* signature; };
Spec lookup(Dialect kind, std::uint16_t op) {
    if (op == 0x00c0) return {Command::SetTimeOfDay, "ii"};
    if (op == 2 && (kind == Dialect::SA || kind == Dialect::LCS)) return {Command::Jump, "i"};
    if (kind == Dialect::LCS) {
        switch (op) {
        case 0x0618: case 0x8618: return {Command::IsE3Build, ""};
        case 0x0621: case 0x8621: return {Command::IsMultiplayerActive, ""};
        case 0x004d: return {Command::JumpIfFalse, "i"};
        case 0x02d2: return {Command::GosubFile, "ii"};
        case 0x0051: return {Command::Return, ""};
        case 0x0038: return {Command::GlobalEquals, "gi"};
        case 0x0004: return {Command::SetInt, "gi"};
        case 0x0005: return {Command::SetFloat, "gf"};
        case 0x0086: return {Command::CopyFloat, "gg"};
        case 0x0592: return {Command::ShortcutPickup, "ffff"};
        case 0x03a9: return {Command::ScriptName, "s"};
        case 0x0431: return {Command::MissionTotal, "i"};
        case 0x0312: return {Command::ProgressTotal, "i"};
        case 0x066e: return {Command::DisablePauseMenu, "i"};
        case 0x0670: return {Command::ClockEventWarning, "iii"};
        case 0x01f5: return {Command::MaxWanted, "i"};
        case 0x016f: return {Command::Fade, "ii"};
        default: return {};
        }
    }
    if (kind == Dialect::SA) {
        if (op == 0x0997) return {Command::RespectTotal, "i"};
        if (op == 0x062a) return {Command::SetFloatStat, "if"};
        if (op == 0x0629) return {Command::SetIntStat, "ii"};
    }
    if (kind != Dialect::III && op == 0x04e4) return {Command::RequestCollision, "ff"};
    switch (op) {
    case 0x03a4: return {Command::ScriptName, "s"};
    case 0x0004: return {Command::SetInt, "gi"};
    case 0x0005: return {Command::SetFloat, "gf"};
    case 0x0086: return {Command::CopyFloat, "gg"};
    case 0x0015: return {Command::DivideFloat, "gf"};
    case 0x016a: return {Command::Fade, "ii"};
    case 0x042c: return {Command::MissionTotal, "i"};
    case 0x030d: return {Command::ProgressTotal, "i"};
    case 0x01f0: return {Command::MaxWanted, "i"};
    case 0x02ed: return {Command::CollectableTotal, "i"};
    case 0x0111: return {Command::DeathArrestState, "i"};
    case 0x03cb: return {Command::LoadScene, "fff"};
    case 0x0053: return {Command::CreatePlayer, "ifffg"};
    case 0x01f5: return {Command::GetPlayerChar, "gg"};
    case 0x029b: return {Command::CreateObjectNoOffset, "ifffg"};
    case 0x01c7: return {Command::DontRemoveObject, "g"};
    default: return {};
    }
}

struct Reader {
    Missions::Bytes data;
    Dialect kind;
    std::size_t pos{}, globals{};

    void require(bool valid) const {
        if (!valid) throw std::runtime_error("Malformed SCM startup at byte " + std::to_string(pos));
    }
    std::uint32_t take(unsigned n) {
        require(n <= data.size() - pos);
        std::uint32_t value = 0;
        for (unsigned i = 0; i < n; ++i) value |= std::uint32_t(data[pos++]) << (8 * i);
        return value;
    }
    void headers() {
        // The extra SA jumps pass over streamed scripts and supporting data.
        const unsigned count = kind == Dialect::SA ? 6 : 3;
        for (unsigned i = 0; i < count; ++i) {
            const auto from = pos;
            require(take(2) == 2 && take(1) == (kind == Dialect::LCS ? 6u : 1u));
            const auto target = take(4);
            require(target >= from + 8 && target < data.size());
            const auto marker = take(1);
            if (!i) {
                globals = target;
                const unsigned expected = kind == Dialect::III ? 0 : kind == Dialect::SA ? 's' : 'm';
                require(marker == expected);
            } else require(marker == (kind == Dialect::SA ? i - 1 : 0));
            pos = target;
        }
    }
    std::string label() {
        if (kind == Dialect::SA) require(take(1) == 9);
        require(data.size() - pos >= 8);
        auto text = reinterpret_cast<const char*>(data.data() + pos);
        pos += 8;
        std::size_t size = 0;
        while (size < 8 && text[size]) ++size;
        return {text, size};
    }
    StartOperand operand(char type) {
        if (type == 's') return label();
        const auto tag = take(1);
        const bool lcs = kind == Dialect::LCS;
        if (type == 'g') {
            // Legacy Script.h: ARGUMENT_GLOBAL follows two timers and
            // two blocks of 96 locals. The low byte completes a word index.
            if (lcs) require(tag >= 204 && tag < 230);
            else require(tag == 2);
            const auto offset = lcs ? 4 * ((tag - 204) * 256 + take(1)) : take(2);
            require(offset >= 8 && offset + 4 <= globals);
            return StartGlobal{std::uint16_t(offset)};
        }
        if (type == 'i') {
            if (lcs && tag == 1) return std::int32_t(0);
            if (tag == (lcs ? 6u : 1u)) return std::bit_cast<std::int32_t>(take(4));
            if (tag == (lcs ? 7u : 4u)) return std::int32_t(std::bit_cast<std::int8_t>(std::uint8_t(take(1))));
            require(tag == (lcs ? 8u : 5u));
            return std::int32_t(std::bit_cast<std::int16_t>(std::uint16_t(take(2))));
        }
        require(type == 'f');
        if (lcs) {
            if (tag == 1 || tag == 2) return 0.f;
            require((tag >= 3 && tag <= 5) || tag == 9);
            const unsigned bytes = tag == 9 ? 4 : tag - 2;
            const float value = std::bit_cast<float>(take(bytes) << (8 * (4 - bytes)));
            require(std::isfinite(value));
            return value;
        }
        require(tag == 6);
        if (kind == Dialect::III)
            return std::bit_cast<std::int16_t>(std::uint16_t(take(2))) / 16.f;
        const float value = std::bit_cast<float>(take(4));
        require(std::isfinite(value));
        return value;
    }
};
} // namespace

ScriptStart decodeScriptStart(Missions::Bytes main, std::wstring_view format) {
    Reader in{main, dialect(format)};
    in.headers();
    ScriptStart result;
    result.entry = static_cast<std::uint32_t>(in.pos);
    std::optional<bool> condition;
    std::vector<std::size_t> returns;
    std::unordered_map<unsigned, std::int32_t> constants;
    auto global = [&](unsigned offset) {
        auto found = constants.find(offset);
        if (found != constants.end()) return found->second;
        // Initial globals are the data between the first two header jumps.
        Reader initial{main, in.kind, offset};
        return std::bit_cast<std::int32_t>(initial.take(4));
    };
    unsigned hops = 0;
    for (;;) {
        result.stop = static_cast<std::uint32_t>(in.pos);
        result.opcode = static_cast<std::uint16_t>(in.take(2));
        auto spec = lookup(in.kind, result.opcode);
        if (!spec.signature) break;
        if (spec.command == Command::JumpIfFalse && !condition.has_value()) break;
        if (spec.command == Command::Return && returns.empty()) break;
        in.require(result.handled < 4096);
        StartInstruction instruction{result.stop, result.opcode, spec.command, {}};
        for (auto arg = spec.signature; *arg; ++arg)
            instruction.args.push_back(in.operand(*arg));
        if (spec.command == Command::ScriptName && result.name.empty())
            result.name = std::get<std::string>(instruction.args.front());
        const auto& args = instruction.args;
        auto ref = [&](unsigned i) { return std::get<StartGlobal>(args[i]).offset; };
        auto integer = [&](unsigned i) { return std::get<std::int32_t>(args[i]); };
        switch (spec.command) {
        case Command::IsE3Build:
        case Command::IsMultiplayerActive:
            // Legacy Script9.cpp returns false for both on the retail,
            // non-network build. Script.h inverts a negated comparison.
            condition = (result.opcode & 0x8000) != 0;
            break;
        case Command::SetInt:
            constants[ref(0)] = integer(1);
            break;
        case Command::SetFloat:
            constants[ref(0)] = std::bit_cast<std::int32_t>(std::get<float>(args[1]));
            break;
        case Command::CopyFloat:
            constants[ref(0)] = global(ref(1));
            break;
        case Command::GlobalEquals:
            condition = global(ref(0)) == integer(1);
            break;
        case Command::Jump:
        case Command::JumpIfFalse:
        case Command::GosubFile: {
            const auto target = integer(0);
            in.require(target >= 0 && unsigned(target) >= result.entry &&
                       std::size_t(target) + 2 <= main.size());
            if (spec.command == Command::GosubFile) {
                in.require(returns.size() < 8);
                returns.push_back(in.pos);
            }
            if (spec.command != Command::JumpIfFalse || !condition.value()) {
                in.require(++hops <= 128);
                in.pos = unsigned(target);
            }
            condition.reset();
            break;
        }
        case Command::Return:
            in.require(++hops <= 128);
            in.pos = returns.back();
            returns.pop_back();
            condition.reset();
            break;
        default: break;
        }
        result.instructions.push_back(std::move(instruction));
        ++result.handled;
    }
    return result;
}
} // namespace rnc::chapters
