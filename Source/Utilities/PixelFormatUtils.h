#pragma once

#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectPixelFormat.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Griddy
{

inline size_t BytesPerPixelForFormat(PF_PixelFormat format)
{
    switch (format)
    {
    case PF_PixelFormat_ARGB32:
        return sizeof(PF_Pixel8);
    case PF_PixelFormat_ARGB64:
        return sizeof(PF_Pixel16);
    case PF_PixelFormat_ARGB128:
        return sizeof(PF_PixelFloat);
    default:
        return 0;
    }
}

/**
 * Copies overlapping region from src into dst, taking SmartFX buffer origins
 * (origin_x, origin_y) into account. Pixels in dst outside src bounds are cleared to 0.
 */
inline PF_Err CopyWorldWithOrigin(
    const PF_EffectWorld* src,
    PF_EffectWorld* dst,
    PF_PixelFormat format)
{
    if (!dst || !dst->data)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const size_t bpp = BytesPerPixelForFormat(format);
    if (bpp == 0)
    {
        return PF_Err_BAD_CALLBACK_PARAM;
    }

    const A_long dstW = dst->width;
    const A_long dstH = dst->height;
    const A_long rowBytesDst = dst->rowbytes;
    auto* dstBase = reinterpret_cast<uint8_t*>(dst->data);

    // Clear output buffer first when src is missing or offset doesn't fully cover dst
    const bool srcValid = (src != nullptr && src->data != nullptr && src->width > 0 && src->height > 0);
    const bool exactMatch = srcValid
        && src->origin_x == dst->origin_x
        && src->origin_y == dst->origin_y
        && src->width == dstW
        && src->height == dstH;

    if (!exactMatch)
    {
        for (A_long y = 0; y < dstH; ++y)
        {
            std::memset(dstBase + static_cast<size_t>(y) * rowBytesDst, 0, static_cast<size_t>(dstW) * bpp);
        }
    }

    if (!srcValid)
    {
        return PF_Err_NONE;
    }

    // Layer-space overlap between src and dst
    const A_long overlapLeft = std::max(dst->origin_x, src->origin_x);
    const A_long overlapTop = std::max(dst->origin_y, src->origin_y);
    const A_long overlapRight = std::min(dst->origin_x + dstW, src->origin_x + src->width);
    const A_long overlapBottom = std::min(dst->origin_y + dstH, src->origin_y + src->height);

    if (overlapLeft >= overlapRight || overlapTop >= overlapBottom)
    {
        return PF_Err_NONE;
    }

    const A_long copyWidth = overlapRight - overlapLeft;
    const size_t copyBytes = static_cast<size_t>(copyWidth) * bpp;
    const A_long srcXOffset = overlapLeft - src->origin_x;
    const A_long dstXOffset = overlapLeft - dst->origin_x;

    const auto* srcBase = reinterpret_cast<const uint8_t*>(src->data);
    const A_long rowBytesSrc = src->rowbytes;

    for (A_long ly = overlapTop; ly < overlapBottom; ++ly)
    {
        const A_long sy = ly - src->origin_y;
        const A_long dy = ly - dst->origin_y;
        const uint8_t* srcRow = srcBase + static_cast<size_t>(sy) * rowBytesSrc + static_cast<size_t>(srcXOffset) * bpp;
        uint8_t* dstRow = dstBase + static_cast<size_t>(dy) * rowBytesDst + static_cast<size_t>(dstXOffset) * bpp;
        std::memcpy(dstRow, srcRow, copyBytes);
    }

    return PF_Err_NONE;
}

} // namespace Griddy
