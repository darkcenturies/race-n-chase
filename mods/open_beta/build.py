"""Build the standalone private package from compiled Race'n'Chase and locked assets."""
import argparse
import base64
import gzip
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET
from zipfile import ZipFile, ZIP_DEFLATED

from .source import binaries, inputs
from .patch import VERSION
from .plugins import PAYLOADS
from . import additions, chinatown, garage, portland, road_seams, taxi
from . import bedford as avenue
from tools.open_beta.build import check_player_hold, scan_defender, verify_re3_release, write_profile_shortcuts
from tools.open_beta.verify import HERE, HOST, PRESET, digest, require
from .recipes import Recipes, digest as sha
from .original_payloads import annotate_models

SOURCE = Path(__file__).parent.resolve()
HELD_TESTER = "7c11b4f279aeba6b7aa6d2ade5625a04d90ac3bb6322f37087cf8008892d65ca"
HEADER = "bd569c910a7c465e481fd50af84e2871e81e2154e30ac510d98f953cc0d5a546"
OMIT = {"concrt140.dll", "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll",
        "msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll", "vccorlib140.dll",
        "vcruntime140.dll", "vcruntime140_1.dll", "vcruntime140_threads.dll",
        "ModLoaderMenu.dll"}
GROUPS = json.loads((HERE / "components.json").read_bytes())
GROUPS.update({label: [item["path"]] for label, item in additions.EXTRA.items()})
# Native-only folder. The switch lives on the shared Mod Loader page.
GROUPS["Skip Startup Videos"] = []
GROUPS["Scenery LODs"] = []
MOD_FOLDERS = {key.split(" / ")[-1] for key in GROUPS}
def managed_shortcuts():
    links = {}
    for line in (SOURCE / "data/launcher.tsv").read_text(encoding="utf-8-sig").splitlines():
        if not line.startswith("route\t"):
            continue
        _, mode, profile, name, icon = line.split("\t")
        if icon != "1" or name == "-":
            continue
        require(name.endswith(".lnk") and Path(name).name == name and not set(name) & set('/\\:') and
                mode.startswith("--") and mode[2:].isalnum() and profile and
                name.casefold() not in {k.casefold() for k in links} and mode not in links.values(),
                "Invalid shortcut registration")
        links[name] = mode
    require(links, "Missing shortcut registrations")
    return links


LAUNCH = managed_shortcuts()
DATA = "engine/"


def player_version(guide):
    """Keep the printed guide, mounted VERSION.txt and menu on the same release."""
    header = guide.splitlines()[2:3]
    prefix = b"Windows x64  |  Open Beta "
    label = header[0][len(prefix):] if header and header[0].startswith(prefix) else b""
    require(len(label) <= 20 and label.isascii() and VERSION.fullmatch(label.decode("ascii")),
            "Missing or invalid Open Beta release in player guide")
    return label.decode("ascii")


def version_file(version):
    return f"Version: Open Beta {version}\r\n".encode("ascii")


MENU_LOGO = "runtime/re3/models/race-n-chase.png"
LOCATIONS = "modloader/City & Roads/locations.dat"
TEAM = "modloader/Beta Credits/team.txt"
TABLES = {f"engine/profiles/{name}.tsv": f"data/{name}.tsv"
          for name in ("world", "vehicles", "missions", "interface", "room", "radio", "rewards", "launcher", "features", "resources", "groups", "weapons", "scripts", "outfits", "loading")}
MENU_GROUPS = "engine/profiles/open-beta-menu.tsv"

def reward_bank_target():
    paths = [line.split("\t")[2] for line in (SOURCE / "data/weapons.tsv").read_text(encoding="utf-8-sig").splitlines()
             if line.startswith("asset\trewardBank\t") and line.count("\t") == 2]
    require(len(paths) == 1 and paths[0].endswith(".ifp") and all(
        part and ".." not in part and part != "." and part.isascii() and
        all(c.isalnum() or c in "._-" for c in part) for part in paths[0].split("/")),
        "Expected one safe relative reward animation bank")
    return "modloader/GTA III Beta Story/Darkel Missions/files/" + paths[0]


