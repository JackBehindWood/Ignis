#include "edpch.h"
#include "UI/Workspace/MaterialEditorWorkspace.h"
#include "UI/Panels/Assets/AssetBrowserPanel.h"
#include "UI/Panels/Assets/MaterialEditorPanel.h"
#include "UI/Panels/Assets/MaterialListPanel.h"
#include "UI/Panels/Assets/MaterialPreviewPanel.h"
#include "UI/Panels/Tools/ConsolePanel.h"

namespace Ignis
{

namespace
{

UniquePtr<LayoutNode> leaf(std::initializer_list<PanelId> panels, bool hide_tab_bar = false)
{
    auto node          = create_unique<LayoutNode>();
    node->panel_ids    = panels;
    node->hide_tab_bar = hide_tab_bar;
    return node;
}

UniquePtr<LayoutNode> split(SplitDir dir, float ratio, UniquePtr<LayoutNode> piece, UniquePtr<LayoutNode> rest)
{
    auto node       = create_unique<LayoutNode>();
    node->split_dir = dir;
    node->ratio     = ratio;
    node->child_a   = std::move(piece);
    node->child_b   = std::move(rest);
    return node;
}

} // namespace

MaterialEditorWorkspace::MaterialEditorWorkspace(SceneEditorWorkspace& menus)
    : m_menus(menus)
{
    m_def.id             = k_id;
    m_def.name           = "Material Editor";
    m_def.allowed_panels = {MaterialListPanel::k_info.id, MaterialPreviewPanel::k_info.id,
                            MaterialEditorPanel::k_info.id, ConsolePanel::k_info.id, AssetBrowserPanel::k_info.id};

    auto root = split(SplitDir::Left, 0.18f, leaf({MaterialListPanel::k_info.id}),
                      split(SplitDir::Right, 0.32f, leaf({MaterialEditorPanel::k_info.id}),
                            split(SplitDir::Down, 0.28f, leaf({ConsolePanel::k_info.id, AssetBrowserPanel::k_info.id}),
                                  leaf({MaterialPreviewPanel::k_info.id}, true))));
    m_def.default_layout = std::move(*root);
}

} // namespace Ignis
