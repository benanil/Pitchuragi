# Builds build/Pitchuragi-Setup.exe (stub + appended viewer exe). Run build.ps1 -Release first.
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
if (-not (Test-Path build/pitchuragi.exe)) { throw "build/pitchuragi.exe missing - run ./build.ps1 -Release" }
llvm-rc /FO build/app.res assets/app.rc
clang -std=c11 -O2 -D_CRT_SECURE_NO_WARNINGS -DUNICODE -D_UNICODE src/setup.c build/app.res -o build/setup_stub.exe `
    -luser32 -lshell32 -lole32 -ladvapi32 -luuid "-Wl,/subsystem:windows" "-Wl,/entry:wWinMainCRTStartup"
$stub = [IO.File]::ReadAllBytes("build/setup_stub.exe")
$pay  = [IO.File]::ReadAllBytes("build/pitchuragi.exe")
$out = New-Object IO.MemoryStream
$out.Write($stub, 0, $stub.Length); $out.Write($pay, 0, $pay.Length)
$out.Write([BitConverter]::GetBytes([uint64]$pay.Length), 0, 8)
$out.Write([Text.Encoding]::ASCII.GetBytes("PITCHPL1"), 0, 8)
[IO.File]::WriteAllBytes("build/Pitchuragi-Setup.exe", $out.ToArray())
Write-Host "built build/Pitchuragi-Setup.exe"
