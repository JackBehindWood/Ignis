#include "edpch.h"
#include "Commands/AlignWithView.h"
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

void align_with_view(Scene& scene, Entity entity, const CameraData& view, CommandDispatcher& dispatcher)
{
    const Reflect::TypeInfo& type   = Reflect::TypeOf<TransformComponent>::get();
    Optional<String>         before = snapshot_component(entity, type);

    TransformComponent& transform = entity.get_component<TransformComponent>();
    const Math::Vec3f   forward   = Math::extract_view_basis(view.view).forward;
    const bool aims = !entity.has_component<CameraComponent>() &&
                      (entity.has_component<SpotLightComponent>() || entity.has_component<DirectionalLightComponent>());
    transform.position = view.position;
    transform.rotation = aims ? Math::light_rotation(forward) : Math::view_rotation(forward);
    commit_component(dispatcher, scene, entity, type, std::move(before));
}

} // namespace Ignis
