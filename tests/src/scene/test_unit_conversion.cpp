#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "../support/scene.h"
#include "Ignis/Asset/MaterialSource.h"
#include "Ignis/Math/Photometry.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"

using namespace Ignis;

TEST_SUITE("UnitConversion")
{
    TEST_CASE("a_version_1_scene_is_converted_once")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        const Path   dir = IgnisTests::make_temp_dir("unit_conversion");
        const String old = "scene:\n  entities:\n    - components:\n"
                           "        PointLightComponent:\n          intensity: 3\n"
                           "        SpotLightComponent:\n          radius: 4\n"
                           "        PostProcessComponent:\n          exposure: -1.5\n"
                           "        MaterialComponent:\n          emissive_intensity: 2\n";
        BinaryWriter(dir / "old.igscene").write_bytes(old.data(), old.size());

        const auto check = [](const Scene& scene)
        {
            const auto& registry = scene.registry();
            const auto  e        = registry.view<PointLightComponent>().front();
            CHECK(registry.get<PointLightComponent>(e).intensity ==
                  doctest::Approx(Photometry::legacy_point_lumens(3.0f)));
            // Left out of the file, so it held the old default of one.
            CHECK(registry.get<SpotLightComponent>(e).intensity ==
                  doctest::Approx(Photometry::legacy_spot_lumens(1.0f)));
            CHECK(registry.get<PostProcessComponent>(e).ev100 ==
                  doctest::Approx(Photometry::ev100_from_legacy_exposure(-1.5f)));
            CHECK(registry.get<MaterialComponent>(e).emissive_intensity ==
                  doctest::Approx(Photometry::legacy_nits(2.0f)));
        };

        Scene first;
        REQUIRE(SceneSerializer{}.deserialize(first, dir / "old.igscene"));
        check(first);
        SceneSerializer{}.serialize(first, dir / "new.igscene");
        Scene second;
        REQUIRE(SceneSerializer{}.deserialize(second, dir / "new.igscene"));
        check(second);
    }

    TEST_CASE("a_version_1_material_is_converted_once")
    {
        IgnisTests::init_log();
        const Path   dir = IgnisTests::make_temp_dir("unit_conversion_material");
        const String old = "shader: engine:geometry/pbr.hlsl\nemissive_intensity: 3\n";
        BinaryWriter(dir / "old.mat").write_bytes(old.data(), old.size());

        MaterialDesc first;
        REQUIRE(read_material_source(dir / "old.mat", first));
        CHECK(first.emissive_intensity == Photometry::legacy_nits(3.0f));
        REQUIRE(write_material_source(dir / "new.mat", first));
        MaterialDesc second;
        REQUIRE(read_material_source(dir / "new.mat", second));
        CHECK(second.emissive_intensity == first.emissive_intensity);
    }
}
