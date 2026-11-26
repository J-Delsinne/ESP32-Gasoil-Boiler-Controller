# Zet de ontwikkelomgeving op in de map .venv (Windows).
#   - PlatformIO, om de firmware te bouwen, te flashen en te testen
#   - een C++-compiler voor de tests (zig), via vier kleine opstartbestanden
#   - de Python-pakketten om de 3D-modellen te maken
# Nodig: Python 3.10 of nieuwer. Uitvoeren in de projectmap:  .\setup.ps1
# Veilig om opnieuw uit te voeren.
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$venv = Join-Path $root '.venv'
$python = Join-Path $venv 'Scripts\python.exe'

if (-not (Test-Path $python)) {
  Write-Host 'Python-omgeving maken in .venv ...'
  if (Get-Command py -ErrorAction SilentlyContinue) { & py -3 -m venv $venv } else { & python -m venv $venv }
  if (-not (Test-Path $python)) { throw 'Kon .venv niet maken. Is Python 3.10 of nieuwer geinstalleerd?' }
}

Write-Host 'Pakketten installeren ...'
& $python -m pip install --quiet --upgrade pip
& $python -m pip install --quiet -r (Join-Path $root 'requirements.txt')
if ($LASTEXITCODE -ne 0) { throw 'Het installeren van de pakketten is mislukt.' }

# PlatformIO zoekt g++, gcc, ar en ranlib op het pad. Deze bestandjes sturen die door naar zig.
$shims = Join-Path $venv 'shims'
New-Item -ItemType Directory -Force $shims | Out-Null
$tools = @{ 'g++' = 'c++'; 'gcc' = 'cc'; 'ar' = 'ar'; 'ranlib' = 'ranlib' }
foreach ($name in $tools.Keys) {
  $body = "@echo off`r`n`"%~dp0..\Scripts\python.exe`" -m ziglang $($tools[$name]) %*`r`n"
  [System.IO.File]::WriteAllText((Join-Path $shims "$name.cmd"), $body, [System.Text.Encoding]::ASCII)
}

Write-Host ''
Write-Host 'Klaar. Probeer nu:'
Write-Host '  .\test.ps1            de regellogica testen op de pc'
Write-Host '  .\flash.ps1           de firmware op de ESP32 zetten'
Write-Host '  .\maak-modellen.ps1   de 3D-printbestanden opnieuw maken'
