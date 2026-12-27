#include "igpch.h"
#include "SceneSerializer.h"
#include "Scene.h"
#include "Entity.h"
#include "UnknownData.h"
#include "Ignis/Reflection/Serialize.h"
#include "Ignis/Reflection/TypeRegistry.h"
#include "Components/Components.h"
#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Foundation/YamlStream.h"

namespace Ignis
{

namespace
{

void save_unknown(const Vector<UnknownEntry>& entries, YAML::Emitter& out)
{
    for (const UnknownEntry& entry : entries)
    {
        out << YAML::Key << entry.key << YAML::Value << YAML::Load(entry.yaml);
    }
}

void load_component(Entity& e, const String& key, const YAML::Node& node, UnknownData& unknown)
{
    const Reflect::TypeInfo* type = Reflect::TypeRegistry::find(key, Reflect::TypeKind::Component);
    if (!type)
    {
        IG_CORE_WARN("SceneSerializer: unknown component '{}' is kept as it is", key);
        unknown.components.push_back({key, YAML::Dump(node)});
        return;
    }

    const Reflect::ComponentOps& ops = *type->component;
    if (ops.has(e))
    {
        IG_CORE_WARN("SceneSerializer: '{}' appears twice on one entity", type->name);
        return;
    }
    ops.add(e);
    if (!node.IsMap())
    {
        return;
    }

    void* component = ops.get(e);
    Reflect::load_fields(*type, component, node);
    for (const auto& entry : node)
    {
        const String field = entry.first.as<std::string>();
        if (!Reflect::has_field(*type, field) && !(ops.extra_key && field == ops.extra_key))
        {
            unknown.fields[type->name].push_back({field, YAML::Dump(entry.second)});
        }
    }
    if (ops.loaded)
    {
        ops.loaded(e, component, node);
    }
    if (StringView(type->name) == "MaterialComponent")
    {
        open_unsaved_factors(*static_cast<MaterialComponent*>(component), static_cast<bool>(node["roughness_factor"]),
                             static_cast<bool>(node["metallic_factor"]));
    }
}

} // namespace

void SceneSerializer::serialize(const Scene& scene, const Path& path)
{
    YamlWriter writer;
    writer.begin_map("scene");
    writer.begin_sequence("entities");

    YAML::Emitter& out = writer.emitter();

    // EnTT iterates newest first; walk backwards so entities keep their order across save and load.
    auto& entities = const_cast<Scene&>(scene).registry().storage<entt::entity>();
    for (auto it = entities.rbegin(); it != entities.rend(); ++it)
    {
        Entity e(*it, const_cast<Scene*>(&scene));
        if (!e.is_valid())
        {
            continue;
        }

        out << YAML::BeginMap;
        out << YAML::Key << "components" << YAML::Value << YAML::BeginMap;

        const UnknownData* unknown = e.has_component<UnknownData>() ? &e.get_component<UnknownData>() : nullptr;

        for (const Reflect::TypeInfo* type : Reflect::TypeRegistry::of_kind(Reflect::TypeKind::Component))
        {
            const Reflect::ComponentOps& ops = *type->component;
            if (!ops.has(e))
            {
                continue;
            }

            const void* component = ops.get(e);
            out << YAML::Key << type->name << YAML::Value << YAML::BeginMap;
            Reflect::save_fields(*type, component, out);
            if (ops.save_extra)
            {
                ops.save_extra(component, out);
            }
            if (unknown)
            {
                if (const auto it = unknown->fields.find(type->name); it != unknown->fields.end())
                {
                    save_unknown(it->second, out);
                }
            }
            out << YAML::EndMap;
        }

        if (unknown)
        {
            save_unknown(unknown->components, out);
        }

        out << YAML::EndMap;
        out << YAML::EndMap;
    }

    writer.end_sequence();
    writer.end_map();
    writer.write(path);
}

bool SceneSerializer::deserialize(Scene& scene, const Path& path)
{
    YamlReader reader(path);
    if (!reader.is_open())
    {
        IG_CORE_ERROR("SceneSerializer: failed to parse '{}'", path.string());
        return false;
    }

    const YAML::Node& root       = reader.root_node();
    const YAML::Node  scene_node = root["scene"];
    if (!scene_node)
    {
        return false;
    }

    const YAML::Node entities_node = scene_node["entities"];
    if (!entities_node)
    {
        return true;
    }

    for (const auto& entity_node : entities_node)
    {
        Entity e = scene.create_entity_raw();

        const YAML::Node components_node = entity_node["components"];
        if (!components_node)
        {
            continue;
        }

        UnknownData unknown;
        for (auto it = components_node.begin(); it != components_node.end(); ++it)
        {
            load_component(e, it->first.as<std::string>(), it->second, unknown);
        }
        if (!unknown.components.empty() || !unknown.fields.empty())
        {
            e.add_component<UnknownData>(std::move(unknown));
        }
    }

    return true;
}

} // namespace Ignis
