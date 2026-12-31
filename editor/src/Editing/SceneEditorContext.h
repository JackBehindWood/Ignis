#pragma once

#include "Commands/AlignWithView.h"
#include "Commands/ShortcutRouter.h"
#include "Assets/AssetKindRegistry.h"
#include "Commands/CommandDispatcher.h"
#include "Commands/MenuRegistry.h"
#include "Editing/CameraBookmarks.h"
#include "Editing/EditorView.h"
#include "Editing/PanelStates.h"
#include <Ignis/Scene/Scene.h>
#include <Ignis/Scene/Entity.h>

namespace Ignis
{

// What the Material Editor shows: an entity's material, or a .mat asset on its own.
struct MaterialTarget
{
    UUID    entity = UUID(UUID::s_invalid);
    AssetID asset;
};

enum class SimulationState : uint8_t
{
    Stopped,
    Playing,
    Paused
};
enum class GizmoMode : uint8_t
{
    Translate,
    Rotate,
    Scale
};

// What the scene editor's panels, menus and commands work on.
struct SceneEditorContext
{
    Scene*             scene; // the edit scene, or the play copy
    EditorView&        viewport;
    CommandDispatcher& dispatcher;
    PanelStates&       panels;
    ActionRegistry&    actions;
    ShortcutRouter&    shortcuts;
    MenuRegistry&      menus;
    AssetKindRegistry& kinds;

    Entity                selected_entity{};
    SimulationState       sim_state  = SimulationState::Stopped;
    bool                  ejected    = false; // during play, back to the editor camera and tools
    GizmoMode             gizmo      = GizmoMode::Translate;
    bool                  show_icons = true;
    Optional<Path>        current_scene_path{};
    Optional<Math::Vec3f> focus_request{};
    Optional<ViewPose>    view_request{}; // the editor camera moves here
    Optional<int32_t>     snap_request{}; // a CameraSnap face for the editor camera
    MaterialTarget        material_editor_target{};
    bool                  show_grid             = true;
    bool                  clean_view            = false; // hides every overlay; the choices below it return with it off
    bool                  screenshot_requested  = false;
    bool                  bake_probes_requested = false;  // done between frames
    bool                  bake_volumes_requested = false; // likewise
    uint64_t              probe_scene_hash       = 0;     // of the scene now, to compare with each bake's
    CameraBookmarks       bookmarks{};
    Optional<uint32_t>    bookmark_request{}; // the slot the editor camera is saved to

    // What bookmarks are kept under: the scene file, or a name for an unsaved scene.
    String scene_key() const
    {
        return current_scene_path ? current_scene_path->filename().string() : String("untitled");
    }
    bool icons_visible() const
    {
        return show_icons && !clean_view;
    }
};

} // namespace Ignis
