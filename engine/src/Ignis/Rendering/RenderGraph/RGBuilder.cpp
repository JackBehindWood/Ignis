#include "igpch.h"
#include "RGBuilder.h"
#include "RenderGraph.h"
#include <Ignis/Rendering/GRI/GRI.h>
#include <Ignis/Rendering/GRI/GRICommandList.h>
#include <Ignis/Rendering/GRI/GRIDefinitions.h>
#include <Ignis/Rendering/Core/RenderSystem.h>

namespace Ignis
{

RGBuilder::RGBuilder()
{
    m_current_deps.reset();
}

// --- Resource Declaration ---

RGTextureHandle RGBuilder::create_texture(const char* name, const RGTextureDesc& desc)
{
    RGInternal::VirtualTexture vt;
    vt.name        = m_graph.intern_string(name);
    vt.desc        = desc;
    vt.is_imported = false;
    return m_graph.register_texture(std::move(vt));
}

RGTextureHandle RGBuilder::import_backbuffer()
{
    RGInternal::VirtualTexture vt;
    vt.name        = "Backbuffer";
    vt.physical    = nullptr; // Metal backend resolves nullptr → current drawable
    vt.is_imported = true;
    vt.ref_count   = 1;
    return m_graph.register_texture(std::move(vt));
}

RGTextureHandle RGBuilder::import_texture(const char* name, GRITexture2D* physical)
{
    IG_CORE_ASSERT(physical, "import_texture requires a valid physical pointer");
    RGInternal::VirtualTexture vt;
    vt.name        = m_graph.intern_string(name);
    vt.physical    = physical;
    vt.is_imported = true;
    vt.ref_count   = 1;
    return m_graph.register_texture(std::move(vt));
}

RGBufferHandle RGBuilder::create_buffer(const char* name, const RGBufferDesc& desc)
{
    RGInternal::VirtualBuffer vb;
    vb.name        = m_graph.intern_string(name);
    vb.desc        = desc;
    vb.is_imported = false;
    return m_graph.register_buffer(std::move(vb));
}

RGBufferHandle RGBuilder::import_buffer(const char* name, GRIBuffer* physical, GRIBufferUsage usage)
{
    IG_CORE_ASSERT(physical, "import_buffer requires a valid physical pointer");
    RGInternal::VirtualBuffer vb;
    vb.name        = m_graph.intern_string(name);
    vb.physical    = physical;
    vb.is_imported = true;
    vb.ref_count   = 1;
    vb.desc.usage  = usage;
    return m_graph.register_buffer(std::move(vb));
}

RGHistoryTextureHandles RGBuilder::import_history(const char* name, RGHistoryTexture& history,
                                                  const RGTextureDesc& desc)
{
    const RGTextureDesc& old = history.m_desc;
    if (!history.m_textures[0] || old.width != desc.width || old.height != desc.height || old.format != desc.format ||
        old.num_mip_levels != desc.num_mip_levels || old.sample_count != desc.sample_count ||
        old.allow_unordered_access != desc.allow_unordered_access || old.depth != desc.depth)
    {
        for (GRITexture2DPtr& texture : history.m_textures)
        {
            texture = RenderSystem::get_gri()->create_texture2d(to_gri_desc(desc));
        }
        history.m_desc = desc;
        history.invalidate();
    }
    const RGHistoryTextureHandles handles{import_texture(name, history.m_textures[history.m_current].get()),
                                          import_texture(name, history.m_textures[history.m_current ^ 1].get()),
                                          history.m_valid};
    m_texture_histories.push_back({&history, handles.current});
    return handles;
}

RGHistoryBufferHandles RGBuilder::import_history(const char* name, RGHistoryBuffer& history, const RGBufferDesc& desc)
{
    if (!history.m_buffers[0] || history.m_desc.size != desc.size || history.m_desc.usage != desc.usage)
    {
        GRIBufferDesc buffer_desc;
        buffer_desc.size  = desc.size;
        buffer_desc.usage = desc.usage;
        for (GRIBufferPtr& buffer : history.m_buffers)
        {
            buffer = RenderSystem::get_gri()->create_buffer(buffer_desc);
        }
        history.m_desc = desc;
        history.invalidate();
    }
    const RGHistoryBufferHandles handles{
        import_buffer(name, history.m_buffers[history.m_current].get(), desc.usage),
        import_buffer(name, history.m_buffers[history.m_current ^ 1].get(), desc.usage), history.m_valid};
    m_buffer_histories.push_back({&history, handles.current});
    return handles;
}

void RGBuilder::push_event(const char* name)
{
    m_event_marks.push_back(m_event.size());
    if (!m_event.empty())
    {
        m_event += '/';
    }
    m_event += name;
    m_event_path = m_graph.intern_string(m_event.c_str());
}

void RGBuilder::pop_event()
{
    IG_CORE_ASSERT(!m_event_marks.empty(), "pop_event without a push");
    m_event.resize(m_event_marks.back());
    m_event_marks.pop_back();
    m_event_path = m_event.empty() ? "" : m_graph.intern_string(m_event.c_str());
}

// --- Stateful Dependency Bindings ---
void RGBuilder::read(const RGBindingSet& set)
{
    for (const RGBinding& binding : set)
    {
        if (binding.texture.is_valid())
        {
            read_texture(binding.texture);
        }
        else if (binding.buffer.is_valid())
        {
            read_storage_buffer(binding.buffer);
        }
    }
}

void RGBuilder::read_texture(RGTextureHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "read_texture: invalid handle");
    m_graph.get_virtual_texture(h.id).ref_count++;
    m_current_deps.texture_reads.push_back(h.id);
}

