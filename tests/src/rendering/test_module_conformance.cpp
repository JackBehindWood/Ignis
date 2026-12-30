#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"

using namespace Ignis;

// Holds for whatever is registered, so that a new module is covered by registering it.
namespace
{

constexpr uint32_t k_size = 96;

// Something for every module to do.
void add_everything(Scene& scene)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 20.0f});
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.4f, 0.0f}, {0.6f, 0.6f, 0.6f});
    IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {1.0f, 0.5f, 0.3f});
    Entity sun = scene.create_entity("sun");
    sun.add_component<DirectionalLightComponent>();
    IgnisTests::aim(sun, {0.4f, -0.8f, 0.3f});
    scene.create_entity("sky").add_component<SkyComponent>();
    Entity fog = scene.create_entity("fog");
    fog.add_component<TransformComponent>();
    fog.add_component<FogComponent>().density = 0.05f;
    scene.create_entity("occlusion").add_component<AmbientOcclusionComponent>();
    scene.create_entity("vignette").add_component<VignetteComponent>().strength = 0.5f;
}

CameraData camera()
{
    return IgnisTests::look_from({0.0f, 2.0f, -4.0f});
}

Vector<uint8_t> output_of(const SceneView& view)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, bytes);
    return bytes;
}

// The views share one graph each frame. Twice at least, as the atmosphere builds its sky light in the first frame.
void draw(Scene& scene, std::initializer_list<SceneView*> views)
{
    static SceneExtractor extractor;
    SceneRenderer         renderer;
    extractor.prepare(scene);
    for (uint32_t frame = 0; frame < 2; ++frame)
    {
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        for (SceneView* view : views)
        {
            renderer.render_post(*view, renderer.render_scene(*view, extractor.extract(scene, camera()), builder),
                                 builder);
        }
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }
}

Vector<uint8_t> picture(Scene& scene, uint32_t size = k_size)
{
    SceneView view;
    view.resize(size, size);
    draw(scene, {&view});
    return output_of(view);
}

// The share of channels more than 2/255 apart.
float apart(const Vector<uint8_t>& a, const Vector<uint8_t>& b)
{
    REQUIRE(a.size() == b.size());
    size_t count = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        count += std::abs(int(a[i]) - int(b[i])) > 2 ? 1 : 0;
    }
    return float(count) / float(a.size());
}

void check_paths_agree(Scene& scene)
{
    const uint32_t samples = Renderer::get_config().msaa_samples;
    Renderer::set_msaa_samples(1);
    const Vector<uint8_t> forward = picture(scene);
    Renderer::set_shading_path(ShadingPath::Deferred);
    const Vector<uint8_t> deferred = picture(scene);
    Renderer::set_shading_path(ShadingPath::ForwardPlus);
    Renderer::set_msaa_samples(samples);
    CHECK(apart(forward, deferred) <= 0.005f);
}

// Modules as a plugin would register them.
struct HazeRole
{
};

struct Haze final : RenderModule
{
    static constexpr StringView k_name = "haze";
    using Provides                     = TypeList<HazeRole>;

    static inline uint32_t s_records = 0;
    void                   record(RecordPoint, RecordContext&) override
    {
        ++s_records;
    }
};

Path flat_air_shaders()
{
    return Filesystem::temp_directory_path() / "ignis_flat_air";
}

// Air that lets half of everything through and adds nothing.
struct FlatAir final : RenderModule
{
    static constexpr StringView k_name = "flat_air";
    using Provides                     = TypeList<MediaRole>;

    Path shader_dir() const override
    {
        return flat_air_shaders();
    }
};

constexpr const char* k_flat_media = R"(
float3 media_transmittance(float3 world_pos)
{
    return float3(0.5, 0.5, 0.5);
}
Media media_to(float3 world_pos)
{
    Media media;
    media.transmittance = float3(0.5, 0.5, 0.5);
    media.inscatter     = float3(0.0, 0.0, 0.0);
    return media;
}
float3 remove_media(float3 colour, float3 world_pos)
{
    return colour * 2.0;
}
float3 fog_over_sky_light(float3 radiance, float3 world_pos, float3 dir)
{
    return radiance;
}
float3 fog_glow(float3 world_pos)
{
    return float3(0.0, 0.0, 0.0);
}
)";

} // namespace

