"""Install a shared, independent camera comfort switch in both GTA III Betas."""
import argparse
from pathlib import Path

from tools.collection import e3_weather

ID = "beta-no-camera-shake"
NAME = "No Camera Shake"
MANIFEST = (f'<mod schema="1" id="{ID}" name="{NAME}" category="Effects" '
            f'engines="re3" feature="{ID}" defaultEnabled="true" />\n')


def patch(engine):
    camera = engine / "src/core/Camera.cpp"
    raw = camera.read_bytes()
    nl = b"\r\n" if b"\r\n" in raw else b"\n"
    old = b"float shakeOffset = shakeStrength*0.1f;"
    if (raw.count(old) != 1 or b'#include "CollectionFeatures.h"' not in raw or
            b'if(shakeOffset > 0.0f' not in raw):
        raise ValueError(f"Unexpected camera shake implementation in {camera}")
    # Keep the normal random draws and shake timer, including scripted camera returns.
    new = (b'const bool noCameraShake = CollectionFeatures::BetaNoCameraShake();'
           + nl + b"\tfloat shakeOffset = noCameraShake ? 0.0f : shakeStrength*0.1f;")
    camera.write_bytes(raw.replace(old, new))


def install(root):
    root = Path(root).resolve()
    path = root / "modloader" / e3_weather.EDITION / NAME / "mod.xml"
    if path.exists():
        if path.read_text("utf-8-sig") != MANIFEST:
            raise ValueError(f"Existing custom content at {path}")
        return  # Respect subsequent opt-outs in either profile.
    profiles = [root / "profiles" / edition / "enabled-mods.txt"
                for edition in (e3_weather.EDITION, e3_weather.STORY)]
    path.parent.mkdir(exist_ok=True)
    for profile in profiles:
        if profile.is_file():
            e3_weather.enable(profile, [ID])
    with path.open("x", encoding="utf-8", newline="") as output:
        output.write(MANIFEST)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
