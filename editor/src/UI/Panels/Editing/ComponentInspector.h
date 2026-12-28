#pragma once

#include "Editing/ComponentEdits.h"
#include <Ignis/Reflection/TypeInfo.h>
#include <Ignis/Scene/Entity.h>

namespace Ignis
{

class CommandDispatcher;
struct SceneEditorContext;

// Draws an entity's components from their reflected types and records what the user changes.
class ComponentInspector
{
public:
    explicit ComponentInspector(SceneEditorContext& context)
        : m_context(context)
    {
    }

    void draw(Scene& scene, Entity entity, CommandDispatcher& dispatcher, bool playing);

private:
    SceneEditorContext& m_context;

    void draw_name(Entity entity);
    void draw_section(Entity entity, const Reflect::TypeInfo& type, CommandDispatcher& dispatcher);

    ComponentEdits m_edits;
    // Set while playing: what a script is cannot change under a running scene.
    bool m_locked = false;
};

} // namespace Ignis
