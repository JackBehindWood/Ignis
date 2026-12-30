#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Math/Projection.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace Ignis;
using namespace IgnisTests::Golden;

// Forward+ and deferred render the same scenes and must agree. A new lighting feature adds a row here.
namespace
{

struct Frame
{
    IgnisTests::Image image;
    Vector<float>     hdr; // linear scene colour, rgba
};

float half_to_float(uint16_t half)
{
    __fp16 value;
    std::memcpy(&value, &half, sizeof(value));
    return value;
}

Frame render_path(Scene& scene, const CameraData& camera, ShadingPath path, uint32_t debug_mode, bool clustered,
                  uint32_t frames = 2)
{
    IgnisTests::init_renderer();
    Renderer::set_msaa_samples(1);
    Renderer::set_shading_path(path);

    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(k_size, k_size);
    view.debug_mode       = debug_mode;
    view.clustered_lights = clustered;

    Frame frame;
    // Twice at least, as the atmosphere builds its sky light in the first frame.
    for (uint32_t i = 0; i < frames; ++i)
    {
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();
    }
    frame.image.size = k_size;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, frame.image.bgra);

    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.state().color_rt.get(), 0, 0, bytes);
    Vector<uint16_t> halves(bytes.size() / sizeof(uint16_t));
    std::memcpy(halves.data(), bytes.data(), bytes.size());
    for (const uint16_t half : halves)
    {
        frame.hdr.push_back(half_to_float(half));
    }

    Renderer::set_shading_path(ShadingPath::ForwardPlus);
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    return frame;
}

struct Difference
{
    float share     = 0.0f; // of pixels more than 2/255 apart in any channel
    float mean      = 0.0f; // absolute difference, in 255ths
    float hdr_share = 0.0f; // of pixels more than 2% apart in linear colour
    int   worst     = 0;
};

Difference compare(const Frame& a, const Frame& b)
{
    Difference     out;
    const uint32_t pixels = k_size * k_size;
    for (uint32_t i = 0; i < pixels; ++i)
    {
        bool apart     = false;
        bool hdr_apart = false;
        for (uint32_t c = 0; c < 3; ++c)
        {
            const int delta = std::abs(int(a.image.bgra[i * 4 + c]) - int(b.image.bgra[i * 4 + c]));
            out.mean += float(delta);
            out.worst = std::max(out.worst, delta);
            apart |= delta > 2;
            if (!a.hdr.empty() && !b.hdr.empty())
            {
                const float x = a.hdr[i * 4 + c];
                const float y = b.hdr[i * 4 + c];
                hdr_apart |= std::abs(x - y) > 0.02f * std::max(std::abs(x), 0.01f);
            }
        }
        out.share += apart ? 1.0f : 0.0f;
        out.hdr_share += hdr_apart ? 1.0f : 0.0f;
    }
    out.share /= float(pixels);
    out.hdr_share /= float(pixels);
    out.mean /= float(pixels * 3);
    return out;
}

// Both frames and four times their difference, to look at when a comparison fails.
void write_failure(const String& name, const Frame& forward, const Frame& deferred)
{
    const Path dir = Filesystem::temp_directory_path() / "ignis_deferred_failures";
    Filesystem::create_directories(dir);
    const auto write = [&](const char* kind, const Vector<uint8_t>& bgra)
    {
        Vector<uint8_t> tga = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, k_size, 0, k_size, 0, 32, 0x28};
        tga.insert(tga.end(), bgra.begin(), bgra.end());
        BinaryWriter(dir / (name + "_" + kind + ".tga")).write_bytes(tga.data(), tga.size());
    };
    Vector<uint8_t> difference(forward.image.bgra.size(), 255);
    for (size_t i = 0; i < difference.size(); ++i)
    {
        if (i % 4 != 3)
        {
            const int delta = std::abs(int(forward.image.bgra[i]) - int(deferred.image.bgra[i]));
            difference[i]   = uint8_t(std::min(delta * 4, 255));
        }
    }
    write("forward", forward.image.bgra);
    write("deferred", deferred.image.bgra);
    write("difference", difference);
    MESSAGE("frames written to " << dir.string());
}

