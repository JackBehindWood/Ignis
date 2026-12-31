#include "igpch.h"
#include "VolumeBaker.h"
#include "CaptureHash.h"

namespace Ignis
{

void VolumeBaker::bake(Scene& scene)
{
    m_extractor.prepare(scene);
    const SharedPtr<ProbeVolumes> baked = m_bake.bake(m_extractor.extract(scene, CameraData::identity()));
    if (baked)
    {
        baked->scene_hash = capture_hash(scene);
    }
    scene.set_probe_volumes(baked);
}

} // namespace Ignis
