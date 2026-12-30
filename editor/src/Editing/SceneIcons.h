#pragma once

#include <Ignis/Math/Mat4.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>

namespace Ignis
{

// Things with no geometry of their own, shown in the viewport as icons.
enum class IconKind : uint8_t
{
    Light,
    Camera,
    Sky,
    AreaLight,
    Fog
};

struct SceneIcon
{
    Entity      entity;
    Math::Vec3f position;
    IconKind    kind;
    Math::Vec3f tint;
};

inline constexpr float k_icon_size = 32.0f; // in ImGui points

// Drawing and picking both read this list.
Vector<SceneIcon> scene_icons(Scene& scene);

// The entity of the nearest icon under the mouse. Where several overlap, clicking on the selected one takes the next.
Entity pick_icon(const Vector<SceneIcon>& icons, const Math::Mat4f& view_projection, const Math::Vec2f& min,
                 const Math::Vec2f& size, const Math::Vec2f& mouse, Entity selected);

} // namespace Ignis
