#include "edpch.h"
#include "Editing/LightHandles.h"
#include "Commands/ComponentStateCmd.h"
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Scene/AtmosphereSun.h>

namespace Ignis
{

namespace
{

constexpr float k_min_radius = 0.01f;
constexpr float k_max_cone   = 89.0f;
constexpr float k_min_gap    = 0.5f; // degrees between the inner and outer cone
constexpr float k_min_side   = 0.05f;

const Reflect::TypeInfo& component_of(LightHandleKind kind)
{
    switch (kind)
    {
        case LightHandleKind::PointRadius:
            return Reflect::TypeOf<PointLightComponent>::get();
        case LightHandleKind::Direction:
        case LightHandleKind::RectSize:
            return Reflect::TypeOf<TransformComponent>::get();
        case LightHandleKind::RectRange:
            return Reflect::TypeOf<RectLightComponent>::get();
        default:
            return Reflect::TypeOf<SpotLightComponent>::get();
    }
}

Math::Vec3f point_axis(uint8_t side)
{
    Math::Vec3f axis                                 = Math::Vec3f::zero();
    (side < 2 ? axis.x : side < 4 ? axis.y : axis.z) = side % 2 == 0 ? 1.0f : -1.0f;
    return axis;
}

// How far along the unit axis from `origin` the ray passes closest; none when the ray runs along it.
Optional<float> along_axis(const Ray& ray, const Math::Vec3f& origin, const Math::Vec3f& axis)
{
    const Math::Vec3f dir   = Math::normalized(ray.dir);
    const Math::Vec3f start = origin - ray.origin;
    const float       b     = axis.dot(dir);
    const float       denom = 1.0f - b * b;
    if (denom < 1e-3f)
    {
        return NullOpt;
    }
    const float t = (b * dir.dot(start) - axis.dot(start)) / denom;
    if (dir.dot(start) + t * b <= 0.0f)
    {
        return NullOpt;
    }
    return t;
}

// Degrees between the cone's axis and where the ray meets the plane of the axis and `side`.
Optional<float> cone_angle(const Ray& ray, const Math::Vec3f& apex, const Math::Vec3f& axis, const Math::Vec3f& side)
{
    const Math::Vec3f dir    = Math::normalized(ray.dir);
    const Math::Vec3f normal = axis.cross(side);
    const float       facing = dir.dot(normal);
    if (Math::abs(facing) < 1e-2f)
    {
        return NullOpt;
    }
    const float t = (apex - ray.origin).dot(normal) / facing;
    if (t <= 0.0f)
    {
        return NullOpt;
    }
    const Math::Vec3f hit = ray.origin + dir * t - apex;
    return Math::degrees(Math::atan2(hit.dot(side), hit.dot(axis)));
}

// The direction from `centre` to where the ray meets the sphere, on the side nearest `current`.
Math::Vec3f on_sphere(const Ray& ray, const Math::Vec3f& centre, float radius, const Math::Vec3f& current)
{
    const Math::Vec3f dir     = Math::normalized(ray.dir);
    const Math::Vec3f start   = ray.origin - centre;
    const float       b       = start.dot(dir);
    const float       disc    = b * b - (start.dot(start) - radius * radius);
    const float       root    = disc > 0.0f ? Math::sqrt(disc) : 0.0f;
    const Math::Vec3f closer  = Math::normalized(start + dir * Math::max(-b - root, 0.0f));
    const Math::Vec3f farther = Math::normalized(start + dir * Math::max(-b + root, 0.0f));
    return closer.dot(current) >= farther.dot(current) ? closer : farther;
}

} // namespace

Vector<LightHandle> light_handles(Entity entity, float arrow_length)
{
    Vector<LightHandle> handles;
    if (!entity.has_component<TransformComponent>())
    {
        return handles;
    }
    const TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f         origin    = transform.position;
    const Math::Vec3f         axis      = transform.light_direction();

    if (entity.has_component<PointLightComponent>())
    {
        const float radius = entity.get_component<PointLightComponent>().radius;
        for (uint8_t side = 0; side < 6; ++side)
        {
            handles.push_back({LightHandleKind::PointRadius, side, origin + point_axis(side) * radius});
        }
    }
    if (entity.has_component<RectLightComponent>())
    {
        // The middle of each edge: +X, -X, +Z, -Z.
        for (uint8_t side = 0; side < 4; ++side)
        {
            const float half = 0.5f * Math::abs(side < 2 ? transform.scale.x : transform.scale.z);
            handles.push_back({LightHandleKind::RectSize, side, origin + cone_side(transform, side) * half});
        }
        handles.push_back(
            {LightHandleKind::RectRange, 0, origin + axis * entity.get_component<RectLightComponent>().radius});
    }
    if (entity.has_component<SpotLightComponent>())
    {
        const SpotLightComponent& spot = entity.get_component<SpotLightComponent>();
        // First, so that it stays grabbable when an inner angle of zero puts the rim on the axis.
        handles.push_back({LightHandleKind::SpotRange, 0, origin + axis * spot.radius});
        const auto rim = [&](LightHandleKind kind, float degrees)
        {
            const float angle = Math::radians(Math::clamp(degrees, 0.0f, 90.0f));
            for (uint8_t side = 0; side < 4; ++side)
            {
                const Math::Vec3f out = cone_side(transform, side);
                handles.push_back(
                    {kind, side, origin + (axis * Math::cos(angle) + out * Math::sin(angle)) * spot.radius});
            }
        };
        rim(LightHandleKind::SpotOuter, spot.outer_cone_angle);
        rim(LightHandleKind::SpotInner, spot.inner_cone_angle);
    }
    if (entity.has_component<DirectionalLightComponent>())
    {
        handles.push_back({LightHandleKind::Direction, 0, origin + axis * arrow_length});
    }
    return handles;
}

String handle_label(const Scene& scene, Entity entity, const LightHandle& handle)
{
    const auto value = [](const char* format, float number)
    {
        char text[48];
        snprintf(text, sizeof(text), format, number);
        return String(text);
    };
    switch (handle.kind)
    {
        case LightHandleKind::PointRadius:
            return value("Radius %.1f m", entity.get_component<PointLightComponent>().radius);
        case LightHandleKind::RectSize:
        {
            const Math::Vec3f& scale = entity.get_component<TransformComponent>().scale;
            return handle.side < 2 ? value("Width %.2f m", Math::abs(scale.x))
                                   : value("Depth %.2f m", Math::abs(scale.z));
        }
        case LightHandleKind::RectRange:
            return value("Range %.1f m", entity.get_component<RectLightComponent>().radius);
        case LightHandleKind::SpotRange:
            return value("Range %.1f m", entity.get_component<SpotLightComponent>().radius);
        case LightHandleKind::SpotOuter:
            return value("Outer angle %.0f deg", entity.get_component<SpotLightComponent>().outer_cone_angle);
        case LightHandleKind::SpotInner:
            return value("Inner angle %.0f deg", entity.get_component<SpotLightComponent>().inner_cone_angle);
        default:
            return has_atmosphere(scene) && find_atmosphere_sun(scene) == static_cast<entt::entity>(entity)
                       ? "Sun direction"
                       : "Light direction";
    }
}

Optional<LightHandle> pick_handle(const Vector<LightHandle>& handles, const Math::Mat4f& view_projection,
                                  const Math::Vec2f& min, const Math::Vec2f& size, const Math::Vec2f& mouse,
                                  float radius)
{
    Optional<LightHandle> picked;
    float                 best = radius * radius;
    for (const LightHandle& handle : handles)
    {
        const auto screen = project_to_screen(view_projection, handle.position, min, size, 0.01f);
        if (!screen)
        {
            continue;
        }
        const float dx       = screen->x - mouse.x;
        const float dy       = screen->y - mouse.y;
        const float distance = dx * dx + dy * dy;
        if (distance < best)
        {
            best   = distance;
            picked = handle;
        }
    }
    return picked;
}

void LightHandleDrag::begin(Entity entity, const LightHandle& handle)
{
    m_before = snapshot_component(entity, component_of(handle.kind));
    m_entity = entity.get_component<IDComponent>().id;
    m_handle = handle;
}

void LightHandleDrag::update(Scene& scene, const Ray& ray, float arrow_length)
{
    Entity entity = active() ? scene.find_entity(m_entity) : Entity{};
    if (!entity.is_valid() || !component_of(m_handle.kind).component->has(entity))
    {
        return;
    }
    TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f   origin    = transform.position;
    const Math::Vec3f   axis      = transform.light_direction();

    switch (m_handle.kind)
    {
        case LightHandleKind::PointRadius:
            if (const auto t = along_axis(ray, origin, point_axis(m_handle.side)))
            {
                entity.get_component<PointLightComponent>().radius = Math::max(*t, k_min_radius);
            }
            break;
        case LightHandleKind::SpotRange:
            if (const auto t = along_axis(ray, origin, axis))
            {
                entity.get_component<SpotLightComponent>().radius = Math::max(*t, k_min_radius);
            }
            break;
        case LightHandleKind::SpotOuter:
        case LightHandleKind::SpotInner:
            if (const auto angle = cone_angle(ray, origin, axis, cone_side(transform, m_handle.side)))
            {
                SpotLightComponent& spot = entity.get_component<SpotLightComponent>();
                if (m_handle.kind == LightHandleKind::SpotOuter)
                {
                    spot.outer_cone_angle =
                        Math::clamp(*angle, Math::min(spot.inner_cone_angle + k_min_gap, k_max_cone), k_max_cone);
                }
                else
                {
                    spot.inner_cone_angle =
                        Math::clamp(*angle, 0.0f, Math::max(spot.outer_cone_angle - k_min_gap, 0.0f));
                }
            }
            break;
        case LightHandleKind::RectSize:
            // The centre stays, so both edges move.
            if (const auto t = along_axis(ray, origin, cone_side(transform, m_handle.side)))
            {
                float& side = m_handle.side < 2 ? transform.scale.x : transform.scale.z;
                side        = std::copysign(Math::max(2.0f * *t, k_min_side), side);
            }
            break;
        case LightHandleKind::RectRange:
            if (const auto t = along_axis(ray, origin, axis))
            {
                entity.get_component<RectLightComponent>().radius = Math::max(*t, k_min_radius);
            }
            break;
        case LightHandleKind::Direction:
            transform.rotation = Math::light_rotation(on_sphere(ray, origin, arrow_length, axis));
            break;
    }
}

void LightHandleDrag::end(Scene& scene, CommandDispatcher& dispatcher)
{
    Entity entity = active() ? scene.find_entity(m_entity) : Entity{};
    if (entity.is_valid())
    {
        commit_component(dispatcher, scene, entity, component_of(m_handle.kind), std::move(m_before));
    }
    m_before.reset();
}

void LightHandleDrag::cancel(Scene& scene)
{
    Entity entity = active() ? scene.find_entity(m_entity) : Entity{};
    if (entity.is_valid())
    {
        SceneSerializer::load_component(entity, component_of(m_handle.kind), *m_before);
    }
    m_before.reset();
}

} // namespace Ignis
