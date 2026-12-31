#pragma once

#include <cstdint>

namespace Griddy
{

/**
 * Separable O(1)-per-pixel 3-pass fractional sliding-sum Gaussian blur
 * operating on premultiplied interleaved float4 (A, R, G, B) buffers.
 */
class CPUBlur
{
public:
    /**
     * Blurs `srcBuffer` (width * height * 4 floats, interleaved ARGB) into `dstBuffer`.
     * `srcBuffer` and `dstBuffer` may alias or be distinct; `scratchBuffer` must have
     * size >= width * height * 4 floats.
     * Edge pixels are clamped to [0, width-1] x [0, height-1].
     */
    static void GaussianBlurFloat4(
        const float* srcBuffer,
        float* dstBuffer,
        float* scratchBuffer,
        int width,
        int height,
        double sigmaX,
        double sigmaY);
};

} // namespace Griddy
