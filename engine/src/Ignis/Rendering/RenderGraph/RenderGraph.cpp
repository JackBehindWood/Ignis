#include "igpch.h"
#include "RenderGraph.h"
#include <Ignis/Rendering/GRI/GRI.h>

namespace Ignis
{

static constexpr uint64_t fnv1a_64(const char* data, size_t size)
{
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < size; ++i)
    {
        h = (h ^ static_cast<uint8_t>(data[i])) * 1099511628211ULL;
    }
    return h;
}

// Barrier helpers — map virtual resource access to GRIAccessFlags.

static GRIAccessFlags get_buffer_access(const RGPassBase& pass, uint16_t bid, GRIBufferUsage usage)
{
    if (pass.pass_type == RGPassType::Compute)
    {
        for (uint16_t id : pass.storage_buffer_writes)
        {
            if (id == bid)
            {
                return GRIAccessFlags::ComputeWrite;
            }
        }
        for (uint16_t id : pass.storage_buffer_reads)
        {
            if (id == bid)
            {
                return GRIAccessFlags::ComputeRead;
            }
        }
    }
    for (uint16_t id : pass.buffer_reads)
    {
        if (id == bid)
        {
            return has_flag(usage, GRIBufferUsage::IndirectBuffer) ? GRIAccessFlags::IndirectCommandRead
                                                                   : GRIAccessFlags::ComputeRead;
        }
    }
    for (uint16_t id : pass.buffer_writes)
    {
        if (id == bid)
        {
            return GRIAccessFlags::ComputeWrite;
        }
    }
    return GRIAccessFlags::None;
}

static GRIAccessFlags get_texture_access(const RGPassBase& pass, uint16_t tid)
{
    if (pass.pass_type == RGPassType::Compute)
    {
        for (uint16_t id : pass.storage_texture_writes)
        {
            if (id == tid)
            {
                return GRIAccessFlags::ComputeWrite;
            }
        }
        for (uint16_t id : pass.storage_texture_reads)
        {
            if (id == tid)
            {
                return GRIAccessFlags::ComputeRead;
            }
        }
    }
    for (uint16_t id : pass.texture_reads)
    {
        if (id == tid)
        {
            return GRIAccessFlags::GraphicsShaderRead;
        }
    }
    for (uint32_t s = 0; s < pass.num_color_slots; ++s)
    {
        if (pass.color_slots[s].texture_id == tid)
        {
            return GRIAccessFlags::RenderTarget;
        }
    }
    if (pass.has_depth && pass.depth_slot.texture_id == tid)
    {
        return pass.depth_read_only ? GRIAccessFlags::GraphicsShaderRead : GRIAccessFlags::DepthStencilWrite;
    }
    for (uint16_t id : pass.texture_writes)
    {
        if (id == tid)
        {
            return GRIAccessFlags::ComputeWrite;
        }
    }
    return GRIAccessFlags::None;
}

RenderGraph::RenderGraph(size_t arena_size)
    : m_arena(arena_size)
{
}

RenderGraph::~RenderGraph()
{
    for (RGPassBase* pass : m_passes)
    {
        pass->run_destructor();
    }
}

// --- Public API ---

void RenderGraph::reset()
{
    m_pool.begin_frame(m_frame_index++);

    for (RGPassBase* pass : m_passes)
    {
        if (pass)
        {
            pass->run_destructor();
        }
    }

    m_arena.soft_reset();

    m_passes.clear();
    m_textures.clear();
    m_buffers.clear();
    m_resolved_tex.clear();
    m_resolved_buf.clear();
    m_sorted_passes.clear();
    m_sorted_barriers.clear();
    m_current_fingerprint = 0;
}

const char* RenderGraph::intern_string(const char* src)
{
    if (!src)
    {
        return nullptr;
    }
    size_t len  = strlen(src);
    char*  copy = static_cast<char*>(m_arena.allocate(len + 1));
    std::memcpy(copy, src, len + 1);
    return copy;
}

// --- Resource Registration ---

