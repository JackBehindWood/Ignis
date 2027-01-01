#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Modules/Shadow/Virtual/VirtualShadowMaps.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"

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

namespace
{

constexpr uint32_t k_image = 128;

// One view kept across frames, as a viewport is.
struct Viewer
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    CameraData     camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});

    Viewer(Scene& scene, bool paged)
    {
        extractor.prepare(scene);
        view.resize(k_image, k_image);
        view.virtual_shadows = paged;
    }

    IgnisTests::Image frame(Scene& scene, int count = 1)
    {
        for (int i = 0; i < count; ++i)
        {
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
        }
        IgnisTests::Image image;
        image.size = k_image;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
        return image;
    }

    VirtualShadowStats stats()
    {
        const ModuleRegistry& modules = Renderer::get_modules();
        return static_cast<ShadowModule&>(modules.get(modules.find<ShadowModule>())).page_stats(view);
    }
};

// The share of pixels whose red differs by more than a little.
float differing(const IgnisTests::Image& a, const IgnisTests::Image& b)
{
    uint32_t count = 0;
    for (size_t i = 0; i < a.bgra.size(); i += 4)
    {
        count += std::abs(static_cast<int>(a.bgra[i + 2]) - static_cast<int>(b.bgra[i + 2])) > 24 ? 1 : 0;
    }
    return static_cast<float>(count) / (k_image * k_image);
}

enum class Kind
{
    Sun,
    Spot,
    Point,
    Rect
};

Entity add_light(Scene& scene, Kind kind)
{
    Entity entity = scene.create_entity("light");
    if (kind == Kind::Sun)
    {
        auto& light = entity.add_component<DirectionalLightComponent>();
        IgnisTests::aim(entity, {0.3f, -1.0f, 0.2f});
        light.intensity = Photometry::legacy_lux(2.0f);
        return entity;
    }
    entity.add_component<TransformComponent>().position = {0.0f, 3.0f, 0.0f};
    if (kind == Kind::Spot)
    {
        auto& light = entity.add_component<SpotLightComponent>();
        IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
        light.inner_cone_angle = 40.0f;
        light.outer_cone_angle = 50.0f;
        light.intensity        = Photometry::legacy_spot_lumens(20.0f);
        light.radius           = 20.0f;
    }
    else if (kind == Kind::Point)
    {
        auto& light     = entity.add_component<PointLightComponent>();
        light.intensity = Photometry::legacy_point_lumens(20.0f);
        light.radius    = 20.0f;
    }
    else
    {
        auto& light = entity.add_component<RectLightComponent>();
        IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
        light.radius = 20.0f;
    }
    return entity;
}

void set_casts(Entity light, Kind kind, bool casts)
{
    switch (kind)
    {
        case Kind::Sun:
            light.get_component<DirectionalLightComponent>().cast_shadows = casts;
            break;
        case Kind::Spot:
            light.get_component<SpotLightComponent>().cast_shadows = casts;
            break;
        case Kind::Point:
            light.get_component<PointLightComponent>().cast_shadows = casts;
            break;
        case Kind::Rect:
            light.get_component<RectLightComponent>().cast_shadows = casts;
            break;
    }
}

Entity floor_and_box(Scene& scene)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
    return IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
}

void check_like_atlas(Kind kind)
{
    IgnisTests::init_renderer();
    Scene scene;
    floor_and_box(scene);
    add_light(scene, kind);
    Viewer     atlas(scene, false);
    Viewer     paged(scene, true);
    const auto wanted = atlas.frame(scene, 3);
    // The atlas's bias leaves its shadow about a pixel short all round; the pages' outline is where geometry puts it.
    // Only the near, perspective lights show it here.
    const float bound = kind == Kind::Sun ? 0.005f : 0.01f;
    CHECK(differing(wanted, paged.frame(scene, 3)) < bound);

    // The bound means something only if losing the shadow would break it.
    Scene unshadowed;
    floor_and_box(unshadowed);
    Entity light = add_light(unshadowed, kind);
    set_casts(light, kind, false);
    Viewer without(unshadowed, false);
    CHECK(differing(wanted, without.frame(unshadowed, 3)) > 1.5f * bound);
}

