#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Pipeline/ViewPreparation.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_size = 128;

// A view that lives across frames, so the counts it reads back have somewhere to be.
struct Viewer
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;

    explicit Viewer(Scene& scene)
    {
        extractor.prepare(scene);
        view.resize(k_size, k_size);
    }

    IgnisTests::Image frame(Scene& scene, const CameraData& camera)
    {
        extractor.prepare(scene);
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        IgnisTests::Image image;
        image.size = k_size;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
        return image;
    }

    CullStats counted(Scene& scene, const CameraData& camera)
    {
        for (uint32_t i = 0; i <= k_frames_in_flight; ++i)
        {
            frame(scene, camera);
        }
        return view.cull_stats();
    }
};

uint32_t expected_visible(Scene& scene, const CameraData& camera)
{
    SceneExtractor extractor;
    extractor.prepare(scene);
    uint32_t visible = 0;
    for (const CullProxy& proxy : extractor.extract(scene, camera).cull_proxies)
    {
        visible += Math::frustum_contains_sphere(camera.frustum, proxy.world_center, proxy.world_radius);
    }
    return visible;
}

uint32_t differing(const IgnisTests::Image& a, const IgnisTests::Image& b)
{
    REQUIRE(a.bgra.size() == b.bgra.size());
    uint32_t count = 0;
    for (size_t i = 0; i < a.bgra.size(); ++i)
    {
        count += a.bgra[i] != b.bgra[i];
    }
    return count;
}

// Cubes in a row that runs far out of both sides of the view.
void add_row(Scene& scene, uint32_t count, float spacing)
{
    for (uint32_t i = 0; i < count; ++i)
    {
        const float x = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * spacing;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {x, 0.0f, 0.0f})
            .get_component<MaterialComponent>()
            .albedo_colour = {static_cast<float>(i % 3) * 0.4f, 0.5f, static_cast<float>(i % 5) * 0.2f, 1.0f};
    }
}

} // namespace

