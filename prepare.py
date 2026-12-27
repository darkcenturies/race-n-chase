"""Prepare the Windows Race'n'Chase engine without a game or the private Collection."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess
from tools.fetch import fetch, extract
from tools.collection.prepare_gta2000 import prepare


def stage_netfx(cache, target):
    """Keep arbitrary cache entries out of the C++ include search path."""
    pins = json.loads((Path(__file__).parent / "config/dependencies.json").read_bytes())
    target.mkdir(parents=True)
    for header in ("metahost.h", "mscoree.h"):
        data = (cache / header).read_bytes()
        if sha256(data).hexdigest() != pins[header]["sha256"]:
            raise ValueError("Unexpected SDK header " + header)
        (target / header).write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, default=Path("build"))
    parser.add_argument("--compile", action="store_true", help="Configure and build with CMake and MSVC")
    parser.add_argument("--generator", help="Visual Studio CMake generator (defaults to the installed version)")
    parser.add_argument("--qa", action="store_true", help="Include the private gameplay test harness")
    args = parser.parse_args()
    root = args.work.resolve()
    cache = root / "cache"
    tree = root / "source"
    if tree.exists():
        parser.error("Choose a fresh --work directory. The generated engine may contain edits.")
    deps = {key: fetch(key, cache / (key + ".zip"))
            for key in ("engine", "librw", "modloader", "hez", "rw", "ancestor")}
    for header in ("metahost.h", "mscoree.h"):
        fetch(header, cache / header)
    extract(deps["engine"], root / "sdk", ["vendor/openal-soft/", "vendor/mpg123/"])
    prepare(cache, deps["hez"], deps["rw"], deps["ancestor"], tree,
            collection_host=True, integrated_beta=True, qa=args.qa)
    print(f"Prepared Race'n'Chase in {tree}", flush=True)
    if args.compile:
        sdk = root / "sdk/vendor"
        includes = root / "sdk/netfx"
        stage_netfx(cache, includes)
        for project in ("engine", "modloader"):
            build = root / project
            flags = ["-G", args.generator] if args.generator else []
            flags += ["-DCMAKE_POLICY_DEFAULT_CMP0091=NEW",
                      "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"]
            if project == "engine":
                flags += ["-DLIBRW_PLATFORM=D3D9", "-DRE3_AUDIO=OAL",
                          f"-DOPENAL_INCLUDE_DIR={sdk}/openal-soft/include",
                          f"-DOPENAL_LIBRARY={sdk}/openal-soft/libs/Win64/OpenAL32.lib",
                          f"-Dmpg123_INCLUDE_DIR={sdk}/mpg123/include",
                          f"-Dmpg123_LIBRARIES={sdk}/mpg123/lib/Win64/libmpg123-0.lib",
                          f"-DCOLLECTION_NETFX_INCLUDE={includes}"]
            subprocess.run(["cmake", "-S", tree / project, "-B", build, "-A", "x64", *flags], check=True)
            subprocess.run(["cmake", "--build", build, "--config", "Release", "--parallel", "4"], check=True)


if __name__ == "__main__":
    main()