RGTextureHandle RenderGraph::register_texture(RGInternal::VirtualTexture&& vt)
{
    IG_CORE_ASSERT(m_textures.size() < k_rg_invalid_id, "Virtual texture table full");
    RGTextureHandle h;
    h.id = static_cast<uint16_t>(m_textures.size());
    m_textures.push_back(std::move(vt));
    return h;
}

RGInternal::VirtualTexture& RenderGraph::get_virtual_texture(uint16_t id)
{
    IG_CORE_ASSERT(id < (uint16_t)m_textures.size(), "Texture id out of range");
    return m_textures[id];
}

const RGInternal::VirtualTexture& RenderGraph::get_virtual_texture(uint16_t id) const
{
    IG_CORE_ASSERT(id < (uint16_t)m_textures.size(), "Texture id out of range");
    return m_textures[id];
}

RGBufferHandle RenderGraph::register_buffer(RGInternal::VirtualBuffer&& vb)
{
    IG_CORE_ASSERT(m_buffers.size() < k_rg_invalid_id, "Virtual buffer table full");
    RGBufferHandle h;
    h.id = static_cast<uint16_t>(m_buffers.size());
    m_buffers.push_back(std::move(vb));
    return h;
}

RGInternal::VirtualBuffer& RenderGraph::get_virtual_buffer(uint16_t id)
{
    IG_CORE_ASSERT(id < (uint16_t)m_buffers.size(), "Buffer id out of range");
    return m_buffers[id];
}

const RGInternal::VirtualBuffer& RenderGraph::get_virtual_buffer(uint16_t id) const
{
    IG_CORE_ASSERT(id < (uint16_t)m_buffers.size(), "Buffer id out of range");
    return m_buffers[id];
}

// --- Fingerprinting ---

void RenderGraph::fold_pass_into_fingerprint(const RGPassBase& pass, const char* name)
{
    uint64_t h = fnv1a_64(name, strlen(name));
    h ^= static_cast<uint64_t>(pass.num_color_slots) * 2654435761ULL;
    h ^= static_cast<uint64_t>(pass.has_depth) * 2246822519ULL;
    h ^= static_cast<uint64_t>(pass.pass_type == RGPassType::Compute) * 1597334677ULL;
    h ^= static_cast<uint64_t>(pass.texture_reads.size()) << 8;
    h ^= static_cast<uint64_t>(pass.buffer_reads.size()) << 16;
    h ^= static_cast<uint64_t>(pass.texture_writes.size()) << 24;
    h ^= static_cast<uint64_t>(pass.buffer_writes.size()) << 32;
    h ^= static_cast<uint64_t>(pass.storage_buffer_reads.size()) << 40;
    h ^= static_cast<uint64_t>(pass.storage_buffer_writes.size()) << 48;
    m_current_fingerprint ^= h;
}

// --- Compilation ---

