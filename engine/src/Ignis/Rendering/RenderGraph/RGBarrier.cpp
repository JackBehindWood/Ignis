#include "igpch.h"
#include "RGBarrier.h"

namespace Ignis
{

namespace
{

bool writes(GRIAccessFlags access)
{
    return has_flag(access, GRIAccessFlags::ComputeWrite) || has_flag(access, GRIAccessFlags::RenderTarget) ||
           has_flag(access, GRIAccessFlags::DepthStencilWrite);
}

} // namespace

void RGHazardTracker::access(GRIResource* resource, GRIAccessFlags flags, uint16_t pass, Vector<RGBarrier>& out)
{
    if (!resource || flags == GRIAccessFlags::None)
    {
        return;
    }
    State* state = nullptr;
    for (State& candidate : m_states)
    {
        if (candidate.resource == resource)
        {
            state = &candidate;
            break;
        }
    }
    if (!state)
    {
        state = &m_states.emplace_back(State{resource});
    }

    if (writes(flags))
    {
        // Waiting for the reads since the last write also waits for that write.
        if (state->read != GRIAccessFlags::None)
        {
            out.push_back({resource, state->read, flags, state->reader, pass});
        }
        else if (state->write != GRIAccessFlags::None)
        {
            out.push_back({resource, state->write, flags, state->writer, pass});
        }
        state->write  = flags;
        state->writer = pass;
        state->read   = GRIAccessFlags::None;
        return;
    }
    if (state->write != GRIAccessFlags::None)
    {
        out.push_back({resource, state->write, flags, state->writer, pass});
    }
    state->read   = flags;
    state->reader = pass;
}

} // namespace Ignis
