#pragma once

#include <Ignis/Input/InputTypes.h>

namespace Ignis
{

struct SceneEditorContext;

namespace EditorActions
{
constexpr ActionID        k_undo                     = action_id("Edit.Undo");
constexpr ActionID        k_redo                     = action_id("Edit.Redo");
constexpr ActionID        k_new_scene                = action_id("Scene.New");
constexpr ActionID        k_load_scene               = action_id("Scene.Load");
constexpr ActionID        k_save_scene               = action_id("Scene.Save");
constexpr ActionID        k_save_scene_as            = action_id("Scene.SaveAs");
constexpr ActionID        k_load_project             = action_id("Project.Load");
constexpr ActionID        k_save_project             = action_id("Project.Save");
constexpr ActionID        k_exit                     = action_id("Editor.Exit");
constexpr ActionID        k_reload_assets            = action_id("Assets.Reload");
constexpr ActionID        k_recompile                = action_id("Scripts.Recompile");
constexpr ActionID        k_create_empty             = action_id("Create.Empty");
constexpr ActionID        k_create_sky               = action_id("Create.Sky");
inline constexpr ActionID k_create_fog               = action_id("Create.Fog");
inline constexpr ActionID k_create_probe             = action_id("Create.ReflectionProbe");
inline constexpr ActionID k_create_volume            = action_id("Create.IrradianceVolume");
constexpr ActionID        k_create_directional_light = action_id("Create.DirectionalLight");
constexpr ActionID        k_create_point_light       = action_id("Create.PointLight");
constexpr ActionID        k_create_spot_light        = action_id("Create.SpotLight");
constexpr ActionID        k_create_rect_light        = action_id("Create.RectLight");
constexpr ActionID        k_create_camera            = action_id("Create.Camera");
constexpr ActionID        k_create_cube              = action_id("Create.Cube");
constexpr ActionID        k_create_sphere            = action_id("Create.Sphere");
constexpr ActionID        k_create_plane             = action_id("Create.Plane");
constexpr ActionID        k_create_pyramid           = action_id("Create.Pyramid");
} // namespace EditorActions

// Debug views, in the order of SceneView::debug_mode.
inline constexpr const char* k_debug_view_names[] = {"View.Debug.None",
                                                     "View.Debug.Albedo",
                                                     "View.Debug.Normals",
                                                     "View.Debug.Roughness",
                                                     "View.Debug.Metallic",
                                                     "View.Debug.Occlusion",
                                                     "View.Debug.Emissive",
                                                     "View.Debug.DirectDiffuse",
                                                     "View.Debug.DirectSpecular",
                                                     "View.Debug.IndirectDiffuse",
                                                     "View.Debug.IndirectSpecular",
                                                     "View.Debug.ShadowCascades",
                                                     "View.Debug.LightingOnly",
                                                     "View.Debug.LightCount",
                                                     "View.Debug.LightClusters",
                                                     "View.Debug.Velocity",
                                                     "View.Debug.HistoryRejection",
                                                     "View.Debug.BloomOnly",
                                                     "View.Debug.Luminance",
                                                     "View.Debug.ScreenOcclusion",
                                                     "View.Debug.BentNormal",
                                                     "View.Debug.BounceLight",
                                                     "View.Debug.Reflections",
                                                     "View.Debug.ReflectionConfidence",
                                                     "View.Debug.HistoryLength",
                                                     "View.Debug.NormalsRoughness",
                                                     "View.Debug.ShadowVisibility",
                                                     "View.Debug.ShadowAtlas",
                                                     "View.Debug.AerialPerspective",
                                                     "View.Debug.Fog",
                                                     "View.Debug.ProbeReflections",
                                                     "View.Debug.RayScene",
                                                     "View.Debug.VolumeProbes",
                                                     "View.Debug.ShadowPages"};

// The global and viewport actions of the scene editor. The context must outlive its registry.
void register_editor_actions(SceneEditorContext& context);

} // namespace Ignis
