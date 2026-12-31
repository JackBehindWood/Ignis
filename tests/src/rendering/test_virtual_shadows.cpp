#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Modules/Shadow/Virtual/VirtualShadowMaps.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"

using namespace Ignis;

namespace
{

RenderScene empty_scene()
{
    RenderScene scene;
    scene.table_id      = 1;
    scene.table_version = 1;
    return scene;
}

const Math::Vec3f k_down = Math::Vec3f{0.3f, -1.0f, 0.2f}.normalized();

} // namespace

TEST_SUITE("VirtualShadows")
{
    TEST_CASE("sun_levels_cover_twice_the_shadow_distance")
    {
        CHECK(vsm_sun_level_count(4.0f) == 1);
        CHECK(vsm_sun_level_count(60.0f) == 5);
        CHECK(vsm_sun_level_count(1.0e6f) == k_vsm_sun_levels);
    }

    TEST_CASE("a_small_camera_move_keeps_every_map")
    {
        VirtualShadowMaps maps;
        const RenderScene scene = empty_scene();
        const auto        first =
            maps.update(IgnisTests::look_from({0.0f, 2.0f, -6.0f}), 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f);
        const auto next =
            maps.update(IgnisTests::look_from({0.001f, 2.0f, -6.0f}), 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f);
        CHECK(first.all_dirty);
        CHECK_FALSE(next.all_dirty);
        for (uint32_t i = 0; i < vsm_sun_level_count(60.0f); ++i)
        {
            CHECK(next.maps[i].generation == first.maps[i].generation);
        }
    }

    TEST_CASE("turning_the_sun_redraws_its_levels")
    {
        VirtualShadowMaps maps;
        const RenderScene scene  = empty_scene();
        const CameraData  camera = IgnisTests::look_from({0.0f, 2.0f, -6.0f});
        const auto        first  = maps.update(camera, 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f);
        const Math::Vec3f turned = Math::Vec3f{0.4f, -1.0f, 0.2f}.normalized();
        const auto        next   = maps.update(camera, 60.0f, &turned, {}, scene, 1, 64, 32, 0.001f);
        CHECK(next.maps[0].generation != first.maps[0].generation);
    }

    TEST_CASE("changed_casters_are_passed_on_once")
    {
        VirtualShadowMaps maps;
        RenderScene       scene  = empty_scene();
        const CameraData  camera = IgnisTests::look_from({0.0f, 2.0f, -6.0f});
        maps.update(camera, 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f);
        scene.table_version = 2;
        scene.changes.push_back({2, {{0.0f, 0.0f, 0.0f}, 1.0f}, {{1.0f, 0.0f, 0.0f}, 1.0f}});
        CHECK(maps.update(camera, 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f).changed.size() == 2);
        CHECK(maps.update(camera, 60.0f, &k_down, {}, scene, 1, 64, 32, 0.001f).changed.empty());
    }
}

namespace
{

struct Probe
{
    float below_caster;
    float open_floor;
};

// A floor with a small box above the origin, seen from the front; light comes from above. The third frame, so that
// what was drawn into pages is also read back from them.
template <typename AddLight>
Probe shade(AddLight add_light, bool casts, bool paged, uint32_t pool = 0)
{
    Scene scene;
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
    add_light(scene, casts);

    const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
    SceneExtractor   extractor;
    SceneRenderer    renderer;
    SceneView        view;
    extractor.prepare(scene);
    view.resize(128, 128);
    view.virtual_shadows      = paged;
    view.virtual_shadow_pages = pool;
    for (int frame = 0; frame < 3; ++frame)
    {
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }
    IgnisTests::Image image;
    image.size = 128;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
    const auto at = [&](Math::Vec3f world)
    {
        const Math::Vec4f clip = camera.view_projection * Math::Vec4f(world, 1.0f);
        return image.at(clip.x / clip.w, clip.y / clip.w).x;
    };
    return {at({0.0f, 0.0f, 0.0f}), at({1.6f, 0.0f, 0.0f})};
}

template <typename AddLight>
void check_paged_shadow(AddLight add_light, uint32_t pool = 0)
{
    IgnisTests::init_renderer();
    const Probe lit    = shade(add_light, false, true, pool);
    const Probe shadow = shade(add_light, true, true, pool);
    CHECK(lit.below_caster > 40.0f);
    CHECK(shadow.below_caster == 0.0f);
    CHECK(shadow.open_floor == doctest::Approx(lit.open_floor).epsilon(0.02));
}

} // namespace

TEST_SUITE("VirtualShadows")
{
    TEST_CASE("a_directional_light_is_blocked_by_its_pages")
    {
        check_paged_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity = scene.create_entity("sun");
                auto&  light  = entity.add_component<DirectionalLightComponent>();
                IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
                light.intensity    = Photometry::legacy_lux(2.0f);
                light.cast_shadows = casts;
            });
    }

    TEST_CASE("a_spot_light_is_blocked_by_its_pages")
    {
        check_paged_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity                                       = scene.create_entity("spot");
                entity.add_component<TransformComponent>().position = {0.0f, 3.0f, 0.0f};
                auto& light                                         = entity.add_component<SpotLightComponent>();
                IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
                light.inner_cone_angle = 40.0f;
                light.outer_cone_angle = 50.0f;
                light.intensity        = Photometry::legacy_spot_lumens(20.0f);
                light.radius           = 20.0f;
                light.cast_shadows     = casts;
            });
    }

    TEST_CASE("a_point_light_is_blocked_by_its_pages")
    {
        check_paged_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity                                       = scene.create_entity("point");
                entity.add_component<TransformComponent>().position = {0.0f, 3.0f, 0.0f};
                auto& light                                         = entity.add_component<PointLightComponent>();
                light.intensity                                     = Photometry::legacy_point_lumens(20.0f);
                light.radius                                        = 20.0f;
                light.cast_shadows                                  = casts;
            });
    }

    TEST_CASE("a_pool_too_small_still_shadows")
    {
        check_paged_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity = scene.create_entity("sun");
                auto&  light  = entity.add_component<DirectionalLightComponent>();
                IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
                light.intensity    = Photometry::legacy_lux(2.0f);
                light.cast_shadows = casts;
            },
            64);
    }
}
