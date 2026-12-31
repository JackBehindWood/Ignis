#include "igpch.h"
#include "MetalGRI.h"
#include "MetalContext.h"
#include "MetalDevice.h"
#include "MetalResource.h"

namespace Ignis
{

namespace
{
// A kernel of our own rather than HLSL ray queries: Apple advises the intersector, which they do not cross-compile to.
// Ray and Hit are GRIRay and GRIRayHit.
constexpr const char* k_trace_source = R"msl(
#include <metal_stdlib>
using namespace metal;
using namespace metal::raytracing;

struct Ray { packed_float3 origin; float t_min; packed_float3 direction; float t_max; };
struct Hit { float t; uint instance; uint primitive; uint front_face; float2 barycentric; float2 padding; };

kernel void trace(device const Ray* rays [[buffer(0)]], device Hit* hits [[buffer(1)]],
                  instance_acceleration_structure scene [[buffer(2)]], uint i [[thread_position_in_grid]])
{
    intersector<triangle_data, instancing> query;
    query.assume_geometry_type(geometry_type::triangle);
    query.force_opacity(forced_opacity::opaque);
    const ray r(float3(rays[i].origin), float3(rays[i].direction), rays[i].t_min, rays[i].t_max);
    const auto found = query.intersect(r, scene, 0xff);
    Hit hit = {-1.0, 0, 0, 0, float2(0.0), float2(0.0)};
    if (found.type == intersection_type::triangle)
    {
        hit.t           = found.distance;
        hit.instance    = found.user_instance_id;
        hit.primitive   = found.primitive_id;
        hit.front_face  = found.triangle_front_facing ? 1 : 0;
        hit.barycentric = found.triangle_barycentric_coord;
    }
    hits[i] = hit;
}
)msl";

class MetalAccelerationStructure : public GRIAccelerationStructure
{
public:
    explicit MetalAccelerationStructure(MTL::AccelerationStructure* structure)
        : m_structure(structure)
    {
    }
    ~MetalAccelerationStructure() override
    {
        m_structure->release();
    }

    MTL::AccelerationStructure*         m_structure;
    Vector<GRIAccelerationStructurePtr> m_meshes; // of a scene: kept alive, and made resident when traced
};

// Without waiting the structure is still right for any work committed later: the queue keeps commit order, and the
// command buffer holds what it reads.
SharedPtr<MetalAccelerationStructure> build(MetalDevice& device, MTL::AccelerationStructureDescriptor* descriptor,
                                            bool wait)
{
    MTL::Device*                          gpu       = device.get_device();
    const MTL::AccelerationStructureSizes sizes     = gpu->accelerationStructureSizes(descriptor);
    MTL::AccelerationStructure*           structure = gpu->newAccelerationStructure(sizes.accelerationStructureSize);
    MTL::Buffer* scratch = gpu->newBuffer(sizes.buildScratchBufferSize, MTL::ResourceStorageModePrivate);
    IG_CORE_ASSERT(structure && scratch, "MetalGRI: failed to allocate an acceleration structure");

    MTL::CommandBuffer*                       commands = device.graphics_queue().get_queue()->commandBuffer();
    MTL::AccelerationStructureCommandEncoder* encoder  = commands->accelerationStructureCommandEncoder();
    encoder->buildAccelerationStructure(structure, descriptor, scratch, 0);
    encoder->endEncoding();
    commands->commit();
    if (wait)
    {
        commands->waitUntilCompleted();
    }
    scratch->release();
    return create_shared<MetalAccelerationStructure>(structure);
}
} // namespace

GRIAccelerationStructurePtr MetalGRI::create_mesh_acceleration_structure(const GRIMeshGeometry& geometry)
{
    if (!m_device->get_device()->supportsRaytracing() || geometry.index_count < 3)
    {
        return nullptr;
    }
    MTL_AUTORELEASE_POOL;
    MetalBuffer* vertices = resource_cast<GRIBuffer>(geometry.vertex_buffer);
    MetalBuffer* indices  = resource_cast<GRIBuffer>(geometry.index_buffer);

    auto* triangles = MTL::AccelerationStructureTriangleGeometryDescriptor::descriptor();
    triangles->setVertexBuffer(vertices->get_buffer());
    triangles->setVertexBufferOffset(static_cast<NS::UInteger>(geometry.base_vertex) * geometry.vertex_stride);
    triangles->setVertexStride(geometry.vertex_stride);
    triangles->setIndexBuffer(indices->get_buffer());
    triangles->setIndexBufferOffset(static_cast<NS::UInteger>(geometry.first_index) * sizeof(uint32_t));
    triangles->setIndexType(MTL::IndexTypeUInt32);
    triangles->setTriangleCount(geometry.index_count / 3);

    const NS::Object* list[]     = {triangles};
    auto*             descriptor = MTL::PrimitiveAccelerationStructureDescriptor::descriptor();
    descriptor->setGeometryDescriptors(NS::Array::array(list, 1));
    return build(*m_device, descriptor, true);
}

