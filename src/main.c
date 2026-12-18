/*
 * Pitchuragi - image viewer
 *
 *   window / GPU : sokol_app + sokol_gfx (GL core)
 *   layout / UI  : clay
 *   text         : cslug (Slug algorithm, GPU vector text)
 *   images       : stb_image (+ HDR, animated GIF), Basis Universal (.basis/.ktx2), DDS (tinyddsloader C99)
 */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdarg.h>
#include <commdlg.h>

#define SOKOL_IMPL
#ifndef SOKOL_GLCORE
#define SOKOL_GLCORE
#endif
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "stb_image.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define CSLUG_IMPL_F16
#define CSLUG_IMPLEMENTATION
#include "cslug.h"

#define CLAY_IMPLEMENTATION
#include "clay.h"

#define TinyDDS_Reset pitch_TinyDDS_Reset   /* basis encoder exports a symbol with this name */
#define TINYDDSLOADER_C99_IMPLEMENTATION
#include "tinyddsloader_c99.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "deprecated/stb_image_resize.h"
#include "basisu_wasm_api.h"   /* Basis Universal encoder C API (bu_*) */

#include "basis_shim.h"
#include "gen_assets.h"

/* ------------------------------------------------------------------------------------------------
 * small utils
 * ---------------------------------------------------------------------------------------------- */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float maxf(float a, float b) { return a > b ? a : b; }
static float minf(float a, float b) { return a < b ? a : b; }

static wchar_t *utf8_to_wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
static char *wide_to_utf8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = (char *)malloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

static unsigned char *read_file(const char *path, size_t *out_size) {
    wchar_t *wp = utf8_to_wide(path);
    FILE *f = _wfopen(wp, L"rb");
    free(wp);
    if (!f) return NULL;
    _fseeki64(f, 0, SEEK_END);
    long long sz = _ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 0x7FFFFFF0LL) { fclose(f); return NULL; }
    unsigned char *buf = (unsigned char *)malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *out_size = (size_t)sz;
    return buf;
}

static const char *path_basename(const char *p) {
    const char *b = p;
    for (; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

static int natural_cmp(const char *a, const char *b) {
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            const char *ea = a, *eb = b;
            while (*a == '0') a++;
            while (*b == '0') b++;
            const char *sa = a, *sb = b;
            while (isdigit((unsigned char)*a)) a++;
            while (isdigit((unsigned char)*b)) b++;
            ptrdiff_t la = a - sa, lb = b - sb;
            if (la != lb) return la < lb ? -1 : 1;
            int c = strncmp(sa, sb, (size_t)la);
            if (c) return c < 0 ? -1 : 1;
            (void)ea; (void)eb;
        } else {
            int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
            if (ca != cb) return ca < cb ? -1 : 1;
            a++; b++;
        }
    }
    return (*a ? 1 : 0) - (*b ? 1 : 0);
}

static int cmp_names(const void *a, const void *b) { return natural_cmp(*(char *const *)a, *(char *const *)b); }

static int has_ext(const char *name, const char *ext) {
    size_t n = strlen(name), e = strlen(ext);
    if (n < e) return 0;
    for (size_t i = 0; i < e; i++)
        if (tolower((unsigned char)name[n - e + i]) != ext[i]) return 0;
    return 1;
}

static int supported_name(const char *name) {
    static const char *exts[] = {
        ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif", ".psd", ".hdr", ".pic", ".ppm", ".pgm", ".pnm",
        ".dds", ".basis", ".ktx2", NULL
    };
    for (int i = 0; exts[i]; i++) if (has_ext(name, exts[i])) return 1;
    return 0;
}

/* ------------------------------------------------------------------------------------------------
 * Slug font (cslug) - buffers packed into 2D R32UI textures, GLSL 330 compatible
 * ---------------------------------------------------------------------------------------------- */

#define FONT_FIRST 32
#define FONT_LAST  0x17F
#define FONT_COUNT (FONT_LAST + 1)
#define FONT_TEX_W 4096

typedef struct {
    cslug_glyph g[FONT_COUNT];
    unsigned char has[FONT_COUNT];   /* glyph exists in the font */
    float ascent, descent;           /* em units, descent negative */
    sg_image curve_img, band_img;
    sg_view curve_view, band_view;
} font_t;

static font_t g_font;

static sg_image make_u32_texture(const void *data, uint32_t n_u32, const char *label, int *rows_out) {
    int rows = (int)((n_u32 + FONT_TEX_W - 1) / FONT_TEX_W);
    if (rows < 1) rows = 1;
    uint32_t *tmp = (uint32_t *)calloc((size_t)rows * FONT_TEX_W, 4);
    memcpy(tmp, data, (size_t)n_u32 * 4);
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = FONT_TEX_W, .height = rows, .pixel_format = SG_PIXELFORMAT_R32UI,
        .data = { .ptr = tmp, .size = (size_t)rows * FONT_TEX_W * 4 },
        .label = label,
    });
    free(tmp);
    if (rows_out) *rows_out = rows;
    return img;
}

static void font_init(font_t *f) {
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, font_ttf, 0)) { fprintf(stderr, "font init failed\n"); return; }
    float em_scale = stbtt_ScaleForMappingEmToPixels(&info, 1.0f);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    f->ascent = asc * em_scale;
    f->descent = desc * em_scale;

    cslug_buffers_packed buffers = {0};
    for (int cp = FONT_FIRST; cp < FONT_COUNT; cp++) {
        if (cp >= 0x7F && cp < 0xA0) continue;
        if (!stbtt_FindGlyphIndex(&info, cp)) continue;
        cslug_build_glyph_for_buffer(&info, (cslug_u32)cp, em_scale, &buffers, &f->g[cp]);
        f->has[cp] = 1;
    }
    if (buffers.curves.len / 3 > 65535 || buffers.bands.len / 2 > 65535)
        fprintf(stderr, "warning: glyph data exceeds 16-bit indexing\n");

    f->curve_img = make_u32_texture(buffers.curves.ptr, buffers.curves.len / 2, "slug-curves", NULL);
    f->band_img  = make_u32_texture(buffers.bands.ptr,  buffers.bands.len / 2,  "slug-bands", NULL);
    f->curve_view = sg_make_view(&(sg_view_desc){ .texture = { .image = f->curve_img } });
    f->band_view  = sg_make_view(&(sg_view_desc){ .texture = { .image = f->band_img } });
    cslug_free_buffers_packed(&buffers, NULL);
}

static int utf8_next(const char **p, const char *end) {
    const unsigned char *s = (const unsigned char *)*p;
    int c = s[0], n = 1;
    if (c < 0x80) { n = 1; }
    else if ((c >> 5) == 6 && *p + 1 < end) { c = ((c & 0x1F) << 6) | (s[1] & 0x3F); n = 2; }
    else if ((c >> 4) == 14 && *p + 2 < end) { c = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); n = 3; }
    else if ((c >> 3) == 30 && *p + 3 < end) { c = 0xFFFD; n = 4; }
    else { c = 0xFFFD; }
    *p += n;
    return c;
}

static const cslug_glyph *font_glyph(const font_t *f, int cp) {
    if (cp < 0 || cp >= FONT_COUNT || !f->has[cp]) cp = '?';
    return &f->g[cp];
}

static float font_measure(const font_t *f, const char *s, int len, float size, float spacing) {
    const char *end = s + len;
    float w = 0.f;
    while (s < end) {
        int cp = utf8_next(&s, end);
        w += font_glyph(f, cp)->advance * size + spacing;
    }
    return w;
}

/* ------------------------------------------------------------------------------------------------
 * Renderer: batches UI quads and Slug text, drawn with sokol_gfx
 * ---------------------------------------------------------------------------------------------- */

typedef struct { float x, y, u, v, r, g, b, a, cx, cy, hx, hy, rad[4]; } ui_vert;      /* 64 bytes */
typedef struct { float f[20]; } text_vert;                                              /* 80 bytes */

typedef enum { DRAW_UI = 0, DRAW_TEXT } draw_kind;
typedef struct {
    draw_kind kind;
    int first, count;
    int sx, sy, sw, sh;          /* scissor in framebuffer pixels */
    sg_view view;                /* ui: texture; invalid => white */
    int sampler;                 /* 0 linear, 1 nearest */
    float mode;                  /* ui shader mode, see ui_fs */
    float chan;                  /* 0 rgba, 1..4 = r,g,b,a as gray */
} draw_t;

typedef struct {
    sg_pipeline ui_pip, text_pip;
    sg_buffer ui_buf, text_buf;
    int ui_cap, text_cap;                       /* capacity in verts */
    sg_sampler smp_linear, smp_nearest, smp_text;
    sg_image white_img; sg_view white_view;

    ui_vert *ui_v; int ui_n, ui_alloc;
    text_vert *tx_v; int tx_n, tx_alloc;
    draw_t *draws; int draw_n, draw_alloc;

    float lw, lh, dpi;                          /* logical size, dpi scale */
    int scissor[4]; int scissor_on;             /* logical px */
    float cur_chan;
} renderer_t;

static renderer_t R;

static const char ui_vs_src[] =
    "#version 330\n"
    "layout(location=0) in vec2 a_pos;\n"
    "layout(location=1) in vec2 a_uv;\n"
    "layout(location=2) in vec4 a_col;\n"
    "layout(location=3) in vec4 a_box;\n"
    "layout(location=4) in vec4 a_rad;\n"
    "uniform vec4 u_screen;\n"
    "out vec2 v_pos; out vec2 v_uv; out vec4 v_col; out vec4 v_box; out vec4 v_rad;\n"
    "void main() {\n"
    "  gl_Position = vec4(a_pos.x / u_screen.x * 2.0 - 1.0, 1.0 - a_pos.y / u_screen.y * 2.0, 0.0, 1.0);\n"
    "  v_pos = a_pos; v_uv = a_uv; v_col = a_col; v_box = a_box; v_rad = a_rad;\n"
    "}\n";

/* u_mode.x: 0 rgba, 1 red->gray (BC4), 2 rg->normal map (BC5), 3 hdr linear->srgb (BC6H)
   u_mode.y: dpi scale.  rad.x < 0 => checkerboard background (col = light, box.zw = dark packed as hx,hy ignored) */
static const char ui_fs_src[] =
    "#version 330\n"
    "uniform sampler2D tex;\n"
    "uniform vec4 u_mode;\n"
    "in vec2 v_pos; in vec2 v_uv; in vec4 v_col; in vec4 v_box; in vec4 v_rad;\n"
    "out vec4 frag;\n"
    "void main() {\n"
    "  if (v_rad.x < -0.5) {\n"
    "    vec2 c = floor(v_pos / 12.0);\n"
    "    float k = mod(c.x + c.y, 2.0);\n"
    "    frag = vec4(vec3(mix(v_col.r, v_col.g, k)), 1.0);\n"
    "    return;\n"
    "  }\n"
    "  vec2 p = v_pos - v_box.xy;\n"
    "  float r = p.x < 0.0 ? (p.y < 0.0 ? v_rad.x : v_rad.z) : (p.y < 0.0 ? v_rad.y : v_rad.w);\n"
    "  vec2 q = abs(p) - v_box.zw + r;\n"
    "  float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
    "  float cov = clamp(0.5 - d * u_mode.y, 0.0, 1.0);\n"
    "  vec4 t = texture(tex, v_uv);\n"
    "  if (u_mode.x > 2.5) t.rgb = pow(clamp(t.rgb, 0.0, 1.0), vec3(1.0 / 2.2));\n"
    "  else if (u_mode.x > 1.5) { vec2 n = t.rg * 2.0 - 1.0; t = vec4(t.rg, sqrt(max(1.0 - dot(n, n), 0.0)) * 0.5 + 0.5, 1.0); }\n"
    "  else if (u_mode.x > 0.5) t = vec4(t.rrr, 1.0);\n"
    "  if (u_mode.z > 0.5) { float c = u_mode.z < 1.5 ? t.r : (u_mode.z < 2.5 ? t.g : (u_mode.z < 3.5 ? t.b : t.a)); t = vec4(c, c, c, 1.0); }\n"
    "  t.rgb *= t.a;\n"
    "  frag = v_col * t * cov;\n"
    "}\n";

typedef struct { float screen[4]; float mode[4]; } ui_uniforms;
typedef struct { float transform[16]; float screen[4]; } slug_uniforms;

