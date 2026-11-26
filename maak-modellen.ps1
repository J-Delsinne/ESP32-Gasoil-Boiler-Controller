# Maakt alle 3D-printbestanden opnieuw uit hardware\behuizingen\maten.json.
# Uitvoer: hardware\behuizingen\stl (printbestanden) en hardware\behuizingen\beelden (aanzichten).
$root = $PSScriptRoot
& "$root\.venv\Scripts\python.exe" "$root\hardware\behuizingen\maak_modellen.py"
