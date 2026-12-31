#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Scene/SceneExtractor.h"
#include "Ignis/Scene/MaterialResolver.h"

using namespace Ignis;

TEST_SUITE("MaterialParams")
{
    TEST_CASE("a_new_material_draws_with_the_params_it_resolves_to")
    {
        IgnisTests::init_renderer();
        Scene  scene;
        Entity cube               = IgnisTests::add_shape(scene, PrimitiveShape::Cube);
        auto&  component          = cube.get_component<MaterialComponent>();
        component.emissive_colour = {1.0f, 1.0f, 1.0f, 1.0f};

        SceneExtractor extractor;
        extractor.prepare(scene);
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));

        const PBRMaterialParams resolved = build_material_params(to_material_desc(component));
        REQUIRE(rs.materials.size() == 1);
        CHECK(std::memcmp(&rs.materials[0], &resolved, sizeof(resolved)) == 0);
    }

    TEST_CASE("an_edit_reaches_the_material_table")
    {
        IgnisTests::init_renderer();
        Scene            scene;
        Entity           box    = IgnisTests::add_shape(scene, PrimitiveShape::Cube);
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 8.0f});
        SceneExtractor   extractor;
        extractor.prepare(scene);
        CHECK(extractor.extract(scene, camera).materials.at(0).metallic_factor == 0.0f);

        box.get_component<MaterialComponent>().metallic_factor = 0.5f;
        extractor.prepare(scene);
        CHECK(extractor.extract(scene, camera).materials.at(0).metallic_factor == 0.5f);
    }
}
