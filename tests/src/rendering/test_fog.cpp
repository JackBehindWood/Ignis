#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

#include <numbers>

using namespace Ignis;

namespace
{

constexpr uint32_t k_size  = 64;
constexpr float    k_grey  = 128.0f / 255.0f; // what the sky's cube holds
constexpr float    k_nits  = 10000.0f;
constexpr float    k_lux   = 20000.0f;
constexpr float    k_pi    = std::numbers::pi_v<float>;
constexpr float    k_slope = 0.70710678f; // of a ray pitched 45 degrees

// A sky of one brightness from every side.
struct FlatSky
{
    FlatSky()
    {
        IgnisTests::init_renderer();
        GRITexture2DDesc desc;
        desc.width = desc.height   = 4;
        desc.format                = GRIPixelFormat::RGBA8Unorm;
        desc.is_cubemap            = true;
        GRITexture2DPtr       cube = RenderSystem::get_gri()->create_cubemap(desc);
        const Vector<uint8_t> texels(16 * 4, 128);
        for (uint32_t face = 0; face < 6; ++face)
        {
            RenderSystem::get_gri()->update_texture(cube.get(), face, 0, texels.data(), texels.size());
        }
        const auto maps = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
        Renderer::get_global_cache().set_scene_environment({maps, maps, maps});

        constexpr uint16_t k_table[2] = {0x3C00, 0x0000}; // all of F0 and no more
        GRITexture2DDesc   lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = k_table;
        lut.initial_data_size  = sizeof(k_table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));
    }
    ~FlatSky()
    {
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }
};

void add_sky(Scene& scene, float nits = k_nits)
{
    auto& sky     = scene.create_entity("sky").add_component<SkyComponent>();
    sky.type      = SkyType::HDRI;
    sky.intensity = nits;
}

// No fog until a test asks for some.
FogComponent& add_fog(Scene& scene, float density, float falloff, float albedo, float height = 0.0f)
{
    Entity entity                                         = scene.create_entity("fog");
    entity.add_component<TransformComponent>().position.y = height;
    auto& fog                                             = entity.add_component<FogComponent>();
    fog.density                                           = density;
    fog.height_falloff                                    = falloff;
    fog.albedo                                            = {albedo, albedo, albedo};
    fog.anisotropy                                        = 0.0f;
    return fog;
}

// A metal that reflects `tint` of what reaches it and scatters nothing.
void add_box(Scene& scene, Math::Vec3f position, Math::Vec3f scale, float tint, float roughness = 1.0f)
{
    Entity box                = IgnisTests::add_shape(scene, PrimitiveShape::Cube, position, scale);
    auto&  material           = box.get_component<MaterialComponent>();
    material.metallic_factor  = 1.0f;
    material.roughness_factor = roughness;
    material.albedo_colour    = {tint, tint, tint, 1.0f};
}

CameraData looking(Math::Vec3f eye, Math::Vec3f direction)
{
    const Math::Vec3f up = std::abs(direction.y) > 0.9f ? Math::Vec3f{0.0f, 0.0f, 1.0f} : Math::Vec3f{0.0f, 1.0f, 0.0f};
    return CameraData::from_matrices(Math::look_at(eye, eye + direction, up),
                                     Math::perspective_reversed(0.7854f, 1.0f, 0.1f, 1000.0f), eye);
}

// The linear scene colour.
Vector<float> draw(Scene& scene, const CameraData& camera, ShadingPath path = ShadingPath::ForwardPlus)
{
    Renderer::set_msaa_samples(1);
    Renderer::set_shading_path(path);
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(k_size, k_size);
    Renderer::begin_frame(nullptr);
    RGBuilder builder;
    renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();
    Renderer::set_shading_path(ShadingPath::ForwardPlus);
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);

    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.state().color_rt.get(), 0, 0, bytes);
    Vector<float> linear(bytes.size() / sizeof(__fp16));
    const auto*   halves = reinterpret_cast<const __fp16*>(bytes.data());
    for (size_t i = 0; i < linear.size(); ++i)
    {
        linear[i] = halves[i];
    }
    return linear;
}

float centre(const Vector<float>& linear)
{
    return linear[(k_size / 2 * k_size + k_size / 2) * 4];
}

// What a pixel shows of the flat sky alone, to measure the others against.
float clear_sky()
{
    Scene scene;
    add_sky(scene);
    return centre(draw(scene, looking({}, {0.0f, 0.0f, 1.0f})));
}

// Optical depth of height fog, summed finely.
float depth_of(float density, float falloff, float from_height, float rise, float from, float to)
{
    constexpr int k_steps = 2000;
    const float   step    = (to - from) / k_steps;
    float         depth   = 0.0f;
    for (int i = 0; i < k_steps; ++i)
    {
        depth += density * std::exp(-falloff * (from_height + rise * (from + (i + 0.5f) * step))) * step;
    }
    return depth;
}

} // namespace

