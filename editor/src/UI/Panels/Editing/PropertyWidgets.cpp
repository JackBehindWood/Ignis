#include "edpch.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include "UI/Panels/Editing/AssetSlot.h"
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

} // namespace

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

} // namespace Ignis::InspectorUI
