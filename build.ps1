param(
    [switch]$SmokeTest
)

$ErrorActionPreference = "Stop"
$projRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Join-Path $projRoot "build"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if (-not $gpp) {
    throw "g++ (LLVM-MinGW UCRT x86_64) was not found on PATH. Install it with: winget install MartinStorsjo.LLVM-MinGW.UCRT"
}

$resObj = Join-Path $outDir "app.res"
$rcPath = Join-Path $projRoot "src\app.rc"
$windres = Get-Command windres -ErrorAction SilentlyContinue
$linkArgs = @()
if ($windres -and (Test-Path $rcPath)) {
    & windres $rcPath -O coff -o $resObj
    if ($LASTEXITCODE -ne 0) {
        throw "Resource compilation failed with exit code $LASTEXITCODE"
    }
    $linkArgs += $resObj
}

$exe = Join-Path $outDir "LegoChess64.exe"
Write-Host "Compiling native 64-bit LegoChess64.exe..."

& g++ -std=c++20 -O2 -Wall -Wextra -mwindows -municode -static `
    (Join-Path $projRoot "src\game_main.cpp") `
    @linkArgs `
    -o $exe `
    -ld3d11 -ldxgi -ld3dcompiler -lgdi32 -luser32 -lshell32 -lwinmm -lvfw32

if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}
Write-Host "Build succeeded: $exe"

if ($SmokeTest) {
    Write-Host "Running portable smoke test..."
    $p = Start-Process $exe -ArgumentList "--smoke-test" -Wait -PassThru
    if ($p.ExitCode -ne 0) {
        throw "Smoke test failed with exit code $($p.ExitCode)"
    }
    Write-Host "Smoke test passed (exit code 0)."
}
