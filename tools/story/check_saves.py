"""Read-only integrity checks for Chapters campaign slots. No game required.

    python tools/story/check_saves.py --install INSTALL --require-all
    python tools/story/check_saves.py --chapter vc FILE_OR_FOLDER [...]

Derived from GenericGameStorage.cpp, PCSave.cpp and Script5.cpp in the PC
sources, engine/shared/SaveLayout.h and engine/integration/CollectionSave.inc,
and SA SaveLoad/{GenericGameStorage_overlap,savegame_overlay}.cpp. Checks
native container, checksum and selected loader invariants, not every object
reference, installed script compatibility, or a successful gameplay reload.
Only classic III and the current OpenLCS V7 writer are targeted.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import sys


PREFIX = {"iii": "GTA3sf", "vc": "GTAVCsf", "sa": "GTASAsf", "lcs": "GTAVCsf"}
MAX_BYTES = 1024 * 1024  # Inspector bound, not a native format field.
TAGS = {9: b"RST", 10: b"RDR", 11: b"ZNS", 12: b"GNG", 13: b"CGN",
        15: b"AUD", 19: b"PTP"}
VC_TAGS = {index + (3 if index == 19 else 1): tag for index, tag in TAGS.items()}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def word(buf, offset=0):
    require(0 <= offset <= len(buf) - 4, "truncated field")
    return struct.unpack_from("<I", buf, offset)[0]


def check_scripts(key, first):
    # The LCS7 signature follows the saved timer and eleven radio positions.
    if key == "lcs":
        require(first[232:236] == b"LCS7", "unsupported OpenLCS version")
    offsets = {"iii": (192, 188), "vc": (228,), "lcs": (236,)}
    start = next((i + 4 for i in offsets[key] if first[i+4:i+8] == b"SCR\0"), None)
    require(start is not None, "missing script header")
    script = first[start:]
    require(word(first, start - 4) == len(script) and word(script, 4) == len(script) - 8,
            "invalid script length")
    globals_size = word(script, 8)
    state_size = word(script, 12 + globals_size)
    # LCS SCRIPT_DATA_SIZE counts 32 collectives, 80 swaps and 52 invisibility
    # entries. LastMissionPassedTime and NextFreeCollectiveIndex are additional.
    require(state_size == {"iii": 968, "vc": 584, "lcs": 1972}[key],
            "unsupported script state size")
    end = 16 + globals_size + state_size + (8 if key == "lcs" else 0)
    count = word(script, end)
    # OpenLCS config.h undefines COMPATIBLE_SAVES. Its x64 CRunningScript
    # includes two native pointers and is 544 bytes, not the legacy 536.
    stride = 544 if key == "lcs" else 136
    require(count <= 128 and end + 4 + stride * count == len(script),
            "invalid script thread table")
    if key == "iii":
        require(word(first, 68) < 4, "invalid III level")
        for i in range(count):
            require(word(script, end + 4 + stride * i + 16) < 128 * 1024,
                    "invalid script instruction pointer")
    return count


def check_iii(index, block, size):
    fixed = {1: (1566,), 2: (5484,), 6: (1032, 1160), 7: (9492,), 8: (2608,),
             9: (292,), 10: (1544,), 11: (10100,), 12: (152,), 13: (11548,),
             17: (420, 424), 18: (200,), 19: (744,)}
    if index in fixed:
        require(size in fixed[index], f"unsupported classic III record {index}")
    if index == 1:
        require(word(block, 4) == 1, "invalid player count")
    elif index == 3:
        cars, boats = word(block, 4), word(block, 8)
        require(cars + boats <= 110 and size == 8 + cars * 1458 + boats * 1166,
                "invalid vehicle pool")
    elif index == 4:
        count = word(block, 4)
        require(count <= 450 and size == 4 + 84 * count, "invalid object pool")
    elif index == 14:
        count = word(block, 4)
        require(count <= 500 and size == 4 + (count + 1) * 136, "invalid particles")
    elif index == 15:
        count = word(block, 12)
        require(count <= 256 and size == 12 + count * 24, "invalid audio objects")
    elif index == 16:
        require(size >= 106, "truncated player info")


def check_records(key, body):
    marker = 262144 if key == "lcs" else 201729
    records = 23 if key == "vc" else 20
    tags = VC_TAGS if key == "vc" else TAGS
    offset = index = total = 0
    while offset < len(body):
        length = word(body, offset)
        offset += 4
        limit = 102400 if key == "lcs" else 55000
        if key == "iii" and (index in (3, 14) or index >= records):
            limit = 220000
        require(index < 40 and 0 < length <= limit and length % 4 == 0
                and offset + length <= len(body), f"invalid length at record {index}")
        block = body[offset:offset+length]
        if index == 0:
            require((word(block, 64) & 0xFFFFFF) == marker, "wrong chapter size marker")
            threads = check_scripts(key, block)
        elif index < records:
            size = word(block)
            require((size + 3) // 4 * 4 == length - 4, f"invalid nested size at record {index}")
            if index in tags:
                require(size >= 8 and block[4:8] == tags[index] + b"\0"
                        and word(block, 8) == size - 8, f"invalid tag at record {index}")
            if key == "iii":
                check_iii(index, block, size)
        # Native padding may repeat a previous record's bytes.
        offset += length
        total += length
        index += 1
    # Align the writer's payload budget after subtracting the checksum.
    expected = ((marker - 4) + 3) & ~3
    require(index >= records and total == expected, "incomplete record stream")
    return {"records": index, "threads": threads}


def check_sa(body):
    # BLOCK has no length prefix. Later markers can also occur in script
    # strings or padding, so only check the lower bound and known boundaries.
    require(len(body) + 4 >= 0x31800 and body.startswith(b"BLOCK")
            and body[317:322] == b"BLOCK" and body.count(b"BLOCK") >= 28,
            "invalid SA block stream")
    fields = body[5:317]
    for i in (0x86, 0x8B):
        require(fields[i] < 24 and fields[i + 1] < 60, "invalid SA clock")
    old, new, forced = struct.unpack_from("<HHh", fields, 0xA8)
    require(old < 23 and new < 23 and -1 <= forced < 23 and word(fields, 0xCC) < 8
            and word(fields, 0xD8) < 23, "invalid SA weather or timecycle")
    require(word(fields, 0xC0) in (1, 2, 3), "invalid SA camera zoom")
    globals_size = word(body, 322)
    require(7 <= globals_size <= len(body) - 326 and word(body, 329) == globals_size,
            "invalid SA script globals")
    return {"script_globals_bytes": globals_size}


def verify(key, data):
    """Raise ValueError on a failed check, otherwise return inspected metadata."""
    require(key in PREFIX, "unknown chapter")
    require(8 <= len(data) <= MAX_BYTES and len(data) % 4 == 0, "unsupported file size")
    body = data[:-4]
    require((sum(body) & 0xFFFFFFFF) == word(data, len(body)), "checksum mismatch")
    info = check_sa(body) if key == "sa" else check_records(key, body)
    return {"bytes": len(data), **info}


def inspect(key, path):
    result = {"chapter": key, "file": str(path)}
    try:
        require(path.is_file() and not path.is_symlink(), "expected a regular file")
        with path.open("rb") as stream:
            result.update(verify(key, stream.read(MAX_BYTES + 1)))
    except (ValueError, OSError) as exc:
        result["error"] = str(exc)
    return result


def main(args=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--install", type=Path)
    source.add_argument("--chapter", choices=PREFIX)
    parser.add_argument("paths", type=Path, nargs="*")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require-all", action="store_true", help="fail if any requested chapter has no slots")
    opts = parser.parse_args(args)
    if opts.install:
        if opts.paths or not opts.install.is_dir():
            parser.error("--install expects one existing install folder")
        folders = {k: [opts.install / "userfiles" / k / "saves"] for k in PREFIX}
    else:
        if not opts.paths:
            parser.error("--chapter needs at least one save file or folder")
        folders = {opts.chapter: opts.paths}
    results, missing = [], []
    for key, paths in folders.items():
        pattern = re.compile(PREFIX[key] + r"[1-9][0-9]*\.b", re.I)
        count = len(results)
        for path in paths:
            if opts.install and not path.exists():
                continue
            if path.is_dir():
                try:
                    files = sorted(p for p in path.iterdir() if pattern.fullmatch(p.name))
                except OSError as exc:
                    results.append({"chapter": key, "file": str(path), "error": str(exc)})
                    continue
            else:
                files = [path]
            results.extend(inspect(key, file) for file in files)
        if count == len(results):
            missing.append(key)
    failed = sum("error" in row for row in results)
    if opts.json:
        print(json.dumps({"slots": results, "missing": missing, "failed": failed}, indent=2))
    else:
        for row in results:
            status = "FAIL " + row["error"] if "error" in row else f"OK ({row['bytes']} bytes)"
            print(row["chapter"], row["file"], status)
        for key in missing:
            print(key, "no slots found")
        if results:
            print(f"{len(results)-failed}/{len(results)} offline checks passed. Gameplay reload not tested.")
    return int(bool(failed or not results or (opts.require_all and missing)))


if __name__ == "__main__":
    sys.exit(main())