static void renderer_init(void) {
    renderer_t *r = &R;

    sg_shader ui_shd = sg_make_shader(&(sg_shader_desc){
        .vertex_func.source = ui_vs_src,
        .fragment_func.source = ui_fs_src,
        .uniform_blocks[0] = {
            .stage = SG_SHADERSTAGE_VERTEX, .size = sizeof(ui_uniforms), .layout = SG_UNIFORMLAYOUT_NATIVE,
            .glsl_uniforms = { { .type = SG_UNIFORMTYPE_FLOAT4, .glsl_name = "u_screen" },
                               { .type = SG_UNIFORMTYPE_FLOAT4, .glsl_name = "u_mode" } },
        },
        .views[0].texture = { .stage = SG_SHADERSTAGE_FRAGMENT, .image_type = SG_IMAGETYPE_2D, .sample_type = SG_IMAGESAMPLETYPE_FLOAT },
        .samplers[0] = { .stage = SG_SHADERSTAGE_FRAGMENT, .sampler_type = SG_SAMPLERTYPE_FILTERING },
        .texture_sampler_pairs[0] = { .stage = SG_SHADERSTAGE_FRAGMENT, .view_slot = 0, .sampler_slot = 0, .glsl_name = "tex" },
        .label = "ui-shader",
    });
    sg_blend_state blend = {
        .enabled = true,
        .src_factor_rgb = SG_BLENDFACTOR_ONE, .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .src_factor_alpha = SG_BLENDFACTOR_ONE, .dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
    };
    r->ui_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = ui_shd,
        .layout = {
            .buffers[0].stride = sizeof(ui_vert),
            .attrs = {
                [0] = { .format = SG_VERTEXFORMAT_FLOAT2, .offset = 0 },
                [1] = { .format = SG_VERTEXFORMAT_FLOAT2, .offset = 8 },
                [2] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 16 },
                [3] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 32 },
                [4] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 48 },
            },
        },
        .colors[0].blend = blend,
        .label = "ui-pipeline",
    });

    sg_shader text_shd = sg_make_shader(&(sg_shader_desc){
        .vertex_func.source = slug_vs_src,
        .fragment_func.source = slug_fs_src,
        .uniform_blocks[0] = {
            .stage = SG_SHADERSTAGE_VERTEX, .size = sizeof(slug_uniforms), .layout = SG_UNIFORMLAYOUT_NATIVE,
            .glsl_uniforms = { { .type = SG_UNIFORMTYPE_FLOAT4, .array_count = 4, .glsl_name = "transform" },
                               { .type = SG_UNIFORMTYPE_FLOAT4, .glsl_name = "screen_size4" } },
        },
        .views[0].texture = { .stage = SG_SHADERSTAGE_FRAGMENT, .image_type = SG_IMAGETYPE_2D, .sample_type = SG_IMAGESAMPLETYPE_UINT },
        .views[1].texture = { .stage = SG_SHADERSTAGE_FRAGMENT, .image_type = SG_IMAGETYPE_2D, .sample_type = SG_IMAGESAMPLETYPE_UINT },
        .samplers[0] = { .stage = SG_SHADERSTAGE_FRAGMENT, .sampler_type = SG_SAMPLERTYPE_NONFILTERING },
        .texture_sampler_pairs[0] = { .stage = SG_SHADERSTAGE_FRAGMENT, .view_slot = 0, .sampler_slot = 0, .glsl_name = "curve_tex" },
        .texture_sampler_pairs[1] = { .stage = SG_SHADERSTAGE_FRAGMENT, .view_slot = 1, .sampler_slot = 0, .glsl_name = "band_tex" },
        .label = "slug-shader",
    });
    r->text_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = text_shd,
        .layout = {
            .buffers[0].stride = sizeof(text_vert),
            .attrs = {
                [0] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 0 },
                [1] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 16 },
                [2] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 32 },
                [3] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 48 },
                [4] = { .format = SG_VERTEXFORMAT_FLOAT4, .offset = 64 },
            },
        },
        .colors[0].blend = blend,
        .label = "slug-pipeline",
    });

    r->smp_linear = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR, .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE, .max_anisotropy = 8 });
    r->smp_nearest = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST, .mipmap_filter = SG_FILTER_NEAREST,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });
    r->smp_text = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST, .mipmap_filter = SG_FILTER_NEAREST,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE });

    static const uint32_t white = 0xFFFFFFFFu;
    r->white_img = sg_make_image(&(sg_image_desc){ .width = 1, .height = 1, .pixel_format = SG_PIXELFORMAT_RGBA8,
                                                   .data = { .ptr = &white, .size = 4 } });
    r->white_view = sg_make_view(&(sg_view_desc){ .texture = { .image = r->white_img } });
}

static void *grow(void *p, int *alloc, int need, size_t elem) {
    if (need <= *alloc) return p;
    int na = *alloc ? *alloc : 1024;
    while (na < need) na *= 2;
    *alloc = na;
    return realloc(p, (size_t)na * elem);
}

static void r_begin(float lw, float lh, float dpi) {
    R.lw = lw; R.lh = lh; R.dpi = dpi;
    R.ui_n = R.tx_n = R.draw_n = 0;
    R.scissor_on = 0;
}

static void cur_scissor(int out[4]) {
    if (R.scissor_on) {
        out[0] = (int)floorf(R.scissor[0] * R.dpi); out[1] = (int)floorf(R.scissor[1] * R.dpi);
        out[2] = (int)ceilf(R.scissor[2] * R.dpi);  out[3] = (int)ceilf(R.scissor[3] * R.dpi);
    } else {
        out[0] = 0; out[1] = 0; out[2] = (int)ceilf(R.lw * R.dpi); out[3] = (int)ceilf(R.lh * R.dpi);
    }
}

/* start (or extend) a draw; batches only merge when state is identical */
static draw_t *r_draw(draw_kind kind, sg_view view, int sampler, float mode) {
    int sc[4]; cur_scissor(sc);
    if (R.draw_n > 0) {
        draw_t *d = &R.draws[R.draw_n - 1];
        int same_end = (kind == DRAW_UI) ? (d->first + d->count == R.ui_n) : (d->first + d->count == R.tx_n);
        if (d->kind == kind && same_end && d->view.id == view.id && d->sampler == sampler && d->mode == mode && d->chan == R.cur_chan &&
            d->sx == sc[0] && d->sy == sc[1] && d->sw == sc[2] && d->sh == sc[3])
            return d;
    }
    R.draws = (draw_t *)grow(R.draws, &R.draw_alloc, R.draw_n + 1, sizeof(draw_t));
    draw_t *d = &R.draws[R.draw_n++];
    d->kind = kind; d->first = (kind == DRAW_UI) ? R.ui_n : R.tx_n; d->count = 0;
    d->sx = sc[0]; d->sy = sc[1]; d->sw = sc[2]; d->sh = sc[3];
    d->view = view; d->sampler = sampler; d->mode = mode; d->chan = R.cur_chan;
    return d;
}

typedef struct { float r, g, b, a; } fcolor;
static fcolor to_premul(Clay_Color c) {
    float a = c.a / 255.f;
    return (fcolor){ c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a };
}

/* axis aligned quad; rad = tl, tr, bl, br (clay order) -> shader wants tl, tr, br, bl in v_rad.xyzw as (tl,tr,bl,br)
   shader picks: p.x<0: (p.y<0 ? x : z) ; else (p.y<0 ? y : w)  => x=tl, y=tr, z=bl, w=br  */
static void ui_quad(float x, float y, float w, float h, fcolor c, const float rad[4],
                    float u0, float v0, float u1, float v1, sg_view view, int sampler, float mode, float checker) {
    if (w <= 0.f || h <= 0.f) return;
    draw_t *d = r_draw(DRAW_UI, view, sampler, mode);
    R.ui_v = (ui_vert *)grow(R.ui_v, &R.ui_alloc, R.ui_n + 6, sizeof(ui_vert));
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hx = w * 0.5f, hy = h * 0.5f;
    float rr[4] = { rad ? rad[0] : 0.f, rad ? rad[1] : 0.f, rad ? rad[2] : 0.f, rad ? rad[3] : 0.f };
    if (checker > 0.f) rr[0] = -1.f;
    float px[4] = { x, x + w, x + w, x }, py[4] = { y, y, y + h, y + h };
    float pu[4] = { u0, u1, u1, u0 }, pv[4] = { v0, v0, v1, v1 };
    static const int idx[6] = { 0, 3, 1, 1, 3, 2 };
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        ui_vert *v = &R.ui_v[R.ui_n++];
        v->x = px[k]; v->y = py[k]; v->u = pu[k]; v->v = pv[k];
        v->r = c.r; v->g = c.g; v->b = c.b; v->a = c.a;
        v->cx = cx; v->cy = cy; v->hx = hx; v->hy = hy;
        v->rad[0] = rr[0]; v->rad[1] = rr[1]; v->rad[2] = rr[2]; v->rad[3] = rr[3];
    }
    d->count += 6;
}

static void draw_rect(Clay_BoundingBox b, Clay_Color col, Clay_CornerRadius cr) {
    float rad[4] = { cr.topLeft, cr.topRight, cr.bottomLeft, cr.bottomRight };
    ui_quad(b.x, b.y, b.width, b.height, to_premul(col), rad, 0, 0, 1, 1, R.white_view, 0, 0.f, 0.f);
}

static void draw_border(Clay_BoundingBox b, Clay_BorderRenderData *bd) {
    fcolor c = to_premul(bd->color);
    sg_view wv = R.white_view;
    float l = bd->width.left, rt = bd->width.right, t = bd->width.top, bt = bd->width.bottom;
    if (t  > 0) ui_quad(b.x, b.y, b.width, t, c, NULL, 0, 0, 1, 1, wv, 0, 0.f, 0.f);
    if (bt > 0) ui_quad(b.x, b.y + b.height - bt, b.width, bt, c, NULL, 0, 0, 1, 1, wv, 0, 0.f, 0.f);
    if (l  > 0) ui_quad(b.x, b.y + t, l, b.height - t - bt, c, NULL, 0, 0, 1, 1, wv, 0, 0.f, 0.f);
    if (rt > 0) ui_quad(b.x + b.width - rt, b.y + t, rt, b.height - t - bt, c, NULL, 0, 0, 1, 1, wv, 0, 0.f, 0.f);
}

static void draw_text(Clay_BoundingBox b, Clay_TextRenderData *t) {
    const font_t *f = &g_font;
    const char *s = t->stringContents.chars, *end = s + t->stringContents.length;
    float size = t->fontSize, spacing = t->letterSpacing;
    float baseline = b.y + (b.height - (f->ascent - f->descent) * size) * 0.5f + f->ascent * size;
    float pen = b.x;
    fcolor c = to_premul(t->textColor);
    draw_t *d = r_draw(DRAW_TEXT, f->curve_view, 0, 0.f);
    const float n = 0.70710678f;
    while (s < end) {
        int cp = utf8_next(&s, end);
        const cslug_glyph *g = font_glyph(f, cp);
        if (g->n_hbands > 0) {
            R.tx_v = (text_vert *)grow(R.tx_v, &R.tx_alloc, R.tx_n + 6, sizeof(text_vert));
            float ox0 = pen + g->x0 * size, ox1 = pen + g->x1 * size;
            float oy0 = baseline - g->y1 * size, oy1 = baseline - g->y0 * size;   /* top, bottom (screen) */
            uint32_t loc = g->glyph_band_texel;
            uint32_t info = (g->band_max_y << 16) | g->band_max_x;
            float locf, infof; memcpy(&locf, &loc, 4); memcpy(&infof, &info, 4);
            struct { float x, y, ex, ey, nx, ny; } c4[4] = {
                { ox0, oy0, g->x0, g->y1, -n, -n },   /* TL */
                { ox1, oy0, g->x1, g->y1,  n, -n },   /* TR */
                { ox1, oy1, g->x1, g->y0,  n,  n },   /* BR */
                { ox0, oy1, g->x0, g->y0, -n,  n },   /* BL */
            };
            static const int tri[6] = { 0, 3, 1, 1, 3, 2 };
            for (int i = 0; i < 6; i++) {
                text_vert *v = &R.tx_v[R.tx_n++];
                float *f20 = v->f;
                f20[0] = c4[tri[i]].x;  f20[1] = c4[tri[i]].y;  f20[2] = c4[tri[i]].nx; f20[3] = c4[tri[i]].ny;
                f20[4] = c4[tri[i]].ex; f20[5] = c4[tri[i]].ey; f20[6] = locf; f20[7] = infof;
                f20[8] = 1.f / size; f20[9] = 0.f; f20[10] = 0.f; f20[11] = -1.f / size;
                f20[12] = g->band_scale_x; f20[13] = g->band_scale_y; f20[14] = g->band_offset_x; f20[15] = g->band_offset_y;
                f20[16] = c.r; f20[17] = c.g; f20[18] = c.b; f20[19] = c.a;
            }
            d->count += 6;
        }
        pen += g->advance * size + spacing;
    }
}

