#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Pipeline/ViewPreparation.h"

using namespace Ignis;

TEST_SUITE("ViewPreparation")
{
    TEST_CASE("a_view_gets_its_batches_and_shadow_views_without_a_pipeline")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-1.0f, 0.0f, 0.0f});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {1.0f, 0.0f, 0.0f});
        scene.create_entity("sun").add_component<DirectionalLightComponent>();

        SceneExtractor extractor;
        SceneView      view;
        extractor.prepare(scene);
        view.resize(64, 64);

        Renderer::begin_frame(nullptr);
        prepare_view(view, extractor.extract(scene, IgnisTests::look_from({0.0f, 2.0f, -6.0f})));
        Renderer::end_frame();

        const ViewState& state = view.state();
        REQUIRE(state.depth_batches.size() == 2); // inline materials are one per entity
        CHECK(state.fwd_batches.size() == 2);
        CHECK(state.shadow_draws.size() == k_shadow_cascades);
        CHECK(state.light_data.size() == 1);
    }
}
