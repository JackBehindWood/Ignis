#include <Ignis.h>
#include "Commands/EditorMenus.h"
#include "Commands/EditorActions.h"

namespace Ignis
{

void register_editor_menus(MenuRegistry& menus)
{
    using namespace EditorActions;

    menus.add("MenuBar/File", "new", k_new_scene);
    menus.add("MenuBar/File", "project", k_load_project);
    menus.add("MenuBar/File", "project", k_save_project);
    menus.add("MenuBar/File", "scene", k_save_scene);
    menus.add("MenuBar/File", "scene", k_save_scene_as);
    menus.add("MenuBar/File", "scene", k_load_scene);
    menus.add("MenuBar/File", "exit", k_exit);

    menus.add("MenuBar/Edit", "history", k_undo);
    menus.add("MenuBar/Edit", "history", k_redo);

    menus.add("MenuBar/Scripts", "build", k_recompile);

    for (const char* menu : {"MenuBar/Create", "SceneTree/Create"})
    {
        menus.add(menu, "entity", k_create_empty);
        menus.add(menu, "entity", k_create_sky);
        menus.add(menu, "entity", k_create_camera);
        menus.add(menu, "light", k_create_directional_light);
        menus.add(menu, "light", k_create_point_light);
        menus.add(menu, "light", k_create_spot_light);
        menus.add(menu, "light", k_create_rect_light);
    }
    for (const char* menu : {"MenuBar/Create", "SceneTree/Primitive"})
    {
        menus.add(menu, "primitive", k_create_cube);
        menus.add(menu, "primitive", k_create_sphere);
        menus.add(menu, "primitive", k_create_plane);
        menus.add(menu, "primitive", k_create_pyramid);
    }
    menus.add_submenu("SceneTree/Create", "entity", "SceneTree/Primitive", "Create Primitive");
    menus.add("SceneTree/Entity", "edit", action_id("SceneTree.Destroy"));
    menus.add("SceneTree/Entity", "view", action_id("View.AlignToSelected"));
    menus.add("SceneTree/Entity", "view", action_id("Entity.AlignWithView"));
    menus.add("MenuBar/Edit", "entity", action_id("View.AlignToSelected"));
    menus.add("MenuBar/Edit", "entity", action_id("Entity.AlignWithView"));

    menus.add("Asset/Script", "build", k_recompile);

    menus.add("Asset/Context", "edit", action_id("AssetBrowser.Delete"));
    menus.add("Asset/Context", "clipboard", action_id("AssetBrowser.Copy"));
    menus.add("Asset/Context", "clipboard", action_id("AssetBrowser.Cut"));

    menus.add("MenuBar/View", "show", action_id("View.Icons"));
    menus.add("MenuBar/View", "play", action_id("Play.Eject"));
    menus.add("MenuBar/View", "shading", action_id("View.Shading.ForwardPlus"));
    menus.add("MenuBar/View", "shading", action_id("View.Shading.Deferred"));
    for (const char* name : {"View.MSAA.Off", "View.MSAA.2x", "View.MSAA.4x", "View.TemporalAA"})
    {
        menus.add("MenuBar/View", "antialiasing", action_id(name));
    }
    for (const char* name : k_debug_view_names)
    {
        menus.add("MenuBar/View", "debug", action_id(name));
        menus.add("Viewport/ViewMode", "debug", action_id(name));
    }

    menus.add("Viewport/Shading", "shading", action_id("View.Shading.ForwardPlus"));
    menus.add("Viewport/Shading", "shading", action_id("View.Shading.Deferred"));
    menus.add("Viewport/MSAA", "msaa", action_id("View.MSAA.Off"));
    menus.add("Viewport/MSAA", "msaa", action_id("View.MSAA.2x"));
    menus.add("Viewport/MSAA", "msaa", action_id("View.MSAA.4x"));
    menus.add("Viewport/Temporal", "temporal", action_id("View.TemporalAA"));

    for (const char* name : {"View.Camera.Top", "View.Camera.Bottom", "View.Camera.Front", "View.Camera.Back",
                             "View.Camera.Left", "View.Camera.Right"})
    {
        menus.add("Viewport/Camera", "look", action_id(name));
    }
    menus.add("Viewport/Camera", "play", action_id("Play.Eject"));
}

} // namespace Ignis
