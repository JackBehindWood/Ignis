#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Scene/SceneCapture.h"
#include "Ignis/Scene/VolumeBaker.h"

#include <chrono>
#include <cstdlib>

using namespace Ignis;

// GPU time of each shading path, printed rather than checked. Set IG_BENCH=1 to run it, and IG_BENCH_PASSES=1 to
// time each pass too.
namespace
{

constexpr uint32_t k_width  = 2560;
constexpr uint32_t k_height = 1440;
constexpr int      k_frames = 40;

void build_scene(Scene& scene, uint32_t lights)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {40.0f, 0.2f, 40.0f});
    for (int x = -7; x <= 7; ++x)
    {
        for (int z = -7; z <= 7; ++z)
        {
            IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {x * 2.5f, 0.8f, z * 2.5f}, {1.5f, 1.5f, 1.5f});
        }
    }
    uint32_t   seed = 1;
    const auto next = [&]
    {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
    };
    for (uint32_t i = 0; i < lights; ++i)
    {
        Entity entity                                       = scene.create_entity("point");
        entity.add_component<TransformComponent>().position = {next() * 36.0f - 18.0f, 0.5f + next() * 2.0f,
                                                               next() * 36.0f - 18.0f};
        auto& light                                         = entity.add_component<PointLightComponent>();
        light.radius                                        = 4.0f;
        light.intensity                                     = Photometry::legacy_point_lumens(3.0f);
        light.cast_shadows                                  = false;
    }
}

// A shadowed sun (bit 0) and four point and four spot lights whose ranges overlap (bit 1). Bit 2 adds the same lights
// without shadows, the baseline. Bit 3 turns contact shadows off.
void add_shadow_lights(Scene& scene, uint32_t shadows)
{
    Entity sun = scene.create_entity("sun");
    auto&  day = sun.add_component<DirectionalLightComponent>();
    IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
    day.cast_shadows                                                                         = (shadows & 1) != 0;
    scene.create_entity("settings").add_component<ShadowSettingsComponent>().contact_shadows = (shadows & 8) == 0;
    for (int i = 0; i < 8; ++i)
    {
        Entity entity                                       = scene.create_entity("local");
        entity.add_component<TransformComponent>().position = {(i % 4) * 4.0f - 6.0f, 4.0f, (i / 4) * 5.0f - 4.0f};
        if (i % 2 == 0)
        {
            auto& light        = entity.add_component<PointLightComponent>();
            light.radius       = 10.0f;
            light.intensity    = Photometry::legacy_point_lumens(5.0f);
            light.cast_shadows = (shadows & 2) != 0;
        }
        else
        {
            auto& light = entity.add_component<SpotLightComponent>();
            IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
            light.outer_cone_angle = 50.0f;
            light.radius           = 12.0f;
            light.intensity        = Photometry::legacy_spot_lumens(20.0f);
            light.cast_shadows     = (shadows & 2) != 0;
        }
    }
}

