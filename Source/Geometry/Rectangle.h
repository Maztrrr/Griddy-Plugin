#pragma once

#include "Geometry/Vec2.h"

#include <algorithm>

namespace Griddy
{

struct Bounds2D
{
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;

    constexpr double Width() const { return std::max(0.0, right - left); }
    constexpr double Height() const { return std::max(0.0, bottom - top); }
    constexpr bool IsEmpty() const { return left >= right || top >= bottom; }
};

struct NormalizedRectangle
{
    double left = 0.0;
    double top = 0.0;
    double right = 0.0;
    double bottom = 0.0;

    static NormalizedRectangle FromPoints(const Vec2& p1, const Vec2& p2)
    {
        NormalizedRectangle r;
        r.left = std::min(p1.x, p2.x);
        r.right = std::max(p1.x, p2.x);
        r.top = std::min(p1.y, p2.y);
        r.bottom = std::max(p1.y, p2.y);
        return r;
    }

    double Width() const { return right - left; }
    double Height() const { return bottom - top; }
    Vec2 Center() const { return {(left + right) * 0.5, (top + bottom) * 0.5}; }
    Vec2 HalfExtents() const { return {(right - left) * 0.5, (bottom - top) * 0.5}; }

    bool IsZeroWidth(double eps = 1e-9) const { return Width() <= eps; }
    bool IsZeroHeight(double eps = 1e-9) const { return Height() <= eps; }
    bool IsDegenerate(double eps = 1e-9) const { return IsZeroWidth(eps) || IsZeroHeight(eps); }
};

} // namespace Griddy
