#include "edpch.h"
#include "EditorLayer.h"
#include "Asset/EditorAssetManager.h"
#include "EditorSettingsManager.h"
#include "Project/ProjectManager.h"
#include "Scripting/ScriptManager.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include <Ignis/Core/FileDialog.h>
#include <Ignis/Scene/SceneRegistry.h>
#include <Ignis/Scene/SceneSerializer.h>
#include "Commands/SceneCommands.h"
#include "Workspace/SceneEditorContext.h"

#ifdef ENGINE_IMGUI
#include <Ignis/UI/ImGuiLayer.h>
#include "UI/SceneEditor/SceneEditorWorkspace.h"
#include "UI/Panels/Scene/SceneTreePanel.h"
#include "UI/Panels/Diagnostics/ConsolePanel.h"
#include "UI/Panels/Scene/ViewportPanel.h"
#include "UI/Panels/Inspector/PropertyPanel.h"
#include "UI/Panels/AssetBrowser/AssetBrowserPanel.h"
#include "UI/Panels/Lighting/IBLStudioPanel.h"
#include "UI/Panels/Diagnostics/ShaderCachePanel.h"
#include "UI/Panels/Diagnostics/GpuTimingsPanel.h"
#include "UI/Panels/Materials/MaterialEditorPanel.h"
#endif

namespace Ignis
{

namespace
{
constexpr InputMapping s_global_editor_mappings[] = {
    {EditorActions::k_undo, {Key::Z, Modifier::Super}},
    {EditorActions::k_redo, {Key::Y, Modifier::Super}},
    {EditorActions::k_reload_assets, {Key::F5}},
    {EditorActions::k_new_scene, {Key::N, Modifier::Super}},
    {EditorActions::k_save_scene, {Key::S, Modifier::Super}},
    {EditorActions::k_save_project, {Key::S, Modifier::Super | Modifier::Shift}},
    {EditorActions::k_load_scene, {Key::O, Modifier::Super}},
    {EditorActions::k_load_project, {Key::O, Modifier::Super | Modifier::Shift}}};
}

EditorLayer::EditorLayer()
    : Layer("EditorLayer"),
      m_global_editor_ctx("GlobalEditor", s_global_editor_mappings, std::size(s_global_editor_mappings), 100)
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

    m_scene_ready = true;

#ifdef ENGINE_IMGUI
    // TODO: this should probably be done per workspace!
    m_panel_registry.add<SceneTreePanel>();
    m_panel_registry.add<ViewportPanel>();
    m_panel_registry.add<ConsolePanel>();
    m_panel_registry.add<PropertyPanel>();
    m_panel_registry.add<AssetBrowserPanel>();
    m_panel_registry.add<MaterialEditorPanel>();
    m_panel_registry.add<IBLStudioPanel>();
    m_panel_registry.add<ShaderCachePanel>();
    m_panel_registry.add<GpuTimingsPanel>();

    m_workspace_manager.register_workspace(
        create_unique<SceneEditorWorkspace>(m_active_scene, m_viewport, m_panel_registry, m_dispatcher));

    m_workspace_manager.activate(1);

    ImGuiLayer::register_drawable(&m_workspace_manager);

    InputSystem::register_context(&m_global_editor_ctx);
    EditorInputManager::init();
#endif
}

void EditorLayer::detach()
{
#ifdef ENGINE_IMGUI
    ImGuiLayer::unregister_drawable(&m_workspace_manager);
    InputSystem::unregister_context(&m_global_editor_ctx);
    EditorInputManager::shutdown();
#endif
}

