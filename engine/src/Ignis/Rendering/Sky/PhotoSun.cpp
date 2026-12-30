#include "igpch.h"
#include "PhotoSun.h"

#include <numbers>

namespace Ignis
{

namespace
{

constexpr float    k_pi           = std::numbers::pi_v<float>;
constexpr float    k_stands_out   = 64.0f; // times the median, or there is no sun
constexpr float    k_above_median = 16.0f; // where the sun ends
constexpr float    k_of_peak      = 0.02f; // likewise, for a very bright one
constexpr float    k_widest       = 0.05f; // steradians: wider than this is sky or a window
constexpr uint32_t k_bins         = 640;   // of the brightness histogram, 16 a stop
constexpr float    k_darkest_stop = -20.0f;

float luminance(const float* p)
{
    return 0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2];
}

} // namespace

Optional<PhotoSun> take_photo_sun(float* rgba, uint32_t width, uint32_t height)
{
    Vector<float> solid_angle(height);
    for (uint32_t y = 0; y < height; ++y)
    {
        solid_angle[y] = 2.0f * k_pi / width * (k_pi / height) * Math::cos((0.5f - (y + 0.5f) / height) * k_pi);
    }

    Vector<double> histogram(k_bins, 0.0);
    float          peak    = 0.0f;
    uint32_t       peak_at = 0;
    for (uint32_t i = 0; i < width * height; ++i)
    {
        const float l = luminance(&rgba[i * 4]);
        if (l > peak)
        {
            peak    = l;
            peak_at = i;
        }
        const float stop = l > 0.0f ? (Math::log2(l) - k_darkest_stop) * 16.0f : 0.0f;
        histogram[static_cast<uint32_t>(Math::clamp(stop, 0.0f, k_bins - 1.0f))] += solid_angle[i / width];
    }

    uint32_t bin = 0;
    for (double seen = histogram[0]; seen < 2.0 * k_pi && bin + 1 < k_bins; seen += histogram[bin])
    {
        ++bin;
    }
    const float median = bin == 0 ? 0.0f : Math::exp2(bin / 16.0f + k_darkest_stop);
    if (peak <= 0.0f || peak < k_stands_out * median)
    {
        return NullOpt;
    }
    const float threshold = Math::max(k_above_median * median, k_of_peak * peak);

    // The bright patch around the brightest texel, and the ring of sky around that.
    Vector<uint8_t>  seen(static_cast<size_t>(width) * height, 0);
    Vector<uint32_t> patch = {peak_at};
    Vector<uint32_t> ring;
    seen[peak_at] = 1;
    float covered = 0.0f;
    for (size_t next = 0; next < patch.size(); ++next)
    {
        const uint32_t x = patch[next] % width;
        const uint32_t y = patch[next] / width;
        covered += solid_angle[y];
        if (covered > k_widest)
        {
            return NullOpt;
        }
        const auto visit = [&](uint32_t nx, uint32_t ny)
        {
            const uint32_t i = ny * width + nx;
            if (!seen[i])
            {
                seen[i] = 1;
                (luminance(&rgba[i * 4]) > threshold ? patch : ring).push_back(i);
            }
        };
        visit((x + 1) % width, y);
        visit((x + width - 1) % width, y);
        if (y > 0)
        {
            visit(x, y - 1);
        }
        if (y + 1 < height)
        {
            visit(x, y + 1);
        }
    }

    Math::Vec3f around = Math::Vec3f::zero();
    for (const uint32_t i : ring)
    {
        around += Math::Vec3f{rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]};
    }
    if (!ring.empty())
    {
        around = around * (1.0f / ring.size());
    }

    PhotoSun sun{Math::Vec3f::zero(), Math::Vec3f::zero()};
    for (const uint32_t i : patch)
    {
        const uint32_t    y     = i / width;
        const float       phi   = ((i % width + 0.5f) / width - 0.5f) * 2.0f * k_pi;
        const float       theta = (0.5f - (y + 0.5f) / height) * k_pi;
        float*            p     = &rgba[i * 4];
        const Math::Vec3f extra = {Math::max(p[0] - around.x, 0.0f), Math::max(p[1] - around.y, 0.0f),
                                   Math::max(p[2] - around.z, 0.0f)};
        sun.irradiance += extra * solid_angle[y];
        // As equirect_uv() reads the picture.
        sun.direction +=
            Math::Vec3f{-Math::cos(theta) * Math::cos(phi), Math::sin(theta), Math::cos(theta) * Math::sin(phi)} *
            (luminance(&extra.x) * solid_angle[y]);
        p[0] = around.x;
        p[1] = around.y;
        p[2] = around.z;
    }
    sun.direction = sun.direction.normalized();
    return sun;
}

} // namespace Ignis
