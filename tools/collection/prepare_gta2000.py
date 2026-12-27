"""Prepare the GTA 2000 native collection host from the pinned Hezkore DX9 sources."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from tools.collection.build import SOURCE
from tools.collection.prepare_re3 import (
    ENGINE, ENGINE_HASH, LIBRW, LIBRW_HASH, patch_native_d3d9_startup, patch_native_window_focus, patch_demos, patch_preset_entry, replace_once,
)
from tools.prepare_clean_base import sources as extended_sources
from tools.prepare_source_host import archive_files


ANCESTOR = "3233ffe1c4b99e8efb4c41c6794b4fce880cf503"
ANCESTOR_HASH = "d66ea7d277de15a693b9dbe209488079967bf72f9796e69610ae69d2d4139c39"

# These translation units own Extended interfaces used by the campaign. The
# checked-in patch reintroduces Hezkore's mouse sampling, HUD layout accessors
# and particle interpolation inputs at the call sites that use those APIs.
EXTENDED_OWNERS = {
    "src/audio/sampman.h",
    "src/audio/oal/stream.cpp",
    "src/core/ControllerConfig.cpp",
    "src/core/MenuScreensCustom.cpp",
    "src/core/Pad.cpp",
    "src/core/Radar.cpp",
    "src/core/Radar.h",
    "src/extras/postfx.cpp",
    "src/extras/postfx.h",
    "src/renderer/Hud.cpp",
    "src/renderer/Particle.cpp",
}


def pinned_archive(path, expected):
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError(f"Unexpected source archive bytes: {path}")
    return archive_files(path)


def normalize(data):
    if data is not None and b"\0" not in data:
        return data.replace(b"\r\n", b"\n")
    return data


def write_sources(directory, files):
    for name, data in files.items():
        path = directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def merge_source(name, base, pinned, extended, temp, reviewed_conflicts):
    if name in EXTENDED_OWNERS:
        return extended
    if extended == base and pinned is not None:
        return pinned
    if extended is not None and (pinned is None or pinned == base):
        return extended
    if extended is None or pinned == extended:
        return pinned

    inputs = []
    for side, data in (("pinned", pinned), ("ancestor", base or b""), ("extended", extended)):
        path = temp / side
        path.write_bytes(data)
        inputs.append(str(path))
    command = ["git", "merge-file", "-p", "-L", "Hezkore", "-L", "Common", "-L", "GTA2000"]
    result = subprocess.run(command + inputs, capture_output=True)
    if result.returncode == 0:
        return result.stdout
    if not 0 < result.returncode < 128:
        raise ValueError(f"Unable to merge {name}: {result.stderr.decode(errors='replace')}")
    if hashlib.sha256(result.stdout).hexdigest() != reviewed_conflicts.get(name):
        raise ValueError(f"Source changes need a new conflict resolution in {name}")
    # Reuse the native GTA 2000 side of each recorded overlap. Non-overlapping
    # Hezkore changes survive, and the explicit follow-up patch adapts callers.
    return subprocess.check_output(command[:3] + ["--theirs"] + command[3:] + inputs)


def patch_photo_camera(engine):
    # Photo mode writes the free camera during CGame::Process. The later
    # per-frame camera pass would otherwise put the gameplay camera back.
    main = engine / "src/core/main.cpp"
    text = main.read_text(encoding="latin-1")
    text = replace_once(text,
        "if(!CTimer::GetIsPaused() && CReplay::ShouldStandardCameraBeProcessed())\n\t\tTheCamera.Process();",
        "if(!CTimer::GetIsPaused() && CReplay::ShouldStandardCameraBeProcessed()\n"
        "#ifdef EX_PHOTO_MODE\n"
        "\t\t&& !CPhotoMode::IsPhotoModeEnabled()\n"
        "#endif\n"
        "\t\t)\n"
        "\t\tTheCamera.Process();")
    skip = "if (StorySceneSkip::active && !CTimer::GetIsPaused()) TheCamera.Process();"
    if skip in text:
        text = replace_once(text, skip,
            "if (StorySceneSkip::active && !CTimer::GetIsPaused()\n"
            "#ifdef EX_PHOTO_MODE\n"
            " && !CPhotoMode::IsPhotoModeEnabled()\n"
            "#endif\n"
            ") TheCamera.Process();")
    main.write_text(text, encoding="latin-1")


def patch_cutscene_settings(engine):
    # The standalone player has no GTA 2000 campaign module. Keep the 2K
    # cutscene blur and stop-motion switches on the native Display page.
    extras = engine / "src/extras"
    source = SOURCE.parents[1] / "src/mod_api"
    for name in ("SmaaHost.cpp", "SmaaHost.h"):
        (extras / name).write_bytes((source / name).read_bytes())
    menu = engine / "src/core/MenuScreensCustom.cpp"
    text = menu.read_text(encoding="latin-1")
    if "SmaaHost.h" not in text:
        text = replace_once(text, '#include "common.h"\n', '#include "common.h"\n#include "SmaaHost.h"\n')
    row = (
        '\t\tMENUACTION_CFO_SELECT, "FM_CBLR", { new CCFOSelect((int8*)&Re3CutsceneBlur, "Cutscenes", "Blur", off_on, 2, false) },\n'
        '\t\tMENUACTION_CFO_SELECT, "FM_CSTP", { new CCFOSelect((int8*)&Re3CutsceneStopMotion, "Cutscenes", "StopMotion", off_on, 2, false) },\n'
    )
    if "FM_CBLR" not in text:
        text = text.replace("\t\tCUTSCENE_BORDERS_TOGGLE\n", "\t\tCUTSCENE_BORDERS_TOGGLE\n" + row)
    menu.write_text(text, encoding="latin-1")


def patch_optional_radio_atlas(engine):
    # Classic GTA III keeps the station logos in frontend.txd. Extended can
    # additionally load models/radio.txd from a campaign mount.
    frontend = engine / "src/core/Frontend.cpp"
    text = frontend.read_text(encoding="latin-1")
    text = '#include "Upstate.h"\n#include <fstream>\n' + text
    start = "#ifdef EX_RADIO_ICONS // LoadAllTextures"
    before, after = text.split(start)
    load, after = after.split("#endif", 1)
    # Frontend sprites are deleted on resume. Retain the mounted classic
    # icons independently for gameplay and prefer available custom artwork.
    fallback = """
    // Retail texture numbers follow the Audio menu, not the station enum.
    const int retail[] = { FE_RADIO1, FE_RADIO2, FE_RADIO5, FE_RADIO7, FE_RADIO8,
                           FE_RADIO3, FE_RADIO4, FE_RADIO6, FE_RADIO9 };
    for (int i = 0; i <= 9; ++i) {
        auto& station = m_aFrontEndRadioSprites[i];
        if (station.m_pTexture && RwTextureGetRaster(station.m_pTexture)) continue;
        auto* logo = i == 9 ? m_aMenuSprites[MENUSPRITE_MP3LOGO].m_pTexture
                            : m_aFrontEndSprites[retail[i]].m_pTexture;
        if (logo && RwTextureGetRaster(logo)) {
            station.Delete();
            station.m_pTexture = RwTextureAddRef(logo);
        }
    }
