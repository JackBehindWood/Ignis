#include "igpch.h"
#include "Shadows.h"
#include "Ignis/Math/Projection.h"

namespace Ignis
{

namespace
{

constexpr float    k_split_lambda  = 0.75f; // between uniform (0) and logarithmic (1) splits
constexpr uint32_t k_local_per_row = k_shadow_atlas / k_local_tile;
constexpr float    k_local_near    = 0.05f;

Math::Vec3f up_for(const Math::Vec3f& direction)
{
    return Math::abs(direction.y) < 0.99f ? Math::Vec3f{0.0f, 1.0f, 0.0f} : Math::Vec3f{0.0f, 0.0f, 1.0f};
}

void store(GPUShadowView& gpu, const ShadowView& view, float texel_size, bool perspective)
{
    constexpr float k_scale = 1.0f / k_shadow_atlas;
    gpu.view_projection     = view.view_projection;
    gpu.atlas_rect          = {view.x * k_scale, view.y * k_scale, view.size * k_scale, view.size * k_scale};
    gpu.params              = {texel_size, perspective ? 1.0f : 0.0f, 0.0f, 0.0f};
}

// A fit that only depends on the slice's shape, snapped to texels, so shadows hold still as the camera moves.
ShadowView cascade_view(const CameraData& camera, const Math::Vec3f& direction, float near_z, float far_z,
                        float& texel_size)
{
    const Math::ViewBasis basis = Math::extract_view_basis(camera.view);
    const float           tan_x = 1.0f / camera.projection.m[0];
    const float           tan_y = 1.0f / camera.projection.m[5];
    const float           k     = tan_x * tan_x + tan_y * tan_y;

    // Smallest sphere around the frustum slice, centred on the view axis.
    const float centre_z = Math::min(far_z, 0.5f * (near_z + far_z) * (1.0f + k));
    const float radius   = Math::sqrt((far_z - centre_z) * (far_z - centre_z) + far_z * far_z * k);

    const Math::Vec3f centre = camera.position + basis.forward * centre_z;
    const Math::Mat4f view   = Math::look_at(centre - direction * (2.0f * radius), centre, up_for(direction));
    Math::Mat4f       proj   = Math::ortho(-radius, radius, -radius, radius, 0.0f, 4.0f * radius);

    const Math::Vec4f origin = (proj * view) * Math::Vec4f(0.0f, 0.0f, 0.0f, 1.0f);
    const float       half   = k_cascade_tile * 0.5f;
    proj.m[12] += (std::round(origin.x * half) - origin.x * half) / half;
    proj.m[13] += (std::round(origin.y * half) - origin.y * half) / half;

    texel_size = 2.0f * radius / k_cascade_tile;
    ShadowView result;
    result.view_projection = proj * view;
    result.size            = k_cascade_tile;
    result.cascade         = true;
    return result;
}

} // namespace

Vector<ShadowView> build_shadow_views(const CameraData& camera, float shadow_distance, GPUFrameData& frame,
                                      Vector<GPULightData>& lights)
{
    Vector<ShadowView> views;

    const Math::ViewBasis basis = Math::extract_view_basis(camera.view);
    frame.camera_forward        = basis.forward;
    frame.num_cascades          = 0;

    bool has_cascades = false;
    for (uint32_t i = 0; i < frame.num_directional_lights; ++i)
    {
        GPULightData& light = lights[i];
        if (light.shadow_index < 0 || has_cascades)
        {
            light.shadow_index = -1; // one directional light has cascades
            continue;
        }
        has_cascades       = true;
        light.shadow_index = 0;

        const Math::PerspectiveParams lens   = Math::extract_perspective_params(camera.projection);
        const float                   near_z = lens.near_z;
        const float                   far_z  = Math::max(near_z * 2.0f, Math::min(lens.far_z, shadow_distance));
        float                         start  = near_z;
        for (uint32_t c = 0; c < k_shadow_cascades; ++c)
        {
            const float part    = static_cast<float>(c + 1) / k_shadow_cascades;
            const float uniform = near_z + (far_z - near_z) * part;
            const float log     = near_z * std::pow(far_z / near_z, part);
            const float end     = uniform + (log - uniform) * k_split_lambda;

            float      texel_size = 0.0f;
            ShadowView view       = cascade_view(camera, light.direction, start, end, texel_size);
            view.x                = (c % 2) * k_cascade_tile;
            view.y                = (c / 2) * k_cascade_tile;
            store(frame.shadow_views[c], view, texel_size, false);
            frame.cascade_ends[c] = end;
            views.push_back(view);
            start = end;
        }
        frame.num_cascades = k_shadow_cascades;
    }

    uint32_t local = 0;
    // Returns the index of the first of `count` consecutive tiles, or -1 when the atlas is full.
    const auto add_local = [&](const Math::Vec3f& position, const Math::Vec3f* directions, uint32_t count,
                               float half_angle, float far_z) -> int32_t
    {
        if (local + count > k_max_local_shadows)
        {
            return -1;
        }
        const uint32_t first = k_shadow_cascades + local;
        for (uint32_t i = 0; i < count; ++i, ++local)
        {
            const Math::Vec3f d = directions[i];
            ShadowView        view;
            view.view_projection = Math::perspective(2.0f * half_angle, 1.0f, k_local_near, Math::max(far_z, 1.0f)) *
                                   Math::look_at(position, position + d, up_for(d));
            view.x               = (local % k_local_per_row) * k_local_tile;
            view.y               = (local / k_local_per_row) * k_local_tile;
            view.size            = k_local_tile;
            store(frame.shadow_views[k_shadow_cascades + local], view, 2.0f * std::tan(half_angle) / k_local_tile,
                  true);
            views.push_back(view);
        }
        return static_cast<int32_t>(first);
    };

    // Spots take their tiles before points do, so they are the last to lose them when the atlas is full.
    for (GPULightData& light : lights)
    {
        if (light.type == LightType::Spot && light.shadow_index >= 0)
        {
            const float cos_outer  = -light.angle_offset / light.angle_scale;
            const float half_angle = Math::min(std::acos(Math::clamp(cos_outer, -1.0f, 1.0f)), Math::radians(85.0f));
            light.shadow_index     = add_local(light.position, &light.direction, 1, half_angle, light.radius);
        }
    }

    // The order the shader picks faces in: +X, -X, +Y, -Y, +Z, -Z.
    static const Math::Vec3f k_faces[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    // A little over 45 degrees, so the filter has texels past a face's edge.
    const float face_half_angle = std::atan(1.0f + 6.0f / k_local_tile);
    for (GPULightData& light : lights)
    {
        if (light.type == LightType::Point && light.shadow_index >= 0)
        {
            light.shadow_index = add_local(light.position, k_faces, 6, face_half_angle, light.radius);
        }
    }
    return views;
}

bool casts_into(const ShadowView& view, const Math::Vec3f& centre, float radius)
{
    const Math::Frustum frustum = Math::extract_frustum(view.view_projection);
    if (!view.cascade)
    {
        return Math::frustum_contains_sphere(frustum, centre, radius);
    }
    // Anything between the light and the box still shadows it, so the near plane does not cull.
    const Math::Vec4f  clip = view.view_projection * Math::Vec4f(centre, 1.0f);
    const Math::Mat4f& m    = view.view_projection;
    const float        sx   = Math::Vec3f{m.m[0], m.m[4], m.m[8]}.length();
    const float        sy   = Math::Vec3f{m.m[1], m.m[5], m.m[9]}.length();
    const float        sz   = Math::Vec3f{m.m[2], m.m[6], m.m[10]}.length();
    return Math::abs(clip.x) <= 1.0f + radius * sx && Math::abs(clip.y) <= 1.0f + radius * sy &&
           clip.z <= 1.0f + radius * sz;
}

} // namespace Ignis
