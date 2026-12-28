#include "edpch.h"
#include "Commands/AlignWithView.h"
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

namespace
{

// Lights that aim along local -Y.
bool aims_down(Entity entity)
{
    return entity.has_component<SpotLightComponent>() || entity.has_component<DirectionalLightComponent>() ||
           entity.has_component<RectLightComponent>();
}

} // namespace

void align_with_view(Scene& scene, Entity entity, const CameraData& view, CommandDispatcher& dispatcher)
{
    const Reflect::TypeInfo& type   = Reflect::TypeOf<TransformComponent>::get();
    Optional<String>         before = snapshot_component(entity, type);

    TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f   forward   = Math::extract_view_basis(view.view).forward;
    const bool          aims      = !entity.has_component<CameraComponent>() && aims_down(entity);
    transform.position            = view.position;
    transform.rotation            = aims ? Math::light_rotation(forward) : Math::view_rotation(forward);
    commit_component(dispatcher, scene, entity, type, std::move(before));
}

ViewPose view_of(Entity entity)
{
    const TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f         forward =
        aims_down(entity) ? transform.light_direction() : transform.rotation.rotate({0.0f, 0.0f, 1.0f});
    const float pitch = Math::degrees(std::asin(Math::clamp(forward.y, -1.0f, 1.0f)));
    return {transform.position, Math::degrees(Math::atan2(forward.z, forward.x)), Math::clamp(pitch, -89.0f, 89.0f)};
}

} // namespace Ignis
