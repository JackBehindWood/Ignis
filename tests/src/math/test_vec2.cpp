#include "doctest/doctest.h"
#include "Ignis/Math/Vec2.h"
#include <cmath>

using namespace Ignis::Math;
using V = Vec2f;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
}
static bool vapprox(V a, V b)
{
    return approx(a.x, b.x) && approx(a.y, b.y);
}

TEST_SUITE("Vec2")
{
    TEST_CASE("construction")
    {
        V a{3.0f, 4.0f};
        CHECK(a.x == 3.0f);
        CHECK(a.y == 4.0f);

        V s{2.0f};
        CHECK(s.x == 2.0f);
        CHECK(s.y == 2.0f);

        V def{};
        CHECK(def.x == 0.0f);
        CHECK(def.y == 0.0f);
    }

    TEST_CASE("statics")
    {
        CHECK(vapprox(V::zero(), {0.0f, 0.0f}));
        CHECK(vapprox(V::one(), {1.0f, 1.0f}));
    }

    TEST_CASE("arithmetic")
    {
        V a{1.0f, 2.0f};
        V b{3.0f, 4.0f};

        CHECK(vapprox(a + b, {4.0f, 6.0f}));
        CHECK(vapprox(b - a, {2.0f, 2.0f}));
        CHECK(vapprox(a * 2.0f, {2.0f, 4.0f}));
        CHECK(vapprox(2.0f * a, {2.0f, 4.0f}));
        CHECK(vapprox(b / 2.0f, {1.5f, 2.0f}));
        CHECK(vapprox(-a, {-1.0f, -2.0f}));
    }

    TEST_CASE("compound_assignment")
    {
        V a{1.0f, 2.0f};
        a += {1.0f, 1.0f};
        CHECK(vapprox(a, {2.0f, 3.0f}));
        a -= {0.5f, 0.5f};
        CHECK(vapprox(a, {1.5f, 2.5f}));
        a *= 2.0f;
        CHECK(vapprox(a, {3.0f, 5.0f}));
        a /= 2.0f;
        CHECK(vapprox(a, {1.5f, 2.5f}));
    }

    TEST_CASE("equality")
    {
        V a{1.0f, 2.0f};
        CHECK(a == V{1.0f, 2.0f});
        CHECK(a != V{1.0f, 3.0f});
    }

    TEST_CASE("dot")
    {
        V a{1.0f, 0.0f};
        V b{0.0f, 1.0f};
        CHECK(approx(a.dot(b), 0.0f));
        CHECK(approx(dot(a, a), 1.0f));
        CHECK(approx(dot(V{3.0f, 4.0f}, V{3.0f, 4.0f}), 25.0f));
    }

    TEST_CASE("length")
    {
        CHECK(approx(V{3.0f, 4.0f}.length(), 5.0f));
        CHECK(approx(V{1.0f, 0.0f}.length(), 1.0f));
        CHECK(approx(V{0.0f, 0.0f}.length_sq(), 0.0f));
    }

    TEST_CASE("normalize")
    {
        V n = V{3.0f, 4.0f}.normalized();
        CHECK(approx(n.length(), 1.0f));
        CHECK(approx(n.x, 0.6f));
        CHECK(approx(n.y, 0.8f));
    }

    TEST_CASE("normalize_zero_vector")
    {
        V n = V{0.0f, 0.0f}.normalized();
        CHECK(n.x == 0.0f);
        CHECK(n.y == 0.0f);
    }

    TEST_CASE("subscript")
    {
        V a{5.0f, 6.0f};
        CHECK(a[0] == 5.0f);
        CHECK(a[1] == 6.0f);
        a[0] = 9.0f;
        CHECK(a.x == 9.0f);
    }
}
