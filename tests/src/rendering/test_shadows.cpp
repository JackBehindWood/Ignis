#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Lighting/Shadows.h"
#include "Ignis/Rendering/Lighting/ShadowAtlas.h"
#include "Ignis/Rendering/Pipeline/ViewState.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_size = 128;

struct Probe
{
    float below_caster;
    float open_floor;
};

// A floor with a small box above the origin, seen from the front; light comes from above.
template <typename AddLight>
Probe shade(AddLight add_light, bool casts)
{
    Scene scene;
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
    add_light(scene, casts);

    const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
    const auto       image  = IgnisTests::render(scene, camera, k_size);
    const auto       at     = [&](Math::Vec3f world)
    {
        const Math::Vec4f clip = camera.view_projection * Math::Vec4f(world, 1.0f);
        return image.at(clip.x / clip.w, clip.y / clip.w).x;
    };
    return {at({0.0f, 0.0f, 0.0f}), at({1.6f, 0.0f, 0.0f})};
}

template <typename AddLight>
void check_shadow(AddLight add_light)
{
    const Probe lit    = shade(add_light, false);
    const Probe shadow = shade(add_light, true);
    CHECK(lit.below_caster > 40.0f);
    CHECK(shadow.below_caster == 0.0f);
    CHECK(shadow.open_floor == doctest::Approx(lit.open_floor).epsilon(0.02)); // no acne
}

} // namespace

