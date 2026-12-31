#pragma once

#include <algorithm>
#include <cmath>

namespace Griddy
{

struct FractionalBoxParams
{
    int intRadius = 0;    // Integer core half-width >= 0
    float edgeWeight = 0.0f; // Fractional weight in [0, 1) on taps ±(intRadius + 1)
    float invTotalWeight = 1.0f;
    bool isNoOp = true;
};

/**
 * Computes parameters for a 3-pass separable fractional sliding-sum box blur
 * whose variance matches a Gaussian of standard deviation `sigma`:
 *   3 * ((w^2 - 1) / 12) = sigma^2  =>  w = sqrt(4 * sigma^2 + 1).
 * Fractional border taps eliminate integer-radius popping during animation.
 */
inline FractionalBoxParams ComputeFractionalBoxParams(double sigma)
{
    FractionalBoxParams p;
    if (sigma <= 1e-4)
    {
        p.isNoOp = true;
        return p;
    }

    const double wIdeal = std::sqrt(4.0 * sigma * sigma + 1.0);
    const double radius = std::max(0.0, 0.5 * (wIdeal - 1.0));
    const int ri = static_cast<int>(std::floor(radius));
    const double frac = radius - static_cast<double>(ri);
    const double totalWeight = static_cast<double>(2 * ri + 1) + 2.0 * frac;

    p.intRadius = ri;
    p.edgeWeight = static_cast<float>(frac);
    p.invTotalWeight = static_cast<float>(1.0 / std::max(1.0, totalWeight));
    p.isNoOp = (ri == 0 && frac <= 1e-5);
    return p;
}

/**
 * Conservative pixel margin required around an output region for PreRender checkout.
 */
inline int ComputeBlurCheckoutMargin(double sigma)
{
    if (sigma <= 1e-4)
    {
        return 0;
    }
    const FractionalBoxParams bp = ComputeFractionalBoxParams(sigma);
    const int perPassReach = bp.intRadius + (bp.edgeWeight > 0.0f ? 1 : 0);
    return 3 * perPassReach;
}

} // namespace Griddy