// After `change`, a view that kept its pages shows what one that never had any does.
template <typename Change>
void check_cached_equals_fresh(Kind kind, Change change)
{
    IgnisTests::init_renderer();
    Scene      scene;
    Entity     box   = floor_and_box(scene);
    Entity     light = add_light(scene, kind);
    Viewer     kept(scene, true);
    const auto before = kept.frame(scene, 3);
    change(scene, box, light);
    const auto after = kept.frame(scene, 2);
    Viewer     fresh(scene, true);
    const auto wanted = fresh.frame(scene, 3);
    CHECK(differing(after, wanted) < 0.002f);
    CHECK(differing(before, wanted) > 0.002f); // or the change showed nothing
}

void check_changes(Kind kind)
{
    SUBCASE("a caster moves")
    {
        check_cached_equals_fresh(kind, [](Scene&, Entity box, Entity)
                                  { box.get_component<TransformComponent>().position = {1.0f, 1.0f, 0.0f}; });
    }
    SUBCASE("a caster appears")
    {
        check_cached_equals_fresh(kind, [](Scene& scene, Entity, Entity)
                                  { IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-1.4f, 0.5f, 0.0f}); });
    }
    SUBCASE("a caster leaves")
    {
        check_cached_equals_fresh(kind, [](Scene& scene, Entity box, Entity) { scene.destroy_entity(box); });
    }
}

} // namespace

