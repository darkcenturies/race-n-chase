#pragma once

#include "Missions.h"
#include <string>
#include <string_view>
#include <variant>

namespace rnc::chapters {

enum class StartCommand {
    ScriptName, SetInt, SetFloat, CopyFloat, DivideFloat, Fade,
    MissionTotal, ProgressTotal, RespectTotal, MaxWanted, CollectableTotal,
    DeathArrestState, SetTimeOfDay, RequestCollision, LoadScene, CreatePlayer,
    GetPlayerChar, SetFloatStat, SetIntStat, DisablePauseMenu, ClockEventWarning,
    CreateObjectNoOffset, DontRemoveObject, IsE3Build, IsMultiplayerActive,
    Jump, JumpIfFalse, GosubFile, Return, GlobalEquals, ShortcutPickup
};
struct StartGlobal { std::uint16_t offset; };
using StartOperand = std::variant<std::int32_t, float, StartGlobal, std::string>;
struct StartInstruction {
    std::uint32_t offset;
    std::uint16_t opcode;
    StartCommand command;
    std::vector<StartOperand> args;
};
struct ScriptStart {
    std::string name;
    std::uint32_t entry{}, stop{}, handled{};
    std::uint16_t opcode{}; // first instruction outside the supported startup subset
    std::vector<StartInstruction> instructions;
};

// Offsets are relative to Missions::main(), excluding any file prefix.
// Traces known branches for a new single-player retail game. The trace
// has no game-side effects and never runs mission scripts.
ScriptStart decodeScriptStart(Missions::Bytes main, std::wstring_view format);
} // namespace rnc::chapters
