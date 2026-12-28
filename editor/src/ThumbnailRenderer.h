#pragma once

#include <Ignis.h>
#include <Ignis/Rendering/Resources/RenderMesh.h>
#include <Ignis/Rendering/Core/FrameUniformAllocator.h>
#include <Ignis/Rendering/Resources/Material.h>
#include <Ignis/Math/Math.h>
#include <Ignis/Rendering/Pipeline/FrameData.h>

namespace Ignis
{
class EditorShaderCache;

struct ThumbnailRenderRequest
{
    const RenderMesh* mesh     = nullptr;
    const Material*   material = nullptr;
    // Overrides the material's own params; several assets can share one pipeline.
    GRIBufferPtr  params;
    GRITexture2D* output_rt     = nullptr;
    float         bounds_radius = 1.0f;
    Math::Vec3f   bounds_center = {};
};

class ThumbnailRenderer
{
public:
    void init(EditorShaderCache& shaders);
    void shutdown();

    bool has_pending() const;
    void enqueue(ThumbnailRenderRequest req);
    void flush();

    const RenderMesh* get_sphere_mesh() const
    {
        return m_sphere_mesh.get();
    }

    static SharedPtr<RenderMesh> make_sphere_mesh();

private:
    GRITexture2D* depth_buffer(uint32_t width, uint32_t height);

    UnorderedMap<uint64_t, GRITexture2DPtr> m_depth_buffers;

    FrameUniformAllocator          m_uniform_alloc;
    SharedPtr<RenderMesh>          m_sphere_mesh;
    Vector<ThumbnailRenderRequest> m_queue;
    GRIBufferPtr                   m_identity_instance_buf;
    GRIBufferPtr                   m_zero_visible_buf;
};

} // namespace Ignis