void RGBuilder::write_render_target(uint32_t slot, RGTextureHandle h, const RGColorAttachmentDesc& desc)
{
    IG_CORE_ASSERT(h.is_valid(), "write_render_target: invalid handle");
    IG_CORE_ASSERT(slot < max_simultaneous_render_targets, "Color slot out of range");

    RGInternal::AttachmentSlot& s = m_current_deps.color_slots[slot];
    s.texture_id                  = h.id;
    s.load_action                 = desc.load_action;
    s.store_action                = desc.store_action;
    s.clear_value                 = desc.clear_value;

    if (slot + 1 > m_current_deps.num_color_slots)
    {
        m_current_deps.num_color_slots = slot + 1;
    }
}

void RGBuilder::write_depth_stencil(RGTextureHandle h, const RGDepthAttachmentDesc& desc)
{
    IG_CORE_ASSERT(h.is_valid(), "write_depth_stencil: invalid handle");

    m_current_deps.depth_slot.texture_id   = h.id;
    m_current_deps.depth_slot.load_action  = desc.load_action;
    m_current_deps.depth_slot.store_action = desc.store_action;
    m_current_deps.depth_slot.clear_depth  = desc.clear_depth;
    m_current_deps.has_depth               = true;
}

void RGBuilder::read_depth_stencil(RGTextureHandle h, const RGDepthAttachmentDesc& desc)
{
    IG_CORE_ASSERT(h.is_valid(), "read_depth_stencil: invalid handle");

    m_current_deps.depth_slot.texture_id   = h.id;
    m_current_deps.depth_slot.load_action  = desc.load_action;
    m_current_deps.depth_slot.store_action = desc.store_action;
    m_current_deps.depth_slot.clear_depth  = desc.clear_depth;
    m_current_deps.has_depth               = true;
    m_current_deps.depth_read_only         = true;
}

void RGBuilder::write_storage_texture(RGTextureHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "write_storage_texture: invalid handle");
    m_current_deps.storage_texture_writes.push_back(h.id);
}

void RGBuilder::read_buffer(RGBufferHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "read_buffer: invalid handle");
    m_graph.get_virtual_buffer(h.id).ref_count++;
    m_current_deps.buffer_reads.push_back(h.id);
}

void RGBuilder::write_buffer(RGBufferHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "write_buffer: invalid handle");
    m_current_deps.buffer_writes.push_back(h.id);
}

void RGBuilder::read_storage_buffer(RGBufferHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "read_storage_buffer: invalid handle");
    m_graph.get_virtual_buffer(h.id).ref_count++;
    m_current_deps.storage_buffer_reads.push_back(h.id);
}

void RGBuilder::write_storage_buffer(RGBufferHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "write_storage_buffer: invalid handle");
    m_current_deps.storage_buffer_writes.push_back(h.id);
}

void RGBuilder::read_storage_texture(RGTextureHandle h)
{
    IG_CORE_ASSERT(h.is_valid(), "read_storage_texture: invalid handle");
    m_graph.get_virtual_texture(h.id).ref_count++;
    m_current_deps.storage_texture_reads.push_back(h.id);
}

