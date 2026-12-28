#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/probe.h"
#include "../support/scene.h"

using namespace Ignis;

namespace
{

constexpr uint16_t k_half_one = 0x3C00, k_half_half = 0x3800, k_half_tenth = 0x2E66;

// A white sky, and a BRDF table that says single scattering keeps only 0.6 of the energy.
struct Furnace
{
    Furnace()
    {
        IgnisTests::init_renderer();
        const Vector<uint16_t> white(6 * 4, k_half_one);
        GRITexture2DDesc       cube;
        cube.width = cube.height = 1;
        cube.format              = GRIPixelFormat::RGBA16Float;
        cube.initial_data        = white.data();
        cube.initial_data_size   = white.size() * sizeof(uint16_t);
        const auto sky =
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_cubemap(cube), 1u, 1u, cube.format);
        Renderer::get_global_cache().set_scene_environment({sky, sky, sky});

        const uint16_t   table[2] = {k_half_half, k_half_tenth};
        GRITexture2DDesc lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = table;
        lut.initial_data_size  = sizeof(table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));
    }
    ~Furnace()
    {
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }
};

float filtered_roughness(const char* curvature)
{
    constexpr const char* k_hlsl = R"(
#include "BRDF.hlsl"
float4 PSMain(ProbeIn input) : SV_TARGET
{
    float3 N = normalize(float3(input.uv * CURVATURE, 1.0));
    return float4(filter_roughness(N, 0.2), 0.0, 0.0, 1.0);
}
)";
    return IgnisTests::probe_pixel(k_hlsl, {{"CURVATURE", curvature}})[0];
}

} // namespace

TEST_SUITE("Energy")
{
    TEST_CASE("a_rough_white_metal_returns_all_of_a_white_sky")
    {
        const Furnace furnace;
        Scene         scene;
        Entity        wall        = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {}, {6.0f, 6.0f, 1.0f});
        auto&         material    = wall.get_component<MaterialComponent>();
        material.metallic_factor  = 1.0f;
        material.roughness_factor = 1.0f;
        scene.create_entity("sky").add_component<SkyComponent>().type = SkyType::HDRI;

        // Indirect specular: 1.0 after ACES and gamma is 231; the uncompensated 0.6 is 190.
        const auto image = IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 64, 10);
        CHECK(image.at(0.0f, 0.0f).x == doctest::Approx(231.0f).epsilon(0.02));
    }

    TEST_CASE("roughness_rises_only_where_the_normal_varies_between_pixels")
    {
        CHECK(filtered_roughness("0.0") == doctest::Approx(0.2f).epsilon(0.02));
        CHECK(filtered_roughness("4.0") > 0.4f);
    }
}