TEST_SUITE("VirtualShadows")
{
    TEST_CASE("a_still_frame_draws_no_page")
    {
        IgnisTests::init_renderer();
        Scene scene;
        floor_and_box(scene);
        add_light(scene, Kind::Sun);
        add_light(scene, Kind::Point);
        Viewer viewer(scene, true);
        viewer.frame(scene);
        CHECK(viewer.stats().requested > 0);
        CHECK(viewer.stats().drawn > 0);
        viewer.frame(scene, 3);
        CHECK(viewer.stats().drawn == 0);
        CHECK(viewer.stats().cached > 0);
        CHECK(viewer.stats().overflowed == 0);
        CHECK(viewer.stats().dropped_pairs == 0);
    }

    TEST_CASE("redraws_beyond_the_budget_wait_their_turn")
    {
        IgnisTests::init_renderer();
        Scene scene;
        floor_and_box(scene);
        Entity sun = add_light(scene, Kind::Sun);
        Viewer kept(scene, true);
        kept.view.virtual_shadow_budget = 2;
        const auto before               = kept.frame(scene, 60);
        CHECK(kept.stats().drawn == 0);
        const uint32_t pages = kept.stats().requested;

        IgnisTests::aim(sun, {-0.5f, -1.0f, -0.3f});
        kept.frame(scene);
        // The sun's base map is always drawn.
        CHECK(kept.stats().drawn <= 2 + k_vsm_base_pages * k_vsm_base_pages);
        CHECK(kept.stats().drawn < pages);
        const auto after = kept.frame(scene, 60);
        CHECK(kept.stats().drawn == 0);
        Viewer     fresh(scene, true);
        const auto wanted = fresh.frame(scene, 3);
        CHECK(differing(after, wanted) < 0.002f);
        CHECK(differing(before, wanted) > 0.002f);
    }

    TEST_CASE("a_point_light_keeps_its_pages_as_the_camera_pulls_back")
    {
        IgnisTests::init_renderer();
        Scene scene;
        floor_and_box(scene);
        add_light(scene, Kind::Point);
        Viewer viewer(scene, true);
        // Large enough that the light's atlas tile would shrink with distance.
        viewer.view.resize(1024, 1024);
        viewer.frame(scene);
        REQUIRE_FALSE(viewer.view.state().shadow_draws.empty());
        const Math::Mat4f near_face = viewer.view.state().shadow_draws.front().view.view_projection;
        viewer.camera               = IgnisTests::look_from({0.0f, 40.0f, -60.0f});
        viewer.frame(scene);
        const Math::Mat4f far_face = viewer.view.state().shadow_draws.front().view.view_projection;
        CHECK(std::memcmp(&far_face, &near_face, sizeof(Math::Mat4f)) == 0);
    }

    TEST_CASE("the_page_view_tells_drawn_pages_from_kept_ones")
    {
        IgnisTests::init_renderer();
        Scene scene;
        floor_and_box(scene);
        add_light(scene, Kind::Sun);
        Viewer viewer(scene, true);
        viewer.view.debug_mode = k_page_debug_mode;
        // Red is the image's third byte and green its second.
        const auto count = [](const IgnisTests::Image& image, auto matches)
        {
            uint32_t found = 0;
            for (size_t i = 0; i < image.bgra.size(); i += 4)
            {
                found += matches(static_cast<int>(image.bgra[i + 2]), static_cast<int>(image.bgra[i + 1])) ? 1 : 0;
            }
            return found;
        };
        const auto orange = [](int red, int green) { return red > green + 20; };
        const auto green  = [](int red, int g) { return g > red + 20; };

        const IgnisTests::Image first = viewer.frame(scene);
        CHECK(count(first, orange) > 500);
        CHECK(count(first, green) == 0);
        const IgnisTests::Image kept = viewer.frame(scene, 3);
        CHECK(count(kept, green) > 500);
        CHECK(count(kept, orange) == 0);
    }

    TEST_CASE("pages_shadow_like_the_atlas_under_the_sun")
    {
        check_like_atlas(Kind::Sun);
    }
    TEST_CASE("pages_shadow_like_the_atlas_under_a_spot_light")
    {
        check_like_atlas(Kind::Spot);
    }
    TEST_CASE("pages_shadow_like_the_atlas_under_a_point_light")
    {
        check_like_atlas(Kind::Point);
    }
    TEST_CASE("pages_shadow_like_the_atlas_under_a_rectangle_light")
    {
        check_like_atlas(Kind::Rect);
    }
    TEST_CASE("pages_shadow_like_the_atlas_on_the_deferred_path")
    {
        IgnisTests::init_renderer();
        Renderer::set_shading_path(ShadingPath::Deferred);
        check_like_atlas(Kind::Sun);
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
    }

    TEST_CASE("cached_sun_pages_equal_fresh_ones")
    {
        check_changes(Kind::Sun);
    }
    TEST_CASE("cached_spot_pages_equal_fresh_ones")
    {
        check_changes(Kind::Spot);
    }
}

TEST_SUITE("VirtualShadows")
{
    TEST_CASE("a_custom_vertex_shader_is_made_to_draw_into_pages")
    {
        IgnisTests::init_renderer();
        const String          source = R"(
#include <Ignis.hlsl>
struct VertexIn
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD;
};
struct VertexOut
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD;
};
VertexOut VSMain(VertexIn input, uint instance : SV_InstanceID)
{
    float4x4  world = g_instances[g_visible_indices[instance]].world_matrix;
    VertexOut o;
    o.position = mul(g_frame.view_projection, mul(world, float4(input.position * 1.5, 1.0)));
    o.uv       = input.uv;
    return o;
}
float4 PSMain(VertexOut input) : SV_TARGET
{
    return float4(input.uv, 0.0, 1.0);
}
)";
        ShaderCompilerOptions opts;
        opts.include_dirs = {Path(IG_ENGINE_SHADERS_DIR) / "include"};
        const SharedPtr<RenderShader> shader =
            ShaderCache::get().get_or_compile(source, "paged_probe.hlsl", GRIShaderStage::Vertex, opts);
        REQUIRE(shader);
        CHECK(ShaderCache::get().get_paged_shadow_variant(*shader));
    }
}
