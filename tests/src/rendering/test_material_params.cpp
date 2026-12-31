#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Scene/SceneExtractor.h"

using namespace Ignis;

TEST_SUITE("MaterialParams")
{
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
