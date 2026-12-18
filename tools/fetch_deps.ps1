# Clones third-party dependencies into third_party/ (they are not committed).
Set-Location (Join-Path $PSScriptRoot "..")
New-Item -ItemType Directory -Force third_party | Out-Null
Set-Location third_party
foreach ($r in "ShadowCurse/cslug","nicbarker/clay","floooh/sokol","nothings/stb","BinomialLLC/basis_universal") {
    $n = $r.Split("/")[1]
    if (-not (Test-Path $n)) { git clone --depth 1 "https://github.com/$r.git" }
}
