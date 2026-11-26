# Verpakt web/index.html (gzip) in src/web_index.h, zodat de interface mee in
# de firmware zit. Wordt automatisch uitgevoerd voor elke build van env:board.
import gzip
import os

Import("env")  # noqa: F821  (door PlatformIO aangeleverd)

project = env["PROJECT_DIR"]  # noqa: F821
source = os.path.join(project, "..", "web", "index.html")
target = os.path.join(project, "src", "web_index.h")

with open(source, "rb") as f:
    packed = gzip.compress(f.read(), 9, mtime=0)

lines = [
    "// Gegenereerd uit web/index.html door tools/embed_web.py. Niet met de hand wijzigen.",
    "#pragma once",
    "#include <Arduino.h>",
    "const size_t WEB_INDEX_GZ_LEN = %d;" % len(packed),
    "const uint8_t WEB_INDEX_GZ[] PROGMEM = {",
]
for i in range(0, len(packed), 20):
    lines.append("  " + ",".join(str(b) for b in packed[i:i + 20]) + ",")
lines.append("};")
content = "\n".join(lines) + "\n"

old = None
if os.path.exists(target):
    with open(target, "r") as f:
        old = f.read()
if old != content:
    with open(target, "w", newline="\n") as f:
        f.write(content)
print("Webinterface verpakt: %d bytes" % len(packed))
