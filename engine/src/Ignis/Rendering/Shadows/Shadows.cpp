#include "igpch.h"
#include "Shadows.h"
#include "Ignis/Math/Projection.h"

namespace Ignis
{

namespace
{

constexpr float k_split_lambda = 0.75f; // between uniform (0) and logarithmic (1) splits
constexpr float k_local_near   = 0.05f;

Math::Vec3f up_for(const Math::Vec3f& direction)
{
    return Math::abs(direction.y) < 0.99f ? Math::Vec3f{0.0f, 1.0f, 0.0f} : Math::Vec3f{0.0f, 0.0f, 1.0f};
}

void store(GPUShadowView& gpu, const ShadowView& view, float texel_size, bool perspective, float fade)
{
    constexpr float k_scale = 1.0f / k_shadow_atlas;
    gpu.view_projection     = view.view_projection;
    gpu.atlas_rect          = {view.x * k_scale, view.y * k_scale, view.size * k_scale, view.size * k_scale};
    gpu.params              = {texel_size, perspective ? 1.0f : 0.0f, fade, 0.0f};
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
    result.frustum         = Math::extract_frustum(result.view_projection);
    result.size            = k_cascade_tile;
    result.cascade         = true;
    return result;
}

} // namespace

Vector<ShadowView> build_shadow_views(const CameraData& camera, float shadow_distance, GPUFrameData& frame,
                                      Vector<GPULightData>& lights, const Vector<uint64_t>& keys, ShadowAtlas& atlas,
                                      float delta_time, Vector<GPUShadowView>& data)
{
    IG_CORE_ASSERT(keys.size() == lights.size(), "every light needs a key");
    Vector<ShadowView> views;
    data.assign(k_shadow_cascades, GPUShadowView{});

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
            store(data[c], view, texel_size, false, 1.0f);
            frame.cascade_ends[c] = end;
            views.push_back(view);
            start = end;
        }
        frame.num_cascades = k_shadow_cascades;
    }

    // Punctual lights come most important first, which is the order they are granted tiles in.
    Vector<ShadowRequest> requests;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const GPULightData& light = lights[i];
        if (light.type != LightType::Directional && light.shadow_index >= 0)
        {
            requests.push_back({keys[i], light.type == LightType::Spot ? 1u : 6u, k_local_tile});
        }
    }
    atlas.update(requests, delta_time);

    // The order the shader picks faces in: +X, -X, +Y, -Y, +Z, -Z.
    static const Math::Vec3f k_faces[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

    for (size_t i = 0; i < lights.size(); ++i)
    {
        GPULightData& light = lights[i];
        if (light.type == LightType::Directional || light.shadow_index < 0)
        {
            continue;
        }
        const ShadowGrant* grant = atlas.find(keys[i]);
        if (!grant)
        {
            light.shadow_index = -1;
            continue;
        }

        const bool spot = light.type == LightType::Spot;
        // A little over 45 degrees, so the filter has texels past a face's edge.
        float half_angle = std::atan(1.0f + 6.0f / grant->size);
        if (spot)
        {
            const float cos_outer = -light.angle_offset / light.angle_scale;
            half_angle            = Math::min(std::acos(Math::clamp(cos_outer, -1.0f, 1.0f)), Math::radians(85.0f));
        }

        light.shadow_index = static_cast<int32_t>(data.size());
        for (uint32_t face = 0; face < grant->count; ++face)
        {
            const Math::Vec3f d = spot ? light.direction : k_faces[face];
            ShadowView        view;
            view.view_projection =
                Math::perspective(2.0f * half_angle, 1.0f, k_local_near, Math::max(light.radius, 1.0f)) *
                Math::look_at(light.position, light.position + d, up_for(d));
            view.frustum = Math::extract_frustum(view.view_projection);
            view.origin  = light.position;
            view.range   = Math::max(light.radius, 1.0f);
            view.x       = grant->x[face];
            view.y       = grant->y[face];
            view.size    = grant->size;
            store(data.emplace_back(), view, 2.0f * std::tan(half_angle) / grant->size, true, grant->fade);
            views.push_back(view);
        }
    }
    return views;
}

bool casts_into(const ShadowView& view, const Math::Vec3f& centre, float radius)
{
    if (!view.cascade)
    {
        const Math::Vec3f to    = centre - view.origin;
        const float       reach = view.range + radius;
        // The range first: it rejects most casters for all six faces of a point light. A cube face reaches further
        // at its corners than the light does, where nothing is lit.
        return Math::dot(to, to) <= reach * reach && Math::frustum_contains_sphere(view.frustum, centre, radius);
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
