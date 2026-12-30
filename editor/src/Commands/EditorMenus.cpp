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
        menus.add(menu, "entity", k_create_fog);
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

    menus.add("MenuBar/View", "show", action_id("View.Grid"));
    menus.add("MenuBar/View", "show", action_id("View.Icons"));
    menus.add("MenuBar/View", "show", action_id("View.CleanView"));
    menus.add("MenuBar/View", "capture", action_id("View.Screenshot"));
    menus.add("MenuBar/View", "play", action_id("Play.Eject"));
    menus.add("MenuBar/View", "shading", action_id("View.Shading.ForwardPlus"));
    menus.add("MenuBar/View", "shading", action_id("View.Shading.Deferred"));
    menus.add("MenuBar/View", "shading", action_id("View.PostEffects"));
    menus.add("MenuBar/View", "shading", action_id("View.LockExposure"));
    menus.add("MenuBar/View", "screen effects", action_id("View.ScreenEffects"));
    for (const char* name : {"View.ScreenQuality.Low", "View.ScreenQuality.High", "View.ScreenQuality.Ultra"})
    {
        menus.add("MenuBar/View", "screen effects", action_id(name));
    }
    for (const char* name : {"View.ShadowQuality.Low", "View.ShadowQuality.High", "View.ShadowQuality.Ultra"})
    {
        menus.add("MenuBar/View", "shadows", action_id(name));
    }
    for (const char* name :
         {"View.VolumetricQuality.Low", "View.VolumetricQuality.High", "View.VolumetricQuality.Ultra"})
    {
        menus.add("MenuBar/View", "fog", action_id(name));
    }
    for (const char* name : {"View.MSAA.Off", "View.MSAA.2x", "View.MSAA.4x", "View.TemporalAA"})
    {
        menus.add("MenuBar/View", "antialiasing", action_id(name));
    }
    for (const char* name : {"View.Module.Shadow", "View.Module.Atmosphere", "View.Module.Bounce",
                             "View.Module.Resolve", "View.Module.Post"})
    {
        menus.add("MenuBar/Modules", "modules", action_id(name));
    }
    menus.add_submenu("MenuBar/View", "modules", "MenuBar/Modules", "Modules");
    for (const char* name : k_debug_view_names)
    {
        menus.add("MenuBar/View", "debug", action_id(name));
    }

    // In a Viewport menu the section's name is its heading.
    const auto view_modes = [&](const char* heading, uint32_t first, uint32_t last)
    {
        for (uint32_t i = first; i <= last; ++i)
        {
            menus.add("Viewport/ViewMode", heading, action_id(k_debug_view_names[i]));
        }
    };
    view_modes("", 0, 0);
    view_modes("Material", 1, 6);
    view_modes("Lighting", 7, 12);
    view_modes("Lights", 13, 14);
    view_modes("Temporal", 15, 16);
    view_modes("Post", 17, 18);
    view_modes("Screen space", 19, 25);
    view_modes("Shadows", 26, 27);
    view_modes("Atmosphere", 28, 29);

    for (const char* name : {"View.Camera.Top", "View.Camera.Bottom", "View.Camera.Front", "View.Camera.Back",
                             "View.Camera.Left", "View.Camera.Right"})
    {
        menus.add("Viewport/Camera", "Look from", action_id(name));
    }
    for (const char* name : {"View.Bookmark.Go1", "View.Bookmark.Go2", "View.Bookmark.Go3", "View.Bookmark.Go4"})
    {
        menus.add("Viewport/Camera", "Bookmarks", action_id(name));
    }
    for (const char* name :
         {"View.Bookmark.Save1", "View.Bookmark.Save2", "View.Bookmark.Save3", "View.Bookmark.Save4"})
    {
        menus.add("Viewport/SaveBookmark", "", action_id(name));
    }
    menus.add_submenu("Viewport/Camera", "Bookmarks", "Viewport/SaveBookmark", "Save here");
    menus.add("Viewport/Camera", "While playing", action_id("Play.Eject"));
}

} // namespace Ignis