static void r_end_and_draw(void) {
    renderer_t *r = &R;
    int fbw = sapp_width(), fbh = sapp_height();

    /* grow GPU buffers if needed */
    if (r->ui_n > r->ui_cap) {
        if (r->ui_buf.id) sg_destroy_buffer(r->ui_buf);
        r->ui_cap = r->ui_n * 2;
        r->ui_buf = sg_make_buffer(&(sg_buffer_desc){ .size = (size_t)r->ui_cap * sizeof(ui_vert),
                                   .usage = { .vertex_buffer = true, .write_transient = true }, .label = "ui-verts" });
    }
    if (r->tx_n > r->text_cap) {
        if (r->text_buf.id) sg_destroy_buffer(r->text_buf);
        r->text_cap = r->tx_n * 2;
        r->text_buf = sg_make_buffer(&(sg_buffer_desc){ .size = (size_t)r->text_cap * sizeof(text_vert),
                                     .usage = { .vertex_buffer = true, .write_transient = true }, .label = "text-verts" });
    }
    if (r->ui_n)
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { r->ui_v, (size_t)r->ui_n * sizeof(ui_vert) }, .dst.buffer = r->ui_buf });
    if (r->tx_n)
        sg_write_buffer_transient(&(sg_write_buffer_desc){ .src.data = { r->tx_v, (size_t)r->tx_n * sizeof(text_vert) }, .dst.buffer = r->text_buf });

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.08f, 0.08f, 0.09f, 1.f } } },
        .swapchain = sglue_swapchain(),
    });
    for (int i = 0; i < r->draw_n; i++) {
        draw_t *d = &r->draws[i];
        if (d->count == 0) continue;
        int sx = d->sx, sy = d->sy, sw = d->sw, sh = d->sh;
        if (sx < 0) { sw += sx; sx = 0; }
        if (sy < 0) { sh += sy; sy = 0; }
        if (sx + sw > fbw) sw = fbw - sx;
        if (sy + sh > fbh) sh = fbh - sy;
        if (sw <= 0 || sh <= 0) continue;
        if (d->kind == DRAW_UI) {
            sg_apply_pipeline(r->ui_pip);
            sg_apply_scissor_rect(sx, sy, sw, sh, true);
            sg_bindings b = {0};
            b.vertex_buffers[0] = r->ui_buf;
            b.vertex_buffer_offsets[0] = d->first * (int)sizeof(ui_vert);
            b.views[0] = d->view;
            b.samplers[0] = d->sampler ? r->smp_nearest : r->smp_linear;
            sg_apply_bindings(&b);
            ui_uniforms u = { { r->lw, r->lh, 0, 0 }, { d->mode, r->dpi, d->chan, 0 } };
            sg_apply_uniforms(0, &SG_RANGE(u));
            sg_draw(0, d->count, 1);
        } else {
            sg_apply_pipeline(r->text_pip);
            sg_apply_scissor_rect(sx, sy, sw, sh, true);
            sg_bindings b = {0};
            b.vertex_buffers[0] = r->text_buf;
            b.vertex_buffer_offsets[0] = d->first * (int)sizeof(text_vert);
            b.views[0] = g_font.curve_view;
            b.views[1] = g_font.band_view;
            b.samplers[0] = r->smp_text;
            sg_apply_bindings(&b);
            /* object space = logical px; map to NDC. rows are consumed as dot(row, (x, y, 0, 1)) */
            slug_uniforms u = {
                .transform = { 2.f / r->lw, 0, 0, -1.f,
                               0, -2.f / r->lh, 0, 1.f,
                               0, 0, 0, 0,
                               0, 0, 0, 1.f },
                .screen = { (float)fbw, (float)fbh, 0, 0 },
            };
            sg_apply_uniforms(0, &SG_RANGE(u));
            sg_draw(0, d->count, 1);
        }
    }
    sg_end_pass();
    sg_commit();
}

/* ------------------------------------------------------------------------------------------------
 * Image loading
 * ---------------------------------------------------------------------------------------------- */

#define MAX_FRAMES 4096

typedef struct {
    int w, h;                    /* original size */
    int nmip;                    /* mip levels on the GPU image */
    int base_mip;                /* mips dropped because of GPU size limit */
    int nframes;
    sg_image *img;               /* per frame */
    sg_view *view;               /* per frame, all mips */
    sg_view *mip_view;           /* frame 0: per-level views [nmip] */
    int *delay_ms;               /* per frame */
    float mode;                  /* shader mode */
    uint8_t *pixels;             /* RGBA8 level 0, frame 0 (for pixel readout), may be NULL */
    char format[96];             /* human readable */
    size_t file_size;
    int has_alpha;
} image_t;

typedef struct {
    int w, h, nmip;              /* nmip levels in data */
    sg_pixel_format fmt;
    uint8_t *data;               /* all mips tightly packed */
    size_t size;
    int nframes;
    uint8_t *frames;             /* rgba8 frames when animated (no mips): nframes * w*h*4 */
    int *delays;
    float mode;
    uint8_t *rgba;               /* level 0 rgba8 if available (owned by data when fmt rgba8) */
    char format[96];
    int has_alpha;
    int owns_data;
} decoded_t;

static void set_err(char *err, const char *msg) { snprintf(err, 256, "%s", msg); }

static size_t rgba_chain_size(int w, int h, int *nmip) {
    size_t total = 0; int n = 0;
    for (;;) { total += (size_t)w * h * 4; n++; if (w == 1 && h == 1) break; w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1; }
    *nmip = n;
    return total;
}

/* builds RGBA8 mip chain; level 0 must already be at data */
static void rgba_build_mips(uint8_t *data, int w, int h) {
    uint8_t *src = data;
    for (;;) {
        if (w == 1 && h == 1) break;
        int nw = w > 1 ? w >> 1 : 1, nh = h > 1 ? h >> 1 : 1;
        uint8_t *dst = src + (size_t)w * h * 4;
        for (int y = 0; y < nh; y++) {
            int y0 = y * 2, y1 = (y0 + 1 < h) ? y0 + 1 : y0;
            for (int x = 0; x < nw; x++) {
                int x0 = x * 2, x1 = (x0 + 1 < w) ? x0 + 1 : x0;
                const uint8_t *p00 = src + ((size_t)y0 * w + x0) * 4, *p10 = src + ((size_t)y0 * w + x1) * 4;
                const uint8_t *p01 = src + ((size_t)y1 * w + x0) * 4, *p11 = src + ((size_t)y1 * w + x1) * 4;
                /* alpha-weighted average avoids dark fringes around transparent texels */
                float a0 = p00[3], a1 = p10[3], a2 = p01[3], a3 = p11[3];
                float asum = a0 + a1 + a2 + a3;
                uint8_t *o = dst + ((size_t)y * nw + x) * 4;
                if (asum > 0.f) {
                    for (int c = 0; c < 3; c++)
                        o[c] = (uint8_t)((p00[c] * a0 + p10[c] * a1 + p01[c] * a2 + p11[c] * a3) / asum + 0.5f);
                } else {
                    for (int c = 0; c < 3; c++) o[c] = (uint8_t)((p00[c] + p10[c] + p01[c] + p11[c] + 2) / 4);
                }
                o[3] = (uint8_t)((a0 + a1 + a2 + a3 + 2.f) / 4.f);
            }
        }
        src = dst; w = nw; h = nh;
    }
}

static int scan_alpha(const uint8_t *rgba, size_t npix) {
    for (size_t i = 0; i < npix; i++) if (rgba[i * 4 + 3] != 255) return 1;
    return 0;
}

