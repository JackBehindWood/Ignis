#include "igpch.h"
#include "MaterialHandler.h"

#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Asset/AssetBinaryStream.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/MaterialSource.h"

namespace Ignis
{

static constexpr AssetBlobHeader k_material_header = {{'I', 'G', 'M', 'T'}, 4};
static constexpr const char*     k_engine_prefix   = "engine:";

// ---------------------------------------------------------------------------

static Path resolve_shader(const AssetMetadata& metadata, const String& shader)
{
    const AssetManagerConfig& config = AssetManager::get().config();
    if (shader.starts_with(k_engine_prefix))
    {
        return config.engine_shaders_root / "geometry" / shader.substr(std::strlen(k_engine_prefix));
    }
    const Path root = config.asset_root.empty() ? metadata.source_path.parent_path().parent_path() : config.asset_root;
    return root / shader;
}

template <typename W>
static void write_desc(W& w, const MaterialDesc& d)
{
    MaterialHandler::write_string(w, d.shader);
    MaterialHandler::write_string(w, d.vertex_layout);
    w.write_u8(static_cast<uint8_t>(d.alpha_mode));
    w.write_u8(d.two_sided ? 1 : 0);
    for (const float value : {d.alpha_cutoff, d.emissive_intensity, d.roughness_factor, d.metallic_factor})
    {
        w.write_bytes(&value, sizeof(value));
    }
    w.write_bytes(d.albedo_colour.data, sizeof(d.albedo_colour.data));
    w.write_bytes(d.emissive_colour.data, sizeof(d.emissive_colour.data));
    for (const AssetID id : {d.albedo_tex, d.normal_tex, d.roughness_tex, d.metallic_tex, d.ao_tex, d.emissive_tex})
    {
        w.write_u64(static_cast<uint64_t>(id));
    }
}

bool MaterialHandler::compile(const AssetMetadata& metadata)
{
    MaterialDesc desc;
    if (!read_material_source(metadata.source_path, desc))
    {
        IG_CORE_ERROR("MaterialHandler: not a material file: '{}'", metadata.source_path.string());
        return false;
    }

    const Path shader_source = resolve_shader(metadata, desc.shader);
    // Still a material: it draws with the error shader until the file appears.
    if (!Filesystem::exists(shader_source))
    {
        IG_CORE_ERROR("MaterialHandler: shader not found: '{}'", shader_source.string());
    }

    ensure_output_dir(metadata);
    AssetBinaryWriter w = open_writer(metadata, k_material_header);
    if (!w.is_open())
    {
        IG_CORE_ERROR("MaterialHandler: could not open output '{}'", metadata.compiled_path.string());
        return false;
    }

    write_desc(w, desc);
    return w.finalize();
}

template <typename R>
static SharedPtr<Asset> parse_material_payload(const AssetMetadata& metadata, R& r)
{
    MaterialDesc d;
    d.shader        = MaterialHandler::read_string(r);
    d.vertex_layout = MaterialHandler::read_string(r);
    d.alpha_mode    = static_cast<AlphaMode>(r.read_u8());
    d.two_sided     = r.read_u8() != 0;
    for (float* value : {&d.alpha_cutoff, &d.emissive_intensity, &d.roughness_factor, &d.metallic_factor})
    {
        r.read_bytes(value, sizeof(float));
    }
    r.read_bytes(d.albedo_colour.data, sizeof(d.albedo_colour.data));
    r.read_bytes(d.emissive_colour.data, sizeof(d.emissive_colour.data));
    for (AssetID* id : {&d.albedo_tex, &d.normal_tex, &d.roughness_tex, &d.metallic_tex, &d.ao_tex, &d.emissive_tex})
    {
        *id = AssetID(r.read_u64());
    }

    if (!r.good())
    {
        IG_CORE_ERROR("MaterialHandler: corrupted recipe for '{}'", metadata.compiled_path.string());
        return nullptr;
    }

    const Path shader_source = resolve_shader(metadata, d.shader);
    return create_shared<AssetMaterial>(metadata.ID, std::move(d), shader_source);
}

SharedPtr<Asset> MaterialHandler::load(const AssetMetadata& metadata)
{
    AssetBinaryReader r = open_reader(metadata, k_material_header);
    if (!r.is_open() || r.version() != k_material_header.version)
    {
        if (!compile(metadata))
        {
            IG_CORE_ERROR("MaterialHandler: recipe cook failed for '{}'", metadata.source_path.string());
            return nullptr;
        }
        r = open_reader(metadata, k_material_header);
        if (!r.is_open())
        {
            IG_CORE_ERROR("MaterialHandler: failed to open compiled asset for '{}'", metadata.compiled_path.string());
            return nullptr;
        }
    }

    SharedPtr<Asset> asset = parse_material_payload(metadata, r);
    if (!asset)
    {
        IG_CORE_ERROR("MaterialHandler: corrupted binary for '{}'", metadata.compiled_path.string());
    }
    return asset;
}

SharedPtr<Asset> MaterialHandler::load_from_bytes(const AssetMetadata& metadata, const Vector<uint8_t>& bytes)
{
    MemBinaryReader  r(bytes.data(), bytes.size());
    SharedPtr<Asset> asset = parse_material_payload(metadata, r);
    if (!asset)
    {
        IG_CORE_ERROR("MaterialHandler: corrupted payload for '{}'", metadata.compiled_path.string());
    }
    return asset;
}

uint8_t MaterialHandler::get_version() const
{
    return k_material_header.version;
}

AssetType MaterialHandler::get_type() const
{
    return AssetType::Material;
}
SharedPtr<Asset> MaterialHandler::create_default_fallback() const
{
    return nullptr;
}

} // namespace Ignis
