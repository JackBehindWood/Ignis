#include "doctest/doctest.h"
#include "Ignis/Rendering/Lighting/LightData.h"

using namespace Ignis;

// The header stands alone, and the layouts are the ones the shaders declare.
TEST_SUITE("LightData")
{
    TEST_CASE("gpu_light_layouts_hold")
    {
        CHECK(sizeof(GPUDirectionalLight) == 32);
        CHECK(sizeof(GPUPointLight) == 48);
        CHECK(sizeof(GPUSpotLight) == 64);
        CHECK(sizeof(GPUShadowView) == 96);
        CHECK(k_max_local_shadows >= k_shadow_cascades);
    }
}