def reward_poses(bank):
    """Keep the three Magnum clips and Minigun fire from the reviewed local PED bank."""
    data = bank.read_bytes()
    require(sha(data) == "04d3a51349f0c0569581ad058e6a65608b97e719ca10ec1417b3a5b54c58d9fa",
            "Unexpected weapon pose bank")
    # This pinned ANPK starts with the four reward clips. End before the first
    # mine NAME chunk, keeping every bone and key in the selected DGANs intact.
    poses = bytearray(data[:data.index(b"NAME\r\0\0\0vc_mine_hold\0")])
    struct.pack_into("<I", poses, 4, len(poses) - 8)
    struct.pack_into("<I", poses, 16, 4)
    require(sha(poses) == "a7b02bf0f583ff5b19b4e022a0027e0866af11e4540b569771b21016d9175a3b",
            "Unexpected Story weapon clips")
    return bytes(poses)


def layout():
    """Each menu switch owns one folder. Preserve subcomponents within that folder."""
    routes = {}
    for menu, parts in GROUPS.items():
        name = menu.split(" / ")[-1]
        for part in parts:
            child = part.split("/")[-1] if len(parts) > 1 else ""
            if "/Portland Final/" in part:
                child = "Portland/" + child
            if child == "GTA 2000 Mask Statue":
                child = "Mask Statue"
            routes[part + "/"] = "modloader/" + name + "/" + (child + "/" if child else "")
    routes["profiles/GTA III Beta Story/claude/"] = "modloader/Beta Claude/Outfits/"
    require(len(routes) == len(set(routes.values())), "Duplicate mod destination")
    return routes


def destination(name, routes):
    if name == HOST:
        return "rnc.exe"
    if name.startswith("runtime/"):
        relative = name.removeprefix("runtime/").removeprefix("re3/")
        if relative.startswith("modloader/.data/"):
            return DATA + relative.removeprefix("modloader/.data/")
        if relative.startswith("modloader/"):
            return DATA + "defaults/" + Path(relative).name
        if relative.endswith((".dll", ".exe", ".asi")):
            require("/" not in relative and not relative.endswith(".exe"), "Unexpected program " + name)
            return relative
        return DATA + "resources/" + relative
    if name.endswith("/collection-pack.xml"):
        return DATA + "packs/" + name.split("/")[-2] + ".xml"
    for origin, target in routes.items():
        if name.startswith(origin):
            rel = name[len(origin):].removeprefix("files/").replace("collection-live/", "live/")
            rel = rel.replace("variants/GTA III Beta/", "variants/Beta/")
            return target + rel
    raise ValueError("Unassigned mod file " + name)


def _registration(node, data):
    """Keep declarations and validated mission operations in the engine layout."""
    source, target = node.get("src"), node.get("path")
    require(sha(data) == node.get("sha"), "Modified registration " + source)
    if target.endswith("/story.xml"):
        story = ET.fromstring(data)
        require(story.tag == "story" and len(story) > 0, "Invalid mission changes")
        payload = bytearray(b"SCM1")
        for block in story:
            require(block.tag == "block", "Unknown mission operation")
            raw = base64.b64decode(block.text, validate=True)
            expected = bytes.fromhex(block.get("sha256"))
            require(raw and len(expected) == 32, "Invalid mission block")
            payload.extend(struct.pack("<II", int(block.get("offset")), len(raw)))
            payload.extend(expected)
            payload.extend(raw)
        node.tag = "metadata"
        del node.attrib["src"]
        node.text = base64.b64encode(payload).decode("ascii")
        node.set("path", target[:-4] + ".scmpatch")
        node.set("sha", sha(payload))
        return
    require(Path(target).name in {"mod.xml", "collection-pack.xml", "bundled-mods.xml", "original-files.xml"},
            "Unclassified XML input " + source)
    node.tag = "metadata"
    del node.attrib["src"]
    node.text = base64.b64encode(data).decode("ascii")


