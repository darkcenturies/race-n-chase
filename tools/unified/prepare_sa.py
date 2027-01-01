"""Adapt a disposable reSA 8fcf1fc5 source tree before configuring its Windows port."""
from pathlib import Path
import argparse
import shutil


def prepare(source):
    port = source / "port/linux"
    platform = port / "platform/osw_linux.cpp"
    cmake = port / "CMakeLists.txt"
    original = platform.read_text(encoding="utf-8")
    config = cmake.read_text(encoding="utf-8")
    main = "int main(int argc, char **argv)"
    frame = "RsEventHandler(rsIDLE, (void *)TRUE);"
    target = "add_executable(gta_sa "
    if any(text.count(key) != 1 for text, key in
           [(original, main), (original, frame), (config, target)]):
        raise ValueError("Unsupported or already prepared reSA source")
    adapter = Path(__file__).resolve().parents[2] / "src/unified"
    files = ("RncPlayer.h", "SaPlayer.cpp", "WorldAdapter.inc", "RncWorldState.h", "WorldFeed.h")
    world = source / "src/Game/Core/Game.cpp"
    body = world.read_text(encoding="utf-8")
    tick = "CWorld::Process();"
    if body.count(tick) != 1:
        raise ValueError("Unexpected world tick")
    for name in files:
        if (port / name).exists():
            raise FileExistsError(port / name)
    for name in files:
        shutil.copyfile(adapter / name, port / name)
    shutil.copyfile(adapter / "WorldStep.inc", world.parent / "RncWorldStep.inc")
    world.write_text(body.replace(tick, tick + '\n#include "RncWorldStep.inc"'), encoding="utf-8")
    original = original.replace(main, 'extern "C" void RncSaFrame();\nint RncSaMain(int argc, char **argv)')
    platform.write_text(original.replace(frame, frame + "\n                    RncSaFrame();"),
                        encoding="utf-8", newline="\n")
    config = config.replace(target, "add_library(gta_sa MODULE SaPlayer.cpp ")
    config += '\nset_target_properties(gta_sa PROPERTIES PREFIX "" OUTPUT_NAME "player")\ntarget_link_options(gta_sa PRIVATE -static)\n'
    cmake.write_text(config, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    prepare(parser.parse_args().source)
