#pragma once
#include "runtime_protocol.hpp"
#include <algorithm>
#include <cmath>

namespace V25Port::HitboxMath {

struct Ray { Vec3 origin; Vec3 direction; };
struct Matrix4x4 { float m[16]; };

inline Vec3 add(Vec3 a, Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3 sub(Vec3 a, Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 mul(Vec3 a, float s) { return {a.x*s,a.y*s,a.z*s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline float length_sq(Vec3 a) { return dot(a,a); }
inline float length(Vec3 a) { return std::sqrt(length_sq(a)); }
inline Vec3 normalize(Vec3 a) { const float l=length(a); return l>1.0e-6f?mul(a,1.0f/l):Vec3{}; }

// Unity Matrix4x4 uses column-major logical indexing; the native float layout
// matches m[row + column*4]. These helpers reproduce MultiplyPoint3x4/Vector.
inline Vec3 multiply_point3x4(const Matrix4x4& a, Vec3 v) {
    return {
        a.m[0]*v.x + a.m[4]*v.y + a.m[8]*v.z + a.m[12],
        a.m[1]*v.x + a.m[5]*v.y + a.m[9]*v.z + a.m[13],
        a.m[2]*v.x + a.m[6]*v.y + a.m[10]*v.z + a.m[14]
    };
}
inline Vec3 multiply_vector(const Matrix4x4& a, Vec3 v) {
    return {
        a.m[0]*v.x + a.m[4]*v.y + a.m[8]*v.z,
        a.m[1]*v.x + a.m[5]*v.y + a.m[9]*v.z,
        a.m[2]*v.x + a.m[6]*v.y + a.m[10]*v.z
    };
}

inline bool intersect_sphere(const Ray& ray, Vec3 center, float radius, float& t) {
    const Vec3 d = normalize(ray.direction);
    if (length_sq(d) < 0.5f || radius <= 0.0f) return false;
    const Vec3 oc = sub(ray.origin, center);
    const float b = dot(oc, d);
    const float c = dot(oc, oc) - radius*radius;
    const float disc = b*b - c;
    if (disc < 0.0f) return false;
    const float s = std::sqrt(disc);
    float candidate = -b - s;
    if (candidate < 0.0f) candidate = -b + s;
    if (candidate < 0.0f) return false;
    t = candidate;
    return true;
}


inline float safe_acos(float v) { return std::acos(std::clamp(v, -1.0f, 1.0f)); }

// Returns the smallest direction change that brings a ray from an expanded
// virtual aperture back inside the canonical unit sphere. The geometry itself
// is never modified. Retained as a math test helper; v16 does not rewrite the firing Ray.
inline bool minimal_unit_sphere_steer(const Ray& ray, Vec3 center, float expanded_radius,
                                      Vec3& corrected_direction, float& correction_rad) {
    const Vec3 d = normalize(ray.direction);
    if (length_sq(d) < 0.5f || !std::isfinite(expanded_radius) || expanded_radius <= 1.0f) return false;
    const Vec3 to_center = sub(center, ray.origin);
    const float center_distance = length(to_center);
    if (!std::isfinite(center_distance) || center_distance <= 1.0005f) return false;
    const Vec3 u = mul(to_center, 1.0f / center_distance);
    const float cos_theta = std::clamp(dot(d, u), -1.0f, 1.0f);
    const float theta = safe_acos(cos_theta);
    constexpr float kPiHalf = 1.57079632679f;
    const float canonical_alpha = std::asin(std::clamp(1.0f / center_distance, 0.0f, 1.0f));
    const float expanded_alpha = center_distance <= expanded_radius ? kPiHalf
        : std::asin(std::clamp(expanded_radius / center_distance, 0.0f, 1.0f));
    if (theta <= canonical_alpha + 0.00025f) return false; // already native
    if (theta > expanded_alpha + 0.00025f) return false;  // outside requested aperture

    Vec3 tangent_axis = sub(d, mul(u, cos_theta));
    const float tangent_len = length(tangent_axis);
    if (!std::isfinite(tangent_len) || tangent_len <= 1.0e-5f) return false;
    tangent_axis = mul(tangent_axis, 1.0f / tangent_len);
    const float target_angle = std::max(0.0f, canonical_alpha - 0.0025f);
    corrected_direction = normalize(add(mul(u, std::cos(target_angle)),
                                        mul(tangent_axis, std::sin(target_angle))));
    correction_rad = safe_acos(dot(d, corrected_direction));
    return length_sq(corrected_direction) > 0.5f && std::isfinite(correction_rad) && correction_rad > 0.0f;
}

inline float sanitize_scale(float base, float multiplier) {
    const float value = base * multiplier;
    return std::clamp(value, 1.0f, 14.0f);
}

} // namespace V25Port::HitboxMath
