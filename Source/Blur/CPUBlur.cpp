#include "Blur/CPUBlur.h"
#include "Blur/BlurInterface.h"

#include <algorithm>
#include <cstring>
#include <thread>
#include <vector>

namespace Griddy
{

namespace
{

inline int ClampCoord(int v, int maxVal)
{
    return (v < 0) ? 0 : ((v > maxVal) ? maxVal : v);
}

void BoxBlurHorizontalRow(
    const float* srcRow,
    float* dstRow,
    int width,
    const FractionalBoxParams& bp)
{
    const int maxX = width - 1;
    const int r = bp.intRadius;
    const float ew = bp.edgeWeight;
    const float invW = bp.invTotalWeight;

    float sumA = 0.0f;
    float sumR = 0.0f;
    float sumG = 0.0f;
    float sumB = 0.0f;

    for (int k = -r; k <= r; ++k)
    {
        const int sx = ClampCoord(k, maxX) * 4;
        sumA += srcRow[sx + 0];
        sumR += srcRow[sx + 1];
        sumG += srcRow[sx + 2];
        sumB += srcRow[sx + 3];
    }

    for (int x = 0; x < width; ++x)
    {
        float outA = sumA;
        float outR = sumR;
        float outG = sumG;
        float outB = sumB;

        if (ew > 0.0f)
        {
            const int leftTap = ClampCoord(x - r - 1, maxX) * 4;
            const int rightTap = ClampCoord(x + r + 1, maxX) * 4;
            outA += ew * (srcRow[leftTap + 0] + srcRow[rightTap + 0]);
            outR += ew * (srcRow[leftTap + 1] + srcRow[rightTap + 1]);
            outG += ew * (srcRow[leftTap + 2] + srcRow[rightTap + 2]);
            outB += ew * (srcRow[leftTap + 3] + srcRow[rightTap + 3]);
        }

        const int dx = x * 4;
        dstRow[dx + 0] = outA * invW;
        dstRow[dx + 1] = outR * invW;
        dstRow[dx + 2] = outG * invW;
        dstRow[dx + 3] = outB * invW;

        if (x + 1 < width)
        {
            const int removeIdx = ClampCoord(x - r, maxX) * 4;
            const int addIdx = ClampCoord(x + r + 1, maxX) * 4;
            sumA += srcRow[addIdx + 0] - srcRow[removeIdx + 0];
            sumR += srcRow[addIdx + 1] - srcRow[removeIdx + 1];
            sumG += srcRow[addIdx + 2] - srcRow[removeIdx + 2];
            sumB += srcRow[addIdx + 3] - srcRow[removeIdx + 3];
        }
    }
}

/**
 * Cache-friendly row-sequential vertical sliding-sum box blur over columns [xBegin, xEnd).
 * Each column slice fits in L1 cache and streams rows sequentially.
 */
void BoxBlurVerticalSlice(
    const float* src,
    float* dst,
    int width,
    int height,
    int xBegin,
    int xEnd,
    const FractionalBoxParams& bp)
{
    const int sliceCols = xEnd - xBegin;
    if (sliceCols <= 0 || height <= 0)
    {
        return;
    }

    const int sliceFloats = sliceCols * 4;
    const int stride = width * 4;
    const int xOff = xBegin * 4;
    const int maxY = height - 1;
    const int r = bp.intRadius;
    const float ew = bp.edgeWeight;
    const float invW = bp.invTotalWeight;

    std::vector<float> sumBuf(static_cast<size_t>(sliceFloats), 0.0f);

    // Initialize sliding vertical sum at y = 0: [-r .. +r]
    for (int k = -r; k <= r; ++k)
    {
        const float* row = src + static_cast<size_t>(ClampCoord(k, maxY)) * stride + xOff;
        for (int i = 0; i < sliceFloats; ++i)
        {
            sumBuf[static_cast<size_t>(i)] += row[i];
        }
    }

    for (int y = 0; y < height; ++y)
    {
        float* dstRow = dst + static_cast<size_t>(y) * stride + xOff;

        if (ew > 0.0f)
        {
            const float* topTap = src + static_cast<size_t>(ClampCoord(y - r - 1, maxY)) * stride + xOff;
            const float* botTap = src + static_cast<size_t>(ClampCoord(y + r + 1, maxY)) * stride + xOff;
            for (int i = 0; i < sliceFloats; ++i)
            {
                dstRow[i] = (sumBuf[static_cast<size_t>(i)] + ew * (topTap[i] + botTap[i])) * invW;
            }
        }
        else
        {
            for (int i = 0; i < sliceFloats; ++i)
            {
                dstRow[i] = sumBuf[static_cast<size_t>(i)] * invW;
            }
        }

        if (y + 1 < height)
        {
            const float* remRow = src + static_cast<size_t>(ClampCoord(y - r, maxY)) * stride + xOff;
            const float* addRow = src + static_cast<size_t>(ClampCoord(y + r + 1, maxY)) * stride + xOff;
            for (int i = 0; i < sliceFloats; ++i)
            {
                sumBuf[static_cast<size_t>(i)] += addRow[i] - remRow[i];
            }
        }
    }
}

template <typename Fn>
void ParallelForRange(int count, Fn fn)
{
    if (count <= 0)
    {
        return;
    }

    const unsigned hwThreads = std::thread::hardware_concurrency();
    const int numThreads = std::min(count, std::max(1, static_cast<int>(hwThreads == 0 ? 4 : hwThreads)));

    if (numThreads <= 1 || count < 32)
    {
        fn(0, count);
        return;
    }

    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(numThreads - 1));
    const int chunkSize = (count + numThreads - 1) / numThreads;

