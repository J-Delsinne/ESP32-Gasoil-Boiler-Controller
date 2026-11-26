# Draait de tests van de regellogica op de pc (geen hardware nodig).
# Gebruikt PlatformIO en de compiler uit de lokale .venv.
$root = $PSScriptRoot
$env:PATH = "$root\.venv\shims;$root\.venv\Scripts;$env:PATH"
Push-Location "$root\firmware"
try { pio test -e native @args } finally { Pop-Location }
