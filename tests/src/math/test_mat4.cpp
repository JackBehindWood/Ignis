#include "doctest/doctest.h"
#include "Ignis/Math/Mat4.h"
#include <cmath>

using namespace Ignis::Math;
using M  = Mat4f;
using V3 = Vec3f;
using V4 = Vec4f;

static constexpr float kEps = 1e-5f;
static bool            approx(float a, float b)
{
    return std::abs(a - b) < kEps;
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

TEST_SUITE("Mat4")
{
    TEST_CASE("identity")
    {
        M id = M::identity();
        CHECK(approx(id.m[0], 1.0f));
        CHECK(approx(id.m[5], 1.0f));
        CHECK(approx(id.m[10], 1.0f));
        CHECK(approx(id.m[15], 1.0f));
        CHECK(approx(id.m[1], 0.0f));
        CHECK(approx(id.m[4], 0.0f));
    }

    TEST_CASE("column_major_layout")
    {
        // m[col*4 + row]
        M m{};
        m.m[0] = 1; // col0, row0
        m.m[1] = 2; // col0, row1
        m.m[4] = 3; // col1, row0
        m.m[5] = 4; // col1, row1

        CHECK(approx(m.at(0, 0), 1.0f));
        CHECK(approx(m.at(1, 0), 2.0f));
        CHECK(approx(m.at(0, 1), 3.0f));
        CHECK(approx(m.at(1, 1), 4.0f));
    }

    TEST_CASE("at_accessor")
    {
        M id = M::identity();
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                float expected = (r == c) ? 1.0f : 0.0f;
                CHECK(approx(id.at(r, c), expected));
            }
        }
    }

    TEST_CASE("multiply_by_identity")
    {
        M id = M::identity();
        M a{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        CHECK(mapprox(a * id, a));
        CHECK(mapprox(id * a, a));
    }

    TEST_CASE("multiply_vec4")
    {
        M  id = M::identity();
        V4 v{1, 2, 3, 1};
        V4 r = id * v;
        CHECK(approx(r.x, 1.0f));
        CHECK(approx(r.y, 2.0f));
        CHECK(approx(r.z, 3.0f));
        CHECK(approx(r.w, 1.0f));
    }

    TEST_CASE("transpose")
    {
        M a{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        M t = a.transposed();
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c)
            {
                CHECK(approx(a.at(r, c), t.at(c, r)));
            }
        }
    }

    TEST_CASE("transpose_identity")
    {
        CHECK(mapprox(M::identity().transposed(), M::identity()));
    }

    TEST_CASE("translate")
    {
        M t = translate(V3{3, 4, 5});
        CHECK(approx(t.m[12], 3.0f));
        CHECK(approx(t.m[13], 4.0f));
        CHECK(approx(t.m[14], 5.0f));
        CHECK(approx(t.m[0], 1.0f));
        CHECK(approx(t.m[5], 1.0f));
        CHECK(approx(t.m[10], 1.0f));

        V4 p{1, 0, 0, 1};
        V4 r = t * p;
        CHECK(approx(r.x, 4.0f));
        CHECK(approx(r.y, 4.0f));
        CHECK(approx(r.z, 5.0f));
    }

    TEST_CASE("scale")
    {
        M s = scale(V3{2, 3, 4});
        CHECK(approx(s.m[0], 2.0f));
        CHECK(approx(s.m[5], 3.0f));
        CHECK(approx(s.m[10], 4.0f));
        CHECK(approx(s.m[15], 1.0f));

        V4 p{1, 1, 1, 1};
        V4 r = s * p;
        CHECK(approx(r.x, 2.0f));
        CHECK(approx(r.y, 3.0f));
        CHECK(approx(r.z, 4.0f));
    }

    TEST_CASE("row_col")
    {
        M id = M::identity();
        CHECK(approx(id.row(0).x, 1.0f));
        CHECK(approx(id.row(0).y, 0.0f));
        CHECK(approx(id.col(1).y, 1.0f));
        CHECK(approx(id.col(1).x, 0.0f));
    }
}
