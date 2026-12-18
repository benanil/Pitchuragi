// Thin C ABI around the Basis Universal transcoder (the transcoder itself is C++).
#include "basis_shim.h"
#include "../third_party/basis_universal/transcoder/basisu_transcoder.h"
#include "../third_party/basis_universal/encoder/basisu_gpu_texture.h"
#include <mutex>
#include <math.h>
#include <stdlib.h>
#include <string.h>

using namespace basist;

static std::once_flag g_once;
static void ensure_init() { std::call_once(g_once, [] { basisu_transcoder_init(); }); }
extern "C" void basis_init(void) { ensure_init(); }

static bool is_ktx2(const unsigned char *d, size_t n) {
    static const unsigned char magic[12] = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
    return n >= 12 && memcmp(d, magic, 12) == 0;
}
static bool is_basis(const unsigned char *d, size_t n) {
    return n >= 2 && d[0] == 0x73 && d[1] == 0x42; // 'sB' little endian 0x4273
}

extern "C" int basis_is_supported(const unsigned char *d, size_t n) { return is_ktx2(d, n) || is_basis(d, n); }
extern "C" void basis_free(void *p) { free(p); }

extern "C" int basis_transcode_rgba(const unsigned char *data, size_t size, int level,
                                    int *w, int *h, int *level_count, int *has_alpha,
                                    const char **kind, unsigned char **out, const char **err)
{
    ensure_init();
    *out = nullptr;
    if (size > 0xFFFFFFF0u) { *err = "file too large"; return 0; }
    const uint32_t n = (uint32_t)size;

    if (is_ktx2(data, size)) {
        *kind = "KTX2 (Basis Universal)";
        ktx2_transcoder tr;
        if (!tr.init(data, n)) { *err = "KTX2: invalid or unsupported file"; return 0; }
        if (tr.is_hdr()) { *err = "KTX2: HDR basis textures are not supported"; return 0; }
        if (!tr.start_transcoding()) { *err = "KTX2: start_transcoding failed"; return 0; }
        int levels = (int)tr.get_levels();
        if (level < 0) level = 0;
        if (level >= levels) level = levels - 1;
        ktx2_image_level_info li;
        if (!tr.get_image_level_info(li, (uint32_t)level, 0, 0)) { *err = "KTX2: bad level info"; return 0; }
        uint32_t lw = li.m_orig_width, lh = li.m_orig_height;
        unsigned char *buf = (unsigned char *)malloc((size_t)lw * lh * 4);
        if (!buf) { *err = "out of memory"; return 0; }
        if (!tr.transcode_image_level((uint32_t)level, 0, 0, buf, lw * lh, transcoder_texture_format::cTFRGBA32)) {
            free(buf); *err = "KTX2: transcode failed"; return 0;
        }
        *w = (int)lw; *h = (int)lh; *level_count = levels; *has_alpha = tr.get_has_alpha() ? 1 : 0; *out = buf;
        return 1;
    }

    if (is_basis(data, size)) {
        *kind = "Basis Universal (.basis)";
        basisu_transcoder tr;
        if (!tr.validate_header(data, n)) { *err = ".basis: invalid header"; return 0; }
        basisu_image_info ii;
        if (!tr.get_image_info(data, n, ii, 0)) { *err = ".basis: no image"; return 0; }
        if (!tr.start_transcoding(data, n)) { *err = ".basis: start_transcoding failed"; return 0; }
        int levels = (int)ii.m_total_levels;
        if (level < 0) level = 0;
        if (level >= levels) level = levels - 1;
        uint32_t lw, lh, blocks;
        if (!tr.get_image_level_desc(data, n, 0, (uint32_t)level, lw, lh, blocks)) { *err = ".basis: bad level"; return 0; }
        unsigned char *buf = (unsigned char *)malloc((size_t)lw * lh * 4);
        if (!buf) { *err = "out of memory"; return 0; }
        if (!tr.transcode_image_level(data, n, 0, (uint32_t)level, buf, lw * lh, transcoder_texture_format::cTFRGBA32)) {
            free(buf); *err = ".basis: transcode failed"; return 0;
        }
        *w = (int)lw; *h = (int)lh; *level_count = levels; *has_alpha = ii.m_alpha_flag ? 1 : 0; *out = buf;
        return 1;
    }
    *err = "not a basis file";
    return 0;
}

