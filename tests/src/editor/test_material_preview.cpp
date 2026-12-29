#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "../support/scene.h"
#include "Editing/MaterialPreview.h"

using namespace Ignis;

TEST_SUITE("MaterialPreview")
{
    TEST_CASE("the_preview_shows_the_material_under_every_light")
    {
        IgnisTests::init_renderer();
        // Registers the shapes' meshes.
        Scene      meshes;
        const auto mesh_of = [&](PrimitiveShape shape)
        { return IgnisTests::add_shape(meshes, shape).get_component<MeshRendererComponent>().mesh_id; };
        MaterialPreview preview(
            {mesh_of(PrimitiveShape::Sphere), mesh_of(PrimitiveShape::Cube), mesh_of(PrimitiveShape::Plane)});

        MaterialComponent red;
        red.albedo_colour = {0.9f, 0.05f, 0.05f, 1.0f};
        preview.set_material(red);
        for (const PreviewLight light : {PreviewLight::Day, PreviewLight::Sunset, PreviewLight::Night})
        {
            CAPTURE(static_cast<int>(light));
            preview.set_light(light);
            const auto image  = IgnisTests::render(preview.scene(), preview.camera(1.0f), 64);
            const auto centre = image.at(0.0f, 0.0f);
            CHECK(centre.x > 25.0f);
            CHECK(centre.x > centre.y * 1.3f);
        }
    }

    TEST_CASE("orbit_and_zoom_stay_within_bounds")
    {
        MaterialPreview preview({});
        preview.orbit(0.0f, 100.0f);
        preview.zoom(1000.0f);
        const CameraData far_above = preview.camera(1.0f);
        CHECK(far_above.position.length() == doctest::Approx(8.0f));
        CHECK(far_above.position.y < 8.0f);
        preview.zoom(0.0001f);
        CHECK(preview.camera(1.0f).position.length() == doctest::Approx(1.2f));
    }
}
