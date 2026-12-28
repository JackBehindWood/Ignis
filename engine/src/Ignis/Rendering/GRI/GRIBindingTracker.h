#pragma once

#include "Ignis/Foundation/Vector.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{
// Records what has been bound since the pipeline was set, to find what a draw would read unbound.
class GRIBindingTracker
{
public:
    // Forgets every binding: another pipeline's slot does not satisfy this one's.
    void reset(const Vector<GRIRequiredBinding>* required)
    {
        m_required = required;
        m_bound.clear();
    }

    void bind(GRIBinding slot, GRIBindingKind kind, GRIShaderStage stage)
    {
        if (!is_bound(slot, kind, stage))
        {
            m_bound.push_back({slot, kind, stage});
        }
    }

    const GRIRequiredBinding* missing() const
    {
        if (!m_required)
        {
            return nullptr;
        }
        for (const GRIRequiredBinding& required : *m_required)
        {
            if (!is_bound(required.slot, required.kind, required.stage))
            {
                return &required;
            }
        }
        return nullptr;
    }

private:
    struct Bound
    {
        GRIBinding     slot;
        GRIBindingKind kind;
        GRIShaderStage stage;
    };

    bool is_bound(GRIBinding slot, GRIBindingKind kind, GRIShaderStage stage) const
    {
        for (const Bound& bound : m_bound)
        {
            if (bound.slot.set == slot.set && bound.slot.binding == slot.binding && bound.kind == kind &&
                bound.stage == stage)
            {
                return true;
            }
        }
        return false;
    }

    const Vector<GRIRequiredBinding>* m_required = nullptr;
    Vector<Bound>                     m_bound;
};
} // namespace Ignis