// --- Frame Pipeline ---

// Returns true if every barrier in the slot is WAW (ComputeWrite → ComputeWrite).
// An empty barrier list is trivially WAW — no hazard, encoder may remain open.
// Only what the pass just before it made decides whether two passes can share an encoder: anything older is either
// behind an encoder boundary already, or earlier in the same serial encoder.
static bool all_barriers_waw(const Vector<RGBarrier>& barriers, size_t previous)
{
    for (const RGBarrier& b : barriers)
    {
        if (b.producer != previous)
        {
            continue;
        }
        if (!has_flag(b.old_access, GRIAccessFlags::ComputeWrite) ||
            !has_flag(b.new_access, GRIAccessFlags::ComputeWrite))
        {
            return false;
        }
    }
    return true;
}

// Within one encoder only the targets themselves need no barrier: they are drawn and tested in order. Anything else
// that waits for a pass of the group ends the group.
static bool stays_in_encoder(const RGPassBase& next, const Vector<RGBarrier>& barriers, size_t start,
                             const Vector<GRITexture2D*>& textures)
{
    for (const RGBarrier& barrier : barriers)
    {
        if (barrier.producer < start)
        {
            continue;
        }
        bool target = false;
        for (uint32_t s = 0; s < next.num_color_slots; ++s)
        {
            const uint16_t id = next.color_slots[s].texture_id;
            target |= id != k_rg_invalid_id && textures[id] == barrier.resource &&
                      barrier.new_access == GRIAccessFlags::RenderTarget;
        }
        if (next.has_depth && textures[next.depth_slot.texture_id] == barrier.resource)
        {
            const uint16_t id = next.depth_slot.texture_id;
            const bool     sampled =
                std::find(next.texture_reads.begin(), next.texture_reads.end(), id) != next.texture_reads.end();
            target |= !sampled;
        }
        if (!target)
        {
            return false;
        }
    }
    return true;
}

