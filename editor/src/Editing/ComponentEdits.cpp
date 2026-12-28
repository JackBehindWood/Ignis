#include "edpch.h"
#include "Editing/ComponentEdits.h"

namespace Ignis
{

void ComponentEdits::track(Entity entity, const Reflect::TypeInfo& type, Optional<String> before)
{
    if (snapshot_component(entity, type) == before)
    {
        return;
    }
    const UUID id      = entity.get_component<IDComponent>().id;
    const bool pending = std::ranges::any_of(m_pending, [&](const PendingEdit& edit)
                                             { return edit.entity == id && edit.type == &type; });
    if (!pending)
    {
        m_pending.push_back({id, &type, std::move(before)});
    }
}

void ComponentEdits::flush(Scene& scene, CommandDispatcher& dispatcher)
{
    for (PendingEdit& edit : m_pending)
    {
        Entity target = scene.find_entity(edit.entity);
        if (target.is_valid())
        {
            commit_component(dispatcher, scene, target, *edit.type, std::move(edit.before));
        }
    }
    m_pending.clear();
}

} // namespace Ignis
