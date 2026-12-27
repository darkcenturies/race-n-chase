# Run from a trusted private workstation. No service is installed.
param(
    [Parameter(Mandatory=$true)][string]$Config,
    [Parameter(Mandatory=$true)][string]$Runner,
    [ValidateRange(20,100000)][int]$ReserveGB=100
)
$ErrorActionPreference='Stop'
if (Test-Path -LiteralPath "$env:LOCALAPPDATA\Race-n-Chase\open-beta-review.json") {
    throw 'Open Beta is on hold for local security review'
}
$root = (Resolve-Path "$PSScriptRoot\..\..").ProviderPath
$listener = (Resolve-Path -LiteralPath (Join-Path $Runner 'bin\Runner.Listener.exe')).ProviderPath
$env:RNC_BUILD_CONFIG = (Resolve-Path -LiteralPath $Config).ProviderPath
$settings = Get-Content -Raw -LiteralPath $env:RNC_BUILD_CONFIG | ConvertFrom-Json
$repo = 'darkcenturies/race-n-chase'
if ((gh api "repos/$repo" --jq .private) -ne 'true') { throw 'Private repository required' }
foreach ($dir in $root,$settings.private) {
    git -C $dir fetch origin main
    if ($LASTEXITCODE -or (git -C $dir status --porcelain) -or
        (git -C $dir rev-parse HEAD) -ne (git -C $dir rev-parse origin/main)) {
        throw 'Use both clean, current checkouts'
    }
}
if (Test-Path -LiteralPath (Join-Path $Runner '.runner')) { throw 'Use an unconfigured runner' }
foreach ($tool in 'pwsh','ffmpeg','cmake','python') { Get-Command $tool -ErrorAction Stop | Out-Null }
$spec = @{
    name = 'beta-' + [guid]::NewGuid().ToString('N').Substring(0,12)
    runner_group_id = 1
    labels = @('self-hosted','Windows','X64','rnc-open-beta')
    work_folder = '_work'
} | ConvertTo-Json -Compress
$endpoint = "repos/$repo/actions/runners"
$response = $spec | gh api "$endpoint/generate-jitconfig" --method POST --input - | ConvertFrom-Json
if (!$response.encoded_jit_config -or !$response.runner.id) { throw 'Cannot provision one-job runner' }
try {
    gh workflow run open-beta.yml --repo $repo --ref main -f "reserve_gb=$ReserveGB"
    if ($LASTEXITCODE) { throw 'Dispatch failed' }
    Push-Location $Runner
    try {
        & $listener run --jitconfig $response.encoded_jit_config
        if ($LASTEXITCODE) { throw 'Runner exited with an error' }
    } finally { Pop-Location }
} finally {
    $id = [long]$response.runner.id
    $response = $null
    if ((gh api $endpoint --jq '.runners[].id') -contains "$id") {
        gh api "$endpoint/$id" -X DELETE --silent
    }
}
