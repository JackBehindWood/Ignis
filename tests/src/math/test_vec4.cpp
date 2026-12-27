#include "doctest/doctest.h"
#include "Ignis/Math/Vec4.h"
#include <cmath>

using namespace Ignis::Math;
using V = Vec4f;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
}
static bool vapprox(V a, V b)
{
    return approx(a.x, b.x) && approx(a.y, b.y) && approx(a.z, b.z) && approx(a.w, b.w);
}

TEST_SUITE("Vec4")
{
    TEST_CASE("construction")
    {
        V a{1, 2, 3, 4};
        CHECK(a.x == 1);
        CHECK(a.y == 2);
        CHECK(a.z == 3);
        CHECK(a.w == 4);

        V s{3.0f};
        CHECK(s.x == 3);
        CHECK(s.y == 3);
        CHECK(s.z == 3);
        CHECK(s.w == 3);

        Vec3f xyz{1, 2, 3};
        V     from3{xyz, 4.0f};
        CHECK(vapprox(from3, {1, 2, 3, 4}));

        V def{};
        CHECK(def.x == 0);
        CHECK(def.y == 0);
        CHECK(def.z == 0);
        CHECK(def.w == 0);
    }

    TEST_CASE("arithmetic")
    {
        V a{1, 2, 3, 4};
        V b{5, 6, 7, 8};

        CHECK(vapprox(a + b, {6, 8, 10, 12}));
        CHECK(vapprox(b - a, {4, 4, 4, 4}));
        CHECK(vapprox(a * 2.0f, {2, 4, 6, 8}));
        CHECK(vapprox(2.0f * a, {2, 4, 6, 8}));
        CHECK(vapprox(b / 2.0f, {2.5f, 3, 3.5f, 4}));
        CHECK(vapprox(-a, {-1, -2, -3, -4}));
    }

    TEST_CASE("compound_assignment")
    {
        V a{1, 2, 3, 4};
        a += {1, 1, 1, 1};
        CHECK(vapprox(a, {2, 3, 4, 5}));
        a -= {1, 1, 1, 1};
        CHECK(vapprox(a, {1, 2, 3, 4}));
        a *= 2.0f;
        CHECK(vapprox(a, {2, 4, 6, 8}));
        a /= 2.0f;
        CHECK(vapprox(a, {1, 2, 3, 4}));
    }

    TEST_CASE("equality")
    {
        V a{1, 2, 3, 4};
        CHECK(a == V{1, 2, 3, 4});
        CHECK(a != V{1, 2, 3, 5});
    }

    TEST_CASE("dot")
    {
        CHECK(approx(dot(V{1, 0, 0, 0}, V{0, 1, 0, 0}), 0.0f));
        CHECK(approx(dot(V{1, 2, 3, 4}, V{1, 2, 3, 4}), 30.0f));
    }

    TEST_CASE("length")
    {
        CHECK(approx(V{1, 0, 0, 0}.length(), 1.0f));
        CHECK(approx(V{2, 0, 0, 0}.length_sq(), 4.0f));
        CHECK(approx(V{1, 1, 1, 1}.length(), 2.0f));
    }

    TEST_CASE("normalize")
    {
        V n = V{2, 0, 0, 0}.normalized();
        CHECK(approx(n.length(), 1.0f));
        CHECK(approx(n.x, 1.0f));

        V nz = V{0, 0, 0, 0}.normalized();
        CHECK(vapprox(nz, V{}));
    }

    TEST_CASE("xyz")
    {
        V     a{1, 2, 3, 4};
        Vec3f xyz = a.xyz();
        CHECK(xyz.x == 1);
        CHECK(xyz.y == 2);
        CHECK(xyz.z == 3);
    }

    TEST_CASE("subscript")
    {
        V a{1, 2, 3, 4};
        CHECK(a[0] == 1);
        CHECK(a[1] == 2);
        CHECK(a[2] == 3);
        CHECK(a[3] == 4);
        a[2] = 99.0f;
        CHECK(a.z == 99.0f);
    }
}
