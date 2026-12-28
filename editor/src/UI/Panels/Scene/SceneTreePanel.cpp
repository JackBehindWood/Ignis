#include "edpch.h"
#include "SceneTreePanel.h"

#include "Workspace/SceneEditorContext.h"
#include "Actions/EditorActions.h"
#include "Commands/SceneCommands.h"
#include "UI/Menus/ActionMenu.h"
#include <Ignis/Scene/Scene.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>

namespace Ignis
{

namespace
{
constexpr ActionID k_destroy = action_id("SceneTree.Destroy");
} // namespace

SceneTreePanel::SceneTreePanel(SceneEditorContext& context)
    : m_context(context)
{
    m_context.actions.add(this, {.name          = "SceneTree.Destroy",
                                 .label         = "Destroy Entity",
                                 .scope         = ActionScope::SceneTree,
                                 .default_chord = {Key::Delete},
                                 .run =
                                     [this]
                                 {
                                     m_context.dispatcher.commit(create_unique<RemoveEntityCmd>(
                                         m_context.scene, m_context.selected_entity, &m_context.selected_entity));
                                 },
                                 .enabled = [this] { return m_context.selected_entity.is_valid(); }});
}

SceneTreePanel::~SceneTreePanel()
{
    m_context.actions.remove(this);
}

void SceneTreePanel::draw()
{
    const auto item = [this](ActionID id) { action_menu_item(m_context.actions, id); };

    SceneEditorContext* data  = &m_context;
    Scene&              scene = *data->scene;

    float counter_width    = ImGui::CalcTextSize("(9999)").x;
    float add_button_width = ImGui::GetContentRegionAvail().x - counter_width - ImGui::GetStyle().ItemSpacing.x;

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4.0f, 3.0f});
    if (ImGui::Button("Add Entity...", {add_button_width, 0.0f}))
    {
        ImGui::OpenPopup("AddEntityPopup");
    }
    ImGui::PopStyleVar();

    if (ImGui::BeginPopup("AddEntityPopup"))
    {
        item(EditorActions::k_create_empty);
        item(EditorActions::k_create_sky);
        if (ImGui::BeginMenu("Create Primitive"))
        {
            item(EditorActions::k_create_cube);
            item(EditorActions::k_create_sphere);
            item(EditorActions::k_create_plane);
            item(EditorActions::k_create_pyramid);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    float right_edge_counter = ImGui::GetWindowWidth() - counter_width - ImGui::GetStyle().WindowPadding.x;
    ImGui::SetCursorPosX(right_edge_counter);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("(%zu)", scene.registry().storage<entt::entity>().size());

    float clear_btn_width = ImGui::CalcTextSize("Clear").x + (ImGui::GetStyle().FramePadding.x * 2.0f);

    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - clear_btn_width - ImGui::GetStyle().ItemSpacing.x);
    ImGui::InputText("##Search", m_search_buffer, sizeof(m_search_buffer));

    ImGui::SameLine();
    if (ImGui::Button("Clear") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        m_search_buffer[0] = '\0';
    }

    ImGui::Separator();

    String search_query(m_search_buffer);
    bool   has_filter = !search_query.empty();

    for (Entity entity : scene.get_entities())
    {
        if (has_filter)
        {
            const char* name = "Entity";
            if (entity.has_component<NameComponent>())
            {
                name = entity.get_component<NameComponent>().name.c_str();
            }
            if (!str_icontains(name, search_query.c_str()))
            {
                continue;
            }
        }

        draw_entity_node(data, entity);
    }

    if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsWindowHovered())
    {
        data->selected_entity = Entity{};
    }

    m_context.shortcuts.set_active(ActionScope::SceneTree, ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows));

    if (ImGui::BeginPopupContextWindow("##SceneTreeCtx",
                                       ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        item(EditorActions::k_create_empty);
        item(EditorActions::k_create_sky);
        if (ImGui::BeginMenu("Create Primitive"))
        {
            item(EditorActions::k_create_cube);
            item(EditorActions::k_create_sphere);
            item(EditorActions::k_create_plane);
            item(EditorActions::k_create_pyramid);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }
}

void SceneTreePanel::draw_entity_node(SceneEditorContext* data, Entity& e)
{
    String label = "Entity##" + std::to_string(static_cast<uint32_t>(e));
    if (e.has_component<NameComponent>())
    {
        label = e.get_component<NameComponent>().name + "##" + std::to_string(static_cast<uint32_t>(e));
    }

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (data->selected_entity.is_valid() && data->selected_entity == e)
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    bool open = ImGui::TreeNodeEx(label.c_str(), flags);

    if (ImGui::IsItemClicked())
    {
        data->selected_entity = e;
    }

    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        if (e.has_component<TransformComponent>())
        {
            data->focus_request = e.get_component<TransformComponent>().position;
        }
    }

    if (ImGui::BeginPopupContextItem())
    {
        data->selected_entity = e;
        action_menu_item(data->actions, k_destroy);
        ImGui::EndPopup();
    }

    if (open)
    {
        ImGui::TreePop();
    }
}

} // namespace Ignis
