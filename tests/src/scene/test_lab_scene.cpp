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
        CHECK(count_of<CameraComponent>(scene) == 1);
        CHECK(count_of<SkyComponent>(scene) == 1);
        CHECK(count_of<PostProcessComponent>(scene) == 1);

        // Saving it again changes nothing, so no field is missing or unknown.
        const Path out = IgnisTests::make_temp_dir("lab_scene") / "out.igscene";
        SceneSerializer{}.serialize(scene, out);
        CHECK(without_carriage_returns(BinaryReader(out).read_all_text()) ==
              without_carriage_returns(BinaryReader(file).read_all_text()));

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
}
