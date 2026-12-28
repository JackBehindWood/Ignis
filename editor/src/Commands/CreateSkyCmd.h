#pragma once

#include "Commands/CreateEntityCmd.h"

namespace Ignis
{

// A sky, and a sun for it when the scene has no directional light to follow. One undo step.
struct CreateSkyCmd : IReversibleCommand
{
    CreateEntityCmd sky;
    CreateEntityCmd sun;
    Optional<bool>  needs_sun; // decided on the first run, so a redo repeats it

    explicit CreateSkyCmd(Scene* s, Entity* sel = nullptr)
        : sky(s, "Sky", sel, [](Entity entity) { entity.add_component<SkyComponent>(); }),
          sun(s, "Directional Light", nullptr, make_sun)
    {
    }

    static void make_sun(Entity entity)
    {
        entity.get_component<TransformComponent>().rotation = Math::light_rotation({-0.45f, -0.65f, 0.60f});
        auto& light                                         = entity.add_component<DirectionalLightComponent>();
        light.intensity                                     = Photometry::legacy_lux(2.0f);
        light.atmosphere_sun                                = true;
    }

    void execute() override
    {
        if (!needs_sun)
        {
            needs_sun = sky.scene->registry().view<DirectionalLightComponent>().empty();
        }
        if (*needs_sun)
        {
            sun.execute();
        }
        sky.execute();
    }
    void undo() override
    {
        sky.undo();
        if (*needs_sun)
        {
            sun.undo();
        }
    }
};

} // namespace Ignis