def embed_registrations(root, manifest):
    """Convert a previous layout in staging. Callers retire originals after publishing the new layout."""
    converted = []
    root = root.resolve()
    for node in manifest.findall("file"):
        if not node.get("src").lower().endswith(".xml"):
            continue
        path = (root / node.get("src")).resolve()
        require(path.is_relative_to(root), "Registration outside package")
        _registration(node, path.read_bytes())
        converted.append(path)
    return converted


# The original standalone input has the avenue road but lacks its paired
# office frontage. Keep the near mesh, LOD and expanded bounds together.
BEDFORD = avenue.PREFIX
COURT = "collision-overlays/data/maps/comsw/comsw.col"
BEDFORD_INPUTS = {
    "kb_ofis2.dff": "8cf43daea2d4c5e4c2b14ab8e72a7e2b2c81ecf95c0f7c8f786ccaffb35e6700",
    "lodofis2.dff": "114b56f4fc0ed715790ede5d1a896c56b236a3b9cff1bc5eafa4039648bc24df",
    COURT: avenue.INPUTS[avenue.SECTOR],
}
BEDFORD_ROAD = {
    "broadwaybuild3.dff": "fb5d2db1ad3dfcdd4e3893e13b3bc7b09c3dcf8159170e06a06d5a696133f270",
    "lodadwaybuild3.dff": "8285477628851a0ca506a5c5c40c6aea0b0c1ecfe90ac7426d6c29f0da19a2dd",
    "road_broadway02.dff": avenue.INPUTS[avenue.ROAD],
}


def bedford(collection):
    result = {}
    for name, expected in BEDFORD_INPUTS.items():
        data = (collection / BEDFORD / name).read_bytes()
        require(sha(data) == expected, "Unexpected Bedford repair " + name)
        result[BEDFORD + name] = data
    return result


def check_bedford(root, manifest):
    files = {BEDFORD + k: v for k, v in (BEDFORD_ROAD | BEDFORD_INPUTS).items()}
    check_map_files(root, manifest, files | avenue.OUTPUTS)


def check_map_files(root, manifest, files):
    routes = layout()
    for path, expected in files.items():
        src = destination(path, routes)
        matches = [f for f in manifest.findall("file") if f.get("path") == path]
        require(len(matches) == 1 and matches[0].get("src") == src and
                matches[0].get("sha") == expected and digest(root / src) == expected,
                "Missing or mismatched map file " + path)


CLUB_MODEL = "modloader/GTA III Beta/Beta Liberty City/Hepburn Heights and Red Light District/files/luigiclubout.dff"
CLUB_TILED = "e10a53a8bd1e5161d6141f3e8ad21757c201518497e6d9c23e97aa141159aaa5"


def club_passage(collection, archive):
    """Keep the corrected walls on the district exterior, including its E3 sign."""
    baseline = json.loads((HERE / "manifest.json").read_bytes())
    require(sha(archive.read(CLUB_MODEL)) == baseline[CLUB_MODEL], "Unexpected club exterior")
    mesh = (collection / "luigiclubout.dff").read_bytes()
    require(sha(mesh) == CLUB_TILED, "Unexpected tiled club exterior")
    return mesh


def check_models(root, manifest, recipes):
    check_map_files(root, manifest, {taxi.MODEL: taxi.OUTPUT, CLUB_MODEL: CLUB_TILED})
    club = destination(CLUB_MODEL, layout()).casefold()
    require(not any(row.get("path", "").casefold() == CLUB_MODEL.casefold()
                    or row.get("install", "").casefold() == club for row in recipes.findall("file")),
            "Conflicting club exterior recipe")
    routes = layout()
    for path in garage.INPUTS:
        require(not (root / destination(path, routes)).exists() and
                not any(f.get("path") == path for f in manifest.findall("file")),
                "Obsolete fire escape replacement " + path)
    for name, (start, size, expected) in garage.ORIGINALS.items():
        rows = [r for r in recipes.findall("file") if r.get("path") == garage.VARIANT + name]
        require(len(rows) == 1 and rows[0].get("sha") == expected and rows[0].get("size") == str(size)
                and rows[0].get("install") is None and len(rows[0]) == 1 and rows[0][0].tag == "copy" and rows[0][0].attrib == {
                    "source": garage.IMAGE, "start": str(start), "size": str(size),
                    "member": name.lower(), "offset": "0"},
                "Missing or mismatched fire escape " + name)


