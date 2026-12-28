#include "edpch.h"
#include "UI/ComponentInspector.h"
#include "UI/ImExt/ImExt.h"
#include "Commands/SceneCommands.h"
#include "EditorResourceCache.h"
#include "Asset/EditorAssetManager.h"
#include "Scripting/ScriptManager.h"

#include <Ignis/Asset/AssetMesh.h>
#include <Ignis/Core/Shell.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Reflection/Serialize.h>
#include <Ignis/Reflection/TypeRegistry.h>
#include <Ignis/Scene/EntityRef.h>

namespace Ignis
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

template <typename T>
bool is_type(const TypeInfo& type)
{
    return &type == &Reflect::TypeOf<T>::get();
}

// "cast_shadows" becomes "Cast Shadows".
String prettify(StringView name)
{
    String label;
    bool   upper = true;
    for (const char c : name)
    {
        if (c == '_')
        {
            label += ' ';
            upper = true;
            continue;
        }
        label += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        upper = false;
    }
    return label;
}

struct AssetKind
{
    const char* label;
    AssetType   type;
};

AssetKind asset_kind(AssetType type)
{
    switch (type)
    {
        case AssetType::Mesh:
            return {"MSH", type};
        case AssetType::Material:
            return {"MAT", type};
        default:
            return {"TEX", AssetType::Texture2D};
    }
}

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
    return cache.get_type_icon(asset_kind(type).label);
}

