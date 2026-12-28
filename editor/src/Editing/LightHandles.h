#pragma once

#include "Commands/CommandDispatcher.h"
#include "Editing/ViewportLogic.h"

namespace Ignis
{

enum class LightHandleKind : uint8_t
{
    PointRadius,
    SpotRange,
    SpotOuter,
    SpotInner,
    Direction,
    RectSize,
    RectRange
};

struct LightHandle
{
    LightHandleKind kind;
    uint8_t         side = 0; // which axis end or rim point
    Math::Vec3f     position;
};

// The drag points of an entity's lights. `arrow_length` is the sun arrow's, which the host scales with distance.
Vector<LightHandle> light_handles(Entity entity, float arrow_length);

// What a handle changes and its value now.
String handle_label(const Scene& scene, Entity entity, const LightHandle& handle);

// The handle nearest to the mouse within `radius` pixels.
Optional<LightHandle> pick_handle(const Vector<LightHandle>& handles, const Math::Mat4f& view_projection,
                                  const Math::Vec2f& min, const Math::Vec2f& size, const Math::Vec2f& mouse,
                                  float radius);

// One drag of one handle, which undoes as one command.
class LightHandleDrag
{
public:
    bool active() const
    {
        return m_before.has_value();
    }
    UUID entity() const
    {
        return m_entity;
    }
    const LightHandle& handle() const
    {
        return m_handle;
    }

    void begin(Entity entity, const LightHandle& handle);
    // Leaves the value alone when the ray sees the handle's axis or plane edge on.
    void update(Scene& scene, const Ray& ray, float arrow_length);
    void end(Scene& scene, CommandDispatcher& dispatcher);
    void cancel(Scene& scene);

private:
    Optional<String> m_before;
    UUID             m_entity;
    LightHandle      m_handle{};
};

} // namespace Ignis
