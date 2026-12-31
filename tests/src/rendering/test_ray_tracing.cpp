#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/RayTracing/RayScene.h"
#include "Ignis/Scene/SceneExtractor.h"
#include <chrono>
#include <random>
#include "Ignis/Rendering/Core/RenderSystem.h"

using namespace Ignis;

TEST_SUITE("RayTracing")
{
    TEST_CASE("rays_hit_the_placed_meshes")
    {
        IgnisTests::init_renderer();
        GRI* gri = RenderSystem::get_gri();

        // A unit quad facing +Z, after a vertex and three indices that are not its own.
        const Math::Vec3f vertices[] = {
            {9, 9, 9}, {-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}, {-0.5f, 0.5f, 0}};
        const uint32_t indices[] = {0, 0, 0, 0, 1, 2, 0, 2, 3};
        const auto     buffer    = [&](const void* data, uint32_t size)
        {
            GRIBufferDesc desc;
            desc.size  = size;
            desc.usage = GRIBufferUsage::VertexBuffer;
            return gri->create_buffer(desc, data);
        };
        const GRIBufferPtr vb = buffer(vertices, sizeof(vertices));
        const GRIBufferPtr ib = buffer(indices, sizeof(indices));

        const GRIAccelerationStructurePtr quad = gri->create_mesh_acceleration_structure(
            {vb.get(), static_cast<uint32_t>(sizeof(Math::Vec3f)), ib.get(), 3, 6, 1});
        REQUIRE(quad.get());
        const Math::Mat4f mirrored =
            Math::translate(Math::Vec3f{3.0f, 0.0f, -2.0f}) * Math::scale(Math::Vec3f{-1.0f, 1.0f, 1.0f});
        const GRIAccelerationStructurePtr scene =
            gri->create_ray_scene({{Math::Mat4f::identity(), quad, 7}, {mirrored, quad, 8}});
        REQUIRE(scene.get());

        const GRIRay       rays[]     = {{{0, 0, 5}, 0, {0, 0, -1}, 100},  // the first quad's front
                                         {{3, 0, 5}, 0, {0, 0, -1}, 100},  // the mirrored one's, which still faces +Z
                                         {{0, 0, -5}, 0, {0, 0, 1}, 100},  // the first one's back
                                         {{0, 2, 5}, 0, {0, 0, -1}, 100}}; // past everything
        const GRIBufferPtr ray_buffer = buffer(rays, sizeof(rays));
        const GRIBufferPtr hit_buffer = buffer(nullptr, 4 * sizeof(GRIRayHit));

        Renderer::begin_frame(nullptr);
        RenderSystem::get_command_list().trace_rays(scene.get(), ray_buffer.get(), hit_buffer.get(), 4);
        RenderSystem::get_command_list().memory_barrier(hit_buffer.get(), GRIAccessFlags::ComputeWrite,
                                                        GRIAccessFlags::TransferSrc);
        Renderer::end_frame();
        gri->wait_for_frames(0);

        GRIRayHit hits[4];
        gri->read_buffer(hit_buffer.get(), hits, sizeof(hits));
        CHECK(hits[0].t == doctest::Approx(5.0f));
        CHECK(hits[0].instance == 7);
        CHECK(hits[0].front_face == 1);
        CHECK(hits[1].t == doctest::Approx(7.0f));
        CHECK(hits[1].instance == 8);
        CHECK(hits[1].front_face == 1);
        CHECK(hits[2].front_face == 0);
        CHECK(hits[3].t < 0.0f);
    }

    TEST_CASE("the_ray_view_sees_what_the_raster_does")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 2.0f});
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 6.0f});

        const IgnisTests::Image seen = IgnisTests::render(scene, camera, 64, 31);
        // The cube in the middle, coloured and facing the ray; nothing in the corner.
        CHECK(seen.at(0.0f, 0.0f).y > 20.0f);
        CHECK(seen.at(-0.9f, 0.9f).y == 0.0f);
        CHECK(seen.at(-0.9f, 0.9f).x == 0.0f);
    }

    // Set IG_BENCH=1 to print how many rays a second the GPU traces.
    TEST_CASE("throughput")
    {
        if (!std::getenv("IG_BENCH"))
        {
            return;
        }
        IgnisTests::init_renderer();
        GRI*         gri = RenderSystem::get_gri();
        std::mt19937 random(7);
        const auto   between = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(random); };

        // A walled room, 20 m a side, holding 400 turned boxes and spheres.
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0, -10, 0}, {20, 0.2f, 20});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0, 10, 0}, {20, 0.2f, 20});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-10, 0, 0}, {0.2f, 20, 20});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {10, 0, 0}, {0.2f, 20, 20});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0, 0, -10}, {20, 20, 0.2f});
        for (int i = 0; i < 400; ++i)
        {
            const float size = between(0.3f, 1.2f);
            IgnisTests::add_shape(scene, i % 2 ? PrimitiveShape::Sphere : PrimitiveShape::Cube,
                                  {between(-9, 9), between(-9, 9), between(-9, 9)}, {size, size, size});
        }
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 25.0f});
        IgnisTests::render(scene, camera); // resolves materials and uploads the geometry
        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, camera);

        RayScene   ray_scene;
        const auto start  = std::chrono::steady_clock::now();
        auto*      traced = ray_scene.update(rs);
        const auto built  = std::chrono::steady_clock::now();
        REQUIRE(traced);
        std::printf("instances %zu, build %.1f ms\n", rs.caster_proxies.size(),
                    std::chrono::duration<double, std::milli>(built - start).count());

        const auto measure = [&](const char* name, const Vector<GRIRay>& rays)
        {
            GRIBufferDesc desc;
            desc.usage                = GRIBufferUsage::StorageBuffer;
            desc.size                 = static_cast<uint32_t>(rays.size() * sizeof(GRIRay));
            const GRIBufferPtr input  = gri->create_buffer(desc, rays.data());
            desc.size                 = static_cast<uint32_t>(rays.size() * sizeof(GRIRayHit));
            const GRIBufferPtr output = gri->create_buffer(desc);
            Vector<float>      times;
            for (int frame = 0; frame < 30; ++frame)
            {
                Renderer::begin_frame(nullptr);
                RenderSystem::get_command_list().trace_rays(traced, input.get(), output.get(),
                                                            static_cast<uint32_t>(rays.size()));
                RenderSystem::get_command_list().memory_barrier(output.get(), GRIAccessFlags::ComputeWrite,
                                                                GRIAccessFlags::TransferSrc);
                Renderer::end_frame();
                gri->wait_for_frames(0);
                times.push_back(gri->get_frame_milliseconds());
            }
            std::sort(times.begin(), times.end());
            Vector<GRIRayHit> hits(rays.size());
            gri->read_buffer(output.get(), hits.data(), desc.size);
            const size_t found = std::count_if(hits.begin(), hits.end(), [](const GRIRayHit& h) { return h.t >= 0; });
            std::printf("%s: %zu rays, %.2f ms, %.0f Mrays/s, %.0f%% hit\n", name, rays.size(), times[15],
                        rays.size() / times[15] / 1000.0, 100.0 * found / rays.size());
        };

        Vector<GRIRay> primary;
        for (int y = 0; y < 720; ++y)
        {
            for (int x = 0; x < 1280; ++x)
            {
                const Math::Vec3f to{(x - 640) / 640.0f * 0.7f, (360 - y) / 640.0f * 0.7f, -1.0f};
                primary.push_back({{0, 0, 25}, 0, Math::normalized(to), 1000});
            }
        }
        measure("camera", primary);

        // As a probe casts them: many directions from each of many points.
        for (const uint32_t count : {32768u, 262144u})
        {
            Vector<GRIRay> scattered;
            Math::Vec3f    origin{};
            while (scattered.size() < count)
            {
                if (scattered.size() % 128 == 0)
                {
                    origin = {between(-9, 9), between(-9, 9), between(-9, 9)};
                }
                const float z = between(-1, 1), a = between(0, 6.2831853f), r = Math::sqrt(1 - z * z);
                scattered.push_back({origin, 0, {r * Math::cos(a), r * Math::sin(a), z}, 1000});
            }
            measure("scattered", scattered);
        }
    }
}
