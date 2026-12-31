#include "igpch.h"
#include "ProbeBakeFile.h"
#include "Ignis/Asset/AssetBinaryStream.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Foundation/RuntimePathId.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

namespace
{
constexpr AssetBlobHeader k_header          = {{'I', 'G', 'P', 'B'}, 1};
constexpr uint32_t        k_max_size        = 1024;
constexpr uint32_t        k_bytes_per_texel = 8; // RGBA16Float
} // namespace

Path probe_bake_path(const Path& scene_path)
{
    // Named by where the scene sits among the assets, so that a moved project keeps its bakes.
    const AssetManagerConfig& config = AssetManager::get().config();
    const Path     relative = config.asset_root.empty() ? scene_path : scene_path.lexically_relative(config.asset_root);
    const uint64_t id       = RuntimePathId::fnv1a(relative.generic_string());
    char           hex[17];
    snprintf(hex, sizeof(hex), "%016llx", static_cast<unsigned long long>(id));
    return config.compiled_root / "probes" / (scene_path.stem().string() + "_" + hex + ".igasset");
}

Path volume_bake_path(const Path& scene_path)
{
    Path path = probe_bake_path(scene_path);
    return path.replace_filename(path.stem().string() + "_volumes.igasset");
}

namespace
{
constexpr AssetBlobHeader k_volume_header = {{'I', 'G', 'I', 'V'}, 1};

void save_volume_bake(const Scene& scene, const Path& scene_path)
{
    const SharedPtr<const ProbeVolumes>& baked = scene.probe_volumes();
    if (!baked)
    {
        return;
    }
    AssetBinaryWriter writer =
        AssetBinaryWriter::open(volume_bake_path(scene_path), k_volume_header, AssetType::ProbeBake);
    if (!writer.is_open())
    {
        return;
    }
    Vector<uint8_t> data(static_cast<size_t>(baked->probes) * k_volume_probe_stride * sizeof(Math::Vec4f));
    RenderSystem::get_gri()->read_buffer(baked->data.get(), data.data(), static_cast<uint32_t>(data.size()));
    writer.write_u64(baked->scene_hash);
    writer.write_u32(baked->probes);
    writer.write_u32(static_cast<uint32_t>(baked->volumes.size()));
    writer.write_bytes(baked->volumes.data(), baked->volumes.size() * sizeof(GPUProbeVolume));
    writer.write_bytes(data.data(), data.size());
    writer.finalize();
}

void load_volume_bake(Scene& scene, const Path& scene_path)
{
    scene.set_probe_volumes(nullptr);
    const Path path = volume_bake_path(scene_path);
    if (!Filesystem::exists(path))
    {
        return;
    }
    AssetBinaryReader reader = AssetBinaryReader::open(path, k_volume_header);
    if (!reader.is_open() || reader.version() != k_volume_header.version)
    {
        return;
    }
    const auto baked     = create_shared<ProbeVolumes>();
    baked->scene_hash    = reader.read_u64();
    baked->probes        = reader.read_u32();
    const uint32_t count = reader.read_u32();
    if (!reader.good() || count == 0 || count > k_max_probe_volumes || baked->probes == 0 ||
        baked->probes > k_max_volume_probes)
    {
        IG_CORE_WARN("ProbeBakeFile: '{}' is not a volume bake this build reads", path.string());
        return;
    }
    baked->volumes.resize(count);
    reader.read_bytes(baked->volumes.data(), count * sizeof(GPUProbeVolume));
    Vector<uint8_t> data(static_cast<size_t>(baked->probes) * k_volume_probe_stride * sizeof(Math::Vec4f));
    reader.read_bytes(data.data(), data.size());
    if (!reader.good())
    {
        IG_CORE_WARN("ProbeBakeFile: '{}' is cut short", path.string());
        return;
    }
    GRIBufferDesc desc;
    desc.size   = static_cast<uint32_t>(data.size());
    desc.usage  = GRIBufferUsage::StorageBuffer;
    baked->data = RenderSystem::get_gri()->create_buffer(desc, data.data());
    scene.set_probe_volumes(baked);
}
} // namespace

