#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"

#include <cstdlib>

using namespace Ignis;
using namespace IgnisTests::Golden;

namespace
{

IgnisTests::Image render_golden_scene(const Scene& scene, bool dither, int32_t shift = 0, bool temporal = false)
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    Scene&         source = const_cast<Scene&>(scene);
    extractor.prepare(source);
    view.resize(k_size, k_size);
    view.dither             = dither;
    view.pre_exposure_shift = shift;
    view.temporal_aa        = temporal;

    const CameraData camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});
    for (int frame = 0; frame < (temporal ? 8 : 1); ++frame)
    {
        // The history is rescaled when the factor changes under it.
        view.pre_exposure_shift = temporal && frame < 4 ? 0 : shift;
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(source, camera), builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }

    IgnisTests::Image image;
    image.size = k_size;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
    return image;
}

float srgb(float x)
{
    return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;
}

using Rgb = Array<float, 3>;

Rgb transform(const float (&m)[9], const Rgb& v)
{
    return {m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
            m[6] * v[0] + m[7] * v[1] + m[8] * v[2]};
}

Rgb reference_aces(Rgb c)
{
    for (float& x : c)
    {
        x = std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
    }
    return c;
}

Rgb reference_pbr_neutral(Rgb c)
{
    const float low    = std::min({c[0], c[1], c[2]});
    const float offset = low < 0.08f ? low - 6.25f * low * low : 0.04f;
    for (float& x : c)
    {
        x -= offset;
    }
    const float peak = std::max({c[0], c[1], c[2]});
    if (peak < 0.76f)
    {
        return c;
    }
    const float compressed = 1.0f - 0.24f * 0.24f / (peak + 0.24f - 0.76f);
    const float g          = 1.0f - 1.0f / (0.15f * (peak - compressed) + 1.0f);
    for (float& x : c)
    {
        x = x * compressed / peak * (1.0f - g) + compressed * g;
    }
    return c;
}

Rgb reference_agx(Rgb c, AgXLook look)
{
    const float to_rec2020[9]   = {0.6274f, 0.3293f, 0.0433f, 0.0691f, 0.9195f, 0.0113f, 0.0164f, 0.0880f, 0.8956f};
    const float from_rec2020[9] = {1.6605f,  -0.5876f, -0.0728f, -0.1246f, 1.1329f,
                                   -0.0083f, -0.0182f, -0.1006f, 1.1187f};
    const float inset[9]        = {0.856627f, 0.095121f, 0.048252f, 0.137319f, 0.761242f,
                                   0.101439f, 0.111898f, 0.076799f, 0.811302f};
    const float outset[9]       = {1.127101f,  -0.110607f, -0.016494f, -0.141330f, 1.157824f,
                                   -0.016494f, -0.141330f, -0.110607f, 1.251936f};
    c                           = transform(inset, transform(to_rec2020, c));
    for (float& x : c)
    {
        const float v = std::clamp((std::log2(std::max(x, 1e-10f)) + 12.47393f) / 16.5f, 0.0f, 1.0f);
        float       p = -17.86f;
        for (const float k : {78.01f, -126.7f, 92.06f, -28.72f, 4.361f, -0.1718f, 0.002857f})
        {
            p = p * v + k;
        }
        x = p;
    }
    if (look != AgXLook::None)
    {
        const bool golden = look == AgXLook::Golden;
        const Rgb  slope  = golden ? Rgb{1.0f, 0.9f, 0.5f} : Rgb{1.0f, 1.0f, 1.0f};
        for (int i = 0; i < 3; ++i)
        {
            c[i] = std::pow(std::max(c[i] * slope[i], 0.0f), golden ? 0.8f : 1.35f);
        }
        const float luma = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
        for (float& x : c)
        {
            x = luma + (golden ? 1.3f : 1.4f) * (x - luma);
        }
    }
    c = transform(outset, c);
    for (float& x : c)
    {
        x = std::pow(std::max(x, 0.0f), 2.2f);
    }
    c = transform(from_rec2020, c);
    for (float& x : c)
    {
        x = std::clamp(x, 0.0f, 1.0f);
    }
    return c;
}

} // namespace

