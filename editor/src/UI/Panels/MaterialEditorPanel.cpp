#include "edpch.h"
#include "MaterialEditorPanel.h"

#include "UI/SceneEditor/SceneEditorContext.h"
#include "UI/Commands/SceneCommands.h"
#include "UI/ImExt/ImExt.h"
#include "EditorResourceCache.h"
#include "Asset/EditorAssetManager.h"
#include "Project/ProjectManager.h"

#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Renderer.h>
#include <Ignis/Asset/MaterialSource.h>
#include <Ignis/Scene/MaterialResolver.h>

namespace Ignis
{

static constexpr uint64_t k_inline_mat_bit = 0x8000'0000'0000'0000ULL;

PanelId MaterialEditorPanel::get_id() const
{
    return 8;
}

void MaterialEditorPanel::update(float, IWorkspaceData* ctx)
{
    if (!ctx)
    {
        return;
    }
    m_target = static_cast<SceneEditorData*>(ctx)->material_editor_target;
}

MaterialEditorPanel::SlotEdit MaterialEditorPanel::draw_pbr_texture_slot(const char* label, AssetID& asset,
                                                                         GRITexture2D* default_preview)
{
    ImGui::TableNextRow();

    ImGui::TableSetColumnIndex(0);
    const ImVec2 thumb_size = {48.0f, 48.0f};

    ImTextureID preview_id =
        default_preview ? reinterpret_cast<ImTextureID>(default_preview->get_native_handle()) : ImTextureID{};

    if (preview_id)
    {
        ImGui::Image(preview_id, thumb_size);
    }
    else
    {
        ImGui::Dummy(thumb_size);
    }
    ImVec2      thumb_min = ImGui::GetItemRectMin();
    ImVec2      thumb_max = ImGui::GetItemRectMax();
    ImDrawList* dl        = ImGui::GetWindowDrawList();
    const bool  assigned  = static_cast<bool>(asset);

    if (!preview_id)
    {
        ImU32 fill = assigned ? IM_COL32(55, 75, 95, 255) : IM_COL32(35, 35, 35, 255);
        dl->AddRectFilled(thumb_min, thumb_max, fill);
    }
    dl->AddRect(thumb_min, thumb_max, IM_COL32(80, 80, 80, 255));

    SlotEdit edit = SlotEdit::None;
    if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
    {
        if (const auto* hover = target.peek())
        {
            bool compat = hover->count > 0 && std::strcmp(hover->items[0].type_label, "TEX") == 0;
            target.draw_compat_feedback(compat, thumb_min, thumb_max);
            ImGui::SetTooltip(compat ? "Drop to assign texture" : "Wrong type — needs TEX");
        }
        if (const auto* p = target.accept())
        {
            auto& pm = ProjectManager::get();
            if (p->count > 0 && std::strcmp(p->items[0].type_label, "TEX") == 0 && pm.is_open())
            {
                Path abs = pm.descriptor().root / pm.descriptor().asset_source_dir / p->items[0].rel_path;
                asset    = EditorAssetManager::get().import_asset_at(abs, AssetType::Texture2D);
                edit     = SlotEdit::Assigned;
            }
        }
    }

    ImGui::TableSetColumnIndex(1);
    ImGui::TextUnformatted(label);
    if (assigned)
    {
        const Path source = EditorAssetManager::get().try_get_source_path(asset);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(120, 200, 120, 255));
        ImGui::TextUnformatted(source.empty() ? "Unknown" : source.filename().string().c_str());
        ImGui::PopStyleColor();
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(100, 100, 100, 255));
        ImGui::TextUnformatted("—");
        ImGui::PopStyleColor();
    }

    ImGui::TableSetColumnIndex(2);
    if (assigned)
    {
        ImGui::PushID(label);
        if (ImGui::SmallButton("×"))
        {
            asset = AssetID{};
            edit  = SlotEdit::Cleared;
        }
        ImGui::PopID();
    }

    return edit;
}

