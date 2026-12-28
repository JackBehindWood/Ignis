#include "Editing/StartupScene.h"

#include <doctest/doctest.h>

using namespace Ignis;

TEST_CASE("startup scene: stored relative to the project, and only from inside it")
{
    CHECK(startup_scene_entry("/p/Game", "/p/Game/assets/scenes/a.igscene") == "assets/scenes/a.igscene");
    CHECK(startup_scene_entry("/p/Game", "") == "");
    CHECK_FALSE(startup_scene_entry("/p/Game", "/p/Other/a.igscene"));
}
