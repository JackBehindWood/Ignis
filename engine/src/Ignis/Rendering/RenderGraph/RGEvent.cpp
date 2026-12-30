#include "igpch.h"
#include "RGEvent.h"
#include "RGBuilder.h"

namespace Ignis
{

RGEventScope::RGEventScope(RGBuilder& builder, const char* name)
    : m_builder(builder)
{
    m_builder.push_event(name);
}

RGEventScope::~RGEventScope()
{
    m_builder.pop_event();
}

} // namespace Ignis
