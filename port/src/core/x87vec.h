// The x87-exact vector and matrix helpers the space and ground battles share
// (the original's 0x4015a0..0x402990 routines). Intermediates are doubles (the
// x87 runs at 53-bit precision); every fstp DWORD is a float conversion.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace ig2::x87 {

inline float f32(double v) { return static_cast<float>(v); }
inline double d(float v) { return static_cast<double>(v); }

// CreateRotationMatrixFromEuler (0x4019c0)(a, b, c, out[9])
inline void rotation_from_euler(float a, float b, float c, float* out)
{
    const float sa = f32(std::sin(static_cast<double>(a))), ca = f32(std::cos(static_cast<double>(a)));
    const float sb = f32(std::sin(static_cast<double>(b))), cb = f32(std::cos(static_cast<double>(b)));
    const float sc = f32(std::sin(static_cast<double>(c))), cc = f32(std::cos(static_cast<double>(c)));
    out[6] = sb;
    out[0] = f32(static_cast<double>(cc) * cb);
    const float t = f32(static_cast<double>(cc) * sb);
    out[1] = f32(-(static_cast<double>(t) * sa) - static_cast<double>(sc) * ca);
    out[2] = f32(static_cast<double>(sc) * sa - static_cast<double>(t) * ca);
    out[3] = f32(static_cast<double>(sc) * cb);
    const float u = f32(static_cast<double>(sc) * sb);
    out[4] = f32(static_cast<double>(cc) * ca - static_cast<double>(u) * sa);
    out[5] = f32(-(static_cast<double>(u) * ca) - static_cast<double>(cc) * sa);
    out[7] = f32(static_cast<double>(cb) * sa);
    out[8] = f32(static_cast<double>(cb) * ca);
}

// VectorNormalize (0x401c60)(v): in place; the length x*x + y*y + z*z (in that order)
// to a float; a zero length leaves v as it is. Returns the length.
inline float vector_normalize(float* v)
{
    const double sq = static_cast<double>(v[0]) * v[0] + static_cast<double>(v[1]) * v[1] + static_cast<double>(v[2]) * v[2];
    const float len = f32(std::sqrt(sq));
    if (len != 0.0f)
        for (int k = 0; k < 3; k++)
            v[k] = f32(static_cast<double>(v[k]) / len);
    return len;
}

// Vector3_Subtract (0x401570)(a, b, out): out = b - a
inline void subtract(const float* a, const float* b, float* out)
{
    for (int k = 0; k < 3; k++)
        out[k] = b[k] - a[k];
}

// CalculateStrangeVectorDistance (0x4015a0)(a, b): the angle between two unit vectors,
// 2 * asin(min(|b - a|, 2) / 2), to a float
inline float vector_angle(const float* a, const float* b)
{
    float t[3];
    subtract(a, b, t);
    float len = f32(std::sqrt(d(t[2]) * t[2] + d(t[0]) * t[0] + d(t[1]) * t[1]));
    if (len > 2.0f)
        len = 2.0f;
    const double h = std::asin(d(len) / 2.0);
    return f32(h + h);
}

// Matrix3x3Multiply (0x401750)(a, b, out): out = b * a, each sum in the original's order
inline void mat_mul(const float* a, const float* b, float* out)
{
    float o[9];
    o[0] = f32(d(a[0]) * b[0] + d(a[3]) * b[1] + d(b[2]) * a[6]);
    o[1] = f32(d(a[4]) * b[1] + d(a[1]) * b[0] + d(a[7]) * b[2]);
    o[2] = f32(d(a[5]) * b[1] + d(a[2]) * b[0] + d(a[8]) * b[2]);
    o[3] = f32(d(a[3]) * b[4] + d(b[5]) * a[6] + d(b[3]) * a[0]);
    o[4] = f32(d(a[7]) * b[5] + d(a[4]) * b[4] + d(a[1]) * b[3]);
    o[5] = f32(d(a[8]) * b[5] + d(a[5]) * b[4] + d(a[2]) * b[3]);
    o[6] = f32(d(a[0]) * b[6] + d(a[3]) * b[7] + d(a[6]) * b[8]);
    o[7] = f32(d(a[7]) * b[8] + d(a[4]) * b[7] + d(a[1]) * b[6]);
    o[8] = f32(d(a[8]) * b[8] + d(a[5]) * b[7] + d(a[2]) * b[6]);
    std::memcpy(out, o, sizeof o);
}