struct Case
{
    String     name;
    Scene*     scene      = nullptr;
    CameraData camera     = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});
    uint32_t   debug_mode = 0;
    uint32_t   frames     = 2;
};

void check_parity(const Case& row)
{
    CAPTURE(row.name);
    const Frame forward =
        render_path(*row.scene, row.camera, ShadingPath::ForwardPlus, row.debug_mode, true, row.frames);
    const Frame deferred = render_path(*row.scene, row.camera, ShadingPath::Deferred, row.debug_mode, true, row.frames);

    Difference d = compare(forward, deferred);
    // The debug views leave display colours in scene colour, so only a lit frame has linear colour to compare.
    if (row.debug_mode != 0)
    {
        d.hdr_share = 0.0f;
    }
    MESSAGE(row.name << ": " << d.share * 100.0f << "% apart, mean " << d.mean << ", worst " << d.worst << ", linear "
                     << d.hdr_share * 100.0f << "% apart");
    if (d.share > 0.005f || d.mean >= 0.5f || d.hdr_share > 0.005f)
    {
        write_failure(row.name, forward, deferred);
    }
    CHECK(d.share <= 0.005f);
    CHECK(d.mean < 0.5f);
    CHECK(d.hdr_share <= 0.005f);
}

// The golden scene's ground, sun and sky light.
void add_stage(Scene& scene, SkyType sky = SkyType::HDRI)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f})
        .get_component<MaterialComponent>()
        .albedo_colour                                            = {0.35f, 0.35f, 0.35f, 1.0f};
    scene.create_entity("sky").add_component<SkyComponent>().type = sky;
    scene.create_entity("post").add_component<ExposureComponent>().ev100 =
        Photometry::ev100_from_legacy_exposure(-1.5f);
    Entity lamp                                               = scene.create_entity("sun");
    lamp.add_component<DirectionalLightComponent>().intensity = Photometry::legacy_lux(1.5f);
    IgnisTests::aim(lamp, {-0.3f, -0.8f, 0.5f});
}

MaterialComponent& add_ball(Scene& scene, Math::Vec3f position, float size = 1.0f)
{
    return IgnisTests::add_shape(scene, PrimitiveShape::Sphere, position, {size, size, size})
        .get_component<MaterialComponent>();
}

void add_point(Scene& scene, Math::Vec3f position, float intensity)
{
    Entity entity                                         = scene.create_entity("point");
    entity.add_component<TransformComponent>().position   = position;
    entity.add_component<PointLightComponent>().intensity = Photometry::legacy_point_lumens(intensity);
}

void add_roughness_sweep(Scene& scene)
{
    for (int i = 0; i < 5; ++i)
    {
        for (int metal = 0; metal < 2; ++metal)
        {
            auto& material            = add_ball(scene, {-2.0f + float(i), 0.5f + float(metal), float(metal)}, 0.9f);
            material.roughness_factor = 0.05f + 0.23f * float(i);
            material.metallic_factor  = float(metal);
            material.albedo_colour    = {0.8f, 0.6f, 0.4f, 1.0f};
        }
    }
    add_point(scene, {0.0f, 2.5f, -2.0f}, 8.0f);
}

// Nearly mirrors on tilted surfaces under small lights: what stored normals lose shows here first.
void add_mirrors(Scene& scene)
{
    Entity plate = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-1.2f, 0.8f, 0.0f}, {2.0f, 0.1f, 2.0f});
    plate.get_component<TransformComponent>().rotation = Math::light_rotation({0.2f, -0.8f, 0.55f});
    for (MaterialComponent* material :
         {&plate.get_component<MaterialComponent>(), &add_ball(scene, {1.2f, 0.9f, 0.0f}, 1.6f)})
    {
        material->roughness_factor = 0.05f;
        material->metallic_factor  = 1.0f;
    }
    add_point(scene, {-1.0f, 2.5f, -1.0f}, 3.0f);
    add_point(scene, {1.5f, 2.5f, -1.5f}, 3.0f);
}

