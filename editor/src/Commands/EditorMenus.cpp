#include <Ignis.h>
#include "Commands/EditorMenus.h"
#include "Commands/EditorActions.h"
#include "Editing/EditorModules.h"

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
        menus.add(menu, "entity", k_create_probe);
        menus.add(menu, "entity", k_create_volume);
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
    menus.add("MenuBar/View", "capture", action_id("Scene.BakeProbes"));
    menus.add("MenuBar/View", "play", action_id("Play.Eject"));
    menus.add_submenu("MenuBar/View", "render", "MenuBar/Shading", "Shading", ImExt::Icon::Shading);
    menus.add("MenuBar/Shading", "path", action_id("View.Shading.ForwardPlus"));
    menus.add("MenuBar/Shading", "path", action_id("View.Shading.Deferred"));
    menus.add_submenu("MenuBar/View", "render", "MenuBar/AntiAliasing", "Anti-aliasing", ImExt::Icon::Edges);
    for (const char* name : {"View.MSAA.Off", "View.MSAA.2x", "View.MSAA.4x"})
    {
        menus.add("MenuBar/AntiAliasing", "msaa", action_id(name));
    }
    menus.add("MenuBar/AntiAliasing", "temporal", action_id("View.TemporalAA"));
    menus.add("MenuBar/AntiAliasing", "temporal", action_id("View.SMAA"));

    menus.add_submenu("MenuBar/View", "render", "MenuBar/Quality", "Quality", ImExt::Icon::Gauge);
    const auto quality = [&](const char* menu, const char* heading, ImExt::Icon icon, const char* low, const char* high,
                             const char* ultra)
    {
        menus.add_submenu("MenuBar/Quality", "parts", menu, heading, icon);
        menus.add(menu, "levels", action_id(low), "Low");
        menus.add(menu, "levels", action_id(high), "High");
        menus.add(menu, "levels", action_id(ultra), "Ultra");
    };
    quality("MenuBar/Quality/Shadows", "Shadows", ImExt::Icon::Shadow, "View.ShadowQuality.Low",
            "View.ShadowQuality.High", "View.ShadowQuality.Ultra");
    menus.add("MenuBar/Quality/Shadows", "maps", action_id("View.VirtualShadows"));
    quality("MenuBar/Quality/Fog", "Fog", ImExt::Icon::Fog, "View.VolumetricQuality.Low", "View.VolumetricQuality.High",
            "View.VolumetricQuality.Ultra");
    quality("MenuBar/Quality/Screen", "Screen effects", ImExt::Icon::Bounce, "View.ScreenQuality.Low",
            "View.ScreenQuality.High", "View.ScreenQuality.Ultra");

    menus.add_submenu("MenuBar/View", "render", "MenuBar/Modules", "Modules", ImExt::Icon::Modules);
    for (const EditorModule& module : k_editor_modules)
    {
        menus.add("MenuBar/Modules", "modules", action_id(module.action), nullptr, module.icon);
    }
    menus.add_submenu("MenuBar/View", "render", "MenuBar/Debug", "Debug view", ImExt::Icon::Magnifier);

    menus.add("MenuBar/View", "viewport", action_id("View.PostEffects"));
    menus.add("MenuBar/View", "viewport", action_id("View.ScreenEffects"));
    menus.add("MenuBar/View", "viewport", action_id("View.LockExposure"));
    menus.add("MenuBar/View", "settings", action_id("View.RenderSettings"), nullptr, ImExt::Icon::Sliders);

    // The viewport's button lists the views under headings; the menu bar has a submenu for each.
    menus.add("Viewport/ViewMode", "", action_id(k_debug_view_names[0]));
    menus.add("MenuBar/Debug", "lit", action_id(k_debug_view_names[0]));
    const auto view_modes =
        [&](const char* heading, const char* submenu, ImExt::Icon icon, uint32_t first, uint32_t last)
    {
        menus.add_submenu("MenuBar/Debug", "groups", submenu, heading, icon);
        for (uint32_t i = first; i <= last; ++i)
        {
            menus.add("Viewport/ViewMode", heading, action_id(k_debug_view_names[i]));
            menus.add(submenu, "views", action_id(k_debug_view_names[i]));
        }
    };
    view_modes("Material", "MenuBar/Debug/Material", ImExt::Icon::Shading, 1, 6);
    view_modes("Lighting", "MenuBar/Debug/Lighting", ImExt::Icon::Exposure, 7, 12);
    view_modes("Lights", "MenuBar/Debug/Lights", ImExt::Icon::Bloom, 13, 14);
    view_modes("Temporal", "MenuBar/Debug/Temporal", ImExt::Icon::Reload, 15, 16);
    view_modes("Post", "MenuBar/Debug/Post", ImExt::Icon::Grading, 17, 18);
    view_modes("Screen space", "MenuBar/Debug/Screen", ImExt::Icon::Bounce, 19, 25);
    view_modes("Shadows", "MenuBar/Debug/Shadows", ImExt::Icon::Shadow, 26, 27);
    view_modes("Atmosphere", "MenuBar/Debug/Atmosphere", ImExt::Icon::Sky, 28, 29);
    view_modes("Probes", "MenuBar/Debug/Probes", ImExt::Icon::Reflection, 30, 32);
    menus.add("Viewport/ViewMode", "Shadows", action_id(k_debug_view_names[33]));
    menus.add("MenuBar/Debug/Shadows", "views", action_id(k_debug_view_names[33]));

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
