// C99 conversion of tinyddsloader-style DDS loader.
// Original copyright retained from uploaded source:
// Copyright(c) 2019 benikabocha.
// Distributed under the MIT License (http://opensource.org/licenses/MIT)
//
// Usage in one C file:
//   #define TINYDDSLOADER_C99_IMPLEMENTATION
//   #include "tinyddsloader_c99.h"

#ifndef TINYDDSLOADER_C99_H_
#define TINYDDSLOADER_C99_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef TINYDDS_MALLOC
#include <stdlib.h>
#define TINYDDS_MALLOC(sz) malloc(sz)
#define TINYDDS_FREE(p)    free(p)
#endif

typedef enum TinyDDS_Result {
    TinyDDS_Success = 0,
    TinyDDS_ErrorFileOpen,
    TinyDDS_ErrorRead,
    TinyDDS_ErrorMagicWord,
    TinyDDS_ErrorSize,
    TinyDDS_ErrorVerify,
    TinyDDS_ErrorNotSupported,
    TinyDDS_ErrorInvalidData,
    TinyDDS_ErrorOutOfMemory,
} TinyDDS_Result;

typedef enum TinyDDS_PixelFormatFlagBits {
    TinyDDS_PixelFormatFlag_FourCC      = 0x00000004u,
    TinyDDS_PixelFormatFlag_RGB         = 0x00000040u,
    TinyDDS_PixelFormatFlag_RGBA        = 0x00000041u,
    TinyDDS_PixelFormatFlag_Luminance   = 0x00020000u,
    TinyDDS_PixelFormatFlag_LuminanceA  = 0x00020001u,
    TinyDDS_PixelFormatFlag_AlphaPixels = 0x00000001u,
    TinyDDS_PixelFormatFlag_Alpha       = 0x00000002u,
    TinyDDS_PixelFormatFlag_Palette8    = 0x00000020u,
    TinyDDS_PixelFormatFlag_Palette8A   = 0x00000021u,
    TinyDDS_PixelFormatFlag_BumpDUDV    = 0x00080000u,
} TinyDDS_PixelFormatFlagBits;

