#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Assets/IBLBaker.h"
#include "Editing/Screenshot.h"
#include <Ignis/Scene/SceneCapture.h>
#include <Ignis/Scene/VolumeBaker.h>
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"

#include <cstdlib>

using namespace Ignis;

// Pictures of TestProject's labs, to judge a feature by eye without the editor. Set IG_SHOT_DIR to write them, and
// IG_SHOT_SCENE=atmosphere_lab for the air and fog.
namespace
{

// The primitives under the ids the editor gives them (EditorPrimitives::prim_mesh_key).
void register_editor_primitives()
{
    RenderResourceCache& cache = Renderer::get_resource_cache();
    for (uint32_t index = 0; index <= static_cast<uint32_t>(PrimitiveShape::Pyramid); ++index)
    {
        const uint64_t key = 0xED17'0000'0000'0001ULL + index;
        if (cache.find_mesh(key))
        {
            continue;
        }
        const PrimitiveGeometry geometry = make_primitive(static_cast<PrimitiveShape>(index));
        const MeshSlot          slot     = StaticGeometryBatcher::get().register_mesh(
            key, geometry.vertices.data(), static_cast<uint32_t>(geometry.vertices.size() * sizeof(PrimitiveVertex)),
            geometry.indices.data(), static_cast<uint32_t>(geometry.indices.size()));
        cache.register_mesh(key, RenderMesh::create_batched({}, geometry.bounds_radius, slot));
    }
    StaticGeometryBatcher::get().flush_to_gpu();
}

struct Shot
{
    const char* name;
    Math::Vec3f eye;
    Math::Vec3f target;
};

constexpr uint32_t k_width  = 1280;
constexpr uint32_t k_height = 720;
constexpr int      k_frames = 48;

} // namespace

TEST_SUITE("LabShot")
{
    TEST_CASE("pictures_of_the_lighting_lab")
    {
        const char* out = std::getenv("IG_SHOT_DIR");
        if (!out)
        {
            return;
        }
        IgnisTests::init_renderer();
        Reflect::register_all_scene_components();
        register_editor_primitives();

        const char* named = std::getenv("IG_SHOT_SCENE");
        const bool  foggy = named && String(named) == "atmosphere_lab";
        const Path file = Path(IG_ENGINE_SHADERS_DIR) / ".." / ".." / "editor" / "projects" / "TestProject" / "assets" /
                          "scenes" / (foggy ? "atmosphere_lab.igscene" : "lighting_lab.igscene");
        Scene      scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, file));
        // The lab's own HDRI, baked as the editor bakes it.
        IBLBaker baker;
        baker.init(Path(IG_ENGINE_SHADERS_DIR));
        const IBLBakeResult baked =
            baker.bake_environment(file.parent_path().parent_path() / "environments" / "test_sunset.hdr");
        REQUIRE(baked.env_cube);
        const auto wrap = [](const GRITexture2DPtr& texture, uint32_t size)
        { return create_shared<RenderTexture2D>(texture, size, size, GRIPixelFormat::RGBA16Float); };
        GlobalEngineCache& cache = Renderer::get_global_cache();
        cache.set_brdf_lut(create_shared<RenderTexture2D>(baker.bake_brdf_lut(), 512, 512, GRIPixelFormat::RG16Float));
        cache.set_scene_environment({wrap(baked.env_cube, k_environment_size),
                                     wrap(baked.irradiance_cube, k_irradiance_size),
                                     wrap(baked.prefilter_cube, k_prefilter_size)});

        if (std::getenv("IG_SHOT_PLAIN"))
        {
            scene.registry()
                .clear<AmbientOcclusionComponent, ScreenSpaceGIComponent, ScreenSpaceReflectionsComponent>();
        }

        VolumeBaker  volumes;
        SceneCapture probes;
        if (std::getenv("IG_SHOT_BAKE"))
        {
            volumes.bake(scene);
            probes.bake(scene);
        }

        const Vector<Shot> of_the_fog    = {{"low_sun", {0.0f, 2.5f, -12.0f}, {0.0f, 1.5f, 10.0f}}};
        const Vector<Shot> of_the_lights = {
            {"wide", {0.0f, 5.5f, -12.0f}, {0.0f, 0.3f, 0.0f}},
            {"box", {10.8f, 2.2f, -6.0f}, {10.8f, 0.7f, -2.2f}},
            {"floor", {-7.9f, 2.8f, -2.2f}, {-7.9f, 0.2f, 4.0f}},
            {"dark", {-10.3f, 1.5f, -5.6f}, {-11.0f, 1.2f, -2.0f}},
        };
        for (const Shot& shot : foggy ? of_the_fog : of_the_lights)
        {
            const CameraData camera = CameraData::from_matrices(
                Math::look_at(shot.eye, shot.target, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                Math::perspective_reversed(0.9f, float(k_width) / float(k_height), 0.1f, 200.0f), shot.eye);
            SceneExtractor extractor;
            SceneRenderer  renderer;
            SceneView      view;
            view.resize(k_width, k_height);
            view.temporal_aa = true;
            if (const char* mode = std::getenv("IG_SHOT_VIEW"))
            {
                view.debug_mode = static_cast<uint32_t>(std::atoi(mode));
            }
            for (int frame = 0; frame < k_frames; ++frame)
            {
                extractor.prepare(scene);
                Renderer::begin_frame(nullptr);
                RGBuilder builder;
                renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder),
                                     builder);
                builder.execute(RenderSystem::get_command_list());
                Renderer::end_frame();
            }
            Vector<uint8_t> bgra;
            RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, bgra);
            CHECK(write_png_bgra(Path(out) / (String(shot.name) + ".png"), bgra, k_width, k_height));
        }
        cache.set_scene_environment({});
        cache.set_brdf_lut({});
    }
}