def mansion(collection, archive):
    """Replace the two reviewed Portland inputs before encoding the pack.

    The private exporter adapts the owner's PC model and only the affected
    collision record. Keep the original shutter and all profile priorities.
    """
    prefix = "modloader/GTA III Beta/Portland Final/"
    model = prefix + "City/files/franksclbase.dff"
    sector = prefix + "St Marks/files/data/maps/industne/industne.col"
    original = archive.read(sector)
    require(sha(original) == "223218e8541adec5ae9ab636457bd58032f5efc7b2b911b169a8cd8953b978be"
            and sha(archive.read(model)) == "1c0098ed90aa18018e469014a57ac686734a861f86f5733356738c4364579573",
            "Unexpected Portland inputs")
    folder = collection / "mansion/modloader/Story Mansion Access"
    mesh = (folder / "franksclbase.dff").read_bytes()
    record = (folder / "collision-overlays/data/maps/industne/industne.col").read_bytes()
    # Only the single franksclbase COLL belongs to this fix. The remainder
    # of the released sector differs from the editable map and must survive.
    start, size = 183484, 5616
    collision = original[:start] + record + original[start + size:]
    require(sha(mesh) == "e72974ea7c4cd53502568ac3b3c0d4902a8f9f27b29ea8705adcc35dbf606676"
            and sha(collision) == "9a569bc95e5c16059be169883d8ce59982e3d0aad73f2935efac322c8b21e5bf",
            "Unexpected mansion export")
    return {model: mesh, sector: collision}