typedef enum TinyDDS_DXGIFormat {
    TinyDDS_DXGIFormat_Unknown = 0,
    TinyDDS_DXGIFormat_R32G32B32A32_Typeless = 1,
    TinyDDS_DXGIFormat_R32G32B32A32_Float = 2,
    TinyDDS_DXGIFormat_R32G32B32A32_UInt = 3,
    TinyDDS_DXGIFormat_R32G32B32A32_SInt = 4,
    TinyDDS_DXGIFormat_R32G32B32_Typeless = 5,
    TinyDDS_DXGIFormat_R32G32B32_Float = 6,
    TinyDDS_DXGIFormat_R32G32B32_UInt = 7,
    TinyDDS_DXGIFormat_R32G32B32_SInt = 8,
    TinyDDS_DXGIFormat_R16G16B16A16_Typeless = 9,
    TinyDDS_DXGIFormat_R16G16B16A16_Float = 10,
    TinyDDS_DXGIFormat_R16G16B16A16_UNorm = 11,
    TinyDDS_DXGIFormat_R16G16B16A16_UInt = 12,
    TinyDDS_DXGIFormat_R16G16B16A16_SNorm = 13,
    TinyDDS_DXGIFormat_R16G16B16A16_SInt = 14,
    TinyDDS_DXGIFormat_R32G32_Typeless = 15,
    TinyDDS_DXGIFormat_R32G32_Float = 16,
    TinyDDS_DXGIFormat_R32G32_UInt = 17,
    TinyDDS_DXGIFormat_R32G32_SInt = 18,
    TinyDDS_DXGIFormat_R32G8X24_Typeless = 19,
    TinyDDS_DXGIFormat_D32_Float_S8X24_UInt = 20,
    TinyDDS_DXGIFormat_R32_Float_X8X24_Typeless = 21,
    TinyDDS_DXGIFormat_X32_Typeless_G8X24_UInt = 22,
    TinyDDS_DXGIFormat_R10G10B10A2_Typeless = 23,
    TinyDDS_DXGIFormat_R10G10B10A2_UNorm = 24,
    TinyDDS_DXGIFormat_R10G10B10A2_UInt = 25,
    TinyDDS_DXGIFormat_R11G11B10_Float = 26,
    TinyDDS_DXGIFormat_R8G8B8A8_Typeless = 27,
    TinyDDS_DXGIFormat_R8G8B8A8_UNorm = 28,
    TinyDDS_DXGIFormat_R8G8B8A8_UNorm_SRGB = 29,
    TinyDDS_DXGIFormat_R8G8B8A8_UInt = 30,
    TinyDDS_DXGIFormat_R8G8B8A8_SNorm = 31,
    TinyDDS_DXGIFormat_R8G8B8A8_SInt = 32,
    TinyDDS_DXGIFormat_R16G16_Typeless = 33,
    TinyDDS_DXGIFormat_R16G16_Float = 34,
    TinyDDS_DXGIFormat_R16G16_UNorm = 35,
    TinyDDS_DXGIFormat_R16G16_UInt = 36,
    TinyDDS_DXGIFormat_R16G16_SNorm = 37,
    TinyDDS_DXGIFormat_R16G16_SInt = 38,
    TinyDDS_DXGIFormat_R32_Typeless = 39,
    TinyDDS_DXGIFormat_D32_Float = 40,
    TinyDDS_DXGIFormat_R32_Float = 41,
    TinyDDS_DXGIFormat_R32_UInt = 42,
    TinyDDS_DXGIFormat_R32_SInt = 43,
    TinyDDS_DXGIFormat_R24G8_Typeless = 44,
    TinyDDS_DXGIFormat_D24_UNorm_S8_UInt = 45,
    TinyDDS_DXGIFormat_R24_UNorm_X8_Typeless = 46,
    TinyDDS_DXGIFormat_X24_Typeless_G8_UInt = 47,
    TinyDDS_DXGIFormat_R8G8_Typeless = 48,
    TinyDDS_DXGIFormat_R8G8_UNorm = 49,
    TinyDDS_DXGIFormat_R8G8_UInt = 50,
    TinyDDS_DXGIFormat_R8G8_SNorm = 51,
    TinyDDS_DXGIFormat_R8G8_SInt = 52,
    TinyDDS_DXGIFormat_R16_Typeless = 53,
    TinyDDS_DXGIFormat_R16_Float = 54,
    TinyDDS_DXGIFormat_D16_UNorm = 55,
    TinyDDS_DXGIFormat_R16_UNorm = 56,
    TinyDDS_DXGIFormat_R16_UInt = 57,
    TinyDDS_DXGIFormat_R16_SNorm = 58,
    TinyDDS_DXGIFormat_R16_SInt = 59,
    TinyDDS_DXGIFormat_R8_Typeless = 60,
    TinyDDS_DXGIFormat_R8_UNorm = 61,
    TinyDDS_DXGIFormat_R8_UInt = 62,
    TinyDDS_DXGIFormat_R8_SNorm = 63,
    TinyDDS_DXGIFormat_R8_SInt = 64,
    TinyDDS_DXGIFormat_A8_UNorm = 65,
    TinyDDS_DXGIFormat_R1_UNorm = 66,
    TinyDDS_DXGIFormat_R9G9B9E5_SHAREDEXP = 67,
    TinyDDS_DXGIFormat_R8G8_B8G8_UNorm = 68,
    TinyDDS_DXGIFormat_G8R8_G8B8_UNorm = 69,
    TinyDDS_DXGIFormat_BC1_Typeless = 70,
    TinyDDS_DXGIFormat_BC1_UNorm = 71,
    TinyDDS_DXGIFormat_BC1_UNorm_SRGB = 72,
    TinyDDS_DXGIFormat_BC2_Typeless = 73,
    TinyDDS_DXGIFormat_BC2_UNorm = 74,
    TinyDDS_DXGIFormat_BC2_UNorm_SRGB = 75,
    TinyDDS_DXGIFormat_BC3_Typeless = 76,
    TinyDDS_DXGIFormat_BC3_UNorm = 77,
    TinyDDS_DXGIFormat_BC3_UNorm_SRGB = 78,
    TinyDDS_DXGIFormat_BC4_Typeless = 79,
    TinyDDS_DXGIFormat_BC4_UNorm = 80,
    TinyDDS_DXGIFormat_BC4_SNorm = 81,
    TinyDDS_DXGIFormat_BC5_Typeless = 82,
    TinyDDS_DXGIFormat_BC5_UNorm = 83,
    TinyDDS_DXGIFormat_BC5_SNorm = 84,
    TinyDDS_DXGIFormat_B5G6R5_UNorm = 85,
    TinyDDS_DXGIFormat_B5G5R5A1_UNorm = 86,
    TinyDDS_DXGIFormat_B8G8R8A8_UNorm = 87,
    TinyDDS_DXGIFormat_B8G8R8X8_UNorm = 88,
    TinyDDS_DXGIFormat_R10G10B10_XR_BIAS_A2_UNorm = 89,
    TinyDDS_DXGIFormat_B8G8R8A8_Typeless = 90,
    TinyDDS_DXGIFormat_B8G8R8A8_UNorm_SRGB = 91,
    TinyDDS_DXGIFormat_B8G8R8X8_Typeless = 92,
    TinyDDS_DXGIFormat_B8G8R8X8_UNorm_SRGB = 93,
    TinyDDS_DXGIFormat_BC6H_Typeless = 94,
    TinyDDS_DXGIFormat_BC6H_UF16 = 95,
    TinyDDS_DXGIFormat_BC6H_SF16 = 96,
    TinyDDS_DXGIFormat_BC7_Typeless = 97,
    TinyDDS_DXGIFormat_BC7_UNorm = 98,
    TinyDDS_DXGIFormat_BC7_UNorm_SRGB = 99,
    TinyDDS_DXGIFormat_AYUV = 100,
    TinyDDS_DXGIFormat_Y410 = 101,
    TinyDDS_DXGIFormat_Y416 = 102,
    TinyDDS_DXGIFormat_NV12 = 103,
    TinyDDS_DXGIFormat_P010 = 104,
    TinyDDS_DXGIFormat_P016 = 105,
    TinyDDS_DXGIFormat_YUV420_OPAQUE = 106,
    TinyDDS_DXGIFormat_YUY2 = 107,
    TinyDDS_DXGIFormat_Y210 = 108,
    TinyDDS_DXGIFormat_Y216 = 109,
    TinyDDS_DXGIFormat_NV11 = 110,
    TinyDDS_DXGIFormat_AI44 = 111,
    TinyDDS_DXGIFormat_IA44 = 112,
    TinyDDS_DXGIFormat_P8 = 113,
    TinyDDS_DXGIFormat_A8P8 = 114,
    TinyDDS_DXGIFormat_B4G4R4A4_UNorm = 115,
    TinyDDS_DXGIFormat_P208 = 130,
    TinyDDS_DXGIFormat_V208 = 131,
    TinyDDS_DXGIFormat_V408 = 132,
} TinyDDS_DXGIFormat;

typedef enum TinyDDS_HeaderFlagBits {
    TinyDDS_HeaderFlag_Height     = 0x00000002u,
    TinyDDS_HeaderFlag_Width      = 0x00000004u,
    TinyDDS_HeaderFlag_Texture    = 0x00001007u,
    TinyDDS_HeaderFlag_Mipmap     = 0x00020000u,
    TinyDDS_HeaderFlag_Volume     = 0x00800000u,
    TinyDDS_HeaderFlag_Pitch      = 0x00000008u,
    TinyDDS_HeaderFlag_LinearSize = 0x00080000u,
} TinyDDS_HeaderFlagBits;

typedef enum TinyDDS_HeaderCaps2FlagBits {
    TinyDDS_HeaderCaps2Flag_CubemapPositiveX = 0x00000600u,
    TinyDDS_HeaderCaps2Flag_CubemapNegativeX = 0x00000a00u,
    TinyDDS_HeaderCaps2Flag_CubemapPositiveY = 0x00001200u,
    TinyDDS_HeaderCaps2Flag_CubemapNegativeY = 0x00002200u,
    TinyDDS_HeaderCaps2Flag_CubemapPositiveZ = 0x00004200u,
    TinyDDS_HeaderCaps2Flag_CubemapNegativeZ = 0x00008200u,
    TinyDDS_HeaderCaps2Flag_CubemapAllFaces  = 0x0000fe00u,
    TinyDDS_HeaderCaps2Flag_Volume           = 0x00200000u,
} TinyDDS_HeaderCaps2FlagBits;

