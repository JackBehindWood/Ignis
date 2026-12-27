#pragma once

#include "Ignis/Scene/ScriptableEntity.h"

namespace YAML
{
class Emitter;
class Node;
} // namespace YAML

namespace Ignis
{

IG_CLASS(Component)
struct ScriptComponent
{
    IG_PROPERTY(Edit, Save)
    String script_class;

    UniquePtr<ScriptableEntity> instance; // runtime-only, not serialized
    // The saved property values as YAML, kept even when the script class is not registered.
    String saved_properties;

    static constexpr const char* k_reflect_key = "properties";
    static void                  reflect_save(const ScriptComponent& component, YAML::Emitter& out);
    static void                  reflect_loaded(Entity& entity, ScriptComponent& component, const YAML::Node& node);
};

} // namespace Ignis
