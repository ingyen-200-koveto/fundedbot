#pragma once

// Pure geometry. No process access, no Windows, no game state, so every
// function here is testable without the game running.
//
// Coordinate conventions, all build-dependent and therefore switchable:
//   UpAxis::Z  - X forward, Y right, Z up; yaw measured from +X toward +Y.
//   UpAxis::Y  - X right, Y up, Z forward, left-handed; yaw from +Z toward +X.
//   Pitch is negative-up in both (Source convention). AimSettings::invert_pitch
//   flips it if the target build signs pitch the other way.
//   MatrixLayout::RowMajor means v' = M * v with m[row][col]; ColumnMajor is
//   that matrix transposed, which is a one-flag change, not a different maths.

#include <cmath>
#include <cstdint>

namespace rr {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3& operator+=(const Vec3& o) {
        x += o.x;
        y += o.y;
        z += o.z;
        return *this;
    }
};

struct Matrix4 {
    float m[4][4] = {};
};

enum class MatrixLayout : std::uint8_t { RowMajor = 0, ColumnMajor = 1 };
enum class UpAxis : std::uint8_t { Z = 0, Y = 1 };

bool IsFinite(const Vec3& v);
bool PlausibleCoord(const Vec3& v, float limit);
float Length(const Vec3& v);
float Distance(const Vec3& a, const Vec3& b);
Vec3 Normalized(const Vec3& v);

bool WorldToScreen(const Matrix4& vp, MatrixLayout layout, const Vec3& world, int width,
                   int height, Vec2& out);

Vec3 CalcAngles(const Vec3& from, const Vec3& to, UpAxis up);
Vec3 NormalizeAngles(Vec3 a);
Vec3 AngleDelta(const Vec3& from, const Vec3& to);
Vec3 ApproachAngles(const Vec3& current, const Vec3& target, float smoothing);

Vec3 ForwardFromAngles(const Vec3& angles, UpAxis up);
Vec3 RightFromAngles(const Vec3& angles, UpAxis up);
Vec3 UpVector(UpAxis up);

float ScreenDistance(const Vec2& a, const Vec2& b);
float AngularDistance(const Vec3& a, const Vec3& b);

}  // namespace rr
