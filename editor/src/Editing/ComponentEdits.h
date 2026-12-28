#pragma once

#include "Commands/ComponentStateCmd.h"

namespace Ignis
{

// Changes noticed while drawing, held until the drag ends so that it is one step of history.
class ComponentEdits
{
public:
    void track(Entity entity, const Reflect::TypeInfo& type, Optional<String> before);
    void flush(Scene& scene, CommandDispatcher& dispatcher);

private:
    struct PendingEdit
    {
        UUID                     entity;
        const Reflect::TypeInfo* type;
        Optional<String>         before;
    };

    Vector<PendingEdit> m_pending;
};

} // namespace Ignis
