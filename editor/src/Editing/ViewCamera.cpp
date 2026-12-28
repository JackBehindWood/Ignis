#include "edpch.h"
#include "Editing/ViewCamera.h"

namespace Ignis
{

ViewChoice choose_view(const Scene& scene, bool playing, bool ejected, const CameraData& editor_camera, float aspect)
{
    if (!playing || ejected)
    {
        return {editor_camera};
    }
    if (const Optional<CameraData> camera = scene.get_primary_camera_data(aspect))
    {
        return {*camera, true};
    }
    return {editor_camera, false, true};
}

} // namespace Ignis
