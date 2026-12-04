param([switch]$UpdateReferences, [switch]$SkipBuild)
$ErrorActionPreference = "Stop"

function Get-Sha256 {
    param([string]$Path)

    $stream = [System.IO.File]::OpenRead($Path)
    try {
        $sha256 = [System.Security.Cryptography.SHA256]::Create()
        try {
            return [System.BitConverter]::ToString($sha256.ComputeHash($stream))
        }
        finally {
            $sha256.Dispose()
        }
    }
    finally {
        $stream.Dispose()
    }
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
        $pio = (Get-Command pio -CommandType Application).Source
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
        "-o", ".qa/setup_json_test.exe") "setup-json-build"
    Invoke-QAProcess $setupExe @() "setup-json"

    $exe = Join-Path $root ".pio/build/native/program.exe"
    $runA = Join-Path $root ".qa/first"
    $runB = Join-Path $root ".qa/second"
    $golden = Join-Path $root "tests/golden"
    Add-Type -AssemblyName System.Drawing
    Invoke-QAProcess $exe @("--qa-tests") "simulator-tests"
    foreach ($run in @(@(".qa/first", "first"), @(".qa/second", "second"))) {
        New-Item -ItemType Directory -Force -Path (Join-Path $root $run[0]) | Out-Null
        Invoke-QAProcess $exe @("--qa-shots", $run[0]) $run[1]
    }
    New-Item -ItemType Directory -Force -Path $golden | Out-Null
    $shots = @(Get-ChildItem -LiteralPath $runA -Filter "*.bmp")
    if ($shots.Count -ne 10) { throw "Expected ten screenshots, found $($shots.Count)" }
    foreach ($bmp in $shots) {
        $second = Join-Path $runB $bmp.Name
        if ((Get-Sha256 -Path $bmp.FullName) -ne (Get-Sha256 -Path $second)) {
            throw "Screenshot is nondeterministic $($bmp.Name)"
        }
        $actual = Join-Path $runA ($bmp.BaseName + ".png")
        $reference = Join-Path $golden ($bmp.BaseName + ".png")
        $image = [System.Drawing.Image]::FromFile($bmp.FullName)
        try { $image.Save($actual, [System.Drawing.Imaging.ImageFormat]::Png) }
        finally { $image.Dispose() }
        if ($UpdateReferences) { Copy-Item -LiteralPath $actual -Destination $reference -Force }
        if ((Get-Sha256 -Path $actual) -ne (Get-Sha256 -Path $reference)) {
            throw "Screenshot differs from reference $($bmp.Name)"
        }
    }
    Write-Output "Native checks and ten deterministic screenshots passed."
} finally {
    Pop-Location
}
