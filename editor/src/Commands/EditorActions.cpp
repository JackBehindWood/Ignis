#include <Ignis.h>
#include "Editing/EditorModules.h"
#include "UI/Panels/Tools/RenderSettingsPanel.h"
#include "Commands/CreateSkyCmd.h"
#include "Commands/EditorActions.h"
#include "Commands/AlignWithView.h"

#include "Assets/EditorAssetManager.h"
#include "Commands/SceneCommands.h"
#include "Assets/EditorPrimitives.h"
#include "Assets/EditorResourceCache.h"
#include "Project/ProjectManager.h"
#include "Project/ScriptManager.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Core/FileDialog.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Settings/EngineSettingsManager.h>

namespace Ignis
{

namespace
{

Optional<Path> ask_scene_path(bool save)
{
    FileDialogOptions opts;
    ProjectManager&   pm = ProjectManager::get();
    if (pm.is_open())
    {
        opts.initial_dir = pm.descriptor().root / pm.descriptor().asset_source_dir;
    }
    auto path = save ? FileDialog::save_scene(opts) : FileDialog::open(FileDialogMode::OpenScene, opts);
    if (path)
    {
        Application::get().reset_frame_time();
    }
    return path;
}

void save_scene(SceneEditorContext& context, bool ask)
{
    if (ask || !context.current_scene_path)
    {
        const Optional<Path> path = ask_scene_path(true);
        if (!path)
        {
            return;
        }
        context.current_scene_path = *path;
    }
    context.dispatcher.enqueue(create_unique<SaveSceneCmd>(context.scene, *context.current_scene_path));
}

void load_project(SceneEditorContext& context)
{
    FileDialogOptions opts;
    ProjectManager&   pm = ProjectManager::get();
    if (pm.is_open())
    {
        opts.initial_dir = pm.descriptor().root.parent_path();
    }
    if (auto path = FileDialog::open(FileDialogMode::OpenProject, opts))
    {
        Application::get().reset_frame_time();
        context.dispatcher.enqueue(create_unique<LoadProjectCmd>(*path, context));
    }
}

void create(SceneEditorContext& context, const char* name, Function<void(Entity)> setup)
{
    context.dispatcher.commit(
        create_unique<CreateEntityCmd>(context.scene, name, &context.selected_entity, std::move(setup)));
}

Function<void(Entity)> primitive(PrimShape shape)
{
    return [shape](Entity entity)
    {
        entity.add_component<MeshRendererComponent>().mesh_id =
            AssetID{EditorPrimitives::prim_mesh_key(static_cast<int>(shape))};
        entity.add_component<MaterialComponent>();
    };
}

} // namespace

void register_editor_actions(SceneEditorContext& context)
{
    using namespace EditorActions;
    ActionRegistry&     actions = context.actions;
    SceneEditorContext* c       = &context;

    const auto stopped = [c] { return c->sim_state == SimulationState::Stopped; };
    const auto add     = [&](Action action) { actions.add(c, std::move(action)); };

    add({.name          = "Scene.New",
         .label         = "New Scene",
         .default_chord = {Key::N, Modifier::Super},
         .run           = [c] { c->dispatcher.enqueue(create_unique<NewSceneCmd>(*c)); },
         .enabled       = stopped});
    add({.name          = "Scene.Load",
         .label         = "Load Scene",
         .default_chord = {Key::O, Modifier::Super},
         .run =
             [c]
         {
             if (const Optional<Path> path = ask_scene_path(false))
             {
                 c->current_scene_path = *path;
                 c->dispatcher.enqueue(create_unique<LoadSceneCmd>(c->scene, *path, &c->dispatcher));
             }
         },
         .enabled = stopped});
    add({.name          = "Scene.Save",
         .label         = "Save Scene",
         .default_chord = {Key::S, Modifier::Super},
         .run           = [c] { save_scene(*c, false); },
         .enabled       = stopped});
    add({.name    = "Scene.SaveAs",
         .label   = "Save Scene As...",
         .run     = [c] { save_scene(*c, true); },
         .enabled = stopped});
    add({.name          = "Project.Load",
         .label         = "Load Project...",
         .default_chord = {Key::O, Modifier::Super | Modifier::Shift},
         .run           = [c] { load_project(*c); },
         .enabled       = stopped});
    add({.name          = "Project.Save",
         .label         = "Save Project",
         .default_chord = {Key::S, Modifier::Super | Modifier::Shift},
         .run           = [c] { c->dispatcher.enqueue(create_unique<SaveProjectCmd>()); },
         .enabled       = [stopped] { return stopped() && ProjectManager::get().is_open(); }});
    add({.name = "Editor.Exit", .label = "Exit", .run = [] { Application::get().close(); }});

    add({.name          = "Edit.Undo",
         .label         = "Undo",
         .default_chord = {Key::Z, Modifier::Super},
         .run           = [c] { c->dispatcher.undo(); },
         .enabled       = [c] { return c->dispatcher.can_undo(); },
         .repeat        = true});
    add({.name          = "Edit.Redo",
         .label         = "Redo",
         .default_chord = {Key::Y, Modifier::Super},
         .run           = [c] { c->dispatcher.redo(); },
         .enabled       = [c] { return c->dispatcher.can_redo(); },
         .repeat        = true});

    add({.name          = "Assets.Reload",
         .label         = "Reload Assets",
         .default_chord = {Key::F5},
         .run           = []
         {
             IG_INFO("Reloading assets...");
             Renderer::get_resource_cache().clear();
             Renderer::clear_pipeline_cache();
             EditorAssetManager::get().reload_all();
             EditorResourceCache::get().reload();
         }});
    add({.name          = "Play.Eject",
         .label         = "Eject from Camera",
         .default_chord = {Key::F8},
         .run           = [c] { c->ejected = !c->ejected; },
         .enabled       = [stopped] { return !stopped(); },
         .checked       = [c] { return c->ejected; }});
    add({.name    = "View.Icons",
         .label   = "Show Icons",
         .run     = [c] { c->show_icons = !c->show_icons; },
         .checked = [c] { return c->show_icons; }});
    add({.name    = "View.Grid",
         .label   = "Show Grid",
         .run     = [c] { c->show_grid = !c->show_grid; },
         .checked = [c] { return c->show_grid; }});
    add({.name          = "View.CleanView",
         .label         = "Clean View",
         .default_chord = {Key::G, Modifier::Shift},
         .run           = [c] { c->clean_view = !c->clean_view; },
         .checked       = [c] { return c->clean_view; }});
    add({.name          = "View.Screenshot",
         .label         = "Save Viewport Screenshot",
         .default_chord = {Key::P, Modifier::Shift},
         .run           = [c] { c->screenshot_requested = true; },
         .enabled       = [] { return ProjectManager::get().is_open(); }});

    add({.name  = "Scene.BakeProbes",
         .label = "Bake Lighting",
         .run =
             [c]
         {
             c->bake_probes_requested  = true;
             c->bake_volumes_requested = true;
         },
         .enabled =
             [c]
         {
             return !c->scene->registry().view<ReflectionProbeComponent>().empty() ||
                    !c->scene->registry().view<IrradianceVolumeComponent>().empty();
         }});

    static constexpr const char* k_recall_names[] = {"View.Bookmark.Go1", "View.Bookmark.Go2", "View.Bookmark.Go3",
                                                     "View.Bookmark.Go4"};
    static constexpr const char* k_save_names[] = {"View.Bookmark.Save1", "View.Bookmark.Save2", "View.Bookmark.Save3",
                                                   "View.Bookmark.Save4"};
    static constexpr const char* k_recall_labels[] = {"Bookmark 1", "Bookmark 2", "Bookmark 3", "Bookmark 4"};
    static constexpr const char* k_save_labels[]   = {"Save bookmark 1", "Save bookmark 2", "Save bookmark 3",
                                                      "Save bookmark 4"};
    static constexpr KeyCode     k_slot_keys[]     = {Key::D1, Key::D2, Key::D3, Key::D4};
    for (uint32_t i = 0; i < k_camera_bookmarks; ++i)
    {
        add({.name          = k_recall_names[i],
             .label         = k_recall_labels[i],
             .scope         = ActionScope::Viewport,
             .default_chord = {k_slot_keys[i]},
             .run           = [c, i] { c->view_request = c->bookmarks.get(c->scene_key(), i); },
             .enabled = [c, i] { return !c->viewport.game_view && c->bookmarks.get(c->scene_key(), i).has_value(); }});
        add({.name          = k_save_names[i],
             .label         = k_save_labels[i],
             .scope         = ActionScope::Viewport,
             .default_chord = {k_slot_keys[i], Modifier::Shift},
             .run           = [c, i] { c->bookmark_request = i; },
             .enabled       = [c] { return !c->viewport.game_view; }});
    }

    add({.name    = "Scripts.Recompile",
         .label   = "Recompile Scripts",
         .run     = [] { ScriptManager::get().rebuild(); },
         .enabled = [] { return !ScriptManager::get().is_building(); }});

    add({.name = "Create.Empty", .label = "Empty Entity", .run = [c] { create(*c, "Entity", {}); }});
    add({.name  = "Create.Sky",
         .label = "Sky",
         .run   = [c] { c->dispatcher.commit(create_unique<CreateSkyCmd>(c->scene, &c->selected_entity)); }});
    add({.name  = "Create.Fog",
         .label = "Fog",
         .run   = [c] { create(*c, "Fog", [](Entity entity) { entity.add_component<FogComponent>(); }); }});
    add({.name  = "Create.ReflectionProbe",
         .label = "Reflection Probe",
         .run   = [c]
         {
             create(*c, "Reflection Probe",
                    [](Entity entity)
                    {
                        entity.add_component<ReflectionProbeComponent>();
                        entity.get_component<TransformComponent>().scale = {4.0f, 3.0f, 4.0f}; // a room
                    });
         }});
    add({.name  = "Create.IrradianceVolume",
         .label = "Irradiance Volume",
         .run   = [c]
         {
             create(*c, "Irradiance Volume",
                    [](Entity entity)
                    {
                        entity.add_component<IrradianceVolumeComponent>();
                        entity.get_component<TransformComponent>().scale = {4.0f, 3.0f, 4.0f}; // a room
                    });
         }});
    const auto create_light = [&](const char* name, const char* label, auto component)
    {
        add({.name  = name,
             .label = label,
             .run   = [c, label]
             {
                 create(*c, label, [](Entity entity) { entity.add_component<typename decltype(component)::type>(); });
             }});
    };
    create_light("Create.DirectionalLight", "Directional Light", std::type_identity<DirectionalLightComponent>{});
    create_light("Create.PointLight", "Point Light", std::type_identity<PointLightComponent>{});
    create_light("Create.SpotLight", "Spot Light", std::type_identity<SpotLightComponent>{});
    create_light("Create.RectLight", "Area Light", std::type_identity<RectLightComponent>{});
    add({.name  = "Create.Camera",
         .label = "Camera",
         .run   = [c] { create(*c, "Camera", [](Entity entity) { entity.add_component<CameraComponent>(); }); }});
    add({.name    = "Entity.AlignWithView",
         .label   = "Move to View",
         .run     = [c] { align_with_view(*c->scene, c->selected_entity, c->viewport.camera, c->dispatcher); },
         .enabled = [c] { return c->selected_entity.is_valid() && !c->viewport.game_view; }});
    add({.name  = "View.AlignToSelected",
         .label = "Align View to Selected",
         .run   = [c] { c->view_request = view_of(c->selected_entity); },
         .enabled =
             [c]
         {
             return c->selected_entity.is_valid() && c->selected_entity.has_component<TransformComponent>() &&
                    !c->viewport.game_view;
         }});
    add({.name = "Create.Cube", .label = "Cube", .run = [c] { create(*c, "Cube", primitive(PrimShape::Cube)); }});
    add({.name  = "Create.Sphere",
         .label = "Sphere",
         .run   = [c] { create(*c, "Sphere", primitive(PrimShape::Sphere)); }});
    add({.name = "Create.Plane", .label = "Plane", .run = [c] { create(*c, "Plane", primitive(PrimShape::Quad)); }});
    add({.name  = "Create.Pyramid",
         .label = "Pyramid",
         .run   = [c] { create(*c, "Pyramid", primitive(PrimShape::Pyramid)); }});

    const auto gizmo = [&](const char* name, const char* label, KeyCode key, GizmoMode mode)
    {
        add({.name          = name,
             .label         = label,
             .scope         = ActionScope::Viewport,
             .default_chord = {key, Modifier::Shift},
             .run           = [c, mode] { c->gizmo = mode; },
             .checked       = [c, mode] { return c->gizmo == mode; }});
    };
    gizmo("Viewport.GizmoTranslate", "Translate", Key::T, GizmoMode::Translate);
    gizmo("Viewport.GizmoRotate", "Rotate", Key::R, GizmoMode::Rotate);
    gizmo("Viewport.GizmoScale", "Scale", Key::S, GizmoMode::Scale);

    static constexpr const char* k_debug_labels[] = {"Lit",
                                                     "Albedo",
                                                     "Normals",
                                                     "Roughness",
                                                     "Metallic",
                                                     "Occlusion",
                                                     "Emissive",
                                                     "Direct diffuse",
                                                     "Direct specular",
                                                     "Indirect diffuse",
                                                     "Indirect specular",
                                                     "Shadow cascades",
                                                     "Lighting only",
                                                     "Light count",
                                                     "Light clusters",
                                                     "Velocity",
                                                     "History rejection",
                                                     "Bloom only",
                                                     "Luminance",
                                                     "Occlusion traced",
                                                     "Bent normal",
                                                     "Bounce light",
                                                     "Reflections",
                                                     "Reflection confidence",
                                                     "History length",
                                                     "Normals and roughness",
                                                     "Shadow visibility",
                                                     "Shadow atlas",
                                                     "Aerial perspective",
                                                     "Fog",
                                                     "Probe reflections",
                                                     "Ray scene",
                                                     "Volume probes",
                                                     "Virtual shadow pages"};
    static_assert(std::size(k_debug_labels) == std::size(k_debug_view_names));
    add({.name  = "View.RenderSettings",
         .label = "Render Settings...",
         .run   = [c] { c->panels.open(RenderSettingsPanel::k_info.id); }});
    add({.name    = "View.PostEffects",
         .label   = "Post effects",
         .run     = [c] { c->viewport.view.post_effects = !c->viewport.view.post_effects; },
         .checked = [c] { return c->viewport.view.post_effects; }});
    add({.name    = "View.ScreenEffects",
         .label   = "Screen effects",
         .run     = [c] { c->viewport.view.screen_effects = !c->viewport.view.screen_effects; },
         .checked = [c] { return c->viewport.view.screen_effects; }});
    add({.name    = "View.LockExposure",
         .label   = "Lock exposure",
         .run     = [c] { c->viewport.view.lock_exposure = !c->viewport.view.lock_exposure; },
         .checked = [c] { return c->viewport.view.lock_exposure; }});

    for (uint32_t i = 0; i < std::size(k_debug_labels); ++i)
    {
        add({.name  = k_debug_view_names[i],
             .label = k_debug_labels[i],
             .run   = [c, i] { c->viewport.view.debug_mode = i; },
             // A view of a module that is off would show the plain image.
             .enabled =
                 [i]
             {
                 const ModuleRegistry& modules = Renderer::get_modules();
                 const RenderModuleId  owner   = modules.debug_view_owner(i);
                 return !owner.is_valid() || modules.is_enabled(owner);
             },
             .checked = [c, i] { return c->viewport.view.debug_mode == i; }});
    }

    // Stored in the engine settings, which the editor layer applies before the next frame.
    for (const EditorModule& module : k_editor_modules)
    {
        add({.name    = module.action,
             .label   = module.label,
             .run     = [&module] { toggle_module(module); },
             .checked = [&module] { return !is_module_off(module); }});
    }

    // The engine setting; the editor layer applies it before the next frame.
    const auto shading = [&](const char* name, const char* label, ShadingPath path)
    {
        add({.name  = name,
             .label = label,
             .run =
                 [path]
             {
                 EngineSettings settings         = EngineSettingsManager::get().settings();
                 settings.rendering.shading_path = path;
                 EngineSettingsManager::get().apply(settings);
             },
             .checked = [path] { return EngineSettingsManager::get().settings().rendering.shading_path == path; }});
    };
    shading("View.Shading.ForwardPlus", "Forward+", ShadingPath::ForwardPlus);
    shading("View.Shading.Deferred", "Deferred", ShadingPath::Deferred);

    const auto quality = [&](const char* name, const char* label, ScreenQuality level)
    {
        add({.name  = name,
             .label = label,
             .run =
                 [level]
             {
                 EngineSettings settings           = EngineSettingsManager::get().settings();
                 settings.rendering.screen_quality = level;
                 EngineSettingsManager::get().apply(settings);
             },
             .checked = [level] { return EngineSettingsManager::get().settings().rendering.screen_quality == level; }});
    };
    quality("View.ScreenQuality.Low", "Screen effects: low", ScreenQuality::Low);
    quality("View.ScreenQuality.High", "Screen effects: high", ScreenQuality::High);
    quality("View.ScreenQuality.Ultra", "Screen effects: ultra", ScreenQuality::Ultra);

    const auto shadows = [&](const char* name, const char* label, ShadowQuality level)
    {
        add({.name  = name,
             .label = label,
             .run =
                 [level]
             {
                 EngineSettings settings           = EngineSettingsManager::get().settings();
                 settings.rendering.shadow_quality = level;
                 EngineSettingsManager::get().apply(settings);
             },
             .checked = [level] { return EngineSettingsManager::get().settings().rendering.shadow_quality == level; }});
    };
    const auto volumes = [&](const char* name, const char* label, VolumetricQuality level)
    {
        add({.name  = name,
             .label = label,
             .run =
                 [level]
             {
                 EngineSettings settings               = EngineSettingsManager::get().settings();
                 settings.rendering.volumetric_quality = level;
                 EngineSettingsManager::get().apply(settings);
             },
             .checked = [level]
             { return EngineSettingsManager::get().settings().rendering.volumetric_quality == level; }});
    };
    volumes("View.VolumetricQuality.Low", "Fog: low", VolumetricQuality::Low);
    volumes("View.VolumetricQuality.High", "Fog: high", VolumetricQuality::High);
    volumes("View.VolumetricQuality.Ultra", "Fog: ultra", VolumetricQuality::Ultra);
    add({.name  = "View.VirtualShadows",
         .label = "Virtual shadow maps",
         .run =
             []
         {
             EngineSettings settings            = EngineSettingsManager::get().settings();
             settings.rendering.virtual_shadows = !settings.rendering.virtual_shadows;
             EngineSettingsManager::get().apply(settings);
         },
         .checked = [] { return EngineSettingsManager::get().settings().rendering.virtual_shadows; }});
    shadows("View.ShadowQuality.Low", "Shadows: low", ShadowQuality::Low);
    shadows("View.ShadowQuality.High", "Shadows: high", ShadowQuality::High);
    shadows("View.ShadowQuality.Ultra", "Shadows: ultra", ShadowQuality::Ultra);

    const auto msaa = [&](const char* name, const char* label, uint32_t samples)
    {
        add({.name  = name,
             .label = label,
             .run =
                 [samples]
             {
                 EngineSettings settings         = EngineSettingsManager::get().settings();
                 settings.rendering.msaa_samples = samples;
                 EngineSettingsManager::get().apply(settings);
             },
             .enabled = []
             { return EngineSettingsManager::get().settings().rendering.shading_path != ShadingPath::Deferred; },
             // What is drawn: deferred shows off, and the chosen level returns with Forward+.
             .checked =
                 [samples]
             {
                 const RenderSettings& rendering = EngineSettingsManager::get().settings().rendering;
                 return (rendering.shading_path == ShadingPath::Deferred ? 1u : rendering.msaa_samples) == samples;
             }});
    };
    msaa("View.MSAA.Off", "MSAA off", 1);
    msaa("View.MSAA.2x", "MSAA 2x", 2);
    msaa("View.MSAA.4x", "MSAA 4x", 4);
    add({.name  = "View.TemporalAA",
         .label = "Temporal anti-aliasing",
         .run =
             []
         {
             EngineSettings settings        = EngineSettingsManager::get().settings();
             settings.rendering.temporal_aa = !settings.rendering.temporal_aa;
             EngineSettingsManager::get().apply(settings);
         },
         .checked = [] { return EngineSettingsManager::get().settings().rendering.temporal_aa; }});
    add({.name  = "View.SMAA",
         .label = "SMAA",
         .run =
             []
         {
             EngineSettings settings = EngineSettingsManager::get().settings();
             settings.rendering.smaa = !settings.rendering.smaa;
             EngineSettingsManager::get().apply(settings);
         },
         .checked = [] { return EngineSettingsManager::get().settings().rendering.smaa; }});

    // Turns the editor camera where it stands. The faces are CameraSnap's.
    const auto look = [&](const char* name, const char* label, int32_t face)
    {
        add({.name    = name,
             .label   = label,
             .run     = [c, face] { c->snap_request = face; },
             .enabled = [c] { return !c->viewport.game_view; }});
    };
    look("View.Camera.Top", "Top", 2);
    look("View.Camera.Bottom", "Bottom", 3);
    look("View.Camera.Front", "Front", 4);
    look("View.Camera.Back", "Back", 5);
    look("View.Camera.Left", "Left", 1);
    look("View.Camera.Right", "Right", 0);
}

} // namespace Ignis
