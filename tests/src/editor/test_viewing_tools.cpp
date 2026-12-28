#include <doctest/doctest.h>

#include <Ignis.h>
#include "Editing/CameraBookmarks.h"
#include "Editing/Screenshot.h"

#include <stb/stb_image.h>

using namespace Ignis;

TEST_CASE("camera bookmarks are kept per scene and survive a reload")
{
    const Path file = Filesystem::temp_directory_path() / "ignis_bookmarks" / "camera_bookmarks.yaml";
    Filesystem::remove_all(file.parent_path());

    CameraBookmarks bookmarks;
    bookmarks.load(file);
    CHECK_FALSE(bookmarks.get("a.igscene", 0));
    bookmarks.set("a.igscene", 2, {{1.0f, 2.5f, -3.0f}, 45.0f, -10.0f});
    bookmarks.set("a.igscene", k_camera_bookmarks, {});
    bookmarks.save();

    CameraBookmarks read;
    read.load(file);
    const Optional<ViewPose> pose = read.get("a.igscene", 2);
    REQUIRE(pose);
    CHECK(pose->position.y == 2.5f);
    CHECK(pose->yaw == 45.0f);
    CHECK(pose->pitch == -10.0f);
    CHECK_FALSE(read.get("b.igscene", 2));
    CHECK_FALSE(read.get("a.igscene", 0));
}

TEST_CASE("a screenshot keeps its colours and is opaque")
{
    const Path file = Filesystem::temp_directory_path() / "ignis_screenshot" / "shot.png";
    Filesystem::remove_all(file.parent_path());

    REQUIRE(write_png_bgra(file, {10, 20, 30, 0, 40, 50, 60, 0}, 2, 1));
    int      width = 0, height = 0, channels = 0;
    stbi_uc* rgba = stbi_load(file.string().c_str(), &width, &height, &channels, 4);
    REQUIRE(rgba);
    CHECK(width == 2);
    CHECK(height == 1);
    CHECK(rgba[0] == 30);
    CHECK(rgba[2] == 10);
    CHECK(rgba[3] == 255);
    CHECK(rgba[4] == 60);
    stbi_image_free(rgba);
    CHECK_FALSE(write_png_bgra(file, {}, 2, 1));
}