static float srgb_enc(float v) {
    v = clampf(v, 0.f, 1.f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.f / 2.4f) - 0.055f;
}
static uint8_t f2b(float v) { return (uint8_t)(clampf(v, 0.f, 1.f) * 255.f + 0.5f); }
static float half_to_float(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 0x1F, m = h & 0x3FF;
    float v;
    if (e == 0) v = ldexpf((float)m, -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = ldexpf((float)(m + 1024), (int)e - 25);
    return s ? -v : v;
}

/* wrap tightly-packed RGBA8 level 0 into a decoded_t with mip chain. takes ownership of `rgba` */
static void decoded_from_rgba(decoded_t *d, uint8_t *rgba, int w, int h) {
    int nmip; size_t total = rgba_chain_size(w, h, &nmip);
    uint8_t *buf = (uint8_t *)malloc(total);
    memcpy(buf, rgba, (size_t)w * h * 4);
    free(rgba);
    rgba_build_mips(buf, w, h);
    d->w = w; d->h = h; d->nmip = nmip; d->fmt = SG_PIXELFORMAT_RGBA8; d->data = buf; d->size = total;
    d->rgba = buf; d->owns_data = 1; d->nframes = 1; d->mode = 0.f;
    d->has_alpha = scan_alpha(buf, (size_t)w * h);
}

static int decode_dds(const uint8_t *file, size_t fsize, decoded_t *d, char *err) {
    TinyDDS_File dds; TinyDDS_Init(&dds);
    TinyDDS_Result res = TinyDDS_LoadMemory(&dds, file, fsize);
    if (res != TinyDDS_Success) { snprintf(err, 256, "DDS: %s", TinyDDS_ResultString(res)); TinyDDS_Destroy(&dds); return 0; }
    TinyDDS_DXGIFormat f = TinyDDS_GetFormat(&dds);
    int w = (int)TinyDDS_GetWidth(&dds), h = (int)TinyDDS_GetHeight(&dds), mips = (int)TinyDDS_GetMipCount(&dds);
    if (mips < 1) mips = 1;
    const char *fname = NULL;
    sg_pixel_format gpu = SG_PIXELFORMAT_NONE; float mode = 0.f;
    switch (f) {
        case TinyDDS_DXGIFormat_BC1_Typeless: case TinyDDS_DXGIFormat_BC1_UNorm: case TinyDDS_DXGIFormat_BC1_UNorm_SRGB:
            gpu = SG_PIXELFORMAT_BC1_RGBA; fname = "BC1"; break;
        case TinyDDS_DXGIFormat_BC2_Typeless: case TinyDDS_DXGIFormat_BC2_UNorm: case TinyDDS_DXGIFormat_BC2_UNorm_SRGB:
            gpu = SG_PIXELFORMAT_BC2_RGBA; fname = "BC2"; break;
        case TinyDDS_DXGIFormat_BC3_Typeless: case TinyDDS_DXGIFormat_BC3_UNorm: case TinyDDS_DXGIFormat_BC3_UNorm_SRGB:
            gpu = SG_PIXELFORMAT_BC3_RGBA; fname = "BC3"; break;
        case TinyDDS_DXGIFormat_BC4_Typeless: case TinyDDS_DXGIFormat_BC4_UNorm:
            gpu = SG_PIXELFORMAT_BC4_R; fname = "BC4"; mode = 1.f; break;
        case TinyDDS_DXGIFormat_BC5_Typeless: case TinyDDS_DXGIFormat_BC5_UNorm:
            gpu = SG_PIXELFORMAT_BC5_RG; fname = "BC5"; mode = 2.f; break;
        case TinyDDS_DXGIFormat_BC6H_Typeless: case TinyDDS_DXGIFormat_BC6H_UF16:
            gpu = SG_PIXELFORMAT_BC6H_RGBUF; fname = "BC6H"; mode = 3.f; break;
        case TinyDDS_DXGIFormat_BC6H_SF16:
            gpu = SG_PIXELFORMAT_BC6H_RGBF; fname = "BC6H (signed)"; mode = 3.f; break;
        case TinyDDS_DXGIFormat_BC7_Typeless: case TinyDDS_DXGIFormat_BC7_UNorm: case TinyDDS_DXGIFormat_BC7_UNorm_SRGB:
            gpu = SG_PIXELFORMAT_BC7_RGBA; fname = "BC7"; break;
        default: break;
    }
    int ok = 0;
    if (gpu != SG_PIXELFORMAT_NONE) {
        if (!sg_query_pixelformat(gpu).sample) { snprintf(err, 256, "DDS: %s is not supported by this GPU/driver", fname); goto done; }
        size_t total = 0;
        for (int m = 0; m < mips; m++) { const TinyDDS_ImageData *id = TinyDDS_GetImageData(&dds, (uint32_t)m, 0);
            if (!id) { set_err(err, "DDS: missing mip data"); goto done; }
            uint32_t nb, rb, nr; TinyDDS_GetImageInfo(id->m_width, id->m_height, f, &nb, &rb, &nr); total += nb; }
        uint8_t *buf = (uint8_t *)malloc(total), *p = buf;
        for (int m = 0; m < mips; m++) { const TinyDDS_ImageData *id = TinyDDS_GetImageData(&dds, (uint32_t)m, 0);
            uint32_t nb, rb, nr; TinyDDS_GetImageInfo(id->m_width, id->m_height, f, &nb, &rb, &nr);
            memcpy(p, id->m_mem, nb); p += nb; }
        d->w = w; d->h = h; d->nmip = mips; d->fmt = gpu; d->data = buf; d->size = total; d->owns_data = 1;
        d->nframes = 1; d->mode = mode; d->has_alpha = (gpu == SG_PIXELFORMAT_BC1_RGBA || gpu == SG_PIXELFORMAT_BC2_RGBA ||
                                                        gpu == SG_PIXELFORMAT_BC3_RGBA || gpu == SG_PIXELFORMAT_BC7_RGBA);
        snprintf(d->format, sizeof d->format, "DDS %s%s%s", fname, mips > 1 ? ", mips " : "", "");
        if (mips > 1) snprintf(d->format, sizeof d->format, "DDS %s, %d mips", fname, mips);
        else snprintf(d->format, sizeof d->format, "DDS %s", fname);
        ok = 1; goto done;
    }

    /* uncompressed -> RGBA8 (mip 0 only, we regenerate the chain) */
    {
        const TinyDDS_ImageData *id = TinyDDS_GetImageData(&dds, 0, 0);
        if (!id) { set_err(err, "DDS: no image data"); goto done; }
        uint8_t *rgba = (uint8_t *)malloc((size_t)w * h * 4);
        const char *nm = NULL;
        for (int y = 0; y < h; y++) {
            const uint8_t *row = (const uint8_t *)id->m_mem + (size_t)y * id->m_memPitch;
            uint8_t *o = rgba + (size_t)y * w * 4;
            for (int x = 0; x < w; x++, o += 4) {
                switch (f) {
                    case TinyDDS_DXGIFormat_R8G8B8A8_UNorm: case TinyDDS_DXGIFormat_R8G8B8A8_UNorm_SRGB: case TinyDDS_DXGIFormat_R8G8B8A8_Typeless:
                        memcpy(o, row + x * 4, 4); nm = "R8G8B8A8"; break;
                    case TinyDDS_DXGIFormat_B8G8R8A8_UNorm: case TinyDDS_DXGIFormat_B8G8R8A8_UNorm_SRGB: case TinyDDS_DXGIFormat_B8G8R8A8_Typeless: {
                        const uint8_t *s = row + x * 4; o[0] = s[2]; o[1] = s[1]; o[2] = s[0]; o[3] = s[3]; nm = "B8G8R8A8"; break; }
                    case TinyDDS_DXGIFormat_B8G8R8X8_UNorm: case TinyDDS_DXGIFormat_B8G8R8X8_UNorm_SRGB: case TinyDDS_DXGIFormat_B8G8R8X8_Typeless: {
                        const uint8_t *s = row + x * 4; o[0] = s[2]; o[1] = s[1]; o[2] = s[0]; o[3] = 255; nm = "B8G8R8X8"; break; }
                    case TinyDDS_DXGIFormat_R8_UNorm: o[0] = o[1] = o[2] = row[x]; o[3] = 255; nm = "R8"; break;
                    case TinyDDS_DXGIFormat_A8_UNorm: o[0] = o[1] = o[2] = 255; o[3] = row[x]; nm = "A8"; break;
                    case TinyDDS_DXGIFormat_R8G8_UNorm: o[0] = row[x * 2]; o[1] = row[x * 2 + 1]; o[2] = 0; o[3] = 255; nm = "R8G8"; break;
                    case TinyDDS_DXGIFormat_B5G6R5_UNorm: { uint16_t v; memcpy(&v, row + x * 2, 2);
                        o[0] = (uint8_t)(((v >> 11) & 31) * 255 / 31); o[1] = (uint8_t)(((v >> 5) & 63) * 255 / 63); o[2] = (uint8_t)((v & 31) * 255 / 31); o[3] = 255; nm = "B5G6R5"; break; }
                    case TinyDDS_DXGIFormat_B5G5R5A1_UNorm: { uint16_t v; memcpy(&v, row + x * 2, 2);
                        o[0] = (uint8_t)(((v >> 10) & 31) * 255 / 31); o[1] = (uint8_t)(((v >> 5) & 31) * 255 / 31); o[2] = (uint8_t)((v & 31) * 255 / 31); o[3] = (v >> 15) ? 255 : 0; nm = "B5G5R5A1"; break; }
                    case TinyDDS_DXGIFormat_B4G4R4A4_UNorm: { uint16_t v; memcpy(&v, row + x * 2, 2);
                        o[0] = (uint8_t)(((v >> 8) & 15) * 17); o[1] = (uint8_t)(((v >> 4) & 15) * 17); o[2] = (uint8_t)((v & 15) * 17); o[3] = (uint8_t)(((v >> 12) & 15) * 17); nm = "B4G4R4A4"; break; }
                    case TinyDDS_DXGIFormat_R10G10B10A2_UNorm: { uint32_t v; memcpy(&v, row + x * 4, 4);
                        o[0] = (uint8_t)((v & 1023) * 255 / 1023); o[1] = (uint8_t)(((v >> 10) & 1023) * 255 / 1023);
                        o[2] = (uint8_t)(((v >> 20) & 1023) * 255 / 1023); o[3] = (uint8_t)((v >> 30) * 85); nm = "R10G10B10A2"; break; }
                    case TinyDDS_DXGIFormat_R16G16B16A16_UNorm: { const uint16_t *s = (const uint16_t *)(row + x * 8);
                        for (int c = 0; c < 4; c++) o[c] = (uint8_t)(s[c] >> 8); nm = "R16G16B16A16"; break; }
                    case TinyDDS_DXGIFormat_R16G16B16A16_Float: { const uint16_t *s = (const uint16_t *)(row + x * 8);
                        for (int c = 0; c < 3; c++) o[c] = f2b(srgb_enc(half_to_float(s[c])));
                        o[3] = f2b(half_to_float(s[3])); nm = "R16G16B16A16F"; break; }
                    case TinyDDS_DXGIFormat_R32G32B32A32_Float: { const float *s = (const float *)(row + x * 16);
                        for (int c = 0; c < 3; c++) o[c] = f2b(srgb_enc(s[c]));
                        o[3] = f2b(s[3]); nm = "R32G32B32A32F"; break; }
                    case TinyDDS_DXGIFormat_R32G32B32_Float: { const float *s = (const float *)(row + x * 12);
                        for (int c = 0; c < 3; c++) o[c] = f2b(srgb_enc(s[c]));
                        o[3] = 255; nm = "R32G32B32F"; break; }
                    case TinyDDS_DXGIFormat_R16_UNorm: { uint16_t v; memcpy(&v, row + x * 2, 2); o[0] = o[1] = o[2] = (uint8_t)(v >> 8); o[3] = 255; nm = "R16"; break; }
                    case TinyDDS_DXGIFormat_R32_Float: { float v; memcpy(&v, row + x * 4, 4); o[0] = o[1] = o[2] = f2b(srgb_enc(v)); o[3] = 255; nm = "R32F"; break; }
                    default: free(rgba); snprintf(err, 256, "DDS: unsupported DXGI format %d", (int)f); goto done;
                }
            }
        }
        decoded_from_rgba(d, rgba, w, h);
        snprintf(d->format, sizeof d->format, "DDS %s%s", nm, TinyDDS_IsCubemap(&dds) ? " cubemap (+X face)" : "");
        ok = 1;
    }
done:
    TinyDDS_Destroy(&dds);
    return ok;
}

static int decode_file(const char *path, decoded_t *d, size_t *fsize_out, char *err) {
    memset(d, 0, sizeof *d);
    size_t fsize = 0;
    uint8_t *file = read_file(path, &fsize);
    if (!file) { set_err(err, "cannot read file"); return 0; }
    *fsize_out = fsize;
    int ok = 0;

    if (fsize >= 4 && memcmp(file, "DDS ", 4) == 0) {
        ok = decode_dds(file, fsize, d, err);
    } else if (basis_is_supported(file, fsize)) {
        int w, h, levels, alpha; const char *kind = "Basis", *e = "basis error"; unsigned char *rgba = NULL;
        if (basis_transcode_rgba(file, fsize, 0, &w, &h, &levels, &alpha, &kind, &rgba, &e)) {
            decoded_from_rgba(d, rgba, w, h);   /* takes ownership of the malloc'd transcoder output */
            snprintf(d->format, sizeof d->format, "%s, %d level%s", kind, levels, levels == 1 ? "" : "s");
            d->has_alpha = alpha;
            ok = 1;
        } else set_err(err, e);
    } else if (stbi_is_hdr_from_memory(file, (int)fsize)) {
        int w, h, c;
        float *f = stbi_loadf_from_memory(file, (int)fsize, &w, &h, &c, 4);
        if (f) {
            uint8_t *rgba = (uint8_t *)malloc((size_t)w * h * 4);
            for (size_t i = 0; i < (size_t)w * h; i++) {
                for (int k = 0; k < 3; k++) rgba[i * 4 + k] = f2b(srgb_enc(f[i * 4 + k]));
                rgba[i * 4 + 3] = 255;
            }
            stbi_image_free(f);
            decoded_from_rgba(d, rgba, w, h);
            snprintf(d->format, sizeof d->format, "Radiance HDR (tonemapped: clamp + sRGB)");
            ok = 1;
        } else set_err(err, stbi_failure_reason());
    } else if (fsize > 6 && memcmp(file, "GIF8", 4) == 0) {
        int *delays = NULL, w, h, frames, c;
        uint8_t *px = stbi_load_gif_from_memory(file, (int)fsize, &delays, &w, &h, &frames, &c, 4);
        if (px && frames > 1) {
            if (frames > MAX_FRAMES) frames = MAX_FRAMES;
            d->w = w; d->h = h; d->nmip = 1; d->fmt = SG_PIXELFORMAT_RGBA8; d->nframes = frames;
            d->frames = px; d->delays = delays; d->mode = 0.f;
            d->rgba = px; d->has_alpha = 1;
            snprintf(d->format, sizeof d->format, "GIF, %d frames", frames);
            ok = 1;
        } else if (px) {
            if (delays) stbi_image_free(delays);
            decoded_from_rgba(d, px, w, h);   /* stb allocation is malloc based */
            snprintf(d->format, sizeof d->format, "GIF");
            ok = 1;
        } else set_err(err, stbi_failure_reason());
    } else {
        int w, h, c;
        uint8_t *px = stbi_load_from_memory(file, (int)fsize, &w, &h, &c, 4);
        if (px) {
            const char *nm = "image";
            if (fsize > 8 && memcmp(file, "\x89PNG", 4) == 0) nm = "PNG";
            else if (fsize > 2 && file[0] == 0xFF && file[1] == 0xD8) nm = "JPEG";
            else if (fsize > 2 && file[0] == 'B' && file[1] == 'M') nm = "BMP";
            else if (fsize > 4 && memcmp(file, "8BPS", 4) == 0) nm = "PSD";
            else if (fsize > 2 && file[0] == 'P' && (file[1] >= '1' && file[1] <= '6')) nm = "PNM";
            else if (has_ext(path, ".tga")) nm = "TGA";
            else if (has_ext(path, ".pic")) nm = "PIC";
            decoded_from_rgba(d, px, w, h);
            snprintf(d->format, sizeof d->format, "%s, %d channel%s", nm, c, c == 1 ? "" : "s");
            ok = 1;
        } else set_err(err, stbi_failure_reason());
    }
    free(file);
    return ok;
}

static void image_destroy(image_t *im) {
    if (!im->img) return;
    for (int i = 0; i < im->nframes; i++) { sg_destroy_view(im->view[i]); sg_destroy_image(im->img[i]); }
    if (im->mip_view) for (int i = 0; i < im->nmip; i++) sg_destroy_view(im->mip_view[i]);
    free(im->img); free(im->view); free(im->mip_view); free(im->delay_ms); free(im->pixels);
    memset(im, 0, sizeof *im);
}

static size_t mip_offset(sg_pixel_format fmt, int w, int h, int level) {
    size_t off = 0;
    for (int i = 0; i < level; i++) { off += (size_t)sg_query_surface_pitch(fmt, w, h, 1); w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1; }
    return off;
}

static int image_upload(decoded_t *d, image_t *im, size_t fsize, char *err) {
    memset(im, 0, sizeof *im);
    int maxsz = sg_query_limits().max_image_size_2d;
    int drop = 0, w = d->w, h = d->h;
    while ((w > maxsz || h > maxsz) && drop < d->nmip - 1) { drop++; w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1; }
    if (w > maxsz || h > maxsz) { snprintf(err, 256, "image %dx%d exceeds GPU limit %d", d->w, d->h, maxsz); return 0; }

    im->w = d->w; im->h = d->h; im->base_mip = drop; im->nframes = d->nframes; im->mode = d->mode;
    im->file_size = fsize; im->has_alpha = d->has_alpha;
    snprintf(im->format, sizeof im->format, "%s", d->format);
    im->img = (sg_image *)calloc((size_t)im->nframes, sizeof(sg_image));
    im->view = (sg_view *)calloc((size_t)im->nframes, sizeof(sg_view));
    im->delay_ms = (int *)calloc((size_t)im->nframes, sizeof(int));

    if (d->nframes > 1) {
        size_t fr = (size_t)d->w * d->h * 4;
        for (int i = 0; i < d->nframes; i++) {
            im->img[i] = sg_make_image(&(sg_image_desc){ .width = d->w, .height = d->h, .pixel_format = SG_PIXELFORMAT_RGBA8,
                                       .data = { .ptr = d->frames + fr * i, .size = fr } });
            im->view[i] = sg_make_view(&(sg_view_desc){ .texture = { .image = im->img[i] } });
            int dl = d->delays ? d->delays[i] : 100;
            im->delay_ms[i] = dl < 20 ? 100 : dl;
        }
        im->nmip = 1;
    } else {
        int nmip = d->nmip - drop;
        size_t off = mip_offset(d->fmt, d->w, d->h, drop);
        im->nmip = nmip;
        im->img[0] = sg_make_image(&(sg_image_desc){ .width = w, .height = h, .num_mipmaps = nmip, .pixel_format = d->fmt,
                                   .data = { .ptr = d->data + off, .size = d->size - off } });
        im->view[0] = sg_make_view(&(sg_view_desc){ .texture = { .image = im->img[0] } });
        im->mip_view = (sg_view *)calloc((size_t)nmip, sizeof(sg_view));
        for (int m = 0; m < nmip; m++)
            im->mip_view[m] = sg_make_view(&(sg_view_desc){ .texture = { .image = im->img[0], .mip_levels = { .base = m, .count = 1 } } });
    }
    if (sg_query_image_state(im->img[0]) != SG_RESOURCESTATE_VALID) {
        set_err(err, "GPU image creation failed");
        image_destroy(im);
        return 0;
    }
    if (d->fmt == SG_PIXELFORMAT_RGBA8 && d->rgba && drop == 0) {
        im->pixels = (uint8_t *)malloc((size_t)d->w * d->h * 4);
        memcpy(im->pixels, d->rgba, (size_t)d->w * d->h * 4);
    }
    return 1;
}

static void decoded_free(decoded_t *d) {
    if (d->frames) { stbi_image_free(d->frames); if (d->delays) stbi_image_free(d->delays); }
    else if (d->owns_data) free(d->data);
}

/* ------------------------------------------------------------------------------------------------
 * Viewer state
 * ---------------------------------------------------------------------------------------------- */

typedef enum { FILTER_AUTO = 0, FILTER_LINEAR, FILTER_NEAREST } filter_mode;
typedef enum { BG_CHECKER = 0, BG_DARK, BG_LIGHT, BG_BLACK, BG_COUNT } bg_mode;

typedef enum {
    ACT_NONE = 0, ACT_PREV, ACT_NEXT, ACT_FIT, ACT_100, ACT_ZOOM_IN, ACT_ZOOM_OUT, ACT_INFO, ACT_BG, ACT_FILTER, ACT_MIP, ACT_COMP,
} action_t;

static const struct { const char *id; const char *label; action_t act; } BUTTONS[] = {
    { "btn_prev", "<", ACT_PREV }, { "btn_next", ">", ACT_NEXT },
    { "btn_fit", "Fit", ACT_FIT }, { "btn_100", "1:1", ACT_100 },
    { "btn_zout", "-", ACT_ZOOM_OUT }, { "btn_zin", "+", ACT_ZOOM_IN },
    { "btn_bg", "BG", ACT_BG }, { "btn_filter", "Filter", ACT_FILTER }, { "btn_info", "Info", ACT_INFO }, { "btn_comp", "Compress", ACT_COMP },
};
#define N_BUTTONS ((int)(sizeof BUTTONS / sizeof BUTTONS[0]))

typedef struct {
    char **files; int nfiles, cur;       /* sibling images in directory */
    char *dir;                           /* directory with trailing separator, or "" */
    char path[1024];
    image_t img;
    int loaded;
    char error[256];

    float zoom; float pan_x, pan_y; int fit;
    int frame; float frame_t; int playing;
    int mip_view;                        /* -1 = all */
    int chan;                            /* 0 rgb(a), 1..4 = R G B A */
    filter_mode filter; bg_mode bg; int show_info;

    float mouse_x, mouse_y; int mouse_down; int dragging; float drag_sx, drag_sy, drag_ox, drag_oy; double last_click;
    Clay_BoundingBox viewer;             /* from last layout */
    Clay_Context *clay;
    float status_flash;
} app_t;

static app_t A;

static void free_file_list(void) {
    for (int i = 0; i < A.nfiles; i++) free(A.files[i]);
    free(A.files); A.files = NULL; A.nfiles = 0; A.cur = 0;
    free(A.dir); A.dir = NULL;
}

static void view_reset(void) { A.fit = 1; A.zoom = 1.f; A.pan_x = A.pan_y = 0.f; }

static void scan_directory(const char *path) {
    free_file_list();
    const char *base = path_basename(path);
    size_t dlen = (size_t)(base - path);
    A.dir = (char *)malloc(dlen + 1);
    memcpy(A.dir, path, dlen); A.dir[dlen] = 0;

    char *pat = (char *)malloc(dlen + 3);
    memcpy(pat, path, dlen); strcpy(pat + dlen, "*");
    wchar_t *wpat = utf8_to_wide(pat);
    free(pat);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wpat, &fd);
    free(wpat);
    int cap = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            char *name = wide_to_utf8(fd.cFileName);
            if (supported_name(name)) {
                if (A.nfiles == cap) { cap = cap ? cap * 2 : 64; A.files = (char **)realloc(A.files, (size_t)cap * sizeof(char *)); }
                A.files[A.nfiles++] = name;
            } else free(name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (A.nfiles > 1) qsort(A.files, (size_t)A.nfiles, sizeof(char *), cmp_names);
    for (int i = 0; i < A.nfiles; i++) if (_stricmp(A.files[i], base) == 0) { A.cur = i; break; }
}

static void update_title(void) {
    char t[1200];
    if (A.loaded) snprintf(t, sizeof t, "%s - Pitchuragi", path_basename(A.path));
    else snprintf(t, sizeof t, "Pitchuragi");
    sapp_set_window_title(t);
}

static void load_path(const char *path) {
    decoded_t d; size_t fsize = 0; char err[256] = {0};
    image_t im; memset(&im, 0, sizeof im);
    if (decode_file(path, &d, &fsize, err)) {
        int ok = image_upload(&d, &im, fsize, err);
        decoded_free(&d);
        if (ok) {
            image_destroy(&A.img);
            A.img = im; A.loaded = 1; A.error[0] = 0;
            snprintf(A.path, sizeof A.path, "%s", path);
            A.frame = 0; A.frame_t = 0.f; A.playing = 1; A.mip_view = -1;
            view_reset();
            update_title();
            return;
        }
    }
    snprintf(A.error, sizeof A.error, "%s: %s", path_basename(path), err);
    fprintf(stderr, "load failed: %s (%s)\n", path, err);
}

static void open_path(const char *path) {
    scan_directory(path);
    load_path(path);
}

static void step_file(int dir) {
    if (A.nfiles < 2) return;
    int start = A.cur;
    for (int tries = 0; tries < A.nfiles; tries++) {
        A.cur = (A.cur + dir + A.nfiles) % A.nfiles;
        size_t n = strlen(A.dir) + strlen(A.files[A.cur]) + 1;
        char *p = (char *)malloc(n);
        snprintf(p, n, "%s%s", A.dir, A.files[A.cur]);
        load_path(p);
        free(p);
        if (!A.error[0]) return;
    }
    A.cur = start;
}

static void jump_file(int idx) {
    if (A.nfiles == 0) return;
    A.cur = idx < 0 ? 0 : (idx >= A.nfiles ? A.nfiles - 1 : idx);
    size_t n = strlen(A.dir) + strlen(A.files[A.cur]) + 1;
    char *p = (char *)malloc(n);
    snprintf(p, n, "%s%s", A.dir, A.files[A.cur]);
    load_path(p);
    free(p);
}

/* current displayed image size in px (at 100%) */
static void disp_size(float *w, float *h) {
    int m = A.mip_view;
    if (m >= 0 && m < A.img.nmip + A.img.base_mip) {
        int lw = A.img.w, lh = A.img.h;
        for (int i = 0; i < m + 0; i++) { lw = lw > 1 ? lw >> 1 : 1; lh = lh > 1 ? lh >> 1 : 1; }
        *w = (float)lw; *h = (float)lh;
    } else { *w = (float)A.img.w; *h = (float)A.img.h; }
}

static float fit_zoom(void) {
    float iw, ih; disp_size(&iw, &ih);
    if (iw <= 0 || ih <= 0) return 1.f;
    float vw = maxf(A.viewer.width - 16.f, 16.f), vh = maxf(A.viewer.height - 16.f, 16.f);
    return minf(vw / iw, vh / ih);
}

static void zoom_at(float factor, float ax, float ay) {
    if (!A.loaded) return;
    if (A.fit) { A.zoom = fit_zoom(); A.fit = 0; }
    float nz = clampf(A.zoom * factor, 0.01f, 256.f);
    float k = nz / A.zoom;
    float vcx = A.viewer.x + A.viewer.width * 0.5f, vcy = A.viewer.y + A.viewer.height * 0.5f;
    A.pan_x = (ax - vcx) - ((ax - vcx) - A.pan_x) * k;
    A.pan_y = (ay - vcy) - ((ay - vcy) - A.pan_y) * k;
    A.zoom = nz;
}

static void comp_toggle(void);
static void do_action(action_t a) {
    float cx = A.viewer.x + A.viewer.width * 0.5f, cy = A.viewer.y + A.viewer.height * 0.5f;
    switch (a) {
        case ACT_PREV: step_file(-1); break;
        case ACT_NEXT: step_file(+1); break;
        case ACT_FIT: view_reset(); break;
        case ACT_100: if (A.loaded) { A.fit = 0; A.zoom = 1.f; A.pan_x = A.pan_y = 0.f; } break;
        case ACT_ZOOM_IN: zoom_at(1.25f, cx, cy); break;
        case ACT_ZOOM_OUT: zoom_at(1.f / 1.25f, cx, cy); break;
        case ACT_INFO: A.show_info = !A.show_info; break;
        case ACT_BG: A.bg = (bg_mode)((A.bg + 1) % BG_COUNT); break;
        case ACT_FILTER: A.filter = (filter_mode)((A.filter + 1) % 3); break;
        case ACT_MIP: break;
        case ACT_COMP: comp_toggle(); break;
        default: break;
    }
}

/* ------------------------------------------------------------------------------------------------
 * Compressor: PNG/JPG/... -> Basis Universal .ktx2 (runs on a worker thread, optionally for the whole folder)
 * ---------------------------------------------------------------------------------------------- */

typedef struct { const char *name; int btf; int zstd; } comp_fmt;
static const comp_fmt COMP_FMTS[] = {
    { "ETC1S (smallest)", BTF_ETC1S, 0 },
    { "UASTC 4x4 (best quality)", BTF_UASTC_LDR_4X4, 1 },
    { "XUASTC 4x4", BTF_XUASTC_LDR_4X4, 0 },
    { "XUASTC 6x6", BTF_XUASTC_LDR_6X6, 0 },
    { "XUASTC 8x8 (small)", BTF_XUASTC_LDR_8X8, 0 },
};
#define N_COMP_FMTS ((int)(sizeof COMP_FMTS / sizeof COMP_FMTS[0]))
static const int COMP_SCALES[] = { 100, 75, 50, 25 };
#define N_COMP_SCALES 4
#define N_COMP_ROWS 7

typedef struct {
    int fmt, quality, effort, scale, mips, srgb;
    char **paths; int n;
} comp_job;

typedef struct {
    int open, fmt, quality, effort, scale, mips, srgb, folder;
    HANDLE thread; volatile LONG state;        /* 0 idle, 1 running, 2 done, 3 failed */
    volatile LONG done_n, total_n;
    char msg[400]; char result_path[1024];
    comp_job *job;
} comp_t;

static comp_t C = { .fmt = 3, .quality = 75, .effort = 2, .scale = 0, .mips = 1, .srgb = 1 };

static void comp_toggle(void) { C.open = !C.open; }

static int is_stb_name(const char *n) {
    return supported_name(n) && !has_ext(n, ".dds") && !has_ext(n, ".basis") && !has_ext(n, ".ktx2");
}

static void make_out_path(const char *in, char *out, size_t cap) {
    snprintf(out, cap, "%s", in);
    char *dot = strrchr(out, '.');
    char *sep = strrchr(out, '\\'); char *sep2 = strrchr(out, '/');
    if (sep2 > sep) sep = sep2;
    if (dot && (!sep || dot > sep)) *dot = 0;
    size_t l = strlen(out);
    snprintf(out + l, cap - l, ".ktx2");
}

static int write_file_u8(const char *path, const void *data, size_t n) {
    wchar_t *wp = utf8_to_wide(path);
    FILE *f = _wfopen(wp, L"wb");
    free(wp);
    if (!f) return 0;
    int ok = fwrite(data, 1, n, f) == n;
    fclose(f);
    return ok;
}

static DWORD WINAPI comp_thread(LPVOID arg) {
    comp_job *j = (comp_job *)arg;
    DWORD t0 = GetTickCount();
    size_t tot_in = 0, tot_out = 0; int ok_n = 0;
    char err[256] = {0}, first_err[300] = {0};
    bu_init();
    for (int i = 0; i < j->n; i++) {
        decoded_t d; size_t fsize = 0;
        if (!decode_file(j->paths[i], &d, &fsize, err) || d.fmt != SG_PIXELFORMAT_RGBA8 || !d.rgba) {
            if (!first_err[0]) snprintf(first_err, sizeof first_err, "%s: %s", path_basename(j->paths[i]), err[0] ? err : "unsupported");
            decoded_free(&d); InterlockedIncrement(&C.done_n); continue;
        }
        int w = d.w, h = d.h;
        const uint8_t *src = d.rgba; uint8_t *scaled = NULL;
        int pct = COMP_SCALES[j->scale];
        if (pct < 100) {
            int nw = w * pct / 100, nh = h * pct / 100;
            if (nw < 1) nw = 1;
            if (nh < 1) nh = 1;
            scaled = (uint8_t *)malloc((size_t)nw * nh * 4);
            if (j->srgb) stbir_resize_uint8_srgb(src, w, h, w * 4, scaled, nw, nh, nw * 4, 4, 3, 0);
            else stbir_resize_uint8(src, w, h, w * 4, scaled, nw, nh, nw * 4, 4);
            src = scaled; w = nw; h = nh;
        }
        uint64_t cp = bu_new_comp_params();
        uint64_t ofs = bu_alloc((uint64_t)w * h * 4);
        int ok = 0;
        if (cp && ofs) {
            memcpy((void *)(uintptr_t)ofs, src, (size_t)w * h * 4);
            if (bu_comp_params_set_image_rgba32(cp, 0, ofs, (uint32_t)w, (uint32_t)h, (uint32_t)w * 4)) {
                uint64_t flags = BU_COMP_FLAGS_THREADED | BU_COMP_FLAGS_KTX2_OUTPUT;
                if (COMP_FMTS[j->fmt].zstd) flags |= BU_COMP_FLAGS_KTX2_UASTC_ZSTD;
                if (j->srgb) flags |= BU_COMP_FLAGS_SRGB;
                if (j->mips) flags |= BU_COMP_FLAGS_GEN_MIPS_CLAMP;
                if (bu_compress_texture(cp, (uint32_t)COMP_FMTS[j->fmt].btf, j->quality, j->effort, flags, 0.f)) {
                    uint64_t sz = bu_comp_params_get_comp_data_size(cp);
                    void *data = (void *)(uintptr_t)bu_comp_params_get_comp_data_ofs(cp);
                    char out[1024]; make_out_path(j->paths[i], out, sizeof out);
                    if (sz && data && write_file_u8(out, data, (size_t)sz)) {
                        ok = 1; tot_in += fsize; tot_out += (size_t)sz; ok_n++;
                        snprintf(C.result_path, sizeof C.result_path, "%s", out);
                    }
                }
            }
        }
        if (!ok && !first_err[0]) snprintf(first_err, sizeof first_err, "%s: compression failed", path_basename(j->paths[i]));
        if (ofs) bu_free(ofs);
        if (cp) bu_delete_comp_params(cp);
        free(scaled);
        decoded_free(&d);
        InterlockedIncrement(&C.done_n);
    }
    double secs = (GetTickCount() - t0) / 1000.0;
    if (ok_n > 0) {
        snprintf(C.msg, sizeof C.msg, "%d file%s -> .ktx2: %.1f KB -> %.1f KB (%.0f%% %s) in %.1fs%s%s",
                 ok_n, ok_n == 1 ? "" : "s", tot_in / 1024.0, tot_out / 1024.0,
                 fabs(100.0 - 100.0 * (double)tot_out / (double)(tot_in ? tot_in : 1)), tot_out <= tot_in ? "smaller" : "larger", secs,
                 first_err[0] ? "  |  " : "", first_err);
        InterlockedExchange(&C.state, 2);
    } else {
        snprintf(C.msg, sizeof C.msg, "Failed: %s", first_err[0] ? first_err : "nothing converted");
        InterlockedExchange(&C.state, 3);
    }
    return 0;
}

static void comp_start(void) {
    if (C.state == 1) return;
    if (C.thread) { WaitForSingleObject(C.thread, INFINITE); CloseHandle(C.thread); C.thread = NULL; }
    if (C.job) { for (int i = 0; i < C.job->n; i++) free(C.job->paths[i]); free(C.job->paths); free(C.job); C.job = NULL; }
    comp_job *j = (comp_job *)calloc(1, sizeof *j);
    j->fmt = C.fmt; j->quality = C.quality; j->effort = C.effort; j->scale = C.scale; j->mips = C.mips; j->srgb = C.srgb;
    if (C.folder && A.nfiles > 0) {
        for (int i = 0; i < A.nfiles; i++) if (is_stb_name(A.files[i])) {
            size_t n = strlen(A.dir) + strlen(A.files[i]) + 1;
            char *p = (char *)malloc(n); snprintf(p, n, "%s%s", A.dir, A.files[i]);
            j->paths = (char **)realloc(j->paths, (size_t)(j->n + 1) * sizeof(char *));
            j->paths[j->n++] = p;
        }
    } else if (A.loaded && is_stb_name(path_basename(A.path))) {
        j->paths = (char **)malloc(sizeof(char *));
        j->paths[0] = _strdup(A.path); j->n = 1;
    }
    if (j->n == 0) {
        snprintf(C.msg, sizeof C.msg, "Nothing to compress: open a PNG/JPG/BMP/TGA/GIF/PSD/HDR/PNM image first");
        free(j->paths); free(j); return;
    }
    C.job = j; C.done_n = 0; C.total_n = j->n; C.msg[0] = 0;
    InterlockedExchange(&C.state, 1);
    C.thread = CreateThread(NULL, 0, comp_thread, j, 0, NULL);
}

static void comp_poll(void) {
    if (C.state >= 2 && C.thread) { WaitForSingleObject(C.thread, INFINITE); CloseHandle(C.thread); C.thread = NULL; }
}

static void comp_adjust(int row, int dir) {
    switch (row) {
        case 0: C.fmt = (C.fmt + dir + N_COMP_FMTS) % N_COMP_FMTS; break;
        case 1: C.quality = (int)clampf((float)(C.quality + 5 * dir), 1.f, 100.f); break;
        case 2: C.effort = (int)clampf((float)(C.effort + dir), 0.f, 10.f); break;
        case 3: C.scale = (int)clampf((float)(C.scale + dir), 0.f, N_COMP_SCALES - 1); break;
        case 4: C.mips = !C.mips; break;
        case 5: C.srgb = !C.srgb; break;
        case 6: C.folder = !C.folder; break;
    }
}

static const char *comp_row_label(int r) {
    static const char *l[N_COMP_ROWS] = { "Format", "Quality", "Effort", "Resolution", "Mipmaps", "sRGB", "Scope" };
    return l[r];
}

/* ------------------------------------------------------------------------------------------------
 * UI (clay)
 * ---------------------------------------------------------------------------------------------- */

#define COL_BG     ((Clay_Color){ 22, 22, 26, 255 })
#define COL_BAR    ((Clay_Color){ 34, 34, 40, 255 })
#define COL_BTN    ((Clay_Color){ 52, 52, 62, 255 })
#define COL_BTN_H  ((Clay_Color){ 78, 98, 150, 255 })
#define COL_TEXT   ((Clay_Color){ 225, 225, 232, 255 })
#define COL_DIM    ((Clay_Color){ 150, 150, 162, 255 })
#define COL_ERR    ((Clay_Color){ 255, 120, 110, 255 })
#define COL_PANEL  ((Clay_Color){ 18, 18, 22, 225 })

static char g_strbuf[16][512];
static int g_strn;
static Clay_String frame_str(const char *fmt, ...) {
    char *b = g_strbuf[g_strn++ & 15];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(b, 512, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0; if (n > 511) n = 511;
    return (Clay_String){ .isStaticallyAllocated = false, .length = n, .chars = b };
}

static Clay_Dimensions measure_text(Clay_StringSlice text, Clay_TextElementConfig *cfg, void *user) {
    (void)user;
    float size = cfg->fontSize ? cfg->fontSize : 14;
    float w = font_measure(&g_font, text.chars, text.length, size, cfg->letterSpacing);
    return (Clay_Dimensions){ w, ceilf(size * 1.3f) };
}

static void clay_error(Clay_ErrorData e) {
    fprintf(stderr, "clay error: %.*s\n", e.errorText.length, e.errorText.chars);
}

static void ui_button(int i) {
    Clay_ElementId id = Clay_GetElementId((Clay_String){ .isStaticallyAllocated = true, .length = (int)strlen(BUTTONS[i].id), .chars = BUTTONS[i].id });
    int active = (BUTTONS[i].act == ACT_INFO && A.show_info);
    CLAY(id, {
        .layout = { .sizing = { .width = CLAY_SIZING_FIT(30), .height = CLAY_SIZING_FIXED(26) },
                    .padding = { 10, 10, 0, 0 }, .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
        .backgroundColor = (Clay_Hovered() || active) ? COL_BTN_H : COL_BTN,
        .cornerRadius = CLAY_CORNER_RADIUS(5),
    }) {
        CLAY_TEXT(((Clay_String){ .isStaticallyAllocated = true, .length = (int)strlen(BUTTONS[i].label), .chars = BUTTONS[i].label }),
                  CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 14 }));
    }
}

static Clay_String cs(const char *s) { return (Clay_String){ .isStaticallyAllocated = true, .length = (int)strlen(s), .chars = s }; }

static void small_button(Clay_ElementId id, const char *label, int active) {
    CLAY(id, {
        .layout = { .sizing = { .width = CLAY_SIZING_FIT(26), .height = CLAY_SIZING_FIXED(24) }, .padding = { 8, 8, 0, 0 },
                    .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
        .backgroundColor = (Clay_Hovered() || active) ? COL_BTN_H : COL_BTN, .cornerRadius = CLAY_CORNER_RADIUS(5),
    }) { CLAY_TEXT(cs(label), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 13 })); }
}

