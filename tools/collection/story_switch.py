"""Install a standalone Story mission switch in a linked Collection."""
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

SCOPE = "GTA III Beta Story"


def install(root, key, name, files=None):
    """Offer the standalone switch only in Story. Respect subsequent opt-outs."""
    root = Path(root)
    manifest = root / "modloader" / SCOPE / name / "mod.xml"
    if manifest.exists():
        if ET.parse(manifest).getroot().get("id") != key:
            raise ValueError(f"Unrelated mod at {manifest}")
        for filename, data in (files or {}).items():
            target = manifest.parent / filename
            if target.exists():
                if target.read_bytes() != data:
                    raise ValueError(f"Unrecognized local edit at {target}")
            else:
                with target.open("xb") as output:
                    output.write(data)
        return
    ini = root / "profiles/Beta.ini"
    original = ini.read_bytes()
    marker = b"[Profiles.Story.IncludeMods]"
    lines = original.splitlines(keepends=True)
    matches = [i for i, line in enumerate(lines) if line.strip() == marker]
    if len(matches) != 1 or not lines[matches[0]].endswith(b'\n') or any(line.strip() == key.encode() for line in lines):
        raise ValueError(f"Expected a single Story section and no prior {key} in {ini}")
    index = matches[0]
    newline = b"\r\n" if lines[index].endswith(b"\r\n") else b"\n"
    lines.insert(index + 1, key.encode() + newline)
    # This labels the Story script family without requiring the car revision.
    # The linked menu lists each switch separately from Story Mission Revisions.
    mod = ET.Element("mod", schema="1", id=key, name=name, engines="re3",
                     category="Missions", componentOf="beta-story-cars", defaultIn=SCOPE)
    with TemporaryDirectory(dir=ini.parent) as tmp:
        pending = Path(tmp) / "Beta.ini"
        pending.write_bytes(b"".join(lines))
        package = Path(tmp) / "package"
        package.mkdir()
        for filename, data in (files or {}).items():
            (package / filename).write_bytes(data)
        (package / "mod.xml").write_bytes(ET.tostring(mod, encoding="utf-8"))
        manifest.parent.parent.mkdir(parents=True, exist_ok=True)
        package.rename(manifest.parent)
        try:
            if ini.read_bytes() != original:
                raise RuntimeError("The Beta selection changed during installation")
            pending.replace(ini)
        except Exception:
            manifest.parent.rename(package)
            raise
