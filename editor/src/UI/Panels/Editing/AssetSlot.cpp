#include "edpch.h"
#include "UI/Panels/Editing/AssetSlot.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include "UI/ImExt/ImExt.h"
#include "Commands/SceneCommands.h"
#include "Editing/AssetAssignment.h"
#include "Editing/ComponentList.h"
#include "Editing/ScriptAssignment.h"
#include "Assets/EditorResourceCache.h"
#include "Assets/EditorAssetManager.h"
#include "Project/ScriptManager.h"

#include <Ignis/Asset/AssetMesh.h>
#include <Ignis/Core/Shell.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Reflection/Serialize.h>
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Scene/EntityRef.h>

namespace Ignis::InspectorUI
{

namespace
{

using Reflect::Property;
using Reflect::PropertyFlags;
using Reflect::PropertyMeta;
using Reflect::TypeInfo;
using Reflect::TypeKind;
using Reflect::ValueKind;
using Reflect::WidgetHint;

GRITexture2D* asset_icon(AssetType type, AssetID id)
{
    EditorResourceCache& cache = EditorResourceCache::get();
    if (type == AssetType::Texture2D)
    {
        return cache.get_white_texture();
    }
    if (type == AssetType::Mesh)
    {
        if (GRITexture2D* thumbnail = cache.get_prim_thumbnail(static_cast<uint64_t>(id)))
        {
            return thumbnail;
        }
    }
    return cache.get_type_icon(slot_kind(type).kind);
}

// One row per material the mesh names; an empty one takes the Material component.
void draw_material_slots(const PropertyView& view, MeshRendererComponent& renderer)
{
    const SharedPtr<AssetMesh> mesh = EditorAssetManager::get().try_get_mesh(renderer.mesh_id);
    if (!mesh || (mesh->get_submeshes().size() < 2 && renderer.materials.empty()))
    {
        return;
    }

    const Vector<MeshSubmesh>& submeshes = mesh->get_submeshes();
    for (size_t i = 0; i < submeshes.size(); ++i)
    {
        const String label = submeshes[i].name.empty() ? "Slot " + std::to_string(i) : submeshes[i].name;
        AssetID      id    = i < renderer.materials.size() ? renderer.materials[i] : AssetID{0};
        if (!view.filter.shows_property(view.component, label, "Materials"))
        {
            continue;
        }
        ImGui::PushID(static_cast<int>(i));
        property_row(label.c_str());
        if (draw_asset("##slot", id, AssetType::Material))
        {
            set_material_slot(renderer.materials, submeshes.size(), i, id);
        }
        ImGui::PopID();
    }
}

} // namespace

// Returns true when an asset was dropped onto the thumbnail or the slot was cleared.
bool draw_asset(const char* label, AssetID& id, AssetType asset_type)
{
    const AssetKindInfo& kind       = slot_kind(asset_type);
    const ImVec2         thumb_size = {64.0f, 64.0f};
    bool                 changed    = false;

    ImGui::PushID(label);

    const Path source = id ? EditorAssetManager::get().try_get_source_path(id) : Path{};

    EditorResourceCache::ThumbnailResult thumbnail{};
    if (id && !source.empty())
    {
        thumbnail = EditorResourceCache::get().request_thumbnail(source, kind.kind);
    }

    if (thumbnail.ready)
    {
        ImGui::Image(reinterpret_cast<ImTextureID>(thumbnail.tex_id), thumb_size, {thumbnail.uv0[0], thumbnail.uv0[1]},
                     {thumbnail.uv1[0], thumbnail.uv1[1]});
    }
    else if (GRITexture2D* icon = asset_icon(asset_type, id))
    {
        ImGui::Image(reinterpret_cast<ImTextureID>(icon->get_native_handle()), thumb_size);
    }
    else
    {
        ImGui::Dummy(thumb_size);
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  IM_COL32(40, 40, 40, 255));
    }

    if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
    {
        if (const auto* hover = target.peek())
        {
            const bool compatible = fits_slot(*hover, asset_type);
            target.draw_compat_feedback(compatible, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::SetTooltip(compatible ? "Drop to assign" : "Wrong type — needs %s", kind.label);
        }
        if (const auto* payload = target.accept())
        {
            auto& projects = ProjectManager::get();
            if (fits_slot(*payload, asset_type) && projects.is_open())
            {
                const Path path =
                    projects.descriptor().root / projects.descriptor().asset_source_dir / payload->items[0].rel_path;
                id      = EditorAssetManager::get().import_asset_at(path, kind.asset_type);
                changed = true;
            }
        }
    }

    ImGui::SameLine();
    ImGui::BeginGroup();
    if (const char* shown = ImGui::FindRenderedTextEnd(label); shown != label)
    {
        ImGui::TextUnformatted(label, shown);
    }
    ImGui::TextDisabled("%s", source.empty() ? "None" : source.stem().string().c_str());
    if (id && ImGui::SmallButton("Clear"))
    {
        id      = AssetID{};
        changed = true;
    }
    ImGui::EndGroup();

    ImGui::PopID();
    return changed;
}

void draw_mesh_renderer(const PropertyView& view, const TypeInfo& type, MeshRendererComponent& renderer)
{
    if (!begin_property_table())
    {
        return;
    }
    const AssetID mesh_before = renderer.mesh_id;
    draw_property_rows(view, type, &renderer, [](const Property& property, const void*)
                       { return std::strcmp(property.name, "materials") != 0; });
    replace_material_slots(renderer, mesh_before,
                           [](AssetID mesh)
                           {
                               const Path source = EditorAssetManager::get().try_get_source_path(mesh);
                               return is_gltf_path(source) ? import_gltf_materials(source) : Vector<AssetID>{};
                           });
    draw_material_slots(view, renderer);
    end_property_table();
}

void draw_material(const PropertyView& view, Entity entity, const TypeInfo& type, MaterialComponent& material,
                   CommandDispatcher& dispatcher, SceneEditorContext& context)
{
    if (begin_property_table())
    {
        draw_property_rows(view, type, &material,
                           [](const Property& property, const void* object)
                           {
                               const bool is_texture = property.meta.asset_type == AssetType::Texture2D;
                               const bool is_asset   = property.meta.asset_type == AssetType::Material;
                               // Inline factors and maps apply only without a material asset; maps are edited in
                               // the Material Editor.
                               return !is_texture &&
                                      (is_asset || !static_cast<const MaterialComponent*>(object)->material_id);
                           });
        end_property_table();
    }

    ImGui::Spacing();
    if (ImGui::SmallButton("Edit Material..."))
    {
        const UUID id = entity.get_component<IDComponent>().id;
        dispatcher.enqueue(create_unique<OpenMaterialEditorCmd>(context, MaterialTarget{id, AssetID{}}));
    }
}

} // namespace Ignis::InspectorUI