typedef enum TinyDDS_TextureDimension {
    TinyDDS_TextureDimension_Unknown   = 0,
    TinyDDS_TextureDimension_Texture1D = 2,
    TinyDDS_TextureDimension_Texture2D = 3,
    TinyDDS_TextureDimension_Texture3D = 4,
} TinyDDS_TextureDimension;

typedef enum TinyDDS_DXT10MiscFlagBits {
    TinyDDS_DXT10MiscFlag_TextureCube = 0x4u,
} TinyDDS_DXT10MiscFlagBits;

typedef struct TinyDDS_PixelFormat {
    uint32_t m_size;
    uint32_t m_flags;
    uint32_t m_fourCC;
    uint32_t m_bitCount;
    uint32_t m_RBitMask;
    uint32_t m_GBitMask;
    uint32_t m_BBitMask;
    uint32_t m_ABitMask;
} TinyDDS_PixelFormat;

typedef struct TinyDDS_Header {
    uint32_t m_size;
    uint32_t m_flags;
    uint32_t m_height;
    uint32_t m_width;
    uint32_t m_pitchOrLinearSize;
    uint32_t m_depth;
    uint32_t m_mipMapCount;
    uint32_t m_reserved1[11];
    TinyDDS_PixelFormat m_pixelFormat;
    uint32_t m_caps;
    uint32_t m_caps2;
    uint32_t m_caps3;
    uint32_t m_caps4;
    uint32_t m_reserved2;
} TinyDDS_Header;

typedef struct TinyDDS_HeaderDXT10 {
    uint32_t m_format;
    uint32_t m_resourceDimension;
    uint32_t m_miscFlag;
    uint32_t m_arraySize;
    uint32_t m_miscFlag2;
} TinyDDS_HeaderDXT10;

typedef struct TinyDDS_ImageData {
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_depth;
    void*    m_mem;
    uint32_t m_memPitch;
    uint32_t m_memSlicePitch;
} TinyDDS_ImageData;

typedef struct TinyDDS_File {
    uint8_t* m_dds;
    size_t   m_ddsSize;
    TinyDDS_ImageData* m_imageDatas;
    uint32_t m_imageDataCount;

    uint32_t m_height;
    uint32_t m_width;
    uint32_t m_depth;
    uint32_t m_mipCount;
    uint32_t m_arraySize;
    TinyDDS_DXGIFormat m_format;
    bool m_isCubemap;
    TinyDDS_TextureDimension m_texDim;
} TinyDDS_File;

void TinyDDS_Init(TinyDDS_File* dds);
void TinyDDS_Destroy(TinyDDS_File* dds);
void TinyDDS_Reset(TinyDDS_File* dds);

bool TinyDDS_IsCompressed(TinyDDS_DXGIFormat fmt);
uint32_t TinyDDS_MakeFourCC(char ch0, char ch1, char ch2, char ch3);
TinyDDS_DXGIFormat TinyDDS_GetDXGIFormat(const TinyDDS_PixelFormat* pf);
uint32_t TinyDDS_GetBitsPerPixel(TinyDDS_DXGIFormat fmt);
void TinyDDS_GetImageInfo(uint32_t w, uint32_t h, TinyDDS_DXGIFormat fmt,
                          uint32_t* outNumBytes, uint32_t* outRowBytes,
                          uint32_t* outNumRows);

TinyDDS_Result TinyDDS_LoadFile(TinyDDS_File* dds, const char* filepath);
TinyDDS_Result TinyDDS_LoadMemory(TinyDDS_File* dds, const uint8_t* data, size_t size);

const TinyDDS_ImageData* TinyDDS_GetImageData(const TinyDDS_File* dds,
                                              uint32_t mipIdx,
                                              uint32_t arrayIdx);
const char* TinyDDS_ResultString(TinyDDS_Result result);

static inline uint32_t TinyDDS_GetWidth(const TinyDDS_File* dds) { return dds ? dds->m_width : 0u; }
static inline uint32_t TinyDDS_GetHeight(const TinyDDS_File* dds) { return dds ? dds->m_height : 0u; }
static inline uint32_t TinyDDS_GetDepth(const TinyDDS_File* dds) { return dds ? dds->m_depth : 0u; }
static inline uint32_t TinyDDS_GetMipCount(const TinyDDS_File* dds) { return dds ? dds->m_mipCount : 0u; }
static inline uint32_t TinyDDS_GetArraySize(const TinyDDS_File* dds) { return dds ? dds->m_arraySize : 0u; }
static inline TinyDDS_DXGIFormat TinyDDS_GetFormat(const TinyDDS_File* dds) { return dds ? dds->m_format : TinyDDS_DXGIFormat_Unknown; }
static inline bool TinyDDS_IsCubemap(const TinyDDS_File* dds) { return dds ? dds->m_isCubemap : false; }
static inline TinyDDS_TextureDimension TinyDDS_GetTextureDimension(const TinyDDS_File* dds) { return dds ? dds->m_texDim : TinyDDS_TextureDimension_Unknown; }

#endif /* TINYDDSLOADER_C99_H_ */

#ifdef TINYDDSLOADER_C99_IMPLEMENTATION
#ifndef TINYDDSLOADER_C99_IMPLEMENTED
#define TINYDDSLOADER_C99_IMPLEMENTED

#include <stdio.h>
#include <string.h>

static const uint8_t TinyDDS_Magic[4] = { 'D', 'D', 'S', ' ' };

static uint32_t TinyDDS_MaxU32(uint32_t a, uint32_t b) { return a > b ? a : b; }

void TinyDDS_Init(TinyDDS_File* dds) {
    if (dds) {
        memset(dds, 0, sizeof(*dds));
        dds->m_depth = 1u;
        dds->m_mipCount = 1u;
        dds->m_arraySize = 1u;
        dds->m_format = TinyDDS_DXGIFormat_Unknown;
        dds->m_texDim = TinyDDS_TextureDimension_Unknown;
    }
}

void TinyDDS_Destroy(TinyDDS_File* dds) {
    if (!dds) return;
    if (dds->m_dds) TINYDDS_FREE(dds->m_dds);
    if (dds->m_imageDatas) TINYDDS_FREE(dds->m_imageDatas);
    TinyDDS_Init(dds);
}

void TinyDDS_Reset(TinyDDS_File* dds) {
    TinyDDS_Destroy(dds);
}

uint32_t TinyDDS_MakeFourCC(char ch0, char ch1, char ch2, char ch3) {
    return ((uint32_t)(uint8_t)ch0) |
           ((uint32_t)(uint8_t)ch1 << 8) |
           ((uint32_t)(uint8_t)ch2 << 16) |
           ((uint32_t)(uint8_t)ch3 << 24);
}

