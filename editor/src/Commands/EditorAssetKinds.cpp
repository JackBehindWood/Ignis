#include <Ignis.h>
#include "Commands/EditorAssetKinds.h"

#include "Assets/EditorAssetManager.h"
#include "Assets/AssetKindRegistry.h"
#include "Commands/MaterialCmds.h"
#include "Commands/SceneCommands.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Asset/AssetMaterial.h>
#include <Ignis/Core/Shell.h>
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

namespace
{

// Changes the selected entity's material component, adding one first, as one undo step.
void edit_selected_material(SceneEditorContext& context, const Function<bool(MaterialComponent&)>& edit)
{
    Entity& entity = context.selected_entity;
    if (!entity.is_valid())
    {
        return;
    }
    const Reflect::TypeInfo& type   = Reflect::TypeOf<MaterialComponent>::get();
    Optional<String>         before = snapshot_component(entity, type);
    if (!before)
    {
        entity.add_component<MaterialComponent>();
    }
    if (edit(entity.get_component<MaterialComponent>()))
    {
        commit_component(context.dispatcher, *context.scene, entity, type, std::move(before));
    }
}

void set_material_asset_albedo(SceneEditorContext& context, AssetID material, AssetID texture)
{
    const Path file = EditorAssetManager::get().try_get_source_path(material);
    if (file.empty())
    {
        IG_WARN("Texture drop ignored: the entity's material has no file");
        return;
    }
    context.dispatcher.commit(create_unique<SetMaterialAlbedoCmd>(
        file, texture,
        [material](AssetID albedo)
        {
            if (const auto asset = EditorAssetManager::get().try_get_material(material))
            {
                MaterialDesc desc = asset->get_desc();
                desc.albedo_tex   = albedo;
                asset->set_desc(desc);
            }
        }));
}

} // namespace

void register_editor_asset_kinds(SceneEditorContext& context, AssetKindRegistry& kinds)
{
    SceneEditorContext* c = &context;

    const auto open_as_text          = [](const Path& path) { Shell::open_in_text_editor(path); };
    kinds.of(AssetKind::Script).open = open_as_text;
    kinds.of(AssetKind::Shader).open = open_as_text;

    kinds.of(AssetKind::Material).open = [c](const Path& path)
    {
        const AssetID material = EditorAssetManager::get().import_asset_at(path, AssetType::Material);
        c->dispatcher.enqueue(create_unique<OpenMaterialEditorCmd>(*c, MaterialTarget{UUID{}, material}));
    };

    AssetKindHandlers& scene = kinds.of(AssetKind::Scene);
    scene.drop_hint          = "Drop to load scene";
    scene.drop_on_viewport   = [c](const Path& path)
    {
        // The same as File > Load Scene, which play mode disables.
        if (c->sim_state != SimulationState::Stopped)
        {
            IG_WARN("Stop play mode to load a scene");
            return;
        }
        c->current_scene_path = path;
        c->dispatcher.enqueue(create_unique<LoadSceneCmd>(c->scene, path, &c->dispatcher));
    };

    AssetKindHandlers& mesh = kinds.of(AssetKind::Mesh);
    mesh.drop_hint          = "Drop to spawn mesh";
    mesh.drop_on_viewport   = [c](const Path& path)
    {
        c->dispatcher.commit(
            create_unique<SpawnMeshFromAssetCmd>(c->scene, path, path.stem().string(), &c->selected_entity));
    };

    AssetKindHandlers& texture = kinds.of(AssetKind::Texture);
    texture.drop_hint          = "Drop to assign to selected entity";
    texture.drop_on_viewport   = [c](const Path& path)
    {
        if (!c->selected_entity.is_valid())
        {
            return;
        }
        const AssetID id     = EditorAssetManager::get().import_asset_at(path, AssetType::Texture2D);
        Entity&       entity = c->selected_entity;
        if (entity.has_component<MaterialComponent>() && entity.get_component<MaterialComponent>().material_id)
        {
            set_material_asset_albedo(*c, entity.get_component<MaterialComponent>().material_id, id);
            return;
        }
        edit_selected_material(*c,
                               [id](MaterialComponent& material)
                               {
                                   material.albedo_tex = id;
                                   return true;
                               });
    };

    AssetKindHandlers& material = kinds.of(AssetKind::Material);
    material.drop_hint          = texture.drop_hint;
    material.drop_on_viewport   = [c](const Path& path)
    {
        if (!c->selected_entity.is_valid())
        {
            return;
        }
        const AssetID id = EditorAssetManager::get().import_asset_at(path, AssetType::Material);
        edit_selected_material(*c,
                               [id](MaterialComponent& component)
                               {
                                   component.material_id = id;
                                   return true;
                               });
    };
}

} // namespace Ignis