    for (int t = 1; t < numThreads; ++t)
    {
        const int begin = t * chunkSize;
        const int end = std::min(count, begin + chunkSize);
        if (begin < end)
        {
            workers.emplace_back(fn, begin, end);
        }
    }

    fn(0, std::min(count, chunkSize));
    for (auto& w : workers)
    {
        w.join();
    }
}

} // namespace

void CPUBlur::GaussianBlurFloat4(
    const float* srcBuffer,
    float* dstBuffer,
    float* scratchBuffer,
    int width,
    int height,
    double sigmaX,
    double sigmaY)
{
    if (!srcBuffer || !dstBuffer || !scratchBuffer || width <= 0 || height <= 0)
    {
        return;
    }

    const FractionalBoxParams bpX = ComputeFractionalBoxParams(sigmaX);
    const FractionalBoxParams bpY = ComputeFractionalBoxParams(sigmaY);

    const size_t totalFloats = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    if (bpX.isNoOp && bpY.isNoOp)
    {
        if (dstBuffer != srcBuffer)
        {
            std::memcpy(dstBuffer, srcBuffer, totalFloats * sizeof(float));
        }
        return;
    }

    const int stride = width * 4;
    const float* currentIn = srcBuffer;
    float* currentOut = scratchBuffer;

    if (!bpX.isNoOp)
    {
        for (int pass = 0; pass < 3; ++pass)
        {
            ParallelForRange(height, [&](int yBegin, int yEnd) {
                for (int y = yBegin; y < yEnd; ++y)
                {
                    BoxBlurHorizontalRow(
                        currentIn + static_cast<size_t>(y) * stride,
                        currentOut + static_cast<size_t>(y) * stride,
                        width,
                        bpX);
                }
            });
            currentIn = currentOut;
            currentOut = (currentIn == scratchBuffer) ? dstBuffer : scratchBuffer;
        }
    }

    if (!bpY.isNoOp)
    {
        for (int pass = 0; pass < 3; ++pass)
        {
            ParallelForRange(width, [&](int xBegin, int xEnd) {
                BoxBlurVerticalSlice(currentIn, currentOut, width, height, xBegin, xEnd, bpY);
            });
            currentIn = currentOut;
            currentOut = (currentIn == scratchBuffer) ? dstBuffer : scratchBuffer;
        }
    }

    if (currentIn != dstBuffer)
    {
        std::memcpy(dstBuffer, currentIn, totalFloats * sizeof(float));
    }
}

} // namespace Griddy
