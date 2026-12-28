#pragma once

#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>

namespace Ignis
{

// Play runs a copy of the edit scene, which Stop throws away. The selection follows by UUID.
class PlaySession
{
public:
    explicit PlaySession(Scene& edit)
        : m_edit(edit)
    {
    }

    Scene& scene()
    {
        return m_play ? *m_play : m_edit;
    }
    bool playing() const
    {
        return static_cast<bool>(m_play);
    }
    void start(Entity& selected);
    void stop(Entity& selected);

private:
    Scene&           m_edit;
    UniquePtr<Scene> m_play;
};

} // namespace Ignis
