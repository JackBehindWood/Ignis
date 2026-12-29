#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Shadows/Shadows.h"
#include "Ignis/Rendering/Pipeline/ViewState.h"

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
        // In importance order: five points take 30 of the 32 tiles.
        Vector<GPULightData> lights(5, wanting(LightType::Point));
        lights.push_back(wanting(LightType::Point));
        for (int i = 0; i < 3; ++i)
        {
            lights.push_back(wanting(LightType::Spot));
        }

        GPUFrameData frame{};
        build_shadow_views(IgnisTests::look_from({0.0f, 0.0f, -5.0f}), 60.0f, frame, lights);

        CHECK(lights[4].shadow_index >= 0);
        CHECK(lights[5].shadow_index == -1); // six tiles do not fit
        CHECK(lights[6].shadow_index >= 0);  // one does
        CHECK(lights[7].shadow_index >= 0);
        CHECK(lights[8].shadow_index == -1);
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
}
