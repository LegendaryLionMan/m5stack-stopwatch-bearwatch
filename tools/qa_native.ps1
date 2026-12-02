param([switch]$UpdateReferences, [switch]$SkipBuild)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
Push-Location $root

function Invoke-QAProcess([string]$Executable, [string[]]$Arguments, [string]$Name) {
    $stdout = Join-Path $root ".qa/$Name.stdout.log"
    $stderr = Join-Path $root ".qa/$Name.stderr.log"
    $process = Start-Process -FilePath $Executable -ArgumentList $Arguments -WorkingDirectory $root -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError $stderr -PassThru -Wait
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
    if ($shots.Count -ne 9) { throw "Expected nine screenshots, found $($shots.Count)" }
    foreach ($bmp in $shots) {
        $second = Join-Path $runB $bmp.Name
        if ((Get-FileHash -LiteralPath $bmp.FullName).Hash -ne (Get-FileHash -LiteralPath $second).Hash) {
            throw "Screenshot is nondeterministic $($bmp.Name)"
        }
        $actual = Join-Path $runA ($bmp.BaseName + ".png")
        $reference = Join-Path $golden ($bmp.BaseName + ".png")
        $image = [System.Drawing.Image]::FromFile($bmp.FullName)
        try { $image.Save($actual, [System.Drawing.Imaging.ImageFormat]::Png) }
        finally { $image.Dispose() }
        if ($UpdateReferences) { Copy-Item -LiteralPath $actual -Destination $reference -Force }
        if ((Get-FileHash -LiteralPath $actual).Hash -ne (Get-FileHash -LiteralPath $reference).Hash) {
            throw "Screenshot differs from reference $($bmp.Name)"
        }
    }
    Write-Output "Native checks and nine deterministic screenshots passed."
} finally {
    Pop-Location
}