static void comp_row_value(int r, char *buf, size_t cap) {
    switch (r) {
        case 0: snprintf(buf, cap, "%s", COMP_FMTS[C.fmt].name); break;
        case 1: snprintf(buf, cap, "%d", C.quality); break;
        case 2: snprintf(buf, cap, "%d", C.effort); break;
        case 3: snprintf(buf, cap, "%d%%", COMP_SCALES[C.scale]); break;
        case 4: snprintf(buf, cap, "%s", C.mips ? "on" : "off"); break;
        case 5: snprintf(buf, cap, "%s", C.srgb ? "on" : "off"); break;
        case 6: snprintf(buf, cap, "%s", C.folder ? "whole folder" : "this image"); break;
    }
}

static void build_comp_panel(void) {
    CLAY(CLAY_ID("comp_panel"), {
        .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { .width = CLAY_SIZING_FIXED(340) }, .padding = CLAY_PADDING_ALL(14), .childGap = 8 },
        .backgroundColor = COL_PANEL, .cornerRadius = CLAY_CORNER_RADIUS(10),
        .floating = { .attachTo = CLAY_ATTACH_TO_PARENT, .offset = { -12, 12 }, .zIndex = 20,
                      .attachPoints = { .element = CLAY_ATTACH_POINT_RIGHT_TOP, .parent = CLAY_ATTACH_POINT_RIGHT_TOP } },
    }) {
        CLAY_TEXT(CLAY_STRING("Compress to Basis Universal (.ktx2)"), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 15 }));
        for (int r = 0; r < N_COMP_ROWS; r++) {
            CLAY(CLAY_IDI("comp_row", r), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(26) }, .childGap = 6, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
                CLAY(CLAY_IDI("comp_lbl", r), { .layout = { .sizing = { .width = CLAY_SIZING_FIXED(84) } } })
                    CLAY_TEXT(cs(comp_row_label(r)), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                small_button(CLAY_IDI("opt_dec", r), "<", 0);
                CLAY(CLAY_IDI("comp_val", r), { .layout = { .sizing = { CLAY_SIZING_GROW(0) }, .childAlignment = { .x = CLAY_ALIGN_X_CENTER } } }) {
                    char tmp[64]; comp_row_value(r, tmp, sizeof tmp);
                    CLAY_TEXT(frame_str("%s", tmp), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 13, .wrapMode = CLAY_TEXT_WRAP_NONE }));
                }
                small_button(CLAY_IDI("opt_inc", r), ">", 0);
            }
        }
        CLAY(CLAY_ID("comp_btns"), { .layout = { .sizing = { CLAY_SIZING_GROW(0) }, .childGap = 8 } }) {
            small_button(CLAY_ID("btn_convert"), C.state == 1 ? "Working..." : (C.folder ? "Convert folder" : "Convert"), C.state == 1);
            if (C.result_path[0] && C.state >= 2) small_button(CLAY_ID("btn_openres"), "Open result", 0);
        }
        if (C.state == 1)
            CLAY_TEXT(frame_str("Compressing %d / %d ...", (int)C.done_n, (int)C.total_n), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
        else if (C.msg[0])
            CLAY_TEXT(frame_str("%s", C.msg), CLAY_TEXT_CONFIG({ .textColor = C.state == 3 ? COL_ERR : COL_DIM, .fontSize = 13 }));
        else
            CLAY_TEXT(CLAY_STRING("Writes <name>.ktx2 next to the source. Quality 1-100; lower effort = faster."), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 12 }));
    }
}

