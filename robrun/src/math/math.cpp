#include "math/math.hpp"

#include <algorithm>

namespace rr {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRad2Deg = 180.0f / kPi;
constexpr float kDeg2Rad = kPi / 180.0f;

}  // namespace

bool IsFinite(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool PlausibleCoord(const Vec3& v, float limit) {
    if (!IsFinite(v)) {
        return false;
    }
    return std::fabs(v.x) <= limit && std::fabs(v.y) <= limit && std::fabs(v.z) <= limit;
}

float Length(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

float Distance(const Vec3& a, const Vec3& b) { return Length(b - a); }

Vec3 Normalized(const Vec3& v) {
    const float len = Length(v);
    if (!(len > 1.0e-6f)) {
        return {};
    }
    return v * (1.0f / len);
}

bool WorldToScreen(const Matrix4& vp, MatrixLayout layout, const Vec3& world, int width,
                   int height, Vec2& out) {
    if (width <= 0 || height <= 0 || !IsFinite(world)) {
        return false;
    }
    float r[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 4; ++i) {
        if (layout == MatrixLayout::RowMajor) {
            r[i] = vp.m[i][0] * world.x + vp.m[i][1] * world.y + vp.m[i][2] * world.z + vp.m[i][3];
        } else {
            r[i] = vp.m[0][i] * world.x + vp.m[1][i] * world.y + vp.m[2][i] * world.z + vp.m[3][i];
        }
    }
    if (!std::isfinite(r[0]) || !std::isfinite(r[1]) || !std::isfinite(r[3])) {
        return false;
    }
    if (r[3] < 0.098f) {
        return false;  // on or behind the near plane
    }
    const float inv = 1.0f / r[3];
    const float ndc_x = r[0] * inv;
    const float ndc_y = r[1] * inv;
    if (std::fabs(ndc_x) > 8.0f || std::fabs(ndc_y) > 8.0f) {
        return false;  // absurdly off-screen, almost always a bad matrix read
    }
    out.x = (static_cast<float>(width) * 0.5f) * (1.0f + ndc_x);
    out.y = (static_cast<float>(height) * 0.5f) * (1.0f - ndc_y);
    return std::isfinite(out.x) && std::isfinite(out.y);
}

Vec3 NormalizeAngles(Vec3 a) {
    if (!std::isfinite(a.x)) {
        a.x = 0.0f;
    }
    if (!std::isfinite(a.y)) {
        a.y = 0.0f;
    }
    while (a.y > 180.0f) {
        a.y -= 360.0f;
    }
    while (a.y < -180.0f) {
        a.y += 360.0f;
    }
    a.x = std::clamp(a.x, -89.0f, 89.0f);
    a.z = 0.0f;
    return a;
}

Vec3 CalcAngles(const Vec3& from, const Vec3& to, UpAxis up) {
    const Vec3 d = to - from;
    Vec3 a{};
    if (up == UpAxis::Z) {
        const float flat = std::sqrt(d.x * d.x + d.y * d.y);
        a.x = -(std::atan2(d.z, flat) * kRad2Deg);
        a.y = std::atan2(d.y, d.x) * kRad2Deg;
    } else {
        const float flat = std::sqrt(d.x * d.x + d.z * d.z);
        a.x = -(std::atan2(d.y, flat) * kRad2Deg);
        a.y = std::atan2(d.x, d.z) * kRad2Deg;
    }
    a.z = 0.0f;
    return NormalizeAngles(a);
}

Vec3 AngleDelta(const Vec3& from, const Vec3& to) {
    Vec3 d{to.x - from.x, to.y - from.y, 0.0f};
    while (d.y > 180.0f) {
        d.y -= 360.0f;
    }
    while (d.y < -180.0f) {
        d.y += 360.0f;
    }
    while (d.x > 180.0f) {
        d.x -= 360.0f;
    }
    while (d.x < -180.0f) {
        d.x += 360.0f;
    }
    return d;
}

Vec3 ApproachAngles(const Vec3& current, const Vec3& target, float smoothing) {
    if (!(smoothing > 1.0f)) {
        return NormalizeAngles(target);
    }
    const Vec3 d = AngleDelta(current, target);
    return NormalizeAngles({current.x + d.x / smoothing, current.y + d.y / smoothing, 0.0f});
}

Vec3 ForwardFromAngles(const Vec3& angles, UpAxis up) {
    const float p = angles.x * kDeg2Rad;
    const float y = angles.y * kDeg2Rad;
    if (up == UpAxis::Z) {
        return {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), -std::sin(p)};
    }
    return {std::cos(p) * std::sin(y), -std::sin(p), std::cos(p) * std::cos(y)};
}

Vec3 RightFromAngles(const Vec3& angles, UpAxis up) {
    const float y = angles.y * kDeg2Rad;
    if (up == UpAxis::Z) {
        return {std::sin(y), -std::cos(y), 0.0f};
    }
    return {std::cos(y), 0.0f, -std::sin(y)};
}

Vec3 UpVector(UpAxis up) {
    if (up == UpAxis::Z) {
        return {0.0f, 0.0f, 1.0f};
    }
    return {0.0f, 1.0f, 0.0f};
}

float ScreenDistance(const Vec2& a, const Vec2& b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return std::sqrt(dx * dx + dy * dy);
}

float AngularDistance(const Vec3& a, const Vec3& b) {
    const Vec3 d = AngleDelta(a, b);
    return std::sqrt(d.x * d.x + d.y * d.y);
}

}  // namespace rr
