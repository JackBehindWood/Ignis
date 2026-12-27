#pragma once

#include "Ignis/Foundation/Foundation.h"
#include "Ignis/Scene/Entity.h"

namespace Ignis::Reflect
{
struct TypeInfo;
} // namespace Ignis::Reflect

namespace Ignis
{

class SceneSerializer
{
public:
    void serialize(const Scene& scene, const Path& path);
    bool deserialize(Scene& scene, const Path& path);

    // Snapshots in the scene file's own layout, for undo and for play mode.
    static String save_component(Entity entity, const Reflect::TypeInfo& type);
    // Adds the component when the entity has none.
    static void   load_component(Entity entity, const Reflect::TypeInfo& type, const String& yaml);
    static String save_entity(Entity entity);
    static void   load_entity(Entity entity, const String& yaml);
    // Entities keep their handles and UUIDs. Scripts are not started.
    static UniquePtr<Scene> clone(const Scene& scene);
};

} // namespace Ignis
