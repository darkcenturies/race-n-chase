"""Instrument and time the pinned FulGerNet Beta III reference. See docs/REFERENCE.md."""

import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess
from tempfile import TemporaryDirectory

from mods.open_beta.verify_startup import _interactive, _isolated
from tools.open_beta.build import check_player_hold
from tools.open_beta.menu_probe import instrument
from tools.open_beta.verify import digest, require


ENGINE = "6b17b7497b71ad087fc00be7f2267d2bc306eaa3"
LIBRW = "e5e485b345b34557d5a4ae6020eaf848503edea4"
MANIFEST = "f796464433a88c2f585e7769df88df69bf8e2d305b6731ce2fd72c6554b848ac"
DXVK = "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780"
FILES = ("src/core/main.cpp", "src/core/Frontend.cpp", "src/core/Pad.cpp",
         "src/skel/win/win.cpp", "vendor/librw/src/d3d/d3ddevice.cpp")


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError(f"Unexpected benchmark source near {before[:80]!r}")
    return text.replace(before, after)


def _resolution():
    height = int(os.environ.get("BETA_VERIFY_HEIGHT", "540"))
    require(height in (540, 720, 1080, 1440), "Unsupported verification height")
    return height * 16 // 9, height


def _windows(code):
    """Suppress display, focus, global cursor changes and physical input."""
    width, height = _resolution()
    code = "#define USE_D3D9\n" + code
    code = replace_once(code, "return CreateWindow(AppClassName,",
                        "return CreateWindowEx(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,AppClassName,")
    a = code.index("WS_OVERLAPPEDWINDOW,", code.index("return CreateWindowEx("))
    b = code.index("(HWND)nil", a)
    code = code[:a] + f"WS_POPUP, -32000, -32000, {width}, {height}, " + code[b:]
    a = code.index("SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, FALSE")
    end = "UpdateWindow(PSGLOBAL(window));"
    code = code[:a] + code[code.index(end, a) + len(end):]
    a = code.index("ShowCursor(TRUE);", code.index("WinMain("))
    code = code[:a] + code[code.index("SetErrorMode(0);", a):]
    a = code.index("RECT rect;", code.index("PSGLOBAL(fullScreen) = TRUE;", code.index("GcurSelVM = bestWndMode;")))
    code = code[:a] + "RECT rect;\n" + code[code.index("// Have to get actual size", a):]
    for before, after in (
        ("SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, nil, SPIF_SENDCHANGE);",
         "SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);"),
        ("if ( _InputInitialise() == S_OK )", "if (false)"),
        ("HRESULT _InputInitialiseMouse()\n{", "HRESULT _InputInitialiseMouse()\n{ return E_FAIL;"),
        ("if (FrontEndMenuManager.m_nPrefsWindowed)\n\t\tGcurSelVM = bestWndMode;",
         "if (bestWndMode < 0) return FALSE; FrontEndMenuManager.m_nPrefsWindowed=1;"
         f"vm.width={width};vm.height={height}; GcurSelVM = bestWndMode;"),
        ("else if( IsForegroundApp() )", "else if( !IsWindowVisible(PSGLOBAL(window)) )"),
        ("gGameState = CIntroMovie::FirstState();", "gGameState = GS_INIT_ONCE;"),
        ("CollectionVerifying() && getenv", "getenv"),
        ("startupReported = true;", "startupReported = true; ExitProcess(0);"),
        ('FILE *f = fopen("verify-interactive.txt", "w");', 'FILE *f = fopen(getenv("FC_RESULT"), "w");'),
        ("if (!SelectGameDirectory())", 'if (getenv("FC_RESULT")==nullptr || !SelectGameDirectory())'),
    ):
        code = replace_once(code, before, after)
    return (code.replace("SetWindowPos(window, HWND_TOP,", "if (false) SetWindowPos(window, HWND_TOP,")
            .replace("SetCursorPos(point.x, point.y);", "").replace("ClipCursor(nil);", "(void)0;")
            .replace("ShowCursor(FALSE);", "(void)0;").replace("MessageBoxW(nil,", "if(false) MessageBoxW(nil,")
            .replace("MessageBox(nil,", "if(false) MessageBox(nil,"))


