#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Core/Renderer.h"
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
}
