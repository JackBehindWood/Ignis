#include "igpch.h"
#include "SceneSerializer.h"
#include "ProbeBakeFile.h"
#include "Ignis/Math/Photometry.h"
#include "Scene.h"
#include "Entity.h"
#include "UnknownData.h"
#include "YamlCodec.h"
#include "Ignis/Reflection/Engine.gen.h"
#include "Ignis/Reflection/Serialize.h"
#include "Ignis/Reflection/TypeRegistry.h"
#include "Components/Components.h"
#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Foundation/YamlStream.h"

namespace Ignis
{

namespace
{

constexpr int k_scene_version = 2;

void save_unknown(const Vector<UnknownEntry>& entries, YAML::Emitter& out)
{
    for (const UnknownEntry& entry : entries)
    {
        out << YAML::Key << entry.key << YAML::Value << YAML::Load(entry.yaml);
    }
}

void read_component(const Reflect::TypeInfo& type, void* component, const YAML::Node& node)
{
    Reflect::load_fields(type, component, node);
    if (type.component->loaded)
    {
        type.component->loaded(component, node);
    }
}

void write_component(const Reflect::TypeInfo& type, Entity& e, const UnknownData* unknown, YAML::Emitter& out)
{
    const void* component = type.component->get(e);
    out << YAML::BeginMap;
    Reflect::save_fields(type, component, out);
    if (type.component->save_extra)
    {
        type.component->save_extra(component, out);
    }
    if (unknown)
    {
        if (const auto it = unknown->fields.find(type.name); it != unknown->fields.end())
        {
            save_unknown(it->second, out);
        }
    }
    out << YAML::EndMap;
}

void write_entity(Entity e, YAML::Emitter& out)
{
    out << YAML::BeginMap;
    out << YAML::Key << "components" << YAML::Value << YAML::BeginMap;

    const UnknownData* unknown = e.has_component<UnknownData>() ? &e.get_component<UnknownData>() : nullptr;
    for (const Reflect::TypeInfo* type : Reflect::TypeRegistry::of_kind(Reflect::TypeKind::Component))
    {
        if (type->component->has(e))
        {
            out << YAML::Key << type->name << YAML::Value;
            write_component(*type, e, unknown, out);
        }
    }
    if (unknown)
    {
        save_unknown(unknown->components, out);
    }

    out << YAML::EndMap;
    out << YAML::EndMap;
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

    if (type->component->has(e))
    {
        IG_CORE_WARN("SceneSerializer: '{}' appears twice on one entity", type->name);
        return;
    }
    type->component->add(e);
    if (!node.IsMap())
    {
        return;
    }

    const Reflect::ComponentOps& ops       = *type->component;
    void*                        component = ops.get(e);
    read_component(*type, component, node);
    for (const auto& entry : node)
    {
        const String field = entry.first.as<std::string>();
        if (!Reflect::has_field(*type, field) && !(ops.extra_key && field == ops.extra_key))
        {
            unknown.fields[type->name].push_back({field, YAML::Dump(entry.second)});
        }
    }
    if (StringView(type->name) == "MaterialComponent")
    {
        open_unsaved_factors(*static_cast<MaterialComponent*>(component), static_cast<bool>(node["roughness_factor"]),
                             static_cast<bool>(node["metallic_factor"]));
    }
}

// Scenes used to store where a light aims in a `direction` field, which now arrives as unknown.
void aim_from_old_direction(Entity e, UnknownData& unknown)
{
    bool aimed = false;
    for (const char* light : {"DirectionalLightComponent", "SpotLightComponent"})
    {
        const auto fields = unknown.fields.find(light);
        if (fields == unknown.fields.end())
        {
            continue;
        }
        for (auto field = fields->second.begin(); field != fields->second.end(); ++field)
        {
            if (field->key != "direction")
            {
                continue;
            }
            const auto direction = YAML::Load(field->yaml).as<Math::Vec3f>();
            if (aimed)
            {
                IG_CORE_WARN("SceneSerializer: an entity has two light directions; the directional one is kept");
            }
            else if (direction.length_sq() > 0.0f)
            {
                Math::Quatf& rotation = e.get_component<TransformComponent>().rotation;
                if (Math::abs(rotation.w) < 0.9999f)
                {
                    IG_CORE_WARN("SceneSerializer: a light's direction replaces its rotation");
                }
                rotation = Math::light_rotation(direction);
                aimed    = true;
            }
            fields->second.erase(field);
            break;
        }
        if (fields->second.empty())
        {
            unknown.fields.erase(fields);
        }
    }
}

// Version 1 held unitless brightness and an exposure in stops around them.
void upgrade_from_version_1(YAML::Node components)
{
    const auto scale = [&](const char* component, const char* field, float (*convert)(float))
    {
        if (!components[component])
        {
            return;
        }
        // A missing or unreadable value was the old default of one.
        float old = 1.0f;
        if (const YAML::Node value = components[component][field])
        {
            YAML::convert<float>::decode(value, old);
        }
        components[component][field] = convert(old);
    };
    scale("DirectionalLightComponent", "intensity", Photometry::legacy_lux);
    scale("PointLightComponent", "intensity", Photometry::legacy_point_lumens);
    scale("SpotLightComponent", "intensity", Photometry::legacy_spot_lumens);
    scale("RectLightComponent", "intensity", Photometry::legacy_rect_lumens);
    scale("MaterialComponent", "emissive_intensity", Photometry::legacy_nits);
}

// One component held all of these once; each is its own now. `old` is a version 1 file, which had no bloom.
void split_post_process(YAML::Node components, bool old)
{
    const YAML::Node post = components["PostProcessComponent"];
    if (!post)
    {
        return;
    }
    const auto move = [&](const char* component, std::initializer_list<Pair<const char*, const char*>> fields)
    {
        for (const auto& [from, to] : fields)
        {
            if (post[from])
            {
                components[component][to] = YAML::Clone(post[from]);
            }
        }
    };
    float exposure = 0.0f;
    if (const YAML::Node value = post["exposure"])
    {
        YAML::convert<float>::decode(value, exposure);
    }
    components["ExposureComponent"]["ev100"] = Photometry::ev100_from_legacy_exposure(exposure);
    move("ExposureComponent", {{"ev100", "ev100"},
                               {"exposure_mode", "mode"},
                               {"compensation", "compensation"},
                               {"metering", "metering"},
                               {"min_ev100", "min_ev100"},
                               {"max_ev100", "max_ev100"},
                               {"speed_up", "speed_up"},
                               {"speed_down", "speed_down"},
                               {"low_percentile", "low_percentile"},
                               {"high_percentile", "high_percentile"}});
    move("TonemapComponent", {{"tonemapper", "tonemapper"}, {"agx_look", "agx_look"}});
    move("ColourGradingComponent", {{"temperature", "temperature"},
                                    {"tint", "tint"},
                                    {"contrast", "contrast"},
                                    {"saturation", "saturation"},
                                    {"lift", "lift"},
                                    {"gamma", "gamma"},
                                    {"gain", "gain"},
                                    {"lut", "lut"},
                                    {"lut_strength", "lut_strength"}});
    move("ShadowSettingsComponent", {{"shadow_distance", "distance"}});
    bool bloom = !old;
    if (const YAML::Node value = post["bloom"])
    {
        YAML::convert<bool>::decode(value, bloom);
    }
    if (bloom)
    {
        components["BloomComponent"] = YAML::Node(YAML::NodeType::Map);
        move("BloomComponent", {{"bloom_intensity", "intensity"}, {"bloom_scatter", "scatter"}});
    }
    float vignette = 0.0f;
    if (post["vignette"] && YAML::convert<float>::decode(post["vignette"], vignette) && vignette > 0.0f)
    {
        components["VignetteComponent"]["strength"] = vignette;
    }
    components.remove("PostProcessComponent");
}

void read_entity(Entity e, const YAML::Node& entity_node)
{
    const YAML::Node components_node = entity_node["components"];
    if (!components_node)
    {
        return;
    }

    UnknownData unknown;
    // The transform first: a light adds a default one, which must not stand in for the saved one.
    const Reflect::TypeInfo* transform = &Reflect::TypeOf<TransformComponent>::get();
    for (const bool transforms : {true, false})
    {
        for (auto it = components_node.begin(); it != components_node.end(); ++it)
        {
            const String key = it->first.as<std::string>();
            if ((Reflect::TypeRegistry::find(key, Reflect::TypeKind::Component) == transform) == transforms)
            {
                load_component(e, key, it->second, unknown);
            }
        }
    }
    aim_from_old_direction(e, unknown);
    if (!unknown.components.empty() || !unknown.fields.empty())
    {
        e.add_component<UnknownData>(std::move(unknown));
    }
}

} // namespace

void SceneSerializer::serialize(const Scene& scene, const Path& path)
{
    YamlWriter writer;
    writer.begin_map("scene");
    writer.set("version", k_scene_version);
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

        write_entity(e, out);
    }

