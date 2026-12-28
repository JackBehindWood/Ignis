#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Thumbnails/ThumbnailCache.h"
#include "Assets/Thumbnails/ThumbnailRenderer.h"

using namespace Ignis;

namespace
{

struct FakeGenerator : IThumbnailGenerator
{
    ThumbnailStatus next  = ThumbnailStatus::Waiting;
    int             calls = 0;

    ThumbnailStatus generate(const Path&, Thumbnail& thumbnail, ThumbnailRenderer&) override
    {
        thumbnail.asset  = AssetID(7);
        thumbnail.uv0[0] = static_cast<float>(++calls);
        return next;
    }
};

struct Fixture
{
    ThumbnailCache    cache;
    ThumbnailRenderer renderer;
    FakeGenerator*    fake = nullptr;

    Fixture()
    {
        auto generator = create_unique<FakeGenerator>();
        fake           = generator.get();
        cache.add_generator(AssetKind::Mesh, std::move(generator));
    }
    const Thumbnail* request()
    {
        return cache.request("a.obj", AssetKind::Mesh);
    }
};

} // namespace

TEST_CASE("a queued thumbnail shows once it has been rendered")
{
    Fixture f;
    CHECK_FALSE(f.request());
    f.cache.tick(f.renderer);
    CHECK_FALSE(f.request());

    f.fake->next = ThumbnailStatus::Queued;
    f.cache.tick(f.renderer);
    CHECK_FALSE(f.request());
    f.cache.promote_queued();
    REQUIRE(f.request());
    f.cache.tick(f.renderer);
    CHECK(f.fake->calls == 2);
}

TEST_CASE("a reloaded asset is redrawn, and the old thumbnail stays until then")
{
    Fixture f;
    f.fake->next = ThumbnailStatus::Ready;
    f.request();
    f.cache.tick(f.renderer);
    REQUIRE(f.request());

    f.cache.invalidate(AssetID(8));
    f.cache.tick(f.renderer);
    CHECK(f.fake->calls == 1);

    f.fake->next = ThumbnailStatus::Waiting;
    f.cache.invalidate(AssetID(7));
    f.cache.tick(f.renderer);
    CHECK(f.request()->uv0[0] == 1.0f);
    f.fake->next = ThumbnailStatus::Ready;
    f.cache.tick(f.renderer);
    CHECK(f.request()->uv0[0] == 3.0f);
}

TEST_CASE("an asset reloaded while queued is redrawn after the flush")
{
    Fixture f;
    f.fake->next = ThumbnailStatus::Queued;
    f.request();
    f.cache.tick(f.renderer);
    f.cache.invalidate(AssetID(7));
    f.cache.promote_queued();
    f.cache.tick(f.renderer);
    CHECK(f.fake->calls == 2);
}

TEST_CASE("failures and kinds without a generator are not retried")
{
    Fixture f;
    f.fake->next = ThumbnailStatus::Failed;
    f.request();
    f.cache.request("a.txt", AssetKind::Other);
    f.cache.tick(f.renderer);
    f.cache.tick(f.renderer);
    CHECK(f.fake->calls == 1);
    CHECK_FALSE(f.request());
}
