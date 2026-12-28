#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

#include <cstdlib>

using namespace Ignis;
using namespace IgnisTests::Golden;

namespace
{

IgnisTests::Image render_golden_scene(const Scene& scene, bool dither)
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    Scene&         source = const_cast<Scene&>(scene);
    extractor.prepare(source);
    view.resize(k_size, k_size);
    view.dither = dither;

    const CameraData camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});
    Renderer::begin_frame(nullptr);
    RGBuilder builder;
    renderer.render_post(view, renderer.render_scene(view, extractor.extract(source, camera), builder), builder);
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();

    IgnisTests::Image image;
    image.size = k_size;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
    return image;
}

} // namespace

TEST_SUITE("Post")
{
    TEST_CASE("dither_moves_no_pixel_by_more_than_one_code_and_keeps_the_mean")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        Scene           scene;
        build_scene(scene, materials);

        const IgnisTests::Image plain    = render_golden_scene(scene, false);
        const IgnisTests::Image dithered = render_golden_scene(scene, true);
        REQUIRE(plain.bgra.size() == dithered.bgra.size());

        int     changed = 0, worst = 0;
        int64_t drift = 0;
        for (size_t i = 0; i < plain.bgra.size(); ++i)
        {
            const int difference = int(dithered.bgra[i]) - int(plain.bgra[i]);
            changed += difference != 0;
            worst = std::max(worst, std::abs(difference));
            drift += difference;
        }
        CHECK(changed > static_cast<int>(plain.bgra.size() / 20));
        CHECK(worst <= 1);
        CHECK(std::abs(static_cast<double>(drift) / plain.bgra.size()) < 0.05);
        CHECK(render_golden_scene(scene, false).bgra == plain.bgra);
    }
}