def overlay(source, output):
    """Emit only five changed files. Never reset, edit or fetch in the input checkout."""
    def git(repo, *args):
        return subprocess.check_output(["git", "--no-replace-objects", *args], cwd=repo,
                                       env=dict(os.environ, GIT_NO_LAZY_FETCH="1"))

    renderer = source / "vendor/librw"
    for repo, pin in ((source, ENGINE), (renderer, LIBRW)):
        require(git(repo, "rev-parse", "HEAD").decode().strip() == pin, f"Unexpected pin at {repo}")
    require(not output.exists(), "Use a fresh overlay directory")
    with TemporaryDirectory(dir=output.parent) as temp:
        tree = Path(temp) / "overlay"
        for name in FILES:
            target = tree / name
            target.parent.mkdir(parents=True, exist_ok=True)
            if name.startswith("vendor/"):
                data = git(renderer, "show", LIBRW + ":" + name.removeprefix("vendor/librw/"))
            else:
                data = git(source, "show", ENGINE + ":" + name).replace(b"\r\n", b"\n")
            target.write_bytes(data)
        instrument(tree / "src")
        _, frontend, pad, win, device = (tree / name for name in FILES)
        win.write_bytes(_windows(win.read_text("latin-1")).encode("latin-1"))
        frontend.write_bytes(frontend.read_bytes().replace(b"SetCursorPos(Point.x, Point.y);", b"(void)0;"))
        controls = pad.read_text("latin-1")
        controls = replace_once(controls, "void CPad::UpdateMouse()\n{", "void CPad::UpdateMouse()\n{ return;")
        controls = replace_once(controls, "void CPad::UpdatePads(void)\n{", "void CPad::UpdatePads(void)\n{ "
                                "GetPad(0)->OldState=GetPad(0)->NewState;GetPad(0)->NewState.Clear();return;")
        pad.write_bytes(controls.encode("latin-1"))
        marker = "d3d9Globals.present.Windowed                   = windowed;"
        code = replace_once(device.read_bytes().decode("latin-1"), marker, marker +
                            "\n if (!windowed) return 0; vp |= D3DCREATE_NOWINDOWCHANGES;")
        device.write_bytes(code.encode("latin-1"))
        tree.rename(output)


def _settings(root, game):
    def ini(path):
        cfg = configparser.ConfigParser(interpolation=None)
        cfg.read(path, encoding="utf-8-sig")
        return cfg

    configured = ini(root / "re3betamod.ini")
    require(configured.sections() == ["Game"], "Use a fresh reference with default Beta settings")
    require(root != game and Path(configured.get("Game", "DataPath", fallback="")) == game
            and str(game).isascii() and len(str(game)) < 99, "Use an isolated, short absolute DataPath")
    required = ("data/gta3.dat", "data/default.dat", "data/main.scm", "models/gta3.img", "models/gta3.dir",
                "models/frontend.txd", "anim/ped.ifp", "anim/cuts.img", "anim/cuts.dir", "audio/sfx.sdt", "audio/sfx.raw")
    require(all((game / path).is_file() and (game / path).stat().st_size for path in required),
            "Incomplete classic test copy")
    require(not (game / "gta3.exe").exists(), "Use a data-only copy, separate from the installed game")
    settings = ini(game / "re3.ini")
    width, height = _resolution()
    for section, key, expected in (("VideoMode", "Width", width), ("VideoMode", "Height", height),
                                   ("VideoMode", "Windowed", 1), ("General", "NoMovies", 1),
                                   ("Audio", "SfxVolume", 0), ("Audio", "MusicVolume", 0)):
        require(settings.getint(section, key, fallback=None) == expected, f"Expected [{section}] {key}={expected}")


def _assets(root, files):
    manifest = "beta-assets/manifest.json"
    require(files.get(manifest) == MANIFEST, "Unexpected reference asset manifest")
    data = json.loads((root / manifest).read_bytes())
    omitted = []
    by_name = {k.lower(): v for k, v in files.items()}
    for row in data["files"]:
        path = row["path"]
        if path.startswith("archive-members/"):
            continue
        if path.startswith(("audio/", "movies/")) and path.lower() not in by_name:
            omitted.append(path)
            continue
        require(by_name.get(path.lower()) == row["sha256"], f"Missing or changed {path}")
    members = {row["path"]: row for row in data["files"]}
    for archive in data["archives"]:
        path = root / archive["path"]
        index = path.with_suffix(".dir").read_bytes()
        require(len(index) == 32 * len(archive["members"]), f"Incomplete index {path}")
        with path.with_suffix(".img").open("rb") as image:
            for entry, member in zip(struct.iter_unpack("<II24s", index), archive["members"]):
                offset, sectors, name = entry
                row = members[member["path"]]
                require(name.rstrip(b"\0").decode("ascii") == member["name"]
                        and offset * 2048 == image.tell() and sectors == (row["size"] + 2047) // 2048,
                        f"Unexpected index entry {member['name']}")
                block = image.read(sectors * 2048)
                require(len(block) == sectors * 2048 and not any(block[row["size"]:])
                        and hashlib.sha256(block[:row["size"]]).hexdigest() == row["sha256"],
                        f"Changed archive member {member['name']}")
            require(not image.read(1), f"Unexpected trailing data in {path}")
    return omitted


