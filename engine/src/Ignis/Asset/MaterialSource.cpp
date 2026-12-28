#include "igpch.h"
#include "MaterialSource.h"
#include "Ignis/Math/Photometry.h"

#include "Ignis/Foundation/YamlStream.h"

namespace Ignis
{

namespace
{

constexpr const char* k_alpha_modes[] = {"opaque", "mask", "blend"};

void read_colour(const YAML::Node& node, Math::LinearColour& out)
{
    if (node && node.IsSequence() && node.size() == 4)
    {
        for (uint32_t i = 0; i < 4; ++i)
        {
            out.data[i] = node[i].as<float>();
        }
    }
}

void write_colour(YAML::Emitter& out, const char* key, const Math::LinearColour& c)
{
    out << YAML::Key << key << YAML::Value << YAML::Flow << YAML::BeginSeq << c.r << c.g << c.b << c.a << YAML::EndSeq;
}

template <typename T>
void read_value(const YAML::Node& root, const char* key, T& out)
{
    if (const YAML::Node node = root[key])
    {
        out = node.as<T>();
    }
}

void read_id(const YAML::Node& root, const char* key, AssetID& out)
{
    if (const YAML::Node node = root[key])
    {
        out = AssetID(node.as<uint64_t>());
    }
}

void write_id(YAML::Emitter& out, const char* key, AssetID id)
{
    if (id)
    {
        out << YAML::Key << key << YAML::Value << static_cast<uint64_t>(id);
    }
}

} // namespace

bool read_material_source(const Path& path, MaterialDesc& out)
{
    const YamlReader reader(path);
    if (!reader.is_open() || !reader.root_node().IsMap() || !reader.root_node()["shader"])
    {
        return false;
    }

    const YAML::Node& root = reader.root_node();
    MaterialDesc      desc;
    try
    {
        read_value(root, "shader", desc.shader);
        read_value(root, "vertex_layout", desc.vertex_layout);
        read_value(root, "two_sided", desc.two_sided);
        read_value(root, "alpha_cutoff", desc.alpha_cutoff);
        // Version 1 files held emissive as a unitless factor.
        const bool old          = !root["version"];
        desc.emissive_intensity = old ? 1.0f : desc.emissive_intensity;
        read_value(root, "emissive_intensity", desc.emissive_intensity);
        if (old)
        {
            desc.emissive_intensity = Photometry::legacy_nits(desc.emissive_intensity);
        }
        read_value(root, "roughness_factor", desc.roughness_factor);
        read_value(root, "metallic_factor", desc.metallic_factor);
        read_colour(root["albedo_colour"], desc.albedo_colour);
        read_colour(root["emissive_colour"], desc.emissive_colour);
        if (const YAML::Node node = root["alpha_mode"])
        {
            const String mode  = node.as<String>();
            const auto*  found = std::find(std::begin(k_alpha_modes), std::end(k_alpha_modes), mode);
            if (found == std::end(k_alpha_modes))
            {
                return false;
            }
            desc.alpha_mode = static_cast<AlphaMode>(found - std::begin(k_alpha_modes));
        }
        read_id(root, "albedo_tex", desc.albedo_tex);
        read_id(root, "normal_tex", desc.normal_tex);
        read_id(root, "roughness_tex", desc.roughness_tex);
        read_id(root, "metallic_tex", desc.metallic_tex);
        read_id(root, "ao_tex", desc.ao_tex);
        read_id(root, "emissive_tex", desc.emissive_tex);
        open_unsaved_factors(desc, static_cast<bool>(root["roughness_factor"]),
                             static_cast<bool>(root["metallic_factor"]));
    }
    catch (const YAML::Exception&)
    {
        return false;
    }

    out = std::move(desc);
    return true;
}

bool write_material_source(const Path& path, const MaterialDesc& desc)
{
    YamlWriter     writer;
    YAML::Emitter& out = writer.emitter();

    writer.set("version", 2);
    writer.set("shader", desc.shader);
    writer.set("vertex_layout", desc.vertex_layout);
    writer.set("alpha_mode", String(k_alpha_modes[static_cast<size_t>(desc.alpha_mode)]));
    writer.set("alpha_cutoff", desc.alpha_cutoff);
    writer.set("two_sided", desc.two_sided);
    write_colour(out, "albedo_colour", desc.albedo_colour);
    write_colour(out, "emissive_colour", desc.emissive_colour);
    writer.set("emissive_intensity", desc.emissive_intensity);
    writer.set("roughness_factor", desc.roughness_factor);
    writer.set("metallic_factor", desc.metallic_factor);
    write_id(out, "albedo_tex", desc.albedo_tex);
    write_id(out, "normal_tex", desc.normal_tex);
    write_id(out, "roughness_tex", desc.roughness_tex);
    write_id(out, "metallic_tex", desc.metallic_tex);
    write_id(out, "ao_tex", desc.ao_tex);
    write_id(out, "emissive_tex", desc.emissive_tex);

    return writer.write(path);
}

} // namespace Ignis
