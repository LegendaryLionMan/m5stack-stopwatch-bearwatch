"""Embed the unmodified companion HTML in the ESP32 build directory."""

from pathlib import Path

Import("env")  # provided by PlatformIO/SCons

project = Path(env.subst("$PROJECT_DIR"))
output = Path(env.subst("$BUILD_DIR"))
output.mkdir(parents=True, exist_ok=True)
html = (project / "companion" / "quick-reference.html").read_text(encoding="utf-8")
if ')bearwatch"' in html:
    raise ValueError("Change the raw string delimiter for the companion")
header = output / "bear_companion_html.h"
source = '#pragma once\n#include <Arduino.h>\ninline const char kBearCompanionHtml[] PROGMEM = R"bearwatch(' + html + ')bearwatch";\n'
if not header.exists() or header.read_text(encoding="utf-8") != source:
    header.write_text(source, encoding="utf-8")
env.Append(CPPPATH=[str(output)])