void EditorLayer::update(Timestep ts)
{
    InputSystem::begin_frame();

    EditorAssetManager::get().update(2.0f);

    if (!m_scene_ready)
    {
        return;
    }

#ifdef ENGINE_IMGUI
    using namespace EditorActions;
    if (InputSystem::was_action_started(k_undo))
    {
        m_dispatcher.undo();
    }
    if (InputSystem::was_action_started(k_redo))
    {
        m_dispatcher.redo();
    }
    if (InputSystem::was_action_started(k_reload_assets))
    {
        IG_INFO("Reloading assets...");
        Renderer::get_resource_cache().clear();
        Renderer::clear_pipeline_cache();
        EditorAssetManager::get().reload_all();
        EditorResourceCache::get().reload();
    }

    auto* ws_data = static_cast<SceneEditorData*>(m_workspace_manager.active_data());
    if (ws_data)
    {
        sync_play_mode(*ws_data);
    }
    const bool playing = static_cast<bool>(m_play_scene);
    ScriptManager::get().update(!playing, ts);

    if (!playing && InputSystem::was_action_started(k_new_scene))
    {
        m_dispatcher.enqueue(create_unique<NewSceneCmd>(&m_active_scene, &m_dispatcher));
    }
    if (!playing && InputSystem::was_action_started(k_load_scene))
    {
        FileDialogOptions opts;
        auto&             pm = ProjectManager::get();
        if (pm.is_open())
        {
            opts.initial_dir = pm.descriptor().root / pm.descriptor().asset_source_dir;
        }
        if (auto path = FileDialog::open(FileDialogMode::OpenScene, opts))
        {
            Application::get().reset_frame_time();
            if (ws_data)
            {
                ws_data->current_scene_path = *path;
            }
            m_dispatcher.enqueue(create_unique<LoadSceneCmd>(&m_active_scene, *path, &m_dispatcher));
        }
    }
    if (InputSystem::was_action_started(k_save_scene))
    {
        if (ws_data && ws_data->current_scene_path)
        {
            m_dispatcher.enqueue(create_unique<SaveSceneCmd>(&m_active_scene, *ws_data->current_scene_path));
        }
        else
        {
            FileDialogOptions opts;
            auto&             pm = ProjectManager::get();
            if (pm.is_open())
            {
                opts.initial_dir = pm.descriptor().root / pm.descriptor().asset_source_dir;
            }
            if (auto path = FileDialog::save_scene(opts))
            {
                Application::get().reset_frame_time();
                if (ws_data)
                {
                    ws_data->current_scene_path = *path;
                }
                m_dispatcher.enqueue(create_unique<SaveSceneCmd>(&m_active_scene, *path));
            }
        }
    }
    if (!playing && InputSystem::was_action_started(k_load_project))
    {
        FileDialogOptions opts;
        auto&             pm = ProjectManager::get();
        if (pm.is_open())
        {
            opts.initial_dir = pm.descriptor().root.parent_path();
        }
        if (auto path = FileDialog::open(FileDialogMode::OpenProject, opts))
        {
            Application::get().reset_frame_time();
            m_dispatcher.enqueue(create_unique<LoadProjectCmd>(*path, &m_dispatcher));
        }
    }
    if (InputSystem::was_action_started(k_save_project))
    {
        m_dispatcher.enqueue(create_unique<SaveProjectCmd>());
    }
#endif

#ifdef ENGINE_IMGUI
    Scene& scene = m_play_scene ? *m_play_scene : m_active_scene;
    if (ws_data && *ws_data->sim_state == SimulationState::Playing)
    {
        scene.update(ts);
    }

    m_workspace_manager.update(ts);
#else
    Scene& scene = m_active_scene;
#endif

    if (const auto skies = scene.registry().view<SkyComponent>(); !skies.empty())
    {
        EditorAssetManager::get().set_scene_environment(skies.get<SkyComponent>(skies.front()).environment);
    }

    m_viewport.extractor.prepare(scene);
}

#ifdef ENGINE_IMGUI
void EditorLayer::sync_play_mode(SceneEditorData& data)
{
    const bool wanted = *data.sim_state != SimulationState::Stopped;
    if (wanted == static_cast<bool>(m_play_scene))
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
            *data.sim_state = SimulationState::Stopped;
            return;
        }
    }

    Entity&    selected = *data.selected_entity;
    const UUID id       = selected.is_valid() ? selected.get_component<IDComponent>().id : UUID{};
    if (wanted)
    {
        m_play_scene = SceneSerializer::clone(m_active_scene);
        m_play_scene->start_scripts();
    }
    else
    {
        m_play_scene->stop_scripts();
    }
    data.scene = wanted ? m_play_scene.get() : &m_active_scene;
    selected   = id != UUID{} ? data.scene->find_entity(id) : Entity{};
    m_dispatcher.set_recording(!wanted);
    if (!wanted)
    {
        m_play_scene.reset();
    }
}
#endif

void EditorLayer::render()
{
    if (EditorResourceCache::get().has_pending_render())
    {
        EditorResourceCache::get().flush_render_thumbnails();
    }

    if (!m_scene_ready)
    {
        return;
    }

    Entity selected;
#ifdef ENGINE_IMGUI
    if (auto* data = static_cast<SceneEditorData*>(m_workspace_manager.active_data()))
    {
        selected = data->selected_entity->is_valid() ? *data->selected_entity : Entity{};
    }
#endif
    auto&                  cache = EditorResourceCache::get();
    const OverlayMaterials materials{cache.get_material(EditorMaterial::Grid).get(),
                                     cache.get_material(EditorMaterial::SelectionOutline).get()};

    Renderer::begin_frame(Application::get().get_window().get_viewport());
    render_editor_view(m_scene_renderer, m_overlay, m_viewport, m_play_scene ? *m_play_scene : m_active_scene, selected,
                       materials, m_builder);
    m_builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();
}

void EditorLayer::event(Event& event)
{
    InputSystem::on_event(event);
    EventDispatcher dispatcher(event);
    dispatcher.dispatch<WindowResizeEvent>(IG_BIND_EVENT_FN(EditorLayer::window_resized));
}

bool EditorLayer::window_resized(WindowResizeEvent&)
{
    return false;
}

} // namespace Ignis
