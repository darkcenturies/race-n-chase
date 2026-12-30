param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:SystemRoot 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$folder = [IO.Directory]::CreateDirectory($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory))
$exe = Join-Path $folder.FullName 'Race-n-Chase-Updater.exe'
$icon = Join-Path $PSScriptRoot 'sp-rp.ico'
$gameIcon = Join-Path $PSScriptRoot '..\src\platform\race-n-chase.ico'
if (Test-Path -LiteralPath $exe) { throw 'Choose an output folder without an existing updater.' }
& $compiler /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /warnaserror+ `
    "/out:$exe" "/win32icon:$icon" "/resource:$gameIcon,GameIcon" `
    /reference:System.dll,System.Core.dll,System.Drawing.dll,System.Windows.Forms.dll,System.Xml.dll,System.Xml.Linq.dll `
    /reference:System.IO.Compression.dll,System.IO.Compression.FileSystem.dll,System.Web.Extensions.dll `
    (Join-Path $PSScriptRoot 'UpdateEngine.cs') (Join-Path $PSScriptRoot 'GitHubReleases.cs') `
    (Join-Path $PSScriptRoot 'ReleaseRanges.cs') (Join-Path $PSScriptRoot 'ReleaseIndex.cs') `
    (Join-Path $PSScriptRoot 'ChangedFiles.cs') (Join-Path $PSScriptRoot 'Preferences.cs') (Join-Path $PSScriptRoot 'DevelopmentBuild.cs') `
    (Join-Path $PSScriptRoot 'SelfUpdate.cs') (Join-Path $PSScriptRoot 'Program.cs')
if ($LASTEXITCODE -ne 0) { throw "Race'n'Chase Updater did not compile." }
# Kalcor labels are public. Keep the four numbers read by already shipped updaters.
$version = [Reflection.AssemblyName]::GetAssemblyName($exe).Version
$label = "$($version.Major).$($version.Minor)"
if ($version.Revision -gt 1) { $label += "-R$($version.Revision)" }
$product = [Diagnostics.FileVersionInfo]::GetVersionInfo($exe).ProductVersion
if ($version.Build -ne 0 -or $version.Revision -lt 1 -or $product -cne $label) {
    throw "Updater label '$product' does not match the Kalcor release for $version."
}
Write-Host "Race'n'Chase Updater $label"
Write-Host "<!--"
Write-Host "Updater version: $version"
Write-Host "-->"
Get-FileHash -LiteralPath $exe -Algorithm SHA256