"""
    text = (before + start + '\n    UnloadRadioTextures();\n'
            '    if (std::ifstream(Gta2kUpstateFile("MODELS/RADIO.TXD"), std::ios::binary).good()) {'
            + load + '    }\n' + fallback + '#endif' + after)
    text = replace_once(text, 'CTxdStore::RemoveTxd(radioFrontend);',
                        'if (radioFrontend >= 0 && CTxdStore::GetSlot(radioFrontend)->texDict) {\n'
                        '\t\tCTxdStore::RemoveRefWithoutDelete(radioFrontend);\n'
                        '\t\tCTxdStore::RemoveTxd(radioFrontend);\n\t}')
    frontend.write_text(text, encoding="latin-1")

    # A classic Story import can lack an individual station icon or the entire
    # optional atlas. Reuse the native localized display with its existing timer.
    music = engine / "src/audio/MusicManager.cpp"
    text = music.read_text(encoding="latin-1")
    marker = "#ifdef EX_RADIO_ICONS // Draw radio icons in the game"
    before, section = text.split(marker)
    icons, tail = section.split("\n#else\n", 1)
    end = "CFont::DrawFonts();"
    classic, after = tail.split(end + "\n#endif", 1)
    guard = "if(pRetune>=NUM_RADIOS && pRetune!=RADIO_OFF)return;"
    icons = replace_once(icons, guard, guard + """
        if (pRetune < 0) return;
        const int sprite = pRetune == RADIO_OFF ? NUM_RADIOS : pRetune;
        const auto texture = FrontEndMenuManager.m_aFrontEndRadioSprites[sprite].m_pTexture;
        if (texture && RwTextureGetRaster(texture)) {""")
    # Keep the original icon draws. A missing station image falls through to the classic name.
    text = (before + marker + icons + "\n            return;\n        }\n#endif\n"
            + classic + end + after)
    music.write_text(text, encoding="latin-1")


def prepare(cache, engine, librw, ancestor, output, *, collection_host=False, integrated_beta=None, qa=False):
    if integrated_beta is None:
        integrated_beta = collection_host
    if integrated_beta and not collection_host:
        raise ValueError("Integrated Beta requires the Collection host.")
    if output.exists():
        raise ValueError(f"Choose an unused source directory: {output}")
    pinned = pinned_archive(engine, ENGINE_HASH)
    pinned.update({"vendor/librw/" + name: data
                   for name, data in pinned_archive(librw, LIBRW_HASH).items()})
    base = pinned_archive(ancestor, ANCESTOR_HASH)
    # The pinned Extended librw revision is an ancestor of the pinned
    # Hezkore librw revision. The same three-way rule retains both deltas.
    library = json.loads((SOURCE.parents[1] / "config/dependencies.json").read_text())["librw"]
    base.update({"vendor/librw/" + name: data
                 for name, data in pinned_archive(cache / "librw.zip", library["sha256"]).items()})
    extended, loader = extended_sources(cache)
    reviewed = json.loads((SOURCE / "gta2000-merge-conflicts.json").read_text())
    paths = extended.keys() | {name for name in pinned if name == "CMakeLists.txt" or
                              name.startswith(("src/", "vendor/pl_mpeg/", "vendor/librw/"))}
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix=".prepare-gta2000-", dir=output.parent) as temp:
        temp = Path(temp)
        tree = temp / "prepared"
        result = {}
        for name in sorted(paths):
            data = merge_source(name, normalize(base.get(name)), normalize(pinned.get(name)),
                                normalize(extended.get(name)), temp, reviewed)
            if data is not None:
                result[name] = data
        write_sources(tree / "engine", result)
        write_sources(tree / "modloader", loader)
        subprocess.run(["git", "apply", "--whitespace=nowarn", str(SOURCE / "gta2000-native.patch")],
                       cwd=tree / "engine", check=True)
        cmake = tree / "engine/CMakeLists.txt"
        text = cmake.read_text()
        # The executable should identify the collection source pin in addition
        # to the .val package's own product version.
        revision = json.loads((SOURCE.parents[1] / "config/source-manifest.json").read_text())["pin"]
        cmake.write_text(text.replace(f'set(GIT_SHA1 "{revision}")', f'set(GIT_SHA1 "{ENGINE}")'),
                         encoding="utf-8")
        engine_root = tree / "engine"
        # Replay uses signed slot+1 for vehicles (0 means on foot).
        # Apply the standalone pool size to the reviewed merged configuration.
        config = engine_root / "src/core/config.h"
        config.write_bytes(replace_once(config.read_text(encoding="latin-1"),
            "NUMVEHICLES = 110,", "NUMVEHICLES = 127,").encode("latin-1"))
        patch_native_d3d9_startup(engine_root)
        patch_native_window_focus(engine_root)
        windows = engine_root / "src/skel/win/win.cpp"
        windows.write_bytes(windows.read_bytes().replace(b"return message.wParam;", b"return 0;"))
        storage = engine_root / "src/save/GenericGameStorage.cpp"
        save_code = storage.read_text(encoding="latin-1")
        storage.write_text(replace_once(save_code,
            "if (FrontEndMenuManager.m_nCurrSaveSlot == PAUSE_SAVE_SLOT && qs == 3)",
            "if (qs == 3) // Imported mission-replay saves can occupy a normal slot."),
            encoding="latin-1")
        ped = engine_root / "src/peds/PlayerPed.cpp"
        original = ped.read_text(encoding="latin-1")
        test = "if (CPad::GetPad(0)->WeaponReloadJustDown())"
        ped.write_text('#include "CollectionFeatures.h"\n' + replace_once(original, test,
                       "if (CollectionFeatures::ManualReload() && CPad::GetPad(0)->WeaponReloadJustDown())"),
                       encoding="latin-1")
        (engine_root / "src/core/CollectionFeatures.h").write_bytes((SOURCE / "CollectionFeatures.h").read_bytes())
        if collection_host:
            from tools.collection.native_mod_menu import patch as patch_mod_menu

            (engine_root / "src/extras/MasksModelTraits.h").write_bytes((SOURCE / "MasksModelTraits.h").read_bytes())
            subprocess.run(["git", "apply", "--whitespace=nowarn", str(SOURCE / "legacy-masks.patch")],
                           cwd=engine_root, check=True)
            patch_optional_radio_atlas(engine_root)
            patch_demos(engine_root, extended=True)
            patch_mod_menu(engine_root, False)
            patch_preset_entry(engine_root, False)
            from tools.collection.component_engine import patch as patch_components
            patch_components(engine_root, False)
            subprocess.run(["git", "apply", "--ignore-space-change",
                            str(SOURCE / "e3-demo-extended.patch")], cwd=engine_root, check=True)
            from tools.collection.trainer_host import bind
            bind(engine_root, False)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "fusion-fixes.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "pause-menu.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-options-mesh.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-list.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-streaming.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-pixel-lights.patch")],
                           cwd=engine_root, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-moving-lights.patch")],
                           cwd=engine_root, check=True)
            (engine_root / "src/renderer/CollectionFixtureLights.inc").write_bytes(
                (SOURCE / "CollectionFixtureLights.inc").read_bytes())
            from tools.collection.collection_shadows import patch as patch_shadows
            patch_shadows(engine_root)
            extras = engine_root / "src/extras"
            subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-gameplay-blur.patch")],
                           cwd=engine_root, check=True)
            (extras / "BlurTiming.hpp").write_bytes((SOURCE.parents[1] / "src/BlurTiming.hpp").read_bytes())
            for name in ("CollectionBlur.h", "PauseBackdrop.cpp", "PauseBackdrop.h", "PreviewDepth.cpp"):
                (extras / name).write_bytes((SOURCE / name).read_bytes())
            (extras / "ExtendedText.h").write_bytes((SOURCE.parents[1] / "src/ExtendedText.h").read_bytes())
            from tools.collection.beta_fleet import patch as patch_beta_fleet
            patch_beta_fleet(engine_root)
            from tools.collection.beta_gangs import patch as patch_beta_gangs
            patch_beta_gangs(engine_root)
            from tools.collection.beta_visuals import patch as patch_beta_visuals
            patch_beta_visuals(engine_root)
            from tools.collection.beta_night import patch as patch_beta_night
            patch_beta_night(engine_root)
            from tools.collection.beta_headlight_flares import patch as patch_headlight_flares
            patch_headlight_flares(engine_root)
            from tools.collection.beta_camera import patch as patch_beta_camera
            patch_beta_camera(engine_root)
            from tools.collection.beta_press import patch as patch_press
            from tools.collection.beta_details import patch as patch_details
            patch_details(engine_root, cache)
            patch_press(engine_root)
            from tools.collection.pixel_fire import patch as patch_fire
            patch_fire(engine_root, cache)
            from tools.collection.save_slots import patch as patch_save_slots
            patch_save_slots(engine_root)
            if integrated_beta:
                from tools.collection.direct_beta import defer_profile_settings, integrate
                # The two vehicle sources must be patched after the reviewed
                # three-way engine merge so the upstream inputs stay intact.
                from tools.source_parametric_water import patch_boat, patch_buoyancy
                for unit, transform in (('Boat', patch_boat), ('Floater', patch_buoyancy)):
                    vehicle = engine_root / f'src/vehicles/{unit}.cpp'
                    vehicle.write_bytes(transform(vehicle.read_bytes().replace(b'\r\n', b'\n')))
                from tools.collection.verify_beta import add_verification, player_runtime
                integrate(engine_root, qa=qa)
                defer_profile_settings(engine_root)
                if qa:
                    add_verification(engine_root)
                else:
                    player_runtime(engine_root)
                from tools.collection.beta_live import patch as patch_live
                patch_live(engine_root)
                from tools.collection.vehicle_dynamics import patch as patch_dynamics
                patch_dynamics(engine_root)
                # The window, taskbar and portable links use the same executable resource.
                icon = SOURCE.parents[1] / "assets/race-n-chase.ico"
                (engine_root / "src/skel/win/gta3.ico").write_bytes(icon.read_bytes())
            patch_photo_camera(engine_root)
            patch_cutscene_settings(engine_root)
            from tools.collection.inplace_launch import patch as patch_inplace_launch
            patch_inplace_launch(engine_root)
            if integrated_beta:
                from tools.collection.vehicle_dynamics import tyre_profile
                tyre_profile(engine_root)
                from mods.open_beta.plugins import install
                install(engine_root)
        receipt = {"hezkore": ENGINE, "librw": LIBRW, "engine_ancestor": ANCESTOR,
                   "extended": revision, "backend": "D3D9", "integrated_beta": integrated_beta,
                   "runtime_acceptance": False, "target": "qa" if qa else "player"}
        (tree / "Port Sources.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
        tree.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("cache", "engine", "librw", "ancestor", "output"):
        parser.add_argument("--" + argument, type=Path, required=True)
    parser.add_argument("--collection-host", action="store_true")
    parser.add_argument("--integrated-beta", action="store_true", default=None, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.integrated_beta and not args.collection_host:
        parser.error("--integrated-beta requires --collection-host")
    prepare(args.cache.resolve(), args.engine.resolve(), args.librw.resolve(),
            args.ancestor.resolve(), args.output.resolve(), collection_host=args.collection_host,
            integrated_beta=args.integrated_beta)


if __name__ == "__main__":
    main()
