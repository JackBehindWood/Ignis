#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"

using namespace Ignis;

TEST_SUITE("SceneView")
{
    TEST_CASE("two_views_in_one_graph_match_each_rendered_alone")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
        Entity lamp = scene.create_entity("sun");
        auto&  sun  = lamp.add_component<DirectionalLightComponent>();
        IgnisTests::aim(lamp, {-0.3f, -0.8f, 0.5f});
        sun.intensity = Photometry::legacy_lux(2.0f);

        const CameraData        front       = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
        const CameraData        side        = IgnisTests::look_from({5.0f, 2.0f, -1.0f});
        const IgnisTests::Image front_alone = IgnisTests::render(scene, front);
        const IgnisTests::Image side_alone  = IgnisTests::render(scene, side);
        REQUIRE(front_alone.bgra != side_alone.bgra);

        SceneRenderer  renderer;
        SceneExtractor front_extractor;
        SceneExtractor side_extractor;
        SceneView      front_view;
        SceneView      side_view;
        front_view.resize(64, 64);
        side_view.resize(64, 64);

        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(
            front_view, renderer.render_scene(front_view, front_extractor.extract(scene, front), builder), builder);
        renderer.render_post(side_view, renderer.render_scene(side_view, side_extractor.extract(scene, side), builder),
                             builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        Vector<uint8_t> front_together;
        Vector<uint8_t> side_together;
        RenderSystem::get_gri()->read_texture_sync(front_view.get_output(), 0, 0, front_together);
        RenderSystem::get_gri()->read_texture_sync(side_view.get_output(), 0, 0, side_together);
        CHECK(front_together == front_alone.bgra);
        CHECK(side_together == side_alone.bgra);
    }

    TEST_CASE("a_resize_to_the_same_size_takes_up_a_new_sample_count")
    {
        IgnisTests::init_renderer();
        const uint32_t before = Renderer::get_config().msaa_samples;
        SceneView      view;
        view.resize(64, 64);

        const uint32_t other = before == 1 ? 4u : 1u;
        Renderer::set_msaa_samples(other);
        view.resize(64, 64);
        CHECK(view.state().samples == other);
        Renderer::set_msaa_samples(before);
    }

    TEST_CASE("history_lasts_until_something_cuts_it")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube);
        const CameraData camera = IgnisTests::look_from({0.0f, 2.0f, -4.0f});
        SceneExtractor   extractor;
        SceneRenderer    renderer;
        SceneView        view;
        view.resize(64, 64);
        const auto render = [&]
        {
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
        };
        // Without TAA, which has no say in it.
        render();
        CHECK_FALSE(view.state().history_valid);
        render();
        render();
        CHECK(view.state().history_valid);
        CHECK(view.state().noise_frame == 2);

        view.reset_history();
        render();
        CHECK_FALSE(view.state().history_valid);
        CHECK(view.state().noise_frame == 0);

        view.resize(32, 32);
        render();
        CHECK_FALSE(view.state().history_valid);

        render();
        scene.clear();
        render();
        CHECK_FALSE(view.state().history_valid);
    }

    TEST_CASE("only_the_post_views_count_as_post_views")
    {
        IgnisTests::init_gpu(); // bloom is the post module's view, known once it is registered
        SceneView view;
        view.debug_mode = k_bloom_debug_mode;
        CHECK(view.post_debug_mode() == 1);
        view.debug_mode = k_luminance_debug_mode;
        CHECK(view.post_debug_mode() == 2);
        view.debug_mode = k_luminance_debug_mode + 1;
        CHECK(view.post_debug_mode() == 0);
        CHECK(view.replaces_image());
    }
}
