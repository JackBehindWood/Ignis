#include "igpch.h"
#include "AtmosphereSun.h"
#include "Ignis/Scene/Components/Components.h"

namespace Ignis
{

bool has_atmosphere(const Scene& scene)
{
    const auto skies = scene.registry().view<const SkyComponent>();
    return !skies.empty() && skies.get<const SkyComponent>(skies.front()).type == SkyType::Atmosphere;
}

entt::entity find_atmosphere_sun(const Scene& scene)
{
    entt::entity sun       = entt::null;
    bool         ticked    = false;
    float        luminance = 0.0f;
    uint64_t     id        = 0;
    for (const auto [e, light, identity] :
         scene.registry().view<const DirectionalLightComponent, const IDComponent>().each())
    {
        const float candidate =
            light.intensity * (0.2126f * light.color.x + 0.7152f * light.color.y + 0.0722f * light.color.z);
        // Ties go to the lower id, so a reload does not change the sun.
        const auto uuid   = static_cast<uint64_t>(identity.id);
        const bool better = sun == entt::null || (light.atmosphere_sun != ticked
                                                      ? light.atmosphere_sun
                                                      : candidate > luminance || (candidate == luminance && uuid < id));
        if (better)
        {
            sun       = e;
            ticked    = light.atmosphere_sun;
            luminance = candidate;
            id        = uuid;
        }
    }
    return sun;
}

} // namespace Ignis
