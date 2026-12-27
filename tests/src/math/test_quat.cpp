#include "doctest/doctest.h"
#include "Ignis/Math/Quat.h"
#include "Ignis/Math/MathConstants.h"
#include <cmath>

using namespace Ignis::Math;
using Q = Quatf;
using V = Vec3f;
using M = Mat4f;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
}
static bool qapprox(Q a, Q b)
{
    return approx(a.x, b.x) && approx(a.y, b.y) && approx(a.z, b.z) && approx(a.w, b.w);
}
static bool vapprox(V a, V b)
{
    return approx(a.x, b.x) && approx(a.y, b.y) && approx(a.z, b.z);
}
static bool mapprox(const M& a, const M& b)
{
    for (int i = 0; i < 16; ++i)
    {
        if (!approx(a.m[i], b.m[i]))
        {
            return false;
        }
    }
    return true;
}

TEST_SUITE("Quat")
{
    TEST_CASE("default_is_identity")
    {
        Q q{};
        CHECK(approx(q.x, 0.0f));
        CHECK(approx(q.y, 0.0f));
        CHECK(approx(q.z, 0.0f));
        CHECK(approx(q.w, 1.0f));
    }

    TEST_CASE("identity_static")
    {
        Q id = Q::identity();
        CHECK(qapprox(id, {0, 0, 0, 1}));
        CHECK(approx(id.length(), 1.0f));
    }

    TEST_CASE("length_of_identity")
    {
        CHECK(approx(Q::identity().length(), 1.0f));
        CHECK(approx(Q::identity().length_sq(), 1.0f));
    }

    TEST_CASE("multiply_by_identity")
    {
        Q q{0.1f, 0.2f, 0.3f, 0.927f};
        Q qn = q.normalized();
        CHECK(qapprox(qn * Q::identity(), qn));
        CHECK(qapprox(Q::identity() * qn, qn));
    }

    TEST_CASE("conjugate")
    {
        Q q{1, 2, 3, 4};
        Q c = q.conjugate();
        CHECK(approx(c.x, -1.0f));
        CHECK(approx(c.y, -2.0f));
        CHECK(approx(c.z, -3.0f));
        CHECK(approx(c.w, 4.0f));
    }

    TEST_CASE("normalize")
    {
        Q q{1, 2, 3, 4};
        Q n = q.normalized();
        CHECK(approx(n.length(), 1.0f));
    }

    TEST_CASE("rotate_by_identity")
    {
        Q id = Q::identity();
        V v{1.0f, 2.0f, 3.0f};
        CHECK(vapprox(id.rotate(v), v));
    }

    TEST_CASE("from_axis_angle_90deg")
    {
        Q q = Q::from_axis_angle(V::up(), static_cast<float>(pi) / 2.0f);
        CHECK(approx(q.length(), 1.0f));
        // Engine uses -sin(half) convention: +90° around +Y rotates right → back (+Z = -forward)
        V rotated = q.rotate(V::right());
        CHECK(vapprox(rotated, -V::forward()));
    }

    TEST_CASE("from_axis_angle_180deg")
    {
        Q q       = Q::from_axis_angle(V::up(), static_cast<float>(pi));
        V rotated = q.rotate(V::right());
        CHECK(approx(rotated.x, -1.0f));
        CHECK(approx(rotated.y, 0.0f));
        CHECK(approx(std::abs(rotated.z), 0.0f));
    }

    TEST_CASE("identity_to_mat4")
    {
        M m = Q::identity().to_mat4();
        CHECK(mapprox(m, M::identity()));
    }

    TEST_CASE("slerp_endpoints")
    {
        Q a = Q::identity();
        Q b = Q::from_axis_angle(V::up(), static_cast<float>(pi) / 2.0f);
        CHECK(qapprox(slerp(a, b, 0.0f), a));
        CHECK(qapprox(slerp(a, b, 1.0f), b));
    }

    TEST_CASE("slerp_midpoint_is_unit")
    {
        Q a   = Q::identity();
        Q b   = Q::from_axis_angle(V::up(), static_cast<float>(pi));
        Q mid = slerp(a, b, 0.5f);
        CHECK(approx(mid.length(), 1.0f));
    }

    TEST_CASE("hamilton_product_anti_commutativity")
    {
        Q i{1, 0, 0, 0};
        Q j{0, 1, 0, 0};
        // i*j = k, j*i = -k
        Q ij = i * j;
        Q ji = j * i;
        CHECK(qapprox(ij, {0, 0, 1, 0}));
        CHECK(qapprox(ji, {0, 0, -1, 0}));
    }
}
