#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"
#include "Ignis/Rendering/Modules/Post/PostModule.h"
#include "Ignis/Rendering/Modules/Resolve/ResolveModule.h"
#include "Ignis/Rendering/Modules/Shadow/ShadowModule.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

constexpr const char* k_slot_user = R"(
#include "slots/Test.hlsl"
RWStructuredBuffer<float> g_out : register(u0);
[numthreads(1, 1, 1)] void CSMain() { g_out[0] = slot_value(); }
)";

SharedPtr<RenderShader> compile_with_slot(const Path& file)
{
    ShaderCompilerOptions opts;
    opts.stages[0] = {GRIShaderStage::Compute};
    opts.count     = 1;
    opts.defines   = {{"include:slots/Test.hlsl", file.string()}};
    return ShaderCache::get().get_or_compile(k_slot_user, "_slot", GRIShaderStage::Compute, opts);
}

Path write_slot(const char* name, const char* body)
{
    const Path file = Filesystem::temp_directory_path() / "ignis_slot_test" / name;
    Filesystem::create_directories(file.parent_path());
    std::ofstream(file) << body;
    return file;
}

// Modules as a plugin would write them.
struct Lights final : RenderModule
{
    static constexpr StringView k_name = "lights";
    using Provides                     = TypeList<ShadowRole>;
};
struct OtherLights final : RenderModule
{
    static constexpr StringView k_name = "other_lights";
    using Provides                     = TypeList<ShadowRole>;
};
struct Air final : RenderModule
{
    static constexpr StringView k_name = "air";
    using Provides                     = TypeList<MediaRole>;
    using After                        = TypeList<ShadowRole>;
};
struct CloudRole
{
    static constexpr RoleShader k_shader{"Cloud.hlsl", 2, 1};
};
struct Clouds final : RenderModule
{
    static constexpr StringView k_name = "clouds";
    using Provides                     = TypeList<CloudRole>;
};

String value_of(const Vector<Pair<String, String>>& defines, const String& name)
{
    for (const auto& [key, value] : defines)
    {
        if (key == name)
        {
            return value;
        }
    }
    return {};
}

} // namespace