/* Decodes one compressed block to RGBA8 (row-major bw*bh pixels).
   kind: 1 BC1, 2 BC2, 3 BC3, 4 BC4, 5 BC5, 6 BC6H signed, 7 BC6H unsigned, 8 BC7, 9 ASTC LDR bw x bh. HDR is clamped + sRGB encoded. */
static unsigned char to_srgb8(float v) {
    if (!(v > 0.f)) return 0;
    if (v > 1.f) v = 1.f;
    v = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.f / 2.4f) - 0.055f;
    return (unsigned char)(v * 255.f + 0.5f);
}

extern "C" int pitch_unpack_block(int kind, int bw, int bh, const void *blk, unsigned char *out)
{
    ensure_init();
    const int n = bw * bh;
    if (kind == 6 || kind == 7) {
        basisu::vec4F px[16];
        for (int i = 0; i < 16; i++) px[i].set(0, 0, 0, 1);
        if (!basisu::unpack_block_hdr(kind == 6 ? basisu::texture_format::cBC6HSigned : basisu::texture_format::cBC6HUnsigned, blk, px)) return 0;
        for (int i = 0; i < 16; i++) {
            out[i * 4 + 0] = to_srgb8(px[i][0]); out[i * 4 + 1] = to_srgb8(px[i][1]); out[i * 4 + 2] = to_srgb8(px[i][2]); out[i * 4 + 3] = 255;
        }
        return 1;
    }
    basisu::color_rgba px[144];
    for (int i = 0; i < n; i++) px[i].set(0, 0, 0, 255);
    bool ok = true;
    switch (kind) {
        case 1: ok = basisu::unpack_block(basisu::texture_format::cBC1, blk, px, false); break;
        case 2: {
            ok = basisu::unpack_block(basisu::texture_format::cBC1, (const unsigned char *)blk + 8, px, false);
            const unsigned char *a = (const unsigned char *)blk;
            for (int i = 0; i < 16; i++) { int nib = (a[i >> 1] >> ((i & 1) * 4)) & 15; px[i].a = (unsigned char)(nib * 17); }
            break;
        }
        case 3: ok = basisu::unpack_block(basisu::texture_format::cBC3, blk, px, false); break;
        case 4: ok = basisu::unpack_block(basisu::texture_format::cBC4, blk, px, false);
                for (int i = 0; i < 16; i++) { px[i].g = px[i].r; px[i].b = px[i].r; px[i].a = 255; } break;
        case 5: ok = basisu::unpack_block(basisu::texture_format::cBC5, blk, px, false);
                for (int i = 0; i < 16; i++) {
                    float x = px[i].r / 127.5f - 1.f, y = px[i].g / 127.5f - 1.f, z2 = 1.f - x * x - y * y;
                    px[i].b = (unsigned char)((sqrtf(z2 > 0.f ? z2 : 0.f) * 0.5f + 0.5f) * 255.f + 0.5f); px[i].a = 255;
                } break;
        case 8: ok = basisu::unpack_block(basisu::texture_format::cBC7, blk, px, false); break;
        case 9: {
            basisu::texture_format f = basisu::get_astc_ldr_texture_format((uint32_t)bw, (uint32_t)bh);
            ok = basisu::unpack_block(f, blk, px, false);
            break;
        }
        default: return 0;
    }
    if (!ok) return 0;
    for (int i = 0; i < n; i++) { out[i * 4] = px[i].r; out[i * 4 + 1] = px[i].g; out[i * 4 + 2] = px[i].b; out[i * 4 + 3] = px[i].a; }
    return 1;
}
