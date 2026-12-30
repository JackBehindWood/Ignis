#pragma once

#include "RGResource.h"
#include "RGBindingSet.h"
#include "RGEvent.h"
#include "RGPass.h"
#include "RGResources.h"
#include "RGHistory.h"
#include "RenderGraph.h"
#include <Ignis/Foundation/Vector.h>
#include <Ignis/Foundation/TypeTraits.h>
#include <Ignis/Rendering/GRI/GRIResource.h>

namespace Ignis
{

class GRI;
class GRICommandList;

class RGBuilder
{
public:
    RGBuilder();
    ~RGBuilder() = default;

    RGBuilder(const RGBuilder&)            = delete;
    RGBuilder& operator=(const RGBuilder&) = delete;

    // --- Resource Declaration ---
    RGTextureHandle create_texture(const char* name, const RGTextureDesc& desc);
    RGTextureHandle import_backbuffer();
    RGTextureHandle import_texture(const char* name, GRITexture2D* physical);

    RGBufferHandle create_buffer(const char* name, const RGBufferDesc& desc);
    RGBufferHandle import_buffer(const char* name, GRIBuffer* physical,
                                 GRIBufferUsage usage = GRIBufferUsage::UniformBuffer);

    // Recreated, with nothing to read, when the description changes. A history is imported once per graph.
    RGHistoryTextureHandles import_history(const char* name, RGHistoryTexture& history, const RGTextureDesc& desc);
    RGHistoryBufferHandles  import_history(const char* name, RGHistoryBuffer& history, const RGBufferDesc& desc);

    // Scopes of the passes added until the matching pop; see RGEventScope.
    void push_event(const char* name);
    void pop_event();

    // --- Stateful Dependency Bindings ---
    // Declares that the next pass reads everything in the set.
    void read(const RGBindingSet& set);
    void read_texture(RGTextureHandle h);
    void write_render_target(uint32_t slot, RGTextureHandle h, const RGColorAttachmentDesc& desc = {});
    void write_depth_stencil(RGTextureHandle h, const RGDepthAttachmentDesc& desc = {});
    void read_depth_stencil(RGTextureHandle h, const RGDepthAttachmentDesc& desc = {});
    void write_storage_texture(RGTextureHandle h);

    void read_buffer(RGBufferHandle h);
    void write_buffer(RGBufferHandle h);

    // --- Storage Dependency Bindings (explicit compute/UAV path) ---
    void read_storage_buffer(RGBufferHandle h);
    void write_storage_buffer(RGBufferHandle h);
    void read_storage_texture(RGTextureHandle h);

    // --- Arena Parameter Allocation ---
    // T must be trivially destructible; arena is soft-reset without calling destructors.
    template <typename T>
    T* alloc_params()
    {
        static_assert(IsTriviallyDestructible<T>,
                      "alloc_params<T>: T must be trivially destructible (arena-allocated, no destructor called)");
        void* mem = arena_alloc(sizeof(T), alignof(T));
        return new (mem) T{};
    }

    // --- Pass Registration ---
    // Graphics pass: render encoder; uses write_render_target / write_depth_stencil / read_texture.
    template <typename ExecuteFn>
    void add_graphics_pass(const char* name, ExecuteFn&& execute)
    {
        add_pass_typed(name, RGPassType::Graphics, std::forward<ExecuteFn>(execute));
    }

    template <typename T, typename ExecuteFn>
    void add_graphics_pass(const char* name, T* params, ExecuteFn&& execute)
    {
        add_pass(name, RGPassType::Graphics, params, std::forward<ExecuteFn>(execute));
    }

    // Compute pass: compute encoder; seals storage dependency accumulators atomically.
    template <typename ExecuteFn>
    void add_compute_pass(const char* name, ExecuteFn&& execute)
    {
        add_pass_typed(name, RGPassType::Compute, std::forward<ExecuteFn>(execute));
    }

    template <typename T, typename ExecuteFn>
    void add_compute_pass(const char* name, T* params, ExecuteFn&& execute)
    {
        add_pass(name, RGPassType::Compute, params, std::forward<ExecuteFn>(execute));
    }

    // Generic — explicit type.
    template <typename ExecuteFn>
    void add_pass(const char* name, RGPassType type, ExecuteFn&& execute)
    {
        add_pass_typed(name, type, std::forward<ExecuteFn>(execute));
    }

    // Params-style pass (graphics).
    // execute signature: void(T*, const RGResources&, GRICommandList&)
    template <typename T, typename ExecuteFn>
    void add_pass(const char* name, RGPassType type, T* params, ExecuteFn&& execute)
    {
        add_pass(name, type,
                 [params, fn = std::forward<ExecuteFn>(execute)](const RGResources& resources, GRICommandList& cmd)
                 { fn(params, resources, cmd); });
    }

    // --- Frame Pipeline Entry Point ---
    void execute(GRICommandList& cmd);

private:
    void* arena_alloc(size_t size, size_t alignment);
    void  commit_pass(const char* name, RGPassBase* pass, RGPassType type);

    template <typename ExecuteFn>
    void add_pass_typed(const char* name, RGPassType type, ExecuteFn&& execute)
    {
        using PassType = TypedRGPass<Decay<ExecuteFn>>;
        void* mem      = arena_alloc(sizeof(PassType), alignof(PassType));
        auto* pass     = new (mem) PassType(std::forward<ExecuteFn>(execute));
        commit_pass(name, pass, type);
    }

    RenderGraph    m_graph;
    String         m_event; // the open scopes, "Outer/Inner"
    Vector<size_t> m_event_marks;
    const char*    m_event_path = ""; // m_event in the graph's arena

    // The histories imported into this graph, to advance those it wrote.
    Vector<Pair<RGHistory*, RGTextureHandle>> m_texture_histories;
    Vector<Pair<RGHistory*, RGBufferHandle>>  m_buffer_histories;

    struct PassDependencies
    {
        Vector<uint16_t>           texture_reads;
        Vector<uint16_t>           buffer_reads;
        Vector<uint16_t>           texture_writes;
        Vector<uint16_t>           buffer_writes;
        Vector<uint16_t>           storage_buffer_reads;
        Vector<uint16_t>           storage_buffer_writes;
        Vector<uint16_t>           storage_texture_reads;
        Vector<uint16_t>           storage_texture_writes;
        RGInternal::AttachmentSlot color_slots[max_simultaneous_render_targets];
        RGInternal::AttachmentSlot depth_slot      = {};
        uint32_t                   num_color_slots = 0;
        bool                       has_depth       = false;
        bool                       depth_read_only = false;

        void reset();
    } m_current_deps;
};

} // namespace Ignis
