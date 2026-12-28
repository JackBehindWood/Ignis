#pragma once

#include <Ignis/Foundation/Foundation.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>
#include "Commands/CommandDispatcher.h"

namespace Ignis
{

// Later commands address the entity by UUID, so redoing its creation must give the same one.
inline void keep_uuid(Entity entity, UUID& id)
{
    UUID& current = entity.get_component<IDComponent>().id;
    if (id == UUID{})
    {
        id = current;
    }
    current = id;
}

struct CreateEntityCmd : IReversibleCommand
{
    Scene*                 scene;
    String                 name;
    Entity*                selected_entity;
    Function<void(Entity)> setup; // what it is beyond a transform
    Entity                 entity;
    entt::entity           handle = entt::null;
    UUID                   id;

    CreateEntityCmd(Scene* s, String n, Entity* sel = nullptr, Function<void(Entity)> configure = {})
        : scene(s),
          name(std::move(n)),
          selected_entity(sel),
          setup(std::move(configure))
    {
    }

    void execute() override
    {
        entity = scene->create_entity(name, handle);
        handle = entity;
        keep_uuid(entity, id);

        entity.add_component<TransformComponent>();
        if (setup)
        {
            setup(entity);
        }

        if (selected_entity)
        {
            *selected_entity = entity;
        }
    }
    void undo() override
    {
        entity = scene->find_entity(id);
        if (selected_entity && *selected_entity == entity)
        {
            *selected_entity = {};
        }
        scene->destroy_entity(entity);
        entity = {};
    }
};

} // namespace Ignis
