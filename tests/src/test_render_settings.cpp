#include "igpch.h"
#include "doctest/doctest.h"
#include "Ignis/Settings/RenderSettingsYaml.h"

using namespace Ignis;

TEST_CASE("render settings: the choices survive a save and a load")
{
    const Path     file = Filesystem::temp_directory_path() / "ignis_test_render_settings.yaml";
    RenderSettings written;
    written.msaa_samples       = 2;
    written.shadow_quality     = ShadowQuality::Ultra;
    written.shading_path       = ShadingPath::Deferred;
    written.temporal_aa        = false;
    written.sharpness          = 0.25f;
    written.screen_quality     = ScreenQuality::Ultra;
    written.volumetric_quality = VolumetricQuality::Low;
    written.disabled_modules   = {"atmosphere", "a_plugin_not_loaded"};
    YamlWriter writer;
    write_render_settings(writer, written);
    REQUIRE(writer.write(file));

    RenderSettings read;
    read_render_settings(YamlReader(file), read);
    Filesystem::remove(file);
    CHECK(read.msaa_samples == 2);
    CHECK(read.shadow_quality == ShadowQuality::Ultra);
    CHECK(read.shading_path == ShadingPath::Deferred);
    CHECK_FALSE(read.temporal_aa);
    CHECK(read.sharpness == doctest::Approx(0.25f));
    CHECK(read.screen_quality == ScreenQuality::Ultra);
    CHECK(read.volumetric_quality == VolumetricQuality::Low);
    CHECK(read.disabled_modules == written.disabled_modules);
}
