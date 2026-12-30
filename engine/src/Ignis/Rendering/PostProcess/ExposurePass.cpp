#include "igpch.h"
#include "ExposurePass.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// The result, then the histogram four bins to a row.
constexpr uint32_t k_readback_floats = 4 + ExposureStats::k_bins;

struct GPUMeterParams
{
    float pre_exposure;
    float metering;
    float _pad[2];
};

struct GPUAdaptParams
{
    float snap;
    float delta_time;
    float speed_up;
    float speed_down;
    float min_ev;
    float max_ev;
    float compensation;
    float low;
    float high;
    float _pad[3];
};

constexpr GRIBufferUsage k_usage = static_cast<GRIBufferUsage>(static_cast<uint32_t>(GRIBufferUsage::StorageBuffer) |
                                                               static_cast<uint32_t>(GRIBufferUsage::Dynamic));

GRIBufferPtr zeroed_buffer(uint32_t size)
{
    const Vector<uint8_t> zeros(size, 0);
    GRIBufferDesc         desc;
    desc.size  = size;
    desc.usage = k_usage;
    return RenderSystem::get_gri()->create_buffer(desc, zeros.data());
}

} // namespace

void prepare_exposure(SceneView& view)
{
    ViewState& state = view.state();
    if (!state.exposure)
    {
        state.exposure  = zeroed_buffer(4 * sizeof(float));
        state.histogram = zeroed_buffer(ExposureStats::k_bins * sizeof(uint32_t));
    }
    GRIBufferPtr& readback = state.frame_buffers().exposure_readback;
    if (!readback)
    {
        readback = zeroed_buffer(k_readback_floats * sizeof(float));
    }

    // The debug views show their own colours, which nothing exposes.
    const bool adapting = state.develop.auto_exposure && view.auto_exposure && !view.replaces_image();
    state.exposure_snaps =
        adapting && !view.lock_exposure &&
        (!state.adapting || state.exposure_cuts != state.cuts || state.exposure_revision != state.scene_revision);
    state.adapting             = adapting;
    state.exposure_cuts        = state.cuts;
    state.exposure_revision    = state.scene_revision;
    state.exposure_stats.valid = false;
    if (!adapting)
    {
        return;
    }
    float reached[k_readback_floats] = {};
    RenderSystem::get_gri()->read_buffer(readback.get(), reached, sizeof(reached));
    if (reached[2] != 0.0f && !state.exposure_snaps)
    {
        state.develop.exposure       = reached[1];
        state.exposure_stats.valid   = true;
        state.exposure_stats.ev100   = reached[0];
        state.exposure_stats.metered = reached[3];
        std::copy_n(reached + 4, ExposureStats::k_bins, state.exposure_stats.histogram.begin());
    }
}

RGBufferHandle add_exposure_passes(SceneView& view, RGBuilder& builder, RGTextureHandle color)
{
    ViewState&           state    = view.state();
    const RGBufferHandle exposure = builder.import_buffer("exposure", state.exposure.get(), k_usage);
    if (!state.adapting)
    {
        return exposure;
    }
    const GlobalEngineCache& cache     = Renderer::get_global_cache();
    const auto               meter     = cache.get_histogram_pipeline();
    const auto               adapt     = cache.get_adapt_pipeline();
    const RGBufferHandle     histogram = builder.import_buffer("histogram", state.histogram.get(), k_usage);
    const RGBufferHandle     readback =
        builder.import_buffer("exposure_readback", state.frame_buffers().exposure_readback.get(), k_usage);
    if (!meter || !adapt)
    {
        return exposure;
    }

    const GPUMeterParams meter_params{state.pre_exposure, static_cast<float>(state.develop.metering), {}};
    builder.read_texture(color);
    builder.write_storage_buffer(histogram);
    builder.add_compute_pass("Histogram",
                             [meter, meter_params, color, histogram, width = state.width,
                              height = state.height](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *meter);
                                 const auto   uniforms =
                                     Renderer::get_frame_allocator().allocate(&meter_params, sizeof(meter_params));
                                 binder.uniform_buffer("g_meter", uniforms.buffer, uniforms.offset);
                                 binder.texture("g_hdr", resources.get(color));
                                 binder.storage_buffer("g_histogram", resources.get(histogram));
                                 cmd.dispatch((width + 7u) / 8u, (height + 7u) / 8u, 1);
                             });

    const DevelopSettings& develop = state.develop;
    const GPUAdaptParams   adapt_params{state.exposure_snaps ? 1.0f : 0.0f,
                                        view.lock_exposure ? 0.0f : Math::clamp(view.delta_time, 0.0f, 0.1f),
                                        develop.speed_up,
                                        develop.speed_down,
                                        develop.min_ev,
                                        develop.max_ev,
                                        develop.compensation,
                                        develop.low_percent / 100.0f,
                                        develop.high_percent / 100.0f,
                                        {}};
    builder.read_storage_buffer(histogram);
    builder.write_storage_buffer(exposure);
    builder.write_storage_buffer(readback);
    builder.add_compute_pass(
        "Adapt",
        [adapt, adapt_params, histogram, exposure, readback](const RGResources& resources, GRICommandList& cmd)
        {
            ShaderBinder binder(cmd, *adapt);
            const auto   uniforms = Renderer::get_frame_allocator().allocate(&adapt_params, sizeof(adapt_params));
            binder.uniform_buffer("g_adapt", uniforms.buffer, uniforms.offset);
            binder.storage_buffer("g_histogram", resources.get(histogram));
            binder.storage_buffer("g_exposure", resources.get(exposure));
            binder.storage_buffer("g_readback", resources.get(readback));
            cmd.dispatch(1, 1, 1);
        });
    return exposure;
}

} // namespace Ignis