def stage(archive, base, root, work, compiled, player, extra, *, qa=False, replacements=None):
    check_player_hold(player)
    require(set(compiled) == set(binaries(Path())) | {PRESET}, "Incomplete source build")
    require(set(compiled) - PAYLOADS.keys() <= set(archive.namelist()), "Source components missing from layout")
    routes = layout()
    recipes = Recipes(base, archive)
    guide = (SOURCE / "Read Me.txt").read_bytes()
    version = player_version(guide)
    manifest = ET.Element("layout", player=player, target="qa" if qa else "player", release=version)
    used = set()

    def save(name, data):
        require(name.casefold() not in used, "Duplicate file " + name)
        used.add(name.casefold())
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    for folder in routes.values():
        (root / folder).mkdir(parents=True, exist_ok=True)
    require(road_seams.OVERLAY not in extra, "Duplicate Staunton curb repair")
    extra = {**extra, MENU_LOGO: (SOURCE / "race-n-chase.png").read_bytes(),
             road_seams.OVERLAY: road_seams.generic_roads(recipes.source(road_seams.SECTOR))}
    require(not set(extra).intersection(archive.namelist()), "Overlapping mod inputs")
    require(garage.INPUTS.keys() | {taxi.MODEL} <= set(archive.namelist()), "Missing Beta model inputs")
    for name in sorted([*archive.namelist(), *extra], key=lambda n: not n.startswith("runtime/")):
        if name.endswith("/"):
            if name.startswith("modloader/"):
                ET.SubElement(manifest, "directory", path=name.rstrip("/"))
            continue
        if "/" not in name or name == PRESET or name.removeprefix("runtime/re3/") in OMIT:
            continue
        dest = destination(name, routes)
        if name == "runtime/re3/VERSION.txt":
            data = version_file(version)
        elif name in compiled:
            data = compiled[name].read_bytes()
        elif replacements and name in replacements:
            data = replacements[name]
        elif name in extra:
            data = extra[name]
        elif name.startswith("modloader/") and name.endswith(("/mod.xml", "/collection-pack.xml")):
            # Only the input archive uses the old profile grouping.
            registration = Path(name)
            data = (SOURCE / "modloader" / registration.parent.name / registration.name).read_bytes()
            require(data == archive.read(name), "Changed base registration " + name)
        else:
            data = archive.read(name)
        if garage.omit(name, data):
            continue
        if name == taxi.MODEL:
            data = taxi.repair(data)
        if name in avenue.INPUTS:
            data = avenue.repair(name, data)
        if not name.endswith((".exe", ".dll", ".asi", ".ini", ".xml")) and recipes.encode(name, name, data):
            node = recipes.xml[-1]
            recipes.publish(node, dest, save)
            for track in node.iter("flac"):
                audio = recipes.audio.pop(track.get("path"))
                track.set("path", dest[:-3] + "flac")
                save(track.get("path"), audio)
            continue
        if name != HOST:  # Never copy the running executable into the user cache.
            if name == "runtime/original-files.xml":
                data = annotate_models(data, recipes.source)
            node = ET.SubElement(manifest, "file", path=name, src=dest, sha=sha(data))
            if dest.lower().endswith(".xml"):
                _registration(node, data)
                continue
        save(dest, data)
    for group in GROUPS:
        ET.SubElement(manifest, "mod", name=group.split(" / ")[-1])
    for path, component in PAYLOADS.items():
        payload = compiled[path].read_bytes()
        save(path, payload)
        ET.SubElement(manifest, "native", path=path, id=component, sha=sha(payload))
    save(DATA + "Beta-defaults.ini", additions.preset(compiled[PRESET].read_bytes()))
    # Read directly by the Story launcher. A data update needs no new cache layout.
    save(LOCATIONS, (SOURCE / "locations.dat").read_bytes())
    save(TEAM, (SOURCE / "team.txt").read_bytes())
    for key, asset in TABLES.items():
        save(key, (SOURCE / asset).read_bytes())
    save(MENU_GROUPS, (SOURCE / "menu.tsv").read_bytes())
    save("Read Me.txt", guide)
    save("race-n-chase.ini", (SOURCE / "race-n-chase.ini").read_bytes())
    chinatown.restore(root, manifest)
    portland.restore(root, manifest, recipes.source)
    chinatown.add_classic_recipes(recipes.xml, recipes.source)
    garage.add_classic_recipes(recipes.xml, recipes.source)
    require(road_seams.WALL not in archive.namelist() and road_seams.WALL not in extra, "Duplicate seawall")
    road_seams.add_seawall(recipes, destination(road_seams.WALL, routes), save)
    recipes.write(work, save)
    (work / "layout.gz").write_bytes(gzip.compress(ET.tostring(manifest, encoding="utf-8"), mtime=0))
    print(len(recipes.xml.findall("file")), "reconstructed files", dict(recipes.counts), flush=True)


def compile_support(root, work, header, notices):
    require(digest(header) == HEADER, "Use the pinned dr_flac.h")
    notice = header.read_text(encoding="utf-8").split("ALTERNATIVE 2 - MIT No Attribution")[-1].split("*/")[0]
    require("Permission is hereby granted" in notice and len(notice) < 3000, "Missing dr_flac notice")
    require(sha(notices) == json.loads((HERE / "manifest.json").read_bytes())["credits.txt"],
            "Unexpected base notices")
    notices = (SOURCE.parents[1] / "docs/credits.txt").read_bytes()
    (root / "credits.txt").write_bytes(notices + ("\r\n\r\ndr_flac (MIT No Attribution)\r\n" + notice).encode())
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-property", "installationPath"],
                                 text=True).strip()
    vc = Path(vs) / "VC/Auxiliary/Build/vcvars64.bat"
    shutil.copyfile(SOURCE / "BetaFlac.cpp", work / "BetaFlac.cpp")
    shutil.copyfile(header, work / "dr_flac.h")
    subprocess.run('call "' + str(vc) + '" >nul && cl /nologo /O2 /MT /LD BetaFlac.cpp /Fe:Flac.dll',
                   cwd=work, shell=True, check=True)
    shutil.copyfile(work / "Flac.dll", root / DATA / "Flac.dll")
    layout_file = work / "layout.gz"
    metadata = ET.fromstring(gzip.decompress(layout_file.read_bytes()))
    metadata.set("decoder", digest(root / DATA / "Flac.dll"))
    layout_file.write_bytes(gzip.compress(ET.tostring(metadata, encoding="utf-8"), mtime=0))
    shutil.copyfile(layout_file, root / DATA / "layout.gz")
    shutil.copyfile(work / "recipes.gz", root / DATA / "recipes.gz")
    write_links(root)


