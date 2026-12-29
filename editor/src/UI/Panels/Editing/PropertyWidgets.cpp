#include "edpch.h"
#include "UI/Panels/Editing/PropertyWidgets.h"
#include "UI/Panels/Editing/AssetSlot.h"
#include "UI/ImExt/ImExt.h"
#include "UI/ImExt/Widgets.h"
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
        ImExt::SliderAngle(label, &value);
    }
    else if (meta.min && meta.max)
    {
        ImExt::SliderFloat(label, &value, *meta.min, *meta.max);
    }
    else
    {
        ImGui::DragFloat(label, &value, meta.step.value_or(0.1f), meta.min.value_or(-FLT_MAX),
                         meta.max.value_or(FLT_MAX), "%.3f");
    }
}

bool drag_axes(const char* label, float* values, float speed)
{
    static constexpr const char* k_formats[] = {"X %.3f", "Y %.3f", "Z %.3f"};
    static constexpr ImU32       k_colours[] = {IM_COL32(200, 70, 70, 255), IM_COL32(90, 165, 70, 255),
                                                IM_COL32(70, 120, 210, 255)};

    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const float width   = std::max((ImGui::GetContentRegionAvail().x - 2.0f * spacing) / 3.0f, 1.0f);
    bool        changed = false;

    ImGui::PushID(label);
    for (int i = 0; i < 3; ++i)
    {
        if (i > 0)
        {
            ImGui::SameLine(0.0f, spacing);
        }
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(width);
        changed |= ImGui::DragFloat("##axis", &values[i], speed, 0.0f, 0.0f, k_formats[i]);
        const ImVec2 min = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddRectFilled(min, {min.x + 3.0f, ImGui::GetItemRectMax().y}, k_colours[i]);
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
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
    if (drag_axes(label, degrees, 0.5f))
    {
        euler    = {Math::radians(degrees[0]), Math::radians(degrees[1]), Math::radians(degrees[2])};
        rotation = Math::Quatf::from_euler(euler).normalized();
    }
}

// Rows of its own, so it needs the table that is already open.
void draw_camera(SceneCamera& camera)
{
    const bool perspective = camera.projection_type() == SceneCamera::ProjectionType::Perspective;
    float      size        = perspective ? camera.fov() : camera.ortho_size();
    float      near_clip   = camera.near_clip();
    float      far_clip    = camera.far_clip();
    bool       changed     = false;

    ImGui::TextUnformatted(perspective ? "Perspective" : "Orthographic");
    property_row(perspective ? "FOV" : "Size");
    changed |= perspective ? ImGui::DragFloat("##size", &size, 0.5f, 1.0f, 175.0f)
                           : ImGui::DragFloat("##size", &size, 0.1f, 0.01f, 10000.0f);
    property_row("Near");
    changed |= ImGui::DragFloat("##near", &near_clip, 0.01f, 0.001f, far_clip - 0.01f);
    property_row("Far");
    changed |= ImGui::DragFloat("##far", &far_clip, 1.0f, near_clip + 0.01f, 100000.0f);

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
            colour ? ImGui::ColorEdit3(label, data) : drag_axes(label, data, drag);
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
                ImGui::Text("%llu", static_cast<uint64_t>(*static_cast<UUID*>(value)));
            }
            break;
        case ValueKind::EntityRef:
            ImGui::Text("%llu", static_cast<uint64_t>(static_cast<EntityRef*>(value)->id));
            break;
        case ValueKind::Camera:
            draw_camera(*static_cast<SceneCamera*>(value));
            break;
        case ValueKind::None:
            ImGui::TextUnformatted(type.name);
            break;
    }
}

// A button per value, side by side, when there are few and their names fit. False leaves the list to draw them.
bool draw_segments(const TypeInfo& type, void* value)
{
    const float spacing = 2.0f;
    const float count   = static_cast<float>(type.entries.size());
    const float width   = (ImGui::GetContentRegionAvail().x - spacing * (count - 1.0f)) / count;
    if (type.entries.size() > 3)
    {
        return false;
    }
    for (const Reflect::EnumEntry& entry : type.entries)
    {
        if (ImGui::CalcTextSize(entry.name).x + 8.0f > width)
        {
            return false;
        }
    }
    const int64_t current = type.enumeration->get(value);
    bool          first   = true;
    for (const Reflect::EnumEntry& entry : type.entries)
    {
        if (!first)
        {
            ImGui::SameLine(0.0f, spacing);
        }
        first = false;
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(entry.value == current ? ImGuiCol_ButtonActive
                                                                                               : ImGuiCol_FrameBg));
        if (ImGui::Button(entry.name, {width, 0.0f}))
        {
            type.enumeration->set(value, entry.value);
        }
        ImGui::PopStyleColor();
    }
    return true;
}

