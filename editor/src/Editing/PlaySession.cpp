#include <Ignis.h>
#include "Editing/PlaySession.h"

#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneSerializer.h>

namespace Ignis
{

namespace
{
UUID id_of(Entity entity)
{
    return entity.is_valid() ? entity.get_component<IDComponent>().id : UUID{};
}

Entity find(Scene& scene, UUID id)
{
    return id != UUID{} ? scene.find_entity(id) : Entity{};
}
} // namespace

void PlaySession::start(Entity& selected)
{
    if (m_play)
    {
        return;
    }
    const UUID id = id_of(selected);
    m_play        = SceneSerializer::clone(m_edit);
    // Not part of what is saved, which is all a clone takes; its entities keep their ids.
    m_play->set_probe_cubes(m_edit.probe_cubes());
    m_play->set_probe_volumes(m_edit.probe_volumes());
    m_play->start_scripts();
    selected = find(*m_play, id);
}

void PlaySession::stop(Entity& selected)
{
    if (!m_play)
    {
        return;
    }
    const UUID id = id_of(selected);
    m_play->stop_scripts();
    selected = find(m_edit, id);
    m_play.reset();
}

} // namespace Ignis
