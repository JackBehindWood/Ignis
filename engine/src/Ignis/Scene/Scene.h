#pragma once

#include "entt/entt.hpp"
#include "Ignis/Rendering/Pipeline/CameraData.h"
#include "Ignis/Core/UUID.h"
#include "Ignis/Rendering/Modules/Lux/ProbeCubes.h"
#include "Ignis/Rendering/Modules/Lux/ProbeVolumes.h"

namespace Ignis
{
class Entity;
struct ScriptComponent;

class Scene
{
public:
    Scene();
    // Changes with the whole content: nothing rendered from an earlier revision carries over.
    uint64_t revision() const
    {
        return m_revision;
    }

    // `wanted` brings a destroyed entity back under its old handle, which undo history still holds.
    Entity create_entity(StringView name = "Entity", entt::entity wanted = entt::null);
    Entity create_entity_raw(entt::entity wanted = entt::null);
    void   destroy_entity(Entity entity);
    void   clear();
    void   update(float ts);
    // Script instances exist only between these two; a loaded scene holds just their saved values.
    void   start_scripts();
    void   stop_scripts();
    Entity find_entity(UUID id);

    Optional<CameraData> get_primary_camera_data(float aspect) const;
    // Of the entity that data comes from; invalid without one.
    UUID primary_camera_id() const;

    struct EntityIterator
    {
        using StorageIt = decltype(std::declval<entt::registry>().storage<entt::entity>().begin());

        Scene*    scene;
        StorageIt it;

        Entity          operator*() const;
        EntityIterator& operator++()
        {
            ++it;
            return *this;
        }
        bool operator!=(const EntityIterator& o) const
        {
            return it != o.it;
        }
    };

    struct EntityView
    {
        Scene*         scene;
        EntityIterator begin()
        {
            auto& storage = scene->m_registry.storage<entt::entity>();
            return {scene,
                    storage.end() - static_cast<EntityIterator::StorageIt::difference_type>(storage.free_list())};
        }
        EntityIterator end()
        {
            return {scene, scene->m_registry.storage<entt::entity>().end()};
        }
    };

    EntityView get_entities()
    {
        return {this};
    }

    template <typename Func>
    void each_entity(Func&& func);

    // Of the reflection probes, once baked; not saved.
    const SharedPtr<const ProbeVolumes>& probe_volumes() const
    {
        return m_probe_volumes;
    }
    void set_probe_volumes(SharedPtr<const ProbeVolumes> volumes)
    {
        m_probe_volumes = std::move(volumes);
    }

    const SharedPtr<const ProbeCubes>& probe_cubes() const
    {
        return m_probe_cubes;
    }
    void set_probe_cubes(SharedPtr<const ProbeCubes> cubes)
    {
        m_probe_cubes = std::move(cubes);
    }

    entt::registry& registry()
    {
        return m_registry;
    }
    const entt::registry& registry() const
    {
        return m_registry;
    }

private:
    static uint64_t next_revision()
    {
        static std::atomic<uint64_t> s_next{1};
        return s_next++;
    }

    void on_script_component_added(entt::registry& registry, entt::entity handle);
    void on_script_component_removed(entt::registry& registry, entt::entity handle);

    entt::registry m_registry;
    uint64_t       m_revision = next_revision();

    SharedPtr<const ProbeCubes>   m_probe_cubes;
    SharedPtr<const ProbeVolumes> m_probe_volumes;
};

} // namespace Ignis
