#include "Assets/EditorAssetManager.h"
#include "edpch.h"
#include "Project/ScriptManager.h"
#include <Ignis/Core/Shell.h>
#include "AssetBrowserPanel.h"
#include "Commands/EditorActions.h"
#include "UI/ImExt/ActionMenu.h"
#include "Project/ProjectManager.h"
#include "Assets/Browser/AssetFileCommands.h"
#include "Assets/Browser/AssetDrag.h"
#include <Ignis/Core/Shell.h>
#include <Ignis/Core/KeyCodes.h>

#ifdef ENGINE_IMGUI
#include "UI/ImExt/ImExt.h"
#endif

namespace Ignis
{

void AssetBrowserPanel::draw_directory_tree()
{
#ifdef ENGINE_IMGUI
    if (m_model.assets_root().empty())
    {
        return;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.0f);

    String project_name  = ProjectManager::get().descriptor().name;
    bool   root_selected = (m_model.current_dir() == m_model.assets_root());

    ImGuiTreeNodeFlags root_flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (root_selected)
    {
        root_flags |= ImGuiTreeNodeFlags_Selected;
    }

    bool root_open = ImGui::TreeNodeEx(project_name.c_str(), root_flags);
    if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
    {
        if (target.peek())
        {
            target.draw_operation_feedback(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), 2.f);
            ImGui::SetTooltip("%s into \"%s\"", target.is_copy() ? "Copy" : "Move", project_name.c_str());
        }
        if (const auto* p = target.accept())
        {
            drop_into_dir(p, m_model.assets_root(), target.is_copy());
        }
    }
    if (tree_item_clicked())
    {
        m_model.navigate_to(m_model.assets_root());
    }

    if (root_open)
    {
        draw_directory_tree_node(m_model.assets_root());
        ImGui::TreePop();
    }

    ImGui::PopStyleVar();
#endif
}

void AssetBrowserPanel::draw_directory_tree_node(const Path& dir)
{
#ifdef ENGINE_IMGUI
    const Vector<TreeItem> items = list_directory(dir);

    for (const auto& item : items)
    {
        String name = item.path.filename().string();

        if (item.is_dir)
        {
            const bool is_current = (item.path == m_model.current_dir());
            const bool on_path    = is_on_path(item.path, m_model.current_dir(), m_model.assets_root());

            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (is_current)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }
            if (on_path)
            {
                ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
            }

            bool open = ImGui::TreeNodeEx(("     " + name + "###" + name).c_str(), flags);
            draw_tree_marker(AssetKind::Folder);
            {
                ImVec2 rmin = ImGui::GetItemRectMin();
                ImVec2 rmax = ImGui::GetItemRectMax();
                if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
                {
                    if (target.peek())
                    {
                        target.draw_operation_feedback(rmin, rmax, 2.f);
                        ImGui::SetTooltip("%s into \"%s\"", target.is_copy() ? "Copy" : "Move", name.c_str());
                    }
                    if (const auto* p = target.accept())
                    {
                        drop_into_dir(p, item.path, target.is_copy());
                    }
                }
            }
            draw_drag_source(item.path, AssetKind::Folder, name);
            if (tree_item_clicked())
            {
                m_model.navigate_to(item.path);
            }

            if (open)
            {
                draw_directory_tree_node(item.path);
                ImGui::TreePop();
            }
        }
        else
        {
            bool               is_sel = m_selection.contains(item.path);
            ImGuiTreeNodeFlags flags =
                ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (is_sel)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }

            ImGui::TreeNodeEx(("     " + name + "###" + name).c_str(), flags);
            draw_tree_marker(asset_kind_of(item.path, false));

            const AssetKind kind = asset_kind_of(item.path, false);
            draw_drag_source(item.path, kind, name);
            if (tree_item_clicked())
            {
                reveal(item.path);
            }
            const auto& open = m_context.kinds.of(kind).open;
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                m_recent.push(item.path);
                if (open)
                {
                    open(item.path);
                }
            }
            if (open && ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Open"))
                {
                    m_recent.push(item.path);
                    open(item.path);
                }
                ImGui::EndPopup();
            }
        }
    }
#endif
}

bool AssetBrowserPanel::tree_item_clicked()
{
#ifdef ENGINE_IMGUI
    const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
    // The arrow only opens and closes the node.
    const bool on_label = ImGui::GetMousePos().x >= ImGui::GetItemRectMin().x + ImGui::GetTreeNodeToLabelSpacing();
    return on_label && drag.x == 0.0f && drag.y == 0.0f && ImGui::IsItemHovered() &&
           ImGui::IsMouseReleased(ImGuiMouseButton_Left);
#else
    return false;
#endif
}

void AssetBrowserPanel::draw_tree_marker(AssetKind kind) const
{
#ifdef ENGINE_IMGUI
    const float  size = ImGui::GetTextLineHeight() - 2.0f;
    const ImVec2 min  = {ImGui::GetItemRectMin().x + ImGui::GetTreeNodeToLabelSpacing(), ImGui::GetItemRectMin().y};
    ImDrawList*  draw = ImGui::GetWindowDrawList();
    if (kind == AssetKind::Folder)
    {
        draw->AddRectFilled({min.x, min.y + 2.0f}, {min.x + size * 0.5f, min.y + 6.0f}, kind_colour(kind), 1.0f);
        draw->AddRectFilled({min.x, min.y + 4.0f}, {min.x + size, min.y + size}, kind_colour(kind), 2.0f);
    }
    else
    {
        draw->AddRectFilled({min.x + 2.0f, min.y + 2.0f}, {min.x + size - 2.0f, min.y + size}, kind_colour(kind), 2.0f);
    }
#endif
}

} // namespace Ignis