bool TinyDDS_IsCompressed(TinyDDS_DXGIFormat fmt) {
    switch (fmt) {
        case TinyDDS_DXGIFormat_BC1_Typeless:
        case TinyDDS_DXGIFormat_BC1_UNorm:
        case TinyDDS_DXGIFormat_BC1_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC2_Typeless:
        case TinyDDS_DXGIFormat_BC2_UNorm:
        case TinyDDS_DXGIFormat_BC2_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC3_Typeless:
        case TinyDDS_DXGIFormat_BC3_UNorm:
        case TinyDDS_DXGIFormat_BC3_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC4_Typeless:
        case TinyDDS_DXGIFormat_BC4_UNorm:
        case TinyDDS_DXGIFormat_BC4_SNorm:
        case TinyDDS_DXGIFormat_BC5_Typeless:
        case TinyDDS_DXGIFormat_BC5_UNorm:
        case TinyDDS_DXGIFormat_BC5_SNorm:
        case TinyDDS_DXGIFormat_BC6H_Typeless:
        case TinyDDS_DXGIFormat_BC6H_UF16:
        case TinyDDS_DXGIFormat_BC6H_SF16:
        case TinyDDS_DXGIFormat_BC7_Typeless:
        case TinyDDS_DXGIFormat_BC7_UNorm:
        case TinyDDS_DXGIFormat_BC7_UNorm_SRGB:
            return true;
        default:
            return false;
    }
}

