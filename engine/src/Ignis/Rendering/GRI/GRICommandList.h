#pragma once

#include <Ignis/Foundation/MemStack.h>
#include <Ignis/Foundation/Vector.h>
#include "GRIDefinitions.h"
#include "GRIResource.h"
#include "GRIRayTracing.h"

namespace Ignis
{

struct GRICommandBase
{
    GRICommandBase* next                                               = nullptr;
    virtual void    execute_and_destruct(GRICommandListBase& cmd_list) = 0;
};

template <typename TCmd>
struct GRICommand : public GRICommandBase
{
    void execute_and_destruct(GRICommandListBase& cmd_list) override final
    {
        TCmd* cmd = static_cast<TCmd*>(this);
        cmd->execute(cmd_list);
        cmd->~TCmd();
    }
};

template <typename GRICmdListType, typename LAMBDA>
struct GRILambdaCommand final : public GRICommandBase
{
    LAMBDA lambda;

    GRILambdaCommand(LAMBDA&& lambda, const char* name)
        : lambda(std::forward<LAMBDA>(lambda))
    {
    }

    void execute_and_destruct(GRICommandListBase& cmd_list) override final
    {
        lambda(*static_cast<GRICmdListType*>(&cmd_list));
        lambda.~LAMBDA();
    }
};

#define ALLOC_COMMAND(...) new (alloc_command(sizeof(__VA_ARGS__), alignof(__VA_ARGS__))) __VA_ARGS__
#define GRICOMMAND_MACRO(CommandName) struct CommandName final : public GRICommand<CommandName>

class GRICommandListBase
{
    friend class GRICommandListIterator;
    friend class GRICommandListExecutor;
    friend class RenderSystem;

private:
    MemStack         m_mem_stack;
    uint32_t         m_num_commands;
    GRICommandBase*  m_root;
    GRICommandBase** m_link;

    GRICommandContext* m_context;

    bool m_executing;

    void execute();

    inline void initialise_context(GRICommandContext* context)
    {
        m_context = context;
    }

public:
    GRICommandListBase();
    ~GRICommandListBase();

    // Move only.
    GRICommandListBase(const GRICommandListBase&)  = delete;
    GRICommandListBase(GRICommandListBase&& other) = default;

    inline void* alloc(int64_t alloc_size, int64_t alignment)
    {
        return m_mem_stack.allocate(alloc_size, alignment);
    }

    template <typename T>
    inline T* alloc()
    {
        return (T*)alloc(sizeof(T), alignof(T));
    }

    inline void* alloc_copy(const void* data, int64_t alloc_size, int64_t alignment)
    {
        void* new_data = alloc(alloc_size, alignment);
        memcpy(new_data, data, alloc_size);
        return new_data;
    }

    inline void* alloc_command(int32_t alloc_size, int32_t alignment)
    {
        IG_CORE_ASSERT(!is_executing(), "Cannot allocate commands when running");
        GRICommandBase* result = (GRICommandBase*)m_mem_stack.allocate(alloc_size, alignment);
        ++m_num_commands;
        *m_link = result;
        m_link  = &result->next;
        return result;
    }

    template <typename Tcmd>
    inline void* alloc_command()
    {
        return alloc_command(sizeof(Tcmd), alignof(Tcmd));
    }

    template <typename LAMBDA>
    inline void enqueue_lambda(LAMBDA&& lambda)
    {
        ALLOC_COMMAND(GRILambdaCommand<GRICommandListBase, LAMBDA>)(std::forward<LAMBDA>(lambda));
    }

    inline GRICommandContext& get_context()
    {
        return *m_context;
    }

