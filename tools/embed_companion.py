"""Embed the companion page and its local artwork for offline hotspot setup."""

from base64 import b64encode
from pathlib import Path
import re

Import("env")  # provided by PlatformIO/SCons

project = Path(env.subst("$PROJECT_DIR"))
version = (project / "VERSION").read_text(encoding="utf-8").strip()
if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
    raise ValueError("VERSION must contain MAJOR.MINOR.PATCH")
build_dir = env.subst("$BUILD_DIR")
if not build_dir or Path(build_dir).resolve() == project.resolve():
    raise ValueError("PlatformIO must supply a separate build directory")
output = Path(build_dir)
output.mkdir(parents=True, exist_ok=True)
html = (project / "companion" / "quick-reference.html").read_text(encoding="utf-8")

images = (
    ("docs/header-banner-trend.webp", "image/webp"),
    ("tests/golden/02-chart.png", "image/png"),
    ("tests/golden/04-ticker.png", "image/png"),
    ("tests/golden/07-alert-replay.png", "image/png"),
)
for image, mime_type in images:
    source = f'src="../{image}"'
    if html.count(source) != 1:
        raise ValueError(f"Expected one companion image reference for {image}")
    encoded = b64encode((project / image).read_bytes()).decode("ascii")
    html = html.replace(source, f'src="data:{mime_type};base64,{encoded}"')

if ')bearwatch"' in html:
    raise ValueError("Change the raw string delimiter for the companion")
header = output / "bear_companion_html.h"
source = (
    "#pragma once\n#include <Arduino.h>\n"
    f'inline constexpr char kBearFirmwareVersion[] = "{version}";\n'
    'inline const char kBearCompanionHtml[] PROGMEM = R"bearwatch(' + html + ')bearwatch";\n'
)
if not header.exists() or header.read_text(encoding="utf-8") != source:
    header.write_text(source, encoding="utf-8")
env.Append(CPPPATH=[str(output)])