TEST_SUITE("Post")
{
    TEST_CASE("pre_exposure_changes_no_pixel")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        for (const SkyType sky : {SkyType::HDRI, SkyType::Atmosphere})
        {
            Scene scene;
            build_scene(scene, materials);
            add_more_lights(scene);
            for (auto [entity, component] : scene.registry().view<SkyComponent>().each())
            {
                component.type = sky;
            }
            auto& glow = IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {0.0f, 0.4f, -1.4f}, {0.6f, 0.6f, 0.6f})
                             .get_component<MaterialComponent>();
            glow.emissive_colour                                = {0.9f, 0.6f, 0.3f, 1.0f};
            Entity panel                                        = scene.create_entity("panel");
            panel.add_component<TransformComponent>().position  = {-2.0f, 2.0f, -1.0f};
            panel.add_component<RectLightComponent>().intensity = Photometry::legacy_rect_lumens(6.0f);
            IgnisTests::aim(panel, {0.5f, -0.8f, 0.3f});

            for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
            {
                Renderer::set_shading_path(path);
                for (const bool temporal : {false, true})
                {
                    const IgnisTests::Image base = render_golden_scene(scene, false, 0, temporal);
                    for (const int32_t shift : {-4, 4})
                    {
                        const IgnisTests::Image moved = render_golden_scene(scene, false, shift, temporal);
                        int                     apart = 0;
                        for (size_t i = 0; i < base.bgra.size(); ++i)
                        {
                            apart += std::abs(int(base.bgra[i]) - int(moved.bgra[i])) > 1;
                        }
                        INFO("sky " << int(sky) << " path " << int(path) << " temporal " << temporal << " shift "
                                    << shift);
                        CHECK(apart == 0);
                    }
                }
            }
            Renderer::set_shading_path(ShadingPath::ForwardPlus);
        }
    }

    TEST_CASE("grading_does_what_its_controls_say")
    {
        IgnisTests::init_renderer();
        const auto frame = [](auto&& configure, float vignette = 0.0f)
        {
            Scene  scene;
            Entity quad =
                IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, 0.0f}, {40.0f, 40.0f, 40.0f});
            auto& material              = quad.get_component<MaterialComponent>();
            material.emissive_colour    = {0.8f, 0.5f, 0.3f, 1.0f};
            material.emissive_intensity = 6000.0f;
            Entity post                 = scene.create_entity("post");
            configure(post.add_component<ColourGradingComponent>());
            post.add_component<VignetteComponent>().strength = vignette;
            return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
        };
        const auto plain  = frame([](ColourGradingComponent&) {});
        const auto centre = plain.at(0.0f, 0.0f);

        const auto grey = frame([](ColourGradingComponent& p) { p.saturation = 0.0f; }).at(0.0f, 0.0f);
        CHECK(std::abs(grey.x - grey.y) <= 1.0f);
        CHECK(std::abs(grey.y - grey.z) <= 1.0f);

        const auto warm = frame([](ColourGradingComponent& p) { p.temperature = 0.5f; }).at(0.0f, 0.0f);
        const auto cool = frame([](ColourGradingComponent& p) { p.temperature = -0.5f; }).at(0.0f, 0.0f);
        CHECK(warm.x - warm.z > centre.x - centre.z + 10.0f);
        CHECK(cool.x - cool.z < centre.x - centre.z - 10.0f);

        const auto green = frame([](ColourGradingComponent& p) { p.tint = -0.8f; }).at(0.0f, 0.0f);
        CHECK(green.y - green.x > centre.y - centre.x + 5.0f);

        CHECK(frame([](ColourGradingComponent& p) { p.gain = {0.5f, 0.5f, 0.5f}; }).at(0.0f, 0.0f).x <
              centre.x - 20.0f);
        CHECK(frame([](ColourGradingComponent& p) { p.lift = {0.1f, 0.1f, 0.1f}; }).at(0.0f, 0.0f).z >
              centre.z + 10.0f);
        CHECK(frame([](ColourGradingComponent& p) { p.gamma = {2.0f, 2.0f, 2.0f}; }).at(0.0f, 0.0f).z >
              centre.z + 10.0f);
        const auto punchy = frame([](ColourGradingComponent& p) { p.contrast = 1.6f; }).at(0.0f, 0.0f);
        CHECK(punchy.x - punchy.z > centre.x - centre.z + 10.0f);

        const auto edged = frame([](ColourGradingComponent&) {}, 1.0f);
        CHECK(edged.at(0.0f, 0.0f).x == centre.x);
        CHECK(edged.at(0.9f, 0.9f).x < plain.at(0.9f, 0.9f).x - 30.0f);
    }

    TEST_CASE("a_lookup_table_maps_the_encoded_image")
    {
        IgnisTests::init_renderer();
        const Path dir   = IgnisTests::make_temp_dir("colour_lut");
        const auto write = [&](const char* name, bool invert)
        {
            String text = "TITLE \"test\"\nLUT_3D_SIZE 2\n";
            for (int i = 0; i < 8; ++i)
            {
                for (int c = 0; c < 3; ++c)
                {
                    const int v = (i >> c) & 1;
                    text += std::to_string(invert ? 1 - v : v) + (c < 2 ? " " : "\n");
                }
            }
            BinaryWriter(dir / name).write_bytes(text.data(), text.size());
        };
        write("identity.cube", false);
        write("invert.cube", true);

        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.asset_root          = dir;
        config.engine_shaders_root = IG_ENGINE_SHADERS_DIR;
        config.enable_file_watcher = false;
        AssetManager::get().shutdown();
        AssetManager::get().init(config);
        const AssetID identity = AssetManager::get().import(dir / "identity.cube", AssetType::ColourLut, true);
        const AssetID invert   = AssetManager::get().import(dir / "invert.cube", AssetType::ColourLut, true);

        const auto frame = [](AssetID table)
        {
            Scene  scene;
            Entity quad =
                IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, 0.0f}, {40.0f, 40.0f, 40.0f});
            auto& material              = quad.get_component<MaterialComponent>();
            material.emissive_colour    = {0.8f, 0.5f, 0.3f, 1.0f};
            material.emissive_intensity = 6000.0f;
            scene.create_entity("post").add_component<ColourGradingComponent>().lut = table;
            return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f})).at(0.0f, 0.0f);
        };
        const auto plain = frame(AssetID{0});
        const auto same  = frame(identity);
        const auto other = frame(invert);
        CHECK(std::abs(same.x - plain.x) <= 1.0f);
        CHECK(std::abs(same.z - plain.z) <= 1.0f);
        CHECK(std::abs(other.x - (255.0f - plain.x)) <= 2.0f);
        CHECK(std::abs(other.z - (255.0f - plain.z)) <= 2.0f);
        AssetManager::get().shutdown();
    }

    TEST_CASE("bloom_spreads_light_without_making_any")
    {
        IgnisTests::init_renderer();
        const auto frame = [](float size, float nits, bool bloom, float intensity)
        {
            Scene  scene;
            Entity quad = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, 0.0f}, {size, size, size});
            auto&  material             = quad.get_component<MaterialComponent>();
            material.emissive_colour    = {1.0f, 1.0f, 1.0f, 1.0f};
            material.emissive_intensity = nits;
            if (bloom)
            {
                scene.create_entity("post").add_component<BloomComponent>().intensity = intensity;
            }
            return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 128);
        };

        // A field that fills the view has nowhere to spread to.
        const auto plain = frame(40.0f, 3000.0f, false, 0.0f);
        const auto full  = frame(40.0f, 3000.0f, true, 1.0f);
        CHECK(std::abs(full.at(0.0f, 0.0f).x - plain.at(0.0f, 0.0f).x) <= 1.0f);
        CHECK(std::abs(full.at(0.8f, 0.8f).x - plain.at(0.8f, 0.8f).x) <= 1.0f);

        CHECK(frame(0.3f, 4.0e5f, true, 0.0f).bgra == frame(0.3f, 4.0e5f, false, 0.0f).bgra);

        const auto  glow  = frame(0.3f, 4.0e5f, true, 0.2f);
        const float near_ = glow.at(0.15f, 0.0f).x;
        const float mid   = glow.at(0.35f, 0.0f).x;
        const float far_  = glow.at(0.8f, 0.0f).x;
        CHECK(near_ > 20.0f);
        CHECK(near_ > mid);
        CHECK(mid > far_);

        // An infinite pixel stays where it is.
        const auto broken = frame(0.3f, std::numeric_limits<float>::infinity(), true, 0.2f);
        CHECK(broken.at(0.8f, 0.0f).x < 40.0f);
    }

    TEST_CASE("the_post_debug_views_show_their_own_colours")
    {
        IgnisTests::init_renderer();
        const auto frame = [](float size, float nits, bool bloom, uint32_t mode)
        {
            Scene  scene;
            Entity quad = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, 0.0f}, {size, size, size});
            auto&  material             = quad.get_component<MaterialComponent>();
            material.emissive_colour    = {1.0f, 1.0f, 1.0f, 1.0f};
            material.emissive_intensity = nits;
            if (bloom)
            {
                scene.create_entity("post").add_component<BloomComponent>().intensity = 0.0f;
            }
            return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 128, mode);
        };

        const auto dim    = frame(40.0f, 180.0f, false, k_luminance_debug_mode);
        const auto bright = frame(40.0f, 18000.0f, false, k_luminance_debug_mode);
        CHECK(dim.at(0.0f, 0.0f).z > dim.at(0.0f, 0.0f).x + 50.0f);
        CHECK(bright.at(0.0f, 0.0f).x > bright.at(0.0f, 0.0f).z + 50.0f);

        // The spread light alone, even where the scene mixes none of it in: it reaches beyond the shape.
        CHECK(frame(0.3f, 4.0e5f, true, k_bloom_debug_mode).at(0.35f, 0.0f).x > 20.0f);
        CHECK(frame(0.3f, 4.0e5f, false, k_bloom_debug_mode).at(0.35f, 0.0f).x < 2.0f);
    }

    TEST_CASE("each_tonemapper_matches_its_reference")
    {
        struct Operator
        {
            Tonemapper tonemapper;
            AgXLook    look;
        };
        const Operator operators[] = {{Tonemapper::ACES, AgXLook::None},
                                      {Tonemapper::Neutral, AgXLook::None},
                                      {Tonemapper::AgX, AgXLook::None},
                                      {Tonemapper::AgX, AgXLook::Punchy},
                                      {Tonemapper::AgX, AgXLook::Golden}};
        const Rgb      colours[]   = {
            {0.05f, 0.05f, 0.05f}, {0.5f, 0.5f, 0.5f}, {0.8f, 0.2f, 0.1f}, {4.0f, 1.0f, 0.25f}, {16.0f, 16.0f, 16.0f}};

        for (const Operator& op : operators)
        {
            for (const Rgb& colour : colours)
            {
                Scene  scene;
                Entity quad = IgnisTests::add_shape(scene, PrimitiveShape::Plane);
                // The colour is authored in sRGB; anything brighter than one goes into the intensity.
                const float scale        = std::max({1.0f, colour[0], colour[1], colour[2]});
                auto&       material     = quad.get_component<MaterialComponent>();
                material.emissive_colour = {srgb(colour[0] / scale), srgb(colour[1] / scale), srgb(colour[2] / scale),
                                            1.0f};
                material.emissive_intensity = Photometry::legacy_nits(scale);
                auto& curve                 = scene.create_entity("post").add_component<TonemapComponent>();
                curve.tonemapper            = op.tonemapper;
                curve.agx_look              = op.look;

                const auto image = IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
                const Rgb  want  = op.tonemapper == Tonemapper::ACES      ? reference_aces(colour)
                                   : op.tonemapper == Tonemapper::Neutral ? reference_pbr_neutral(colour)
                                                                          : reference_agx(colour, op.look);
                const auto got   = image.at(0.0f, 0.0f);
                INFO("operator " << int(op.tonemapper) << " look " << int(op.look) << " colour " << colour[0]);
                CHECK(std::abs(got.x - 255.0f * srgb(want[0])) <= 1.5f);
                CHECK(std::abs(got.y - 255.0f * srgb(want[1])) <= 1.5f);
                CHECK(std::abs(got.z - 255.0f * srgb(want[2])) <= 1.5f);
            }
        }
    }

    TEST_CASE("dither_moves_no_pixel_by_more_than_one_code_and_keeps_the_mean")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        Scene           scene;
        build_scene(scene, materials);

        const IgnisTests::Image plain    = render_golden_scene(scene, false);
        const IgnisTests::Image dithered = render_golden_scene(scene, true);
        REQUIRE(plain.bgra.size() == dithered.bgra.size());

        int     changed = 0, worst = 0;
        int64_t drift = 0;
        for (size_t i = 0; i < plain.bgra.size(); ++i)
        {
            const int difference = int(dithered.bgra[i]) - int(plain.bgra[i]);
            changed += difference != 0;
            worst = std::max(worst, std::abs(difference));
            drift += difference;
        }
        CHECK(changed > static_cast<int>(plain.bgra.size() / 20));
        CHECK(worst <= 1);
        CHECK(std::abs(static_cast<double>(drift) / plain.bgra.size()) < 0.05);
        CHECK(render_golden_scene(scene, false).bgra == plain.bgra);
    }
}
