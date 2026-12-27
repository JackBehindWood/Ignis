#include "doctest/doctest.h"
#include "Ignis/Math/Vec3.h"
#include <cmath>

using namespace Ignis::Math;
using V = Vec3f;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
}
static bool vapprox(V a, V b)
{
    return approx(a.x, b.x) && approx(a.y, b.y) && approx(a.z, b.z);
}

TEST_SUITE("Vec3")
{
    TEST_CASE("construction")
    {
        V a{1.0f, 2.0f, 3.0f};
        CHECK(a.x == 1.0f);
        CHECK(a.y == 2.0f);
        CHECK(a.z == 3.0f);

        V s{5.0f};
        CHECK(s.x == 5.0f);
        CHECK(s.y == 5.0f);
        CHECK(s.z == 5.0f);
    }

    TEST_CASE("statics")
    {
        CHECK(vapprox(V::zero(), {0.0f, 0.0f, 0.0f}));
        CHECK(vapprox(V::one(), {1.0f, 1.0f, 1.0f}));
        CHECK(vapprox(V::up(), {0.0f, 1.0f, 0.0f}));
        CHECK(vapprox(V::right(), {1.0f, 0.0f, 0.0f}));
        CHECK(vapprox(V::forward(), {0.0f, 0.0f, -1.0f}));
    }

    TEST_CASE("arithmetic")
    {
        V a{1.0f, 2.0f, 3.0f};
        V b{4.0f, 5.0f, 6.0f};

        CHECK(vapprox(a + b, {5.0f, 7.0f, 9.0f}));
        CHECK(vapprox(b - a, {3.0f, 3.0f, 3.0f}));
        CHECK(vapprox(a * 2.0f, {2.0f, 4.0f, 6.0f}));
        CHECK(vapprox(2.0f * a, {2.0f, 4.0f, 6.0f}));
        CHECK(vapprox(b / 2.0f, {2.0f, 2.5f, 3.0f}));
        CHECK(vapprox(-a, {-1.0f, -2.0f, -3.0f}));
    }

    TEST_CASE("dot")
    {
        CHECK(approx(dot(V{1, 0, 0}, V{0, 1, 0}), 0.0f));
        CHECK(approx(dot(V{1, 0, 0}, V{1, 0, 0}), 1.0f));
        CHECK(approx(dot(V{1, 2, 3}, V{4, 5, 6}), 32.0f));
        CHECK(approx(V{3, 4, 0}.dot(V{3, 4, 0}), 25.0f));
    }

    TEST_CASE("cross")
    {
        CHECK(vapprox(cross(V{1, 0, 0}, V{0, 1, 0}), {0, 0, 1}));
        CHECK(vapprox(cross(V{0, 1, 0}, V{1, 0, 0}), {0, 0, -1}));
        CHECK(vapprox(cross(V{1, 0, 0}, V{1, 0, 0}), {0, 0, 0}));
    }

    TEST_CASE("cross_coordinate_system")
    {
        V r = V::right();
        V u = V::up();
        V f = V::forward();
        CHECK(vapprox(cross(r, u), -f));
        CHECK(vapprox(cross(u, r), f));
    }

    TEST_CASE("cross_parallel_vectors")
    {
        V a{2.0f, 0.0f, 0.0f};
        V b{5.0f, 0.0f, 0.0f};
        CHECK(vapprox(cross(a, b), V::zero()));
    }

    TEST_CASE("length")
    {
        CHECK(approx(length(V{1, 0, 0}), 1.0f));
        CHECK(approx(length(V{3, 4, 0}), 5.0f));
        CHECK(approx(length_sq(V{2, 0, 0}), 4.0f));
    }

    TEST_CASE("normalize")
    {
        V n = normalized(V{0.0f, 3.0f, 4.0f});
        CHECK(approx(length(n), 1.0f));
        CHECK(approx(n.y, 0.6f));
        CHECK(approx(n.z, 0.8f));
    }

    TEST_CASE("normalize_zero_vector")
    {
        V n = V{0, 0, 0}.normalized();
        CHECK(vapprox(n, V::zero()));
    }

    TEST_CASE("subscript")
    {
        V a{1.0f, 2.0f, 3.0f};
        CHECK(a[0] == 1.0f);
        CHECK(a[1] == 2.0f);
        CHECK(a[2] == 3.0f);
    }

    TEST_CASE("compound_assignment")
    {
        V a{1, 2, 3};
        a += {1, 1, 1};
        CHECK(vapprox(a, {2, 3, 4}));
        a *= 2.0f;
        CHECK(vapprox(a, {4, 6, 8}));
    }
}
