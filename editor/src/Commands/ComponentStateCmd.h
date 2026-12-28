#pragma once

#include "Commands/CommandDispatcher.h"
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/SceneSerializer.h>

namespace Ignis
{

inline Optional<String> snapshot_component(Entity entity, const Reflect::TypeInfo& type)
{
    if (!type.component->has(entity))
    {
        return NullOpt;
    }
    return SceneSerializer::save_component(entity, type);
}

// The whole saved state of one component, found by UUID and type name so that history
// outlives deleted entities, reloaded scenes and reloaded modules. No state means no component.
struct ComponentStateCmd : IReversibleCommand
{
    Scene*           scene;
    UUID             entity;
    String           type;
    Optional<String> before;
    Optional<String> after;

    ComponentStateCmd(Scene* s, UUID e, String t, Optional<String> b, Optional<String> a)
        : scene(s),
          entity(e),
          type(std::move(t)),
          before(std::move(b)),
          after(std::move(a))
    {
    }

    void execute() override
    {
        apply(after);
    }
    void undo() override
    {
        apply(before);
    }

private:
    void apply(const Optional<String>& state)
    {
        Entity      target = scene->find_entity(entity);
        const auto* info   = Reflect::TypeRegistry::find(type, Reflect::TypeKind::Component);
        if (!target.is_valid() || !info)
        {
            return;
        }
        if (state)
        {
            SceneSerializer::load_component(target, *info, *state);
        }
        else if (info->component->has(target))
        {
            info->component->remove(target);
        }
    }
};

// Records what a component became since `before` was taken; does nothing when it is unchanged.
inline void commit_component(CommandDispatcher& dispatcher, Scene& scene, Entity entity, const Reflect::TypeInfo& type,
                             Optional<String> before)
{
    Optional<String> after = snapshot_component(entity, type);
    if (after == before)
    {
        return;
    }
    dispatcher.commit(create_unique<ComponentStateCmd>(&scene, entity.get_component<IDComponent>().id, type.name,
                                                       std::move(before), std::move(after)));
}

} // namespace Ignis
