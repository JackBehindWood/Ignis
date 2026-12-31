#include "igpch.h"
#include "Ignis/Rendering/Modules/Lux/LuxScene.h"
#include "SceneCapture.h"
#include "CaptureHash.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{
constexpr uint32_t k_prefilter_samples = 256;
constexpr float    k_near              = 0.05f;

struct Face
{
    Math::Vec3f forward;
    Math::Vec3f up;
};

// In the cube's face order.
const Face k_faces[6] = {
    {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},  {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
    {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}}, {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
    {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},  {{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}},
};
} // namespace

void SceneCapture::create_resources(uint32_t size)
{
    if (!m_radiance || m_radiance->get_width() != size)
    {
        GRITexture2DDesc desc;
        desc.width = desc.height    = size;
        desc.num_mip_levels         = static_cast<uint32_t>(std::bit_width(size));
        desc.format                 = GRIPixelFormat::RGBA16Float;
        desc.allow_unordered_access = true;
        m_radiance                  = RenderSystem::get_gri()->create_cubemap(desc);
        m_view.resize(size, size);
    }
    const PipelineContext context{Renderer::get_config().engine_shaders, 1};
    if (!m_prefilter)
    {
        m_prefilter = context.compute("ibl/prefilter.hlsl", "CSPrefilter");
    }
    if (!m_face)
    {
        m_face = context.compute("capture/face.hlsl");
    }
}

void SceneCapture::capture(Scene& scene, const Math::Vec3f& position, GRITexture2D* cubes, uint32_t cube)
{
    const uint32_t size = cubes->get_width();
    create_resources(size);
    if (!m_face || !m_prefilter)
    {
        return;
    }
    m_view.screen_effects = false;
    m_view.sky_behind     = false;
    m_extractor.prepare(scene);

    const Math::Mat4f projection = Math::perspective_reversed(Math::radians(90.0f), 1.0f, k_near, k_depth_range);
    for (uint32_t face = 0; face < 6; ++face)
    {
        const CameraData camera = CameraData::from_matrices(
            Math::look_at(position, position + k_faces[face].forward, k_faces[face].up), projection, position);
        Renderer::begin_frame(nullptr);
        RGBuilder                builder;
        const SceneRenderHandles drawn = m_renderer.render_scene(m_view, m_extractor.extract(scene, camera), builder);
        const RGTextureHandle    radiance = builder.import_texture("capture_radiance", m_radiance.get());
        builder.read_texture(drawn.color);
        builder.write_storage_texture(radiance);
        const Math::Mat4f view_projection = camera.view_projection;
        builder.add_compute_pass(
            "CaptureFace",
            [pipeline = m_face, color = drawn.color, radiance, view_projection, face, size,
             scale = 1.0f / m_view.state().pre_exposure](const RGResources& resources, GRICommandList& cmd)
            {
                const struct
                {
                    Math::Mat4f view_projection;
                    uint32_t    face, size;
                    float       scale;
                    uint32_t    pad;
                } params = {view_projection, face, size, scale, 0};
                ShaderBinder binder(cmd, *pipeline);
                bind_uniform(binder, "g_params", &params, sizeof(params));
                binder.storage_texture("g_color", resources.get(color), 0, k_all_array_slices);
                binder.storage_texture("g_output", resources.get(radiance), 0, face);
                cmd.dispatch((size + 7) / 8, (size + 7) / 8, 1);
            });
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }
    RenderSystem::get_gri()->generate_mips(m_radiance.get());

    Renderer::begin_frame(nullptr);
    RGBuilder             builder;
    const RGTextureHandle radiance = builder.import_texture("capture_radiance", m_radiance.get());
    const RGTextureHandle target   = builder.import_texture("capture_prefiltered", cubes);
    builder.read_texture(radiance);
    builder.write_storage_texture(target);
    builder.add_compute_pass(
        "CapturePrefilter",
        [pipeline = m_prefilter, radiance, target, size, cube,
         mips     = cubes->get_mip_count()](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *pipeline);
            binder.storage_texture("g_env_cube", resources.get(radiance), 0, k_all_array_slices);
            for (uint32_t mip = 0; mip < mips; ++mip)
            {
                const uint32_t mip_size  = size >> mip;
                const float    roughness = mips > 1 ? static_cast<float>(mip) / static_cast<float>(mips - 1) : 0.0f;
                for (uint32_t face = 0; face < 6; ++face)
                {
                    const struct
                    {
                        uint32_t face_index, mip_size;
                        float    roughness;
                        uint32_t num_samples, env_res, pad[3];
                    } params = {face, mip_size, roughness, k_prefilter_samples, size, {}};
                    bind_uniform(binder, "g_params", &params, sizeof(params));
                    binder.storage_texture("g_output", resources.get(target), mip, cube * 6 + face);
                    cmd.dispatch((mip_size + 7) / 8, (mip_size + 7) / 8, 1);
                }
            }
        });
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();
}

void SceneCapture::bake(Scene& scene, uint32_t size)
{
    bake(scene, size, false);
}

bool SceneCapture::bake_changed(Scene& scene, uint32_t size)
{
    return bake(scene, size, true);
}

bool SceneCapture::bake(Scene& scene, uint32_t size, bool only_changed)
{
    m_extractor.prepare(scene);
    const Vector<ReflectionProbe> probes =
        m_extractor.extract(scene, CameraData::identity()).settings.get<LuxScene>().probes;
    if (probes.empty())
    {
        scene.set_probe_cubes(nullptr);
        return false;
    }
    const uint32_t count = Math::min(static_cast<uint32_t>(probes.size()), k_max_reflection_probes);

    // The cube of the last bake that still stands for a probe.
    const SharedPtr<const ProbeCubes> old  = scene.probe_cubes();
    const auto                        kept = [&](const ReflectionProbe& probe) -> Optional<uint32_t>
    {
        if (!only_changed || !old || old->cubes->get_width() != size)
        {
            return std::nullopt;
        }
        const auto found = old->index.find(probe.key);
        if (found == old->index.end() || Math::length(old->captures[found->second].position - probe.position) > 1e-3f)
        {
            return std::nullopt;
        }
        return found->second;
    };
    if (only_changed && std::all_of(probes.begin(), probes.begin() + count,
                                    [&](const ReflectionProbe& probe) { return kept(probe).has_value(); }))
    {
        return false;
    }

    GRITexture2DDesc desc;
    desc.width = desc.height    = size;
    desc.num_mip_levels         = 5;                    // Shading reads up to mip 4
    desc.array_layers           = Math::max(count, 2u); // one layer would be a cube, not an array of them
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    const auto baked            = create_shared<ProbeCubes>();
    baked->cubes                = RenderSystem::get_gri()->create_cubemap(desc);
    const uint64_t  hash        = capture_hash(scene);
    Vector<uint8_t> texels;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (const Optional<uint32_t> from = kept(probes[i]))
        {
            for (uint32_t face = 0; face < 6; ++face)
            {
                for (uint32_t mip = 0; mip < desc.num_mip_levels; ++mip)
                {
                    RenderSystem::get_gri()->read_texture_sync(old->cubes.get(), *from * 6 + face, mip, texels);
                    RenderSystem::get_gri()->update_texture(baked->cubes.get(), i * 6 + face, mip, texels.data(),
                                                            texels.size());
                }
            }
            baked->captures.push_back(old->captures[*from]);
        }
        else
        {
            capture(scene, probes[i].position, baked->cubes.get(), i);
            baked->captures.push_back({probes[i].position, hash});
        }
        baked->index.emplace(probes[i].key, i);
    }
    scene.set_probe_cubes(baked);
    return true;
}

} // namespace Ignis