// CreateRotationMatrix (0x401af0)(axis, angle, out): from the quaternion of half the angle
inline void rotation_matrix(const float* axis, float angle, float* out)
{
    const float h = f32(d(angle) / 2.0);
    const float w = f32(std::cos(d(h))), sn = f32(std::sin(d(h)));
    const float x = f32(d(sn) * axis[0]), y = f32(d(sn) * axis[1]), z = f32(d(sn) * axis[2]);
    const float x2 = x + x, y2 = y + y, z2 = z + z;
    const float wx = f32(d(x2) * w), wy = f32(d(y2) * w), wz = f32(d(z2) * w);
    const float xx = f32(d(x2) * x), xy = f32(d(y2) * x), xz = f32(d(z2) * x);
    const float yy = f32(d(y2) * y), yz = f32(d(z2) * y), zz = f32(d(z2) * z);
    out[0] = f32(1.0 - (d(zz) + yy));
    out[1] = f32(d(xy) - wz);
    out[2] = f32(d(xz) + wy);
    out[3] = f32(d(xy) + wz);
    out[4] = f32(1.0 - (d(zz) + xx));
    out[5] = f32(d(yz) - wx);
    out[6] = f32(d(xz) - wy);
    out[7] = f32(d(yz) + wx);
    out[8] = f32(1.0 - (d(yy) + xx));
}

// CreateViewMatrixFromVectors (0x402990)(forward, up, -, out): side = up x forward
// and its cross with the forward, each normalized when not zero; all negated.
inline void view_matrix(const float* f, const float* u, float* out)
{
    float r[3] = {f32(d(u[2]) * f[1] - d(f[2]) * u[1]), f32(d(f[2]) * u[0] - d(f[0]) * u[2]), f32(d(f[0]) * u[1] - d(u[0]) * f[1])};
    float len = f32(std::sqrt(d(r[2]) * r[2] + d(r[1]) * r[1] + d(r[0]) * r[0]));
    if (len != 0.0f)
        for (float& v : r)
            v = f32(d(v) / len);
    float s[3] = {f32(d(r[2]) * f[1] - d(r[1]) * f[2]), f32(d(r[0]) * f[2] - d(r[2]) * f[0]), f32(d(r[1]) * f[0] - d(r[0]) * f[1])};
    len = f32(std::sqrt(d(s[2]) * s[2] + d(s[1]) * s[1] + d(s[0]) * s[0]));
    if (len != 0.0f)
        for (float& v : s)
            v = f32(d(v) / len);
    const float o[9] = {-f[0], -s[0], -r[0], -f[1], -s[1], -r[1], -f[2], -s[2], -r[2]};
    std::memcpy(out, o, sizeof o);
}

// Matrix3x3_Transpose (0x401840)(m, out)
inline void transpose(const float* m, float* out)
{
    float o[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            o[i * 3 + j] = m[j * 3 + i];
    std::memcpy(out, o, sizeof o);
}

// Vector3_Distance (0x402030)(a, b): the differences as floats, the squares summed
// z, y, x in 53-bit precision, sqrt, to a float.
inline float vector3_distance(const float* a, const float* b)
{
    const float d0 = b[0] - a[0], d1 = b[1] - a[1], d2 = b[2] - a[2];
    return f32(std::sqrt(d(d2) * d2 + d(d1) * d1 + d(d0) * d0));
}

} // namespace ig2::x87
