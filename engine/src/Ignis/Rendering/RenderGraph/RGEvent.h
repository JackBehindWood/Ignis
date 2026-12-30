#pragma once

#include <Ignis/Core/Base.h>

namespace Ignis
{

class RGBuilder;

// Names the passes added while it lives, for timings and captures. Scopes nest.
class RGEventScope
{
public:
    RGEventScope(RGBuilder& builder, const char* name);
    ~RGEventScope();

    RGEventScope(const RGEventScope&)            = delete;
    RGEventScope& operator=(const RGEventScope&) = delete;

private:
    RGBuilder& m_builder;
};

} // namespace Ignis

#define IG_RG_EVENT_SCOPE(builder, name) const ::Ignis::RGEventScope IG_CONCAT(ig_rg_event_, __LINE__)(builder, name)
