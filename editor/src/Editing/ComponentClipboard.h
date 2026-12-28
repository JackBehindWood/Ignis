#pragma once

#include "Commands/CommandDispatcher.h"
#include <Ignis/Asset/Asset.h>
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>

namespace Ignis
{

// Back to how the inspector adds it.
void reset_component(Scene& scene, Entity entity, const Reflect::TypeInfo& type, AssetID fallback_mesh,
                     CommandDispatcher& dispatcher);
void remove_component(Scene& scene, Entity entity, const Reflect::TypeInfo& type, CommandDispatcher& dispatcher);

// The values of one component, to put into another of the same type.
class ComponentClipboard
{
public:
    void copy(Entity entity, const Reflect::TypeInfo& type);
    bool can_paste(const Reflect::TypeInfo& type) const
    {
        return !m_state.empty() && m_type == type.name;
    }
    void paste(Scene& scene, Entity entity, const Reflect::TypeInfo& type, CommandDispatcher& dispatcher) const;

private:
    String m_type;
    String m_state;
};

} // namespace Ignis
