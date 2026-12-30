#include "edpch.h"
#include "Editing/SceneIcons.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

namespace Ignis
{

namespace
{

template <typename Component, IconKind Kind>
void collect(Scene& scene, Vector<SceneIcon>& icons)
{
    for (auto [handle, transform, component] : scene.registry().view<TransformComponent, Component>().each())
    {
        Math::Vec3f tint{1.0f, 1.0f, 1.0f};
        if constexpr (requires { component.color; })
        {
            tint = component.color;
        }
        icons.push_back({Entity{handle, &scene}, transform.position, Kind, tint});
    }
}

// One row for each component that shows an icon.
constexpr void (*k_rows[])(Scene&, Vector<SceneIcon>&) = {
    collect<DirectionalLightComponent, IconKind::Light>,
    collect<PointLightComponent, IconKind::Light>,
    collect<SpotLightComponent, IconKind::Light>,
    collect<RectLightComponent, IconKind::AreaLight>,
    collect<CameraComponent, IconKind::Camera>,
    collect<SkyComponent, IconKind::Sky>,
    collect<FogComponent, IconKind::Fog>,
};

} // namespace

Vector<SceneIcon> scene_icons(Scene& scene)
{
    Vector<SceneIcon> icons;
    for (const auto row : k_rows)
    {
        row(scene, icons);
    }
    return icons;
}

Entity pick_icon(const Vector<SceneIcon>& icons, const Math::Mat4f& view_projection, const Math::Vec2f& min,
                 const Math::Vec2f& size, const Math::Vec2f& mouse, Entity selected)
{
    Vector<Pair<float, Entity>> under;
    for (const SceneIcon& icon : icons)
    {
        const auto centre = project_to_screen(view_projection, icon.position, min, size, 0.0f);
        if (centre && Math::abs(centre->x - mouse.x) <= k_icon_size * 0.5f &&
            Math::abs(centre->y - mouse.y) <= k_icon_size * 0.5f)
        {
            const float depth = (view_projection * Math::Vec4f(icon.position, 1.0f)).w;
            under.push_back({depth, icon.entity});
        }
    }
    if (under.empty())
    {
        return {};
    }
    std::ranges::stable_sort(under, {}, &Pair<float, Entity>::first);

    // An entity with a camera and a light has two icons; it is one stop in the cycle.
    Vector<Entity> stack;
    for (const auto& [depth, entity] : under)
    {
        if (std::ranges::find(stack, entity) == stack.end())
        {
            stack.push_back(entity);
        }
    }
    const auto current = std::ranges::find(stack, selected);
    return current == stack.end() || current + 1 == stack.end() ? stack.front() : *(current + 1);
}

} // namespace Ignis
