#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"

using namespace Ignis;

TEST_SUITE("Frames")
{
    TEST_CASE("a_frame_does_not_overwrite_the_previous_frames_uniforms")
    {
        IgnisTests::init_gpu();
        FrameUniformAllocator uniforms;
        uniforms.init(1024);

        const uint32_t value = 1;
        uniforms.begin_frame();
        const uint32_t first = uniforms.allocate(&value, sizeof(value)).offset;
        uniforms.begin_frame();
        CHECK(uniforms.allocate(&value, sizeof(value)).offset != first);
        uniforms.shutdown();
    }
}