def write_links(root):
    with TemporaryDirectory(dir=root.anchor, prefix=".rnc-") as directory:
        folder = Path(directory)
        write_profile_shortcuts(folder, LAUNCH, portable_target="rnc.exe", icon=r".\rnc.exe", icon_index=1)
        for name in LAUNCH:
            shutil.move(folder / name, root / name)


def verify_tree(root, player):
    check_player_hold(player)
    require({p.name for p in root.iterdir()} == set(LAUNCH) | {
                "Read Me.txt", "credits.txt", "rnc.exe", "engine", "modloader", "modloader.asi",
                "OpenAL32.dll", "libmpg123-0.dll", "race-n-chase.ini",
                "cleo_redux64.asi", "cleo", "bass64.dll", "re3.pdb"},
            "Unexpected standalone root")
    require(list(root.rglob("*.exe")) == [root / "rnc.exe"], "Unexpected additional executable")
    visible = {p.name for p in (root / "modloader").iterdir() if p.is_dir()}
    require(visible == MOD_FOLDERS, "Mod folders differ from switches")
    names = {f.relative_to(root).as_posix() for f in root.rglob("*") if f.is_file()}
    check_mod_files(names)
    with gzip.open(root / DATA / "layout.gz") as stream:
        manifest = ET.parse(stream).getroot()
    with gzip.open(root / DATA / "recipes.gz") as stream:
        recipes = ET.parse(stream).getroot()
    check_payload(names, manifest, recipes)
    version = player_version((root / "Read Me.txt").read_bytes())
    require(manifest.get("release") == version and
            (root / DATA / "resources/VERSION.txt").read_bytes() == version_file(version),
            "Menu version differs from the player guide")
    require((root / destination(MENU_LOGO, {})).read_bytes() == (SOURCE / "race-n-chase.png").read_bytes(),
            "Wrong Race & Chase logo")
    check_bedford(root, manifest)
    check_models(root, manifest, recipes)
    check_map_files(root, manifest, portland.OUTPUTS | {road_seams.OVERLAY: road_seams.OUTPUT})
    wall = [r for r in recipes.findall("file") if r.get("path") == road_seams.WALL]
    require(len(wall) == 1 and wall[0].get("sha") == road_seams.WALL_SHA and
            wall[0].get("install") == destination(road_seams.WALL, layout()),
            "Missing or mismatched Harwood seawall")
    require(digest(root / "rnc.exe") == player, "Game changed")
    require(not any(p.name.lower() in OMIT for p in root.rglob("*.dll")), "Unused runtime dependency")
    for name, args in LAUNCH.items():
        raw = (root / name).read_bytes()
        require(int.from_bytes(raw[20:24], "little") == 0xE9 and int.from_bytes(raw[56:60], "little") == 1, name)
        offset = 78 + int.from_bytes(raw[76:78], "little")
        for value in (r".\rnc.exe", args, r".\rnc.exe"):
            field = len(value).to_bytes(2, "little") + value.encode("utf-16le")
            require(raw.startswith(field, offset), name)
            offset += len(field)
        require(raw[offset:] == bytes(4), name)


