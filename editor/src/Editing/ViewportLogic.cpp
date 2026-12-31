#include "edpch.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

namespace Ignis
{

namespace
{

bool meets_box(const Ray& ray, const Math::Vec3f& min, const Math::Vec3f& max)
{
    float      enter = 0.0f;
    float      leave = std::numeric_limits<float>::max();
    const auto slab  = [&](float origin, float dir, float low, float high)
    {
        if (Math::abs(dir) < 1e-12f)
        {
            return origin >= low && origin <= high;
        }
        const float a = (low - origin) / dir;
        const float b = (high - origin) / dir;
        enter         = Math::max(enter, Math::min(a, b));
        leave         = Math::min(leave, Math::max(a, b));
        return enter <= leave;
    };
    return slab(ray.origin.x, ray.dir.x, min.x, max.x) && slab(ray.origin.y, ray.dir.y, min.y, max.y) &&
           slab(ray.origin.z, ray.dir.z, min.z, max.z);
}

// Ray parameter of the hit on either side of the triangle (Moller and Trumbore).
Optional<float> meets_triangle(const Ray& ray, const Math::Vec3f& a, const Math::Vec3f& b, const Math::Vec3f& c)
{
    const Math::Vec3f ab  = b - a;
    const Math::Vec3f ac  = c - a;
    const Math::Vec3f p   = ray.dir.cross(ac);
    const float       det = ab.dot(p);
    if (Math::abs(det) < 1e-12f)
    {
        return NullOpt;
    }
    const Math::Vec3f from = ray.origin - a;
    const float       u    = from.dot(p) / det;
    const Math::Vec3f q    = from.cross(ab);
    const float       v    = ray.dir.dot(q) / det;
    const float       t    = ac.dot(q) / det;
    if (u < 0.0f || v < 0.0f || u + v > 1.0f || t <= 0.0f)
    {
        return NullOpt;
    }
    return t;
}

} // namespace

Entity pick_entity(Scene& scene, const Ray& ray, const Function<Optional<MeshGeometry>(AssetID)>& geometry)
{
    float             best = std::numeric_limits<float>::max();
    Entity            hit  = {};
    const Math::Vec3f dir  = Math::normalized(ray.dir);

    for (auto [handle, transform, mesh] : scene.registry().view<TransformComponent, MeshRendererComponent>().each())
    {
        const Math::Vec3f& s = transform.scale;
        if (!mesh.is_visible || s.x == 0.0f || s.y == 0.0f || s.z == 0.0f)
        {
            continue;
        }
        const Optional<MeshGeometry> shape = geometry(mesh.mesh_id);
        if (!shape)
        {
            continue;
        }
        // Into the mesh's space. The ray parameter stays the world distance, so hits compare across meshes.
        const Math::Quatf inverse = transform.rotation.normalized().conjugate();
        const auto        local   = [&](const Math::Vec3f& v)
        {
            const Math::Vec3f turned = inverse.rotate(v);
            return Math::Vec3f{turned.x / s.x, turned.y / s.y, turned.z / s.z};
        };
        const Ray in_mesh{local(ray.origin - transform.position), local(dir)};
        if (!meets_box(in_mesh, shape->min, shape->max))
        {
            continue;
        }
        const auto corner = [&](uint32_t i)
        {
            const MeshVertex& v = shape->vertices[shape->indices[i]];
            return Math::Vec3f{v.px, v.py, v.pz};
        };
        for (uint32_t i = 0; i + 2 < shape->index_count; i += 3)
        {
            const Optional<float> t = meets_triangle(in_mesh, corner(i), corner(i + 1), corner(i + 2));
            if (t && *t < best)
            {
                best = *t;
                hit  = Entity{handle, &scene};
            }
        }
    }
    return hit;
}

Ray screen_to_ray(const CameraData& camera, const Math::Vec2f& screen, const Math::Vec2f& min, const Math::Vec2f& size)
{
    const float x = (screen.x - min.x) / size.x * 2.0f - 1.0f;
    const float y = 1.0f - (screen.y - min.y) / size.y * 2.0f;

    const Math::ViewBasis         basis    = Math::extract_view_basis(camera.view);
    const Math::PerspectiveParams lens     = Math::extract_perspective_params(camera.projection);
    const float                   half_tan = Math::tan(lens.fov_y * 0.5f);
    const Math::Vec3f dir = basis.forward + basis.right * (x * lens.aspect * half_tan) + basis.up * (y * half_tan);
    return {camera.position, Math::normalized(dir)};
}

Optional<Math::Vec2f> project_to_screen(const Math::Mat4f& view_projection, const Math::Vec3f& point,
                                        const Math::Vec2f& min, const Math::Vec2f& size, float near_w)
{
    const Math::Vec4f clip = view_projection * Math::Vec4f(point, 1.0f);
    if (clip.w <= near_w)
    {
        return NullOpt;
    }
    return Math::Vec2f{min.x + (clip.x / clip.w * 0.5f + 0.5f) * size.x,
                       min.y + (0.5f - clip.y / clip.w * 0.5f) * size.y};
}

Math::Vec3f cone_side(const TransformComponent& transform, uint8_t side)
{
    const Math::Vec3f axis = side < 2 ? Math::Vec3f{1.0f, 0.0f, 0.0f} : Math::Vec3f{0.0f, 0.0f, 1.0f};
    return transform.rotation.rotate(axis) * (side % 2 == 0 ? 1.0f : -1.0f);
}

Optional<Pair<Math::Vec2f, Math::Vec2f>> project_segment(const Math::Mat4f& view_projection, Math::Vec3f a,
                                                         Math::Vec3f b, const Math::Vec2f& min, const Math::Vec2f& size)
{
    constexpr float k_near = 0.01f;
    const float     wa     = (view_projection * Math::Vec4f(a, 1.0f)).w;
    const float     wb     = (view_projection * Math::Vec4f(b, 1.0f)).w;
    if (wa <= k_near && wb <= k_near)
    {
        return NullOpt;
    }
    // w is linear along the line, so the cut is where it reaches the near limit, a hair in front of it.
    if (wa <= k_near)
    {
        a = a + (b - a) * ((2.0f * k_near - wa) / (wb - wa));
    }
    else if (wb <= k_near)
    {
        b = b + (a - b) * ((2.0f * k_near - wb) / (wa - wb));
    }
    const auto from = project_to_screen(view_projection, a, min, size, k_near);
    const auto to   = project_to_screen(view_projection, b, min, size, k_near);
    if (!from || !to)
    {
        return NullOpt;
    }
    return Pair<Math::Vec2f, Math::Vec2f>{*from, *to};
}

float ring_turn(float screen_angle, const Math::Vec3f& axis, const Math::Vec3f& view_forward)
{
    return axis.dot(view_forward) < 0.0f ? -screen_angle : screen_angle;
}

static constexpr float k_camera_preview_depth = 4.0f;

Vector<ShapeSegment> entity_shapes(Entity entity, float arrow_length, float aspect)
{
    Vector<ShapeSegment> lines;
    if (!entity.has_component<TransformComponent>())
    {
        return lines;
    }
    const auto circle =
        [&](const Math::Vec3f& centre, const Math::Vec3f& x, const Math::Vec3f& y, float radius, bool inner)
    {
        constexpr int k_segments = 48;
        const auto    point      = [&](int i)
        {
            const float a = static_cast<float>(i) / k_segments * Math::tau;
            return centre + (x * Math::cos(a) + y * Math::sin(a)) * radius;
        };
        for (int i = 0; i < k_segments; ++i)
        {
            lines.push_back({point(i), point(i + 1), inner});
        }
    };

    const TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f         origin    = transform.position;
    const Math::Vec3f         d         = transform.light_direction();
    if (entity.has_component<PointLightComponent>())
    {
        const float r = entity.get_component<PointLightComponent>().radius;
        circle(origin, {1, 0, 0}, {0, 1, 0}, r, false);
        circle(origin, {1, 0, 0}, {0, 0, 1}, r, false);
        circle(origin, {0, 1, 0}, {0, 0, 1}, r, false);
        // The size of what gives off the light, which softens its shadows.
        const float source = entity.get_component<PointLightComponent>().source_radius;
        circle(origin, {1, 0, 0}, {0, 1, 0}, source, true);
        circle(origin, {1, 0, 0}, {0, 0, 1}, source, true);
        circle(origin, {0, 1, 0}, {0, 0, 1}, source, true);
    }
    if (entity.has_component<ReflectionProbeComponent>())
    {
        const float       blend = entity.get_component<ReflectionProbeComponent>().blend_distance;
        const Math::Vec3f half  = {0.5f * Math::abs(transform.scale.x), 0.5f * Math::abs(transform.scale.y),
                                   0.5f * Math::abs(transform.scale.z)};
        // The box, and inside it where the probe has faded in.
        const auto box = [&](const Math::Vec3f& h, bool inner)
        {
            const auto corner = [&](int i)
            {
                return origin +
                       transform.rotation.rotate({(i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z});
            };
            for (int i = 0; i < 8; ++i)
            {
                for (int axis = 1; axis < 8; axis <<= 1)
                {
                    if (!(i & axis))
                    {
                        lines.push_back({corner(i), corner(i | axis), inner});
                    }
                }
            }
        };
        box(half, false);
        box({Math::max(half.x - blend, 0.0f), Math::max(half.y - blend, 0.0f), Math::max(half.z - blend, 0.0f)}, true);
    }
    if (entity.has_component<IrradianceVolumeComponent>())
    {
        const Math::Vec3f h      = {0.5f * Math::abs(transform.scale.x), 0.5f * Math::abs(transform.scale.y),
                                    0.5f * Math::abs(transform.scale.z)};
        const auto        corner = [&](int i)
        {
            return origin +
                   transform.rotation.rotate({(i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z});
        };
        for (int i = 0; i < 8; ++i)
        {
            for (int axis = 1; axis < 8; axis <<= 1)
            {
                if (!(i & axis))
                {
                    lines.push_back({corner(i), corner(i | axis), false});
                }
            }
        }
    }
    if (entity.has_component<RectLightComponent>())
    {
        const Math::Vec3f x = cone_side(transform, 0) * (0.5f * Math::abs(transform.scale.x));
        const Math::Vec3f z = cone_side(transform, 2) * (0.5f * Math::abs(transform.scale.z));
        const std::array  corners{origin - x - z, origin + x - z, origin + x + z, origin - x + z};
        for (size_t i = 0; i < 4; ++i)
        {
            lines.push_back({corners[i], corners[(i + 1) % 4]});
        }
        lines.push_back({origin, origin + d * (arrow_length * 0.5f)});
        const float r = entity.get_component<RectLightComponent>().radius;
        circle(origin, {1, 0, 0}, {0, 1, 0}, r, true);
        circle(origin, {1, 0, 0}, {0, 0, 1}, r, true);
        circle(origin, {0, 1, 0}, {0, 0, 1}, r, true);
    }
    if (entity.has_component<SpotLightComponent>())
    {
        const SpotLightComponent& spot = entity.get_component<SpotLightComponent>();
        const auto                cone = [&](float degrees, bool inner)
        {
            const float angle = Math::radians(Math::clamp(degrees, 0.0f, 90.0f));
            const float depth = spot.radius * Math::cos(angle);
            const float width = spot.radius * Math::sin(angle);
            circle(origin + d * depth, cone_side(transform, 0), cone_side(transform, 2), width, inner);
            for (uint8_t side = 0; side < 4 && !inner; ++side)
            {
                lines.push_back({origin, origin + d * depth + cone_side(transform, side) * width});
            }
        };
        cone(spot.outer_cone_angle, false);
        cone(spot.inner_cone_angle, true);
        lines.push_back({origin, origin + d * spot.radius, true});
        circle(origin, cone_side(transform, 0), cone_side(transform, 2), spot.source_radius, true);
    }
    if (entity.has_component<DirectionalLightComponent>())
    {
        // Parallel rays out of a disc, with the middle one carrying the arrow head.
        const Math::Vec3f x      = cone_side(transform, 0);
        const Math::Vec3f z      = cone_side(transform, 2);
        const float       radius = arrow_length * 0.3f;
        const Math::Vec3f tip    = origin + d * arrow_length;
        const Math::Vec3f neck   = origin + d * (arrow_length * 0.8f);
        circle(origin, x, z, radius, false);
        lines.push_back({origin, tip});
        for (uint8_t side = 0; side < 4; ++side)
        {
            const Math::Vec3f out = cone_side(transform, side);
            lines.push_back({tip, neck + out * (arrow_length * 0.1f)});
            lines.push_back({origin + out * radius, origin + out * radius + d * (arrow_length * 0.7f)});
        }
    }
    if (entity.has_component<CameraComponent>())
    {
        const SceneCamera& camera  = entity.get_component<CameraComponent>().camera;
        const Math::Vec3f  forward = transform.rotation.rotate({0.0f, 0.0f, 1.0f});
        const Math::Vec3f  right   = transform.rotation.rotate({1.0f, 0.0f, 0.0f});
        const Math::Vec3f  up      = transform.rotation.rotate({0.0f, 1.0f, 0.0f});
        const bool         lens    = camera.projection_type() == SceneCamera::ProjectionType::Perspective;

        // Corners of the view at a depth, anticlockwise from the bottom left.
        const auto rectangle = [&](float depth)
        {
            const float half =
                lens ? Math::tan(Math::radians(camera.fov()) * 0.5f) * depth : camera.ortho_size() * 0.5f;
            const auto corner = [&](float x, float y)
            { return origin + forward * depth + right * (x * half * aspect) + up * (y * half); };
            return std::array{corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)};
        };
        const auto near_side = rectangle(camera.near_clip());
        // Cut short: the true far plane is off the screen and says nothing about which way the camera looks.
        const auto far_side = rectangle(Math::min(camera.far_clip(), k_camera_preview_depth));
        for (size_t i = 0; i < 4; ++i)
        {
            const size_t next = (i + 1) % 4;
            lines.push_back({near_side[i], near_side[next]});
            lines.push_back({far_side[i], far_side[next]});
            lines.push_back({near_side[i], far_side[i]});
        }
        const Math::Vec3f top  = (far_side[2] + far_side[3]) * 0.5f;
        const Math::Vec3f peak = top + up * ((far_side[2] - far_side[1]).length() * 0.2f);
        const Math::Vec3f half = (far_side[2] - far_side[3]) * 0.2f;
        lines.push_back({top - half, top + half});
        lines.push_back({top - half, peak});
        lines.push_back({top + half, peak});
    }
    return lines;
}

void CameraSnap::start(int32_t face, float yaw, float pitch)
{
    static constexpr float k_yaw[6]   = {180.0f, 0.0f, -90.0f, -90.0f, -90.0f, 90.0f};
    static constexpr float k_pitch[6] = {0.0f, 0.0f, -89.0f, 89.0f, 0.0f, 0.0f};
    m_from                            = {yaw, pitch};
    m_to                              = {k_yaw[face], k_pitch[face]};
    m_t                               = 0.0f;
}

Optional<Math::Vec2f> CameraSnap::tick(float ts)
{
    if (m_t >= 1.0f)
    {
        return NullOpt;
    }
    m_t           = Math::min(m_t + ts * 5.0f, 1.0f);
    const float s = m_t * m_t * (3.0f - 2.0f * m_t);

    float turn = m_to.x - m_from.x;
    while (turn > 180.0f)
    {
        turn -= 360.0f;
    }
    while (turn < -180.0f)
    {
        turn += 360.0f;
    }
    return Math::Vec2f{m_from.x + turn * s, m_from.y + (m_to.y - m_from.y) * s};
}

const char* viewport_drop_hint(const AssetDragPayload& payload, AssetKindRegistry& kinds)
{
    const char* hint = nullptr;
    for (uint32_t i = 0; i < payload.count; ++i)
    {
        const AssetKindHandlers& handlers = kinds.of(payload.items[i].kind);
        if (handlers.drop_on_viewport && (!hint || payload.items[i].kind == AssetKind::Mesh))
        {
            hint = handlers.drop_hint;
        }
    }
    return hint;
}

} // namespace Ignis