TEST_SUITE("Shadows")
{
    TEST_CASE("the_most_important_lights_keep_their_shadows_when_the_atlas_is_full")
    {
        const auto wanting = [](LightType type)
        {
            GPULightData light;
            light.type         = type;
            light.shadow_index = 0;
            light.angle_scale  = 4.0f;
            light.angle_offset = -3.0f;
            return light;
        };
        // In importance order: ten points take 60 of the 64 views.
        Vector<GPULightData> lights(10, wanting(LightType::Point));
        lights.push_back(wanting(LightType::Point));
        for (int i = 0; i < 5; ++i)
        {
            lights.push_back(wanting(LightType::Spot));
        }
        Vector<ShadowSource> sources;
        for (uint64_t i = 0; i < lights.size(); ++i)
        {
            sources.push_back({100 + i, 0.05f});
        }

        GPUFrameData          frame{};
        ShadowAtlas           atlas;
        Vector<GPUShadowView> data;
        build_shadow_views(IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 60.0f, frame, lights, sources, atlas, 1440, 0.0f,
                           data);

        CHECK(lights[9].shadow_index >= 0);
        CHECK(lights[10].shadow_index == -1); // six views do not fit
        CHECK(lights[14].shadow_index >= 0);  // one does
        CHECK(lights[15].shadow_index == -1);
        CHECK(data.size() == k_shadow_cascades + k_max_local_shadows);
    }

    TEST_CASE("the_atlas_keeps_tiles_in_place_without_overlap")
    {
        ShadowAtlas atlas;
        const auto  overlap_free = [&](const Vector<ShadowRequest>& requests)
        {
            Vector<uint8_t> used(32 * 32, 0);
            for (const ShadowRequest& request : requests)
            {
                const ShadowGrant* grant = atlas.find(request.key);
                if (!grant)
                {
                    continue;
                }
                for (uint32_t i = 0; i < grant->count; ++i)
                {
                    const uint32_t cells = grant->size / 128;
                    for (uint32_t y = 0; y < cells; ++y)
                    {
                        for (uint32_t x = 0; x < cells; ++x)
                        {
                            uint8_t& cell = used[(grant->y[i] / 128 + y) * 32 + grant->x[i] / 128 + x];
                            if (cell++)
                            {
                                return false;
                            }
                        }
                    }
                }
            }
            return true;
        };

        Vector<ShadowRequest> requests = {{1, 6, 512}, {2, 1, 1024}, {3, 1, 128}, {4, 6, 256}};
        atlas.update(requests, 0.0f);
        REQUIRE(overlap_free(requests));
        const ShadowGrant first = *atlas.find(1);

        requests.insert(requests.begin(), {5, 1, 1024});
        requests.erase(requests.begin() + 2); // key 2 leaves
        atlas.update(requests, 0.0f);
        CHECK(overlap_free(requests));
        CHECK(atlas.find(2) == nullptr);
        REQUIRE(atlas.find(5));
        CHECK(atlas.find(1)->x == first.x);
        CHECK(atlas.find(1)->y == first.y);

        // Fragmented, then filled to the last cell: everything admitted still gets a place.
        Vector<ShadowRequest> full;
        for (uint64_t key = 10; key < 74; ++key)
        {
            full.push_back({key, 1, static_cast<uint32_t>(key % 2 ? 512 : 256)});
        }
        atlas.update(full, 0.0f);
        full.insert(full.begin(), {99, 6, 1024});
        atlas.update(full, 0.0f);
        CHECK(atlas.find(99));
        CHECK(overlap_free(full));
    }

    TEST_CASE("a_light_fades_instead_of_popping")
    {
        ShadowAtlas           atlas(4096, 1);
        Vector<ShadowRequest> requests = {{1, 1, 512}, {2, 1, 512}};
        atlas.update(requests, 0.1f);
        CHECK(atlas.find(1)->fade == 1.0f); // nothing to fade from on the first sight of a light
        CHECK(atlas.find(2) == nullptr);

        std::swap(requests[0], requests[1]);
        atlas.update(requests, 0.1f);
        REQUIRE(atlas.find(1));
        CHECK(atlas.find(1)->fade == doctest::Approx(0.6f));
        CHECK(atlas.find(2) == nullptr); // waits for the view

        atlas.update(requests, 0.1f);
        atlas.update(requests, 0.1f);
        CHECK(atlas.find(1) == nullptr);
        REQUIRE(atlas.find(2));
        CHECK(atlas.find(2)->fade == doctest::Approx(0.4f));
    }

    TEST_CASE("a_directional_light_is_blocked")
    {
        check_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity = scene.create_entity("sun");
                auto&  light  = entity.add_component<DirectionalLightComponent>();
                IgnisTests::aim(entity, {0.0f, -1.0f, 0.0f});
                light.intensity    = Photometry::legacy_lux(2.0f);
                light.cast_shadows = casts;
            });
    }

    TEST_CASE("a_spot_light_is_blocked")
    {
        check_shadow(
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

    TEST_CASE("a_point_light_is_blocked")
    {
        check_shadow(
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

    TEST_CASE("shadow_maps_sample_materials_without_the_temporal_bias")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube);
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.0f, -1.0f, 0.0f});

        SceneExtractor extractor;
        SceneRenderer  renderer;
        SceneView      view;
        extractor.prepare(scene);
        view.resize(k_size, k_size);
        view.temporal_aa = true;

        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_scene(view, extractor.extract(scene, IgnisTests::look_from({0.0f, 4.0f, -6.0f})), builder);

        const auto mip_bias = [](const FrameUniformAllocator::Allocation& at)
        {
            const auto* bytes = static_cast<const uint8_t*>(at.buffer->get_mapped_data());
            return reinterpret_cast<const GPUFrameData*>(bytes + at.offset)->mip_bias;
        };
        CHECK(mip_bias(view.state().frame) < 0.0f);
        REQUIRE_FALSE(view.state().shadow_draws.empty());
        for (const ShadowDraw& draw : view.state().shadow_draws)
        {
            CHECK(mip_bias(draw.frame) == 0.0f);
        }
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }

    TEST_CASE("a_cached_shadow_frame_equals_a_fresh_one_after_each_change")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        Entity box = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>().intensity = Photometry::legacy_lux(1.0f);
        IgnisTests::aim(sun, {0.2f, -1.0f, 0.1f});
        Entity lamp                                       = scene.create_entity("point");
        lamp.add_component<TransformComponent>().position = {1.0f, 3.0f, 0.0f};
        auto& light                                       = lamp.add_component<PointLightComponent>();
        light.radius                                      = 20.0f;
        light.intensity                                   = Photometry::legacy_point_lumens(10.0f);

        const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
        SceneExtractor   extractor;
        SceneRenderer    renderer;
        SceneView        view;
        view.resize(k_size, k_size);
        const auto draw = [&]
        {
            extractor.prepare(scene);
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
            Vector<uint8_t> bgra;
            RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, bgra);
            return bgra;
        };
        const auto redrawn = [&]
        {
            const auto& draws = view.state().shadow_draws;
            return std::count_if(draws.begin(), draws.end(), [](const ShadowDraw& d) { return !d.cached; });
        };
        const auto check = [&](const char* change)
        {
            INFO(std::string(change));
            const Vector<uint8_t> carried = draw();
            CHECK(redrawn() > 0);
            CHECK(carried == IgnisTests::render(scene, camera, k_size).bgra);
            // A material still compiling can arrive a frame late.
            draw();
            CHECK(draw() == carried);
            CHECK(redrawn() == 0);
        };

        check("first frame");
        box.get_component<TransformComponent>().position.x += 0.7f;
        check("a caster moves");
        Entity second = IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {-1.5f, 1.0f, 0.0f});
        check("a caster appears");
        second.get_component<MeshRendererComponent>().is_visible = false;
        check("a caster hides");
        second.get_component<MeshRendererComponent>().is_visible = true;
        check("a caster shows");
        scene.destroy_entity(second);
        check("a caster leaves");
        lamp.get_component<TransformComponent>().position.x -= 0.5f;
        check("a light moves");
        auto& material        = box.get_component<MaterialComponent>();
        material.alpha_cutoff = 0.5f;
        check("a material becomes masked");
        material.alpha_cutoff = 1.5f;
        check("its cutoff cuts it away");

        const PrimitiveGeometry sphere = make_primitive(PrimitiveShape::Sphere);
        const uint64_t          key    = box.get_component<MeshRendererComponent>().mesh_id;
        const auto              reload = [&](const PrimitiveGeometry& geometry)
        {
            const MeshSlot slot = StaticGeometryBatcher::get().register_mesh(
                key, geometry.vertices.data(),
                static_cast<uint32_t>(geometry.vertices.size() * sizeof(PrimitiveVertex)), geometry.indices.data(),
                static_cast<uint32_t>(geometry.indices.size()));
            Renderer::get_resource_cache().register_mesh(key,
                                                         RenderMesh::create_batched({}, geometry.bounds_radius, slot));
            StaticGeometryBatcher::get().flush_to_gpu();
        };
        material.alpha_cutoff = 0.5f;
        reload(sphere);
        check("a mesh reloads");
        reload(make_primitive(PrimitiveShape::Cube));
    }

    TEST_CASE("a_penumbra_widens_with_the_distance_to_its_caster")
    {
        constexpr float    k_angle = 8.0f; // wide, so that it spans many pixels
        constexpr uint32_t k_big   = 512;
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            Renderer::set_shading_path(path);
            for (const float height : {1.0f, 2.0f, 3.0f})
            {
                CAPTURE(height);
                Scene scene;
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 20.0f});
                // Its edge is at x = 0; the floor past it is seen beside and beneath it.
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-2.0f, height, 0.0f}, {4.0f, 0.02f, 6.0f});
                Entity sun   = scene.create_entity("sun");
                auto&  light = sun.add_component<DirectionalLightComponent>();
                IgnisTests::aim(sun, {0.0f, -1.0f, 0.0f});
                light.source_angle = k_angle;

                const CameraData camera = IgnisTests::look_from({5.0f, 8.0f, 0.0f});
                const auto       image  = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);
                const auto       lit    = [&](float x)
                {
                    const Math::Vec4f clip = camera.view_projection * Math::Vec4f(x, 0.0f, 0.0f, 1.0f);
                    float             sum  = 0.0f;
                    // Averaged along the edge, which takes the filter's noise out.
                    for (int i = -8; i <= 8; ++i)
                    {
                        sum += image.at(clip.x / clip.w + i * 4.0f / k_big, clip.y / clip.w).x;
                    }
                    return sum / (17.0f * 255.0f);
                };
                float tenth = 0.0f, ninety = 0.0f;
                for (float x = -0.6f; x < 0.6f; x += 0.005f)
                {
                    const float v = lit(x);
                    tenth         = v < 0.1f ? x : tenth;
                    if (v > 0.9f)
                    {
                        ninety = x;
                        break;
                    }
                }
                // A uniform disc's visibility across a straight edge goes from a tenth to nine tenths over 1.37
                // of its radius.
                const float expected = 1.37f * height * Math::tan(0.5f * Math::radians(k_angle));
                CHECK(ninety - tenth == doctest::Approx(expected).epsilon(0.2));
                CHECK(lit(-0.4f) < 0.02f);
                CHECK(lit(0.8f) > 0.98f);
            }
        }
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
    }

    TEST_CASE("the_atlas_view_shows_which_tiles_were_drawn_and_which_reused")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.2f});
        const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});

        SceneExtractor extractor;
        SceneRenderer  renderer;
        SceneView      view;
        extractor.prepare(scene);
        view.resize(k_size, k_size);
        view.debug_mode     = k_atlas_debug_mode;
        const auto outlined = [&](bool orange)
        {
            IgnisTests::Image image;
            image.size = k_size;
            RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
            uint32_t found = 0;
            for (size_t i = 0; i < image.bgra.size(); i += 4)
            {
                const uint8_t g = image.bgra[i + 1], r = image.bgra[i + 2];
                found += orange ? r > 200 && g > 100 : g > 150 && r < 150;
            }
            return found;
        };
        const auto draw = [&]
        {
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
        };
        draw();
        CHECK(view.shadow_tiles().first == 4);
        CHECK(outlined(true) > 20);
        draw();
        CHECK(view.shadow_tiles().second == 4);
        CHECK(outlined(true) == 0);
        CHECK(outlined(false) > 20);

        view.shadow_quality = ShadowQuality::Low;
        draw();
        CHECK(view.shadow_tiles().first == 4); // smaller cascades, drawn afresh
    }

    TEST_CASE("contact_shadows_fill_what_the_maps_miss_beside_a_caster")
    {
        constexpr uint32_t k_big = 512;
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            Renderer::set_shading_path(path);
            for (const uint32_t samples : {1u, 4u})
            {
                CAPTURE(samples);
                Renderer::set_msaa_samples(samples);
                Scene scene;
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 20.0f});
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.15f, 0.0f}, {0.6f, 0.3f, 0.6f});
                Entity sun = scene.create_entity("sun");
                sun.add_component<DirectionalLightComponent>();
                IgnisTests::aim(sun, {1.0f, -1.0f, 0.0f});
                // The maps end before the box, which leaves only what is traced on screen.
                auto& settings    = scene.create_entity("settings").add_component<ShadowSettingsComponent>();
                settings.distance = 5.0f;

                const CameraData camera = IgnisTests::look_from({0.0f, 5.0f, -7.0f});
                const auto       at     = [&](const IgnisTests::Image& image, float x, float z)
                {
                    const Math::Vec4f clip = camera.view_projection * Math::Vec4f(x, 0.0f, z, 1.0f);
                    return image.at(clip.x / clip.w, clip.y / clip.w).x;
                };
                const auto with          = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);
                settings.contact_shadows = false;
                const auto without       = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);

                // Past the box's shaded side, within the trace's reach of it.
                CHECK(at(without, 0.4f, -0.2f) > 250.0f);
                CHECK(at(with, 0.4f, -0.2f) < 60.0f);
                // Open floor, and the floor against the box's lit side, on both sides of its silhouette.
                CHECK(at(with, 1.5f, 0.0f) > 250.0f);
                for (float x = -0.31f; x > -0.4f; x -= 0.01f)
                {
                    CAPTURE(x);
                    CHECK(at(with, x, 0.0f) > 250.0f);
                }
            }
        }
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    TEST_CASE("a_floor_at_a_grazing_sun_does_not_shadow_itself")
    {
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 20.0f});
        Entity sun              = scene.create_entity("sun");
        auto&  light            = sun.add_component<DirectionalLightComponent>();
        light.source_angle      = 8.0f;
        const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
        for (const float degrees : {5.0f, 15.0f, 45.0f})
        {
            CAPTURE(degrees);
            const float r = Math::radians(degrees);
            IgnisTests::aim(sun, {Math::cos(r), -Math::sin(r), 0.0f});
            const auto image = IgnisTests::render(scene, camera, k_size, k_shadow_debug_mode);
            float      worst = 255.0f;
            for (float x = -0.4f; x <= 0.4f; x += 0.02f)
            {
                for (float y = -0.4f; y <= 0.1f; y += 0.02f)
                {
                    worst = Math::min(worst, image.at(x, y).x);
                }
            }
            CHECK(worst > 250.0f);
        }
    }

    TEST_CASE("a_sun_shadow_runs_unbroken_across_the_cascades_and_fades_at_its_end")
    {
        constexpr uint32_t k_big = 512;
        Scene              scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 10.0f}, {20.0f, 0.2f, 60.0f});
        // Covers x < 0 along the whole view, which crosses the first two splits.
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-4.0f, 2.0f, 10.0f}, {8.0f, 0.02f, 60.0f});
        Entity sun   = scene.create_entity("sun");
        auto&  light = sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.0f, -1.0f, 0.0f});
        light.source_angle = 4.0f;

        const CameraData camera = IgnisTests::look_from({1.0f, 3.0f, 0.0f}, {1.0f, 0.0f, 6.0f});
        const auto       lit    = [&](const IgnisTests::Image& image, float x, float z)
        {
            float sum = 0.0f;
            for (int i = -10; i <= 10; ++i)
            {
                const Math::Vec4f clip = camera.view_projection * Math::Vec4f(x, 0.0f, z + i * 0.02f, 1.0f);
                sum += image.at(clip.x / clip.w, clip.y / clip.w).x;
            }
            return sum / (21.0f * 255.0f);
        };

        const auto image = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);
        float      last  = lit(image, 0.0f, 3.0f);
        for (float z = 3.5f; z <= 10.0f; z += 0.5f)
        {
            CAPTURE(z);
            const float middle = lit(image, 0.0f, z);
            CHECK(middle == doctest::Approx(0.5f).epsilon(0.3));
            CHECK(Math::abs(middle - last) < 0.15f);
            last = middle;
        }

        // A millimetre of camera leaves the shadow where it was.
        CameraData nudged = IgnisTests::look_from({1.001f, 3.0f, 0.001f}, {1.001f, 0.0f, 6.001f});
        const auto moved  = IgnisTests::render(scene, nudged, k_big, k_shadow_debug_mode);
        uint32_t   apart  = 0;
        for (size_t i = 0; i < image.bgra.size(); i += 4)
        {
            apart += std::abs(image.bgra[i] - moved.bgra[i]) > 64;
        }
        CHECK(apart < k_big * k_big / 200);

        scene.create_entity("settings").add_component<ShadowSettingsComponent>().distance = 10.0f;
        const auto near_end = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);
        // View depths of about 5, 9.5 and 11.
        CHECK(lit(near_end, -0.4f, 4.1f) < 0.02f);
        CHECK(lit(near_end, -0.4f, 9.1f) > 0.2f);
        CHECK(lit(near_end, -0.4f, 9.1f) < 0.8f);
        CHECK(lit(near_end, -0.4f, 10.8f) > 0.98f);
    }

    TEST_CASE("a_rectangle_light_casts_a_shadow_as_soft_as_its_size")
    {
        constexpr uint32_t k_big         = 512;
        const auto         visibility_at = [](const IgnisTests::Image& image, const CameraData& camera, float x)
        {
            float sum = 0.0f;
            for (int i = -10; i <= 10; ++i)
            {
                const Math::Vec4f clip = camera.view_projection * Math::Vec4f(x, 0.0f, i * 0.01f, 1.0f);
                sum += image.at(clip.x / clip.w, clip.y / clip.w).x;
            }
            return sum / (21.0f * 255.0f);
        };
        const auto add_rect = [](Scene& scene, Math::Vec3f position, Math::Vec3f direction)
        {
            Entity entity = scene.create_entity("rect");
            auto&  at     = entity.add_component<TransformComponent>();
            at.position   = position;
            auto& light   = entity.add_component<RectLightComponent>();
            IgnisTests::aim(entity, direction);
            light.radius = 20.0f;
        };
        const auto floor_of = [](Scene& scene)
        { IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 20.0f}); };

        // A metre square three metres up, and a plate half way that covers x < 0: the share of the square a floor
        // point sees is x + 0.5.
        Scene scene;
        floor_of(scene);
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-2.0f, 1.5f, 0.0f}, {4.0f, 0.02f, 6.0f});
        add_rect(scene, {0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f});
        // Something behind the light, as an emissive panel would be.
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 3.03f, 0.0f}, {2.0f, 0.02f, 2.0f});

        const CameraData camera = IgnisTests::look_from({4.0f, 6.0f, 0.0f});
        const auto       image  = IgnisTests::render(scene, camera, k_big, k_shadow_debug_mode);
        for (const float x : {-0.25f, 0.0f, 0.25f})
        {
            CAPTURE(x);
            CHECK(visibility_at(image, camera, x) == doctest::Approx(x + 0.5f).epsilon(0.3));
        }
        CHECK(visibility_at(image, camera, -0.75f) < 0.05f);
        CHECK(visibility_at(image, camera, 0.8f) > 0.97f);
        CHECK(visibility_at(image, camera, 2.4f) > 0.97f);

        // A panel on a wall lights the floor beside it, and something standing there shades it.
        Scene wall;
        floor_of(wall);
        add_rect(wall, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
        const CameraData above = IgnisTests::look_from({1.0f, 5.0f, -1.0f}, {1.0f, 0.0f, 0.0f});
        const auto       open  = IgnisTests::render(wall, above, k_big, k_shadow_debug_mode);
        CHECK(visibility_at(open, above, 0.2f) > 0.97f);
        CHECK(visibility_at(open, above, 1.3f) > 0.97f);
        IgnisTests::add_shape(wall, PrimitiveShape::Cube, {0.6f, 0.3f, 0.0f}, {0.1f, 0.6f, 3.0f});
        const auto shaded = IgnisTests::render(wall, above, k_big, k_shadow_debug_mode);
        CHECK(visibility_at(shaded, above, 0.2f) > 0.9f);
        CHECK(visibility_at(shaded, above, 1.1f) < 0.4f);
    }
}
