#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/probe.h"

using namespace Ignis;

namespace
{

float u_of(const char* direction)
{
    constexpr const char* k_hlsl = R"(
#include "Equirect.hlsl"
float4 PSMain(ProbeIn input) : SV_TARGET { return float4(equirect_uv(normalize(DIRECTION)), 0.0, 1.0); }
)";
    return IgnisTests::probe_pixel(k_hlsl, {{"DIRECTION", direction}})[0];
}

} // namespace

TEST_SUITE("Equirect")
{
    TEST_CASE("turning_right_moves_right_in_the_panorama")
    {
        // Facing +Z, +X is on the viewer's right.
        const float ahead = u_of("float3(0.0, 0.0, 1.0)");
        const float right = u_of("float3(0.5, 0.0, 1.0)");
        CHECK(ahead == doctest::Approx(0.75f).epsilon(0.02));
        CHECK(right > ahead);
    }
}
