#include "edpch.h"
#include "UI/Panels/Editing/ScriptSection.h"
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

void accept_script_drop(ScriptComponent& component)
{
    auto target = ImExt::DragDrop::Target<AssetDragPayload>();
    if (!target)
    {
        return;
    }
    const auto* hover      = target.peek();
    const bool  compatible = hover && is_script_drop(*hover);
    target.draw_compat_feedback(compatible, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    const auto* dropped = target.accept();
    if (!dropped || !compatible)
    {
        return;
    }
    const String name = script_name(*dropped);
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
    if (GRITexture2D* texture = EditorResourceCache::get().get_type_icon(AssetKind::Script))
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

void draw_script_rows(const PropertyView& view, const TypeInfo& type, void* object)
{
    if (begin_property_table())
    {
        draw_property_rows(view, type, object);
        end_property_table();
    }
}

// Without a running instance the values are edited through a temporary one and written back.
void draw_saved_script(const PropertyView& view, const TypeInfo& type, ScriptComponent& component)
{
    const auto temporary = type.script->create();
    void*      object    = type.script->object(*temporary);
    load_values(type, object, component.saved_properties);

    const String before = save_values(type, object);
    draw_script_rows(view, type, object);
    merge_values(type, object, before, component.saved_properties);
}

} // namespace

void draw_script(const PropertyFilter& filter, ScriptComponent& component, bool locked)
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
    else
    {
        const PropertyView view{filter, "Script", default_values(*script)};
        if (component.instance)
        {
            draw_script_rows(view, *script, script->script->object(*component.instance));
        }
        else
        {
            draw_saved_script(view, *script, component);
        }
    }
}

} // namespace Ignis::InspectorUI