    const uint32_t get_used_memory() const
    {
        return (uint32_t)m_mem_stack.get_total_allocated();
    }
    inline bool is_executing() const
    {
        return m_executing;
    }
    inline bool has_commands() const
    {
        return !m_mem_stack.empty();
    }
};

GRICOMMAND_MACRO(GRICommandBeginDrawingViewport)
{
    GRIViewport*  viewport;
    GRITexture2D* render_target;
    GRICommandBeginDrawingViewport(GRIViewport * viewport, GRITexture2D * render_target)
        : viewport(viewport),
          render_target(render_target)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandBeginFrame)
{
    GRICommandBeginFrame()
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandEndFrame)
{
    GRICommandEndFrame()
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandBeginRenderPass)
{
    GRIRenderPassInfo     info;
    Vector<GRIBuffer*>    storage_buffers;
    Vector<GRITexture2D*> storage_textures;
    GRICommandBeginRenderPass(const GRIRenderPassInfo& info, Vector<GRIBuffer*> bufs, Vector<GRITexture2D*> texs)
        : info(info),
          storage_buffers(std::move(bufs)),
          storage_textures(std::move(texs))
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandEndRenderPass)
{
    GRICommandEndRenderPass()
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandBeginComputePass)
{
    Vector<GRIBuffer*>    storage_buffers;
    Vector<GRITexture2D*> storage_textures;
    GRICommandBeginComputePass(Vector<GRIBuffer*> bufs, Vector<GRITexture2D*> texs)
        : storage_buffers(std::move(bufs)),
          storage_textures(std::move(texs))
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandEndComputePass)
{
    GRICommandEndComputePass()
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetPassEvent)
{
    const char* path;
    GRICommandSetPassEvent(const char* path)
        : path(path)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandPushDebugGroup)
{
    const char* name;
    GRICommandPushDebugGroup(const char* name)
        : name(name)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandPopDebugGroup)
{
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetVertexBuffer)
{
    GRIBuffer* buffer;
    uint32_t   offset;
    uint32_t   buffer_index;
    GRICommandSetVertexBuffer(GRIBuffer * buffer, uint32_t offset, uint32_t buffer_index)
        : buffer(buffer),
          offset(offset),
          buffer_index(buffer_index)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetIndexBuffer)
{
    GRIBuffer*     buffer;
    GRIIndexFormat format;
    uint32_t       offset;
    GRICommandSetIndexBuffer(GRIBuffer * buffer, GRIIndexFormat format, uint32_t offset)
        : buffer(buffer),
          format(format),
          offset(offset)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDrawIndexedPrimitive)
{
    uint32_t index_count;
    uint32_t first_index;
    int32_t  vertex_offset;
    GRICommandDrawIndexedPrimitive(uint32_t index_count, uint32_t first_index, int32_t vertex_offset)
        : index_count(index_count),
          first_index(first_index),
          vertex_offset(vertex_offset)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetUniformBuffer)
{
    GRIBuffer*     buffer;
    GRIBinding     slot;
    GRIShaderStage stage;
    uint32_t       offset;
    GRICommandSetUniformBuffer(GRIBuffer * buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset)
        : buffer(buffer),
          slot(slot),
          stage(stage),
          offset(offset)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetTexture)
{
    GRITexture2D*  texture;
    GRIBinding     slot;
    GRIShaderStage stage;
    GRICommandSetTexture(GRITexture2D * texture, GRIBinding slot, GRIShaderStage stage)
        : texture(texture),
          slot(slot),
          stage(stage)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetGraphicsPipelineState)
{
    GRIPipelineState* pipeline_state;
    GRICommandSetGraphicsPipelineState(GRIPipelineState * pipeline_state)
        : pipeline_state(pipeline_state)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetViewport)
{
    uint32_t x, y, width, height;
    GRICommandSetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
        : x(x),
          y(y),
          width(width),
          height(height)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetFrontFace)
{
    bool ccw;
    GRICommandSetFrontFace(bool ccw)
        : ccw(ccw)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetDepthBias)
{
    float constant;
    float slope;
    bool  clamp_depth;
    GRICommandSetDepthBias(float constant, float slope, bool clamp_depth)
        : constant(constant),
          slope(slope),
          clamp_depth(clamp_depth)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDrawPrimitive)
{
    uint32_t vertex_count;
    uint32_t first_vertex;
    GRICommandDrawPrimitive(uint32_t vertex_count, uint32_t first_vertex)
        : vertex_count(vertex_count),
          first_vertex(first_vertex)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDrawIndexedPrimitiveInstanced)
{
    uint32_t index_count;
    uint32_t instance_count;
    uint32_t base_instance;
    uint32_t first_index;
    int32_t  vertex_offset;
    GRICommandDrawIndexedPrimitiveInstanced(uint32_t index_count, uint32_t instance_count, uint32_t base_instance,
                                            uint32_t first_index, int32_t vertex_offset)
        : index_count(index_count),
          instance_count(instance_count),
          base_instance(base_instance),
          first_index(first_index),
          vertex_offset(vertex_offset)
    {
    }

    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetComputePipelineState)
{
    GRIComputePipelineState* pso;
    GRICommandSetComputePipelineState(GRIComputePipelineState * pso)
        : pso(pso)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetStorageBuffer)
{
    GRIBuffer*     buffer;
    GRIBinding     slot;
    GRIShaderStage stage;
    uint32_t       offset;
    GRICommandSetStorageBuffer(GRIBuffer * buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset)
        : buffer(buffer),
          slot(slot),
          stage(stage),
          offset(offset)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetStorageTexture)
{
    GRITexture2D* texture;
    GRIBinding    slot;
    uint32_t      mip_level;
    uint32_t      array_slice;
    GRICommandSetStorageTexture(GRITexture2D * texture, GRIBinding slot, uint32_t mip_level, uint32_t array_slice)
        : texture(texture),
          slot(slot),
          mip_level(mip_level),
          array_slice(array_slice)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandSetComputeSampler)
{
    GRISamplerState* sampler;
    GRIBinding       slot;
    GRICommandSetComputeSampler(GRISamplerState * sampler, GRIBinding slot)
        : sampler(sampler),
          slot(slot)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDispatch)
{
    uint32_t x;
    uint32_t y;
    uint32_t z;
    GRICommandDispatch(uint32_t x, uint32_t y, uint32_t z)
        : x(x),
          y(y),
          z(z)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandTraceRays)
{
    GRIAccelerationStructure* scene;
    GRIBuffer*                rays;
    GRIBuffer*                hits;
    uint32_t                  count;
    GRICommandTraceRays(GRIAccelerationStructure * scene, GRIBuffer * rays, GRIBuffer * hits, uint32_t count)
        : scene(scene),
          rays(rays),
          hits(hits),
          count(count)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDrawIndexedPrimitivesIndirect)
{
    GRIBuffer* args_buf;
    uint32_t   byte_offset;
    GRICommandDrawIndexedPrimitivesIndirect(GRIBuffer * args_buf, uint32_t byte_offset)
        : args_buf(args_buf),
          byte_offset(byte_offset)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandDispatchIndirect)
{
    GRIBuffer* args_buf;
    uint32_t   byte_offset;
    GRICommandDispatchIndirect(GRIBuffer * args_buf, uint32_t byte_offset)
        : args_buf(args_buf),
          byte_offset(byte_offset)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

GRICOMMAND_MACRO(GRICommandMemoryBarrier)
{
    GRIResource*   resource;
    GRIAccessFlags old_access;
    GRIAccessFlags new_access;
    GRICommandMemoryBarrier(GRIResource * resource, GRIAccessFlags old_access, GRIAccessFlags new_access)
        : resource(resource),
          old_access(old_access),
          new_access(new_access)
    {
    }
    void execute(GRICommandListBase & cmd_list);
};

class GRICommandList : public GRICommandListBase
{
private:
public:
    GRICommandList()
        : GRICommandListBase()
    {
    }

    GRICommandList(GRICommandListBase&& other)
        : GRICommandListBase(std::move(other))
    {
    }

    static inline GRICommandList& get(GRICommandListBase& cmd_list)
    {
        return static_cast<GRICommandList&>(cmd_list);
    }

    template <typename LAMBDA>
    inline void enqueue_lambda(LAMBDA&& lambda)
    {
        ALLOC_COMMAND(GRILambdaCommand<GRICommandList, LAMBDA>)(std::forward<LAMBDA>(lambda));
    }

    inline void begin_frame()
    {
        ALLOC_COMMAND(GRICommandBeginFrame)();
    }

    inline void end_frame()
    {
        ALLOC_COMMAND(GRICommandEndFrame)();
    }

    inline void begin_drawing_viewport(GRIViewport* viewport, GRITexture2D* render_target)
    {
        ALLOC_COMMAND(GRICommandBeginDrawingViewport)(viewport, render_target);
    }

    inline void begin_render_pass(const GRIRenderPassInfo& info   = GRIRenderPassInfo{},
                                  Vector<GRIBuffer*> storage_bufs = {}, Vector<GRITexture2D*> storage_texs = {})
    {
        ALLOC_COMMAND(GRICommandBeginRenderPass)(info, std::move(storage_bufs), std::move(storage_texs));
    }

    inline void end_render_pass()
    {
        ALLOC_COMMAND(GRICommandEndRenderPass)();
    }

    inline void begin_compute_pass(Vector<GRIBuffer*> storage_bufs, Vector<GRITexture2D*> storage_texs)
    {
        ALLOC_COMMAND(GRICommandBeginComputePass)(std::move(storage_bufs), std::move(storage_texs));
    }

    inline void end_compute_pass()
    {
        ALLOC_COMMAND(GRICommandEndComputePass)();
    }

    // The name is copied, so it need not outlive the call.
    inline void push_debug_group(const char* name)
    {
        const char* copy = static_cast<const char*>(alloc_copy(name, static_cast<int64_t>(strlen(name)) + 1, 1));
        ALLOC_COMMAND(GRICommandPushDebugGroup)(copy);
    }

    inline void set_pass_event(const char* path)
    {
        const char* copy = static_cast<const char*>(alloc_copy(path, static_cast<int64_t>(strlen(path)) + 1, 1));
        ALLOC_COMMAND(GRICommandSetPassEvent)(copy);
    }

    inline void pop_debug_group()
    {
        ALLOC_COMMAND(GRICommandPopDebugGroup)();
    }

    inline void set_vertex_buffer(GRIBuffer* buffer, uint32_t offset = 0, uint32_t buffer_index = 29)
    {
        ALLOC_COMMAND(GRICommandSetVertexBuffer)(buffer, offset, buffer_index);
    }

    inline void set_index_buffer(GRIBuffer* buffer, GRIIndexFormat format = GRIIndexFormat::Uint16, uint32_t offset = 0)
    {
        ALLOC_COMMAND(GRICommandSetIndexBuffer)(buffer, format, offset);
    }

    inline void set_uniform_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset = 0)
    {
        ALLOC_COMMAND(GRICommandSetUniformBuffer)(buffer, slot, stage, offset);
    }

    inline void set_texture(GRITexture2D* texture, GRIBinding slot, GRIShaderStage stage)
    {
        ALLOC_COMMAND(GRICommandSetTexture)(texture, slot, stage);
    }

    inline void set_graphics_pipeline_state(GRIPipelineState* pipeline_state)
    {
        ALLOC_COMMAND(GRICommandSetGraphicsPipelineState)(pipeline_state);
    }

    inline void set_viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        ALLOC_COMMAND(GRICommandSetViewport)(x, y, width, height);
    }

