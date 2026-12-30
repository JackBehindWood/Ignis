#pragma once

#include <Ignis/Foundation/Vector.h>
#include <Ignis/Rendering/GRI/GRIDefinitions.h>
#include <Ignis/Rendering/GRI/GRIResource.h>

namespace Ignis
{

// What a pass must wait for. Producer and consumer are positions in execution order.
struct RGBarrier
{
    GRIResource*   resource;
    GRIAccessFlags old_access;
    GRIAccessFlags new_access;
    uint16_t       producer;
    uint16_t       consumer;
};

// Follows each resource's last access over passes given in execution order.
class RGHazardTracker
{
public:
    // Appends to `out` what this access of the pass has to wait for.
    void access(GRIResource* resource, GRIAccessFlags flags, uint16_t pass, Vector<RGBarrier>& out);
    // Forgets every access, keeping the storage for the next frame.
    void reset()
    {
        m_states.clear();
    }

private:
    struct State
    {
        GRIResource*   resource;
        GRIAccessFlags write  = GRIAccessFlags::None;
        GRIAccessFlags read   = GRIAccessFlags::None;
        uint16_t       writer = 0;
        uint16_t       reader = 0;
    };

    Vector<State> m_states;
};

} // namespace Ignis