void RenderGraph::compile()
{
    const uint16_t           n = static_cast<uint16_t>(m_passes.size());
    Vector<Vector<uint16_t>> waw_preds(n);
    // Order only, without keeping a pass alive: a read's writer, and the reads a later write waits for.
    Vector<Vector<uint16_t>>         order_preds(n);
    Vector<Vector<uint16_t>>         readers(m_textures.size());
    Vector<Pair<uint16_t, uint16_t>> early_reads; // pass, texture: read before any writer was declared
    Vector<Vector<uint16_t>>         buffer_readers(m_buffers.size());
    Vector<Pair<uint16_t, uint16_t>> early_buffer_reads;

    // Phase 1: Stamp writer_pass_idx; record each texture access against the writers declared before it.
    for (uint16_t pass_idx = 0; pass_idx < n; ++pass_idx)
    {
        const RGPassBase& p = *m_passes[pass_idx];

        auto read_tex = [&](uint16_t tid)
        {
            if (tid == k_rg_invalid_id)
            {
                return;
            }
            const uint16_t writer = m_textures[tid].writer_pass_idx;
            if (writer == k_rg_invalid_id)
            {
                early_reads.push_back({pass_idx, tid});
                return;
            }
            order_preds[pass_idx].push_back(writer);
            readers[tid].push_back(pass_idx);
        };

        auto stamp_tex = [&](uint16_t tid)
        {
            if (tid == k_rg_invalid_id)
            {
                return;
            }
            uint16_t prev = m_textures[tid].writer_pass_idx;
            if (prev != k_rg_invalid_id)
            {
                waw_preds[pass_idx].push_back(prev);
            }
            for (uint16_t reader : readers[tid])
            {
                order_preds[pass_idx].push_back(reader);
            }
            readers[tid].clear();
            m_textures[tid].writer_pass_idx = pass_idx;
        };

        for (uint16_t trid : p.texture_reads)
        {
            read_tex(trid);
        }
        for (uint16_t trid : p.storage_texture_reads)
        {
            read_tex(trid);
        }
        if (p.has_depth && p.depth_read_only)
        {
            read_tex(p.depth_slot.texture_id);
        }

        for (uint32_t s = 0; s < p.num_color_slots; ++s)
        {
            stamp_tex(p.color_slots[s].texture_id);
        }

        if (p.has_depth && !p.depth_read_only)
        {
            stamp_tex(p.depth_slot.texture_id);
        }

        for (uint16_t twid : p.texture_writes)
        {
            stamp_tex(twid);
        }
        for (uint16_t twid : p.storage_texture_writes)
        {
            stamp_tex(twid);
        }

        auto read_buf = [&](uint16_t bid)
        {
            const uint16_t writer = m_buffers[bid].writer_pass_idx;
            if (writer == k_rg_invalid_id)
            {
                early_buffer_reads.push_back({pass_idx, bid});
                return;
            }
            order_preds[pass_idx].push_back(writer);
            buffer_readers[bid].push_back(pass_idx);
        };

        auto stamp_buf = [&](uint16_t bid)
        {
            const uint16_t prev = m_buffers[bid].writer_pass_idx;
            if (prev != k_rg_invalid_id && prev != pass_idx)
            {
                waw_preds[pass_idx].push_back(prev);
            }
            for (uint16_t reader : buffer_readers[bid])
            {
                if (reader != pass_idx)
                {
                    order_preds[pass_idx].push_back(reader);
                }
            }
            buffer_readers[bid].clear();
            m_buffers[bid].writer_pass_idx = pass_idx;
        };

        for (uint16_t bid : p.buffer_reads)
        {
            read_buf(bid);
        }
        for (uint16_t bid : p.storage_buffer_reads)
        {
            read_buf(bid);
        }
        for (uint16_t bid : p.buffer_writes)
        {
            stamp_buf(bid);
        }
        for (uint16_t bid : p.storage_buffer_writes)
        {
            stamp_buf(bid);
        }
    }

    for (const auto& [pass_idx, bid] : early_buffer_reads)
    {
        const uint16_t writer = m_buffers[bid].writer_pass_idx;
        if (writer != k_rg_invalid_id && writer != pass_idx)
        {
            order_preds[pass_idx].push_back(writer);
        }
    }

    // A read declared before every writer sees the finished texture.
    for (const auto& [pass_idx, tid] : early_reads)
    {
        if (m_textures[tid].writer_pass_idx != k_rg_invalid_id)
        {
            order_preds[pass_idx].push_back(m_textures[tid].writer_pass_idx);
        }
    }

    // Phase 2: Reverse BFS from imported (root) resources → mark live passes.
    Vector<uint8_t>  pass_live(m_passes.size(), 0);
    Vector<uint16_t> tex_queue;
    Vector<uint16_t> buf_queue;
    Vector<uint16_t> waw_queue;

    for (uint16_t tid = 0; tid < (uint16_t)m_textures.size(); ++tid)
    {
        if (m_textures[tid].is_imported)
        {
            tex_queue.push_back(tid);
        }
    }

    for (uint16_t bid = 0; bid < (uint16_t)m_buffers.size(); ++bid)
    {
        if (m_buffers[bid].is_imported)
        {
            buf_queue.push_back(bid);
        }
    }

    auto try_mark_pass = [&](uint16_t writer)
    {
        if (writer == k_rg_invalid_id || pass_live[writer])
        {
            return;
        }
        pass_live[writer] = 1;
        for (uint16_t rtid : m_passes[writer]->texture_reads)
        {
            tex_queue.push_back(rtid);
        }
        for (uint16_t rbid : m_passes[writer]->buffer_reads)
        {
            buf_queue.push_back(rbid);
        }
        for (uint16_t srbid : m_passes[writer]->storage_buffer_reads)
        {
            buf_queue.push_back(srbid);
        }
        for (uint16_t srtid : m_passes[writer]->storage_texture_reads)
        {
            tex_queue.push_back(srtid);
        }
        if (m_passes[writer]->has_depth && m_passes[writer]->depth_read_only)
        {
            tex_queue.push_back(m_passes[writer]->depth_slot.texture_id);
        }
        for (uint16_t pred : waw_preds[writer])
        {
            waw_queue.push_back(pred);
        }
    };

    while (!tex_queue.empty() || !buf_queue.empty() || !waw_queue.empty())
    {
        while (!tex_queue.empty())
        {
            uint16_t tid = tex_queue.back();
            tex_queue.pop_back();
            try_mark_pass(m_textures[tid].writer_pass_idx);
        }
        while (!buf_queue.empty())
        {
            uint16_t bid = buf_queue.back();
            buf_queue.pop_back();
            try_mark_pass(m_buffers[bid].writer_pass_idx);
        }
        while (!waw_queue.empty())
        {
            uint16_t pred = waw_queue.back();
            waw_queue.pop_back();
            try_mark_pass(pred);
        }
    }

    // Phase 3: Stamp is_culled.
    for (size_t i = 0; i < m_passes.size(); ++i)
    {
        m_passes[i]->is_culled = !pass_live[i];
    }

#if defined(IG_DEBUG)
    for (const auto& [pass_idx, tid] : early_reads)
    {
        const uint16_t w = m_textures[tid].writer_pass_idx;
        IG_CORE_ASSERT(m_passes[pass_idx]->is_culled || m_textures[tid].is_imported || w == k_rg_invalid_id ||
                           w == pass_idx,
                       "RenderGraph: pass reads a texture whose producer is declared after it");
    }
    for (const auto& [pass_idx, bid] : early_buffer_reads)
    {
        const uint16_t w = m_buffers[bid].writer_pass_idx;
        IG_CORE_ASSERT(m_passes[pass_idx]->is_culled || m_buffers[bid].is_imported || w == k_rg_invalid_id ||
                           w == pass_idx,
                       "RenderGraph: pass reads a buffer whose producer is declared after it");
    }
#endif

    // Phase 4: Kahn's BFS topological sort over non-culled passes.
    {
        Vector<uint32_t>         in_degree(n, 0);
        Vector<Vector<uint16_t>> successors(n);
        uint16_t                 live_count = 0;

        for (uint16_t i = 0; i < n; ++i)
        {
            if (m_passes[i]->is_culled)
            {
                continue;
            }
            ++live_count;

            auto add_edge = [&](uint16_t writer)
            {
                if (writer == k_rg_invalid_id || m_passes[writer]->is_culled || writer == i)
                {
                    return;
                }
                for (uint16_t s : successors[writer])
                {
                    if (s == i)
                    {
                        return;
                    }
                }
                successors[writer].push_back(i);
                ++in_degree[i];
            };

            for (uint16_t pred : waw_preds[i])
            {
                add_edge(pred);
            }
            for (uint16_t pred : order_preds[i])
            {
                add_edge(pred);
            }
        }

        Deque<uint16_t> q;
        for (uint16_t i = 0; i < n; ++i)
        {
            if (!m_passes[i]->is_culled && in_degree[i] == 0)
            {
                q.push_back(i);
            }
        }

        m_sorted_passes.reserve(live_count);
        while (!q.empty())
        {
            // A ready pass that can stay in the last one's encoder goes first; otherwise first in, first out.
            auto next = q.begin();
            if (!m_sorted_passes.empty())
            {
                const RGPassBase& last = *m_passes[m_sorted_passes.back()];
                next =
                    std::find_if(q.begin(), q.end(), [&](uint16_t i) { return continues_targets(last, *m_passes[i]); });
                if (next == q.end())
                {
                    next = q.begin();
                }
            }
            const uint16_t idx = *next;
            q.erase(next);
            m_sorted_passes.push_back(idx);
            for (uint16_t succ : successors[idx])
            {
                if (--in_degree[succ] == 0)
                {
                    q.push_back(succ);
                }
            }
        }

        IG_CORE_ASSERT(m_sorted_passes.size() == live_count, "RenderGraph: dependency cycle detected");
    }

    // Phase 5: Lifetimes of the live virtual resources, as positions in execution order: aliasing by declaration
    // order would hand one memory to two resources whenever the sort interleaves independent passes.
    for (uint16_t i = 0; i < (uint16_t)m_sorted_passes.size(); ++i)
    {
        const RGPassBase& p = *m_passes[m_sorted_passes[i]];

        auto update_tex = [&](uint16_t tid, bool is_write)
        {
            if (tid == k_rg_invalid_id)
            {
                return;
            }
            RGInternal::VirtualTexture& vt = m_textures[tid];
            if (is_write && (vt.first_used_pass == k_rg_invalid_id || i < vt.first_used_pass))
            {
                vt.first_used_pass = i;
            }
            if (vt.last_used_pass == k_rg_invalid_id || i > vt.last_used_pass)
            {
                vt.last_used_pass = i;
            }
        };

        auto update_buf = [&](uint16_t bid, bool is_write)
        {
            if (bid == k_rg_invalid_id)
            {
                return;
            }
            RGInternal::VirtualBuffer& vb = m_buffers[bid];
            if (is_write && (vb.first_used_pass == k_rg_invalid_id || i < vb.first_used_pass))
            {
                vb.first_used_pass = i;
            }
            if (vb.last_used_pass == k_rg_invalid_id || i > vb.last_used_pass)
            {
                vb.last_used_pass = i;
            }
        };

        for (uint32_t s = 0; s < p.num_color_slots; ++s)
        {
            update_tex(p.color_slots[s].texture_id, true);
        }
        if (p.has_depth)
        {
            update_tex(p.depth_slot.texture_id, !p.depth_read_only);
        }
        for (uint16_t rtid : p.texture_reads)
        {
            update_tex(rtid, false);
        }
        for (uint16_t twid : p.texture_writes)
        {
            update_tex(twid, true);
        }
        for (uint16_t rbid : p.buffer_reads)
        {
            update_buf(rbid, false);
        }
        for (uint16_t wbid : p.buffer_writes)
        {
            update_buf(wbid, true);
        }
        for (uint16_t srbid : p.storage_buffer_reads)
        {
            update_buf(srbid, false);
        }
        for (uint16_t swbid : p.storage_buffer_writes)
        {
            update_buf(swbid, true);
        }
        for (uint16_t srtid : p.storage_texture_reads)
        {
            update_tex(srtid, false);
        }
        for (uint16_t stwid : p.storage_texture_writes)
        {
            update_tex(stwid, true);
        }
    }

    // Phase 6: Pool-based physical allocation — alias where lifetimes don't overlap.
    for (size_t i = 0; i < m_textures.size(); ++i)
    {
        RGInternal::VirtualTexture& vt = m_textures[i];
        if (vt.is_imported || vt.physical)
        {
            continue;
        }

        uint16_t writer = vt.writer_pass_idx;
        if (writer == k_rg_invalid_id || m_passes[writer]->is_culled)
        {
            continue;
        }

        vt.physical = m_pool.acquire(to_gri_desc(vt.desc), vt.first_used_pass, vt.last_used_pass, m_frame_index);
    }

    for (size_t i = 0; i < m_buffers.size(); ++i)
    {
        RGInternal::VirtualBuffer& vb = m_buffers[i];
        if (vb.is_imported || vb.physical)
        {
            continue;
        }

        uint16_t writer = vb.writer_pass_idx;
        if (writer == k_rg_invalid_id || m_passes[writer]->is_culled)
        {
            continue;
        }

        vb.allow_aliasing = !has_flag(vb.desc.usage, GRIBufferUsage::IndirectBuffer);

        GRIBufferDesc desc;
        desc.size  = vb.desc.size;
        desc.usage = vb.desc.usage;
        vb.physical =
            m_pool.acquire_buffer(desc, vb.first_used_pass, vb.last_used_pass, m_frame_index, vb.allow_aliasing);
    }

    m_resolved_tex.resize(m_textures.size());
    for (uint16_t i = 0; i < (uint16_t)m_textures.size(); ++i)
    {
        m_resolved_tex[i] = m_textures[i].physical;
    }

    m_resolved_buf.resize(m_buffers.size());
    for (uint16_t i = 0; i < (uint16_t)m_buffers.size(); ++i)
    {
        m_resolved_buf[i] = m_buffers[i].physical;
    }

    // Phase 7: what each pass waits for, following every physical resource through the execution order. Aliased
    // transients share a pointer, so handing memory on is covered too.
    {
        m_sorted_barriers.assign(m_sorted_passes.size(), Vector<RGBarrier>{});
        m_hazards.reset();
        Vector<uint16_t> buffers;
        Vector<uint16_t> textures;
        const auto       once = [](Vector<uint16_t>& ids, uint16_t id)
        {
            if (id != k_rg_invalid_id && std::find(ids.begin(), ids.end(), id) == ids.end())
            {
                ids.push_back(id);
            }
        };

        for (uint16_t si = 0; si < static_cast<uint16_t>(m_sorted_passes.size()); ++si)
        {
            const RGPassBase& pass = *m_passes[m_sorted_passes[si]];
            buffers.clear();
            textures.clear();
            for (const auto* ids :
                 {&pass.storage_buffer_reads, &pass.storage_buffer_writes, &pass.buffer_reads, &pass.buffer_writes})
            {
                for (uint16_t id : *ids)
                {
                    once(buffers, id);
                }
            }
            for (const auto* ids :
                 {&pass.storage_texture_reads, &pass.storage_texture_writes, &pass.texture_reads, &pass.texture_writes})
            {
                for (uint16_t id : *ids)
                {
                    once(textures, id);
                }
            }
            for (uint32_t slot = 0; slot < pass.num_color_slots; ++slot)
            {
                once(textures, pass.color_slots[slot].texture_id);
            }
            if (pass.has_depth)
            {
                once(textures, pass.depth_slot.texture_id);
            }

            for (uint16_t id : buffers)
            {
                m_hazards.access(m_resolved_buf[id], get_buffer_access(pass, id, m_buffers[id].desc.usage), si,
                                 m_sorted_barriers[si]);
            }
            for (uint16_t id : textures)
            {
                m_hazards.access(m_resolved_tex[id], get_texture_access(pass, id), si, m_sorted_barriers[si]);
            }
        }
    }

    m_topo_cache.last_fingerprint = m_current_fingerprint;
}

GRIRenderPassInfo RenderGraph::build_pass_info(const RGPassBase& pass) const
{
    GRIRenderPassInfo info;
    info.num_explicit_colour_targets = pass.num_color_slots;

    for (uint32_t s = 0; s < pass.num_color_slots; ++s)
    {
        GRIRenderPassInfo::ColourEntry& entry = info.colour_targets[s];

        const RGInternal::AttachmentSlot& slot = pass.color_slots[s];
        if (slot.texture_id == k_rg_invalid_id)
        {
            entry.render_target = nullptr;
            continue;
        }

        entry.render_target = m_resolved_tex[slot.texture_id];
        entry.load_action   = slot.load_action;
        entry.store_action  = slot.store_action;
        entry.clear_value   = slot.clear_value;
    }

    if (pass.has_depth && pass.depth_slot.texture_id != k_rg_invalid_id)
    {
        auto& d                = info.depth_stencil_target;
        d.depth_stencil_target = m_resolved_tex[pass.depth_slot.texture_id];
        d.load_action          = pass.depth_slot.load_action;
        d.store_action         = pass.depth_slot.store_action;
        d.clear_depth          = pass.depth_slot.clear_depth;
    }

    return info;
}

} // namespace Ignis
