@echo off
setlocal DisableDelayedExpansion
set "RNC_FOLDER=%~dp0"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -Command ^
  "$ErrorActionPreference = 'Stop';" ^
  "$root = $env:RNC_FOLDER;" ^
  "$exe = Join-Path $root 'runtime\re3\gta3.exe';" ^
  "$icon = Join-Path $root 'runtime\Race-n-Chase.ico';" ^
  "$shell = New-Object -ComObject WScript.Shell;" ^
  "foreach ($file in @($exe, $icon)) { if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw ('Missing file ' + $file) } };" ^
  "foreach ($name in @('Race''n''Chase (GTA III).lnk', 'Open Beta - Demo.lnk', 'Open Beta - Story.lnk')) {" ^
  "  $path = Join-Path $root $name;" ^
  "  if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw ('Missing shortcut ' + $name) };" ^
  "  $link = $shell.CreateShortcut($path);" ^
  "  $link.TargetPath = $exe;" ^
  "  $link.IconLocation = $icon + ',0';" ^
  "  $link.Save()" ^
  "}"
if errorlevel 1 (
  echo Extract the entire ZIP into a writable folder and try again.
  pause
  exit /b 1
)
echo All three shortcuts are ready.
