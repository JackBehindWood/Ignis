#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

#include <chrono>
#include <cstdlib>

using namespace Ignis;

// GPU time of each shading path, printed rather than checked. Set IG_BENCH=1 to run it.
namespace
{

constexpr uint32_t k_width  = 1440;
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
        light.intensity                                     = 3.0f;
        light.cast_shadows                                  = false;
    }
}

void measure(const char* label, uint32_t lights, ShadingPath path, uint32_t samples)
{
    Renderer::set_msaa_samples(samples);
    Renderer::set_shading_path(path);
    Scene scene;
    build_scene(scene, lights);

    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(k_width, k_width);
    const CameraData camera = IgnisTests::look_from({0.0f, 12.0f, -22.0f}, {0.0f, 0.0f, -2.0f});

    UnorderedMap<String, Vector<float>> passes;
    Vector<float>                       totals;
    Vector<float>                       walls;
    RGBuilder                           builder;
    for (int i = 0; i < k_frames; ++i)
    {
        Renderer::begin_frame(nullptr);
        renderer.render_tonemap(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        const auto start = std::chrono::steady_clock::now();
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
        RenderSystem::get_gri()->wait_for_frames(0);
        const float wall = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (i < k_frames / 2)
        {
            continue;
        }
        float total = 0.0f;
        for (const GRIPassTiming& timing : RenderSystem::get_gri()->get_pass_timings())
        {
            passes[timing.name].push_back(timing.milliseconds);
            total += timing.milliseconds;
        }
        totals.push_back(total);
        walls.push_back(wall);
    }

    const auto median = [](Vector<float>& values)
    {
        std::sort(values.begin(), values.end());
        return values[values.size() / 2];
    };
    String line = String(label) + " lights=" + std::to_string(lights) + " frame=" + std::to_string(median(walls));
    for (auto& [name, values] : passes)
    {
        line += " | " + name + " " + std::to_string(median(values));
    }
    MESSAGE(line);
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
        for (const uint32_t lights : {1u, 100u, 1000u})
        {
            measure("forward+ 1x", lights, ShadingPath::ForwardPlus, 1);
            measure("forward+ 4x", lights, ShadingPath::ForwardPlus, 4);
            measure("deferred   ", lights, ShadingPath::Deferred, 4);
        }
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }
}