static void build_chan_strip(void) {
    static const char *lbl[5] = { "RGB", "R", "G", "B", "A" };
    CLAY(CLAY_ID("chan_strip"), {
        .layout = { .padding = CLAY_PADDING_ALL(6), .childGap = 4 },
        .backgroundColor = COL_PANEL, .cornerRadius = CLAY_CORNER_RADIUS(8),
        .floating = { .attachTo = CLAY_ATTACH_TO_PARENT, .offset = { 0, -12 }, .zIndex = 15,
                      .attachPoints = { .element = CLAY_ATTACH_POINT_CENTER_BOTTOM, .parent = CLAY_ATTACH_POINT_CENTER_BOTTOM } },
    }) {
        for (int i = 0; i < 5; i++) small_button(CLAY_IDI("chan", i), lbl[i], A.chan == i);
    }
}

static const char *filter_name(void) { return A.filter == FILTER_AUTO ? "auto" : (A.filter == FILTER_LINEAR ? "linear" : "nearest"); }

static void build_ui(float lw, float lh, float dt) {
    (void)dt;
    CLAY(CLAY_ID("root"), {
        .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .sizing = { CLAY_SIZING_FIXED(lw), CLAY_SIZING_FIXED(lh) } },
        .backgroundColor = COL_BG,
    }) {
        /* toolbar */
        CLAY(CLAY_ID("toolbar"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(42) }, .padding = { 10, 10, 8, 8 }, .childGap = 6,
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = COL_BAR,
        }) {
            ui_button(0); ui_button(1);
            CLAY(CLAY_ID("title"), { .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) }, .padding = { 8, 8, 0, 0 } } }) {
                if (A.loaded)
                    CLAY_TEXT(frame_str("%s", path_basename(A.path)), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 15, .wrapMode = CLAY_TEXT_WRAP_NONE }));
                else
                    CLAY_TEXT(CLAY_STRING("Pitchuragi"), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 15 }));
            }
            CLAY_TEXT(frame_str("%.0f%%", (A.fit ? fit_zoom() : A.zoom) * 100.f), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 14 }));
            for (int i = 2; i < N_BUTTONS; i++) ui_button(i);
        }

        /* viewer */
        CLAY(CLAY_ID("viewer"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) }, .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
            .custom = { .customData = &A },
        }) {
            if (!A.loaded && !A.error[0])
                CLAY_TEXT(CLAY_STRING("Drop an image here, or run: pitchuragi <file>"), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 18 }));
            if (A.loaded) build_chan_strip();
            if (C.open) build_comp_panel();
            if (A.show_info && A.loaded) {
                CLAY(CLAY_ID("info"), {
                    .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM, .padding = CLAY_PADDING_ALL(12), .childGap = 4 },
                    .backgroundColor = COL_PANEL, .cornerRadius = CLAY_CORNER_RADIUS(8),
                    .floating = { .attachTo = CLAY_ATTACH_TO_PARENT, .offset = { 12, 12 }, .zIndex = 10,
                                  .attachPoints = { .element = CLAY_ATTACH_POINT_LEFT_TOP, .parent = CLAY_ATTACH_POINT_LEFT_TOP },
                                  .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH },
                }) {
                    CLAY_TEXT(frame_str("%d x %d", A.img.w, A.img.h), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 16 }));
                    CLAY_TEXT(frame_str("%s", A.img.format), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    double kb = A.img.file_size / 1024.0;
                    if (kb >= 1024) CLAY_TEXT(frame_str("%.2f MB on disk", kb / 1024.0), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    else CLAY_TEXT(frame_str("%.1f KB on disk", kb), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    CLAY_TEXT(frame_str("alpha: %s   filter: %s", A.img.has_alpha ? "yes" : "no", filter_name()), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    if (A.img.nmip > 1 || A.img.base_mip)
                        CLAY_TEXT(frame_str("mip: %s  ( [ ] to change, %d levels )", A.mip_view < 0 ? "all" : frame_str("%d", A.mip_view).chars, A.img.nmip + A.img.base_mip),
                                  CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    if (A.img.nframes > 1)
                        CLAY_TEXT(frame_str("frame %d / %d  (space: %s)", A.frame + 1, A.img.nframes, A.playing ? "pause" : "play"), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                }
            }
        }

        /* status bar */
        CLAY(CLAY_ID("status"), {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(28) }, .padding = { 12, 12, 0, 0 }, .childGap = 18,
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = COL_BAR,
        }) {
            if (A.error[0]) {
                CLAY_TEXT(frame_str("%s", A.error), CLAY_TEXT_CONFIG({ .textColor = COL_ERR, .fontSize = 13, .wrapMode = CLAY_TEXT_WRAP_NONE }));
            } else if (A.loaded) {
                CLAY_TEXT(frame_str("%d x %d", A.img.w, A.img.h), CLAY_TEXT_CONFIG({ .textColor = COL_TEXT, .fontSize = 13 }));
                CLAY_TEXT(frame_str("%s", A.img.format), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13, .wrapMode = CLAY_TEXT_WRAP_NONE }));
                if (A.nfiles > 1)
                    CLAY_TEXT(frame_str("%d / %d", A.cur + 1, A.nfiles), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                /* pixel readout */
                float iw, ih; disp_size(&iw, &ih);
                float z = A.fit ? fit_zoom() : A.zoom;
                float cx = A.viewer.x + A.viewer.width * 0.5f + (A.fit ? 0 : A.pan_x), cy = A.viewer.y + A.viewer.height * 0.5f + (A.fit ? 0 : A.pan_y);
                int px = (int)floorf((A.mouse_x - cx) / z + iw * 0.5f), py = (int)floorf((A.mouse_y - cy) / z + ih * 0.5f);
                if (px >= 0 && py >= 0 && px < (int)iw && py < (int)ih && A.mouse_y > A.viewer.y && A.mouse_y < A.viewer.y + A.viewer.height) {
                    if (A.img.pixels && A.mip_view < 0) {
                        const uint8_t *p = A.img.pixels + ((size_t)py * A.img.w + px) * 4;
                        CLAY_TEXT(frame_str("(%d, %d)  rgba %d %d %d %d  #%02X%02X%02X%02X", px, py, p[0], p[1], p[2], p[3], p[0], p[1], p[2], p[3]),
                                  CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    } else {
                        CLAY_TEXT(frame_str("(%d, %d)", px, py), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
                    }
                }
            } else {
                CLAY_TEXT(CLAY_STRING("No image"), CLAY_TEXT_CONFIG({ .textColor = COL_DIM, .fontSize = 13 }));
            }
        }
    }
}

/* draws checkerboard + image inside the viewer's bounding box */
static void draw_viewer(Clay_BoundingBox b) {
    static const struct { float a, b; } bgc[BG_COUNT] = { { 0.20f, 0.28f }, { 0.07f, 0.07f }, { 0.92f, 0.92f }, { 0.f, 0.f } };
    ui_quad(b.x, b.y, b.width, b.height, (fcolor){ bgc[A.bg].a, bgc[A.bg].b, 0, 1 }, NULL, 0, 0, 1, 1, R.white_view, 0, 0.f, 1.f);
    if (!A.loaded) return;

    float iw, ih; disp_size(&iw, &ih);
    float z = A.fit ? fit_zoom() : A.zoom;
    float px = A.fit ? 0.f : A.pan_x, py = A.fit ? 0.f : A.pan_y;
    float cx = b.x + b.width * 0.5f + px, cy = b.y + b.height * 0.5f + py;
    float dw = iw * z, dh = ih * z;

    int sampler = 0;
    if (A.filter == FILTER_NEAREST) sampler = 1;
    else if (A.filter == FILTER_AUTO && z >= 3.f) sampler = 1;

    sg_view v = (A.mip_view >= 0 && A.img.mip_view && A.mip_view >= A.img.base_mip && A.mip_view - A.img.base_mip < A.img.nmip)
                    ? A.img.mip_view[A.mip_view - A.img.base_mip]
                    : A.img.view[A.img.nframes > 1 ? A.frame : 0];

    /* clip to viewer */
    int old_on = R.scissor_on, old[4] = { R.scissor[0], R.scissor[1], R.scissor[2], R.scissor[3] };
    int x0 = (int)floorf(b.x), y0 = (int)floorf(b.y), x1 = (int)ceilf(b.x + b.width), y1 = (int)ceilf(b.y + b.height);
    if (old_on) { if (old[0] > x0) x0 = old[0]; if (old[1] > y0) y0 = old[1];
                  if (old[0] + old[2] < x1) x1 = old[0] + old[2]; if (old[1] + old[3] < y1) y1 = old[1] + old[3]; }
    R.scissor_on = 1; R.scissor[0] = x0; R.scissor[1] = y0; R.scissor[2] = x1 - x0 > 0 ? x1 - x0 : 0; R.scissor[3] = y1 - y0 > 0 ? y1 - y0 : 0;
    R.cur_chan = (float)A.chan;
    ui_quad(cx - dw * 0.5f, cy - dh * 0.5f, dw, dh, (fcolor){ 1, 1, 1, 1 }, NULL, 0, 0, 1, 1, v, sampler, A.img.mode, 0.f);
    R.cur_chan = 0.f;
    R.scissor_on = old_on; memcpy(R.scissor, old, sizeof old);
}

/* ------------------------------------------------------------------------------------------------
 * App callbacks
 * ---------------------------------------------------------------------------------------------- */

static char g_startup_path[1024];

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    renderer_init();
    font_init(&g_font);

    uint32_t mem = Clay_MinMemorySize();
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(mem, malloc(mem));
    A.clay = Clay_Initialize(arena, (Clay_Dimensions){ sapp_widthf() / sapp_dpi_scale(), sapp_heightf() / sapp_dpi_scale() },
                             (Clay_ErrorHandler){ clay_error, NULL });
    Clay_SetMeasureTextFunction(measure_text, NULL);

    A.show_info = 0; A.filter = FILTER_AUTO; A.bg = BG_CHECKER; A.mip_view = -1; A.fit = 1; A.zoom = 1.f; A.playing = 1;
    if (g_startup_path[0]) open_path(g_startup_path);
}