    // Overrides the pipeline's winding, for instances whose transform mirrors them.
    inline void set_front_face(bool ccw)
    {
        ALLOC_COMMAND(GRICommandSetFrontFace)(ccw);
    }

    // clamp_depth keeps geometry in front of the near plane instead of clipping it.
    inline void set_depth_bias(float constant, float slope, bool clamp_depth)
    {
        ALLOC_COMMAND(GRICommandSetDepthBias)(constant, slope, clamp_depth);
    }

    inline void draw_primitives(uint32_t vertex_count, uint32_t first_vertex = 0)
    {
        ALLOC_COMMAND(GRICommandDrawPrimitive)(vertex_count, first_vertex);
    }

    inline void draw_indexed_primitives(uint32_t index_count, uint32_t first_index = 0, int32_t vertex_offset = 0)
    {
        ALLOC_COMMAND(GRICommandDrawIndexedPrimitive)(index_count, first_index, vertex_offset);
    }

    inline void draw_indexed_primitives_instanced(uint32_t index_count, uint32_t instance_count,
                                                  uint32_t base_instance = 0, uint32_t first_index = 0,
                                                  int32_t vertex_offset = 0)
    {
        ALLOC_COMMAND(GRICommandDrawIndexedPrimitiveInstanced)(index_count, instance_count, base_instance, first_index,
                                                               vertex_offset);
    }

