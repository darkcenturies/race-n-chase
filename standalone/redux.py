"""Install the upstream re3 x64 runtime with the exact player's private symbols."""
from hashlib import sha256
import json
from urllib.request import urlopen
from zipfile import ZipFile

VERSION = "1.6.0"
ARCHIVE = "4553f592b686b7d8e743683f65f54431c8befba51cdee0f61096bb51c06f0e2c"
LICENSE = "baec1109f27ba9165e84f9fcd8000029a54fd108895c53cc4fff4ef76799c7c1"
ASI = "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb"
LIBRARY = "871aaf55ce3fe2cdaa8ed25029270bdefe5186e4"
DEFINITIONS = {
    "gta3": "f236ebb69ce26297cab97e38b9d6db84ad5b592900934edc9c163892a23a7a05",
    "unknown_x64": "4ee45e2c7bb39f5124d2c7c4909bcd1bd554b556f9120104a3572897718f926c",
}


def definitions(cache):
    """Keep the original Sanny Builder files intact. Adapt only the re3 copy."""
    files = {}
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


def patch(src):
    # The upstream re3 integration uses debug symbols to locate script services.
    with (src / "CMakeLists.txt").open("a", encoding="utf-8") as f:
        f.write("""
target_compile_options(re3 PRIVATE /Z7)
target_link_options(re3 PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)
""")
    path = src / "skel/win/win.cpp"
    code = path.read_text("latin1")
    anchor = "    runningProfile = true;"
    if code.count(anchor) != 1:
        raise ValueError("Missing game-session entry")
    code = code.replace(anchor, '''    // Only the child gameplay process owns the VM and the script runtime.
    wchar_t plugin[32768], cwd[32768];
    const DWORD length = GetEnvironmentVariableW(L"GTA_COLLECTION_CLEO",plugin,32768);
    if (length) {
        if (length >= 32768) return 1;
        const DWORD saved = GetCurrentDirectoryW(32768,cwd);
        wchar_t* name = wcsrchr(plugin, L'\\\\');
        if (!saved || saved >= 32768 || !name) return 1;
        *name = 0;
        // Redux discovers its script directory at library initialisation.
        // Restore the profile's mount point before any game readers run.
        if (!SetCurrentDirectoryW(plugin)) return 1;
        *name = L'\\\\';
        HMODULE runtime = LoadLibraryExW(plugin,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
            LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!SetCurrentDirectoryW(cwd) || !runtime) return 1;
    }
''' + anchor)
    path.write_bytes(code.encode("latin1"))