// Returns true when an asset was dropped onto the thumbnail or the slot was cleared.
bool draw_asset(const char* label, AssetID& id, AssetType asset_type)
{
    const AssetKind kind       = asset_kind(asset_type);
    const ImVec2    thumb_size = {64.0f, 64.0f};
    bool            changed    = false;

    ImGui::PushID(label);

    const Path source = id ? EditorAssetManager::get().try_get_source_path(id) : Path{};

    EditorResourceCache::ThumbnailResult thumbnail{};
    if (id && !source.empty())
    {
        thumbnail = EditorResourceCache::get().request_thumbnail(source, kind.label);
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
            const bool compatible = hover->count > 0 && std::strcmp(hover->items[0].type_label, kind.label) == 0;
            target.draw_compat_feedback(compatible, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::SetTooltip(compatible ? "Drop to assign" : "Wrong type — needs %s", kind.label);
        }
        if (const auto* payload = target.accept())
        {
            auto& projects = ProjectManager::get();
            if (payload->count > 0 && std::strcmp(payload->items[0].type_label, kind.label) == 0 && projects.is_open())
            {
                const Path path =
                    projects.descriptor().root / projects.descriptor().asset_source_dir / payload->items[0].rel_path;
                id      = EditorAssetManager::get().import_asset_at(path, kind.type);
                changed = true;
            }
        }
    }

    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::TextUnformatted(label);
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

void draw_properties(const TypeInfo& type, void* object);

void draw_float(const char* label, float& value, const PropertyMeta& meta)
{
    if (meta.widget == WidgetHint::Angle)
    {
        ImGui::SliderAngle(label, &value);
    }
    else if (meta.min && meta.max)
    {
        ImGui::SliderFloat(label, &value, *meta.min, *meta.max);
    }
    else
    {
        ImGui::DragFloat(label, &value, meta.step.value_or(0.1f), meta.min.value_or(-FLT_MAX),
                         meta.max.value_or(FLT_MAX), "%.3f");
    }
}

void draw_quat(const char* label, Math::Quatf& rotation)
{
    // Euler angles are not unique, so the ones being dragged are kept rather than read back.
    static UnorderedMap<ImGuiID, Math::Vec3f> s_euler;

    const ImGuiID id = ImGui::GetID(label);
    if (!ImGui::IsAnyItemActive() || !s_euler.contains(id))
    {
        s_euler[id] = rotation.to_euler();
    }
    Math::Vec3f& euler      = s_euler[id];
    float        degrees[3] = {Math::degrees(euler.x), Math::degrees(euler.y), Math::degrees(euler.z)};
    if (ImGui::DragFloat3(label, degrees, 0.5f))
    {
        euler    = {Math::radians(degrees[0]), Math::radians(degrees[1]), Math::radians(degrees[2])};
        rotation = Math::Quatf::from_euler(euler).normalized();
    }
}

void draw_camera(SceneCamera& camera)
{
    const bool perspective = camera.projection_type() == SceneCamera::ProjectionType::Perspective;
    float      size        = perspective ? camera.fov() : camera.ortho_size();
    float      near_clip   = camera.near_clip();
    float      far_clip    = camera.far_clip();
    bool       changed     = false;

    ImGui::Text("Projection: %s", perspective ? "Perspective" : "Orthographic");
    changed |= perspective ? ImGui::DragFloat("FOV", &size, 0.5f, 1.0f, 175.0f)
                           : ImGui::DragFloat("Size", &size, 0.1f, 0.01f, 10000.0f);
    changed |= ImGui::DragFloat("Near", &near_clip, 0.01f, 0.001f, far_clip - 0.01f);
    changed |= ImGui::DragFloat("Far", &far_clip, 1.0f, near_clip + 0.01f, 100000.0f);

    if (!changed)
    {
        return;
    }
    if (perspective)
    {
        camera.set_perspective(size, near_clip, far_clip);
    }
    else
    {
        camera.set_orthographic(size, near_clip, far_clip);
    }
}

void draw_scalar(const char* label, const TypeInfo& type, void* value, const PropertyMeta& meta)
{
    const bool colour = meta.widget == WidgetHint::Colour;
    const auto drag   = meta.step.value_or(0.1f);
    switch (type.value)
    {
        case ValueKind::Bool:
            ImGui::Checkbox(label, static_cast<bool*>(value));
            break;
        case ValueKind::Int32:
            ImGui::DragScalar(label, ImGuiDataType_S32, value);
            break;
        case ValueKind::UInt32:
            ImGui::DragScalar(label, ImGuiDataType_U32, value);
            break;
        case ValueKind::Int64:
            ImGui::DragScalar(label, ImGuiDataType_S64, value);
            break;
        case ValueKind::UInt64:
            ImGui::DragScalar(label, ImGuiDataType_U64, value);
            break;
        case ValueKind::Float:
            draw_float(label, *static_cast<float*>(value), meta);
            break;
        case ValueKind::Double:
            ImGui::DragScalar(label, ImGuiDataType_Double, value, drag);
            break;
        case ValueKind::String:
        {
            String& text = *static_cast<String*>(value);
            char    buffer[512];
            std::snprintf(buffer, sizeof(buffer), "%s", text.c_str());
            if (ImGui::InputText(label, buffer, sizeof(buffer)))
            {
                text = buffer;
            }
            break;
        }
        case ValueKind::Vec2:
            ImGui::DragFloat2(label, &static_cast<Math::Vec2f*>(value)->x, drag);
            break;
        case ValueKind::Vec3:
        {
            float* data = &static_cast<Math::Vec3f*>(value)->x;
            colour ? ImGui::ColorEdit3(label, data) : ImGui::DragFloat3(label, data, drag);
            break;
        }
        case ValueKind::Vec4:
        {
            float* data = &static_cast<Math::Vec4f*>(value)->x;
            colour ? ImGui::ColorEdit4(label, data) : ImGui::DragFloat4(label, data, drag);
            break;
        }
        case ValueKind::Quat:
            draw_quat(label, *static_cast<Math::Quatf*>(value));
            break;
        case ValueKind::Colour:
            ImGui::ColorEdit4(label, static_cast<Math::LinearColour*>(value)->data, ImGuiColorEditFlags_AlphaBar);
            break;
        case ValueKind::Uuid:
            if (meta.asset_type != AssetType::None)
            {
                draw_asset(label, *static_cast<AssetID*>(value), meta.asset_type);
            }
            else
            {
                ImGui::LabelText(label, "%llu", static_cast<uint64_t>(*static_cast<UUID*>(value)));
            }
            break;
        case ValueKind::EntityRef:
            ImGui::LabelText(label, "%llu", static_cast<uint64_t>(static_cast<EntityRef*>(value)->id));
            break;
        case ValueKind::Camera:
            draw_camera(*static_cast<SceneCamera*>(value));
            break;
        case ValueKind::None:
            ImGui::LabelText(label, "%s", type.name);
            break;
    }
}

void draw_value(const char* label, const TypeInfo& type, void* value, const PropertyMeta& meta)
{
    switch (type.kind)
    {
        case TypeKind::Enum:
        {
            const int64_t current = type.enumeration->get(value);
            const char*   preview = "?";
            for (const Reflect::EnumEntry& entry : type.entries)
            {
                if (entry.value == current)
                {
                    preview = entry.name;
                }
            }
            if (ImGui::BeginCombo(label, preview))
            {
                for (const Reflect::EnumEntry& entry : type.entries)
                {
                    if (ImGui::Selectable(entry.name, entry.value == current))
                    {
                        type.enumeration->set(value, entry.value);
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case TypeKind::Array:
        {
            if (!ImGui::TreeNode(label))
            {
                break;
            }
            const TypeInfo& element = type.array->element();
            size_t          size    = type.array->size(value);
            for (size_t i = 0; i < size; ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                draw_value(std::to_string(i).c_str(), element, type.array->at(value, i), meta);
                ImGui::PopID();
            }
            if (ImGui::SmallButton("+"))
            {
                type.array->resize(value, size + 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("-") && size > 0)
            {
                type.array->resize(value, size - 1);
            }
            ImGui::TreePop();
            break;
        }
        case TypeKind::Struct:
            if (ImGui::TreeNode(label))
            {
                draw_properties(type, value);
                ImGui::TreePop();
            }
            break;
        default:
            draw_scalar(label, type, value, meta);
            break;
    }
}

bool is_enabled(const TypeInfo& type, const Property& property, void* object)
{
    if (!property.meta.edit_if)
    {
        return true;
    }
    for (const Property& other : type.properties)
    {
        if (std::strcmp(other.name, property.meta.edit_if) == 0 && other.type().value == ValueKind::Bool)
        {
            return *static_cast<const bool*>(other.get(object));
        }
    }
    return true;
}

void draw_property(const TypeInfo& type, const Property& property, void* object)
{
    const String label = property.meta.display_name ? String(property.meta.display_name) : prettify(property.name);
    const bool   disabled =
        Reflect::has_flag(property.flags, PropertyFlags::ReadOnly) || !is_enabled(type, property, object);

    ImGui::BeginDisabled(disabled);
    draw_value(label.c_str(), property.type(), property.get(object), property.meta);
    ImGui::EndDisabled();

    if (property.meta.tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", property.meta.tooltip);
    }
}

void draw_properties(const TypeInfo& type, void* object)
{
    const char* category = "";
    for (const Property& property : type.properties)
    {
        if (!Reflect::has_flag(property.flags, PropertyFlags::Edit))
        {
            continue;
        }
        const char* next = property.meta.category ? property.meta.category : "";
        if (std::strcmp(next, category) != 0)
        {
            category = next;
            ImGui::SeparatorText(category);
        }
        draw_property(type, property, object);
    }
}

// One row per material the mesh names; an empty one takes the Material component.
void draw_material_slots(MeshRendererComponent& renderer)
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
        ImGui::PushID(static_cast<int>(i));
        if (draw_asset(label.c_str(), id, AssetType::Material))
        {
            renderer.materials.resize(std::max(renderer.materials.size(), submeshes.size()), AssetID{0});
            renderer.materials[i] = id;
        }
        ImGui::PopID();
    }
}

void draw_mesh_renderer(const TypeInfo& type, MeshRendererComponent& renderer)
{
    const AssetID mesh_before = renderer.mesh_id;
    for (const Property& property : type.properties)
    {
        if (std::strcmp(property.name, "materials") != 0)
        {
            draw_property(type, property, &renderer);
        }
    }
    // Slots belong to a mesh, so they are replaced with it.
    if (renderer.mesh_id != mesh_before)
    {
        const Path source  = EditorAssetManager::get().try_get_source_path(renderer.mesh_id);
        renderer.materials = is_gltf_path(source) ? import_gltf_materials(source) : Vector<AssetID>{};
    }
    draw_material_slots(renderer);
}

void draw_material(Entity entity, const TypeInfo& type, MaterialComponent& material, CommandDispatcher* dispatcher,
                   SceneEditorContext& context)
{
    for (const Property& property : type.properties)
    {
        const bool is_texture = property.meta.asset_type == AssetType::Texture2D;
        const bool is_asset   = property.meta.asset_type == AssetType::Material;
        // Inline factors and maps apply only without a material asset; maps are edited in the Material Editor.
        if (!is_texture && (is_asset || !material.material_id))
        {
            draw_property(type, property, &material);
        }
    }

    ImGui::Spacing();
    if (ImGui::SmallButton("Edit Material..."))
    {
        const UUID id = entity.get_component<IDComponent>().id;
        if (dispatcher)
        {
            dispatcher->enqueue(create_unique<OpenMaterialEditorCmd>(context, MaterialTarget{id, AssetID{}}));
        }
    }
}

String save_values(const TypeInfo& type, const void* object)
{
    YAML::Emitter out;
    out << YAML::BeginMap;
    Reflect::save_fields(type, object, out);
    out << YAML::EndMap;
    return out.c_str();
}

void assign_script(ScriptComponent& component, const String& name)
{
    if (name != component.script_class)
    {
        component.script_class = name;
        component.saved_properties.clear();
    }
}

// A script's class is named after its file.
void accept_script_drop(ScriptComponent& component)
{
    auto target = ImExt::DragDrop::Target<AssetDragPayload>();
    if (!target)
    {
        return;
    }
    const auto* hover = target.peek();
    // The header declares the class; a .cpp only holds its method bodies.
    const bool compatible = hover && hover->count > 0 && std::strcmp(hover->items[0].extension, ".h") == 0;
    target.draw_compat_feedback(compatible, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    const auto* dropped = target.accept();
    if (!dropped || !compatible)
    {
        return;
    }
    const String name = Path(dropped->items[0].rel_path).stem().string();
    assign_script(component, name);
    if (!Reflect::TypeRegistry::find(name, TypeKind::Script))
    {
        ScriptManager::get().build();
    }
}

void draw_script_menu(ScriptComponent& component, bool locked)
{
    if (!ImGui::BeginPopupContextItem("##script_menu"))
    {
        return;
    }
    const Path file = ScriptManager::get().find_script(component.script_class);
    if (ImGui::MenuItem("Open", nullptr, false, !file.empty()))
    {
        Shell::open_in_text_editor(file);
    }
    if (ImGui::MenuItem("Recompile", nullptr, false, !ScriptManager::get().is_building()))
    {
        ScriptManager::get().rebuild();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Clear", nullptr, false, !locked && !component.script_class.empty()))
    {
        component.script_class.clear();
        component.saved_properties.clear();
    }
    ImGui::EndPopup();
}

constexpr float k_tile_padding = 8.0f;

float script_tile_height()
{
    return 2.0f * ImGui::GetTextLineHeight() + 2.0f * k_tile_padding;
}

// Icon, name and a line under it, in a rounded frame that acts as one button.
bool draw_script_tile(const char* title, const char* note, float width, bool selected)
{
    const float  height = script_tile_height();
    const ImVec2 min    = ImGui::GetCursorScreenPos();
    const ImVec2 max    = {min.x + width, min.y + height};

    const bool     clicked = ImGui::InvisibleButton("##tile", {width, height});
    const ImGuiCol fill    = ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered
                             : selected             ? ImGuiCol_Header
                                                    : ImGuiCol_FrameBg;
    ImDrawList*    draw    = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, ImGui::GetColorU32(fill), 6.0f);
    draw->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), 6.0f);

    const float  size = height - 2.0f * k_tile_padding;
    const ImVec2 icon = {min.x + k_tile_padding, min.y + k_tile_padding};
    if (GRITexture2D* texture = EditorResourceCache::get().get_type_icon("SCR"))
    {
        draw->AddImage(reinterpret_cast<ImTextureID>(texture->get_native_handle()), icon,
                       {icon.x + size, icon.y + size});
    }

    const ImVec2 text = {icon.x + size + ImGui::GetStyle().ItemSpacing.x, icon.y};
    draw->PushClipRect(min, {max.x - k_tile_padding, max.y}, true);
    draw->AddText(text, ImGui::GetColorU32(ImGuiCol_Text), title);
    draw->AddText({text.x, text.y + ImGui::GetTextLineHeight()}, ImGui::GetColorU32(ImGuiCol_TextDisabled), note);
    draw->PopClipRect();
    return clicked;
}

// Every built script, each drawn like the card it will fill.
void draw_script_list(ScriptComponent& component, float width)
{
    ImGui::SetNextWindowSizeConstraints({width, 0.0f}, {width, 6.0f * script_tile_height()});
    if (!ImGui::BeginPopup("##script_list"))
    {
        return;
    }
    const Vector<const TypeInfo*>& scripts = Reflect::TypeRegistry::of_kind(TypeKind::Script);
    if (scripts.empty())
    {
        ImGui::TextDisabled("No compiled scripts");
    }
    for (const TypeInfo* script : scripts)
    {
        ImGui::PushID(script->name);
        const Path   file = ScriptManager::get().find_script(script->name);
        const String note = file.filename().string();
        if (draw_script_tile(script->name, note.c_str(), ImGui::GetContentRegionAvail().x,
                             component.script_class == script->name))
        {
            assign_script(component, script->name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndPopup();
}

// The script as a card with a picker beside it. Neither changes the script while playing.
void draw_script_card(ScriptComponent& component, bool locked)
{
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const float arrow   = ImGui::GetFrameHeight();
    const float full    = ImGui::GetContentRegionAvail().x;

    const Path   file  = ScriptManager::get().find_script(component.script_class);
    const bool   empty = component.script_class.empty();
    const String title = empty ? "No script" : component.script_class;
    const String note  = locked         ? "Locked while playing"
                         : empty        ? "Drag a script here"
                         : file.empty() ? "File not found"
                                        : file.filename().string() + "  -  double-click to open";
    draw_script_tile(title.c_str(), note.c_str(), full - arrow - spacing, false);
    const bool hovered = ImGui::IsItemHovered();

    // ImGui accepts drops on disabled items too, so a running scene has to refuse them here.
    if (!locked)
    {
        accept_script_drop(component);
    }
    if (hovered && ImGui::IsMouseDoubleClicked(0) && !file.empty())
    {
        Shell::open_in_text_editor(file);
    }
    draw_script_menu(component, locked);

    ImGui::SameLine(0.0f, spacing);
    ImGui::BeginDisabled(locked);
    if (ImGui::Button("##pick", {arrow, script_tile_height()}))
    {
        ImGui::OpenPopup("##script_list");
    }
    const ImVec2 centre = {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
                           (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f};
    const float  half   = ImGui::GetFontSize() * 0.25f;
    ImGui::GetWindowDrawList()->AddTriangleFilled(
        {centre.x - half, centre.y - half * 0.6f}, {centre.x + half, centre.y - half * 0.6f},
        {centre.x, centre.y + half * 0.8f}, ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::EndDisabled();
    draw_script_list(component, full);
}

// Labels on the left, values filling the rest.
void draw_script_properties(const TypeInfo& type, void* object)
{
    if (!ImGui::BeginTable("##properties", 2, ImGuiTableFlags_SizingStretchProp))
    {
        return;
    }
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 0.38f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.62f);

    const char* category = "";
    for (const Property& property : type.properties)
    {
        if (!Reflect::has_flag(property.flags, PropertyFlags::Edit))
        {
            continue;
        }
        const char* next = property.meta.category ? property.meta.category : "";
        if (std::strcmp(next, category) != 0)
        {
            category = next;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", category);
        }

        const String label = property.meta.display_name ? String(property.meta.display_name) : prettify(property.name);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label.c_str());
        if (property.meta.tooltip && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", property.meta.tooltip);
        }

        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::BeginDisabled(Reflect::has_flag(property.flags, PropertyFlags::ReadOnly) ||
                             !is_enabled(type, property, object));
        draw_value(("##" + String(property.name)).c_str(), property.type(), property.get(object), property.meta);
        ImGui::EndDisabled();
    }
    ImGui::EndTable();
}

// Without a running instance the values are edited through a temporary one and written back.
void draw_saved_script(const TypeInfo& type, ScriptComponent& component)
{
    const auto temporary = type.script->create();
    void*      object    = type.script->object(*temporary);
    YAML::Node saved     = YAML::Load(component.saved_properties);
    if (saved.IsMap())
    {
        Reflect::load_fields(type, object, saved);
    }

    const String before = save_values(type, object);
    draw_script_properties(type, object);
    const String after = save_values(type, object);
    if (after == before)
    {
        return;
    }
    for (const auto& entry : YAML::Load(after))
    {
        saved[entry.first.as<std::string>()] = entry.second;
    }
    component.saved_properties = YAML::Dump(saved);
}

void draw_script(ScriptComponent& component, bool locked)
{
    draw_script_card(component, locked);
    ImGui::Spacing();

    const String& status = ScriptManager::get().status();
    if (!status.empty())
    {
        ImGui::TextDisabled("%s", status.c_str());
    }
    if (component.script_class.empty())
    {
        return;
    }

    const TypeInfo* script = Reflect::TypeRegistry::find(component.script_class, TypeKind::Script);
    if (!script)
    {
        ImGui::TextWrapped("'%s' is not in the script library. Its values are kept.", component.script_class.c_str());
    }
    else if (component.instance)
    {
        draw_script_properties(*script, script->script->object(*component.instance));
    }
    else
    {
        draw_saved_script(*script, component);
    }
}

void draw_sky(SkyComponent& sky)
{
    ImGui::Text("Environment: %s", sky.environment.empty() ? "Procedural" : sky.environment.c_str());
    if (!sky.environment.empty() && ImGui::SmallButton("Use Procedural"))
    {
        sky.environment.clear();
    }
    ImGui::TextDisabled("Bake an .hdr in IBL Studio to change it.");
}

} // namespace

bool ComponentInspector::is_listed(const TypeInfo& type)
{
    return !is_type<IDComponent>(type) && !is_type<NameComponent>(type);
}

String ComponentInspector::title(const TypeInfo& type)
{
    if (type.meta.display_name)
    {
        return type.meta.display_name;
    }
    StringView name = type.name;
    if (name.ends_with("Component"))
    {
        name.remove_suffix(9);
    }
    String title;
    for (const char c : name)
    {
        if (std::isupper(static_cast<unsigned char>(c)) && !title.empty())
        {
            title += ' ';
        }
        title += c;
    }
    return title;
}

void ComponentInspector::add(Scene& scene, Entity entity, const TypeInfo& type, CommandDispatcher* dispatcher)
{
    type.component->add(entity);
    if (is_type<MeshRendererComponent>(type))
    {
        entity.get_component<MeshRendererComponent>().mesh_id = EditorResourceCache::get().get_fallback_mesh_id();
    }
    if (dispatcher)
    {
        commit_component(*dispatcher, scene, entity, type, NullOpt);
    }
}

void ComponentInspector::track(Entity entity, const TypeInfo& type, Optional<String> before)
{
    if (snapshot_component(entity, type) == before)
    {
        return;
    }
    const UUID id      = entity.get_component<IDComponent>().id;
    const bool pending = std::ranges::any_of(m_pending, [&](const PendingEdit& edit)
                                             { return edit.entity == id && edit.type == &type; });
    if (!pending)
    {
        m_pending.push_back({id, &type, std::move(before)});
    }
}

void ComponentInspector::draw_name(Entity entity)
{
    if (!entity.has_component<NameComponent>())
    {
        return;
    }
    const TypeInfo&  type   = Reflect::TypeOf<NameComponent>::get();
    Optional<String> before = snapshot_component(entity, type);
    String&          name   = entity.get_component<NameComponent>().name;

    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%s", name.c_str());
    if (ImGui::InputText("Name", buffer, sizeof(buffer), ImGuiInputTextFlags_EnterReturnsTrue))
    {
        name = buffer;
        track(entity, type, std::move(before));
    }
}

void ComponentInspector::draw_section(Entity entity, const TypeInfo& type, CommandDispatcher* dispatcher)
{
    ImGui::PushID(type.name);
    bool       keep     = true;
    const bool closable = !is_type<TransformComponent>(type);
    String     header   = title(type);
    if (is_type<ScriptComponent>(type))
    {
        const String& script = static_cast<ScriptComponent*>(type.component->get(entity))->script_class;
        // The part after ### keeps the header's open state while the class changes.
        header = (script.empty() ? header : script + " (Script)") + "###header";
    }
    const bool open =
        ImGui::CollapsingHeader(header.c_str(), closable ? &keep : nullptr, ImGuiTreeNodeFlags_DefaultOpen);
    Optional<String> before = snapshot_component(entity, type);

    if (!keep)
    {
        type.component->remove(entity);
    }
    else if (open)
    {
        void* component = type.component->get(entity);
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.65f);
        if (is_type<MeshRendererComponent>(type))
        {
            draw_mesh_renderer(type, *static_cast<MeshRendererComponent*>(component));
        }
        else if (is_type<MaterialComponent>(type))
        {
            draw_material(entity, type, *static_cast<MaterialComponent*>(component), dispatcher, m_context);
        }
        else if (is_type<ScriptComponent>(type))
        {
            draw_script(*static_cast<ScriptComponent*>(component), m_locked);
        }
        else if (is_type<SkyComponent>(type))
        {
            draw_sky(*static_cast<SkyComponent*>(component));
        }
        else
        {
            draw_properties(type, component);
        }
        ImGui::PopItemWidth();
    }

    track(entity, type, std::move(before));
    ImGui::PopID();
}

void ComponentInspector::draw(Scene& scene, Entity entity, CommandDispatcher* dispatcher, bool playing)
{
    m_locked = playing;
    ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity)));
    draw_name(entity);
    ImGui::Separator();

    const TypeInfo& transform = Reflect::TypeOf<TransformComponent>::get();
    if (transform.component->has(entity))
    {
        draw_section(entity, transform, dispatcher);
    }
    for (const TypeInfo* type : Reflect::TypeRegistry::of_kind(TypeKind::Component))
    {
        if (type != &transform && is_listed(*type) && type->component->has(entity))
        {
            draw_section(entity, *type, dispatcher);
        }
    }
    ImGui::PopID();

    // A drag changes the value every frame but is one step of history, recorded when it ends.
    if (ImGui::IsAnyItemActive())
    {
        return;
    }
    if (dispatcher)
    {
        for (PendingEdit& edit : m_pending)
        {
            Entity target = scene.find_entity(edit.entity);
            if (target.is_valid())
            {
                commit_component(*dispatcher, scene, target, *edit.type, std::move(edit.before));
            }
        }
    }
    m_pending.clear();
}

} // namespace Ignis