static void frame(void) {
    float dpi = sapp_dpi_scale();
    float lw = sapp_widthf() / dpi, lh = sapp_heightf() / dpi;
    float dt = (float)sapp_frame_duration();

    /* animation */
    if (A.loaded && A.img.nframes > 1 && A.playing) {
        A.frame_t += dt * 1000.f;
        int guard = 0;
        while (A.frame_t >= (float)A.img.delay_ms[A.frame] && guard++ < 64) {
            A.frame_t -= (float)A.img.delay_ms[A.frame];
            A.frame = (A.frame + 1) % A.img.nframes;
        }
    }

    comp_poll();
    Clay_SetLayoutDimensions((Clay_Dimensions){ lw, lh });
    Clay_SetPointerState((Clay_Vector2){ A.mouse_x, A.mouse_y }, A.mouse_down);
    Clay_BeginLayout();
    build_ui(lw, lh, dt);
    Clay_RenderCommandArray cmds = Clay_EndLayout(dt);

    Clay_ElementData vd = Clay_GetElementData(CLAY_ID("viewer"));
    if (vd.found) A.viewer = vd.boundingBox;

    r_begin(lw, lh, dpi);
    for (int32_t i = 0; i < cmds.length; i++) {
        Clay_RenderCommand *c = &cmds.internalArray[i];
        Clay_BoundingBox bb = c->boundingBox;
        switch (c->commandType) {
            case CLAY_RENDER_COMMAND_TYPE_RECTANGLE:
                draw_rect(bb, c->renderData.rectangle.backgroundColor, c->renderData.rectangle.cornerRadius); break;
            case CLAY_RENDER_COMMAND_TYPE_BORDER: draw_border(bb, &c->renderData.border); break;
            case CLAY_RENDER_COMMAND_TYPE_TEXT: draw_text(bb, &c->renderData.text); break;
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START:
                R.scissor_on = 1; R.scissor[0] = (int)floorf(bb.x); R.scissor[1] = (int)floorf(bb.y);
                R.scissor[2] = (int)ceilf(bb.width); R.scissor[3] = (int)ceilf(bb.height); break;
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END: R.scissor_on = 0; break;
            case CLAY_RENDER_COMMAND_TYPE_CUSTOM: draw_viewer(bb); break;
            default: break;
        }
    }
    r_end_and_draw();
}

