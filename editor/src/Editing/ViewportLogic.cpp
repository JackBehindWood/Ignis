#include "edpch.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

namespace Ignis
{

Entity pick_entity(Scene& scene, const Ray& ray, const Function<Optional<float>(AssetID)>& bounds_radius)
{
    float       best = std::numeric_limits<float>::max();
    Entity      hit  = {};
    Math::Vec3f dir  = ray.dir;
    dir.normalize();

    for (auto [handle, transform, mesh] : scene.registry().view<TransformComponent, MeshRendererComponent>().each())
    {
        const Optional<float> mesh_radius = bounds_radius(mesh.mesh_id);
        if (!mesh_radius)
        {
            continue;
        }
        const float scale  = Math::max(Math::abs(transform.scale.x),
                                       Math::max(Math::abs(transform.scale.y), Math::abs(transform.scale.z)));
        const float radius = *mesh_radius * scale;

        const Math::Vec3f oc   = ray.origin - transform.position;
        const float       b    = oc.dot(dir);
        const float       disc = b * b - (oc.dot(oc) - radius * radius);
        if (disc < 0.0f)
        {
            continue;
        }
        const float root = Math::sqrt(disc);
        // Inside the sphere the far side is the one ahead.
        const float t = -b - root < 0.0f ? -b + root : -b - root;
        if (t > 0.0f && t < best)
        {
            best = t;
            hit  = Entity{handle, &scene};
        }
    }
    return hit;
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

Vector<LightSegment> light_shapes(Entity entity)
{
    Vector<LightSegment> lines;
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
    // Two axes perpendicular to a direction.
    const auto basis = [](const Math::Vec3f& d)
    {
        const Math::Vec3f up = Math::abs(d.y) < 0.99f ? Math::Vec3f{0, 1, 0} : Math::Vec3f{1, 0, 0};
        Math::Vec3f       x  = up.cross(d);
        Math::normalize(x);
        return Pair<Math::Vec3f, Math::Vec3f>{x, d.cross(x)};
    };

    const Math::Vec3f origin = entity.get_component<TransformComponent>().position;
    if (entity.has_component<PointLightComponent>())
    {
        const float r = entity.get_component<PointLightComponent>().radius;
        circle(origin, {1, 0, 0}, {0, 1, 0}, r, false);
        circle(origin, {1, 0, 0}, {0, 0, 1}, r, false);
        circle(origin, {0, 1, 0}, {0, 0, 1}, r, false);
    }
    if (entity.has_component<SpotLightComponent>())
    {
        const SpotLightComponent& spot = entity.get_component<SpotLightComponent>();
        const Math::Vec3f         d    = entity.get_component<TransformComponent>().light_direction();
        const auto [x, y]              = basis(d);
        const auto cone                = [&](float degrees, bool inner)
        {
            const float angle = Math::radians(Math::clamp(degrees, 0.0f, 90.0f));
            const float depth = spot.radius * Math::cos(angle);
            const float width = spot.radius * Math::sin(angle);
            circle(origin + d * depth, x, y, width, inner);
            for (const Math::Vec3f& side : {x, x * -1.0f, y, y * -1.0f})
            {
                lines.push_back({origin, origin + d * depth + side * width, inner});
            }
        };
        cone(spot.outer_cone_angle, false);
        cone(spot.inner_cone_angle, true);
    }
    if (entity.has_component<DirectionalLightComponent>())
    {
        const Math::Vec3f d    = entity.get_component<TransformComponent>().light_direction();
        const auto [x, y]      = basis(d);
        const Math::Vec3f tip  = origin + d * 2.0f;
        const Math::Vec3f neck = origin + d * 1.6f;
        lines.push_back({origin, tip});
        for (const Math::Vec3f& side : {x, x * -1.0f, y, y * -1.0f})
        {
            lines.push_back({tip, neck + side * 0.2f});
        }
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
