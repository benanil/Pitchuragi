#ifndef BASIS_SHIM_H
#define BASIS_SHIM_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* 1 if data looks like a .basis or .ktx2 file */
int basis_is_supported(const unsigned char *data, size_t size);

/* Transcodes one mip level of the first image of a .basis/.ktx2 file to RGBA8.
   On success returns 1, *out must be released with basis_free(). level_count gets
   the number of mip levels in the file. On failure returns 0 and err points to a static string. */
int basis_transcode_rgba(const unsigned char *data, size_t size, int level,
                         int *w, int *h, int *level_count, int *has_alpha,
                         const char **kind, unsigned char **out, const char **err);
void basis_free(void *p);
void basis_init(void);   /* call once on the main thread before using worker threads */

/* Decodes one compressed block to RGBA8 (bw*bh pixels, row-major). 0 on failure.
   kind: 1 BC1, 2 BC2, 3 BC3, 4 BC4, 5 BC5, 6 BC6H signed, 7 BC6H unsigned, 8 BC7, 9 ASTC LDR (bw x bh). */
int pitch_unpack_block(int kind, int bw, int bh, const void *blk, unsigned char *out);

#ifdef __cplusplus
}
#endif
#endif