TEST_SUITE("ModuleConformance")
{
    TEST_CASE("a_module_off_and_on_again_leaves_the_picture_as_it_was")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_everything(scene);
        const Vector<uint8_t> first = picture(scene);
        for (const RenderModuleId id : Renderer::get_modules().order())
        {
            CAPTURE(Renderer::get_modules().name(id));
            Renderer::set_module_enabled(id, false);
            const Vector<uint8_t> off = picture(scene);
            CHECK(picture(scene) == off);
            Renderer::set_module_enabled(id, true);
            CHECK(picture(scene) == first);
        }
    }

    TEST_CASE("both_paths_agree_with_any_one_module_off_and_with_all_off")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_everything(scene);
        check_paths_agree(scene);

        const ModuleRegistry& modules = Renderer::get_modules();
        Vector<String>        all;
        for (const RenderModuleId id : modules.order())
        {
            CAPTURE(modules.name(id));
            all.push_back(modules.name(id));
            Renderer::set_module_enabled(id, false);
            check_paths_agree(scene);
            Renderer::set_module_enabled(id, true);
        }
        Renderer::set_disabled_modules(all);
        check_paths_agree(scene);
        Renderer::set_disabled_modules({});
    }

    TEST_CASE("a_registered_module_records_and_leaves_no_trace_once_removed")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_everything(scene);
        const Vector<uint8_t> first = picture(scene);

        const RenderModuleId haze = Renderer::add_module<Haze>();
        CHECK(picture(scene) == first);
        CHECK(Haze::s_records > 0);

        Renderer::remove_module(haze);
        Haze::s_records = 0;
        CHECK(picture(scene) == first);
        CHECK(Haze::s_records == 0);
    }

    TEST_CASE("another_module_can_answer_for_the_air")
    {
        IgnisTests::init_renderer();
        Filesystem::create_directories(flat_air_shaders());
        std::ofstream(flat_air_shaders() / "Media.hlsl") << k_flat_media;
        Scene scene;
        add_everything(scene);
        const Vector<uint8_t> first = picture(scene);

        const RenderModuleId atmosphere = Renderer::get_modules().find<AtmosphereModule>();
        Renderer::set_module_enabled(atmosphere, false);
        const Vector<uint8_t> clear = picture(scene);
        const RenderModuleId  flat  = Renderer::add_module<FlatAir>();
        CHECK(apart(picture(scene), clear) > 0.05f);
        check_paths_agree(scene);

        Renderer::remove_module(flat);
        CHECK(picture(scene) == clear);
        Renderer::set_module_enabled(atmosphere, true);
        CHECK(picture(scene) == first);
    }

    TEST_CASE("views_sharing_a_graph_draw_as_they_do_alone")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_everything(scene);
        const Vector<uint8_t> large = picture(scene, k_size);
        const Vector<uint8_t> small = picture(scene, k_size / 2);

        SceneView first;
        SceneView second;
        first.resize(k_size, k_size);
        second.resize(k_size / 2, k_size / 2);
        draw(scene, {&first, &second});
        CHECK(output_of(first) == large);
        CHECK(output_of(second) == small);
    }

    TEST_CASE("a_resized_view_draws_as_a_new_one_of_that_size")
    {
        IgnisTests::init_renderer();
        Scene scene;
        add_everything(scene);
        const Vector<uint8_t> fresh = picture(scene, k_size);

        SceneView view;
        view.resize(k_size / 2, k_size / 2);
        draw(scene, {&view});
        view.resize(k_size, k_size);
        draw(scene, {&view});
        CHECK(apart(output_of(view), fresh) <= 0.005f);
    }
}