TinyDDS_DXGIFormat TinyDDS_GetDXGIFormat(const TinyDDS_PixelFormat* pf) {
    if (!pf) return TinyDDS_DXGIFormat_Unknown;

    if (pf->m_flags & TinyDDS_PixelFormatFlag_RGB) {
        switch (pf->m_bitCount) {
            case 32:
                if (pf->m_RBitMask == 0x000000ffu && pf->m_GBitMask == 0x0000ff00u &&
                    pf->m_BBitMask == 0x00ff0000u && pf->m_ABitMask == 0xff000000u) {
                    return TinyDDS_DXGIFormat_R8G8B8A8_UNorm;
                }
                if (pf->m_RBitMask == 0x00ff0000u && pf->m_GBitMask == 0x0000ff00u &&
                    pf->m_BBitMask == 0x000000ffu && pf->m_ABitMask == 0xff000000u) {
                    return TinyDDS_DXGIFormat_B8G8R8A8_UNorm;
                }
                if (pf->m_RBitMask == 0x00ff0000u && pf->m_GBitMask == 0x0000ff00u &&
                    pf->m_BBitMask == 0x000000ffu && pf->m_ABitMask == 0x00000000u) {
                    return TinyDDS_DXGIFormat_B8G8R8X8_UNorm;
                }
                if (pf->m_RBitMask == 0x0000ffffu && pf->m_GBitMask == 0xffff0000u &&
                    pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                    return TinyDDS_DXGIFormat_R16G16_UNorm;
                }
                if (pf->m_RBitMask == 0xffffffffu && pf->m_GBitMask == 0x00000000u &&
                    pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                    return TinyDDS_DXGIFormat_R32_Float;
                }
                break;
            case 16:
                if (pf->m_RBitMask == 0x7c00u && pf->m_GBitMask == 0x03e0u &&
                    pf->m_BBitMask == 0x001fu && pf->m_ABitMask == 0x8000u) {
                    return TinyDDS_DXGIFormat_B5G5R5A1_UNorm;
                }
                if (pf->m_RBitMask == 0xf800u && pf->m_GBitMask == 0x07e0u &&
                    pf->m_BBitMask == 0x001fu && pf->m_ABitMask == 0x0000u) {
                    return TinyDDS_DXGIFormat_B5G6R5_UNorm;
                }
                if (pf->m_RBitMask == 0x0f00u && pf->m_GBitMask == 0x00f0u &&
                    pf->m_BBitMask == 0x000fu && pf->m_ABitMask == 0xf000u) {
                    return TinyDDS_DXGIFormat_B4G4R4A4_UNorm;
                }
                break;
            default:
                break;
        }
    } else if (pf->m_flags & TinyDDS_PixelFormatFlag_Luminance) {
        if (pf->m_bitCount == 8u) {
            if (pf->m_RBitMask == 0x000000ffu && pf->m_GBitMask == 0x00000000u &&
                pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                return TinyDDS_DXGIFormat_R8_UNorm;
            }
            if (pf->m_RBitMask == 0x000000ffu && pf->m_GBitMask == 0x0000ff00u &&
                pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                return TinyDDS_DXGIFormat_R8G8_UNorm;
            }
        }
        if (pf->m_bitCount == 16u) {
            if (pf->m_RBitMask == 0x0000ffffu && pf->m_GBitMask == 0x00000000u &&
                pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                return TinyDDS_DXGIFormat_R16_UNorm;
            }
            if (pf->m_RBitMask == 0x000000ffu && pf->m_GBitMask == 0x0000ff00u &&
                pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                return TinyDDS_DXGIFormat_R8G8_UNorm;
            }
        }
    } else if (pf->m_flags & TinyDDS_PixelFormatFlag_Alpha) {
        if (pf->m_bitCount == 8u) return TinyDDS_DXGIFormat_A8_UNorm;
    } else if (pf->m_flags & TinyDDS_PixelFormatFlag_BumpDUDV) {
        if (pf->m_bitCount == 16u) {
            if (pf->m_RBitMask == 0x00ffu && pf->m_GBitMask == 0xff00u &&
                pf->m_BBitMask == 0x0000u && pf->m_ABitMask == 0x0000u) {
                return TinyDDS_DXGIFormat_R8G8_SNorm;
            }
        }
        if (pf->m_bitCount == 32u) {
            if (pf->m_RBitMask == 0x000000ffu && pf->m_GBitMask == 0x0000ff00u &&
                pf->m_BBitMask == 0x00ff0000u && pf->m_ABitMask == 0xff000000u) {
                return TinyDDS_DXGIFormat_R8G8B8A8_SNorm;
            }
            if (pf->m_RBitMask == 0x0000ffffu && pf->m_GBitMask == 0xffff0000u &&
                pf->m_BBitMask == 0x00000000u && pf->m_ABitMask == 0x00000000u) {
                return TinyDDS_DXGIFormat_R16G16_SNorm;
            }
        }
    } else if (pf->m_flags & TinyDDS_PixelFormatFlag_FourCC) {
        if (TinyDDS_MakeFourCC('D', 'X', 'T', '1') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC1_UNorm;
        if (TinyDDS_MakeFourCC('D', 'X', 'T', '3') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC2_UNorm;
        if (TinyDDS_MakeFourCC('D', 'X', 'T', '5') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC3_UNorm;
        if (TinyDDS_MakeFourCC('D', 'X', 'T', '4') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC2_UNorm;
        if (TinyDDS_MakeFourCC('A', 'T', 'I', '1') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC4_UNorm;
        if (TinyDDS_MakeFourCC('B', 'C', '4', 'U') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC4_UNorm;
        if (TinyDDS_MakeFourCC('B', 'C', '4', 'S') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC4_SNorm;
        if (TinyDDS_MakeFourCC('A', 'T', 'I', '2') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC5_UNorm;
        if (TinyDDS_MakeFourCC('B', 'C', '5', 'U') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC5_UNorm;
        if (TinyDDS_MakeFourCC('B', 'C', '5', 'S') == pf->m_fourCC) return TinyDDS_DXGIFormat_BC5_SNorm;
        if (TinyDDS_MakeFourCC('R', 'G', 'B', 'G') == pf->m_fourCC) return TinyDDS_DXGIFormat_R8G8_B8G8_UNorm;
        if (TinyDDS_MakeFourCC('G', 'R', 'G', 'B') == pf->m_fourCC) return TinyDDS_DXGIFormat_G8R8_G8B8_UNorm;
        if (TinyDDS_MakeFourCC('Y', 'U', 'Y', '2') == pf->m_fourCC) return TinyDDS_DXGIFormat_YUY2;

        switch (pf->m_fourCC) {
            case 36:  return TinyDDS_DXGIFormat_R16G16B16A16_UNorm;
            case 110: return TinyDDS_DXGIFormat_R16G16B16A16_SNorm;
            case 111: return TinyDDS_DXGIFormat_R16_Float;
            case 112: return TinyDDS_DXGIFormat_R16G16_Float;
            case 113: return TinyDDS_DXGIFormat_R16G16B16A16_Float;
            case 114: return TinyDDS_DXGIFormat_R32_Float;
            case 115: return TinyDDS_DXGIFormat_R32G32_Float;
            case 116: return TinyDDS_DXGIFormat_R32G32B32A32_Float;
            default: break;
        }
    }

    return TinyDDS_DXGIFormat_Unknown;
}

uint32_t TinyDDS_GetBitsPerPixel(TinyDDS_DXGIFormat fmt) {
    switch (fmt) {
        case TinyDDS_DXGIFormat_R32G32B32A32_Typeless:
        case TinyDDS_DXGIFormat_R32G32B32A32_Float:
        case TinyDDS_DXGIFormat_R32G32B32A32_UInt:
        case TinyDDS_DXGIFormat_R32G32B32A32_SInt:
            return 128u;

        case TinyDDS_DXGIFormat_R32G32B32_Typeless:
        case TinyDDS_DXGIFormat_R32G32B32_Float:
        case TinyDDS_DXGIFormat_R32G32B32_UInt:
        case TinyDDS_DXGIFormat_R32G32B32_SInt:
            return 96u;

        case TinyDDS_DXGIFormat_R16G16B16A16_Typeless:
        case TinyDDS_DXGIFormat_R16G16B16A16_Float:
        case TinyDDS_DXGIFormat_R16G16B16A16_UNorm:
        case TinyDDS_DXGIFormat_R16G16B16A16_UInt:
        case TinyDDS_DXGIFormat_R16G16B16A16_SNorm:
        case TinyDDS_DXGIFormat_R16G16B16A16_SInt:
        case TinyDDS_DXGIFormat_R32G32_Typeless:
        case TinyDDS_DXGIFormat_R32G32_Float:
        case TinyDDS_DXGIFormat_R32G32_UInt:
        case TinyDDS_DXGIFormat_R32G32_SInt:
        case TinyDDS_DXGIFormat_R32G8X24_Typeless:
        case TinyDDS_DXGIFormat_D32_Float_S8X24_UInt:
        case TinyDDS_DXGIFormat_R32_Float_X8X24_Typeless:
        case TinyDDS_DXGIFormat_X32_Typeless_G8X24_UInt:
        case TinyDDS_DXGIFormat_Y416:
        case TinyDDS_DXGIFormat_Y210:
        case TinyDDS_DXGIFormat_Y216:
            return 64u;

        case TinyDDS_DXGIFormat_R10G10B10A2_Typeless:
        case TinyDDS_DXGIFormat_R10G10B10A2_UNorm:
        case TinyDDS_DXGIFormat_R10G10B10A2_UInt:
        case TinyDDS_DXGIFormat_R11G11B10_Float:
        case TinyDDS_DXGIFormat_R8G8B8A8_Typeless:
        case TinyDDS_DXGIFormat_R8G8B8A8_UNorm:
        case TinyDDS_DXGIFormat_R8G8B8A8_UNorm_SRGB:
        case TinyDDS_DXGIFormat_R8G8B8A8_UInt:
        case TinyDDS_DXGIFormat_R8G8B8A8_SNorm:
        case TinyDDS_DXGIFormat_R8G8B8A8_SInt:
        case TinyDDS_DXGIFormat_R16G16_Typeless:
        case TinyDDS_DXGIFormat_R16G16_Float:
        case TinyDDS_DXGIFormat_R16G16_UNorm:
        case TinyDDS_DXGIFormat_R16G16_UInt:
        case TinyDDS_DXGIFormat_R16G16_SNorm:
        case TinyDDS_DXGIFormat_R16G16_SInt:
        case TinyDDS_DXGIFormat_R32_Typeless:
        case TinyDDS_DXGIFormat_D32_Float:
        case TinyDDS_DXGIFormat_R32_Float:
        case TinyDDS_DXGIFormat_R32_UInt:
        case TinyDDS_DXGIFormat_R32_SInt:
        case TinyDDS_DXGIFormat_R24G8_Typeless:
        case TinyDDS_DXGIFormat_D24_UNorm_S8_UInt:
        case TinyDDS_DXGIFormat_R24_UNorm_X8_Typeless:
        case TinyDDS_DXGIFormat_X24_Typeless_G8_UInt:
        case TinyDDS_DXGIFormat_R9G9B9E5_SHAREDEXP:
        case TinyDDS_DXGIFormat_R8G8_B8G8_UNorm:
        case TinyDDS_DXGIFormat_G8R8_G8B8_UNorm:
        case TinyDDS_DXGIFormat_B8G8R8A8_UNorm:
        case TinyDDS_DXGIFormat_B8G8R8X8_UNorm:
        case TinyDDS_DXGIFormat_R10G10B10_XR_BIAS_A2_UNorm:
        case TinyDDS_DXGIFormat_B8G8R8A8_Typeless:
        case TinyDDS_DXGIFormat_B8G8R8A8_UNorm_SRGB:
        case TinyDDS_DXGIFormat_B8G8R8X8_Typeless:
        case TinyDDS_DXGIFormat_B8G8R8X8_UNorm_SRGB:
        case TinyDDS_DXGIFormat_AYUV:
        case TinyDDS_DXGIFormat_Y410:
        case TinyDDS_DXGIFormat_YUY2:
            return 32u;

        case TinyDDS_DXGIFormat_P010:
        case TinyDDS_DXGIFormat_P016:
            return 24u;

        case TinyDDS_DXGIFormat_R8G8_Typeless:
        case TinyDDS_DXGIFormat_R8G8_UNorm:
        case TinyDDS_DXGIFormat_R8G8_UInt:
        case TinyDDS_DXGIFormat_R8G8_SNorm:
        case TinyDDS_DXGIFormat_R8G8_SInt:
        case TinyDDS_DXGIFormat_R16_Typeless:
        case TinyDDS_DXGIFormat_R16_Float:
        case TinyDDS_DXGIFormat_D16_UNorm:
        case TinyDDS_DXGIFormat_R16_UNorm:
        case TinyDDS_DXGIFormat_R16_UInt:
        case TinyDDS_DXGIFormat_R16_SNorm:
        case TinyDDS_DXGIFormat_R16_SInt:
        case TinyDDS_DXGIFormat_B5G6R5_UNorm:
        case TinyDDS_DXGIFormat_B5G5R5A1_UNorm:
        case TinyDDS_DXGIFormat_A8P8:
        case TinyDDS_DXGIFormat_B4G4R4A4_UNorm:
            return 16u;

        case TinyDDS_DXGIFormat_NV12:
        case TinyDDS_DXGIFormat_YUV420_OPAQUE:
        case TinyDDS_DXGIFormat_NV11:
            return 12u;

        case TinyDDS_DXGIFormat_R8_Typeless:
        case TinyDDS_DXGIFormat_R8_UNorm:
        case TinyDDS_DXGIFormat_R8_UInt:
        case TinyDDS_DXGIFormat_R8_SNorm:
        case TinyDDS_DXGIFormat_R8_SInt:
        case TinyDDS_DXGIFormat_A8_UNorm:
        case TinyDDS_DXGIFormat_AI44:
        case TinyDDS_DXGIFormat_IA44:
        case TinyDDS_DXGIFormat_P8:
            return 8u;

        case TinyDDS_DXGIFormat_R1_UNorm:
            return 1u;

        case TinyDDS_DXGIFormat_BC1_Typeless:
        case TinyDDS_DXGIFormat_BC1_UNorm:
        case TinyDDS_DXGIFormat_BC1_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC4_Typeless:
        case TinyDDS_DXGIFormat_BC4_UNorm:
        case TinyDDS_DXGIFormat_BC4_SNorm:
            return 4u;

        case TinyDDS_DXGIFormat_BC2_Typeless:
        case TinyDDS_DXGIFormat_BC2_UNorm:
        case TinyDDS_DXGIFormat_BC2_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC3_Typeless:
        case TinyDDS_DXGIFormat_BC3_UNorm:
        case TinyDDS_DXGIFormat_BC3_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC5_Typeless:
        case TinyDDS_DXGIFormat_BC5_UNorm:
        case TinyDDS_DXGIFormat_BC5_SNorm:
        case TinyDDS_DXGIFormat_BC6H_Typeless:
        case TinyDDS_DXGIFormat_BC6H_UF16:
        case TinyDDS_DXGIFormat_BC6H_SF16:
        case TinyDDS_DXGIFormat_BC7_Typeless:
        case TinyDDS_DXGIFormat_BC7_UNorm:
        case TinyDDS_DXGIFormat_BC7_UNorm_SRGB:
            return 8u;

        default:
            return 0u;
    }
}

void TinyDDS_GetImageInfo(uint32_t w, uint32_t h, TinyDDS_DXGIFormat fmt,
                          uint32_t* outNumBytes, uint32_t* outRowBytes,
                          uint32_t* outNumRows) {
    uint32_t numBytes = 0u;
    uint32_t rowBytes = 0u;
    uint32_t numRows = 0u;
    bool bc = false;
    bool packed = false;
    bool planar = false;
    uint32_t bpe = 0u;

    switch (fmt) {
        case TinyDDS_DXGIFormat_BC1_Typeless:
        case TinyDDS_DXGIFormat_BC1_UNorm:
        case TinyDDS_DXGIFormat_BC1_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC4_Typeless:
        case TinyDDS_DXGIFormat_BC4_UNorm:
        case TinyDDS_DXGIFormat_BC4_SNorm:
            bc = true;
            bpe = 8u;
            break;

        case TinyDDS_DXGIFormat_BC2_Typeless:
        case TinyDDS_DXGIFormat_BC2_UNorm:
        case TinyDDS_DXGIFormat_BC2_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC3_Typeless:
        case TinyDDS_DXGIFormat_BC3_UNorm:
        case TinyDDS_DXGIFormat_BC3_UNorm_SRGB:
        case TinyDDS_DXGIFormat_BC5_Typeless:
        case TinyDDS_DXGIFormat_BC5_UNorm:
        case TinyDDS_DXGIFormat_BC5_SNorm:
        case TinyDDS_DXGIFormat_BC6H_Typeless:
        case TinyDDS_DXGIFormat_BC6H_UF16:
        case TinyDDS_DXGIFormat_BC6H_SF16:
        case TinyDDS_DXGIFormat_BC7_Typeless:
        case TinyDDS_DXGIFormat_BC7_UNorm:
        case TinyDDS_DXGIFormat_BC7_UNorm_SRGB:
            bc = true;
            bpe = 16u;
            break;

        case TinyDDS_DXGIFormat_R8G8_B8G8_UNorm:
        case TinyDDS_DXGIFormat_G8R8_G8B8_UNorm:
        case TinyDDS_DXGIFormat_YUY2:
            packed = true;
            bpe = 4u;
            break;

        case TinyDDS_DXGIFormat_Y210:
        case TinyDDS_DXGIFormat_Y216:
            packed = true;
            bpe = 8u;
            break;

        case TinyDDS_DXGIFormat_NV12:
        case TinyDDS_DXGIFormat_YUV420_OPAQUE:
            planar = true;
            bpe = 2u;
            break;

        case TinyDDS_DXGIFormat_P010:
        case TinyDDS_DXGIFormat_P016:
            planar = true;
            bpe = 4u;
            break;

        default:
            break;
    }

    if (bc) {
        uint32_t numBlocksWide = w ? TinyDDS_MaxU32(1u, (w + 3u) / 4u) : 0u;
        uint32_t numBlocksHigh = h ? TinyDDS_MaxU32(1u, (h + 3u) / 4u) : 0u;
        rowBytes = numBlocksWide * bpe;
        numRows = numBlocksHigh;
        numBytes = rowBytes * numBlocksHigh;
    } else if (packed) {
        rowBytes = ((w + 1u) >> 1u) * bpe;
        numRows = h;
        numBytes = rowBytes * h;
    } else if (fmt == TinyDDS_DXGIFormat_NV11) {
        rowBytes = ((w + 3u) >> 2u) * 4u;
        numRows = h * 2u;
        numBytes = rowBytes * numRows;
    } else if (planar) {
        rowBytes = ((w + 1u) >> 1u) * bpe;
        numBytes = (rowBytes * h) + (((rowBytes * h) + 1u) >> 1u);
        numRows = h + ((h + 1u) >> 1u);
    } else {
        uint32_t bpp = TinyDDS_GetBitsPerPixel(fmt);
        rowBytes = (w * bpp + 7u) / 8u;
        numRows = h;
        numBytes = rowBytes * h;
    }

    if (outNumBytes) *outNumBytes = numBytes;
    if (outRowBytes) *outRowBytes = rowBytes;
    if (outNumRows) *outNumRows = numRows;
}

static TinyDDS_Result TinyDDS_LoadOwnedMemory(TinyDDS_File* dds, uint8_t* mem, size_t size) {
    TinyDDS_Header header;
    TinyDDS_HeaderDXT10 header10;
    bool hasDXT10 = false;
    size_t offset;
    size_t imageCount;
    uint32_t idx;
    uint32_t j;
    TinyDDS_Result failResult = TinyDDS_Success;

    if (!dds || !mem) {
        if (mem) TINYDDS_FREE(mem);
        return TinyDDS_ErrorInvalidData;
    }

    TinyDDS_Destroy(dds);

    if (size < 4u) {
        TINYDDS_FREE(mem);
        return TinyDDS_ErrorSize;
    }

    if (memcmp(mem, TinyDDS_Magic, 4u) != 0) {
        TINYDDS_FREE(mem);
        return TinyDDS_ErrorMagicWord;
    }

    if ((sizeof(uint32_t) + sizeof(TinyDDS_Header)) >= size) {
        TINYDDS_FREE(mem);
        return TinyDDS_ErrorSize;
    }

    memcpy(&header, mem + sizeof(uint32_t), sizeof(header));

    if (header.m_size != sizeof(TinyDDS_Header) ||
        header.m_pixelFormat.m_size != sizeof(TinyDDS_PixelFormat)) {
        TINYDDS_FREE(mem);
        return TinyDDS_ErrorVerify;
    }

    if ((header.m_pixelFormat.m_flags & TinyDDS_PixelFormatFlag_FourCC) &&
        TinyDDS_MakeFourCC('D', 'X', '1', '0') == header.m_pixelFormat.m_fourCC) {
        if ((sizeof(uint32_t) + sizeof(TinyDDS_Header) + sizeof(TinyDDS_HeaderDXT10)) >= size) {
            TINYDDS_FREE(mem);
            return TinyDDS_ErrorSize;
        }
        hasDXT10 = true;
        memcpy(&header10, mem + sizeof(uint32_t) + sizeof(TinyDDS_Header), sizeof(header10));
    } else {
        memset(&header10, 0, sizeof(header10));
    }

    offset = sizeof(uint32_t) + sizeof(TinyDDS_Header) + (hasDXT10 ? sizeof(TinyDDS_HeaderDXT10) : 0u);

    dds->m_dds = mem;
    dds->m_ddsSize = size;
    dds->m_height = header.m_height;
    dds->m_width = header.m_width;
    dds->m_depth = header.m_depth;
    dds->m_texDim = TinyDDS_TextureDimension_Unknown;
    dds->m_arraySize = 1u;
    dds->m_format = TinyDDS_DXGIFormat_Unknown;
    dds->m_isCubemap = false;
    dds->m_mipCount = header.m_mipMapCount ? header.m_mipMapCount : 1u;

#define TINYDDS_LOAD_FAIL(r) do { failResult = (r); goto fail; } while (0)

    if (hasDXT10) {
        dds->m_arraySize = header10.m_arraySize;
        if (dds->m_arraySize == 0u) TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);

        switch ((TinyDDS_DXGIFormat)header10.m_format) {
            case TinyDDS_DXGIFormat_AI44:
            case TinyDDS_DXGIFormat_IA44:
            case TinyDDS_DXGIFormat_P8:
            case TinyDDS_DXGIFormat_A8P8:
                TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);
            default:
                if (TinyDDS_GetBitsPerPixel((TinyDDS_DXGIFormat)header10.m_format) == 0u) {
                    TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);
                }
                break;
        }

        dds->m_format = (TinyDDS_DXGIFormat)header10.m_format;

        switch ((TinyDDS_TextureDimension)header10.m_resourceDimension) {
            case TinyDDS_TextureDimension_Texture1D:
                if ((header.m_flags & TinyDDS_HeaderFlag_Height) && dds->m_height != 1u) {
                    TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);
                }
                dds->m_height = 1u;
                dds->m_depth = 1u;
                break;

            case TinyDDS_TextureDimension_Texture2D:
                if (header10.m_miscFlag & TinyDDS_DXT10MiscFlag_TextureCube) {
                    if (dds->m_arraySize > UINT32_MAX / 6u) TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);
                    dds->m_arraySize *= 6u;
                    dds->m_isCubemap = true;
                }
                dds->m_depth = 1u;
                break;

            case TinyDDS_TextureDimension_Texture3D:
                if (!(header.m_flags & TinyDDS_HeaderFlag_Volume)) TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);
                if (dds->m_arraySize > 1u) TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);
                break;

            default:
                TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);
        }

        dds->m_texDim = (TinyDDS_TextureDimension)header10.m_resourceDimension;
    } else {
        dds->m_format = TinyDDS_GetDXGIFormat(&header.m_pixelFormat);
        if (dds->m_format == TinyDDS_DXGIFormat_Unknown) TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);

        if (header.m_flags & TinyDDS_HeaderFlag_Volume) {
            dds->m_texDim = TinyDDS_TextureDimension_Texture3D;
        } else {
            uint32_t caps2 = header.m_caps2 & TinyDDS_HeaderCaps2Flag_CubemapAllFaces;
            if (caps2) {
                if (caps2 != TinyDDS_HeaderCaps2Flag_CubemapAllFaces) TINYDDS_LOAD_FAIL(TinyDDS_ErrorNotSupported);
                dds->m_arraySize = 6u;
                dds->m_isCubemap = true;
            }
            dds->m_depth = 1u;
            dds->m_texDim = TinyDDS_TextureDimension_Texture2D;
        }
    }

    if (dds->m_arraySize != 0u && dds->m_mipCount > UINT32_MAX / dds->m_arraySize) {
        TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);
    }

    imageCount = (size_t)dds->m_mipCount * (size_t)dds->m_arraySize;
    dds->m_imageDatas = (TinyDDS_ImageData*)TINYDDS_MALLOC(sizeof(TinyDDS_ImageData) * imageCount);
    if (!dds->m_imageDatas) TINYDDS_LOAD_FAIL(TinyDDS_ErrorOutOfMemory);
    dds->m_imageDataCount = (uint32_t)imageCount;

    idx = 0u;
    for (j = 0u; j < dds->m_arraySize; ++j) {
        uint32_t w = dds->m_width;
        uint32_t h = dds->m_height;
        uint32_t d = dds->m_depth;
        uint32_t i;
        for (i = 0u; i < dds->m_mipCount; ++i) {
            uint32_t numBytes = 0u;
            uint32_t rowBytes = 0u;
            size_t totalBytes;

            TinyDDS_GetImageInfo(w, h, dds->m_format, &numBytes, &rowBytes, NULL);
            totalBytes = (size_t)numBytes * (size_t)d;

            if (offset > size || totalBytes > size - offset) {
                TINYDDS_LOAD_FAIL(TinyDDS_ErrorInvalidData);
            }

            dds->m_imageDatas[idx].m_width = w;
            dds->m_imageDatas[idx].m_height = h;
            dds->m_imageDatas[idx].m_depth = d;
            dds->m_imageDatas[idx].m_mem = dds->m_dds + offset;
            dds->m_imageDatas[idx].m_memPitch = rowBytes;
            dds->m_imageDatas[idx].m_memSlicePitch = numBytes;
            ++idx;

            offset += totalBytes;
            w = TinyDDS_MaxU32(1u, w / 2u);
            h = TinyDDS_MaxU32(1u, h / 2u);
            d = TinyDDS_MaxU32(1u, d / 2u);
        }
    }

