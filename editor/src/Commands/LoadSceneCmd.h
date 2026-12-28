#pragma once

#include <Ignis/Scene/Scene.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneSerializer.h>

#include "Commands/CommandDispatcher.h"

namespace Ignis
{

// Replaces the scene's entities with the file's. A file that cannot be read leaves the scene as it is.
struct LoadSceneCmd : IEditorCommand
{
    Scene*             scene;
    Path               path;
    CommandDispatcher* dispatcher;

    LoadSceneCmd(Scene* s, Path p, CommandDispatcher* d)
        : scene(s),
          path(std::move(p)),
          dispatcher(d)
    {
    }

    void execute() override
    {
        // Collected first: the serializer adds to the scene, and fails before adding anything.
        Vector<entt::entity> old;
        for (const entt::entity entity : scene->registry().view<IDComponent>())
        {
            old.push_back(entity);
        }
        if (!SceneSerializer{}.deserialize(*scene, path))
        {
            IG_ERROR("LoadSceneCmd: failed to deserialize '{}'", path.string());
            return;
        }
        for (const entt::entity entity : old)
        {
            scene->registry().destroy(entity);
        }
        dispatcher->clear_history();
    }
};

} // namespace Ignis
