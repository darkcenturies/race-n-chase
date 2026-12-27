[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Source,
    [Parameter(Mandatory)][string]$Collection,
    [Parameter(Mandatory)][string]$Player,
    [Parameter(Mandatory)][string]$OutputZip,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Notices,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
$lock = Get-Content -LiteralPath "$PSScriptRoot/../../mods/open_beta/baseline/source-lock.json" -Raw | ConvertFrom-Json
$Source = (Resolve-Path -LiteralPath $Source).Path
$Collection = (Resolve-Path -LiteralPath $Collection).Path
$Player = (Resolve-Path -LiteralPath $Player).Path
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Notices = (Resolve-Path -LiteralPath $Notices).Path
$OutputZip = [IO.Path]::GetFullPath($OutputZip)
if ((git -C $Source rev-parse HEAD) -ne $lock.collection) { throw 'Wrong Collection revision' }
if (git -C $Source status --porcelain) { throw 'Collection worktree is dirty' }
if ($LASTEXITCODE) { throw 'Cannot inspect source tree' }
if ((Get-Content -LiteralPath "$Source/config/workshop-commit.txt" -Raw).Trim() -ne $lock.workshop) { throw 'Wrong Workshop revision' }
if ((Get-FileHash -LiteralPath $Player -Algorithm SHA256).Hash -ne $lock.host) { throw 'Player build differs from the verified one' }
if (Test-Path -LiteralPath $OutputZip) { throw 'Choose a new ZIP path' }
$pair = Join-Path (Split-Path -Parent $OutputZip) ("pair-" + [guid]::NewGuid().ToString("N") + ".zip")
Push-Location -LiteralPath $Source
try {
    python -B -m tools.collection.open_beta_map --installed $Collection
    if ($LASTEXITCODE) { throw 'Map verification failed' }
    $arguments = @($Collection, $pair, '--runtime-exe', $Player, '--sha256', $lock.host,
                   '--vc-runtime', $Runtime, '--notices', $Notices)
    if ($CheckOnly) { $arguments += '--dry-run' }
    python -B -m tools.collection.open_beta_pair @arguments
    if ($LASTEXITCODE) { throw 'Package validation failed' }
    if (!$CheckOnly) {
        Push-Location -LiteralPath "$PSScriptRoot/../.."
        try { python -B -m tools.open_beta.package --repack $pair $OutputZip }
        finally { Pop-Location }
        if ($LASTEXITCODE) { throw 'File manifest mismatch' }
    }
} finally {
    Pop-Location
    if (Test-Path -LiteralPath $pair -PathType Leaf) { Remove-Item -LiteralPath $pair }
}
