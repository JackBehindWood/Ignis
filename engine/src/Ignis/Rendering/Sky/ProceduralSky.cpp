#include "igpch.h"
#include "ProceduralSky.h"

#include "Ignis/Math/Math.h"

namespace Ignis
{

Vector<float> make_procedural_sky(uint32_t width, uint32_t height, bool sun)
{
    using Math::Vec3f;
    const Vec3f k_zenith  = {0.10f, 0.22f, 0.55f};
    const Vec3f k_horizon = {0.60f, 0.70f, 0.85f};
    const Vec3f k_ground  = {0.16f, 0.14f, 0.12f};
    const Vec3f k_sun     = {1.0f, 0.92f, 0.80f};
    const Vec3f sun_dir   = Math::normalized(Vec3f{0.45f, 0.65f, -0.60f});

    const auto mix = [](const Vec3f& a, const Vec3f& b, float t) { return a + (b - a) * t; };

    Vector<float> pixels(static_cast<size_t>(width) * height * 4);
    float*        out = pixels.data();
    for (uint32_t y = 0; y < height; ++y)
    {
        const float elevation = (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(height)) * Math::pi;
        const float up        = Math::sin(elevation);
        for (uint32_t x = 0; x < width; ++x)
        {
            const float azimuth = ((static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f) * Math::tau;
            const Vec3f dir     = {Math::cos(elevation) * Math::cos(azimuth), up,
                                   Math::cos(elevation) * Math::sin(azimuth)};

            Vec3f       colour    = up >= 0.0f ? mix(k_horizon, k_zenith, std::sqrt(up))
                                               : mix(k_horizon, k_ground, std::min(1.0f, -up * 12.0f));
            const float alignment = sun ? std::max(0.0f, Math::dot(dir, sun_dir)) : 0.0f;
            colour = colour + k_sun * (std::pow(alignment, 2000.0f) * 20.0f + std::pow(alignment, 64.0f) * 0.35f);

            *out++ = colour.x;
            *out++ = colour.y;
            *out++ = colour.z;
            *out++ = 1.0f;
        }
    }
    return pixels;
}

} // namespace Ignis