TEST_SUITE("Modules")
{
    TEST_CASE("an_included_slot_is_whatever_the_composition_says")
    {
        IgnisTests::init_renderer();
        const Path stand_in = write_slot("StandIn.hlsl", "float slot_value() { return 0.0; }\n");
        const Path provider = write_slot(
            "Provider.hlsl",
            "Texture2D<float> g_slot : register(t32);\nfloat slot_value() { return g_slot.Load(int3(0, 0, 0)); }\n");

        const SharedPtr<RenderShader> plain    = compile_with_slot(stand_in);
        const SharedPtr<RenderShader> provided = compile_with_slot(provider);
        REQUIRE(plain);
        REQUIRE(provided);
        CHECK(provided->get_reflection().separate_images.size() == plain->get_reflection().separate_images.size() + 1);
    }

    TEST_CASE("modules_record_after_what_they_follow_and_otherwise_by_name")
    {
        ModuleRegistry       registry;
        const RenderModuleId air    = registry.add<Air>();
        const RenderModuleId other  = registry.add<OtherLights>();
        const RenderModuleId clouds = registry.add<Clouds>();
        const RenderModuleId lights = registry.add<Lights>();
        CHECK(registry.order() == Vector<RenderModuleId>{clouds, lights, other, air});
        CHECK(registry.find<Lights>() == lights);
    }

    TEST_CASE("one_enabled_module_answers_for_a_role")
    {
        ModuleRegistry     registry;
        const RenderRoleId shadow = registry.role<ShadowRole>();
        CHECK_FALSE(registry.provider(shadow).is_valid());

        const RenderModuleId other  = registry.add<OtherLights>();
        const RenderModuleId lights = registry.add<Lights>();
        CHECK(registry.provider(shadow) == lights);
        registry.select(other);
        CHECK(registry.provider(shadow) == other);
        registry.set_enabled(other, false);
        CHECK(registry.provider(shadow) == lights);
        registry.remove(lights);
        CHECK_FALSE(registry.provider(shadow).is_valid());
        CHECK_FALSE(registry.find<Lights>().is_valid());
    }

    TEST_CASE("a_slot_is_answered_by_the_provider_and_by_the_stand_in_without_one")
    {
        ModuleRegistry       registry;
        const RenderModuleId air  = registry.add<Air>();
        const auto           with = registry.composition("shaders");
        CHECK(value_of(with, "include:slots/Media.hlsl") == "shaders/modules/air/Media.hlsl");
        CHECK(value_of(with, "include:slots/Shadow.hlsl") == "shaders/slots/Shadow.hlsl");

        registry.set_enabled(air, false);
        CHECK(value_of(registry.composition("shaders"), "include:slots/Media.hlsl") == "shaders/slots/Media.hlsl");
    }

    TEST_CASE("registers_are_handed_out_in_role_name_order_without_overlap")
    {
        ModuleRegistry first;
        first.add<Air>();
        first.add<Clouds>();
        ModuleRegistry second;
        second.add<Clouds>();
        second.add<Air>();

        const auto defines = first.composition("shaders");
        CHECK(value_of(defines, "IG_CLOUD_T0") == "t32");
        CHECK(value_of(defines, "IG_MEDIA_T0") == "t34");
        CHECK(value_of(defines, "IG_SHADOW_T0") == "t42");
        CHECK(value_of(defines, "IG_CLOUD_SPACE0") == "space4");
        CHECK(value_of(defines, "IG_MEDIA_SPACE0") == "space5");
        CHECK(value_of(defines, "IG_SHADOW_SPACE0") == "space7");
        CHECK(second.composition("shaders") == defines);
    }

    TEST_CASE("without_the_shadow_module_shadows_are_hard_and_come_back_with_it")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 2.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.2f});
        const CameraData camera = IgnisTests::look_from({0.0f, 3.0f, -4.0f});

        const RenderModuleId shadow = Renderer::get_modules().find<ShadowModule>();
        REQUIRE(shadow.is_valid());
        const IgnisTests::Image soft = IgnisTests::render(scene, camera, 128);
        Renderer::set_module_enabled(shadow, false);
        const IgnisTests::Image basic = IgnisTests::render(scene, camera, 128);
        Renderer::set_module_enabled(shadow, true);
        const IgnisTests::Image again = IgnisTests::render(scene, camera, 128);

        CHECK(soft.bgra != basic.bgra);
        CHECK(soft.bgra == again.bgra);
    }

    TEST_CASE("contact_shadows_belong_to_the_shadow_module")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.3f, 0.0f}, {0.6f, 0.6f, 0.6f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.5f, -0.6f, 0.4f});
        auto& settings          = scene.create_entity("settings").add_component<ShadowSettingsComponent>();
        settings.contact_length = 1.0f;
        const CameraData camera = IgnisTests::look_from({0.0f, 2.0f, -3.0f});

        const auto with_and_without_contact = [&]
        {
            settings.contact_shadows      = true;
            const IgnisTests::Image with  = IgnisTests::render(scene, camera, 128);
            settings.contact_shadows      = false;
            const IgnisTests::Image plain = IgnisTests::render(scene, camera, 128);
            return with.bgra != plain.bgra;
        };

        const RenderModuleId shadow = Renderer::get_modules().find<ShadowModule>();
        CHECK(with_and_without_contact());
        Renderer::set_module_enabled(shadow, false);
        CHECK_FALSE(with_and_without_contact());
        Renderer::set_module_enabled(shadow, true);
    }

    TEST_CASE("without_the_bounce_module_screen_effects_change_nothing")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.3f, 0.0f}, {0.6f, 0.6f, 0.6f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        const CameraData        camera = IgnisTests::look_from({0.0f, 2.0f, -3.0f});
        const IgnisTests::Image plain  = IgnisTests::render(scene, camera, 128);
        // No sky lights this scene, so the occlusion has to show on the sun.
        scene.create_entity("occlusion").add_component<AmbientOcclusionComponent>().direct_light = 1.0f;

        const RenderModuleId bounce = Renderer::get_modules().find<BounceModule>();
        CHECK(IgnisTests::render(scene, camera, 128).bgra != plain.bgra);
        Renderer::set_module_enabled(bounce, false);
        CHECK(IgnisTests::render(scene, camera, 128).bgra == plain.bgra);
        Renderer::set_module_enabled(bounce, true);
    }

    TEST_CASE("without_the_atmosphere_module_surfaces_are_seen_through_clear_air")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {40.0f, 0.2f, 40.0f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        // Only the floor is in view.
        const CameraData        camera = IgnisTests::look_from({0.0f, 8.0f, -1.0f});
        const IgnisTests::Image clear  = IgnisTests::render(scene, camera, 128);
        Entity                  fog    = scene.create_entity("fog");
        fog.add_component<TransformComponent>();
        fog.add_component<FogComponent>().density = 0.2f;

        const RenderModuleId sky = Renderer::get_modules().find<AtmosphereModule>();
        CHECK(IgnisTests::render(scene, camera, 128).bgra != clear.bgra);
        Renderer::set_module_enabled(sky, false);
        CHECK(IgnisTests::render(scene, camera, 128).bgra == clear.bgra);
        Renderer::set_module_enabled(sky, true);
    }

    TEST_CASE("without_the_atmosphere_module_there_is_no_atmosphere")
    {
        IgnisTests::init_renderer();
        Scene scene;
        scene.create_entity("sky").add_component<SkyComponent>();
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        // Nothing but sky is in view.
        const CameraData camera = IgnisTests::look_from({0.0f, 1.0f, -3.0f}, {0.0f, 4.0f, 0.0f});
        CHECK(IgnisTests::render(scene, camera, 128).at(0.0f, 0.0f).z > 20.0f);

        const RenderModuleId sky = Renderer::get_modules().find<AtmosphereModule>();
        Renderer::set_module_enabled(sky, false);
        CHECK(IgnisTests::render(scene, camera, 128).at(0.0f, 0.0f).z < 5.0f);
        Renderer::set_module_enabled(sky, true);
    }

    TEST_CASE("without_the_post_module_the_picture_is_only_tonemapped")
    {
        IgnisTests::init_renderer();
        Scene scene;
        // The floor fills the view, so that the corners have something to darken.
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {40.0f, 0.2f, 40.0f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        const CameraData        camera = IgnisTests::look_from({0.0f, 8.0f, -1.0f});
        const IgnisTests::Image plain  = IgnisTests::render(scene, camera, 128);
        scene.create_entity("vignette").add_component<VignetteComponent>().strength = 1.0f;

        const RenderModuleId post = Renderer::get_modules().find<PostModule>();
        CHECK(IgnisTests::render(scene, camera, 128).bgra != plain.bgra);
        Renderer::set_module_enabled(post, false);
        CHECK(IgnisTests::render(scene, camera, 128).bgra == plain.bgra);
        Renderer::set_module_enabled(post, true);
    }

    TEST_CASE("without_the_resolve_module_the_scene_has_one_sample")
    {
        IgnisTests::init_renderer();
        const uint32_t       samples = Renderer::get_scene_samples();
        const RenderModuleId resolve = Renderer::get_modules().find<ResolveModule>();
        REQUIRE(samples > 1);
        Renderer::set_module_enabled(resolve, false);
        CHECK(Renderer::get_scene_samples() == 1);
        Renderer::set_module_enabled(resolve, true);
        CHECK(Renderer::get_scene_samples() == samples);
    }

    TEST_CASE("smaa_softens_edges_and_leaves_flat_areas_alone")
    {
        IgnisTests::init_renderer();
        Scene scene;
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {}, {1.0f, 1.0f, 1.0f});
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        const CameraData camera = IgnisTests::look_from({1.5f, 2.0f, -3.0f});

        const uint32_t samples = Renderer::get_config().msaa_samples;
        Renderer::set_msaa_samples(1);
        SceneExtractor extractor;
        SceneRenderer  renderer;
        SceneView      view;
        extractor.prepare(scene);
        view.resize(128, 128);
        const auto draw = [&](bool smaa)
        {
            view.smaa = smaa;
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
            IgnisTests::Image image;
            image.size = 128;
            RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
            return image;
        };
        const IgnisTests::Image hard = draw(false);
        const IgnisTests::Image soft = draw(true);
        Renderer::set_msaa_samples(samples);

        size_t changed = 0;
        for (size_t i = 0; i < hard.bgra.size(); ++i)
        {
            changed += std::abs(int(hard.bgra[i]) - int(soft.bgra[i])) > 2 ? 1 : 0;
        }
        CHECK(changed > 50);
        CHECK(changed < hard.bgra.size() / 20);
        // The empty corner has no edge.
        CHECK(std::abs(soft.at(-0.9f, 0.9f).x - hard.at(-0.9f, 0.9f).x) <= 1.0f);
    }

    TEST_CASE("modules_are_turned_off_by_name_and_back_on")
    {
        IgnisTests::init_gpu();
        const ModuleRegistry& modules = Renderer::get_modules();
        const RenderModuleId  air     = modules.find<AtmosphereModule>();

        Renderer::set_disabled_modules({"atmosphere", "a_plugin_not_loaded"});
        CHECK_FALSE(modules.is_enabled(air));
        CHECK(modules.is_enabled(modules.find<ShadowModule>()));
        CHECK(modules.debug_view(k_fog_debug_mode) == nullptr);
        CHECK(modules.debug_view_owner(k_fog_debug_mode) == air);

        Renderer::set_disabled_modules({});
        CHECK(modules.is_enabled(air));
        REQUIRE(modules.debug_view(k_fog_debug_mode));
        CHECK(modules.debug_view(k_fog_debug_mode)->in_scene);
    }
}
