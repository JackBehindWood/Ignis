#pragma once

#include <Ignis/Asset/Gltf.h>
#include "Commands/CommandDispatcher.h"
#include "UI/Workspace/WorkspaceManager.h"
#include "Workspace/SceneEditorContext.h"
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Resources/PBRMaterialParams.h>
#include <Ignis/Scene/SceneSerializer.h>
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Math/Transform.h>
#include "Asset/EditorAssetManager.h"
#include <Ignis/Asset/Asset.h>
#include "Project/ProjectManager.h"
#include "UI/Panels/Materials/MaterialEditorPanel.h"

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
    Scene*       scene;
    String       name;
    Entity*      selected_entity;
    Entity       entity;
    entt::entity handle = entt::null;
    UUID         id;

    CreateEntityCmd(Scene* s, String n, Entity* sel = nullptr)
        : scene(s),
          name(std::move(n)),
          selected_entity(sel)
    {
    }

    void execute() override
    {
        entity = scene->create_entity(name, handle);
        handle = entity;
        keep_uuid(entity, id);

        entity.add_component<TransformComponent>();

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

struct RemoveEntityCmd : IReversibleCommand
{
    Scene*       scene;
    UUID         id;
    String       snapshot;
    entt::entity handle = entt::null;
    Entity*      selected_entity;

    RemoveEntityCmd(Scene* s, Entity e, Entity* sel = nullptr)
        : scene(s),
          id(e.get_component<IDComponent>().id),
          selected_entity(sel)
    {
    }

    void execute() override
    {
        Entity entity = scene->find_entity(id);
        if (!entity.is_valid())
        {
            return;
        }
        if (selected_entity && *selected_entity == entity)
        {
            *selected_entity = {};
        }
        snapshot = SceneSerializer::save_entity(entity);
        handle   = entity;
        scene->destroy_entity(entity);
    }

    void undo() override
    {
        Entity entity = scene->create_entity_raw(handle);
        SceneSerializer::load_entity(entity, snapshot);
        if (selected_entity)
        {
            *selected_entity = entity;
        }
    }
};

struct NewSceneCmd : IEditorCommand
{
    Scene*             scene;
    CommandDispatcher* dispatcher;

    NewSceneCmd(Scene* s, CommandDispatcher* d)
        : scene(s),
          dispatcher(d)
    {
    }

    void execute(WorkspaceManager& wm) override
    {
        scene->clear();
        // The starter scene of UE5 and Unity: a sky and a sun, both ordinary entities.
        Entity sky = scene->create_entity("Sky");
        sky.add_component<TransformComponent>();
        sky.add_component<SkyComponent>();
        Entity sun = scene->create_entity("Directional Light");
        sun.add_component<TransformComponent>();
        DirectionalLightComponent& light = sun.add_component<DirectionalLightComponent>();
        light.direction                  = {-0.45f, -0.65f, 0.60f};
        light.intensity                  = 2.0f;
        dispatcher->clear_history();
        auto* ws_data = static_cast<SceneEditorData*>(wm.active_data());
        if (ws_data)
        {
            ws_data->current_scene_path = NullOpt;
        }
    }
};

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

    void execute(WorkspaceManager&) override
    {
        SceneSerializer serializer;
        if (!serializer.deserialize(*scene, path))
        {
            IG_ERROR("LoadSceneCmd: failed to deserialize '{}'", path.string());
        }
        dispatcher->clear_history();
    }
};

struct SaveSceneCmd : IEditorCommand
{
    const Scene* scene;
    Path         path;

    SaveSceneCmd(const Scene* s, Path p)
        : scene(s),
          path(std::move(p))
    {
    }

    void execute(WorkspaceManager&) override
    {
        SceneSerializer serializer;
        serializer.serialize(*scene, path);
    }
};

struct LoadProjectCmd : IEditorCommand
{
    Path               path;
    CommandDispatcher* dispatcher;

    LoadProjectCmd(Path p, CommandDispatcher* d)
        : path(std::move(p)),
          dispatcher(d)
    {
    }

    void execute(WorkspaceManager& wm) override
    {
        auto& pm = ProjectManager::get();
        pm.close();
        const auto result = pm.open(path);
        if (result != OpenResult::Ok)
        {
            IG_ERROR("LoadProjectCmd: failed to open '{}' — OpenResult={}", path.string(), static_cast<int>(result));
            return;
        }
        dispatcher->clear_history();

        auto* ws_data = static_cast<SceneEditorData*>(wm.active_data());
        if (!ws_data)
        {
            return;
        }

        const auto& startup = pm.descriptor().startup_scene;
        if (!startup.empty())
        {
            const Path      scene_path = pm.descriptor().root / startup;
            SceneSerializer serializer;
            if (serializer.deserialize(*ws_data->scene, scene_path))
            {
                ws_data->current_scene_path = scene_path;
            }
            else
            {
                IG_ERROR("LoadProjectCmd: failed to load startup scene '{}'", scene_path.string());
                ws_data->scene->clear();
                ws_data->current_scene_path = NullOpt;
            }
        }
        else
        {
            ws_data->scene->clear();
            ws_data->current_scene_path = NullOpt;
        }
    }
};

struct SaveProjectCmd : IEditorCommand
{
    void execute(WorkspaceManager&) override
    {
        ProjectManager::get().save();
    }
};

inline String make_unique_entity_name(Scene* scene, const String& stem)
{
    auto view   = scene->registry().view<NameComponent>();
    auto exists = [&](const String& candidate)
    {
        for (auto [h, nc] : view.each())
        {
            if (nc.name == candidate)
            {
                return true;
            }
        }
        return false;
    };
    if (!exists(stem))
    {
        return stem;
    }
    for (uint32_t i = 0;; ++i)
    {
        String candidate = stem + "_" + std::to_string(i);
        if (!exists(candidate))
        {
            return candidate;
        }
    }
}

struct SpawnMeshFromAssetCmd : IReversibleCommand
{
    Scene*       scene;
    Path         abs_path;
    String       name;
    Entity*      selected_entity;
    Entity       entity;
    entt::entity handle = entt::null;
    UUID         id;

    SpawnMeshFromAssetCmd(Scene* s, Path p, String n, Entity* sel)
        : scene(s),
          abs_path(std::move(p)),
          name(std::move(n)),
          selected_entity(sel)
    {
    }

    void execute() override
    {
        AssetID mesh_id = EditorAssetManager::get().import_asset_at(abs_path, AssetType::Mesh);
        String  unique  = make_unique_entity_name(scene, name);
        entity          = scene->create_entity(unique, handle);
        handle          = entity;
        keep_uuid(entity, id);
        entity.add_component<TransformComponent>();
        auto& renderer   = entity.add_component<MeshRendererComponent>();
        renderer.mesh_id = mesh_id;
        if (is_gltf_path(abs_path))
        {
            renderer.materials = import_gltf_materials(abs_path);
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

struct OpenMaterialEditorCmd : IEditorCommand
{
    MaterialTarget target;
    explicit OpenMaterialEditorCmd(MaterialTarget t)
        : target(t)
    {
    }
    void execute(WorkspaceManager& wm) override
    {
        if (auto* d = static_cast<SceneEditorData*>(wm.active_data()))
        {
            d->material_editor_target = target;
        }
        wm.cmd_open_panel(MaterialEditorPanel::k_info.id);
    }
};

} // namespace Ignis