void add_area_light(Scene& scene)
{
    add_ball(scene, {0.0f, 0.6f, 0.0f}, 1.2f).roughness_factor = 0.3f;
    Entity entity                                              = scene.create_entity("panel");
    auto&  transform                                           = entity.add_component<TransformComponent>();
    transform.position                                         = {0.0f, 2.5f, 1.0f};
    transform.scale                                            = {2.5f, 1.0f, 1.0f};
    entity.add_component<RectLightComponent>().intensity       = Photometry::legacy_rect_lumens(8.0f);
}

void add_emissive(Scene& scene)
{
    auto& material           = add_ball(scene, {0.0f, 0.6f, 0.0f}, 1.2f);
    material.emissive_colour = {4.0f, 1.0f, 0.25f, 1.0f};
}

// Materials from files: occlusion from a texture, and a shader that knows nothing of the G-buffer.
struct FileMaterials
{
    AssetID occluded;
    AssetID custom;

    explicit FileMaterials(const Path& dir)
    {
        const char* shader = R"(
#include <Ignis.hlsl>
struct VertexIn { float3 position : POSITION; float3 normal : NORMAL; };
struct VertexOut { float4 position : SV_POSITION; float3 normal : NORMAL; };
VertexOut VSMain(VertexIn input, uint id : SV_InstanceID)
{
    float4x4  world = g_instances[g_visible_indices[id]].world_matrix;
    VertexOut o;
    o.position = mul(g_frame.view_projection, mul(world, float4(input.position, 1.0)));
    o.normal   = input.normal;
    return o;
}
float4 PSMain(VertexOut input) : SV_TARGET { return float4(input.normal * 0.5 + 0.5, 1.0); }
)";
        BinaryWriter(dir / "custom.hlsl").write_bytes(shader, std::strlen(shader));

        MaterialDesc occlusion;
        occlusion.ao_tex = AssetManager::get().import(dir / "checker.tga", AssetType::Texture2D, true);
        REQUIRE(write_material_source(dir / "occlusion.mat", occlusion));
        MaterialDesc own;
        own.shader = "custom.hlsl";
        REQUIRE(write_material_source(dir / "custom.mat", own));
        occluded = AssetManager::get().import(dir / "occlusion.mat", AssetType::Material, true);
        custom   = AssetManager::get().import(dir / "custom.mat", AssetType::Material, true);
    }
    ~FileMaterials()
    {
        Renderer::evict(static_cast<uint64_t>(occluded));
        Renderer::evict(static_cast<uint64_t>(custom));
    }
};

// Materials are dropped when the path changes and compile in the background when built again.
void settle_materials(const Vector<AssetID>& ids)
{
    for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred, ShadingPath::ForwardPlus})
    {
        Renderer::set_msaa_samples(1);
        Renderer::set_shading_path(path);
        for (const AssetID id : ids)
        {
            bool ready = false;
            for (int i = 0; i < 2000 && !ready; ++i)
            {
                AssetManager::get().update(100.0f);
                const SharedPtr<Material> material = resolve_material(id);
                ready                              = material && !material->is_placeholder();
                if (!ready)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            }
            REQUIRE(ready);
        }
    }
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
}

// The distance between each normal and what a 10 bit target gives back of it: six axes, then a spiral over the sphere.
constexpr const char* k_round_trip_hlsl = R"(
#include "Shading.hlsl"
#include "GBuffer.hlsl"
RWStructuredBuffer<float> g_error : register(u0, space11);
[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    static const float3 k_axes[6] = { float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0),
                                      float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1) };
    float  z = 1.0 - 2.0 * (float(id.x) + 0.5) / 4096.0;
    float  a = float(id.x) * 2.39996323;
    float3 n = float3(sqrt(1.0 - z * z) * float2(cos(a), sin(a)), z);
    if (id.x < 6u)
    {
        n = k_axes[id.x];
    }
    float2 stored = round(oct_encode(n) * 1023.0) / 1023.0;
    g_error[id.x] = length(oct_decode(stored) - n);
}
)";

} // namespace

