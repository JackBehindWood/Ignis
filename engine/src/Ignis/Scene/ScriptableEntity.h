#pragma once

#include "Ignis/Scene/Entity.h"

namespace Ignis
{

// TODO: Add more functionality to this class and make it more useful. For example, add a way to get the scene from the
// scriptable entity, or add a way to get the entity's transform component (or move the entity), or add a way to get the
// entity's name component, etc.
class ScriptableEntity
{
public:
    virtual ~ScriptableEntity() = default;

    virtual void create()
    {
    }
    virtual void destroy()
    {
    }
    virtual void update(float ts)
    {
    }

    template <typename T>
    inline T& get_component()
    {
        return m_entity.get_component<T>();
    }

    template <typename T>
    inline const T& get_component() const
    {
        return m_entity.get_component<T>();
    }

    template <typename T>
    inline bool has_component() const
    {
        return m_entity.has_component<T>();
    }

protected:
    Entity m_entity;
    friend class Scene;
};

} // namespace Ignis
