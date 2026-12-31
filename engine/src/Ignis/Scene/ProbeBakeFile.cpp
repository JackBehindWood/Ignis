#include "igpch.h"
#include "ProbeBakeFile.h"
#include "Ignis/Foundation/BinaryStream.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

namespace
{
constexpr uint32_t k_magic           = 0x42504749; // "IGPB"
constexpr uint32_t k_version         = 1;
constexpr uint32_t k_max_size        = 1024;
constexpr uint32_t k_bytes_per_texel = 8; // RGBA16Float

Path bake_path(Path scene_path)
{
    return scene_path.replace_extension(".igprobes");
}
} // namespace

void save_probe_bake(const Scene& scene, const Path& scene_path)
{
    const SharedPtr<const ProbeCubes>& baked = scene.probe_cubes();
    if (!baked)
    {
        return;
    }
    BinaryWriter writer(bake_path(scene_path));
    if (!writer.is_open())
    {
        IG_CORE_ERROR("ProbeBakeFile: cannot write '{}'", bake_path(scene_path).string());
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
    writer << k_magic << k_version << cubes->get_width() << mips << count;
    writer.write_bytes(keys.data(), keys.size() * sizeof(uint64_t));

    Vector<uint8_t> texels;
    for (uint32_t slice = 0; slice < count * 6; ++slice)
    {
        for (uint32_t mip = 0; mip < mips; ++mip)
        {
            RenderSystem::get_gri()->read_texture_sync(cubes, slice, mip, texels);
            writer.write_bytes(texels.data(), texels.size());
        }
    }
}

void load_probe_bake(Scene& scene, const Path& scene_path)
{
    scene.set_probe_cubes(nullptr);
    BinaryReader reader(bake_path(scene_path));
    if (!reader.is_open())
    {
        return;
    }
    uint32_t magic = 0, version = 0, size = 0, mips = 0, count = 0;
    reader >> magic >> version >> size >> mips >> count;
    if (!reader.good() || magic != k_magic || version != k_version || !std::has_single_bit(size) || size > k_max_size ||
        mips == 0 || mips > static_cast<uint32_t>(std::bit_width(size)) || count == 0 ||
        count > k_max_reflection_probes)
    {
        IG_CORE_WARN("ProbeBakeFile: '{}' is not a probe bake this build reads; bake again",
                     bake_path(scene_path).string());
        return;
    }
    Vector<uint64_t> keys(count);
    reader.read_bytes(keys.data(), keys.size() * sizeof(uint64_t));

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
                IG_CORE_WARN("ProbeBakeFile: '{}' is cut short; bake again", bake_path(scene_path).string());
                return;
            }
            RenderSystem::get_gri()->update_texture(baked->cubes.get(), slice, mip, texels.data(), texels.size());
        }
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        baked->index.emplace(keys[i], i);
    }
    scene.set_probe_cubes(baked);
}

} // namespace Ignis