def check_payload(names, manifest, recipes):
    """Every download must have a consumer, even inside a permitted folder."""
    from . import redux
    require({n.get("name") for n in manifest.findall("mod")} == MOD_FOLDERS,
            "Unexpected mod registration")
    expected = {row.attrib["src"] for row in manifest.findall("file")}
    expected.update(row.attrib["path"] for row in manifest.findall("native"))
    expected.update(row.attrib["path"] for row in recipes.iter() if row.tag in ("sample", "flac"))
    # Read directly by the launcher, Mod Loader and CLEO rather than mounted.
    expected.update(LAUNCH)
    expected.update({*TABLES, LOCATIONS, TEAM, MENU_GROUPS, "Read Me.txt", "credits.txt", "rnc.exe", "race-n-chase.ini",
                     "engine/Beta-defaults.ini", "engine/Flac.dll", "engine/import.bin",
                     "engine/layout.gz", "engine/recipes.gz",
                     "re3.pdb", "bass64.dll", "cleo_redux64.asi", "cleo/LICENSE.txt", "cleo/.config/manifest.json"})
    expected.update("cleo/cleo_plugins/" + name for name in redux.PLUGINS)
    expected.update("cleo/.config/" + name + ".json" for name in redux.DEFINITIONS)
    difference = expected ^ (set(names) - {"engine/manifest.json"})
    require(not difference, "Unreferenced or missing package files: " + ", ".join(sorted(difference)[:8]))


def check_mod_files(names):
    # A registration or README by itself is never an implementation.
    names = set(names)
    require(not any(n.lower().endswith((".patch", ".scmpatch")) or
                    n.lower().startswith("modloader/.data/") for n in names), "Legacy package file")
    require(not any(n.lower().endswith(".xml") for n in names), "Unexpected standalone XML file")
    for path in PAYLOADS:
        require(path in names, "Missing native mod " + path)
    content = {n.split("/")[1] for n in names if n.startswith("modloader/") and n.count("/") >= 2
               and Path(n).suffix.lower() not in {".xml", ".txt", ".md", ".ini"}}
    for group in GROUPS:
        require(group.split(" / ")[-1] in content, "Missing mod implementation " + group)
    members = {n.split("/")[1] for n in names if n.startswith("modloader/") and n.count("/") >= 2}
    require(members == MOD_FOLDERS, "Missing or unexpected archived mod folder")
    # A provider must not bypass the inventory by hiding in an approved folder.
    providers = {n for n in names if n.lower().startswith("modloader/") and
                 n.lower().endswith((".asi", ".dll", ".val", ".cleo"))}
    require(providers <= PAYLOADS.keys() | {"modloader/Trainer/trainer-re3.dll"},
            "Unexpected native mod provider")


def scan_staging(root, player):
    """Bind the entire staged tree to the bytes checked before creating the ZIP."""
    check_player_hold(player)

    def snapshot():
        return {f.relative_to(root).as_posix(): digest(f) for f in root.rglob("*") if f.is_file()}

    files = snapshot()
    require(files.get("rnc.exe") == player, "Staged engine changed")
    for name, value in files.items():
        if name.lower().endswith((".exe", ".dll", ".asi", ".cleo", ".val")):
            check_player_hold(value)
    scan_defender(root)
    require(snapshot() == files, "Staged files changed during Defender scan")
    return files


def check_space(parent, reserve_gb=100):
    require(type(reserve_gb) is int and reserve_gb >= 20, "Reserve at least 20 GB")
    require(shutil.disk_usage(parent).free > (reserve_gb + 4) * 1_000_000_000,
            f"Keep {reserve_gb} GB free plus 4 GB for staging")