TEST_SUITE("GpuCulling")
{
    TEST_CASE("the_gpu_draws_what_the_cpu_would")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_row(scene, 41, 1.3f);
        Viewer viewer(scene);

        for (const float x : {0.0f, 9.0f, 1000.0f})
        {
            const CameraData camera = IgnisTests::look_from({x, 2.0f, -8.0f}, {x, 0.0f, 0.0f});
            const CullStats  stats  = viewer.counted(scene, camera);
            CHECK(stats.total == 41);
            CHECK(stats.drawn == expected_visible(scene, camera));
            CHECK(stats.draws == 1); // one mesh, however many materials
        }
    }

    TEST_CASE("an_empty_scene_counts_nothing")
    {
        IgnisTests::init_renderer();
        Scene           scene;
        Viewer          viewer(scene);
        const CullStats stats = viewer.counted(scene, IgnisTests::look_from({0.0f, 2.0f, -8.0f}));
        CHECK(stats.total == 0);
        CHECK(stats.drawn == 0);
    }

    TEST_CASE("buffers_grow_with_the_scene")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_row(scene, 3, 1.3f);
        Viewer           viewer(scene);
        const CameraData camera = IgnisTests::look_from({0.0f, 2.0f, -8.0f});
        CHECK(viewer.counted(scene, camera).total == 3);

        add_row(scene, 300, 0.02f);
        const CullStats stats = viewer.counted(scene, camera);
        CHECK(stats.total == 303);
        CHECK(stats.drawn == expected_visible(scene, camera));
    }

    TEST_CASE("a_scene_past_four_thousand_objects_is_drawn")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_row(scene, 5000, 0.01f);
        Viewer           viewer(scene);
        const CameraData camera = IgnisTests::look_from({0.0f, 2.0f, -8.0f});
        const CullStats  stats  = viewer.counted(scene, camera);
        CHECK(stats.total == 5000);
        CHECK(stats.drawn == expected_visible(scene, camera));
        CHECK(viewer.extractor.extract(scene, camera).materials.size() == 5000);
    }

    TEST_CASE("both_paths_give_the_same_image")
    {
        IgnisTests::init_renderer();
        const IgnisTests::Golden::Lighting  lighting;
        const IgnisTests::Golden::Materials materials;
        Scene                               scene;
        IgnisTests::Golden::build_scene(scene, materials);
        add_row(scene, 9, 1.1f);
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-2.0f, 1.5f, 1.0f}, {-0.6f, 0.6f, 0.6f});
        const CameraData camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});

        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            Renderer::set_shading_path(path);
            for (const uint32_t samples : {1u, 4u})
            {
                if (path == ShadingPath::Deferred && samples > 1)
                {
                    continue;
                }
                CAPTURE(samples);
                CAPTURE(static_cast<int>(path));
                Renderer::set_msaa_samples(samples);
                Renderer::set_gpu_culling(false);
                const IgnisTests::Image cpu = IgnisTests::render(scene, camera, k_size);
                Renderer::set_gpu_culling(true);
                const IgnisTests::Image gpu = IgnisTests::render(scene, camera, k_size);
                CHECK(differing(cpu, gpu) == 0);
            }
        }
        Renderer::set_shading_path(RendererConfig{}.shading_path);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    TEST_CASE("both_paths_cast_the_same_shadows")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {12.0f, 0.2f, 12.0f});
        add_row(scene, 9, 1.1f);
        IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {0.0f, 1.5f, 1.0f})
            .get_component<MaterialComponent>()
            .alpha_cutoff = 0.5f;

        Entity sun                                               = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>().intensity = Photometry::legacy_lux(1.0f);
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.2f});

        const auto place = [&](const char* name, const Math::Vec3f& position)
        {
            Entity lamp                                       = scene.create_entity(name);
            lamp.add_component<TransformComponent>().position = position;
            return lamp;
        };
        auto& point     = place("point", {-2.0f, 3.0f, 0.0f}).add_component<PointLightComponent>();
        point.radius    = 20.0f;
        point.intensity = Photometry::legacy_point_lumens(5.0f);
        Entity spot     = place("spot", {2.0f, 3.0f, -1.0f});
        auto&  cone     = spot.add_component<SpotLightComponent>();
        cone.radius     = 20.0f;
        cone.intensity  = Photometry::legacy_point_lumens(5.0f);
        IgnisTests::aim(spot, {-0.3f, -1.0f, 0.2f});
        Entity rect    = place("rect", {0.0f, 4.0f, 2.0f});
        auto&  area    = rect.add_component<RectLightComponent>();
        area.radius    = 20.0f;
        area.intensity = Photometry::legacy_point_lumens(5.0f);
        IgnisTests::aim(rect, {0.0f, -1.0f, -0.3f});

        const CameraData camera = IgnisTests::look_from({0.5f, 4.0f, -6.0f}, {0.0f, 0.5f, 0.0f});
        Renderer::set_gpu_culling(false);
        const IgnisTests::Image cpu = IgnisTests::render(scene, camera, k_size);
        Renderer::set_gpu_culling(true);
        const IgnisTests::Image gpu = IgnisTests::render(scene, camera, k_size);
        CHECK(differing(cpu, gpu) == 0);
    }

    TEST_CASE("a_dispatch_takes_its_size_from_a_buffer")
    {
        IgnisTests::init_renderer();
        // The cull kernel over two thread groups, 64 instances each.
        constexpr uint32_t k_count = 100;
        const auto         buffer  = [](const void* data, uint32_t size, GRIBufferUsage usage)
        {
            GRIBufferDesc desc;
            desc.size  = size;
            desc.usage = usage;
            return RenderSystem::get_gri()->create_buffer(desc, data);
        };
        Vector<CullProxy>       spheres(k_count, CullProxy{{0.0f, 0.0f, 0.0f}, 1.0f});
        Vector<GPUInstanceData> instances(k_count);
        for (GPUInstanceData& instance : instances)
        {
            instance.draw_group = 0;
        }
        const Vector<uint32_t> zeros(k_count, 0);
        DrawIndexedArguments   args{};
        const uint32_t         groups[3] = {2, 1, 1};
        GPUCullConstants       constants{};
        for (Math::Vec4f& plane : constants.planes)
        {
            plane = {0.0f, 0.0f, 0.0f, 1.0f};
        }
        constants.instance_count = k_count;

        const GRIBufferUsage storage  = GRIBufferUsage::StorageBuffer;
        const GRIBufferPtr   bounds   = buffer(spheres.data(), k_count * sizeof(CullProxy), storage);
        const GRIBufferPtr   table    = buffer(instances.data(), k_count * sizeof(GPUInstanceData), storage);
        const GRIBufferPtr   indices  = buffer(zeros.data(), k_count * sizeof(uint32_t), storage);
        const GRIBufferPtr   counted  = buffer(&args, sizeof(args), storage | GRIBufferUsage::Dynamic);
        const GRIBufferPtr   size     = buffer(groups, sizeof(groups), GRIBufferUsage::IndirectBuffer);
        const GRIBufferPtr   uniforms = buffer(&constants, sizeof(constants), GRIBufferUsage::UniformBuffer);
        const auto           cull     = Renderer::get_global_cache().get_cull_pipeline();

        Renderer::begin_frame(nullptr);
        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_compute_pass({}, {});
        ShaderBinder binder(cmd, *cull);
        binder.uniform_buffer("g_cull", uniforms.get());
        binder.storage_buffer("g_bounds", bounds.get());
        binder.storage_buffer("g_instances", table.get());
        binder.storage_buffer("g_visible", indices.get());
        binder.storage_buffer("g_args", counted.get());
        cmd.dispatch_indirect(size.get(), 0);
        cmd.end_compute_pass();
        Renderer::end_frame();
        RenderSystem::get_gri()->wait_for_frames(0);

        RenderSystem::get_gri()->read_buffer(counted.get(), &args, sizeof(args));
        CHECK(args.instance_count == k_count);
    }
}
