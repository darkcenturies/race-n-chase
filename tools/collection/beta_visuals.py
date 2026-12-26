"""Enable the three native Beta visual switches in a Collection with the matching host."""
import argparse
from pathlib import Path
import subprocess

from tools.collection import e3_weather

SOURCE = Path(__file__).parent.resolve()
MODS = {
    "e3-light-glows": "E3 Light Glows",
    "e3-colour-filter": "E3 Color Filter",
    "e3-lit-tiles": "E3 Lit Tiles",
}


def patch_cutscene_borders(engine):
    """Use the native letterbox in both linked profiles, including scripted cameras."""
    from tools.collection.prepare_re3 import replace_once

    def change(file, before, after):
        path = engine / "src" / file
        text = path.read_bytes().decode("latin-1").replace("\r\n", "\n")
        path.write_bytes(replace_once(text, before, after).encode("latin-1"))

    # The native branch uses the same reduction and scaled vertical offset as
    # DoFade. Fusion's fitted bars can otherwise expose two bands during fades.
    change("core/Camera.cpp",
           "if (CollectionFeatures::FusionFixes()) {\n\t\tconst auto frame = CDraw::FitCutscene",
           "if (CollectionFeatures::FusionFixes() && !CollectionFeatures::LinkedBeta()) {\n"
           "\t\tconst auto frame = CDraw::FitCutscene")
    # Retain the original vertical camera framing under the taller bars.
    # The same zoom drives cutscene sprites. Leave borderless playback alone.
    change("renderer/Draw.cpp", "const float zoom = FitCutscene(aspect).zoom;",
           """const bool nativeBars = CollectionFeatures::LinkedBeta()
#ifdef CUTSCENE_BORDERS_SWITCH
            && CMenuManager::m_PrefsCutsceneBorders
#endif
            ;
        const float zoom = nativeBars ? aspect / (4.0f/3.0f) : FitCutscene(aspect).zoom;""")
    # A black fade can safely cover the entire render target, even on the
    # frame when the widescreen flag changes. Keep coloured fades inside the bars.
    change("core/main.cpp", "CSprite2d::DrawRect(rect, fadeColor);",
           """if (CollectionFeatures::LinkedBeta() && TheCamera.m_WideScreenOn &&
            !fadeColor.r && !fadeColor.g && !fadeColor.b)
            rect = CRect(-2.0f, SCREEN_HEIGHT+2.0f, SCREEN_WIDTH+2.0f, -2.0f);
        CSprite2d::DrawRect(rect, fadeColor);""")
    # This call also draws the native filter and E3 grade. The post-effect
    # renderer checks the cutscene preference only for its temporal pass.
    change("core/main.cpp", "if(Re3SmaaCutsceneBlurEnabled())TheCamera.RenderMotionBlur();",
           "TheCamera.RenderMotionBlur();")


def patch(engine):
    patch_cutscene_borders(engine)
    subprocess.run(["git", "apply", "--ignore-space-change", str(SOURCE / "iii-beta-visuals.patch")],
                   cwd=engine, check=True)
    from tools.collection import beta_body
    beta_body.patch(engine)
    for name in ("BetaGrade.inc", "ColourPreset.h", "PresetGrade.inc", "BetaTiles.inc", "BetaVisuals.inc"):
        (engine / "src/extras" / name).write_bytes((SOURCE / name).read_bytes())


def install(root):
    root = Path(root).resolve()
    folder = root / "modloader" / e3_weather.EDITION
    if not (folder / "E3 Demo Mission/files/data/main.scm").is_file():
        raise ValueError("Select a collection with the E3 demo installed")
    profiles = list(e3_weather.profiles(root, set()))
    manifests = {}
    for key, name in MODS.items():
        path = folder / name / "mod.xml"
        xml = (f'<mod schema="1" id="{key}" name="{name}" category="Effects" '
               f'engines="re3" feature="{key}" defaultEnabled="true" />\n').encode()
        if path.exists() and path.read_bytes() != xml:
            raise ValueError(f"Existing custom content at {path}")
        manifests[path] = xml
    for path, data in manifests.items():
        if not path.exists():
            path.parent.mkdir(exist_ok=True)
            with path.open("xb") as file:
                file.write(data)
    for profile in profiles:
        e3_weather.enable(profile, MODS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
