#pragma once

#include "Ignis/Rendering/Lighting/ShadowPageLayout.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Lighting/Shadows.h"

namespace Ignis
{

// Which maps a view has this frame and which of their pages no longer hold. CPU only.
class VirtualShadowMaps
{
public:
    struct Frame
    {
        Vector<GPUVirtualMap> maps;    // k_vsm_slots
        Vector<uint32_t>      header;  // enabled, sun levels, pool across, pool down, then each shadow view's slot
        Vector<CullProxy>     changed; // spheres whose pages are redrawn
        bool                  all_dirty = false;
    };

    // `views` are the local lights' faces, each with its key and its index in the shadow view buffer.
    // `revision` folds everything besides casters and lights that a page's depth comes from.
    const Frame& update(const CameraData& camera, float shadow_distance, const Math::Vec3f* sun_direction,
                        const Vector<ShadowView>& views, const RenderScene& scene, uint64_t revision,
                        uint32_t pool_across, uint32_t pool_down, float pixel_size);

    const Frame& frame() const
    {
        return m_frame;
    }
    uint32_t sun_levels() const
    {
        return m_frame.header[1];
    }
    // What the passes are told, once casters that always change have been added.
    void set_frame(size_t changed, bool all_dirty)
    {
        m_changed_count = static_cast<uint32_t>(changed);
        m_all_dirty     = all_dirty;
    }
    uint32_t changed_count() const
    {
        return m_changed_count;
    }
    bool all_dirty() const
    {
        return m_all_dirty;
    }

private:
    struct Slot
    {
        uint64_t key        = 0; // of the light and face; 0 free
        uint64_t hash       = 0;
        uint32_t generation = 0;
    };

    void     place(uint32_t slot, GPUVirtualMap map, uint64_t hash);
    uint32_t local_slot(uint64_t key);

    Frame                    m_frame;
    Array<Slot, k_vsm_slots> m_slots{};
    uint64_t                 m_seen_version  = 0;
    uint64_t                 m_table_id      = 0;
    uint64_t                 m_revision      = 0;
    uint32_t                 m_changed_count = 0;
    bool                     m_all_dirty     = false;
};

} // namespace Ignis
