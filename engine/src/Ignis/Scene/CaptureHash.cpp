#include "igpch.h"
#include "CaptureHash.h"
#include "Components/Components.h"
#include "Entity.h"
#include "SceneSerializer.h"
#include "Ignis/Reflection/Engine.gen.h"
#include "Ignis/Reflection/TypeRegistry.h"

namespace Ignis
{

namespace
{
template <typename... T>
void append(Entity entity, String& out)
{
    ((entity.has_component<T>() ? void(out += SceneSerializer::save_component(entity, Reflect::TypeOf<T>::get()))
                                : void()),
     ...);
}
} // namespace

uint64_t capture_hash(const Scene& scene)
{
    Scene&   source = const_cast<Scene&>(scene);
    uint64_t hash   = 0;
    for (const entt::entity handle : source.registry().view<IDComponent>())
    {
        Entity entity(handle, &source);
        String seen;
        append<MeshRendererComponent, MaterialComponent, TextureComponent, DirectionalLightComponent,
               PointLightComponent, SpotLightComponent, RectLightComponent, SkyComponent, FogComponent,
               IrradianceVolumeComponent>(entity, seen);
        if (seen.empty())
        {
            continue;
        }
        append<TransformComponent>(entity, seen);
        const uint64_t id = static_cast<uint64_t>(entity.get_component<IDComponent>().id);
        hash += std::hash<String>{}(std::to_string(id) + seen); // a sum, so that entity order does not count
    }
    return hash;
}

} // namespace Ignis
