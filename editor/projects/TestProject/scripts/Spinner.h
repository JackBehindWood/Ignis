#pragma once

#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/ScriptableEntity.h>

namespace Game
{

IG_CLASS(Script)
class Spinner : public Ignis::ScriptableEntity
{
public:
    IG_PROPERTY(Edit, Save, Tooltip = "Degrees per second")
    float speed = 45.0f;

    IG_PROPERTY(Edit, Save)
    Ignis::Math::Vec3f axis = {0.0f, 1.0f, 0.0f};

    void update(float ts) override
    {
        auto&      transform = get_component<Ignis::TransformComponent>();
        const auto step      = Ignis::Math::Quatf::from_euler(axis * Ignis::Math::radians(speed * ts));
        transform.rotation   = (step * transform.rotation).normalized();
    }
};

} // namespace Game