static void cleanup(void) {
    image_destroy(&A.img);
    sg_shutdown();
}

static int pointer_over_button(action_t *out) {
    for (int i = 0; i < N_BUTTONS; i++) {
        Clay_ElementId id = Clay_GetElementId((Clay_String){ .isStaticallyAllocated = true, .length = (int)strlen(BUTTONS[i].id), .chars = BUTTONS[i].id });
        if (Clay_PointerOver(id)) { *out = BUTTONS[i].act; return 1; }
    }
    return 0;
}

static int over_ui(void) {
    action_t a;
    if (pointer_over_button(&a)) return 1;
    if (Clay_PointerOver(CLAY_ID("chan_strip"))) return 1;
    if (C.open && Clay_PointerOver(CLAY_ID("comp_panel"))) return 1;
    return 0;
}

/* returns 1 when the click hit panel/strip UI */
static int ui_click(void) {
    for (int i = 0; i < 5; i++)
        if (Clay_PointerOver(Clay_GetElementIdWithIndex(cs("chan"), (uint32_t)i))) { A.chan = i; return 1; }
    if (C.open) {
        for (int r = 0; r < N_COMP_ROWS; r++) {
            if (Clay_PointerOver(Clay_GetElementIdWithIndex(cs("opt_dec"), (uint32_t)r))) { comp_adjust(r, -1); return 1; }
            if (Clay_PointerOver(Clay_GetElementIdWithIndex(cs("opt_inc"), (uint32_t)r))) { comp_adjust(r, +1); return 1; }
        }
        if (Clay_PointerOver(Clay_GetElementId(cs("btn_convert")))) { comp_start(); return 1; }
        if (Clay_PointerOver(Clay_GetElementId(cs("btn_openres"))) && C.result_path[0]) { char p[1024]; snprintf(p, sizeof p, "%s", C.result_path); open_path(p); return 1; }
        if (Clay_PointerOver(CLAY_ID("comp_panel"))) return 1;
    }
    return 0;
}

static int in_viewer(float x, float y) {
    return x >= A.viewer.x && y >= A.viewer.y && x < A.viewer.x + A.viewer.width && y < A.viewer.y + A.viewer.height;
}

static void cycle_mip(int dir) {
    if (!A.loaded || !A.img.mip_view) return;
    int total = A.img.nmip + A.img.base_mip;
    int m = A.mip_view + dir;
    if (m < -1) m = -1;
    if (m >= total) m = total - 1;
    if (m >= 0 && m < A.img.base_mip) m = dir > 0 ? A.img.base_mip : -1;
    A.mip_view = m;
    view_reset();
}

static void open_dialog(void) {
    wchar_t buf[1024] = L"";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)sapp_win32_get_hwnd();
    ofn.lpstrFilter = L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.gif;*.psd;*.hdr;*.pic;*.ppm;*.pgm;*.pnm;*.dds;*.basis;*.ktx2\0All files\0*.*\0";
    ofn.lpstrFile = buf; ofn.nMaxFile = 1024;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        char *u = wide_to_utf8(buf);
        open_path(u);
        free(u);
    }
}

static void event(const sapp_event *e) {
    float dpi = sapp_dpi_scale();
    switch (e->type) {
        case SAPP_EVENTTYPE_FILES_DROPPED:
            if (sapp_get_num_dropped_files() > 0) open_path(sapp_get_dropped_file_path(0));
            break;

        case SAPP_EVENTTYPE_MOUSE_MOVE:
            A.mouse_x = e->mouse_x / dpi; A.mouse_y = e->mouse_y / dpi;
            if (A.dragging) {
                if (A.fit && A.loaded) { A.zoom = fit_zoom(); A.fit = 0; A.drag_ox = 0.f; A.drag_oy = 0.f; }
                A.pan_x = A.drag_ox + (A.mouse_x - A.drag_sx);
                A.pan_y = A.drag_oy + (A.mouse_y - A.drag_sy);
            }
            break;

        case SAPP_EVENTTYPE_MOUSE_DOWN:
            A.mouse_x = e->mouse_x / dpi; A.mouse_y = e->mouse_y / dpi;
            Clay_SetPointerState((Clay_Vector2){ A.mouse_x, A.mouse_y }, true);
            if (e->mouse_button == SAPP_MOUSEBUTTON_LEFT) A.mouse_down = 1;
            if ((e->mouse_button == SAPP_MOUSEBUTTON_LEFT || e->mouse_button == SAPP_MOUSEBUTTON_MIDDLE) && in_viewer(A.mouse_x, A.mouse_y)) {
                if (!over_ui()) {
                    A.dragging = 1; A.drag_sx = A.mouse_x; A.drag_sy = A.mouse_y;
                    A.drag_ox = A.fit ? 0.f : A.pan_x; A.drag_oy = A.fit ? 0.f : A.pan_y;
                    if (e->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
                        unsigned long long now = GetTickCount64();
                        if (now - A.last_click < 350) {
                            if (A.fit) do_action(ACT_100); else do_action(ACT_FIT);
                            A.dragging = 0; A.last_click = 0;
                        } else A.last_click = now;
                    }
                }
            }
            break;

        case SAPP_EVENTTYPE_MOUSE_UP:
            A.mouse_x = e->mouse_x / dpi; A.mouse_y = e->mouse_y / dpi;
            Clay_SetPointerState((Clay_Vector2){ A.mouse_x, A.mouse_y }, false);
            if (e->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
                A.mouse_down = 0;
                action_t a;
                if (pointer_over_button(&a)) do_action(a);
                else ui_click();
            }
            A.dragging = 0;
            break;

        case SAPP_EVENTTYPE_MOUSE_SCROLL:
            if (in_viewer(A.mouse_x, A.mouse_y)) {
                if (e->modifiers & SAPP_MODIFIER_CTRL) { cycle_mip(e->scroll_y > 0 ? 1 : -1); break; }
                float k = expf(e->scroll_y * 0.12f);
                zoom_at(k, A.mouse_x, A.mouse_y);
            }
            break;

        case SAPP_EVENTTYPE_KEY_DOWN:
            switch (e->key_code) {
                case SAPP_KEYCODE_LEFT:  case SAPP_KEYCODE_PAGE_UP:   step_file(-1); break;
                case SAPP_KEYCODE_RIGHT: case SAPP_KEYCODE_PAGE_DOWN: step_file(+1); break;
                case SAPP_KEYCODE_HOME: jump_file(0); break;
                case SAPP_KEYCODE_END:  jump_file(A.nfiles - 1); break;
                case SAPP_KEYCODE_F: case SAPP_KEYCODE_0: do_action(ACT_FIT); break;
                case SAPP_KEYCODE_1: do_action(ACT_100); break;
                case SAPP_KEYCODE_2: if (A.loaded) { A.fit = 0; A.zoom = 2.f; A.pan_x = A.pan_y = 0.f; } break;
                case SAPP_KEYCODE_EQUAL: case SAPP_KEYCODE_KP_ADD: do_action(ACT_ZOOM_IN); break;
                case SAPP_KEYCODE_MINUS: case SAPP_KEYCODE_KP_SUBTRACT: do_action(ACT_ZOOM_OUT); break;
                case SAPP_KEYCODE_I: do_action(ACT_INFO); break;
                case SAPP_KEYCODE_T: do_action(ACT_BG); break;
                case SAPP_KEYCODE_R: A.chan = A.chan == 1 ? 0 : 1; break;
                case SAPP_KEYCODE_G: A.chan = A.chan == 2 ? 0 : 2; break;
                case SAPP_KEYCODE_B: A.chan = A.chan == 3 ? 0 : 3; break;
                case SAPP_KEYCODE_A: A.chan = A.chan == 4 ? 0 : 4; break;
                case SAPP_KEYCODE_C: do_action(ACT_COMP); break;
                case SAPP_KEYCODE_N: do_action(ACT_FILTER); break;
                case SAPP_KEYCODE_SPACE: A.playing = !A.playing; break;
                case SAPP_KEYCODE_LEFT_BRACKET: cycle_mip(-1); break;
                case SAPP_KEYCODE_RIGHT_BRACKET: cycle_mip(+1); break;
                case SAPP_KEYCODE_O: open_dialog(); break;
                case SAPP_KEYCODE_F11: sapp_toggle_fullscreen(); break;
                case SAPP_KEYCODE_ESCAPE: if (sapp_is_fullscreen()) sapp_toggle_fullscreen(); else sapp_request_quit(); break;
                default: break;
            }
            break;
        default: break;
    }
}

/* Command line compressor: pitchuragi --compress <file...> [-q 1..100] [-e 0..10] [-f etc1s|uastc|xuastc4|xuastc6|xuastc8]
 *                           [-s 100|75|50|25] [--no-mips] [--linear] */
static int cli_compress(int wargc, wchar_t **wargv) {
    AttachConsole(ATTACH_PARENT_PROCESS);
    HANDLE so = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!so || so == INVALID_HANDLE_VALUE) { FILE *con = NULL; freopen_s(&con, "CONOUT$", "w", stdout); }   /* not redirected: use the parent console */
    comp_job *j = (comp_job *)calloc(1, sizeof *j);
    j->fmt = C.fmt; j->quality = C.quality; j->effort = C.effort; j->scale = 0; j->mips = 1; j->srgb = 1;
    for (int i = 2; i < wargc; i++) {
        char *a = wide_to_utf8(wargv[i]);
        if (!strcmp(a, "-q") && i + 1 < wargc) j->quality = (int)clampf((float)_wtoi(wargv[++i]), 1.f, 100.f);
        else if (!strcmp(a, "-e") && i + 1 < wargc) j->effort = (int)clampf((float)_wtoi(wargv[++i]), 0.f, 10.f);
        else if (!strcmp(a, "-s") && i + 1 < wargc) {
            int pct = _wtoi(wargv[++i]); j->scale = 0;
            for (int k = 0; k < N_COMP_SCALES; k++) if (COMP_SCALES[k] <= pct) { j->scale = k; break; }
            if (pct < COMP_SCALES[N_COMP_SCALES - 1]) j->scale = N_COMP_SCALES - 1;
        } else if (!strcmp(a, "-f") && i + 1 < wargc) {
            char *f = wide_to_utf8(wargv[++i]);
            if (!_stricmp(f, "etc1s")) j->fmt = 0; else if (!_stricmp(f, "uastc")) j->fmt = 1;
            else if (!_stricmp(f, "xuastc4")) j->fmt = 2; else if (!_stricmp(f, "xuastc6")) j->fmt = 3; else if (!_stricmp(f, "xuastc8")) j->fmt = 4;
            free(f);
        } else if (!strcmp(a, "--no-mips")) j->mips = 0;
        else if (!strcmp(a, "--linear")) j->srgb = 0;
        else { j->paths = (char **)realloc(j->paths, (size_t)(j->n + 1) * sizeof(char *)); j->paths[j->n++] = a; continue; }
        free(a);
    }
    if (j->n == 0) { printf("usage: pitchuragi --compress <files> [-q 1-100] [-e 0-10] [-f etc1s|uastc|xuastc4|xuastc6|xuastc8] [-s 100|75|50|25] [--no-mips] [--linear]\n"); return 1; }
    C.total_n = j->n;
    comp_thread(j);
    printf("%s\n", C.msg);
    fflush(stdout);
    return C.state == 2 ? 0 : 1;
}

sapp_desc sokol_main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    /* sokol's argv handling mangles backslashes in paths, parse the command line ourselves */
    int wargc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (wargv && wargc > 2 && wcscmp(wargv[1], L"--compress") == 0) exit(cli_compress(wargc, wargv));
    if (wargv && wargc > 1) {
        char *u = wide_to_utf8(wargv[1]);
        snprintf(g_startup_path, sizeof g_startup_path, "%s", u);
        free(u);
    }
    if (wargv) LocalFree(wargv);
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .cleanup_cb = cleanup, .event_cb = event,
        .width = 1100, .height = 680, .window_title = "Pitchuragi",
        .high_dpi = true, .enable_dragndrop = true, .max_dropped_files = 1,
        .logger.func = slog_func,
        .icon = { .images = {
            { .width = 16, .height = 16, .pixels = { icon16, sizeof icon16 } },
            { .width = 32, .height = 32, .pixels = { icon32, sizeof icon32 } },
            { .width = 64, .height = 64, .pixels = { icon64, sizeof icon64 } } } },
    };
}
