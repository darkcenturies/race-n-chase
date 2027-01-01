"""Validate Open Beta builds, create shortcuts and compile profile test modules."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


SOURCE = Path(__file__).resolve().parents[2] / 'mods/open_beta'


def check_player_hold(expected):
    # A later real-time detection supersedes an earlier clean packaging scan.
    if expected.lower() == "7c11b4f279aeba6b7aa6d2ade5625a04d90ac3bb6322f37087cf8008892d65ca":
        raise ValueError("Release held after Microsoft Defender quarantine. Review this player before packaging.")
    # Private review records stay on the build machine. Check before any file access
    # to the engine, including when a previous packaging scan completed successfully.
    local = os.environ.get("LOCALAPPDATA")
    if local:
        holds = Path(local) / "Race-n-Chase/held-players.txt"
        try:
            entries = holds.read_text(encoding="utf-8-sig").splitlines()
        except FileNotFoundError:
            return
        if expected.lower() in {entry.strip().lower() for entry in entries}:
            raise ValueError("Release held for local security review.")


def verify_re3_release(path, expected):
    """Scan the staged Windows host before publishing and bind it to its input."""
    check_player_hold(expected)
    path = path.resolve(strict=True)
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Staged engine differs from build input: {path}")
    print(f"Checking {path.name} SHA256 {expected} with Microsoft Defender", flush=True)
    scan_defender(path)
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Engine removed or changed during scan. Release stopped: {path}")


def scan_defender(path):
    """Scan a file or the entire staging directory with real-time protection active."""
    path = path.resolve(strict=True)
    shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    # MpCmdRun can return success after remediation. Check detections and bytes too.
    command = r"""
$ErrorActionPreference = 'Stop'
$file = $env:COLLECTION_SCAN_FILE
function Assert-ReleaseProtection {
    $status = Get-MpComputerStatus
    if (!$status.AntivirusEnabled -or !$status.RealTimeProtectionEnabled) {
        throw 'Defender Antivirus and real-time protection must both be enabled'
    }
}
Assert-ReleaseProtection
$start = (Get-Date).AddSeconds(-1)
& "$env:ProgramFiles\Windows Defender\MpCmdRun.exe" -Scan -ScanType 3 -File $file
if ($LASTEXITCODE -ne 0) { throw "Defender scan failed ($LASTEXITCODE)" }
Assert-ReleaseProtection
foreach ($hit in Get-MpThreatDetection) {
    if ($hit.InitialDetectionTime -ge $start -and
        ($hit.Resources -join " ").IndexOf($file, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
        throw "Defender detected threat $($hit.ThreatID) in $file"
    }
}
"""
    subprocess.run([shell, "-NoProfile", "-NonInteractive", "-Command", command],
                   env={**os.environ, "COLLECTION_SCAN_FILE": str(path)}, check=True,
                   timeout=900 if path.is_dir() else 180)


def write_profile_shortcuts(destination, shortcuts, *, portable_target, icon=None, icon_index=0):
    links = {name: {"target": portable_target, "arguments": args} for name, args in shortcuts.items()}
    # Give Windows a sibling target that never exists at the saved absolute
    # path. The links resolve the engine in each extracted copy.
    with TemporaryDirectory(prefix=".links-", dir=destination) as temp:
        env = {
            **os.environ,
            "GTA_COLLECTION_LINK_STAGE": temp,
            "GTA_COLLECTION_LINK_ICON": f"{icon},{icon_index}" if icon else "",
            "GTA_COLLECTION_LINKS": json.dumps(links),
        }
        subprocess.run(
            ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", """
$ErrorActionPreference = 'Stop'
$shell = New-Object -ComObject WScript.Shell
$shortcuts = ConvertFrom-Json -InputObject $env:GTA_COLLECTION_LINKS
foreach ($entry in $shortcuts.PSObject.Properties) {
    $link = $shell.CreateShortcut((Join-Path $env:GTA_COLLECTION_LINK_STAGE $entry.Name))
    $link.TargetPath = if ([IO.Path]::IsPathRooted($entry.Value.target)) { $entry.Value.target } else { Join-Path $env:GTA_COLLECTION_LINK_STAGE $entry.Value.target }
    $link.Arguments = $entry.Value.arguments
    if ($env:GTA_COLLECTION_LINK_ICON) { $link.IconLocation = $env:GTA_COLLECTION_LINK_ICON }
    $link.Save()
}
"""],
            env=env, check=True,
        )
        for name in shortcuts:
            (Path(temp) / name).replace(destination / name)


def stage_profile_inputs(destination):
    """Provide launcher fixtures with the same profile rules as a packaged host."""
    profiles = destination / "engine/profiles"
    profiles.mkdir(parents=True, exist_ok=True)
    for name in ("launcher", "resources", "groups", "world", "scripts", "features", "outfits", "weapons", "missions", "radio", "interface", "loading", "vehicles", "room", "rewards"):
        path = f"{name}.tsv"
        (profiles / path).write_bytes((SOURCE / "data" / path).read_bytes())


def build_profile_library(destination, *, integrated, standalone=False, player=False):
    """Compile the integrated module used by the profile and setup tests."""
    if not integrated:
        raise ValueError("Only integrated Open Beta modules are supported")
    compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
    setup = []
    setup_sources = []
    if standalone:
        setup = ["/define:RNC_STANDALONE", "/define:STANDALONE",
                 "/reference:System.Windows.Forms.dll", "/reference:System.IO.Compression.dll",
                 "/reference:Microsoft.CSharp.dll"]
        if player:
            setup.append("/define:RNC_PLAYER")
        setup_sources = [str(SOURCE / "FirstLaunch.cs"), str(SOURCE / "SetupGuard.cs"),
                         str(SOURCE / "RaceControl.cs"), str(SOURCE / "ModPresets.cs"),
                         str(SOURCE / "BetaAssets.cs")]
    launch = destination / "Collection.netmodule"
    subprocess.run(
        [str(compiler), "/nologo", "/warnaserror+", "/optimize+", *setup,
         "/platform:anycpu", "/target:module", "/define:INTEGRATED_BETA",
         "/reference:System.Xml.Linq.dll", f"/out:{launch}",
         str(SOURCE / "Edition.cs"), str(SOURCE / "Collection.cs"), str(SOURCE / "BetaMount.cs"), str(SOURCE / "BetaSession.cs"), str(SOURCE / "ModPriorities.cs"), str(SOURCE / "FocusAudio.cs"), str(SOURCE / "RecordingMode.cs"),
         str(SOURCE / "OriginalPayloads.cs"), str(SOURCE / "WorldParts.cs"), str(SOURCE / "RadioPolicy.cs"), str(SOURCE / "WorldModelVariants.cs"), str(SOURCE / "ArchiveReuse.cs"), str(SOURCE / "FrontendText.cs"),
         str(SOURCE / "PixelGfx.cs"), str(SOURCE / "CollectionModProfile.cs"),
         str(SOURCE / "NativeGta2000.cs"), str(SOURCE / "DropInMods.cs"), str(SOURCE / "BetaWeaponIcons.cs"),
         str(SOURCE / "BetaOriginal.cs"), str(SOURCE / "DirectBeta.cs"),
         *setup_sources,
         str(SOURCE / "PortableBeta.cs"), str(SOURCE / "BetaJobs.cs")],
        check=True,
    )
