#pragma once

#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Lighting/PhotoSun.h"

namespace Ignis
{

// The cubemaps one sky lights and draws with.
struct EnvironmentMaps
{
    SharedPtr<RenderTexture2D> radiance;
    SharedPtr<RenderTexture2D> irradiance;
    SharedPtr<RenderTexture2D> prefilter;
    Optional<PhotoSun>         sun; // left out of the two maps that light

    explicit operator bool() const
    {
        return radiance && irradiance && prefilter;
    }
};

// Camera basis scaled by the half field of view, so that forward + right * x + up * y is the ray through NDC (x, y).
struct alignas(16) SkyCamera
{
    Math::Vec4f right;
    Math::Vec4f up;
    Math::Vec4f forward;
    Math::Vec4f scale = {1.0f, 1.0f, 1.0f, 0.0f}; // the sky's maps to scene radiance

    static SkyCamera from_matrices(const Math::Mat4f& view, const Math::Mat4f& projection)
    {
        const auto axis = [&](int row, float scale)
        {
            const Math::Vec4f r = view.row(row);
            return Math::Vec4f(r.x * scale, r.y * scale, r.z * scale, 0.0f);
        };
        // perspective() looks down +z or -z depending on handedness; the sign of w tells which.
        const float facing = projection.row(3).z < 0.0f ? -1.0f : 1.0f;
        return {axis(0, 1.0f / projection.row(0).x), axis(1, 1.0f / projection.row(1).y), axis(2, facing)};
    }
};

} // namespace Ignis
