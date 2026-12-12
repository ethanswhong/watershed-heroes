#!/usr/bin/env python3
"""Pack docs/index.html into firmware/WatershedHeroes/web_index.h (gzipped bytes).

Run this every time you change the website, then upload the sketch again:
    python3 tools/build.py
"""
import gzip
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "docs" / "index.html"
OUT = ROOT / "firmware" / "WatershedHeroes" / "web_index.h"

html = SRC.read_text(encoding="utf-8")
# light minify: drop indentation and blank lines (keeps the code readable if anyone opens it)
small = "\n".join(line.strip() for line in html.splitlines() if line.strip())
small = re.sub(r"\n/\* [^\n]*\*/", "", small)

data = gzip.compress(small.encode("utf-8"), compresslevel=9, mtime=0)

lines = []
for i in range(0, len(data), 20):
    lines.append("  " + ", ".join(f"0x{b:02x}" for b in data[i:i + 20]))
OUT.write_text(
    "// Made by tools/build.py from docs/index.html. Do not edit by hand.\n"
    "#pragma once\n#include <Arduino.h>\n\n"
    f"const size_t WEB_INDEX_GZ_LEN = {len(data)};\n"
    "const uint8_t WEB_INDEX_GZ[] PROGMEM = {\n" + ",\n".join(lines) + "\n};\n",
    encoding="utf-8",
)
print(f"index.html {len(html.encode()):,} bytes -> gzip {len(data):,} bytes -> {OUT.relative_to(ROOT)}")
