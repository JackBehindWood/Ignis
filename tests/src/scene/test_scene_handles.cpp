#include "igpch.h"
#include "doctest/doctest.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/Scene.h"

using namespace Ignis;

TEST_SUITE("SceneHandles")
{
    TEST_CASE("a_destroyed_entity_can_come_back_under_its_handle")
    {
        Scene              scene;
        Entity             first  = scene.create_entity("a");
        Entity             second = scene.create_entity("b");
        const entt::entity a      = first;
        const entt::entity b      = second;

        // Twice over, so the handle carries a bumped version too.
        for (int i = 0; i < 2; ++i)
        {
            scene.destroy_entity(Entity{b, &scene});
            scene.destroy_entity(Entity{a, &scene});
            CHECK(static_cast<entt::entity>(scene.create_entity("a", a)) == a);
            CHECK(static_cast<entt::entity>(scene.create_entity("b", b)) == b);
        }
        CHECK(scene.registry().valid(a));
        CHECK(Entity{b, &scene}.get_component<NameComponent>().name == "b");
    }
}
