#include "edpch.h"
#include "MaterialEditorPanel.h"

#include "Editing/SceneEditorContext.h"
#include "Commands/SceneCommands.h"
#include "UI/ImExt/ImExt.h"
#include "UI/ImExt/Widgets.h"
#include "Assets/EditorResourceCache.h"
#include "Assets/EditorAssetManager.h"
#include "Project/ProjectManager.h"

#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Asset/MaterialSource.h>
#include <Ignis/Scene/MaterialResolver.h>
#include <Ignis/Reflection/Engine.gen.h>

namespace Ignis
{

void MaterialEditorPanel::update(float)
{
    m_target = m_context.material_editor_target;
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
            bool compat = hover->count > 0 && hover->items[0].kind == AssetKind::Texture;
            target.draw_compat_feedback(compat, thumb_min, thumb_max);
            ImGui::SetTooltip(compat ? "Drop to assign texture" : "Wrong type — needs TEX");
        }
        if (const auto* p = target.accept())
        {
            auto& pm = ProjectManager::get();
            if (p->count > 0 && p->items[0].kind == AssetKind::Texture && pm.is_open())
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
        ImGui::Text("%s%s%s", b.stage_mask & kStageBit_Vertex ? "V" : "", b.stage_mask & kStageBit_Pixel ? "P" : "",
                    b.stage_mask & kStageBit_Compute ? "C" : "");
    }
    ImGui::EndTable();
}

void MaterialEditorPanel::draw()
{
    MaterialComponent* component = nullptr;
    Entity             entity;
    AssetID            asset_id = m_target.asset;

    if (!asset_id)
    {
        auto* data = &m_context;
        if (data->scene && m_target.entity)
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
        mat  = resolve_inline_material(material_cache_key(*component, m_target.entity), desc);
        if (entity.has_component<NameComponent>())
        {
            ImGui::TextUnformatted(entity.get_component<NameComponent>().name.c_str());
        }
    }
    ImGui::Spacing();

    const Reflect::TypeInfo& material_type = Reflect::TypeOf<MaterialComponent>::get();
    Optional<String>         before        = component ? snapshot_component(entity, material_type) : Optional<String>{};

    bool       dirty   = false;
    const auto section = [](const char* title, ImExt::Icon icon)
    {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const bool   open = ImGui::CollapsingHeader(("      " + String(title)).c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        const float  size = ImGui::GetFontSize();
        ImExt::DrawIcon(ImGui::GetWindowDrawList(), icon,
                        {start.x + ImGui::GetTreeNodeToLabelSpacing() + size * 0.5f,
                         start.y + ImGui::GetStyle().FramePadding.y + size * 0.5f},
                        size * 0.55f, ImGui::GetColorU32(ImGuiCol_Text));
        return open;
    };
    const auto row = [](const char* label)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(ImGui::GetContentRegionMax().x * 0.36f);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };

    if (section("Surface", ImExt::Icon::Grading))
    {
        row("Albedo");
        dirty |= ImGui::ColorEdit4("##albedo", desc.albedo_colour.data, ImGuiColorEditFlags_AlphaBar);
        row("Roughness");
        dirty |= ImExt::SliderFloat("##roughness", &desc.roughness_factor, 0.0f, 1.0f);
        row("Metallic");
        dirty |= ImExt::SliderFloat("##metallic", &desc.metallic_factor, 0.0f, 1.0f);
    }
    if (section("Emissive", ImExt::Icon::Bloom))
    {
        row("Colour");
        dirty |= ImGui::ColorEdit4("##emissive", desc.emissive_colour.data, ImGuiColorEditFlags_AlphaBar);
        row("Nits");
        dirty |= ImGui::DragFloat("##nits", &desc.emissive_intensity, 0.01f, 1.0f, 1000000.0f, "%.0f",
                                  ImGuiSliderFlags_Logarithmic);
    }
    if (section("Blending", ImExt::Icon::Vignette))
    {
        // Blending and culling are pipeline state, which only a .mat stores.
        int mode = static_cast<int>(desc.alpha_mode);
        row("Alpha Mode");
        if (ImGui::Combo("##alpha_mode", &mode, asset ? "Opaque\0Mask\0Blend\0" : "Opaque\0Mask\0"))
        {
            desc.alpha_mode   = static_cast<AlphaMode>(mode);
            desc.alpha_cutoff = desc.alpha_cutoff > 0.0f ? desc.alpha_cutoff : 0.5f;
            dirty             = true;
        }
        if (desc.alpha_mode == AlphaMode::Mask)
        {
            row("Alpha Cutoff");
            dirty |= ImExt::SliderFloat("##cutoff", &desc.alpha_cutoff, 0.01f, 1.0f);
        }
        if (asset)
        {
            row("Two Sided");
            dirty |= ImGui::Checkbox("##two_sided", &desc.two_sided);
        }
    }

    ImGui::Spacing();

    if (section("Textures", ImExt::Icon::Grid) &&
        ImGui::BeginTable("##tex_slots", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit))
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
            m_unsaved[static_cast<uint64_t>(asset_id)] = true;
        }
        const bool unsaved = m_unsaved.contains(static_cast<uint64_t>(asset_id));
        ImGui::Spacing();
        ImGui::BeginDisabled(!unsaved);
        if (ImGui::Button(unsaved ? "Save *" : "Saved", {-FLT_MIN, 0.0f}))
        {
            const Path source = EditorAssetManager::get().try_get_source_path(asset_id);
            if (write_material_source(source, desc))
            {
                m_unsaved.erase(static_cast<uint64_t>(asset_id));
            }
            else
            {
                IG_ERROR("Material Editor: could not save '{}'", source.string());
            }
        }
        ImGui::EndDisabled();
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

    if (component)
    {
        m_edits.track(entity, material_type, std::move(before));
        // A drag is one step of history, recorded when it ends.
        if (!ImGui::IsAnyItemActive() && !ImExt::SliderAwaitingDoubleClick())
        {
            m_edits.flush(*m_context.scene, m_context.dispatcher);
        }
    }

    if (mat)
    {
        draw_pipeline_layout(mat->get_pipeline_layout());
    }
}

} // namespace Ignis
