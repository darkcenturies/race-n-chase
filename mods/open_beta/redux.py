"""Install the upstream re3 x64 runtime with the exact player's private symbols."""
from hashlib import sha256
import json
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile

VERSION = "1.6.0"
ARCHIVE = "4553f592b686b7d8e743683f65f54431c8befba51cdee0f61096bb51c06f0e2c"
LICENSE = "baec1109f27ba9165e84f9fcd8000029a54fd108895c53cc4fff4ef76799c7c1"
ASI = "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb"
LIBRARY = "871aaf55ce3fe2cdaa8ed25029270bdefe5186e4"
# Redux 1.6.0 supports a renamed player through its documented host manifest.
HOST_MANIFEST = b'{"host":"re3"}\n'
DEFINITIONS = {
    "gta3": "f236ebb69ce26297cab97e38b9d6db84ad5b592900934edc9c163892a23a7a05",
    "unknown_x64": "4ee45e2c7bb39f5124d2c7c4909bcd1bd554b556f9120104a3572897718f926c",
}
# Original portable archive plug-ins. Replacements, even under the same name,
# may need to run before frontend initialisation.
PLUGINS = {
    "Audio64.cleo": "f0a685e0752c57b33fbb0748038a1c67a38b49f12496dae460f51418c7a23d18",
    "Dylib64.cleo": "dd52f7e7c6968e35da7982feeea51773a738f81a61244c55d65c7c2eb614b169",
    "Events64.cleo": "50776d277701726eb52d84e10f98ae2e842488b6a70d4b5a9e42a16ac5fd9e28",
    "FxtLoader64.cleo": "fa306140788a87d6d59dc32be8a982e173c43db91fea2d31e0a33a9d00b02a23",
    "IdeLoader64.cleo": "5d00acb142b46b853321a34c95fddc796e2e9633d1ee960095736a8ce8b0ee15",
    "IniFiles64.cleo": "1559f0cbbd10a8777e6bab45891ff7e186af3d382284e3910e2c082d711c16b7",
    "Input64.cleo": "1ed1115d5129332ef2061df2717996498e5470610c3a3161e948c1f04eff3ac0",
    "TextLoader64.cleo": "2c9744e3b18023b334fc47525e58a98c42e9190ca476077d2d8cb3e78f2d8cc2",
}


def definitions(cache):
    """Keep the original Sanny Builder files intact. Adapt only the re3 copy."""
    files = {"cleo/.config/manifest.json": HOST_MANIFEST}
    for game, expected in DEFINITIONS.items():
        data = (cache / (game + ".json")).read_bytes()
        if sha256(data).hexdigest() != expected:
            raise ValueError(f"Unverified command definitions: {game}")
        if game == "gta3":
            # Redux 1.6.0 rejects the retail 1.1 tag on re3. All affected
            # commands also declare 1.0. Preserve every command and signature.
            library = json.loads(data)
            for extension in library["extensions"]:
                for command in extension["commands"]:
                    if command.get("versions") == ["1.0", "1.1"]:
                        command["versions"] = ["1.0"]
            data = json.dumps(library, ensure_ascii=False, indent=2).encode("utf-8")
        files[f"cleo/.config/{game}.json"] = data
    return files


def fetch(cache):
    cache.mkdir(parents=True, exist_ok=True)
    for name, url, expected in (
        ("redux.zip", f"https://github.com/cleolibrary/CLEO-Redux/releases/download/{VERSION}/cleo_redux_{VERSION}.x64.zip", ARCHIVE),
        ("redux-license.txt", f"https://raw.githubusercontent.com/cleolibrary/CLEO-Redux/{VERSION}/LICENSE.txt", LICENSE),
        *((game + ".json", f"https://raw.githubusercontent.com/sannybuilder/library/{LIBRARY}/{game}/{game}.json", expected)
          for game, expected in DEFINITIONS.items()),
    ):
        path = cache / name
        if not path.exists():
            with urlopen(url, timeout=60) as response:
                data = response.read()
            if sha256(data).hexdigest() != expected:
                raise ValueError(f"Unverified CLEO Redux download: {name}")
            with path.open("xb") as out:
                out.write(data)
        if sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f"Unverified CLEO Redux input: {name}")


def stage(root, work):
    cache = work / "cache"
    package = cache / "redux.zip"
    license_text = (cache / "redux-license.txt").read_bytes()
    if sha256(package.read_bytes()).hexdigest() != ARCHIVE or sha256(license_text).hexdigest() != LICENSE:
        raise ValueError("Unexpected CLEO Redux release or license")
    with ZipFile(package) as archive:
        files = {f.filename: archive.read(f) for f in archive.infolist() if not f.is_dir()}
    if sha256(files["cleo_redux64.asi"]).hexdigest() != ASI:
        raise ValueError("Unexpected CLEO Redux x64 ASI")
    if any(sha256(files["cleo/cleo_plugins/" + name]).hexdigest() != digest
           for name, digest in PLUGINS.items()):
        raise ValueError("Unexpected CLEO Redux plug-in")
    files["cleo/LICENSE.txt"] = license_text
    files.update(definitions(cache))
    (root / "cleo/cleo_text").mkdir(parents=True, exist_ok=True)
    files["re3.pdb"] = (work / "engine/src/Release/re3.pdb").read_bytes()
    for name, data in files.items():
        dest = root / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with dest.open("xb") as out:
            out.write(data)
    return {name: sha256(data).hexdigest() for name, data in files.items()}
