# Compiles the Basis Universal encoder (C++) into build/enc/*.o  (one-time, ~several minutes, parallel)
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
$b = "third_party/basis_universal"
New-Item -ItemType Directory -Force build/enc | Out-Null
$srcs = @(
 "backend","basis_file","comp","enc","etc","frontend","gpu_texture","pvrtc1_4","resampler","resample_filters","ssim","uastc_enc",
 "bc7e_scalar","dds_export","bc7enc","kernels_sse","bc15_spmd","bc15_spmd_sse","opencl","uastc_hdr_4x4_enc","astc_hdr_6x6_enc",
 "astc_hdr_common","astc_ldr_common","astc_ldr_encode","astc_ldr_fencode","xbc7_encode","tinyexr","wasm_api") | ForEach-Object { "$b/encoder/basisu_$_.cpp" }
$srcs += "$b/encoder/jpgd.cpp", "$b/encoder/pvpngreader.cpp", "$b/encoder/3rdparty/basisu_wuffs.cpp", "$b/encoder/3rdparty/android_astc_decomp.cpp"
$srcs | ForEach-Object -Parallel {
    $o = "build/enc/" + [IO.Path]::GetFileNameWithoutExtension($_) + ".o"
    if (-not (Test-Path $o)) {
        clang++ -c -std=c++17 -O2 "-msse4.1" -DBASISU_SUPPORT_SSE=1 -DBASISU_SUPPORT_OPENCL=0 -DBASISD_SUPPORT_KTX2_ZSTD=1 -D_CRT_SECURE_NO_WARNINGS -Wno-everything $_ -o $o
        if ($LASTEXITCODE -ne 0) { Write-Error "failed $_" }
    }
} -ThrottleLimit 8
Write-Host "encoder objects ready"