def build(pair, base, header, root, output, source_work=None, collection=None,
          *, reserve_gb=100, qa=False, weapon_poses=None):
    if source_work is None:
        # Legacy tester-only invocations remain blocked before any file access.
        check_player_hold(HELD_TESTER)
        raise ValueError("A fresh source build is required")
    require(not output.with_suffix(".zip.sha256").exists() and not output.with_suffix(".manifest.json").exists(),
            "Choose a fresh manifest and checksum name")
    require(collection is not None, "Supply the local Collection assets")
    from . import redux
    require(not qa or output.name == "qa.zip", "QA builds require the scratch name qa.zip")
    compiled, player = inputs(source_work, pair, target="qa" if qa else "player")
    redux.fetch(source_work / "cache")
    require(digest(source_work / "source/engine/src/modelinfo/BetaTitle.inc") ==
            "1bca639edf8cec4a77fde3d30d3514324c9f04c2d003fa47f782a2bb57643b77",
            "Rebuild with the locked magazine artwork")
    extra = additions.files(collection)
    if weapon_poses is not None:
        extra[reward_bank_target()] = reward_poses(weapon_poses)
    require(not root.exists() and not output.exists() and output.suffix == ".zip", "Use new output paths")
    require(not output.is_relative_to(root) and not root.is_relative_to(base) and not output.is_relative_to(base),
            "Keep builds outside game data")
    check_space(root.parent, reserve_gb)
    root.mkdir()
    with TemporaryDirectory(dir=root.parent) as temp, ZipFile(pair) as archive:
        work = Path(temp)
        frontage = bedford(collection)
        replacements = mansion(collection, archive)
        replacements[CLUB_MODEL] = club_passage(collection, archive)
        replacements[BEDFORD + COURT] = frontage.pop(BEDFORD + COURT)
        extra.update(frontage)
        stage(archive, base, root, work, compiled, player, extra, qa=qa,
              replacements=replacements)
        layout_file = work / "layout.gz"
        manifest = ET.fromstring(gzip.decompress(layout_file.read_bytes()))
        runtime = redux.stage(root, source_work)
        manifest.set("symbols", runtime["re3.pdb"])
        layout_file.write_bytes(gzip.compress(ET.tostring(manifest, encoding="utf-8"), mtime=0))
        compile_support(root, work, header, archive.read("credits.txt"))
    verify_tree(root, player)
    verify_re3_release(root / "rnc.exe", player)
    verify_re3_release(root / DATA / "Flac.dll", digest(root / DATA / "Flac.dll"))
    # The download carries its own per-file inventory. Its digest is published
    # with the release notes, so update checks need no extra download.
    inventory = {f.relative_to(root).as_posix(): digest(f) for f in root.rglob("*") if f.is_file()}
    with (root / DATA / "manifest.json").open("x", encoding="utf-8", newline="\n") as f:
        json.dump(inventory, f, sort_keys=True, indent=2)
    files = scan_staging(root, player)
    require(inventory == {k:v for k,v in files.items() if k != DATA + "manifest.json"},
            "Staging changed after writing the package inventory")
    with ZipFile(output, "x", ZIP_DEFLATED, compresslevel=5) as z:
        for name in sorted(files):
            z.write(root / name, name)
    with ZipFile(output) as z:
        check_mod_files(z.namelist())
        require(len(files) == len(z.infolist()) and all(sha(z.read(k)) == v for k,v in files.items()), "ZIP mismatch")
    with output.with_suffix(".zip.sha256").open("x", encoding="ascii") as f:
        f.write(digest(output) + "  " + output.name + "\n")
    with output.with_suffix(".manifest.json").open("x", encoding="utf8") as f:
        json.dump(files, f, indent=2, sort_keys=True)
    print(len(files), "files", output.stat().st_size, "bytes", digest(output))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ("pair", "base", "header", "root", "output"):
        cli.add_argument(key, type=Path)
    cli.add_argument("--source-work", type=Path)
    cli.add_argument("--collection", type=Path)
    cli.add_argument("--weapon-poses", type=Path,
                     help="Optional reviewed local weapon IFP for the two Story rewards")
    cli.add_argument("--reserve-gb", type=int, default=100,
                     help="Free space to retain beyond 4 GB staging space (default 100, minimum 20)")
    cli.add_argument("--qa", action="store_true")
    args = vars(cli.parse_args())
    qa = args.pop("qa")
    reserve = args.pop("reserve_gb")
    build(**{k: p.resolve() if p else None for k, p in args.items()}, reserve_gb=reserve, qa=qa)
