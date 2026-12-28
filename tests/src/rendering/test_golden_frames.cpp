#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"

#include <cstdlib>

using namespace Ignis;
using namespace IgnisTests::Golden;

// Whole frames through every scene pass. Record with IG_RECORD_FRAMES=1, and only for a deliberate change of image.
namespace
{

void check_frame(const char* name, uint32_t samples, uint32_t debug_mode, bool many_lights = false)
{
    IgnisTests::init_renderer();
    Renderer::set_msaa_samples(samples);
    const Lighting  lighting;
    const Materials materials;
    Scene           scene;
    build_scene(scene, materials);
    if (many_lights)
    {
        add_more_lights(scene);
    }

    const CameraData        camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});
    const IgnisTests::Image image  = IgnisTests::render(scene, camera, k_size, debug_mode);
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);

    const Path file = Path(IG_TEST_DATA_DIR) / "frames" / (String(name) + ".bgra");
    if (std::getenv("IG_RECORD_FRAMES"))
    {
        Filesystem::create_directories(file.parent_path());
        BinaryWriter(file).write_bytes(image.bgra.data(), image.bgra.size());
    }

    BinaryReader reader(file);
    REQUIRE_MESSAGE(reader.is_open(), "no stored frame at " << file.string());
    REQUIRE(reader.get_size() == image.bgra.size());
    Vector<uint8_t> stored(image.bgra.size());
    reader.read_bytes(stored.data(), stored.size());

    uint32_t differing = 0;
    for (size_t i = 0; i < stored.size(); ++i)
    {
        differing += std::abs(int(stored[i]) - int(image.bgra[i])) > 2;
    }
    CHECK(differing <= 8);
}

} // namespace

TEST_SUITE("GoldenFrames")
{
    TEST_CASE("the_multisampled_scene")
    {
        check_frame("scene_msaa4", 4, 0);
    }

    TEST_CASE("the_single_sampled_scene")
    {
        check_frame("scene_msaa1", 1, 0);
    }

    TEST_CASE("many_lights_of_every_type")
    {
        check_frame("scene_lights", 4, 0, true);
    }

    TEST_CASE("the_shadow_cascade_view")
    {
        check_frame("cascades", 4, 11);
    }
}