void measure(const char* label, uint32_t lights, ShadingPath path, uint32_t samples, bool temporal, bool moving = false,
             bool post = false, uint32_t screen = 0, ScreenQuality quality = ScreenQuality::High, uint32_t shadows = 0,
             bool air = false, bool casts = false, bool fog = false, uint32_t probes = 0)
{
    Renderer::set_msaa_samples(samples);
    Renderer::set_shading_path(path);
    Scene scene;
    build_scene(scene, lights);
    if (post)
    {
        Entity entity = scene.create_entity("post");
        entity.add_component<BloomComponent>();
        entity.add_component<VignetteComponent>();
        entity.add_component<ColourGradingComponent>().contrast = 1.1f;
        entity.add_component<ExposureComponent>().mode          = ExposureMode::Auto;
    }

    // Bit 0 occlusion, 1 bounce light, 2 reflections.
    if (shadows != 0)
    {
        add_shadow_lights(scene, shadows);
    }
    if (air)
    {
        scene.create_entity("sky").add_component<SkyComponent>();
        Entity sun                                                  = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>().cast_shadows = casts;
        IgnisTests::aim(sun, Math::normalized(Math::Vec3f{-0.4f, -0.6f, 0.3f}));
    }
    if (fog)
    {
        Entity haze = scene.create_entity("fog");
        haze.add_component<TransformComponent>();
        haze.add_component<FogComponent>().density = 0.02f;
    }
    if (screen & 1)
    {
        scene.create_entity("ao").add_component<AmbientOcclusionComponent>();
    }
    if (screen & 2)
    {
        scene.create_entity("gi").add_component<ScreenSpaceGIComponent>();
    }
    if (screen & 4)
    {
        scene.create_entity("ssr").add_component<ScreenSpaceReflectionsComponent>();
    }

    // Bit 0 an irradiance volume over the scene, bit 1 eight reflection probes, bit 2 the volume live.
    if (probes & 1)
    {
        Entity volume                                             = scene.create_entity("volume");
        volume.add_component<IrradianceVolumeComponent>().spacing = 2.0f;
        volume.get_component<IrradianceVolumeComponent>().live    = (probes & 4) != 0;
        auto& box                                                 = volume.get_component<TransformComponent>();
        box.position                                              = {0.0f, 2.0f, 0.0f};
        box.scale                                                 = {40.0f, 4.0f, 40.0f};
        VolumeBaker baker;
        const auto  from = std::chrono::steady_clock::now();
        baker.bake(scene);
        RenderSystem::get_gri()->wait_for_frames(0);
        const float took = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
        REQUIRE(scene.probe_volumes());
        const uint32_t count = scene.probe_volumes()->probes;
        MESSAGE("volume bake ", count, " probes ", took, " ms");
    }
    if (probes & 2)
    {
        for (int i = 0; i < 8; ++i)
        {
            Entity probe = scene.create_entity("probe");
            probe.add_component<ReflectionProbeComponent>();
            auto& box    = probe.get_component<TransformComponent>();
            box.position = {(i % 4) * 10.0f - 15.0f, 2.0f, (i / 4) * 20.0f - 10.0f};
            box.scale    = {12.0f, 6.0f, 22.0f};
        }
        SceneCapture capture;
        capture.bake(scene);
    }

    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(k_width, k_height);
    view.temporal_aa    = temporal;
    view.screen_quality = quality;
    view.auto_exposure  = post;
    view.delta_time     = 1.0f / 60.0f;
    const Math::Vec3f eye{0.0f, 12.0f, -22.0f};
    const CameraData  camera = CameraData::from_matrices(
        Math::look_at(eye, {0.0f, 0.0f, -2.0f}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
        Math::perspective_reversed(0.7854f, static_cast<float>(k_width) / k_height, 0.1f, 100.0f), eye);

    // Per pass times only mean something with each pass on its own, which slows the frame itself.
    const bool per_pass = std::getenv("IG_BENCH_PASSES") != nullptr;
    RenderSystem::get_gri()->set_isolated_pass_timing(per_pass);

    UnorderedMap<String, Vector<float>> passes;
    Vector<float>                       totals;
    Vector<float>                       walls;
    Vector<float>                       cpu;
    Vector<String>                      order; // passes as they ran
    RGBuilder                           builder;
    for (int i = 0; i < k_frames; ++i)
    {
        if (moving)
        {
            for (auto [handle, transform, mesh] :
                 scene.registry().view<TransformComponent, MeshRendererComponent>().each())
            {
                transform.position.y += i % 2 == 0 ? 0.01f : -0.01f;
            }
            extractor.prepare(scene);
        }
        Renderer::begin_frame(nullptr);
        const auto recording = std::chrono::steady_clock::now();
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        const auto start = std::chrono::steady_clock::now();
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
        const float recorded =
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - recording).count();
        RenderSystem::get_gri()->wait_for_frames(0);
        const float wall = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (i < k_frames / 2)
        {
            continue;
        }
        UnorderedMap<String, int> seen;
        for (const GRIPassTiming& timing : RenderSystem::get_gri()->get_pass_timings())
        {
            if (per_pass)
            {
                const int    n    = ++seen[timing.name];
                const String name = n > 1 ? timing.name + " " + std::to_string(n) : timing.name;
                if (!passes.contains(name))
                {
                    order.push_back(name);
                }
                passes[name].push_back(timing.milliseconds);
            }
        }
        totals.push_back(RenderSystem::get_gri()->get_frame_milliseconds());
        walls.push_back(wall);
        cpu.push_back(recorded);
    }

    const auto median = [](Vector<float>& values)
    {
        std::sort(values.begin(), values.end());
        return values[values.size() / 2];
    };
    RenderSystem::get_gri()->set_isolated_pass_timing(false);
    String line = String(label) + " lights=" + std::to_string(lights) + " frame=" + std::to_string(median(walls)) +
                  " gpu=" + std::to_string(median(totals)) + " cpu=" + std::to_string(median(cpu));
    for (const String& name : order)
    {
        line += " | " + name + " " + std::to_string(median(passes[name]));
    }
    MESSAGE(line);
}

// Only the editor bakes this table; without one nothing has environment or reflection specular.
void set_test_brdf_lut()
{
    static constexpr uint16_t k_one_zero[2] = {0x3C00, 0};
    GRITexture2DDesc          lut;
    lut.width             = 1;
    lut.height            = 1;
    lut.format            = GRIPixelFormat::RG16Float;
    lut.initial_data      = k_one_zero;
    lut.initial_data_size = sizeof(k_one_zero);
    Renderer::get_global_cache().set_brdf_lut(create_shared<RenderTexture2D>(
        RenderSystem::get_gri()->create_texture2d(lut), 1, 1, GRIPixelFormat::RG16Float));
}

} // namespace

