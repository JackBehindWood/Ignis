#pragma once

#include "Editing/ComponentClipboard.h"
#include "Editing/ComponentDefaults.h"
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

    enum class Action : uint8_t
    {
        Reset,
        Copy,
        Paste,
        Remove
    };

    struct Request
    {
        const Reflect::TypeInfo* type;
        Action                   action;
    };

    void          draw_name(Entity entity);
    void          draw_search();
    void          draw_section(Entity entity, const Reflect::TypeInfo& type, CommandDispatcher& dispatcher);
    void          draw_menu(const Reflect::TypeInfo& type);
    void          apply(Scene& scene, Entity entity, const Request& request, CommandDispatcher& dispatcher);
    const String& defaults_of(const Reflect::TypeInfo& type);

    ComponentEdits     m_edits;
    ComponentClipboard m_clipboard;
    PropertyFilter     m_filter;
    // Run after the sections are drawn, so it is not also recorded as an edit.
    Optional<Request>                              m_request;
    UnorderedMap<const Reflect::TypeInfo*, String> m_defaults;
    // Set while playing: what a script is cannot change under a running scene.
    bool m_locked = false;
};

} // namespace Ignis