TEST_SUITE("Fog")
{
    TEST_CASE("uniform_fog_dims_and_glows_by_the_distance")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
        const CameraData camera = looking({}, {0.0f, 0.0f, 1.0f});
        CHECK(centre(draw(scene, camera)) < 0.01f * sky);

        FogComponent& fog = add_fog(scene, 0.05f, 0.0f, 0.5f);
        CHECK(centre(draw(scene, camera)) == doctest::Approx(sky * 0.5f * (1.0f - std::exp(-1.0f))).epsilon(0.02));
        fog.start_distance = 10.0f;
        CHECK(centre(draw(scene, camera)) == doctest::Approx(sky * 0.5f * (1.0f - std::exp(-0.5f))).epsilon(0.02));
        fog.ambient_scale = 0.0f;
        CHECK(centre(draw(scene, camera)) < 0.01f * sky);
    }

    TEST_CASE("fog_thins_with_height")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 0.0f);
        add_fog(scene, 0.05f, 0.2f, 0.5f);
        const float depth = depth_of(0.05f, 0.2f, 10.0f, -k_slope, 0.0f, 10.0f / k_slope);
        CHECK(centre(draw(scene, looking({0.0f, 10.0f, 0.0f}, {0.0f, -1.0f, 1.0f}))) ==
              doctest::Approx(sky * 0.5f * (1.0f - std::exp(-depth))).epsilon(0.02));
    }

    TEST_CASE("the_sky_is_seen_through_the_fog")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        FogComponent&    fog = add_fog(scene, 0.5f, 0.5f, 0.25f);
        const CameraData up  = looking({}, {0.0f, 1.0f, 0.0f});
        const float      t   = std::exp(-1.0f);
        CHECK(centre(draw(scene, up)) == doctest::Approx(sky * (t + 0.25f * (1.0f - t))).epsilon(0.02));
        // Without thinning there is no end of it, whichever way one looks.
        fog.height_falloff = 0.0f;
        CHECK(centre(draw(scene, up)) == doctest::Approx(sky * 0.25f).epsilon(0.02));
        CHECK(centre(draw(scene, looking({}, {0.0f, -1.0f, 1.0f}))) == doctest::Approx(sky * 0.25f).epsilon(0.02));
    }

    TEST_CASE("sunlight_scatters_forward")
    {
        const FlatSky   flat;
        const float     per_nit = clear_sky() / (k_grey * k_nits); // the pre-exposure
        constexpr float k_g     = 0.6f;
        for (const float towards : {0.8f, -0.8f})
        {
            Scene scene;
            add_sky(scene, 0.0f);
            add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
            add_fog(scene, 0.05f, 0.0f, 0.5f).anisotropy = k_g;
            Entity sun                                   = scene.create_entity("sun");
            auto&  light                                 = sun.add_component<DirectionalLightComponent>();
            light.intensity                              = k_lux;
            light.cast_shadows                           = false;
            IgnisTests::aim(sun, {0.0f, -0.6f, -towards});
            const float phase =
                (1.0f - k_g * k_g) / (4.0f * k_pi * std::pow(1.0f + k_g * k_g - 2.0f * k_g * towards, 1.5f));
            CHECK(centre(draw(scene, looking({}, {0.0f, 0.0f, 1.0f}))) ==
                  doctest::Approx(0.5f * k_lux * per_nit * phase * (1.0f - std::exp(-1.0f))).epsilon(0.02));
        }
    }

    TEST_CASE("a_reflected_sky_is_seen_through_the_fog_too")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 1.0f, 0.0f);
        const CameraData camera = looking({0.0f, 5.0f, 0.0f}, {0.0f, -1.0f, 1.0f});
        const float      clear  = centre(draw(scene, camera));
        add_fog(scene, 0.05f, 0.2f, 0.0f);
        const float to_floor = depth_of(0.05f, 0.2f, 5.0f, -k_slope, 0.0f, 5.0f / k_slope);
        const float to_sky   = 0.05f / (0.2f * k_slope);
        CHECK(centre(draw(scene, camera)) == doctest::Approx(clear * std::exp(-to_floor - to_sky)).epsilon(0.02));
    }

    TEST_CASE("no_density_is_no_fog")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -1.5f, 6.0f}, {4.0f, 1.0f, 4.0f}, 0.7f);
        const CameraData    camera = looking({0.0f, 1.0f, 0.0f}, {0.0f, -0.3f, 1.0f});
        const Vector<float> clear  = draw(scene, camera);
        add_fog(scene, 0.0f, 0.0f, 1.0f);
        CHECK(draw(scene, camera) == clear);
    }

    TEST_CASE("both_paths_put_the_same_fog_in_front_of_everything")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 0.6f, 0.4f);
        add_box(scene, {-1.0f, 0.5f, 8.0f}, {1.0f, 1.0f, 1.0f}, 0.8f);
        Entity glowing = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {1.5f, 0.5f, 10.0f});
        glowing.get_component<MaterialComponent>().emissive_colour = {0.2f, 0.4f, 0.1f, 1.0f};
        const CameraData    camera                                 = looking({0.0f, 2.0f, 0.0f}, {0.0f, -0.2f, 1.0f});
        const Vector<float> clear                                  = draw(scene, camera);
        add_fog(scene, 0.08f, 0.1f, 0.8f);
        const Vector<float> forward  = draw(scene, camera, ShadingPath::ForwardPlus);
        const Vector<float> deferred = draw(scene, camera, ShadingPath::Deferred);
        size_t              changed  = 0;
        size_t              apart    = 0;
        for (size_t i = 0; i < forward.size(); ++i)
        {
            changed += std::abs(forward[i] - clear[i]) > 0.02f * clear[i] ? 1 : 0;
            apart += std::abs(forward[i] - deferred[i]) > 0.02f * std::max(forward[i], 0.01f) ? 1 : 0;
        }
        CHECK(changed > forward.size() / 3);
        CHECK(apart < forward.size() / 100);
    }
}