TEST_SUITE("ShadingCost")
{
    TEST_CASE("gpu_time_of_each_path")
    {
        if (!std::getenv("IG_BENCH"))
        {
            return;
        }
        IgnisTests::init_renderer();
        set_test_brdf_lut();
        for (const uint32_t lights : {100u, 1000u})
        {
            for (const bool temporal : {false, true})
            {
                const char* suffix = temporal ? "+taa" : "    ";
                measure((String("forward+ 1x") + suffix).c_str(), lights, ShadingPath::ForwardPlus, 1, temporal);
                measure((String("forward+ 4x") + suffix).c_str(), lights, ShadingPath::ForwardPlus, 4, temporal);
                measure((String("deferred   ") + suffix).c_str(), lights, ShadingPath::Deferred, 4, temporal);
            }
        }
        for (const bool temporal : {false, true})
        {
            const char* suffix = temporal ? "+taa" : "    ";
            measure((String("forward+ 4x post") + suffix).c_str(), 100u, ShadingPath::ForwardPlus, 4, temporal, false,
                    true);
            measure((String("deferred    post") + suffix).c_str(), 100u, ShadingPath::Deferred, 4, temporal, false,
                    true);
        }
        measure("forward+ 4x+taa moving", 100u, ShadingPath::ForwardPlus, 4, true, true);
        measure("deferred+taa moving   ", 100u, ShadingPath::Deferred, 4, true, true);
        constexpr Pair<const char*, uint32_t> k_effects[] = {
            {"off", 0}, {"ao", 1}, {"ao+gi", 3}, {"ssr", 4}, {"all", 7}};
        for (const auto [path, name] :
             {Pair{ShadingPath::ForwardPlus, "forward+"}, Pair{ShadingPath::Deferred, "deferred"}})
        {
            for (const auto& [effect, bits] : k_effects)
            {
                const String label = String(name) + " 1x+taa " + effect;
                measure(label.c_str(), 100u, path, 1, true, false, false, bits);
            }
            measure((String(name) + " 1x+taa all low").c_str(), 100u, path, 1, true, false, false, 7,
                    ScreenQuality::Low);
            measure((String(name) + " 1x+taa all ultra").c_str(), 100u, path, 1, true, false, false, 7,
                    ScreenQuality::Ultra);
        }
        Renderer::get_global_cache().set_brdf_lut({});
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    TEST_CASE("gpu_time_of_shadows")
    {
        if (!std::getenv("IG_BENCH"))
        {
            return;
        }
        IgnisTests::init_renderer();
        set_test_brdf_lut();
        constexpr Pair<const char*, uint32_t> k_loads[] = {{"shadows off  ", 4},
                                                           {"sun          ", 1 | 4},
                                                           {"sun no contact", 1 | 4 | 8},
                                                           {"local        ", 2 | 4},
                                                           {"sun + local  ", 3 | 4}};
        for (const auto [path, name] :
             {Pair{ShadingPath::ForwardPlus, "forward+"}, Pair{ShadingPath::Deferred, "deferred"}})
        {
            for (const auto& [load, bits] : k_loads)
            {
                const String label = String(name) + " 1x+taa " + load;
                measure(label.c_str(), 100u, path, 1, true, false, false, 0, ScreenQuality::High, bits);
            }
            // Every caster moving, so every tile is drawn again every frame.
            measure((String(name) + " 1x+taa all redrawn").c_str(), 100u, path, 1, true, true, false, 0,
                    ScreenQuality::High, 3 | 4);
        }
        Renderer::get_global_cache().set_brdf_lut({});
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    TEST_CASE("gpu_time_of_air_and_fog")
    {
        if (!std::getenv("IG_BENCH"))
        {
            return;
        }
        IgnisTests::init_renderer();
        set_test_brdf_lut();
        for (const auto [path, name] :
             {Pair{ShadingPath::ForwardPlus, "forward+"}, Pair{ShadingPath::Deferred, "deferred"}})
        {
            measure((String(name) + " 1x+taa atmosphere").c_str(), 100u, path, 1, true, false, false, 0,
                    ScreenQuality::High, 0, true);
            measure((String(name) + " 1x+taa sun shadows").c_str(), 100u, path, 1, true, false, false, 0,
                    ScreenQuality::High, 0, true, true);
            measure((String(name) + " 1x+taa sun shadows fog").c_str(), 100u, path, 1, true, false, false, 0,
                    ScreenQuality::High, 0, true, true, true);
        }
        Renderer::get_global_cache().set_brdf_lut({});
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    TEST_CASE("gpu_time_of_probes")
    {
        if (!std::getenv("IG_BENCH"))
        {
            return;
        }
        IgnisTests::init_renderer();
        set_test_brdf_lut();
        constexpr Pair<const char*, uint32_t> k_loads[] = {
            {"no probes", 0}, {"volume", 1}, {"reflection probes", 2}, {"both", 3}, {"live volume", 5}};
        for (const auto [path, name] :
             {Pair{ShadingPath::ForwardPlus, "forward+"}, Pair{ShadingPath::Deferred, "deferred"}})
        {
            for (const auto& [load, bits] : k_loads)
            {
                const String label = String(name) + " 1x+taa " + load;
                measure(label.c_str(), 100u, path, 1, true, false, false, 0, ScreenQuality::High, 0, false, false,
                        false, bits);
            }
        }
        Renderer::get_global_cache().set_brdf_lut({});
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }
}
