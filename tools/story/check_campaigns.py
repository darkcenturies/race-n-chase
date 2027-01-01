"""Read-only PC story script audit. Run with --install CHAPTERS [--data KEY=ROOT].
Checks format and loader contracts, not opcode coverage or gameplay. Discovery
is limited to current saved paths and catalog folders beside the install, in
Games or the default Steam library. Supply other roots explicitly. Optional
--lcs-source compares against the unpatched upstream recovery declarations.
--save KEY=FILE checks a native slot against the selected script directory.
"""
import argparse
import bisect
import json
import os
from pathlib import Path
import re
import struct
import sys

import check_saves


# PC Script.h capacities (the Stories VM allocates its script space dynamically).
# format: header byte, main, overlay, missions, object names
LIMITS = {"iii-pc": (0, 131072, 32768, 120, 200),
          "vc-pc": (109, 225512, 35000, 120, 220),
          "sa-pc": (115, 200000, 69000, 200, 395),
          "lcs-pc": (109, None, None, 150, 305)}
BOUND = 64 * 1024 * 1024


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path, limit=BOUND):
    path = path.absolute()
    require(not path.drive.startswith("\\\\"), "network path")
    for part in reversed((path, *path.parents)):
        require(not part.is_symlink() and not getattr(part, "is_junction", lambda: False)(),
                f"linked path {part}")
    with path.open("rb") as f:
        data = f.read(limit + 1)
    require(len(data) <= limit, f"oversized file {path}")
    return data


def word(data, at):
    require(0 <= at <= len(data) - 4, f"truncated field at {at}")
    return struct.unpack_from("<I", data, at)[0]


def check_streams(table, img, version):
    # script11.cpp uses the archive count to walk the SCM table and looks
    # each name up in the archive before assigning the SCM byte length.
    maximum, count = word(table, 0), word(table, 4)
    require(count <= 82 and len(table) == 8 + count * 28, "invalid stream table")
    end = 8 + count * 32
    require(img[:4] == b"VER2" and word(img, 4) == count and end <= len(img),
            "script.img directory/count mismatch")
    entries = {}
    ranges = []
    for i in range(count):
        sector, blocks, packed, raw = struct.unpack_from("<IHH24s", img, 8 + 32*i)
        name = raw.partition(b"\0")[0].lower()
        start, stop = 2048 * sector, 2048 * (sector + blocks)
        require(not packed and end <= start < stop <= len(img), f"invalid IMG extent {name!r}")
        require(name.endswith(b".scm") and 4 < len(name) < 24 and name not in entries,
                f"invalid IMG name {name!r}")
        entries[name] = (start, stop)
        ranges.append((start, stop))
    ranges.sort()
    require(all(a[1] <= b[0] for a, b in zip(ranges, ranges[1:])), "overlapping IMG entries")
    version_entries = 0
    for i in range(count):
        raw, offset, size = struct.unpack_from("<20sII", table, 8 + i*28)
        name = raw.partition(b"\0")[0].lower() + b".scm"
        require(b"\0" in raw and name in entries, f"missing or duplicate stream {name!r}")
        start, stop = entries.pop(name)
        require(2 <= size <= min(maximum, stop-start), f"invalid stream size {name!r}")
        if offset == 0:
            version_entries += 1
            require(size == len(version), "invalid script.img version size")
            require(img[start:start+size] == version, "script.img version mismatch")
        else:
            require(any(img[start:start+size]), f"blank stream {name!r}")
    require(version_entries == 1, "expected one script.img version entry")
    return count


def check_recovery(source, data, offsets, globals_size, objects):
    # Derive locations from this OpenLCS checkout, never embed world data.
    text = read(source / "src/control/Script5.cpp").decode("utf-8")
    rows = re.search(r"WorldDoorBinding bindings\[\]\s*=\s*\{(.*?)\};", text, re.S)
    require(rows, "missing WorldDoorBinding source")
    bindings = re.findall(r"\{\s*(\d+),\s*(\d+),\s*CVector\(([^)]+)\)", rows[1])
    require(bindings and len(bindings) == rows[1].count("{"), "unknown door binding syntax")
    model = re.search(r'GetModelInfo\("([^"]+)", &modelId\).*?UsedObjectArray\[(\d+)\]',
                      text[rows.end():], re.S)
    require(model, "missing door model binding")
    index = int(model[2])
    require(objects[index*24:index*24+24].partition(b"\0")[0].lower() == model[1].encode().lower(),
            "door object binding mismatch")
    for address, variable, coords in bindings:
        ip, slot = int(address), int(variable)
        limit = bisect.bisect_right(offsets, ip)
        require(0 < limit < len(offsets) and ip + 24 <= offsets[limit],
                f"door binding outside overlay at {ip}")
        require(data[ip:ip+5] == struct.pack("<HBh", 0x02a0, 8, -index),
                f"door creation mismatch at {ip}")
        pos = ip + 5
        require(coords.count(",") == 2, "unknown door coordinate syntax")
        for coord in coords.split(","):
            size = {4: 2, 9: 4}.get(data[pos])
            require(size, f"invalid door argument at {pos}")
            actual = data[pos+1:pos+1+size].rjust(4, b"\0")
            require(actual == struct.pack("<f", float(coord.strip().rstrip("f"))),
                    f"door coordinate mismatch at {pos}")
            pos += 1 + size
        require(4*(slot+1) <= globals_size and word_global(slot) == data[pos:pos+2],
                f"door global mismatch at {pos}")
    player = re.search(r"playerCharBinding\[\]\s*=\s*\{(.*?)\};", text, re.S)
    args = re.findall(r"ARGUMENT_GLOBAL \+ (\d+), (0x[\dA-Fa-f]+)", player[1] if player else "")
    slots = [256*int(page) + int(low, 16) for page, low in args]
    require(len(slots) == 2 and 4*(max(slots)+1) <= globals_size and
            b"\xfa\x01" + b"".join(map(word_global, slots)) in data[:offsets[0]],
            "player script binding mismatch")
    return len(bindings) + 1