#undef TINYDDS_LOAD_FAIL
    return TinyDDS_Success;

fail:
#undef TINYDDS_LOAD_FAIL
    TinyDDS_Destroy(dds);
    return failResult;
}

TinyDDS_Result TinyDDS_LoadMemory(TinyDDS_File* dds, const uint8_t* data, size_t size) {
    uint8_t* copy;
    if (!data || size == 0u) return TinyDDS_ErrorInvalidData;
    copy = (uint8_t*)TINYDDS_MALLOC(size);
    if (!copy) return TinyDDS_ErrorOutOfMemory;
    memcpy(copy, data, size);
    return TinyDDS_LoadOwnedMemory(dds, copy, size);
}

TinyDDS_Result TinyDDS_LoadFile(TinyDDS_File* dds, const char* filepath) {
    FILE* f;
    long fileSizeLong;
    size_t fileSize;
    uint8_t* mem;

    if (!filepath) return TinyDDS_ErrorFileOpen;

    f = fopen(filepath, "rb");
    if (!f) return TinyDDS_ErrorFileOpen;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return TinyDDS_ErrorRead;
    }

    fileSizeLong = ftell(f);
    if (fileSizeLong <= 0) {
        fclose(f);
        return TinyDDS_ErrorRead;
    }

    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return TinyDDS_ErrorRead;
    }

    fileSize = (size_t)fileSizeLong;
    mem = (uint8_t*)TINYDDS_MALLOC(fileSize);
    if (!mem) {
        fclose(f);
        return TinyDDS_ErrorOutOfMemory;
    }

    if (fread(mem, 1u, fileSize, f) != fileSize) {
        TINYDDS_FREE(mem);
        fclose(f);
        return TinyDDS_ErrorRead;
    }

    fclose(f);
    return TinyDDS_LoadOwnedMemory(dds, mem, fileSize);
}

