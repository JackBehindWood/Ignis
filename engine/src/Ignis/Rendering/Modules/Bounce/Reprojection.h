#pragma once

#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Pipeline/ViewState.h"

namespace Ignis
{

// Takes a position relative to the camera to where it was last frame, as Reprojection.hlsl reads it.
struct ReprojectionConstants
{
    Math::Mat4f reprojection;
    Math::Vec4f previous_depth_plane;
};

inline ReprojectionConstants make_reprojection(const ViewState& state, const CameraData& camera)
{
    const Math::Vec3f eye         = camera.position;
    Math::Mat4f       from_camera = Math::Mat4f::identity();
    from_camera.m[12]             = eye.x;
    from_camera.m[13]             = eye.y;
    from_camera.m[14]             = eye.z;

    ReprojectionConstants out{state.previous_view_projection * from_camera, state.previous_depth_plane};
    const Math::Vec4f&    plane = state.previous_depth_plane;
    out.previous_depth_plane.w += plane.x * eye.x + plane.y * eye.y + plane.z * eye.z;
    return out;
}

} // namespace Ignis