def word_global(slot):
    return bytes((204 + slot // 256, slot % 256))


def check_slot(fmt, script, slot):
    """Compare native PC saved script state with a previously validated SCM."""
    key = fmt.removesuffix("-pc")
    check_saves.verify(key, slot)
    data = script[8:] if key == "lcs" else script
    globals_size = word(data, 3)
    directory = word(data, globals_size + 3)
    if key == "sa":
        saved = word(slot, 322)
        require(saved == globals_size and slot[326:334] == data[:8],
                f"save globals {saved} differ from mounted {globals_size}")
        # CTheScripts::Save serializes brains, mission flags, swaps,
        # invisibility, blocked vehicles, LODs, animation groups and two flags.
        state = 70*20 + 8 + 25*16 + 20*8 + 20*4 + 10*8 + 8*20 + 2
        at = 326 + saved + state
        require(slot[at:at+16] == data[directory+8:directory+24],
                "saved mission directory differs from mounted script")
        return
    # check_saves has already validated the first record length and SCR tags.
    block = slot[4:4+word(slot, 0)]
    start = block.index(b"SCR\0", 192)
    saved = word(block, start+8)
    require(saved == globals_size and block[start+12:start+20] == data[:8],
            f"save globals {saved} differ from mounted {globals_size}")
    end = start + 16 + saved + word(block, start+12+saved) + (8 if key == "lcs" else 0)
    main = word(script, 0) if key == "lcs" else word(data, directory+8)
    require(word(block, end-12) == main and word(block, end-8) == word(data, directory+12)
            and block[end-4:end-2] == data[directory+16:directory+18],
            "saved mission directory differs from mounted script")
    stride, pc, depth = (544, 28, 16) if key == "lcs" else (136, 16, 6)
    for i in range(word(block, end)):
        ip = end + 4 + stride*i + pc
        require(word(block, ip) < main, f"thread {i} outside mounted main script")
        stack = struct.unpack_from("<H", block, ip+4+4*depth)[0]
        require(stack <= depth, f"thread {i} stack depth {stack} exceeds {depth}")


def verify(fmt, raw, img=None, source=None):
    signature, main_cap, overlay_cap, mission_cap, object_cap = LIMITS[fmt]
    stories, extended = fmt == "lcs-pc", fmt == "sa-pc"
    data = raw[8:] if stories else raw
    token = b"\x02\0" + bytes([6 if stories else 1])

    def jump(at, tag):
        to = word(data, at+3)
        require(at+8 <= to <= len(data) and data[at:at+3] == token and data[at+7] == tag,
                f"invalid {fmt} header at {at}")
        return to

    globals_size = jump(0, signature)
    table = jump(globals_size, 0)
    end = jump(table, int(extended))
    cursor = globals_size + 8
    result = {}
    if stories:
        count = word(data, cursor)
        cursor += 4
        require(cursor + 2*count + 4 <= table, "truncated saved globals")
        for (off,) in struct.iter_unpack("<H", data[cursor:cursor + 2*count]):
            require(8 <= off <= globals_size-4 and off % 4 == 0, f"bad saved global {off}")
        cursor += 2*count
        result["saved_globals"] = count
    objects = word(data, cursor)
    require(objects <= object_cap and cursor+4+24*objects == table, "bad object table")
    names = data[cursor+4:table]
    require(all(b"\0" in names[i:i+24] for i in range(24, len(names), 24)),
            "unterminated object name")
    main = word(raw, 0) if stories else word(data, table+8)
    maximum = word(data, table+12)
    if stories:
        require(word(raw, 4) == maximum, "mission prefix mismatch")
    else:
        require(main <= main_cap and maximum <= overlay_cap, "script buffer exceeded")
    count = word(data, table+16) & 65535
    start = table + (24 if extended else 20)
    require(0 < count <= mission_cap and start + 4*count == end and
            end < main < len(data) and 0 < maximum <= len(data), "bad mission directory")
    offsets = (*struct.unpack_from(f"<{count}I", data, start), len(data))
    require(offsets[0] == main, "main size mismatch")
    code = end
    if extended:
        require(word(data, table+20) <= 1024, "mission locals exceeded")
        after = jump(end, 2)
        version = jump(after, 3)
        code = jump(version, 4)
        require(code == version+16 and img is not None, "missing script.img or version")
        result["streams"] = check_streams(data[end+8:after], img, data[version+8:code])
    require(code+2 <= main and any(data[code:main]), "empty main script")
    calls = 0
    for i, (a, b) in enumerate(zip(offsets, offsets[1:])):
        require(a+2 <= b <= len(data) and b-a <= maximum and any(data[a:b]),
                f"invalid or blank mission {i}")
        # A leading GOSUB uses negative overlay-relative offsets or an
        # absolute address in main. Only inspect an actual instruction boundary.
        if data[a:a+3] == b"\x50\0" + token[2:]:
            require(b-a >= 7, f"truncated GOSUB in mission {i}")
            target = struct.unpack_from("<i", data, a+3)[0]
            require(0 < -target <= b-a-2 or code <= target <= main-2,
                    f"bad GOSUB target in mission {i}")
            calls += 1
    if stories and source:
        result["upstream_recovery_bindings"] = check_recovery(source, data, offsets, globals_size, names)
    return dict(result, missions=count, entry_calls=calls, objects=objects, main_bytes=main,
                last_bytes=len(data)-offsets[-2])


def locate(install, entry):
    marker = install / "userfiles" / entry["key"] / "data-root.txt"
    try:
        root = Path(read(marker, 131072).decode("utf-8-sig").split("\n")[0].strip())
        require(root.is_absolute(), "invalid data marker")
        return root
    except FileNotFoundError:
        pass
    bases = [install.parent, Path.home() / "Games"]
    if "ProgramFiles(x86)" in os.environ:
        bases.append(Path(os.environ["ProgramFiles(x86)"]) / "Steam/steamapps/common")
    manifest = Path(entry["manifest"])
    require(not manifest.anchor and ".." not in manifest.parts, "invalid manifest")
    roots = set()
    for folder in entry["folders"]:
        require(Path(folder).name == folder and folder not in ("", ".."), "invalid folder")
        for base in bases:
            root = base / folder
            if (root / manifest).is_file():
                roots.add(root)
    require(len(roots) == 1, "missing or ambiguous root, specify --data KEY=ROOT")
    return roots.pop()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", type=Path, required=True)
    parser.add_argument("--data", action="append", default=[], metavar="KEY=ROOT")
    parser.add_argument("--save", action="append", default=[], metavar="KEY=FILE")
    parser.add_argument("--lcs-source", type=Path)
    args = parser.parse_args(argv)
    try:
        catalog = json.loads(read(args.install / "chapters.json", 65536).decode("utf-8-sig"))
        entries = [e for e in catalog["chapters"] if e["format"] in LIMITS]
        overrides = dict(pair.split("=", 1) for pair in args.data)
        saves = [s.partition("=") for s in args.save]
        require(catalog["version"] == 1 and sorted(e["format"] for e in entries) == sorted(LIMITS),
                "expected one entry for each PC format")
        require(overrides.keys() <= {e["key"] for e in entries}, "unknown data override")
        require(all(k in {e["key"] for e in entries} and sep and path for k, sep, path in saves),
                "expected --save KEY=FILE for a known chapter")
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.error(str(exc))
    failed = False
    for entry in entries:
        fmt, key = entry["format"], entry["key"]
        try:
            require(re.fullmatch("[a-z0-9_-]{1,32}", key), "invalid key")
            root = Path(overrides[key]) if key in overrides else locate(args.install, entry)
            folder = root / ("data/script" if fmt == "sa-pc" else "data")
            script = read(folder / "main.scm")
            img = read(folder / "script.img") if fmt == "sa-pc" else None
            report = verify(fmt, script, img, args.lcs_source)
            print(key, root, " ".join(f"{k}={v}" for k, v in report.items()))
            for chapter, _, path in saves:
                if key != chapter:
                    continue
                try:
                    check_slot(fmt, script, read(Path(path), check_saves.MAX_BYTES))
                    print(key, path, "save script layout OK")
                except (ValueError, OSError) as exc:
                    failed = True
                    print(key, path, "FAIL", exc)
        except (OSError, ValueError, KeyError, TypeError) as exc:
            failed = True
            print(key, "FAIL", exc)
    print("Static checks only. Mission execution and reload untested.")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