void RGBuilder::execute(GRICommandList& cmd)
{
    m_graph.compile();

    const size_t pass_count         = m_graph.m_sorted_passes.size();
    bool         compute_chain_open = false;
    size_t       chain_start        = 0;

    for (size_t si = 0; si < pass_count; ++si)
    {
        // Emit pre-pass barriers into the deferred command list.
        // WAW barriers fire while the compute encoder is still open (intra-encoder path).
        // All other barriers find the encoder already closed (no-op for encoder management;
        // Metal's endEncoding from end_compute_pass already provided coherence).
        for (const RGBarrier& b : m_graph.m_sorted_barriers[si])
        {
            const bool in_chain =
                compute_chain_open && b.producer >= chain_start && has_flag(b.old_access, GRIAccessFlags::ComputeWrite);
            if (b.producer + 1 == si || in_chain)
            {
                cmd.memory_barrier(b.resource, b.old_access, b.new_access);
            }
        }

        const uint16_t idx  = m_graph.m_sorted_passes[si];
        RGPassBase&    pass = *m_graph.m_passes[idx];

        if (pass.pass_type == RGPassType::Compute)
        {
            if (!compute_chain_open)
            {
                // Open one compute encoder for this pass and all subsequent WAW-chained
                // compute passes, declaring the union of their resources up-front so that
                // Metal's useResource sweep covers every buffer/texture in the chain.
                Vector<GRIBuffer*>    chain_bufs;
                Vector<GRITexture2D*> chain_texs;

                for (size_t csi = si; csi < pass_count; ++csi)
                {
                    const RGPassBase& cp = *m_graph.m_passes[m_graph.m_sorted_passes[csi]];
                    if (cp.pass_type != RGPassType::Compute)
                    {
                        break;
                    }

                    for (uint16_t bid : cp.storage_buffer_reads)
                    {
                        if (GRIBuffer* p = m_graph.m_resolved_buf[bid])
                        {
                            chain_bufs.push_back(p);
                        }
                    }
                    for (uint16_t bid : cp.storage_buffer_writes)
                    {
                        if (GRIBuffer* p = m_graph.m_resolved_buf[bid])
                        {
                            chain_bufs.push_back(p);
                        }
                    }
                    for (uint16_t tid : cp.storage_texture_reads)
                    {
                        if (GRITexture2D* p = m_graph.m_resolved_tex[tid])
                        {
                            chain_texs.push_back(p);
                        }
                    }
                    for (uint16_t tid : cp.storage_texture_writes)
                    {
                        if (GRITexture2D* p = m_graph.m_resolved_tex[tid])
                        {
                            chain_texs.push_back(p);
                        }
                    }

                    // Stop collecting if the next pass breaks the WAW chain.
                    if (csi + 1 >= pass_count)
                    {
                        break;
                    }
                    const RGPassBase& np = *m_graph.m_passes[m_graph.m_sorted_passes[csi + 1]];
                    if (np.pass_type != RGPassType::Compute)
                    {
                        break;
                    }
                    if (!all_barriers_waw(m_graph.m_sorted_barriers[csi + 1], csi))
                    {
                        break;
                    }
                }

                cmd.begin_compute_pass(std::move(chain_bufs), std::move(chain_texs));
                compute_chain_open = true;
                chain_start        = si;
            }

            cmd.set_pass_event(pass.event);
            cmd.push_debug_group(pass.name);
            pass.run_execute(RGResources(pass, m_graph.m_resolved_tex, m_graph.m_resolved_buf), cmd);
            cmd.pop_debug_group();

            // Keep the encoder open only if the next pass continues this WAW chain.
            bool keep_chain = false;
            if (si + 1 < pass_count)
            {
                const RGPassBase& next_pass = *m_graph.m_passes[m_graph.m_sorted_passes[si + 1]];
                keep_chain                  = next_pass.pass_type == RGPassType::Compute &&
                                              all_barriers_waw(m_graph.m_sorted_barriers[si + 1], si);
            }

            if (!keep_chain)
            {
                cmd.end_compute_pass();
                compute_chain_open = false;
            }
        }
        else
        {
            // Graphics pass: close any open compute chain first so begin_render_pass
            // always opens a fresh render encoder with no competing encoder active.
            if (compute_chain_open)
            {
                cmd.end_compute_pass();
                compute_chain_open = false;
            }

            size_t last = si;
            while (!RenderSystem::get_gri()->is_isolated_pass_timing() && last + 1 < pass_count)
            {
                const RGPassBase& next = *m_graph.m_passes[m_graph.m_sorted_passes[last + 1]];
                if (!continues_targets(pass, next) ||
                    !stays_in_encoder(next, m_graph.m_sorted_barriers[last + 1], si, m_graph.m_resolved_tex))
                {
                    break;
                }
                ++last;
            }

            // Assemble MetalPassResourceList: storage buffer/texture deps + IndirectBuffer reads.
            // begin_render_pass sweeps this list with useResource so Metal schedules all draws.
            Vector<GRIBuffer*>    res_bufs;
            Vector<GRITexture2D*> res_texs;
            GRIRenderPassInfo     info = m_graph.build_pass_info(pass);

            const auto add_buffer = [&](uint16_t bid)
            {
                if (GRIBuffer* p = m_graph.m_resolved_buf[bid])
                {
                    res_bufs.push_back(p);
                }
            };
            const auto add_texture = [&](uint16_t tid)
            {
                if (GRITexture2D* p = m_graph.m_resolved_tex[tid])
                {
                    res_texs.push_back(p);
                }
            };

            for (size_t k = si; k <= last; ++k)
            {
                const RGPassBase& member = *m_graph.m_passes[m_graph.m_sorted_passes[k]];
                std::for_each(member.storage_buffer_reads.begin(), member.storage_buffer_reads.end(), add_buffer);
                std::for_each(member.storage_buffer_writes.begin(), member.storage_buffer_writes.end(), add_buffer);
                for (uint16_t bid : member.buffer_reads)
                {
                    if (has_flag(m_graph.m_buffers[bid].desc.usage, GRIBufferUsage::IndirectBuffer))
                    {
                        add_buffer(bid);
                    }
                }
                std::for_each(member.storage_texture_reads.begin(), member.storage_texture_reads.end(), add_texture);
                std::for_each(member.storage_texture_writes.begin(), member.storage_texture_writes.end(), add_texture);

                // A target is kept if any pass of the group asked for it to be.
                const GRIRenderPassInfo stored = m_graph.build_pass_info(member);
                for (uint32_t c = 0; c < info.num_explicit_colour_targets; ++c)
                {
                    if (stored.colour_targets[c].store_action != GRIStoreAction::DontCare)
                    {
                        info.colour_targets[c].store_action = stored.colour_targets[c].store_action;
                    }
                }
                if (stored.depth_stencil_target.store_action != GRIStoreAction::DontCare)
                {
                    info.depth_stencil_target.store_action = stored.depth_stencil_target.store_action;
                }
            }

            const GRITexture2D* target = pass.num_color_slots > 0 && pass.color_slots[0].texture_id != k_rg_invalid_id
                                             ? info.colour_targets[0].render_target
                                             : info.depth_stencil_target.depth_stencil_target;

            cmd.set_pass_event(pass.event);
            cmd.push_debug_group(pass.name);
            cmd.begin_render_pass(info, std::move(res_bufs), std::move(res_texs));
            pass.run_execute(RGResources(pass, m_graph.m_resolved_tex, m_graph.m_resolved_buf), cmd);
            for (size_t k = si + 1; k <= last; ++k)
            {
                RGPassBase& member = *m_graph.m_passes[m_graph.m_sorted_passes[k]];
                cmd.set_viewport(0, 0, target->get_width(), target->get_height());
                cmd.set_depth_bias(0.0f, 0.0f, false);
                cmd.set_pass_event(member.event);
                cmd.push_debug_group(member.name);
                member.run_execute(RGResources(member, m_graph.m_resolved_tex, m_graph.m_resolved_buf), cmd);
                cmd.pop_debug_group();
            }
            cmd.end_render_pass();
            cmd.pop_debug_group();
            si = last;
        }
    }

    IG_CORE_ASSERT(!compute_chain_open, "RenderGraph: compute chain still open at end of frame");
    IG_CORE_ASSERT(m_event_marks.empty(), "RenderGraph: an event scope is still open");
    cmd.set_pass_event("");

    for (const auto& [history, handle] : m_texture_histories)
    {
        if (m_graph.get_virtual_texture(handle.id).writer_pass_idx != k_rg_invalid_id)
        {
            history->advance();
        }
    }
    for (const auto& [history, handle] : m_buffer_histories)
    {
        if (m_graph.get_virtual_buffer(handle.id).writer_pass_idx != k_rg_invalid_id)
        {
            history->advance();
        }
    }
    m_texture_histories.clear();
    m_buffer_histories.clear();
    m_graph.reset();
}

