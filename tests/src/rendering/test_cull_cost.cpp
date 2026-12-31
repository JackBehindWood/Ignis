#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Pipeline/ViewPreparation.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace Ignis;

TEST_SUITE("CullCost")
{
    // IG_CPU_COST=1: CPU time of one view's extract and preparation.
    TEST_CASE("cpu_time_of_a_view")
    {
        if (!std::getenv("IG_CPU_COST"))
        {
            return;
        }
        IgnisTests::init_renderer();
        for (const uint32_t count : {100u, 2000u})
        {
            Scene          scene;
            const uint32_t side = static_cast<uint32_t>(Math::ceil(Math::sqrt(static_cast<float>(count))));
            for (uint32_t i = 0; i < count; ++i)
            {
                const float x = (static_cast<float>(i % side) / side - 0.5f) * 20.0f;
                const float y = (static_cast<float>(i / side) / side - 0.5f) * 20.0f;
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {x, y, 0.0f}, {0.1f, 0.1f, 0.1f});
            }
            const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, -40.0f});
            SceneExtractor   extractor;
            SceneView        view;
            extractor.prepare(scene);
            view.resize(64, 64);

            double total = 0.0;
            for (uint32_t frame = 0; frame < 70; ++frame)
            {
                Renderer::begin_frame(nullptr);
                const auto start = std::chrono::steady_clock::now();
                prepare_view(view, extractor.extract(scene, camera));
                const auto end = std::chrono::steady_clock::now();
                Renderer::end_frame();
                if (frame >= 10)
                {
                    total += std::chrono::duration<double, std::milli>(end - start).count();
                }
            }
            std::printf("objects %u: %.3f ms, %zu camera draws\n", count, total / 60.0,
                        view.state().depth_batches.size() + view.state().fwd_batches.size());
        }
    }
}
