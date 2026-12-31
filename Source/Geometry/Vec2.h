#pragma once

#include <cmath>

namespace Griddy
{

struct Vec2
{
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2() = default;
    constexpr Vec2(double px, double py) : x(px), y(py) {}

    constexpr Vec2 operator+(const Vec2& rhs) const { return {x + rhs.x, y + rhs.y}; }
    constexpr Vec2 operator-(const Vec2& rhs) const { return {x - rhs.x, y - rhs.y}; }
    constexpr Vec2 operator*(double s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(double s) const { return {x / s, y / s}; }

    constexpr double Dot(const Vec2& rhs) const { return x * rhs.x + y * rhs.y; }
    constexpr double Cross(const Vec2& rhs) const { return x * rhs.y - y * rhs.x; }
    constexpr double LengthSq() const { return x * x + y * y; }

    double Length() const { return std::hypot(x, y); }

    Vec2 Normalized(const Vec2& fallback = {1.0, 0.0}) const
    {
        const double len = Length();
        if (len <= 1e-12)
        {
            return fallback;
        }
        return {x / len, y / len};
    }

    constexpr Vec2 PerpCW() const { return {-y, x}; }
};

inline constexpr Vec2 operator*(double s, const Vec2& v)
{
    return {v.x * s, v.y * s};
}

} // namespace Griddy
