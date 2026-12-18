// Thin C ABI around the Basis Universal transcoder (the transcoder itself is C++).
#include "basis_shim.h"
#include "../third_party/basis_universal/transcoder/basisu_transcoder.h"
#include <stdlib.h>
#include <string.h>

using namespace basist;

static bool g_init = false;
static void ensure_init() { if (!g_init) { basisu_transcoder_init(); g_init = true; } }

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