void save_probe_bake(const Scene& scene, const Path& scene_path)
{
    save_volume_bake(scene, scene_path);
    const SharedPtr<const ProbeCubes>& baked = scene.probe_cubes();
    if (!baked)
    {
        return;
    }
    AssetBinaryWriter writer = AssetBinaryWriter::open(probe_bake_path(scene_path), k_header, AssetType::ProbeBake);
    if (!writer.is_open())
    {
        return;
    }
    GRITexture2D*  cubes = baked->cubes.get();
    const uint32_t mips  = cubes->get_mip_count();
    const uint32_t count = static_cast<uint32_t>(baked->index.size());

    Vector<uint64_t> keys(count);
    for (const auto& [key, cube] : baked->index)
    {
        keys[cube] = key;
    }
    writer.write_u32(cubes->get_width());
    writer.write_u32(mips);
    writer.write_u32(count);
    writer.write_bytes(keys.data(), keys.size() * sizeof(uint64_t));
    writer.write_bytes(baked->captures.data(), count * sizeof(ProbeCapture));

    Vector<uint8_t> texels;
    for (uint32_t slice = 0; slice < count * 6; ++slice)
    {
        for (uint32_t mip = 0; mip < mips; ++mip)
        {
            RenderSystem::get_gri()->read_texture_sync(cubes, slice, mip, texels);
            writer.write_bytes(texels.data(), texels.size());
        }
    }
    writer.finalize();
}

void load_probe_bake(Scene& scene, const Path& scene_path)
{
    load_volume_bake(scene, scene_path);
    scene.set_probe_cubes(nullptr);
    const Path path = probe_bake_path(scene_path);
    if (!Filesystem::exists(path))
    {
        return;
    }
    AssetBinaryReader reader = AssetBinaryReader::open(path, k_header);
    if (!reader.is_open())
    {
        return;
    }
    const bool     current = reader.version() == k_header.version;
    const uint32_t size    = reader.read_u32();
    const uint32_t mips    = reader.read_u32();
    const uint32_t count   = reader.read_u32();
    if (!reader.good() || !current || !std::has_single_bit(size) || size > k_max_size || mips == 0 ||
        mips > static_cast<uint32_t>(std::bit_width(size)) || count == 0 || count > k_max_reflection_probes)
    {
        IG_CORE_WARN("ProbeBakeFile: '{}' is not a probe bake this build reads", path.string());
        return;
    }
    Vector<uint64_t> keys(count);
    reader.read_bytes(keys.data(), keys.size() * sizeof(uint64_t));
    Vector<ProbeCapture> captures(count);
    reader.read_bytes(captures.data(), captures.size() * sizeof(ProbeCapture));

    GRITexture2DDesc desc;
    desc.width = desc.height    = size;
    desc.num_mip_levels         = mips;
    desc.array_layers           = Math::max(count, 2u);
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    const auto baked            = create_shared<ProbeCubes>();
    baked->cubes                = RenderSystem::get_gri()->create_cubemap(desc);

    Vector<uint8_t> texels;
    for (uint32_t slice = 0; slice < count * 6; ++slice)
    {
        for (uint32_t mip = 0; mip < mips; ++mip)
        {
            const uint32_t mip_size = size >> mip;
            texels.resize(static_cast<size_t>(mip_size) * mip_size * k_bytes_per_texel);
            reader.read_bytes(texels.data(), texels.size());
            if (!reader.good())
            {
                IG_CORE_WARN("ProbeBakeFile: '{}' is cut short", path.string());
                return;
            }
            RenderSystem::get_gri()->update_texture(baked->cubes.get(), slice, mip, texels.data(), texels.size());
        }
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        baked->index.emplace(keys[i], i);
    }
    baked->captures = std::move(captures);
    scene.set_probe_cubes(baked);
}

} // namespace Ignis