    writer.end_sequence();
    writer.end_map();
    writer.write(path);
    save_probe_bake(scene, path);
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

    load_probe_bake(scene, path);

    const YAML::Node entities_node = scene_node["entities"];
    if (!entities_node)
    {
        return true;
    }

    const bool old = !scene_node["version"] || scene_node["version"].as<int>(1) < k_scene_version;
    for (const auto& entity_node : entities_node)
    {
        if (const YAML::Node components = entity_node["components"])
        {
            if (old)
            {
                upgrade_from_version_1(components);
            }
            split_post_process(components, old);
        }
        Entity e = scene.create_entity_raw();
        read_entity(e, entity_node);
        // Undo and references address entities by UUID, so every one needs its own.
        if (!e.has_component<IDComponent>())
        {
            e.add_component<IDComponent>();
        }
    }

    return true;
}

String SceneSerializer::save_component(Entity entity, const Reflect::TypeInfo& type)
{
    YAML::Emitter out;
    write_component(type, entity, nullptr, out);
    return out.c_str();
}

void SceneSerializer::load_component(Entity entity, const Reflect::TypeInfo& type, const String& yaml)
{
    if (!type.component->has(entity))
    {
        type.component->add(entity);
    }
    read_component(type, type.component->get(entity), YAML::Load(yaml));
}

String SceneSerializer::save_entity(Entity entity)
{
    YAML::Emitter out;
    write_entity(entity, out);
    return out.c_str();
}

void SceneSerializer::load_entity(Entity entity, const String& yaml)
{
    read_entity(entity, YAML::Load(yaml));
}

UniquePtr<Scene> SceneSerializer::clone(const Scene& scene)
{
    Scene& source   = const_cast<Scene&>(scene);
    auto   copy     = create_unique<Scene>();
    auto&  entities = source.registry().storage<entt::entity>();
    for (auto it = entities.rbegin(); it != entities.rend(); ++it)
    {
        Entity e(*it, &source);
        if (e.is_valid())
        {
            load_entity(copy->create_entity_raw(*it), save_entity(e));
        }
    }
    return copy;
}

} // namespace Ignis
