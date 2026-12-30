#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Scene/SceneCapture.h"

using namespace Ignis;

namespace
{
constexpr uint32_t k_size = 32;

void add_glowing_box(Scene& scene, Math::Vec3f position, Math::Vec3f colour)
{
    Entity box               = IgnisTests::add_shape(scene, PrimitiveShape::Cube, position);
    auto&  material          = box.get_component<MaterialComponent>();
    material.albedo_colour   = {0.0f, 0.0f, 0.0f, 1.0f};
    material.emissive_colour = {colour.x, colour.y, colour.z, 1.0f};
}

// The half floats of one texel of a face, mip 0.
Math::Vec4f texel(GRITexture2D* cubes, uint32_t slice, uint32_t x, uint32_t y)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(cubes, slice, 0, bytes);
    const __fp16* p = reinterpret_cast<const __fp16*>(bytes.data()) + (y * k_size + x) * 4;
    return {float(p[0]), float(p[1]), float(p[2]), float(p[3])};
}

void check_capture()
{
    Scene scene;
    add_glowing_box(scene, {3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
    // Off both axes of the face it is on, so a mirrored or turned face misses it.
    add_glowing_box(scene, {2.0f, 1.2f, -6.0f}, {0.0f, 1.0f, 0.0f});

    GRITexture2DDesc desc;
    desc.width = desc.height    = k_size;
    desc.num_mip_levels         = 3;
    desc.array_layers           = 2;
    desc.format                 = GRIPixelFormat::RGBA16Float;
    desc.allow_unordered_access = true;
    const GRITexture2DPtr cubes = RenderSystem::get_gri()->create_cubemap(desc);

    SceneCapture capture;
    capture.capture(scene, {0.0f, 0.0f, 0.0f}, cubes.get(), 1);

    const Math::Vec4f red = texel(cubes.get(), 6 + 0, k_size / 2, k_size / 2);
    CHECK(red.x > 10.0f);
    CHECK(red.y < 1.0f);
    CHECK(red.w == doctest::Approx(1.0f));
    const Math::Vec4f open = texel(cubes.get(), 6 + 2, k_size / 2, k_size / 2);
    CHECK(open.w == 0.0f);
    // Face -Z looks along (-s, -t, -1): the box at (2, 1.2, -6) is at s = -1/3, t = -0.2.
    const Math::Vec4f green = texel(cubes.get(), 6 + 5, k_size / 3, (k_size * 2) / 5);
    CHECK(green.y > 10.0f);
    CHECK(green.x < 1.0f);
}
} // namespace

TEST_SUITE("Capture")
{
    TEST_CASE("a_capture_holds_what_surrounds_it_and_shows_where_the_sky_does")
    {
        IgnisTests::init_renderer();
        check_capture();
    }

    TEST_CASE("a_deferred_capture_does_too")
    {
        IgnisTests::init_renderer();
        Renderer::set_shading_path(ShadingPath::Deferred);
        check_capture();
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
    }

    TEST_CASE("probes_are_extracted_by_priority_with_their_box")
    {
        IgnisTests::init_gpu();
        Scene scene;
        for (int32_t priority : {0, 5})
        {
            Entity probe                                             = scene.create_entity("probe");
            probe.add_component<ReflectionProbeComponent>().priority = priority;
            probe.get_component<TransformComponent>().scale          = {4.0f, -2.0f, 6.0f};
        }
        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, 5.0f}));
        REQUIRE(rs.probes.size() == 2);
        CHECK(rs.probes[0].priority == 5);
        CHECK(rs.probes[0].half_extents.y == 1.0f);
    }
}
