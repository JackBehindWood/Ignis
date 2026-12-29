#pragma once

#include "Ignis/Rendering/Pipeline/RenderScene.h"

#include <cmath>
#include <limits>

// What screen space effects approximate, traced against boxes on the CPU.
namespace IgnisTests
{

struct Box
{
    Ignis::Math::Vec3f centre;
    Ignis::Math::Vec3f size;
};

struct Hit
{
    float              distance = std::numeric_limits<float>::infinity();
    Ignis::Math::Vec3f normal;

    bool any() const
    {
        return distance < std::numeric_limits<float>::infinity();
    }
};

inline Hit trace(const Ignis::Vector<Box>& boxes, Ignis::Math::Vec3f origin, Ignis::Math::Vec3f direction)
{
    Hit         closest;
    const float o[3] = {origin.x, origin.y, origin.z};
    const float d[3] = {direction.x, direction.y, direction.z};
    for (const Box& box : boxes)
    {
        const float c[3]  = {box.centre.x, box.centre.y, box.centre.z};
        const float s[3]  = {box.size.x, box.size.y, box.size.z};
        float       enter = -std::numeric_limits<float>::infinity();
        float       leave = std::numeric_limits<float>::infinity();
        int         face  = 0;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float inverse = 1.0f / d[axis];
            float       near    = (c[axis] - 0.5f * s[axis] - o[axis]) * inverse;
            float       far     = (c[axis] + 0.5f * s[axis] - o[axis]) * inverse;
            if (near > far)
            {
                std::swap(near, far);
            }
            if (near > enter)
            {
                enter = near;
                face  = axis;
            }
            leave = std::min(leave, far);
        }
        if (enter <= leave && enter > 1e-4f && enter < closest.distance)
        {
            float n[3]       = {0.0f, 0.0f, 0.0f};
            n[face]          = d[face] > 0.0f ? -1.0f : 1.0f;
            closest.distance = enter;
            closest.normal   = {n[0], n[1], n[2]};
        }
    }
    return closest;
}

struct Surface
{
    bool               found = false;
    Ignis::Math::Vec3f position;
    Ignis::Math::Vec3f normal;
};

// The surface a perspective camera sees at the centre of a pixel.
inline Surface surface_at(const Ignis::Vector<Box>& boxes, const Ignis::CameraData& camera, uint32_t x, uint32_t y,
                          uint32_t size)
{
    using namespace Ignis;
    const Math::Mat4f& v = camera.view;
    const float        u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size) * 2.0f - 1.0f;
    const float        w = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(size) * 2.0f;
    const Math::Vec3f  right{v.m[0], v.m[4], v.m[8]}, up{v.m[1], v.m[5], v.m[9]}, forward{v.m[2], v.m[6], v.m[10]};
    const Math::Vec3f  direction =
        Math::normalized(forward + right * (u / camera.projection.m[0]) + up * (w / camera.projection.m[5]));
    const Hit hit = trace(boxes, camera.position, direction);
    if (!hit.any())
    {
        return {};
    }
    return {true, camera.position + direction * hit.distance, hit.normal};
}

struct Openness
{
    float              visibility = 1.0f; // cosine weighted
    Ignis::Math::Vec3f bent;
};

// The part of the hemisphere with nothing within `radius`.
inline Openness openness(const Ignis::Vector<Box>& boxes, const Surface& surface, float radius, uint32_t rays = 1024)
{
    using namespace Ignis;
    const Math::Vec3f n = surface.normal;
    const Math::Vec3f t = Math::normalized(
        Math::cross(std::abs(n.y) < 0.9f ? Math::Vec3f{0.0f, 1.0f, 0.0f} : Math::Vec3f{1.0f, 0.0f, 0.0f}, n));
    const Math::Vec3f b      = Math::cross(n, t);
    const Math::Vec3f origin = surface.position + n * 0.001f;
    Math::Vec3f       bent{0.0f, 0.0f, 0.0f};
    uint32_t          open = 0;
    for (uint32_t i = 0; i < rays; ++i)
    {
        const float       u1 = (static_cast<float>(i) + 0.5f) / static_cast<float>(rays);
        const float       u2 = std::fmod(static_cast<float>(i) * 0.61803398875f, 1.0f);
        const float       r = std::sqrt(u1), phi = 6.28318530718f * u2;
        const Math::Vec3f direction = t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * std::sqrt(1.0f - u1);
        if (trace(boxes, origin, direction).distance > radius)
        {
            bent = bent + direction;
            ++open;
        }
    }
    return {static_cast<float>(open) / static_cast<float>(rays), open ? Math::normalized(bent) : n};
}

// The share of a cosine weighted hemisphere in which `source` is the first thing seen, within `radius`.
inline float share_of(const Ignis::Vector<Box>& boxes, const Box& source, const Surface& surface, float radius,
                      uint32_t rays = 1024)
{
    using namespace Ignis;
    const Math::Vec3f n = surface.normal;
    const Math::Vec3f t = Math::normalized(
        Math::cross(std::abs(n.y) < 0.9f ? Math::Vec3f{0.0f, 1.0f, 0.0f} : Math::Vec3f{1.0f, 0.0f, 0.0f}, n));
    const Math::Vec3f b      = Math::cross(n, t);
    const Math::Vec3f origin = surface.position + n * 0.001f;
    const Vector<Box> alone{source};
    uint32_t          hits = 0;
    for (uint32_t i = 0; i < rays; ++i)
    {
        const float       u1 = (static_cast<float>(i) + 0.5f) / static_cast<float>(rays);
        const float       u2 = std::fmod(static_cast<float>(i) * 0.61803398875f, 1.0f);
        const float       r = std::sqrt(u1), phi = 6.28318530718f * u2;
        const Math::Vec3f direction = t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * std::sqrt(1.0f - u1);
        const float       to_source = trace(alone, origin, direction).distance;
        hits += to_source <= radius && to_source <= trace(boxes, origin, direction).distance;
    }
    return static_cast<float>(hits) / static_cast<float>(rays);
}

} // namespace IgnisTests
