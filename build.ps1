# Build Pitchuragi image viewer with clang. Usage: ./build.ps1 [-Release]
param([switch]$Release)
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force build | Out-Null
[string[]]$opt = if ($Release) { @("-O2") } else { @("-O0", "-g") }

python tools/gen_assets.py

$basis = "third_party/basis_universal"
# C++ (Basis transcoder) - rebuild only when missing
if (-not (Test-Path build/basis_shim.o) -or (Get-Item src/basis_shim.cpp).LastWriteTime -gt (Get-Item build/basis_shim.o).LastWriteTime) {
    clang++ -c -std=c++17 -O2 -DBASISD_SUPPORT_KTX2_ZSTD=1 -Wno-everything src/basis_shim.cpp -o build/basis_shim.o
}
if (-not (Test-Path build/basisu_transcoder.o)) {
    clang++ -c -std=c++17 -O2 -DBASISD_SUPPORT_KTX2_ZSTD=1 -Wno-everything "$basis/transcoder/basisu_transcoder.cpp" -o build/basisu_transcoder.o
}
if (-not (Test-Path build/zstd.o)) {
    clang -c -O2 -Wno-everything "$basis/zstd/zstd.c" -o build/zstd.o
}
clang -c -std=c11 @opt -Wall -Wno-unused-function -Wno-missing-braces -Wno-unused-variable -DSOKOL_GLCORE -D_CRT_SECURE_NO_WARNINGS `
    -Ithird_party/sokol -Ithird_party/basis_universal/encoder -Ithird_party/stb -Ithird_party/clay -Ithird_party/cslug -Ithird_party/stb `
    src/main.c -o build/main.o
if (-not (Test-Path build/enc)) { ./tools/build_encoder.ps1 }
llvm-rc /FO build/app.res assets/app.rc
$enc = Get-ChildItem build/enc/*.o | ForEach-Object { $_.FullName }
clang++ build/main.o build/app.res build/basis_shim.o build/basisu_transcoder.o build/zstd.o @enc -o build/pitchuragi.exe `
    -luser32 -lgdi32 -lshell32 -lkernel32 -lcomdlg32 "-Wl,/subsystem:windows"
Write-Host "built build/pitchuragi.exe"