def _stage(root, expected):
    from mods.open_beta.build import scan_staging

    require(re.fullmatch("[0-9a-f]{64}", expected), "Supply the SHA-256 of the instrumented Release player")
    files = scan_staging(root, expected)
    pins = {k: files[k] for k in ("re3.exe", "OpenAL32.dll", "libmpg123-0.dll")}
    if (root / "d3d9.dll").exists():
        require(files.get("d3d9.dll") == DXVK, "Expected the reviewed x64 DXVK translator")
        pins["d3d9.dll"] = DXVK
    player = (root / "re3.exe").read_bytes()
    require(all(token in player for token in (ENGINE.encode(), b"FC_RESULT", b"RNC_VERIFY_INTERACTIVE",
                                             b"pid=%lu qpc=%lld frequency=%lld before=%d after=%d")),
            "Missing instrumented reference player markers")
    defaults = (root / "beta-defaults.ini").read_bytes().replace(b"\r\n", b"\n")
    require(hashlib.sha256(defaults).hexdigest() == "8282a4c44aa8f121ebe3b0180b517793c949570950e80e470e55fce774331959",
            "Reference Beta defaults changed")
    return pins, _assets(root, files)


def benchmark(root, game, expected, runs):
    require(type(runs) is int and runs >= 1, "Supply at least one measured run")
    _settings(root, game)
    pins, omitted = _stage(root, expected)
    samples = []
    with TemporaryDirectory() as temp:
        folder = Path(temp)
        env = dict(os.environ, ALSOFT_DRIVERS="null", DXVK_LOG_PATH=temp, RNC_VERIFY_INTERACTIVE="1",
                   FC_RESULT=str(folder / "verify-interactive.txt"))
        for index in range(runs + 1):
            _settings(root, game)
            for name, value in pins.items():
                check_player_hold(value)
                require(digest(root / name) == value, f"Staged file changed after scan: {name}")
            window = _isolated(root, [str(root / "re3.exe")], env)
            sample = {"run": index, "warmup": index == 0, "first_window_ns": window.elapsed_ns,
                      "pid": window.pid, **_interactive(folder, window)}
            samples.append(sample)
            print(f"Reference round {index} interactive {sample['first_interactive_ns']} ns", flush=True)
    median = int(statistics.median(s["first_interactive_ns"] for s in samples[1:]))
    return {"fulger_ns": median, "samples": samples, "files": pins, "omitted": omitted,
            "engine": ENGINE, "librw": LIBRW, "renderer": "D3D9 via DXVK" if "d3d9.dll" in pins else "D3D9",
            "resolution": list(_resolution())}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    build = commands.add_parser("instrument", help="Write an overlay from the pinned local Git objects")
    build.add_argument("--source", type=Path, required=True)
    build.add_argument("--overlay", type=Path, required=True)
    run = commands.add_parser("benchmark", help="Measure the externally staged, instrumented Release player")
    run.add_argument("--root", type=Path, required=True)
    run.add_argument("--game", type=Path, required=True, help="Disposable data-only copy")
    run.add_argument("--player-sha256", required=True)
    run.add_argument("--runs", type=int, default=10, help="Measured launches in addition to one warm-up")
    run.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "instrument":
        overlay(args.source.resolve(strict=True), args.overlay.resolve())
        return
    require(not args.report.exists(), "Choose a new report filename")
    result = benchmark(args.root.resolve(strict=True), args.game.resolve(strict=True),
                       args.player_sha256.lower(), args.runs)
    args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"--fulger-ns {result['fulger_ns']}")


if __name__ == "__main__":
    main()
