#include "doctest/doctest.h"
#include <cstdint>
#include <functional>
#include <unordered_set>
#include "Ignis/Core/UUID.h"

using namespace Ignis;

TEST_SUITE("UUID")
{
    TEST_CASE("explicit_ctor_preserves_value")
    {
        UUID u{42};
        CHECK(static_cast<uint64_t>(u) == 42u);
    }

    TEST_CASE("invalid_sentinel")
    {
        CHECK(UUID::s_invalid == 0u);
        UUID invalid{UUID::s_invalid};
        CHECK(static_cast<uint64_t>(invalid) == UUID::s_invalid);
    }

    TEST_CASE("default_ctor_invalid")
    {
        UUID u{};
        CHECK(static_cast<uint64_t>(u) == UUID::s_invalid);
    }

    TEST_CASE("create_nonzero")
    {
        CHECK(static_cast<uint64_t>(UUID::create()) != UUID::s_invalid);
    }

    TEST_CASE("equality_operators")
    {
        UUID a{100};
        UUID b{100};
        UUID c{200};
        CHECK(a == b);
        CHECK(a != c);
    }

    TEST_CASE("uniqueness")
    {
        std::unordered_set<uint64_t> seen;
        constexpr int                kCount = 1000;
        seen.reserve(kCount);
        for (int i = 0; i < kCount; ++i)
        {
            const UUID u = UUID::create();
            seen.insert(static_cast<uint64_t>(u));
        }
        CHECK(static_cast<int>(seen.size()) == kCount);
    }

    TEST_CASE("std_hash")
    {
        std::hash<UUID> h;
        UUID            a{1};
        UUID            b{2};
        CHECK(h(a) == h(a));
        CHECK(h(a) != h(b));
    }

    TEST_CASE("hash_zero_uuid")
    {
        std::hash<UUID> h;
        UUID            invalid{0};
        CHECK(h(invalid) == std::hash<uint64_t>{}(0u));
    }

    TEST_CASE("usable_as_unordered_map_key")
    {
        std::unordered_set<UUID> uuids;
        UUID                     a{10};
        UUID                     b{20};
        uuids.insert(a);
        uuids.insert(b);
        CHECK(uuids.size() == 2u);
        CHECK(uuids.count(a) == 1u);
        CHECK(uuids.count(UUID{10}) == 1u);
    }
}