static void draw_pipeline_layout(const MergedPipelineReflection& layout)
{
    if (!ImGui::CollapsingHeader("Pipeline Layout") ||
        !ImGui::BeginTable("##pipeline_layout", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
    {
        return;
    }
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Set", ImGuiTableColumnFlags_WidthFixed, 40.0f);
    ImGui::TableSetupColumn("Binding", ImGuiTableColumnFlags_WidthFixed, 60.0f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 80.0f);
    ImGui::TableSetupColumn("Stages", ImGuiTableColumnFlags_WidthFixed, 60.0f);
    ImGui::TableHeadersRow();

    for (const auto& b : layout.bindings)
    {
        const char* type = "?";
        switch (b.type)
        {
            case MergedResourceType::UniformBuffer:
                type = "UBO";
                break;
            case MergedResourceType::StorageBuffer:
                type = "SSBO";
                break;
            case MergedResourceType::StorageTexture:
                type = "Image";
                break;
            case MergedResourceType::SeparateImage:
                type = "Texture";
                break;
            case MergedResourceType::SeparateSampler:
                type = "Sampler";
                break;
            default:
                break;
        }
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(b.name.c_str());
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("%u", b.set);
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("%u", b.binding);
        ImGui::TableSetColumnIndex(3);
        ImGui::TextUnformatted(type);
        ImGui::TableSetColumnIndex(4);
        ImGui::Text("%s%s", b.stage_mask & 0x01 ? "V" : "", b.stage_mask & 0x02 ? "P" : "");
    }
    ImGui::EndTable();
}

void MaterialEditorPanel::draw(IWorkspaceData* ctx)
{
    MaterialComponent* component = nullptr;
    Entity             entity;
    AssetID            asset_id = m_target.asset;

    if (!asset_id)
    {
        auto* data = static_cast<SceneEditorData*>(ctx);
        if (data && data->scene && m_target.entity)
        {
            entity = data->scene->find_entity(m_target.entity);
        }
        if (!entity.is_valid() || !entity.has_component<MaterialComponent>())
        {
            ImGui::TextDisabled("No material selected");
            return;
        }
        component = &entity.get_component<MaterialComponent>();
        asset_id  = component->material_id;
    }

    SharedPtr<AssetMaterial> asset;
    SharedPtr<Material>      mat;
    MaterialDesc             desc;
    if (asset_id)
    {
        mat   = resolve_material(asset_id);
        asset = EditorAssetManager::get().try_get_material(asset_id);
        if (!asset)
        {
            ImGui::TextDisabled("Loading material...");
            return;
        }
        desc = asset->get_desc();
        ImGui::TextUnformatted(EditorAssetManager::get().try_get_source_path(asset_id).stem().string().c_str());
    }
    else
    {
        desc = to_material_desc(*component);
        mat  = resolve_inline_material(k_inline_mat_bit | static_cast<uint64_t>(m_target.entity), desc);
        if (entity.has_component<NameComponent>())
        {
            ImGui::TextUnformatted(entity.get_component<NameComponent>().name.c_str());
        }
    }
    ImGui::Separator();
    ImGui::Spacing();

    bool dirty = false;

    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
    dirty |= ImGui::ColorEdit4("Albedo Colour", desc.albedo_colour.data, ImGuiColorEditFlags_AlphaBar);
    dirty |= ImGui::ColorEdit4("Emissive Colour", desc.emissive_colour.data, ImGuiColorEditFlags_AlphaBar);
    dirty |= ImGui::SliderFloat("Roughness", &desc.roughness_factor, 0.0f, 1.0f);
    dirty |= ImGui::SliderFloat("Metallic", &desc.metallic_factor, 0.0f, 1.0f);
    dirty |= ImGui::DragFloat("Emissive Intensity", &desc.emissive_intensity, 0.1f, 0.0f, 100.0f);

    // Blending and culling are pipeline state, which only a .mat stores.
    int mode = static_cast<int>(desc.alpha_mode);
    if (ImGui::Combo("Alpha Mode", &mode, asset ? "Opaque\0Mask\0Blend\0" : "Opaque\0Mask\0"))
    {
        desc.alpha_mode   = static_cast<AlphaMode>(mode);
        desc.alpha_cutoff = desc.alpha_cutoff > 0.0f ? desc.alpha_cutoff : 0.5f;
        dirty             = true;
    }
    if (desc.alpha_mode == AlphaMode::Mask)
    {
        dirty |= ImGui::SliderFloat("Alpha Cutoff", &desc.alpha_cutoff, 0.01f, 1.0f);
    }
    if (asset)
    {
        dirty |= ImGui::Checkbox("Two Sided", &desc.two_sided);
    }
    ImGui::PopItemWidth();

    ImGui::Spacing();

    if (ImGui::BeginTable("##tex_slots", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit))
    {
        ImGui::TableSetupColumn("##thumb", ImGuiTableColumnFlags_WidthFixed, 52.0f);
        ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##clear", ImGuiTableColumnFlags_WidthFixed, 20.0f);

        GRITexture2D* white_tex = EditorResourceCache::get().get_white_texture();

        const auto draw_slot = [&](const char* label, AssetID& slot, GRITexture2D* preview = nullptr)
        {
            const SlotEdit edit = draw_pbr_texture_slot(label, slot, preview);
            dirty |= edit != SlotEdit::None;
            return edit;
        };
        // A map is scaled by its factor, so assigning one opens the factor up fully.
        const auto apply_factor = [](SlotEdit edit, float& factor, float fallback)
        {
            if (edit != SlotEdit::None)
            {
                factor = edit == SlotEdit::Assigned ? 1.0f : fallback;
            }
        };

        draw_slot("Albedo", desc.albedo_tex, white_tex);
        draw_slot("Normal", desc.normal_tex);
        apply_factor(draw_slot("Roughness", desc.roughness_tex), desc.roughness_factor,
                     MaterialDesc{}.roughness_factor);
        apply_factor(draw_slot("Metallic", desc.metallic_tex), desc.metallic_factor, MaterialDesc{}.metallic_factor);
        draw_slot("AO", desc.ao_tex, white_tex);
        Math::LinearColour& emissive = desc.emissive_colour;
        if (draw_slot("Emissive", desc.emissive_tex) == SlotEdit::Assigned && emissive.r == 0.0f &&
            emissive.g == 0.0f && emissive.b == 0.0f)
        {
            emissive = {1.0f, 1.0f, 1.0f, 1.0f};
        }

        ImGui::EndTable();
    }

    if (asset)
    {
        if (dirty)
        {
            asset->set_desc(desc);
        }
        if (ImGui::Button("Save"))
        {
            const Path source = EditorAssetManager::get().try_get_source_path(asset_id);
            if (!write_material_source(source, desc))
            {
                IG_ERROR("Material Editor: could not save '{}'", source.string());
            }
        }
    }
    else if (dirty)
    {
        component->albedo_colour      = desc.albedo_colour;
        component->emissive_colour    = desc.emissive_colour;
        component->emissive_intensity = desc.emissive_intensity;
        component->roughness_factor   = desc.roughness_factor;
        component->metallic_factor    = desc.metallic_factor;
        component->alpha_cutoff       = desc.alpha_mode == AlphaMode::Mask ? desc.alpha_cutoff : 0.0f;
        component->albedo_tex         = desc.albedo_tex;
        component->normal_tex         = desc.normal_tex;
        component->roughness_tex      = desc.roughness_tex;
        component->metallic_tex       = desc.metallic_tex;
        component->ao_tex             = desc.ao_tex;
        component->emissive_tex       = desc.emissive_tex;
    }

    if (mat)
    {
        draw_pipeline_layout(mat->get_pipeline_layout());
    }
}

} // namespace Ignis
