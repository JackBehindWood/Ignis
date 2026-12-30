#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"
#include "Ignis/Scene/Components/Components.h"

using namespace Ignis;

// TestProject's lighting_lab scene is what renderer features are checked against by hand.
namespace
{

template <typename Component>
size_t count_of(const Scene& scene)
{
    size_t count = 0;
    for ([[maybe_unused]] const auto entity : scene.registry().view<const Component>())
    {
        ++count;
    }
    return count;
}

String without_carriage_returns(String text)
{
    std::erase(text, '\r');
    return text;
}

} // namespace

TEST_SUITE("LabScene")
{
    TEST_CASE("the_lighting_lab_loads_whole_and_has_every_light_type")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();

        const Path project = Path(IG_ENGINE_SHADERS_DIR) / ".." / ".." / "editor" / "projects" / "TestProject";
        const Path file    = project / "assets" / "scenes" / "lighting_lab.igscene";
        Scene      scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, file));

        CHECK(count_of<DirectionalLightComponent>(scene) == 2);
        CHECK(count_of<PointLightComponent>(scene) == 4);
        CHECK(count_of<SpotLightComponent>(scene) == 3);
        CHECK(count_of<RectLightComponent>(scene) == 1);
        CHECK(count_of<CameraComponent>(scene) == 1);
        CHECK(count_of<SkyComponent>(scene) == 1);
        CHECK(count_of<ExposureComponent>(scene) == 1);

        // Saving it again changes nothing, so no field is missing or unknown.
        const Path out = IgnisTests::make_temp_dir("lab_scene") / "out.igscene";
        SceneSerializer{}.serialize(scene, out);
        CHECK(without_carriage_returns(BinaryReader(out).read_all_text()) ==
              without_carriage_returns(BinaryReader(file).read_all_text()));

        // Entities that share an id share a material.
        Vector<uint64_t> ids;
        for (const auto [entity, id] : scene.registry().view<const IDComponent>().each())
        {
            ids.push_back(static_cast<uint64_t>(id.id));
        }
        std::sort(ids.begin(), ids.end());
        CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end());

        // Every asset it names is in the project.
        const String registry = BinaryReader(project / "AssetRegistry.yaml").read_all_text();
        for (const auto [entity, material] : scene.registry().view<const MaterialComponent>().each())
        {
            for (const AssetID id : {material.material_id, material.albedo_tex})
            {
                if (id)
                {
                    INFO(static_cast<uint64_t>(id));
                    CHECK(registry.find(std::to_string(static_cast<uint64_t>(id))) != String::npos);
                }
            }
        }
    }

    TEST_CASE("the_atmosphere_lab_loads_whole_under_a_low_sun")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();

        const Path file = Path(IG_ENGINE_SHADERS_DIR) / ".." / ".." / "editor" / "projects" / "TestProject" / "assets" /
                          "scenes" / "atmosphere_lab.igscene";
        Scene      scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, file));

        REQUIRE(count_of<SkyComponent>(scene) == 1);
        const auto skies = scene.registry().view<const SkyComponent>();
        CHECK(skies.get<const SkyComponent>(skies.front()).type == SkyType::Atmosphere);

        REQUIRE(count_of<DirectionalLightComponent>(scene) == 1);
        const auto        suns   = scene.registry().view<const DirectionalLightComponent, const TransformComponent>();
        const Math::Vec3f toward = suns.get<const TransformComponent>(suns.front()).light_direction() * -1.0f;
        CHECK(toward.y > 0.05f);
        CHECK(toward.y < 0.25f);
        CHECK(toward.z > 0.8f);
        CHECK(toward.x < 0.0f);

        // Blocks far enough off for the air to show on them.
        float furthest = 0.0f;
        for (const auto [entity, transform, mesh] :
             scene.registry().view<const TransformComponent, const MeshRendererComponent>().each())
        {
            furthest = Math::max(furthest, transform.position.z);
        }
        CHECK(furthest > 500.0f);
        const auto cameras = scene.registry().view<const CameraComponent>();
        CHECK(cameras.get<const CameraComponent>(cameras.front()).camera.far_clip() > 1.2f * furthest);

        const Path out = IgnisTests::make_temp_dir("atmosphere_lab") / "out.igscene";
        SceneSerializer{}.serialize(scene, out);
        CHECK(without_carriage_returns(BinaryReader(out).read_all_text()) ==
              without_carriage_returns(BinaryReader(file).read_all_text()));
    }

    TEST_CASE("the_fog_lab_loads_whole_with_a_wall_between_the_camera_and_the_sun")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();

        const Path file = Path(IG_ENGINE_SHADERS_DIR) / ".." / ".." / "editor" / "projects" / "TestProject" / "assets" /
                          "scenes" / "fog_lab.igscene";
        Scene      scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, file));

        CHECK(count_of<FogComponent>(scene) == 1);
        CHECK(count_of<SkyComponent>(scene) == 1);
        CHECK(count_of<PointLightComponent>(scene) == 1);
        CHECK(count_of<SpotLightComponent>(scene) == 1);
        REQUIRE(count_of<DirectionalLightComponent>(scene) == 1);
        const auto suns = scene.registry().view<const DirectionalLightComponent, const TransformComponent>();
        CHECK(suns.get<const TransformComponent>(suns.front()).light_direction().z < -0.8f);

        const Path out = IgnisTests::make_temp_dir("fog_lab") / "out.igscene";
        SceneSerializer{}.serialize(scene, out);
        CHECK(without_carriage_returns(BinaryReader(out).read_all_text()) ==
              without_carriage_returns(BinaryReader(file).read_all_text()));
    }
}
