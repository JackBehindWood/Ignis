#include "igpch.h"
#include "AssetRegistry.h"

#include "Ignis/Foundation/YamlStream.h"

namespace Ignis
{

void AssetRegistry::register_asset(const AssetMetadata& metadata, const Path& source_key)
{
    const uint64_t key = static_cast<uint64_t>(metadata.ID);
    m_registry[key]    = metadata;
    const RuntimePathId pid(source_key.empty() ? metadata.source_path : source_key);
    m_source_index[pid] = key;
}

void AssetRegistry::remove(AssetID id)
{
    auto it = m_registry.find(static_cast<uint64_t>(id));
    if (it == m_registry.end())
    {
        IG_CORE_ERROR("AssetRegistry: attempt to remove non-existent asset {0}", static_cast<uint64_t>(id));
        return;
    }

    // O(1) erase: hash the source_path from metadata rather than scanning the index.
    m_source_index.erase(RuntimePathId(it->second.source_path));
    m_registry.erase(it);
}

const AssetMetadata* AssetRegistry::get(AssetID id) const
{
    auto it = m_registry.find(static_cast<uint64_t>(id));
    return it != m_registry.end() ? &it->second : nullptr;
}

bool AssetRegistry::contains(AssetID id) const
{
    return m_registry.count(static_cast<uint64_t>(id)) > 0;
}

void AssetRegistry::clear()
{
    m_registry.clear();
    m_source_index.clear();
}

void AssetRegistry::set_source(AssetID id, const Path& source_path)
{
    auto it = m_registry.find(static_cast<uint64_t>(id));
    if (it == m_registry.end())
    {
        return;
    }
    const auto indexed = m_source_index.find(RuntimePathId(it->second.source_path));
    if (indexed != m_source_index.end() && indexed->second == it->first)
    {
        m_source_index.erase(indexed);
    }
    it->second.source_path                     = source_path;
    m_source_index[RuntimePathId(source_path)] = it->first;
}

namespace
{

constexpr Pair<AssetType, const char*> k_persisted_types[] = {{AssetType::Mesh, "mesh"},
                                                              {AssetType::Texture2D, "texture"},
                                                              {AssetType::Material, "material"},
                                                              {AssetType::ColourLut, "colour_lut"}};

} // namespace

bool AssetRegistry::save(const Path& file, const Path& root) const
{
    Vector<Pair<String, const AssetMetadata*>> entries;
    for (const auto& [id, meta] : m_registry)
    {
        const Path relative = meta.source_path.lexically_relative(root);
        if (!relative.empty() && *relative.begin() != "..")
        {
            entries.push_back({relative.generic_string(), &meta});
        }
    }
    // Sorted, so that the file only changes where the assets did.
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    YamlWriter     writer;
    YAML::Emitter& out = writer.emitter();
    writer.begin_sequence("assets");
    for (const auto& [path, meta] : entries)
    {
        for (const auto& [type, name] : k_persisted_types)
        {
            if (meta->Type == type)
            {
                out << YAML::Flow << YAML::BeginMap;
                out << YAML::Key << "id" << YAML::Value << static_cast<uint64_t>(meta->ID);
                out << YAML::Key << "type" << YAML::Value << name;
                out << YAML::Key << "path" << YAML::Value << path;
                out << YAML::EndMap;
            }
        }
    }
    writer.end_sequence();
    return writer.write(file);
}

Vector<AssetMetadata> AssetRegistry::read(const Path& file, const Path& root)
{
    Vector<AssetMetadata> result;
    if (!Filesystem::exists(file))
    {
        return result;
    }
    const YamlReader reader(file);
    if (!reader.is_open())
    {
        IG_CORE_ERROR("AssetRegistry: could not parse '{}'", file.string());
        return result;
    }
    try
    {
        for (const YAML::Node& node : reader.root_node()["assets"])
        {
            const String type_name = node["type"].as<String>();
            for (const auto& [type, name] : k_persisted_types)
            {
                if (type_name == name)
                {
                    AssetMetadata meta;
                    meta.ID          = AssetID(node["id"].as<uint64_t>());
                    meta.Type        = type;
                    meta.source_path = (root / node["path"].as<String>()).lexically_normal();
                    result.push_back(std::move(meta));
                }
            }
        }
    }
    catch (const YAML::Exception& e)
    {
        IG_CORE_ERROR("AssetRegistry: bad entry in '{}': {}", file.string(), e.what());
    }
    return result;
}

AssetID AssetRegistry::find_by_source(const Path& source_path) const
{
    auto it = m_source_index.find(RuntimePathId(source_path));
    return it != m_source_index.end() ? AssetID(it->second) : AssetID(UUID::s_invalid);
}
} // namespace Ignis
