#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/ScriptableEntity.h"
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"
#include "Ignis/Scene/Components/Components.h"

using namespace Ignis;

namespace
{

struct GoldenScript : ScriptableEntity
{
    float       speed  = 1.0f;
    Math::Vec3f target = Math::Vec3f::zero();
};

void register_golden_script()
{
    using namespace Ignis::Reflect;
    static const Property k_properties[] = {
        make_property<&GoldenScript::speed>("speed", PropertyFlags::Save, {}),
        make_property<&GoldenScript::target>("target", PropertyFlags::Save, {}),
    };
    static const TypeInfo k_type = make_script<GoldenScript>("GoldenScript", k_properties);
    TypeRegistry::add(k_type);
}

String read_file(const Path& path)
{
    BinaryReader r(path);
    return r.read_all_text();
}

} // namespace

TEST_SUITE("GoldenScene")
{
    TEST_CASE("every_component_and_field_survives_load_and_save")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        register_golden_script();

        const Path golden = Path(IG_TEST_DATA_DIR) / "golden.igscene";
        const Path out    = IgnisTests::make_temp_dir("golden_scene") / "out.igscene";

        Scene scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, golden));
        SceneSerializer{}.serialize(scene, out);
        CHECK(read_file(out) == read_file(golden));
    }
}
