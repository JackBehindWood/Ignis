#include "edpch.h"
#include "Ignis/Settings/EngineSettingsManager.h"
#include "EditorLayer.h"
#include "Assets/EditorAssetManager.h"
#include "Project/EditorSettingsManager.h"
#include "Project/ProjectManager.h"
#include "Project/ScriptManager.h"
#include "Editing/Screenshot.h"
#include <chrono>
#include <format>
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Commands/EditorActions.h"
#include "Commands/EditorAssetKinds.h"
#include "Commands/EditorMenus.h"
#include <Ignis/Core/SlowFrameLog.h>
#include <Ignis/Core/Input.h>
#include <Ignis/Events/KeyEvent.h>
#include <Ignis/Scene/SceneRegistry.h>
#include <Ignis/Scene/CaptureHash.h>
#include <Ignis/Scene/ProbeBakeFile.h>
#include <Ignis/Scene/SceneSerializer.h>
#include "Commands/SceneCommands.h"
#include "Editing/SceneEditorContext.h"

#ifdef ENGINE_IMGUI
#include <Ignis/UI/ImGuiLayer.h>
#include "UI/Panels/Tools/ProjectSettingsPanel.h"
#include "UI/Panels/Tools/RenderSettingsPanel.h"
#include <Ignis/Scene/SceneSerializer.h>
#include "UI/Workspace/SceneEditorWorkspace.h"
#include "UI/Panels/Editing/SceneTreePanel.h"
#include "UI/Panels/Tools/ConsolePanel.h"
#include "UI/Panels/Editing/ViewportPanel.h"
#include "UI/Panels/Editing/PropertyPanel.h"
#include "UI/Panels/Assets/AssetBrowserPanel.h"
#include "UI/Panels/Assets/IBLStudioPanel.h"
#include "UI/Panels/Tools/CommandPalettePanel.h"
#include "UI/Panels/Tools/ShortcutsPanel.h"
#include "UI/Panels/Tools/ShaderCachePanel.h"
#include "UI/Panels/Tools/GpuTimingsPanel.h"
#include "UI/Panels/Assets/MaterialEditorPanel.h"
#include "UI/Panels/Assets/MaterialListPanel.h"
#include "UI/Panels/Assets/MaterialPreviewPanel.h"
#include "UI/Workspace/MaterialEditorWorkspace.h"
#endif

