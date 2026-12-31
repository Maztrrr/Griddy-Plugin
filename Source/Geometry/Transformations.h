#pragma once

#include "Geometry/Vec2.h"

#include <cmath>

namespace Griddy
{

inline constexpr double kPi = 3.14159265358979323846;

inline double DegreesToRadians(double degrees)
{
    return degrees * (kPi / 180.0);
}

struct RotationBasis
{
    double angleRadians = 0.0;
    Vec2 axisU = {1.0, 0.0}; // Rotated +X unit axis
    Vec2 axisV = {0.0, 1.0}; // Rotated +Y unit axis

    static RotationBasis FromDegrees(double degrees)
    {
        RotationBasis basis;
        basis.angleRadians = DegreesToRadians(degrees);
        const double c = std::cos(basis.angleRadians);
        const double s = std::sin(basis.angleRadians);
        basis.axisU = {c, s};
        basis.axisV = {-s, c};
        return basis;
    }

    Vec2 LocalToWorld(const Vec2& center, const Vec2& local) const
    {
        return center + axisU * local.x + axisV * local.y;
    }

    Vec2 WorldToLocal(const Vec2& center, const Vec2& world) const
    {
        const Vec2 delta = world - center;
        return {delta.Dot(axisU), delta.Dot(axisV)};
    }
};

} // namespace Griddy
