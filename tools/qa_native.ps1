param([switch]$UpdateReferences, [switch]$SkipBuild)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
if (Test-Path "C:\msys64\ucrt64\bin") {
    $env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
}
$python = if ($env:PYTHON) { $env:PYTHON }
          elseif (Get-Command python -ErrorAction SilentlyContinue) { "python" }
          else { "python3" }
$gxx = if ($env:CXX) { $env:CXX }
       elseif (Get-Command g++ -ErrorAction SilentlyContinue) { (Get-Command g++ -ErrorAction SilentlyContinue).Source }
       elseif (Test-Path "C:/msys64/ucrt64/bin/g++.exe") { "C:/msys64/ucrt64/bin/g++.exe" }
       else { throw "g++ compiler not found on PATH." }
$isWin = $IsWindows -or ($env:OS -eq "Windows_NT")
$exeSuffix = if ($isWin) { ".exe" } else { "" }

Push-Location $root

function Invoke-QAProcess([string]$Executable, [string[]]$Arguments, [string]$Name) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE" }
}

$pyMaskAndCompare = @'
import hashlib, sys
from pathlib import Path
from PIL import Image

def mask_round_png(src: Path, dst: Path) -> None:
    with Image.open(src) as im:
        rgba = im.convert("RGBA")
        w, h = rgba.size
        d = min(w, h)
        r2 = d * d
        px = rgba.load()
        for y in range(h):
            dy = 2 * y + 1 - h
            for x in range(w):
                dx = 2 * x + 1 - w
                if dx * dx + dy * dy > r2:
                    px[x, y] = (0, 0, 0, 0)
        rgba.save(dst)

def rgba_hash(p: Path) -> bytes:
    with Image.open(p) as im:
        rgba = im.convert("RGBA")
        return hashlib.sha256(f"{rgba.width}x{rgba.height}".encode() + rgba.tobytes()).digest()

run_a, run_b, golden = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
update = sys.argv[4] == "1"

shots_a = sorted(run_a.glob("*.bmp"))
shots_b = sorted(run_b.glob("*.bmp"))
if len(shots_a) != 10:
    raise SystemExit(f"Expected ten first-run screenshots, found {len(shots_a)}")
if len(shots_b) != 10:
    raise SystemExit(f"Expected ten second-run screenshots, found {len(shots_b)}")

golden.mkdir(parents=True, exist_ok=True)
for bmp_a in shots_a:
    bmp_b = run_b / bmp_a.name
    if not bmp_b.is_file():
        raise SystemExit(f"Second run is missing screenshot {bmp_a.name}")
    if rgba_hash(bmp_a) != rgba_hash(bmp_b):
        raise SystemExit(f"Screenshot is nondeterministic {bmp_a.name}")
    out_png = run_a / f"{bmp_a.stem}.png"
    mask_round_png(bmp_a, out_png)
    ref_png = golden / f"{bmp_a.stem}.png"
    if update:
        ref_png.write_bytes(out_png.read_bytes())
    else:
        if not ref_png.is_file():
            raise SystemExit(f"Screenshot reference is missing {ref_png.name}; use -UpdateReferences")
        if rgba_hash(out_png) != rgba_hash(ref_png):
            raise SystemExit(f"Screenshot differs from reference {ref_png.name}")
print(f"Verified {len(shots_a)} deterministic round screenshots cleanly.")
'@

try {
    New-Item -ItemType Directory -Force -Path (Join-Path $root ".qa") | Out-Null
    if (-not $SkipBuild) {
        Invoke-QAProcess "pio" @("run", "-e", "native") "native-build"
    }
    $marketExe = Join-Path $root ".qa/market_model_test$exeSuffix"
    Invoke-QAProcess $gxx @(
        "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Isrc",
        "tests/fixtures/market_model_test.cpp", "src/market/market.cpp", "src/market/market_sessions.cpp",
        "src/market/fixtures.cpp", "-o", $marketExe) "market-build"
    Invoke-QAProcess $marketExe @("--offline") "market-model"

    $setupExe = Join-Path $root ".qa/setup_json_test$exeSuffix"
    Invoke-QAProcess $gxx @(
        "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Isrc",
        "-I.pio/libdeps/native/ArduinoJson/src", "tests/fixtures/setup_json_test.cpp",
        "src/app/settings.cpp", "src/app/display_time.cpp",
        "-o", $setupExe) "setup-json-build"
    Invoke-QAProcess $setupExe @() "setup-json"

    $exe = Join-Path $root ".pio/build/native/program$exeSuffix"
    $runA = Join-Path $root ".qa/first"
    $runB = Join-Path $root ".qa/second"
    $golden = Join-Path $root "tests/golden"
    Invoke-QAProcess $exe @("--qa-tests") "simulator-tests"
    foreach ($pair in @(@(".qa/first", "first"), @(".qa/second", "second"))) {
        $runPath = Join-Path $root $pair[0]
        if (Test-Path -LiteralPath $runPath) { Remove-Item -LiteralPath $runPath -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $runPath | Out-Null
        Invoke-QAProcess $exe @("--qa-shots", $pair[0]) $pair[1]
    }
    $updateFlag = if ($UpdateReferences) { "1" } else { "0" }
    & $python -c $pyMaskAndCompare $runA $runB $golden $updateFlag
    if ($LASTEXITCODE -ne 0) { throw "Screenshot mask/pixel verification failed." }
    Write-Output "Native checks and ten deterministic screenshot pixel checks passed."
}
finally {
    Pop-Location
}
