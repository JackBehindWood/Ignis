#include "edpch.h"
#include "Editing/ComponentClipboard.h"
#include "Commands/ComponentStateCmd.h"
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

namespace
{

void change(Scene& scene, Entity entity, const Reflect::TypeInfo& type, Optional<String> after,
            CommandDispatcher& dispatcher)
{
    Optional<String> before = snapshot_component(entity, type);
    if (before != after)
    {
        dispatcher.commit(create_unique<ComponentStateCmd>(&scene, entity.get_component<IDComponent>().id, type.name,
                                                           std::move(before), std::move(after)));
    }
}

} // namespace

void reset_component(Scene& scene, Entity entity, const Reflect::TypeInfo& type, AssetID fallback_mesh,
                     CommandDispatcher& dispatcher)
{
    Scene  blank;
    Entity sample = blank.create_entity("sample");
    type.component->add(sample);
    if (&type == &Reflect::TypeOf<MeshRendererComponent>::get())
    {
        sample.get_component<MeshRendererComponent>().mesh_id = fallback_mesh;
    }
    change(scene, entity, type, snapshot_component(sample, type), dispatcher);
}

void remove_component(Scene& scene, Entity entity, const Reflect::TypeInfo& type, CommandDispatcher& dispatcher)
{
    change(scene, entity, type, NullOpt, dispatcher);
}

void ComponentClipboard::copy(Entity entity, const Reflect::TypeInfo& type)
{
    if (const auto state = snapshot_component(entity, type))
    {
        m_type  = type.name;
        m_state = *state;
    }
}

void ComponentClipboard::paste(Scene& scene, Entity entity, const Reflect::TypeInfo& type,
                               CommandDispatcher& dispatcher) const
{
    if (can_paste(type))
    {
        change(scene, entity, type, m_state, dispatcher);
    }
}

} // namespace Ignis