GRIAccelerationStructurePtr MetalGRI::create_ray_scene(const Vector<GRIRayInstance>& instances)
{
    if (!m_device->get_device()->supportsRaytracing() || instances.empty())
    {
        return nullptr;
    }
    MTL_AUTORELEASE_POOL;
    Vector<GRIAccelerationStructurePtr>                        meshes;
    Vector<const NS::Object*>                                  structures;
    UnorderedMap<GRIAccelerationStructure*, uint32_t>          slots;
    Vector<MTL::AccelerationStructureUserIDInstanceDescriptor> placed;
    for (const GRIRayInstance& instance : instances)
    {
        const auto [slot, added] = slots.try_emplace(instance.mesh.get(), static_cast<uint32_t>(meshes.size()));
        if (added)
        {
            meshes.push_back(instance.mesh);
            structures.push_back(static_cast<MetalAccelerationStructure*>(instance.mesh.get())->m_structure);
        }
        MTL::AccelerationStructureUserIDInstanceDescriptor out = {};
        for (int32_t column = 0; column < 4; ++column)
        {
            const Math::Vec4f c                      = instance.world.col(column);
            out.transformationMatrix.columns[column] = MTL::PackedFloat3(c.x, c.y, c.z);
        }
        // Winding is judged in the mesh's space, where Metal's default already calls counter clockwise the front.
        out.options                    = MTL::AccelerationStructureInstanceOptionNone;
        out.mask                       = 0xff;
        out.accelerationStructureIndex = slot->second;
        out.userID                     = instance.id;
        placed.push_back(out);
    }

    MTL::Buffer* buffer     = m_device->get_device()->newBuffer(placed.data(), placed.size() * sizeof(placed[0]),
                                                                MTL::ResourceStorageModeShared);
    auto*        descriptor = MTL::InstanceAccelerationStructureDescriptor::descriptor();
    descriptor->setInstanceDescriptorBuffer(buffer);
    descriptor->setInstanceDescriptorType(MTL::AccelerationStructureInstanceDescriptorTypeUserID);
    descriptor->setInstanceDescriptorStride(sizeof(placed[0]));
    descriptor->setInstanceCount(placed.size());
    descriptor->setInstancedAccelerationStructures(NS::Array::array(structures.data(), structures.size()));

    const SharedPtr<MetalAccelerationStructure> scene = build(*m_device, descriptor, false);
    buffer->release();
    scene->m_meshes = std::move(meshes);
    return scene;
}

void MetalCommandContext::trace_rays(GRIAccelerationStructure* scene, GRIBuffer* rays, GRIBuffer* hits, uint32_t count)
{
    IG_CORE_ASSERT(scene && rays && hits, "trace_rays: null argument");
    if (!m_trace_pipeline)
    {
        MTL_AUTORELEASE_POOL;
        NS::Error*           error   = nullptr;
        MTL::CompileOptions* options = MTL::CompileOptions::alloc()->init();
        options->setLanguageVersion(MTL::LanguageVersion3_0);
        MTL::Library* library = m_device.get_device()->newLibrary(
            NS::String::string(k_trace_source, NS::UTF8StringEncoding), options, &error);
        options->release();
        IG_CORE_ASSERT(library, String("trace_rays: ") + error->localizedDescription()->utf8String());
        MTL::Function* function = library->newFunction(NS::String::string("trace", NS::UTF8StringEncoding));
        m_trace_pipeline        = m_device.get_device()->newComputePipelineState(function, &error);
        function->release();
        library->release();
        IG_CORE_ASSERT(m_trace_pipeline, "trace_rays: no pipeline");
    }
    if (!m_compute_encoder)
    {
        open_compute_encoder();
    }
    auto*                       traced  = static_cast<MetalAccelerationStructure*>(scene);
    MTL::ComputeCommandEncoder* encoder = m_compute_encoder->get();
    for (const GRIAccelerationStructurePtr& mesh : traced->m_meshes)
    {
        encoder->useResource(static_cast<MetalAccelerationStructure*>(mesh.get())->m_structure, MTL::ResourceUsageRead);
    }
    encoder->setComputePipelineState(m_trace_pipeline);
    encoder->setBuffer(static_cast<MetalBuffer*>(resource_cast<GRIBuffer>(rays))->get_buffer(), 0, 0);
    encoder->setBuffer(static_cast<MetalBuffer*>(resource_cast<GRIBuffer>(hits))->get_buffer(), 0, 1);
    encoder->setAccelerationStructure(traced->m_structure, 2);
    encoder->dispatchThreads(MTL::Size{count, 1, 1}, MTL::Size{m_trace_pipeline->threadExecutionWidth(), 1, 1});
}

} // namespace Ignis
