#pragma once

#include "UI/Panels/IWorkspaceData.h"
#include "Commands/CommandDispatcher.h"
#include <Ignis/Scene/Scene.h>
#include <Ignis/Scene/Entity.h>
#include "Viewport/EditorView.h"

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

struct SceneEditorData : IWorkspaceData
{
    Scene*                scene           = nullptr;
    EditorView*           viewport        = nullptr;
    Entity*               selected_entity = nullptr;
    SimulationState*      sim_state       = nullptr;
    GizmoMode*            gizmo           = nullptr;
    CommandDispatcher*    dispatcher      = nullptr;
    Optional<Path>        current_scene_path;
    Optional<Math::Vec3f> focus_request;
    MaterialTarget        material_editor_target;
};

} // namespace Ignis
