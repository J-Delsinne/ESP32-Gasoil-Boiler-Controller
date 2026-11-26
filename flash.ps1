# Bouwt de firmware, zet ze op de ESP32 (via USB) en opent de seriële console.
#   .\flash.ps1            -> ESP32-WROOM-32 (de definitieve hardware)
#   .\flash.ps1 c6         -> ESP32-C6 (testbord)
# Extra argumenten gaan door naar PlatformIO, bv.  .\flash.ps1 c6 --upload-port COM4
param([string]$Target = "board")
$root = $PSScriptRoot
$env:PATH = "$root\.venv\Scripts;$env:PATH"
Push-Location "$root\firmware"
try { pio run -e $Target -t upload -t monitor @args } finally { Pop-Location }