// Draws into the value column of the current row; arrays and structs add rows beneath it.
void draw_value(const char* name, const TypeInfo& type, void* value, const PropertyMeta& meta);

// A row whose label opens the rows beneath it.
bool tree_row(const char* label)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    const bool open = ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_SpanAvailWidth);
    ImGui::TableNextColumn();
    return open;
}

void draw_entry(const char* label, const TypeInfo& type, void* value, const PropertyMeta& meta)
{
    if (type.kind == TypeKind::Array || type.kind == TypeKind::Struct)
    {
        if (!tree_row(label))
        {
            return;
        }
        draw_value("##value", type, value, meta);
        ImGui::TreePop();
        return;
    }
    property_row(label, meta.tooltip);
    draw_value("##value", type, value, meta);
}

void draw_value(const char* name, const TypeInfo& type, void* value, const PropertyMeta& meta)
{
    switch (type.kind)
    {
        case TypeKind::Enum:
        {
            if (draw_segments(type, value))
            {
                break;
            }
            const int64_t current = type.enumeration->get(value);
            const char*   preview = "?";
            for (const Reflect::EnumEntry& entry : type.entries)
            {
                if (entry.value == current)
                {
                    preview = entry.name;
                }
            }
            if (ImGui::BeginCombo(name, preview))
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
            const TypeInfo& element = type.array->element();
            size_t          size    = type.array->size(value);
            if (ImGui::SmallButton("+"))
            {
                type.array->resize(value, size + 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("-") && size > 0)
            {
                type.array->resize(value, size - 1);
            }
            size = type.array->size(value);
            for (size_t i = 0; i < size; ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                draw_entry(std::to_string(i).c_str(), element, type.array->at(value, i), meta);
                ImGui::PopID();
            }
            break;
        }
        case TypeKind::Struct:
        {
            const PropertyFilter everything{};
            draw_property_rows({everything, "", ""}, type, value);
            break;
        }
        default:
            draw_scalar(name, type, value, meta);
            break;
    }
}

} // namespace

bool begin_property_table()
{
    if (!ImGui::BeginTable("##properties", 3, ImGuiTableFlags_SizingStretchProp))
    {
        return false;
    }
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 0.38f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.62f);
    ImGui::TableSetupColumn("reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    return true;
}

void end_property_table()
{
    ImGui::EndTable();
}

void property_row(const char* label, const char* tooltip)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (tooltip && ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("%s", tooltip);
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}

void draw_property_rows(const PropertyView& view, const TypeInfo& type, void* object, PropertyPredicate keep)
{
    const Vector<String> changed =
        view.defaults.empty() ? Vector<String>{} : changed_properties(type, object, view.defaults);

    const char* category = "";
    for (const Property& property : type.properties)
    {
        if (!Reflect::has_flag(property.flags, PropertyFlags::Edit) || (keep && !keep(property, object)))
        {
            continue;
        }
        const String label = property_label(property);
        const char*  next  = property.meta.category ? property.meta.category : "";
        if (!view.filter.shows_property(view.component, label, next))
        {
            continue;
        }
        if (std::strcmp(next, category) != 0)
        {
            category = next;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", category);
        }

        const bool disabled =
            Reflect::has_flag(property.flags, PropertyFlags::ReadOnly) || !is_enabled(type, property, object);
        ImGui::PushID(property.name);
        ImGui::BeginDisabled(disabled);
        draw_entry(label.c_str(), property.type(), property.get(object), property.meta);
        ImGui::EndDisabled();

        if (!disabled && std::find(changed.begin(), changed.end(), property.name) != changed.end())
        {
            ImGui::TableSetColumnIndex(2);
            if (ImExt::ResetButton("##reset", "Reset to default"))
            {
                reset_property(type, property.name, object, view.defaults);
            }
        }
        ImGui::PopID();
    }
}

} // namespace Ignis::InspectorUI