const TinyDDS_ImageData* TinyDDS_GetImageData(const TinyDDS_File* dds,
                                              uint32_t mipIdx,
                                              uint32_t arrayIdx) {
    if (!dds || !dds->m_imageDatas) return NULL;
    if (mipIdx < dds->m_mipCount && arrayIdx < dds->m_arraySize) {
        return &dds->m_imageDatas[dds->m_mipCount * arrayIdx + mipIdx];
    }
    return NULL;
}

const char* TinyDDS_ResultString(TinyDDS_Result result) {
    switch (result) {
        case TinyDDS_Success: return "Success";
        case TinyDDS_ErrorFileOpen: return "ErrorFileOpen";
        case TinyDDS_ErrorRead: return "ErrorRead";
        case TinyDDS_ErrorMagicWord: return "ErrorMagicWord";
        case TinyDDS_ErrorSize: return "ErrorSize";
        case TinyDDS_ErrorVerify: return "ErrorVerify";
        case TinyDDS_ErrorNotSupported: return "ErrorNotSupported";
        case TinyDDS_ErrorInvalidData: return "ErrorInvalidData";
        case TinyDDS_ErrorOutOfMemory: return "ErrorOutOfMemory";
        default: return "Unknown";
    }
}

#endif /* TINYDDSLOADER_C99_IMPLEMENTED */
#endif /* TINYDDSLOADER_C99_IMPLEMENTATION */