TEST_SUITE("Deferred")
{
    TEST_CASE("a_stored_normal_comes_back")
    {
        IgnisTests::init_renderer();
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Compute};
        opts.count     = 1;
        const auto cs =
            ShaderCache::get().get_or_compile(k_round_trip_hlsl, "_round_trip", GRIShaderStage::Compute, opts);
        REQUIRE(cs);
        const auto pipeline = Renderer::get_material_factory().get_or_create_compute(cs);

        constexpr uint32_t k_count = 4096;
        GRIBufferDesc      desc;
        desc.size              = k_count * sizeof(float);
        desc.usage             = GRIBufferUsage::StorageBuffer | GRIBufferUsage::Dynamic;
        const auto      errors = RenderSystem::get_gri()->create_buffer(desc);
        GRICommandList& cmd    = RenderSystem::get_command_list();

        Renderer::begin_frame(nullptr);
        RGBuilder            builder;
        const RGBufferHandle handle = builder.import_buffer("errors", errors.get(), desc.usage);
        builder.write_storage_buffer(handle);
        builder.add_compute_pass("RoundTrip",
                                 [&](const RGResources& resources, GRICommandList& list)
                                 {
                                     ShaderBinder binder(list, *pipeline);
                                     binder.storage_buffer("g_error", resources.get(handle));
                                     list.dispatch(k_count / 64, 1, 1);
                                 });
        builder.execute(cmd);
        Renderer::end_frame();
        Vector<uint8_t> wait;
        SceneView       view;
        view.resize(1, 1);
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, wait);

        const float* error = static_cast<const float*>(errors->get_mapped_data());
        float        worst = 0.0f;
        for (uint32_t i = 0; i < k_count; ++i)
        {
            worst = std::max(worst, error[i]);
        }
        for (uint32_t i = 0; i < 6; ++i)
        {
            CAPTURE(i);
            CHECK(error[i] < 1e-6f);
        }
        const float degrees = worst * 180.0f / 3.14159265f;
        MESSAGE("worst normal error " << degrees << " degrees");
        CHECK(degrees < 0.25f);
        CHECK(degrees > 0.0f);
    }

    TEST_CASE("both_paths_put_the_same_air_in_front_of_everything")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        Scene           scene;
        build_scene(scene, materials);
        add_emissive(scene);
        settle_materials({materials.masked, materials.blended});
        for (auto [handle, sky] : scene.registry().view<SkyComponent>().each())
        {
            sky.type                     = SkyType::Atmosphere;
            sky.aerial_perspective_scale = 0.0f;
        }
        const Frame clear = render_path(scene, Case{}.camera, ShadingPath::ForwardPlus, 0, true);
        for (auto [handle, sky] : scene.registry().view<SkyComponent>().each())
        {
            sky.aerial_perspective_scale = 2000.0f;
        }
        const Frame hazy = render_path(scene, Case{}.camera, ShadingPath::ForwardPlus, 0, true);
        CHECK(compare(clear, hazy).share > 0.2f);
        check_parity({"air", &scene});
    }

    TEST_CASE("both_paths_light_the_golden_scenes_the_same")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        Scene           golden;
        build_scene(golden, materials);
        Scene many;
        build_scene(many, materials);
        add_more_lights(many);
        settle_materials({materials.masked, materials.blended});

        check_parity({"golden", &golden});
        check_parity({"many_lights", &many});

        const Frame deferred = render_path(golden, Case{}.camera, ShadingPath::Deferred, 0, true);
        const Path  file     = Path(IG_TEST_DATA_DIR) / "frames" / "scene_msaa1.bgra";
        Frame       stored;
        stored.image.bgra.resize(deferred.image.bgra.size());
        BinaryReader reader(file);
        REQUIRE(reader.is_open());
        reader.read_bytes(stored.image.bgra.data(), stored.image.bgra.size());
        const Difference d = compare(stored, {deferred.image, {}});
        CHECK(d.share <= 0.005f);
        CHECK(d.mean < 0.5f);

        for (uint32_t mode = 1; mode <= 14; ++mode)
        {
            check_parity({"debug_view_" + std::to_string(mode), &many, Case{}.camera, mode});
        }
        // The material channel views come from the same shader values, so they match exactly.
        for (uint32_t mode = 1; mode <= 6; ++mode)
        {
            CAPTURE(mode);
            CHECK(render_path(many, Case{}.camera, ShadingPath::ForwardPlus, mode, true).image.bgra ==
                  render_path(many, Case{}.camera, ShadingPath::Deferred, mode, true).image.bgra);
        }

        CHECK(render_path(many, Case{}.camera, ShadingPath::Deferred, 0, true).image.bgra ==
              render_path(many, Case{}.camera, ShadingPath::Deferred, 0, false).image.bgra);

        const Frame before = render_path(golden, Case{}.camera, ShadingPath::ForwardPlus, 0, true);
        render_path(golden, Case{}.camera, ShadingPath::Deferred, 0, true);
        CHECK(render_path(golden, Case{}.camera, ShadingPath::ForwardPlus, 0, true).image.bgra == before.image.bgra);
    }

    TEST_CASE("a_view_follows_a_change_of_path_without_being_resized")
    {
        IgnisTests::init_renderer();
        const Lighting lighting;
        Scene          scene;
        add_stage(scene);
        add_roughness_sweep(scene);
        const Frame fresh = render_path(scene, Case{}.camera, ShadingPath::Deferred, 0, true);

        SceneExtractor extractor;
        SceneRenderer  renderer;
        SceneView      view;
        view.resize(k_size, k_size);
        const auto render = [&](ShadingPath path)
        {
            Renderer::set_shading_path(path);
            extractor.prepare(scene);
            for (int i = 0; i < 2; ++i)
            {
                Renderer::begin_frame(nullptr);
                RGBuilder builder;
                renderer.render_post(
                    view, renderer.render_scene(view, extractor.extract(scene, Case{}.camera), builder), builder);
                builder.execute(RenderSystem::get_command_list());
                Renderer::end_frame();
            }
            Vector<uint8_t> bgra;
            RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, bgra);
            return bgra;
        };

        const Vector<uint8_t> before = render(ShadingPath::ForwardPlus);
        CHECK(render(ShadingPath::Deferred) == fresh.image.bgra);
        CHECK(view.state().samples == 1);
        CHECK(render(ShadingPath::ForwardPlus) == before);
        CHECK(view.state().samples == Renderer::get_scene_samples());
    }

    TEST_CASE("the_post_stack_is_the_same_in_both_paths")
    {
        IgnisTests::init_renderer();
        const Lighting lighting;
        Scene          scene;
        add_stage(scene);
        add_emissive(scene);
        Entity post                                       = scene.create_entity("post");
        post.add_component<BloomComponent>().intensity    = 0.2f;
        post.add_component<VignetteComponent>().strength  = 0.5f;
        post.add_component<ColourGradingComponent>().tint = 0.3f;
        post.add_component<ExposureComponent>().mode      = ExposureMode::Auto;
        check_parity({"post_stack", &scene});

        // An adapting view meters what either path drew.
        const auto adapted = [&](ShadingPath path)
        {
            Renderer::set_shading_path(path);
            SceneExtractor extractor;
            SceneRenderer  renderer;
            SceneView      view;
            view.resize(k_size, k_size);
            view.auto_exposure = true;
            extractor.prepare(scene);
            for (int i = 0; i < 6; ++i)
            {
                Renderer::begin_frame(nullptr);
                RGBuilder builder;
                renderer.render_post(
                    view, renderer.render_scene(view, extractor.extract(scene, Case{}.camera), builder), builder);
                builder.execute(RenderSystem::get_command_list());
                Renderer::end_frame();
            }
            CHECK(view.exposure_stats().valid);
            return view.exposure_stats().metered;
        };
        const float forward  = adapted(ShadingPath::ForwardPlus);
        const float deferred = adapted(ShadingPath::Deferred);
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        CHECK(std::abs(forward - deferred) < 0.1f);
    }

    TEST_CASE("both_paths_light_every_kind_of_surface_the_same")
    {
        IgnisTests::init_renderer();
        const Lighting      lighting;
        const Materials     materials;
        const FileMaterials files(materials.dir);
        settle_materials({files.occluded, files.custom});

        Scene sweep;
        add_stage(sweep);
        add_roughness_sweep(sweep);
        check_parity({"roughness_sweep", &sweep});

        Scene mirrors;
        add_stage(mirrors);
        add_mirrors(mirrors);
        check_parity({"mirrors", &mirrors});

        Scene area;
        add_stage(area);
        add_area_light(area);
        check_parity({"area_light", &area});

        // One shadow from each kind of light, at once.
        Scene shadowed;
        add_stage(shadowed);
        add_ball(shadowed, {0.0f, 0.7f, 0.0f});
        Entity point                                              = shadowed.create_entity("point");
        point.add_component<TransformComponent>().position        = {-2.0f, 2.0f, -1.0f};
        point.add_component<PointLightComponent>().source_radius  = 0.2f;
        Entity spot                                               = shadowed.create_entity("spot");
        spot.add_component<TransformComponent>().position         = {2.0f, 3.0f, -1.0f};
        spot.add_component<SpotLightComponent>().outer_cone_angle = 45.0f;
        IgnisTests::aim(spot, {-0.5f, -0.8f, 0.3f});
        add_area_light(shadowed);
        check_parity({"shadows", &shadowed});
        check_parity({"shadow_visibility", &shadowed, Case{}.camera, k_shadow_debug_mode});

        Scene emissive;
        add_stage(emissive);
        add_emissive(emissive);
        check_parity({"emissive", &emissive});

        // The bounce and the reflections read the last frame, so these gather for a while.
        Scene screen;
        add_stage(screen);
        add_emissive(screen);
        add_mirrors(screen);
        screen.create_entity("ao").add_component<AmbientOcclusionComponent>();
        screen.create_entity("gi").add_component<ScreenSpaceGIComponent>();
        screen.create_entity("ssr").add_component<ScreenSpaceReflectionsComponent>();
        check_parity({.name = "screen_effects", .scene = &screen, .frames = 32});

        Scene from_files;
        add_stage(from_files);
        add_ball(from_files, {-1.0f, 0.7f, 0.0f}, 1.2f).material_id = files.occluded;
        add_ball(from_files, {1.0f, 0.7f, 0.0f}, 1.2f).material_id  = files.custom;
        check_parity({"file_materials", &from_files});

        Scene air;
        add_stage(air, SkyType::Atmosphere);
        add_roughness_sweep(air);
        check_parity({"atmosphere", &air});

        // Camera depth is reversed, so near and far are swapped.
        const Math::Vec3f eye{0.5f, 3.0f, -5.0f};
        const CameraData  flat =
            CameraData::from_matrices(Math::look_at(eye, {0.0f, 0.6f, 0.0f}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                                      Math::ortho(-3.0f, 3.0f, -3.0f, 3.0f, 30.0f, 0.1f), eye);
        check_parity({"orthographic", &sweep, flat});

        const Math::Vec3f far_away{10000.0f, 0.0f, 10000.0f};
        Scene             distant;
        add_stage(distant);
        add_roughness_sweep(distant);
        for (auto [entity, transform] : distant.registry().view<TransformComponent>().each())
        {
            transform.position = transform.position + far_away;
        }
        check_parity({"ten_kilometres_out", &distant,
                      IgnisTests::look_from(far_away + eye, far_away + Math::Vec3f{0.0f, 0.6f, 0.0f})});
    }
}
