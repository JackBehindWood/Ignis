#include "igpch.h"
#include "Shadows.h"
#include <bit>
#include "Ignis/Math/Projection.h"

namespace Ignis
{

namespace
{

constexpr float k_split_lambda = 0.75f; // between uniform (0) and logarithmic (1) splits
constexpr float k_local_near   = 0.05f;
// How far towards the sun a cascade's eye stands beyond its fit, so casters there keep their true distance.
constexpr float k_sun_pull_back = 100.0f;
// The widest the soft filter gets, in texels. A point light's faces overlap by its margin.
constexpr float k_sun_filter   = 32.0f;
constexpr float k_spot_filter  = 24.0f;
constexpr float k_point_margin = 8.0f;
// The share of its tile a rectangle's face overlaps the next one by: its filter is far wider than a point's.
constexpr float k_rect_margin = 0.25f;

// The tile for a light covering `pixels`, holding the last size while it is near enough.
uint32_t tile_size(float pixels, uint32_t last)
{
    if (last != 0 && pixels > last * 0.4f && pixels <= last * 1.2f)
    {
        return last;
    }
    uint32_t size = k_min_shadow_tile;
    while (size < 1024 && static_cast<float>(size) < pixels)
    {
        size *= 2;
    }
    return size;
}

Math::Vec3f up_for(const Math::Vec3f& direction)
{
    return Math::abs(direction.y) < 0.99f ? Math::Vec3f{0.0f, 1.0f, 0.0f} : Math::Vec3f{0.0f, 0.0f, 1.0f};
}

void store(GPUShadowView& gpu, const ShadowView& view, const Math::Vec4f& params, const Math::Vec4f& range,
           uint32_t atlas)
{
    const float k_scale = 1.0f / atlas;
    gpu.view_projection = view.view_projection;
    gpu.atlas_rect      = {view.x * k_scale, view.y * k_scale, view.size * k_scale, view.size * k_scale};
    gpu.params          = params;
    gpu.range           = range;
}

// Which cube faces a one sided light can light through: bit per face. The widest margin any face takes.
uint32_t faces_towards(const Math::Vec3f& normal)
{
    const float spread = 1.0f + 2.0f * k_rect_margin;
    const float n[3]   = {normal.x, normal.y, normal.z};
    uint32_t    mask   = 0;
    for (uint32_t face = 0; face < 6; ++face)
    {
        const uint32_t axis    = face / 2;
        const float    towards = face % 2 == 0 ? n[axis] : -n[axis];
        const float    aside   = Math::abs(n[(axis + 1) % 3]) + Math::abs(n[(axis + 2) % 3]);
        mask |= towards + spread * aside > 1e-3f ? 1u << face : 0u;
    }
    return mask;
}

Math::Vec3f rect_facing(const GPULightData& light)
{
    return Math::cross(light.direction, {light.angle_scale, light.angle_offset, light.edge_z}).normalized();
}

// A fit that only depends on the slice's shape, snapped to texels, so shadows hold still as the camera moves.
ShadowView cascade_view(const CameraData& camera, const Math::Vec3f& direction, float near_z, float far_z,
                        uint32_t tile, float& texel_size)
{
    const Math::ViewBasis basis = Math::extract_view_basis(camera.view);
    const float           tan_x = 1.0f / camera.projection.m[0];
    const float           tan_y = 1.0f / camera.projection.m[5];
    const float           k     = tan_x * tan_x + tan_y * tan_y;

    // Smallest sphere around the frustum slice, centred on the view axis.
    const float centre_z = Math::min(far_z, 0.5f * (near_z + far_z) * (1.0f + k));
    const float radius   = Math::sqrt((far_z - centre_z) * (far_z - centre_z) + far_z * far_z * k);

    const Math::Vec3f centre = camera.position + basis.forward * centre_z;
    const Math::Mat4f view =
        Math::look_at(centre - direction * (2.0f * radius + k_sun_pull_back), centre, up_for(direction));
    Math::Mat4f proj = Math::ortho(-radius, radius, -radius, radius, 0.0f, 4.0f * radius + k_sun_pull_back);

    const Math::Vec4f origin = (proj * view) * Math::Vec4f(0.0f, 0.0f, 0.0f, 1.0f);
    const float       half   = tile * 0.5f;
    proj.m[12] += (std::round(origin.x * half) - origin.x * half) / half;
    proj.m[13] += (std::round(origin.y * half) - origin.y * half) / half;

    texel_size = 2.0f * radius / tile;
    ShadowView result;
    result.view_projection = proj * view;
    result.frustum         = Math::extract_frustum(result.view_projection);
    result.size            = tile;
    result.cascade         = true;
    return result;
}

} // namespace

Vector<ShadowView> build_shadow_views(const CameraData& camera, float shadow_distance, GPUFrameData& frame,
                                      Vector<GPULightData>& lights, const Vector<ShadowSource>& sources,
                                      ShadowAtlas& atlas, uint32_t screen_height, float delta_time,
                                      Vector<GPUShadowView>& data, uint32_t cascade_tile, bool paged)
{
    IG_CORE_ASSERT(sources.size() == lights.size(), "every light needs a shadow source");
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
            const float log     = near_z * Math::pow(far_z / near_z, part);
            const float end     = uniform + (log - uniform) * k_split_lambda;

            float      texel_size = 0.0f;
            ShadowView view       = cascade_view(camera, light.direction, start, end, cascade_tile, texel_size);
            view.x                = (c % 2) * cascade_tile;
            view.y                = (c / 2) * cascade_tile;
            store(data[c], view, {texel_size, 0.0f, 1.0f, k_sun_filter},
                  {0.0f, 1.0f, sources[i].size, texel_size * cascade_tile * 2.0f + k_sun_pull_back}, 2 * cascade_tile);
            frame.cascade_ends[c] = end;
            views.push_back(view);
            start = end;
        }
        frame.num_cascades = k_shadow_cascades;
    }

    // Punctual lights come most important first, which is the order they are granted tiles in.
    Vector<ShadowRequest> requests;
    uint64_t              area = 0;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        const GPULightData& light = lights[i];
        if (light.type == LightType::Directional || light.shadow_index < 0)
        {
            continue;
        }
        const float distance = (light.position - camera.position).length();
        const float pixels   = 0.5f * screen_height * Math::min(1.0f, light.radius / Math::max(distance, 1e-3f));
        uint32_t    count    = light.type == LightType::Spot ? 1u : 6u;
        if (light.type == LightType::Rect)
        {
            count = static_cast<uint32_t>(std::popcount(faces_towards(rect_facing(light))));
        }
        const float    face = light.type == LightType::Spot ? pixels : 0.5f * pixels;
        const auto*    last = atlas.find(sources[i].key);
        const uint32_t size = tile_size(face, last ? last->size : 0);
        requests.push_back({sources[i].key, count, size});
        area += static_cast<uint64_t>(count) * size * size;
    }
    // Every light keeps a shadow at half the size rather than some keeping theirs and others having none.
    bool shrunk = true;
    while (shrunk && area > static_cast<uint64_t>(k_shadow_atlas) * k_shadow_atlas)
    {
        shrunk = false;
        area   = 0;
        for (ShadowRequest& request : requests)
        {
            shrunk       = shrunk || request.size > k_min_shadow_tile;
            request.size = Math::max(request.size / 2, k_min_shadow_tile);
            area += static_cast<uint64_t>(request.count) * request.size * request.size;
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
        const ShadowGrant* grant = atlas.find(sources[i].key);
        if (!grant)
        {
            light.shadow_index = -1;
            continue;
        }

        const bool        spot   = light.type == LightType::Spot;
        const bool        rect   = light.type == LightType::Rect;
        const Math::Vec3f facing = rect ? rect_facing(light) : Math::Vec3f{};
        const uint32_t    faces  = rect ? faces_towards(facing) : spot ? 1u : 63u;
        const float       across = paged ? 512.0f : static_cast<float>(grant->size);
        const float       margin = rect ? k_rect_margin * across : k_point_margin;
        // A little over 45 degrees, so the filter has texels past a face's edge.
        float half_angle = Math::atan(1.0f + 2.0f * margin / across);
        if (spot)
        {
            const float cos_outer = -light.angle_offset / light.angle_scale;
            half_angle            = Math::min(Math::acos(Math::clamp(cos_outer, -1.0f, 1.0f)), Math::radians(85.0f));
        }

        light.shadow_index = static_cast<int32_t>(data.size());
        uint32_t tile      = 0;
        for (uint32_t face = 0; face < (spot ? 1u : 6u); ++face)
        {
            if (!(faces & (1u << face)))
            {
                // Only what the light does not reach looks here: nothing is shown.
                data.emplace_back();
                continue;
            }
            const Math::Vec3f d = spot ? light.direction : k_faces[face];
            ShadowView        view;
            view.view_projection =
                Math::perspective(2.0f * half_angle, 1.0f, k_local_near, Math::max(light.radius, 1.0f)) *
                Math::look_at(light.position, light.position + d, up_for(d));
            view.frustum = Math::extract_frustum(view.view_projection);
            view.origin  = light.position;
            view.range   = Math::max(light.radius, 1.0f);
            view.x       = grant->x[tile];
            view.y       = grant->y[tile];
            view.facing  = facing;
            ++tile;
            view.size         = grant->size;
            view.key          = sources[i].key * 8 + face + 1;
            view.index        = static_cast<uint32_t>(data.size());
            view.near_z       = k_local_near;
            view.texel_at_one = 2.0f * Math::tan(half_angle);
            store(data.emplace_back(), view,
                  {2.0f * Math::tan(half_angle) / grant->size, 1.0f, grant->fade, spot ? k_spot_filter : margin},
                  {k_local_near, view.range, sources[i].size, 0.0f}, k_shadow_atlas);
            view.fade = grant->fade;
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
        return Math::dot(to, view.facing) >= -radius && Math::dot(to, to) <= reach * reach &&
               Math::frustum_contains_sphere(view.frustum, centre, radius);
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
