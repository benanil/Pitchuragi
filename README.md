# Pitchuragi

Image viewer in C. sokol_app/sokol_gfx (GL core), Clay for layout/UI, cslug (Slug) for GPU text.

Formats: everything stb_image reads (PNG, JPG, BMP, TGA, GIF incl. animation, PSD, HDR, PIC, PNM),
Basis Universal (`.basis`, `.ktx2` - ETC1S/UASTC/XUASTC) and DDS (BC1-7 on GPU, common uncompressed/float formats).

Build (Windows, CMake + Ninja + clang): `cmake --preset default; cmake --build build` (`--preset debug` for a debug build in `build-debug/`). Run: `build/pitchuragi.exe <file>` or drop a file on the window.

Keys: Left/Right/PgUp/PgDn/Home/End browse folder, F/0 fit, 1 = 100%, 2 = 200%, +/- or wheel zoom, drag pan,
double-click toggle fit/100%, I info, T background, N filter, R/G/B/A show a single channel tinted in its own color (A = gray; again = back to RGB), right click copies the pixel color (`#RRGGBB`, Ctrl = `r, g, b, a`), S filmstrip, H/F1/? shows every control, C compress panel, [ ] or Ctrl+wheel mip level, Space play/pause GIF, O open, F11 fullscreen, Esc quit.

Layout: `src/main.c` (app), `src/basis_shim.cpp` (C ABI over the C++ Basis transcoder), `src/tinyddsloader_c99.h` (DDS gist),
`tools/gen_assets.py` (embeds font + Slug shaders into `src/gen_assets.h`), `third_party/` (cloned deps).

## Folder filmstrip
A one-row thumbnail strip along the bottom edge shows the images in the current folder (decoded on a worker thread, nearest to the view first). Click to open, wheel to scroll, S to hide.

## Paged texture atlas dumps (AXTP)
Files starting with the `AXTP` header (`BakedPageHeader`: magic, version, SDL_GPUTextureFormat, pageSize, layers, mips) open as an atlas. Pick the page (layer) with `,` `.` / Up / Down or the page buttons. Supported: BC1-7, ASTC LDR (all block sizes) and the common uncompressed/float formats. Formats the GPU cannot sample are decoded on the CPU. Folder listing recognises `.axtp .page .pages .atlas`; any extension works when opened directly. `tools/make_test_pages.py` writes sample dumps.

## Installer
`cmake --build build` also packs `build/Pitchuragi-Setup.exe` (per-user, no admin; `/S` = silent).
Installs to `%LOCALAPPDATA%\Programs\Pitchuragi`, adds Start Menu shortcut, registers .basis/.ktx2/.dds (and "Open with" for the other formats),
Apps & features uninstall entry. Windows 10/11 does not allow setting defaults programmatically, so setup offers to open
Settings > Default apps where you pick Pitchuragi for each type.

## Compressor (PNG/JPG/... -> Basis Universal .ktx2)
Press `C` (or the Compress button): choose format (ETC1S / UASTC / XUASTC 4x4-8x8), quality 1-100, effort 0-10,
resolution 100/75/50/25 %, mipmaps, sRGB, and scope (this image / whole folder). Output is `<name>.ktx2` next to the source.
CLI: `pitchuragi.exe --compress a.png b.jpg -f etc1s -q 70 -e 2 -s 50 [--no-mips] [--linear]`.

## Building from scratch
`git clone --recursive` (or `git submodule update --init`) -> `cmake --preset default` -> `cmake --build build`. Encoder compiles once (about 40 files), then incremental.
