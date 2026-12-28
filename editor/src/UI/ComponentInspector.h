#pragma once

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

    void draw(Scene& scene, Entity entity, CommandDispatcher* dispatcher, bool playing);

    static void   add(Scene& scene, Entity entity, const Reflect::TypeInfo& type, CommandDispatcher* dispatcher);
    static bool   is_listed(const Reflect::TypeInfo& type);
    static String title(const Reflect::TypeInfo& type);

private:
    SceneEditorContext& m_context;

    struct PendingEdit
    {
        UUID                     entity;
        const Reflect::TypeInfo* type;
        Optional<String>         before;
    };

    void track(Entity entity, const Reflect::TypeInfo& type, Optional<String> before);
    void draw_name(Entity entity);
    void draw_section(Entity entity, const Reflect::TypeInfo& type, CommandDispatcher* dispatcher);

    Vector<PendingEdit> m_pending;
    // Set while playing: what a script is cannot change under a running scene.
    bool m_locked = false;
};

} // namespace Ignis