    inline void set_compute_pipeline_state(GRIComputePipelineState* pso)
    {
        ALLOC_COMMAND(GRICommandSetComputePipelineState)(pso);
    }

    inline void set_storage_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset = 0)
    {
        ALLOC_COMMAND(GRICommandSetStorageBuffer)(buffer, slot, stage, offset);
    }

    inline void set_storage_texture(GRITexture2D* texture, GRIBinding slot, uint32_t mip_level = 0,
                                    uint32_t array_slice = 0)
    {
        ALLOC_COMMAND(GRICommandSetStorageTexture)(texture, slot, mip_level, array_slice);
    }

    inline void set_compute_sampler(GRISamplerState* sampler, GRIBinding slot)
    {
        ALLOC_COMMAND(GRICommandSetComputeSampler)(sampler, slot);
    }

    inline void dispatch(uint32_t x, uint32_t y, uint32_t z)
    {
        ALLOC_COMMAND(GRICommandDispatch)(x, y, z);
    }

    inline void dispatch_indirect(GRIBuffer* args_buf, uint32_t byte_offset)
    {
        ALLOC_COMMAND(GRICommandDispatchIndirect)(args_buf, byte_offset);
    }

    inline void trace_rays(GRIAccelerationStructure* scene, GRIBuffer* rays, GRIBuffer* hits, uint32_t count)
    {
        ALLOC_COMMAND(GRICommandTraceRays)(scene, rays, hits, count);
    }

    inline void draw_indexed_primitives_indirect(GRIBuffer* args_buf, uint32_t byte_offset)
    {
        ALLOC_COMMAND(GRICommandDrawIndexedPrimitivesIndirect)(args_buf, byte_offset);
    }

    inline void memory_barrier(GRIResource* resource, GRIAccessFlags old_access, GRIAccessFlags new_access)
    {
        ALLOC_COMMAND(GRICommandMemoryBarrier)(resource, old_access, new_access);
    }
};

class GRICommandListExecutor
{
private:
    GRICommandList m_command_list;

public:
    inline GRICommandList& get_command_list()
    {
        return m_command_list;
    }

    void submit();
};
} // namespace Ignis