// --- Private Helpers ---

void* RGBuilder::arena_alloc(size_t size, size_t alignment)
{
    return m_graph.m_arena.allocate(size, alignment);
}

void RGBuilder::commit_pass(const char* name, RGPassBase* pass, RGPassType type)
{
    pass->pass_type              = type;
    pass->name                   = m_graph.intern_string(name);
    pass->event                  = m_event_path;
    pass->texture_reads          = std::move(m_current_deps.texture_reads);
    pass->buffer_reads           = std::move(m_current_deps.buffer_reads);
    pass->texture_writes         = std::move(m_current_deps.texture_writes);
    pass->buffer_writes          = std::move(m_current_deps.buffer_writes);
    pass->storage_buffer_reads   = std::move(m_current_deps.storage_buffer_reads);
    pass->storage_buffer_writes  = std::move(m_current_deps.storage_buffer_writes);
    pass->storage_texture_reads  = std::move(m_current_deps.storage_texture_reads);
    pass->storage_texture_writes = std::move(m_current_deps.storage_texture_writes);
    pass->num_color_slots        = m_current_deps.num_color_slots;
    pass->has_depth              = m_current_deps.has_depth;
    pass->depth_read_only        = m_current_deps.depth_read_only;
    pass->depth_slot             = m_current_deps.depth_slot;
    std::memcpy(pass->color_slots, m_current_deps.color_slots, sizeof(pass->color_slots));

    m_graph.m_passes.push_back(pass);
    m_graph.fold_pass_into_fingerprint(*pass, name);
    m_current_deps.reset();
}

void RGBuilder::PassDependencies::reset()
{
    texture_reads.clear();
    buffer_reads.clear();
    texture_writes.clear();
    buffer_writes.clear();
    storage_buffer_reads.clear();
    storage_buffer_writes.clear();
    storage_texture_reads.clear();
    storage_texture_writes.clear();
    for (auto& s : color_slots)
    {
        s            = {};
        s.texture_id = k_rg_invalid_id;
    }
    depth_slot      = {};
    num_color_slots = 0;
    has_depth       = false;
    depth_read_only = false;
}

} // namespace Ignis
