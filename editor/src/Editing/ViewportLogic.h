#pragma once

#include "Assets/AssetKindRegistry.h"
#include "Assets/Browser/AssetDragPayload.h"
#include <Ignis/Foundation/Pair.h>
#include <Ignis/Math/Mat4.h>
#include <Ignis/Math/MeshVertex.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>

namespace Ignis
{

struct Ray
{
    Math::Vec3f origin;
    Math::Vec3f dir;
};

// The nearest visible mesh with a triangle the ray meets. `geometry` knows loaded meshes only.
Entity pick_entity(Scene& scene, const Ray& ray, const Function<Optional<MeshGeometry>(AssetID)>& geometry);

// Screen position of a world point; none when it is not further than `near_w` in front of the camera.
Optional<Math::Vec2f> project_to_screen(const Math::Mat4f& view_projection, const Math::Vec3f& point,
                                        const Math::Vec2f& min, const Math::Vec2f& size, float near_w);

struct ShapeSegment
{
    Math::Vec3f a;
    Math::Vec3f b;
    bool        inner = false;
};

// The four directions a spot light's rim lines and handles go: its own +X, -X, +Z and -Z.
Math::Vec3f cone_side(const TransformComponent& transform, uint8_t side);

// World lines showing the range and shape of an entity's lights and camera. `arrow_length` is the sun arrow's and
// `aspect` the camera's.
Vector<ShapeSegment> entity_shapes(Entity entity, float arrow_length = 2.0f, float aspect = 16.0f / 9.0f);

// The from_axis_angle angle that turns a gizmo ring the way the mouse went round it (clockwise positive).
float ring_turn(float screen_angle, const Math::Vec3f& axis, const Math::Vec3f& view_forward);

// Both ends of a world line on screen, cut where it passes behind the camera; none when all of it is behind.
Optional<Pair<Math::Vec2f, Math::Vec2f>> project_segment(const Math::Mat4f& view_projection, Math::Vec3f a,
                                                         Math::Vec3f b, const Math::Vec2f& min,
                                                         const Math::Vec2f& size);

// The turn of the camera after a click on the orientation widget.
// The ray from the camera through a screen position, the inverse of project_to_screen.
Ray screen_to_ray(const CameraData& camera, const Math::Vec2f& screen, const Math::Vec2f& min, const Math::Vec2f& size);

class CameraSnap
{
public:
    // Faces are 0..5: +X -X +Y -Y +Z -Z.
    void start(int32_t face, float yaw, float pitch);
    void cancel()
    {
        m_t = 1.0f;
    }
    // Yaw and pitch for this frame; none when no snap is running.
    Optional<Math::Vec2f> tick(float ts);

private:
    float       m_t = 1.0f;
    Math::Vec2f m_from{};
    Math::Vec2f m_to{};
};

// What dropping the payload on the viewport would do; a mesh wins, spawning being the bigger change.
const char* viewport_drop_hint(const AssetDragPayload& payload, AssetKindRegistry& kinds);

} // namespace Ignis
