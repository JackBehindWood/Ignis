#include "doctest/doctest.h"
#include "Ignis/Math/MathUtils.h"
#include "Ignis/Math/MathConstants.h"
#include <cmath>

using namespace Ignis::Math;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
}

TEST_SUITE("MathUtils")
{
    TEST_CASE("abs")
    {
        CHECK(abs(5) == 5);
        CHECK(abs(-5) == 5);
        CHECK(abs(0) == 0);
        CHECK(approx(abs(-3.14f), 3.14f));
    }

    TEST_CASE("min_max")
    {
        CHECK(min(3, 7) == 3);
        CHECK(min(7, 3) == 3);
        CHECK(min(4, 4) == 4);
        CHECK(max(3, 7) == 7);
        CHECK(max(7, 3) == 7);
        CHECK(max(4, 4) == 4);
    }

    TEST_CASE("clamp")
    {
        CHECK(clamp(2, 0, 3) == 2);
        CHECK(clamp(-1, 0, 3) == 0);
        CHECK(clamp(5, 0, 3) == 3);
        CHECK(clamp(0, 0, 3) == 0);
        CHECK(clamp(3, 0, 3) == 3);
    }

    TEST_CASE("lerp")
    {
        CHECK(approx(lerp(0.0f, 10.0f, 0.0f), 0.0f));
        CHECK(approx(lerp(0.0f, 10.0f, 1.0f), 10.0f));
        CHECK(approx(lerp(0.0f, 10.0f, 0.5f), 5.0f));
        CHECK(approx(lerp(-5.0f, 5.0f, 0.5f), 0.0f));
        CHECK(approx(lerp(2.0f, 4.0f, 0.25f), 2.5f));
    }

    TEST_CASE("degrees_radians")
    {
        CHECK(approx(degrees(static_cast<float>(pi)), 180.0f));
        CHECK(approx(radians(180.0f), static_cast<float>(pi)));
        CHECK(approx(degrees(0.0f), 0.0f));
        CHECK(approx(radians(0.0f), 0.0f));
        CHECK(approx(degrees(static_cast<float>(pi) / 2.0f), 90.0f));
        CHECK(approx(radians(360.0f), static_cast<float>(pi) * 2.0f));
    }

    TEST_CASE("sign")
    {
        CHECK(sign(5) == 1);
        CHECK(sign(-5) == -1);
        CHECK(sign(0) == 0);
        CHECK(sign(0.1f) == 1);
        CHECK(sign(-0.1f) == -1);
    }

    TEST_CASE("fract")
    {
        CHECK(approx(fract(1.5f), 0.5f));
        CHECK(approx(fract(2.0f), 0.0f));
        CHECK(approx(fract(-1.7f), 0.3f));
        CHECK(approx(fract(0.0f), 0.0f));
    }

    TEST_CASE("floor_ceil_round")
    {
        CHECK(approx(floor(1.9f), 1.0f));
        CHECK(approx(floor(-1.1f), -2.0f));
        CHECK(approx(ceil(1.1f), 2.0f));
        CHECK(approx(ceil(-1.9f), -1.0f));
        CHECK(approx(round(1.5f), 2.0f));
        CHECK(approx(round(1.4f), 1.0f));
    }

    TEST_CASE("sqrt")
    {
        CHECK(approx(sqrt(4.0f), 2.0f));
        CHECK(approx(sqrt(9.0f), 3.0f));
        CHECK(approx(sqrt(0.0f), 0.0f));
        CHECK(approx(sqrt(2.0f), 1.41421356f));
    }

    TEST_CASE("mod")
    {
        CHECK(approx(mod(5.0f, 3.0f), 2.0f));
        CHECK(approx(mod(6.0f, 3.0f), 0.0f));
        CHECK(approx(mod(1.5f, 1.0f), 0.5f));
    }
}
