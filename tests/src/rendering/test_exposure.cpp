#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

using namespace Ignis;

namespace
{

// A plane that fills the view and glows with a known luminance, seen by one adapting view.
struct Field
{
    Scene          scene;
    Entity         plane, post;
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;

    Field()
    {
        IgnisTests::init_renderer();
        plane = IgnisTests::add_shape(scene, PrimitiveShape::Plane, {0.0f, 0.0f, 0.0f}, {40.0f, 40.0f, 40.0f});
        plane.get_component<MaterialComponent>().emissive_colour = {1.0f, 1.0f, 1.0f, 1.0f};
        post                                                     = scene.create_entity("post");
        auto& settings                                           = post.add_component<PostProcessComponent>();
        settings.exposure_mode                                   = ExposureMode::Auto;
        settings.min_ev100                                       = -6.0f;
        settings.max_ev100                                       = 22.0f;
        view.resize(64, 64);
        view.auto_exposure = true;
        view.delta_time    = 0.1f;
    }

    void nits(float value)
    {
        plane.get_component<MaterialComponent>().emissive_intensity = value;
    }

    float render(int frames = 1)
    {
        extractor.prepare(scene);
        for (int i = 0; i < frames; ++i)
        {
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(
                view,
                renderer.render_scene(view, extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f})),
                                      builder),
                builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
        }
        IgnisTests::Image image;
        image.size = 64;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
        return image.at(0.0f, 0.0f).x;
    }

    float ev()
    {
        float values[4] = {};
        RenderSystem::get_gri()->read_buffer(view.state().exposure.get(), values, sizeof(values));
        return values[0];
    }
};

} // namespace

TEST_SUITE("Exposure")
{
    TEST_CASE("a_uniform_field_is_metered_to_middle_grey_whatever_its_brightness")
    {
        for (const float nits : {50.0f, 4000.0f, 200000.0f})
        {
            Field field;
            field.nits(nits);
            const float shown = field.render(6);
            CAPTURE(nits);
            CHECK(std::abs(field.ev() - std::log2(nits * 8.0f)) < 0.1f);
            // ACES of 1 / (1.2 * 8), encoded.
            CHECK(std::abs(shown - 102.0f) < 4.0f);
        }
    }

    TEST_CASE("adaptation_follows_the_exponential_and_a_cut_snaps")
    {
        Field field;
        field.nits(100.0f);
        field.render(3);
        const float dark = field.ev();
        field.nits(10000.0f);
        field.render(5);
        const float bright = std::log2(10000.0f * 8.0f);
        // Brighter: speed 3 per second, over five steps of 0.1 s.
        CHECK(std::abs(field.ev() - (bright + (dark - bright) * std::exp(-1.5f))) < 0.15f);

        field.view.reset_history();
        field.render();
        CHECK(std::abs(field.ev() - bright) < 0.15f);

        field.nits(100.0f);
        field.render(5);
        // Darker: speed 1 per second.
        CHECK(std::abs(field.ev() - (dark + (bright - dark) * std::exp(-0.5f))) < 0.15f);
    }

    TEST_CASE("the_limits_hold_and_compensation_brightens")
    {
        Field field;
        field.nits(100.0f);
        auto&       settings  = field.post.get_component<PostProcessComponent>();
        const float at        = field.render(3);
        settings.compensation = 1.0f;
        CHECK(field.render(6) > at + 20.0f);
        settings.compensation = 0.0f;
        settings.min_ev100    = 12.0f;
        field.view.reset_history();
        field.render(3);
        CHECK(field.ev() == doctest::Approx(12.0f));
    }

    TEST_CASE("a_view_that_does_not_adapt_takes_the_manual_exposure")
    {
        Field field;
        field.nits(4000.0f);
        const float adapted                                            = field.render(6);
        field.view.auto_exposure                                       = false;
        const float manual                                             = field.render(6);
        field.post.get_component<PostProcessComponent>().exposure_mode = ExposureMode::Manual;
        field.view.auto_exposure                                       = true;
        CHECK(field.render(6) == manual);
        CHECK(std::abs(adapted - manual) > 20.0f);
    }
}
