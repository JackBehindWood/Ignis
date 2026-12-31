#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Scene/SceneExtractor.h"

using namespace Ignis;

TEST_SUITE("InstanceTable")
{
    TEST_CASE("each_instance_names_its_material_row_and_its_triangles")
    {
        IgnisTests::init_renderer();
        Scene scene;
        for (const float x : {-3.0f, -1.0f, 1.0f, 3.0f})
        {
            Entity box = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {x, 0.0f, 0.0f});
            if (x < 0.0f)
            {
                box.remove_component<MaterialComponent>(); // the two share the fallback
            }
            else
            {
                box.get_component<MaterialComponent>().roughness_factor = x * 0.25f;
            }
        }
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 8.0f});
        IgnisTests::render(scene, camera); // resolves the materials
        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, camera);

        REQUIRE(rs.instance_data.size() == 4);
        CHECK(rs.materials.size() == 3);
        for (const DrawProxy& proxy : rs.fwd_proxies)
        {
            const GPUInstanceData& instance = rs.instance_data[proxy.entity_index];
            CHECK(instance.first_index == proxy.slot.first_index);
            CHECK(instance.base_vertex == proxy.slot.base_vertex);
            REQUIRE(instance.material_index < rs.materials.size());
            const float x = instance.world_matrix.col(3).x;
            if (x > 0.0f)
            {
                CHECK(rs.materials[instance.material_index].roughness_factor == x * 0.25f);
            }
        }
    }
}