namespace Ignis
{

EditorLayer::EditorLayer()
    : Layer("EditorLayer")
{
}

void EditorLayer::attach()
{
    IG_ASSERT(ProjectManager::get().is_open(), "EditorLayer requires an open project before attach");

    Reflect::register_all_scene_components();

    GRIViewport*   viewport = Application::get().get_window().get_viewport();
    const uint32_t init_w   = viewport ? viewport->get_width() : 1280u;
    const uint32_t init_h   = viewport ? viewport->get_height() : 720u;
    m_viewport.view.resize(init_w, init_h);

    register_editor_actions(m_context);
    m_actions.set_keymap_file(EditorSettingsManager::keymap_path());
    register_editor_menus(m_menus);
    register_editor_asset_kinds(m_context, m_kinds);
    m_scene_ready = true;

    const ProjectDescriptor& project = ProjectManager::get().descriptor();
    m_context.bookmarks.load(project.root / ".ignis" / "camera_bookmarks.yaml");
    if (!project.startup_scene.empty())
    {
        // The path is kept only when the load worked: Save would otherwise overwrite a broken file.
        const Path scene = project.root / project.startup_scene;
        if (SceneSerializer{}.deserialize(*m_context.scene, scene))
        {
            m_context.current_scene_path = scene;
        }
        else
        {
            IG_ERROR("EditorLayer: failed to load startup scene '{}'", scene.string());
        }
    }

#ifdef ENGINE_IMGUI
    // TODO: this should probably be done per workspace!
    m_panel_registry.add<SceneTreePanel>(m_context);
    m_panel_registry.add<ViewportPanel>(m_context);
    m_panel_registry.add<ConsolePanel>();
    m_panel_registry.add<PropertyPanel>(m_context);
    m_panel_registry.add<AssetBrowserPanel>(m_context);
    m_panel_registry.add<MaterialEditorPanel>(m_context);
    m_panel_registry.add<IBLStudioPanel>(m_context);
    m_panel_registry.add<ShaderCachePanel>();
    m_panel_registry.add<GpuTimingsPanel>(m_context);
    m_panel_registry.add<ShortcutsPanel>(m_context);
    m_panel_registry.add<CommandPalettePanel>(m_context);
    m_panel_registry.add<ProjectSettingsPanel>();
    m_panel_registry.add<RenderSettingsPanel>(m_context);
    m_panel_registry.add<MaterialListPanel>(m_context);
    m_panel_registry.add<MaterialPreviewPanel>(m_context);

    auto scene_editor = create_unique<SceneEditorWorkspace>(m_context, m_panel_registry);
    auto materials    = create_unique<MaterialEditorWorkspace>(*scene_editor);
    m_workspace_manager.register_workspace(std::move(scene_editor));
    m_workspace_manager.register_workspace(std::move(materials));

    m_workspace_manager.activate(1);

    ImGuiLayer::register_drawable(&m_workspace_manager);
#endif
}

void EditorLayer::detach()
{
#ifdef ENGINE_IMGUI
    ImGuiLayer::unregister_drawable(&m_workspace_manager);
#endif
}

void EditorLayer::update(Timestep ts)
{
    InputSystem::begin_frame();

    // Before anything is recorded: a change drops the materials recorded commands point at.
    const RenderSettings& rendering = EngineSettingsManager::get().settings().rendering;
    Renderer::set_msaa_samples(rendering.msaa_samples);
    Renderer::set_shading_path(rendering.shading_path);
    Renderer::set_disabled_modules(rendering.disabled_modules);
    m_viewport.view.temporal_aa        = rendering.temporal_aa;
    m_viewport.view.smaa               = rendering.smaa;
    m_viewport.view.sharpness          = rendering.sharpness;
    m_viewport.view.screen_quality     = rendering.screen_quality;
    m_viewport.view.shadow_quality     = rendering.shadow_quality;
    m_viewport.view.virtual_shadows    = rendering.virtual_shadows;
    m_viewport.view.volumetric_quality = rendering.volumetric_quality;
    m_viewport.view.dither             = true;
    m_viewport.view.auto_exposure      = true;
    m_viewport.view.delta_time         = ts;

    EditorAssetManager::get().update(2.0f);
    SlowFrameLog::get().mark("assets");

    if (!m_scene_ready)
    {
        return;
    }

    m_shortcuts.dispatch();
    m_dispatcher.flush();
    SlowFrameLog::get().mark("commands");
#ifdef ENGINE_IMGUI
    sync_play_mode();
    ScriptManager::get().update(!m_play.playing(), ts);
    SlowFrameLog::get().mark("scripts and play");
    Scene& scene = m_play.scene();
    if (m_context.sim_state == SimulationState::Playing)
    {
        scene.update(ts);
    }

    m_workspace_manager.update(ts);
    SlowFrameLog::get().mark("panel update");
#else
    Scene& scene = m_active_scene;
#endif

    if (const auto skies = scene.registry().view<SkyComponent>(); !skies.empty())
    {
        if (const SkyComponent& sky = skies.get<SkyComponent>(skies.front()); sky.type == SkyType::HDRI)
        {
            EditorAssetManager::get().set_scene_environment(sky.environment, sky.sun_from_sky);
        }
    }

    SlowFrameLog::get().mark("scene update");
    m_viewport.extractor.prepare(scene);
    SlowFrameLog::get().mark("extract");
}

#ifdef ENGINE_IMGUI
void EditorLayer::sync_play_mode()
{
    const bool wanted = m_context.sim_state != SimulationState::Stopped;
    if (wanted == m_play.playing())
    {
        return;
    }

    if (wanted)
    {
        // Play stays pressed while the scripts compile; the clone is made once they are in.
        const PlayGate gate = ScriptManager::get().prepare_play();
        if (gate == PlayGate::Building)
        {
            return;
        }
        if (gate == PlayGate::Failed)
        {
            IG_ERROR("Cannot play: {}", ScriptManager::get().status());
            m_context.sim_state = SimulationState::Stopped;
            return;
        }
        warn_stale_bakes(m_play.scene());
        m_play.start(m_context.selected_entity);
    }
    else
    {
        m_play.stop(m_context.selected_entity);
        m_context.ejected = false;
    }
    m_context.scene = &m_play.scene();
    m_dispatcher.set_recording(!wanted);
}
#endif

// Said as play starts, as play shows whatever was baked last.
void EditorLayer::warn_stale_bakes(Scene& scene)
{
    const size_t probes  = scene.registry().view<ReflectionProbeComponent>().size();
    const size_t volumes = scene.registry().view<IrradianceVolumeComponent>().size();
    if (probes == 0 && volumes == 0)
    {
        return;
    }
    const uint64_t now = capture_hash(scene);
    size_t         old = 0;
    if (const auto& baked = scene.probe_cubes())
    {
        old = std::count_if(baked->captures.begin(), baked->captures.end(),
                            [now](const ProbeCapture& capture) { return capture.scene_hash != now; });
    }
    const size_t baked_probes = scene.probe_cubes() ? scene.probe_cubes()->captures.size() : 0;
    const size_t unbaked      = probes > baked_probes ? probes - baked_probes : 0;
    if (old > 0 || unbaked > 0)
    {
        IG_WARN("Reflection probes: {} out of date, {} not baked. Run View > Bake Lighting.", old, unbaked);
    }
    bool live = false;
    for (auto [e, volume] : scene.registry().view<IrradianceVolumeComponent>().each())
    {
        live |= volume.live;
    }
    if (volumes > 0 && (!live || !scene.probe_volumes()) &&
        (!scene.probe_volumes() || scene.probe_volumes()->scene_hash != now))
    {
        IG_WARN("Irradiance volumes are {}. Run View > Bake Lighting.",
                scene.probe_volumes() ? "out of date" : "not baked");
    }
}

void EditorLayer::bake_probes()
{
    bool edited = false;
#ifdef ENGINE_IMGUI
    // After an edit, once the mouse lets go: not while a gizmo or slider is dragged.
    edited = !m_play.playing() && m_dispatcher.revision() != m_baked_revision && !ImGui::IsAnyItemActive() &&
             !ImGui::IsMouseDown(ImGuiMouseButton_Left);
#endif
    const bool all     = m_context.bake_probes_requested;
    const bool volumes = m_context.bake_volumes_requested;
    if (!all && !edited && !volumes)
    {
        return;
    }
    m_context.bake_probes_requested  = false;
    m_context.bake_volumes_requested = false;

    Scene& scene = m_play.scene();
    // It takes longer than a probe, so after edits only where there is no bake at all.
    const bool missing =
        edited && !scene.probe_volumes() && !scene.registry().view<IrradianceVolumeComponent>().empty();
    const bool relight = volumes || missing;
    // First, as the captures are lit by it.
    if (relight)
    {
        m_volume_baker.bake(scene);
    }
    bool baked = all || relight;
    if (baked)
    {
        m_probe_capture.bake(scene);
    }
    else
    {
        baked = m_probe_capture.bake_changed(scene);
    }
    if (edited)
    {
        m_baked_revision = m_dispatcher.revision();
    }
    if (scene.probe_cubes() || scene.probe_volumes())
    {
        m_context.probe_scene_hash = capture_hash(scene);
    }
    if (!baked)
    {
        return;
    }
    if (m_context.current_scene_path && !m_play.playing())
    {
        save_probe_bake(scene, *m_context.current_scene_path);
    }
    m_viewport.view.reset_history();
}

void EditorLayer::render()
{
    if (EditorResourceCache::get().has_pending_render())
    {
        EditorResourceCache::get().flush_render_thumbnails();
        SlowFrameLog::get().mark("thumbnails");
    }

    if (!m_scene_ready)
    {
        return;
    }

    const Entity           selected = m_context.selected_entity.is_valid() ? m_context.selected_entity : Entity{};
    auto&                  cache    = EditorResourceCache::get();
    const OverlayMaterials materials{cache.get_material(EditorMaterial::Grid).get(),
                                     cache.get_material(EditorMaterial::SelectionOutline).get()};

    // The capture draws frames of its own, so it goes before this one begins.
    bake_probes();
    SlowFrameLog::get().mark("lighting bake");

    // A screenshot takes this frame without its overlays.
    const bool capture   = m_context.screenshot_requested;
    m_viewport.show_grid = m_context.show_grid;
    m_viewport.clean     = m_context.clean_view || capture;

    Renderer::begin_frame(Application::get().get_window().get_viewport());
    SlowFrameLog::get().mark("wait for GPU");
#ifdef ENGINE_IMGUI
    // A hidden viewport is not drawn, unless a screenshot wants it.
    if (capture || m_panels.is_visible(ViewportPanel::k_info.id))
#endif
    {
        render_editor_view(m_scene_renderer, m_overlay, m_viewport, m_play.scene(), selected, materials, m_builder);
        SlowFrameLog::get().mark("scene record");
        m_builder.execute(RenderSystem::get_command_list());
        SlowFrameLog::get().mark("scene execute");
    }
#ifdef ENGINE_IMGUI
    m_workspace_manager.render();
    SlowFrameLog::get().mark("UI");
#endif
    Renderer::end_frame();
    SlowFrameLog::get().mark("submit");

    if (capture)
    {
        m_context.screenshot_requested = false;
        save_screenshot();
        SlowFrameLog::get().mark("screenshot");
    }
}

void EditorLayer::save_screenshot()
{
    GRITexture2D* output = m_viewport.view.get_output();
    if (!output || !ProjectManager::get().is_open())
    {
        return;
    }
    Vector<uint8_t> pixels;
    RenderSystem::get_gri()->read_texture_sync(output, 0, 0, pixels);

    const auto   now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const String stem =
        m_context.current_scene_path ? m_context.current_scene_path->stem().string() : String("untitled");
    const Path file =
        ProjectManager::get().descriptor().root / "screenshots" / std::format("{}_{:%Y%m%d_%H%M%S}.png", stem, now);
    if (write_png_bgra(file, pixels, output->get_width(), output->get_height()))
    {
        IG_INFO("Screenshot saved to {}", file.string());
    }
    else
    {
        IG_ERROR("Screenshot could not be written to {}", file.string());
    }
}

void EditorLayer::event(Event& event)
{
    InputSystem::on_event(event);
    EventDispatcher dispatcher(event);
    dispatcher.dispatch<KeyPressedEvent>(
        [this](KeyPressedEvent& pressed)
        {
            const auto down = [](KeyCode left, KeyCode right, Modifier mod)
            { return Input::is_key_pressed(left) || Input::is_key_pressed(right) ? mod : Modifier::None; };
            const Modifier mods = down(Key::LeftShift, Key::RightShift, Modifier::Shift) |
                                  down(Key::LeftControl, Key::RightControl, Modifier::Ctrl) |
                                  down(Key::LeftAlt, Key::RightAlt, Modifier::Alt) |
                                  down(Key::LeftSuper, Key::RightSuper, Modifier::Super);
            m_shortcuts.key_pressed({pressed.get_key_code(), mods}, pressed.get_repeat_count() > 0);
            return false;
        });
    dispatcher.dispatch<WindowResizeEvent>(IG_BIND_EVENT_FN(EditorLayer::window_resized));
}

bool EditorLayer::window_resized(WindowResizeEvent&)
{
    return false;
}

} // namespace Ignis
