param([switch]$UpdateReferences, [switch]$SkipBuild)
$ErrorActionPreference = "Stop"

function Test-BitmapPixels {
    param([string]$LeftPath, [string]$RightPath)

    $left = [System.Drawing.Bitmap]::new($LeftPath)
    $right = [System.Drawing.Bitmap]::new($RightPath)
    try {
        if ($left.Width -ne $right.Width -or $left.Height -ne $right.Height) { return $false }
        for ($y = 0; $y -lt $left.Height; $y++) {
            for ($x = 0; $x -lt $left.Width; $x++) {
                if ($left.GetPixel($x, $y).ToArgb() -ne $right.GetPixel($x, $y).ToArgb()) { return $false }
            }
        }
        return $true
    }
    finally {
        $left.Dispose()
        $right.Dispose()
    }
}

function Save-RoundScreenshot {
    param([string]$Source, [string]$Destination)

    $bitmap = [System.Drawing.Bitmap]::new($Source)
    try {
        $width = $bitmap.Width
        $height = $bitmap.Height
        $round = [System.Drawing.Bitmap]::new($width, $height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            # Check pixel centers against the same circular mask used by bench_hw.py.
            $diameter = [Math]::Min($width, $height)
            $radiusSquared = $diameter * $diameter
            for ($y = 0; $y -lt $height; $y++) {
                $dy = 2 * $y + 1 - $height
                for ($x = 0; $x -lt $width; $x++) {
                    $dx = 2 * $x + 1 - $width
                    if ($dx * $dx + $dy * $dy -le $radiusSquared) {
                        $round.SetPixel($x, $y, $bitmap.GetPixel($x, $y))
                    }
                }
            }
            $round.Save($Destination, [System.Drawing.Imaging.ImageFormat]::Png)
        }
        finally { $round.Dispose() }
    }
    finally { $bitmap.Dispose() }
}

$root = Split-Path -Parent $PSScriptRoot
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
Push-Location $root

function Invoke-QAProcess([string]$Executable, [string[]]$Arguments, [string]$Name) {
    $stdout = Join-Path $root ".qa/$Name.stdout.log"
    $stderr = Join-Path $root ".qa/$Name.stderr.log"
    $processOptions = @{
        FilePath = $Executable
        WorkingDirectory = $root
        WindowStyle = "Hidden"
        RedirectStandardOutput = $stdout
        RedirectStandardError = $stderr
        PassThru = $true
        Wait = $true
    }
    if ($Arguments.Count -gt 0) { $processOptions.ArgumentList = $Arguments }
    $process = Start-Process @processOptions
    Get-Content -LiteralPath $stdout
    Get-Content -LiteralPath $stderr
    if ($process.ExitCode -ne 0) { throw "$Name failed with exit code $($process.ExitCode)" }
}

try {
    New-Item -ItemType Directory -Force -Path (Join-Path $root ".qa") | Out-Null
    if (!$SkipBuild) {
        $pio = (Get-Command pio -CommandType Application | Select-Object -First 1).Source
        Invoke-QAProcess $pio @("run", "-e", "native") "native-build"
    }
    $marketExe = Join-Path $root ".qa/market_model_test.exe"
    Invoke-QAProcess "C:/msys64/ucrt64/bin/g++.exe" @(
        "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Isrc",
        "tests/fixtures/market_model_test.cpp", "src/market/market.cpp", "src/market/market_sessions.cpp",
        "src/market/fixtures.cpp", "-o", ".qa/market_model_test.exe") "market-build"
    Invoke-QAProcess $marketExe @("--offline") "market-model"

    $setupExe = Join-Path $root ".qa/setup_json_test.exe"
    Invoke-QAProcess "C:/msys64/ucrt64/bin/g++.exe" @(
        "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-Isrc",
        "-I.pio/libdeps/native/ArduinoJson/src", "tests/fixtures/setup_json_test.cpp",
        "src/app/settings.cpp", "src/app/display_time.cpp",
        "-o", ".qa/setup_json_test.exe") "setup-json-build"
    Invoke-QAProcess $setupExe @() "setup-json"

    $exe = Join-Path $root ".pio/build/native/program.exe"
    $runA = Join-Path $root ".qa/first"
    $runB = Join-Path $root ".qa/second"
    $golden = Join-Path $root "tests/golden"
    Add-Type -AssemblyName System.Drawing
    Invoke-QAProcess $exe @("--qa-tests") "simulator-tests"
    foreach ($run in @(@(".qa/first", "first"), @(".qa/second", "second"))) {
        $runPath = Join-Path $root $run[0]
        if (Test-Path -LiteralPath $runPath) { Remove-Item -LiteralPath $runPath -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $runPath | Out-Null
        Invoke-QAProcess $exe @("--qa-shots", $run[0]) $run[1]
    }
    New-Item -ItemType Directory -Force -Path $golden | Out-Null
    $shots = @(Get-ChildItem -LiteralPath $runA -Filter "*.bmp" -File | Sort-Object Name)
    $secondShots = @(Get-ChildItem -LiteralPath $runB -Filter "*.bmp" -File | Sort-Object Name)
    if ($shots.Count -ne 10) { throw "Expected ten first-run screenshots, found $($shots.Count)" }
    if ($secondShots.Count -ne 10) { throw "Expected ten second-run screenshots, found $($secondShots.Count)" }
    $captures = [System.Collections.Generic.List[object]]::new()
    foreach ($bmp in $shots) {
        $second = Join-Path $runB $bmp.Name
        if (-not (Test-Path -LiteralPath $second -PathType Leaf)) {
            throw "Second run is missing screenshot $($bmp.Name)"
        }
        if (-not (Test-BitmapPixels -LeftPath $bmp.FullName -RightPath $second)) {
            throw "Screenshot is nondeterministic $($bmp.Name)"
        }
        $actual = Join-Path $runA ($bmp.BaseName + ".png")
        $reference = Join-Path $golden ($bmp.BaseName + ".png")
        Save-RoundScreenshot -Source $bmp.FullName -Destination $actual
        $captures.Add([pscustomobject]@{ Actual = $actual; Reference = $reference; Name = $bmp.BaseName + ".png" })
    }
    foreach ($capture in $captures) {
        if ($UpdateReferences) {
            Copy-Item -LiteralPath $capture.Actual -Destination $capture.Reference -Force
            continue
        }
        if (-not (Test-Path -LiteralPath $capture.Reference -PathType Leaf)) {
            throw "Screenshot reference is missing $($capture.Name); use -UpdateReferences to create it"
        }
        if (-not (Test-BitmapPixels -LeftPath $capture.Actual -RightPath $capture.Reference)) {
            throw "Screenshot differs from reference $($capture.Name)"
        }
    }
    if ($UpdateReferences) {
        Write-Output "Updated $($captures.Count) screenshot references after deterministic pixel checks."
    }
    Write-Output "Native checks and ten deterministic screenshot pixel checks passed."
} finally {
    Pop-Location
}
