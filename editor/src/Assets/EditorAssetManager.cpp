#include "edpch.h"
#include "Assets/EditorAssetManager.h"
#include "Ignis/Asset/AssetManager.h"
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Resources/RenderTexture2D.h>
#include <Ignis/Rendering/Lighting/ProceduralSky.h>
#include <Ignis/Rendering/Resources/TextureCacheFile.h>
#include <Ignis/Scene/MaterialTextures.h>
#include <yaml-cpp/yaml.h>

namespace Ignis
{

static constexpr const char* k_engine_prefix     = "engine:";
static constexpr size_t      k_engine_prefix_len = 7;

namespace
{

// The sky of every saved scene, and the procedural one. Empty when a scene cannot be read.
Optional<Vector<String>> scene_skies(const Path& asset_root)
{
    Vector<String>  skies = {String{}};
    std::error_code ec;
    for (const auto& file : Filesystem::recursive_directory_iterator(asset_root, ec))
    {
        if (file.path().extension() != ".igscene")
        {
            continue;
        }
        try
        {
            const YAML::Node scene = YAML::LoadFile(file.path().string())["scene"];
            for (const YAML::Node& entity : scene["entities"])
            {
                if (const YAML::Node sky = entity["components"]["SkyComponent"])
                {
                    if (const YAML::Node environment = sky["environment"])
                    {
                        skies.push_back(environment.as<std::string>());
                    }
                }
            }
        }
        catch (const YAML::Exception&)
        {
            return NullOpt;
        }
    }
    if (ec)
    {
        return NullOpt;
    }
    return skies;
}

} // namespace

// --- IProjectObserver ---

void EditorAssetManager::on_project_opened(const ProjectContext& ctx)
{
    set_project_root(ctx.descriptor.root, ctx.descriptor.asset_source_dir);

    AssetManager::get().shutdown();

    AssetManagerConfig cfg;
    if (ctx.in_memory)
    {
        cfg.compiled_root        = m_engine_root / "cache";
        cfg.engine_compiled_root = m_engine_root / "cache";
    }
    else
    {
        cfg.compiled_root        = ctx.compiled_cache_abs;
        cfg.engine_compiled_root = m_engine_root / "cache";
    }
    cfg.asset_root          = m_project_asset_root;
    cfg.engine_shaders_root = m_engine_shaders;
    cfg.registry_path       = ctx.in_memory ? Path{} : m_project_root / "AssetRegistry.yaml";
    AssetManager::get().init(cfg);
    AssetManager::get().load_registry();

    ensure_brdf_lut();
    ensure_default_environment();
    m_scene_sky.clear();
    Renderer::get_global_cache().environments().clear();
}

void EditorAssetManager::on_project_closed()
{
    prune_project_cache();
    AssetManager::get().shutdown();
    m_project_root       = Path{};
    m_project_asset_root = Path{};
    m_observers.clear();
}

// --- Setup ---

void EditorAssetManager::set_engine_root(const Path& root, const Path& engine_shaders)
{
    m_engine_root       = root;
    m_engine_asset_root = root / "assets";
    m_engine_shaders    = engine_shaders;
    m_ibl_baker.init(engine_shaders);
}

uint64_t EditorAssetManager::bake_shader_hash() const
{
    Vector<Path> sources;
    for (const char* folder : {"ibl", "include"})
    {
        for (const auto& entry : Filesystem::directory_iterator(m_engine_shaders / folder))
        {
            // The atmosphere and what stands in the air are computed live; they have no part in a bake.
            if (entry.path().filename() != "Atmosphere.hlsl" && entry.path().filename() != "Media.hlsl")
            {
                sources.push_back(entry.path());
            }
        }
    }
    std::sort(sources.begin(), sources.end());

    uint64_t hash = 0;
    for (const Path& source : sources)
    {
        const String text = BinaryReader(source).read_all_text();
        hash              = hash * 1099511628211ull ^ RuntimePathId::fnv1a(text);
    }
    return hash;
}

void EditorAssetManager::ensure_brdf_lut()
{
    GlobalEngineCache& cache = Renderer::get_global_cache();
    if (cache.get_brdf_lut())
    {
        return;
    }

    GRITexture2DDesc desc;
    desc.width  = k_brdf_lut_size;
    desc.height = k_brdf_lut_size;
    desc.format = GRIPixelFormat::RG16Float;

    const Path              file     = m_engine_root / "cache" / "brdf_lut.igtc";
    const uint64_t          key      = bake_shader_hash();
    Vector<GRITexture2DPtr> textures = load_textures(file, key, {desc});
    if (textures.empty())
    {
        GRITexture2DPtr baked = m_ibl_baker.bake_brdf_lut();
        if (!baked)
        {
            return;
        }
        if (!save_textures(file, key, {baked.get()}, {desc}))
        {
            IG_WARN("EditorAssetManager: could not write '{}'", file.string());
        }
        textures.push_back(std::move(baked));
    }
    cache.set_brdf_lut(create_shared<RenderTexture2D>(std::move(textures.front()), k_brdf_lut_size, k_brdf_lut_size,
                                                      GRIPixelFormat::RG16Float));
}

namespace
{

uint64_t sunless_key(uint64_t key)
{
    return key ^ RuntimePathId::fnv1a("sunless-1");
}

// What a sunless bake took out: nothing, or a direction and what it sends.
void write_photo_sun(const Path& file, const Optional<PhotoSun>& sun)
{
    Filesystem::create_directories(file.parent_path());
    BinaryWriter out(file);
    out.write_u32(sun ? 1u : 0u);
    out << (sun ? *sun : PhotoSun{Math::Vec3f::zero(), Math::Vec3f::zero()});
}

bool read_photo_sun(const Path& file, Optional<PhotoSun>& sun)
{
    BinaryReader   in(file);
    const uint32_t found = in.is_open() ? in.read_u32() : 0u;
    PhotoSun       read{Math::Vec3f::zero(), Math::Vec3f::zero()};
    if (!in.is_open() || in.read_chunk(&read, sizeof(read)) != sizeof(read))
    {
        return false;
    }
    sun = found != 0 ? Optional<PhotoSun>(read) : NullOpt;
    return true;
}

} // namespace

Optional<uint64_t> EditorAssetManager::environment_key(const String& sky) const
{
    if (sky.empty())
    {
        return bake_shader_hash() ^ RuntimePathId::fnv1a("procedural-sky-1");
    }
    const Path hdr = m_project_asset_root / sky;
    if (!Filesystem::exists(hdr))
    {
        return NullOpt;
    }
    return bake_shader_hash() ^ RuntimePathId::fnv1a(BinaryReader(hdr).read_all_text());
}

Path EditorAssetManager::environment_file(uint64_t key) const
{
    char name[32];
    snprintf(name, sizeof(name), "%016llx.igtc", static_cast<unsigned long long>(key));
    return AssetManager::get().config().compiled_root / "environments" / name;
}

void EditorAssetManager::prune_project_cache()
{
    // An in-memory project shares the engine's cache.
    if (AssetManager::get().config().registry_path.empty())
    {
        return;
    }
    AssetManager::get().prune_cache();

    const Optional<Vector<String>> skies = scene_skies(m_project_asset_root);
    if (!skies)
    {
        return;
    }
    Vector<Path> wanted;
    for (const String& sky : *skies)
    {
        if (const Optional<uint64_t> key = environment_key(sky))
        {
            wanted.push_back(environment_file(*key).filename());
            const Path sunless = environment_file(sunless_key(*key)).filename();
            wanted.push_back(sunless);
            wanted.push_back(Path(sunless).replace_extension(".sun"));
        }
    }

    std::error_code ec;
    Vector<Path>    stale;
    const Path      directory = AssetManager::get().config().compiled_root / "environments";
    for (const auto& entry : Filesystem::directory_iterator(directory, ec))
    {
        const Path name = entry.path().filename();
        if ((name.extension() == ".igtc" || name.extension() == ".sun") &&
            std::ranges::find(wanted, name) == wanted.end())
        {
            stale.push_back(entry.path());
        }
    }
    for (const Path& file : stale)
    {
        Filesystem::remove(file, ec);
    }
}

EnvironmentMaps EditorAssetManager::load_environment(const String& sky, bool sunless)
{
    const auto cube = [](uint32_t size, uint32_t mips)
    {
        GRITexture2DDesc desc;
        desc.width          = size;
        desc.height         = size;
        desc.num_mip_levels = mips;
        desc.format         = GRIPixelFormat::RGBA16Float;
        desc.is_cubemap     = true;
        return desc;
    };
    const Vector<GRITexture2DDesc> descs = {cube(k_environment_size, mip_count(k_environment_size, k_environment_size)),
                                            cube(k_irradiance_size, 1), cube(k_prefilter_size, k_prefilter_mips)};

    const Path               hdr   = sky.empty() ? Path{} : m_project_asset_root / sky;
    const Optional<uint64_t> found = environment_key(sky);
    if (!found)
    {
        IG_ERROR("EditorAssetManager: sky not found: {0}", hdr.string());
        return {};
    }
    sunless             = sunless && !sky.empty();
    const uint64_t key  = sunless ? sunless_key(*found) : *found;
    const Path     file = environment_file(key);
    const Path     note = Path(file).replace_extension(".sun");

    Vector<GRITexture2DPtr> textures = load_textures(file, key, descs);
    Optional<PhotoSun>      sun;
    if (sunless && !read_photo_sun(note, sun))
    {
        textures.clear();
    }
    if (textures.empty())
    {
        IBLBakeResult baked;
        if (sky.empty())
        {
            const Vector<float> pixels = make_procedural_sky(2048, 1024);
            baked                      = m_ibl_baker.bake_environment(pixels.data(), 2048, 1024);
        }
        else
        {
            baked = m_ibl_baker.bake_environment(hdr, sunless);
        }
        if (!baked.env_cube || !baked.irradiance_cube || !baked.prefilter_cube)
        {
            return {};
        }
        textures = {std::move(baked.env_cube), std::move(baked.irradiance_cube), std::move(baked.prefilter_cube)};
        sun      = baked.sun;
        if (sunless)
        {
            write_photo_sun(note, sun);
        }
        if (!save_textures(file, key, {textures[0].get(), textures[1].get(), textures[2].get()}, descs))
        {
            IG_WARN("EditorAssetManager: could not write '{}'", file.string());
        }
    }

    const auto wrap = [&](size_t i)
    {
        return create_shared<RenderTexture2D>(std::move(textures[i]), descs[i].width, descs[i].height,
                                              GRIPixelFormat::RGBA16Float);
    };
    return {wrap(0), wrap(1), wrap(2), sun};
}

void EditorAssetManager::ensure_default_environment()
{
    GlobalEngineCache& cache = Renderer::get_global_cache();
    if (!cache.get_default_environment())
    {
        cache.set_default_environment(load_environment({}));
    }
}

bool EditorAssetManager::set_scene_environment(const String& sky, bool sunless)
{
    m_scene_sky = environment_name(sky, sunless);
    if (!sky.empty() && Renderer::get_global_cache().environments().find(m_scene_sky))
    {
        return true;
    }
    return install_environment(sky, sunless);
}

bool EditorAssetManager::reload_scene_environment(const String& sky)
{
    Renderer::get_global_cache().environments().erase(environment_name(sky, true));
    m_scene_sky = sky;
    return install_environment(sky, false);
}

bool EditorAssetManager::install_environment(const String& sky, bool sunless)
{
    GlobalEngineCache& cache = Renderer::get_global_cache();
    if (sky.empty())
    {
        cache.set_no_scene_environment();
        return true;
    }
    const EnvironmentMaps maps = load_environment(sky, sunless);
    // Kept even on failure, so a bad file is not baked again every frame. The default stands in.
    cache.environments().set(environment_name(sky, sunless), maps ? maps : cache.get_default_environment());
    return static_cast<bool>(maps);
}

void EditorAssetManager::set_project_root(const Path& root, const String& asset_source_dir)
{
    m_project_root       = root;
    m_project_asset_root = root.empty() ? Path{} : (root / asset_source_dir);
}

// --- Import API ---

AssetID EditorAssetManager::import_engine_asset(const Path& relative, AssetType type)
{
    return import(m_engine_asset_root / relative, type);
}

AssetID EditorAssetManager::import_project_asset(const Path& relative, AssetType type)
{
    return import(m_project_asset_root / relative, type);
}

AssetID EditorAssetManager::resolve_reference(const String& qualified_ref, AssetType type)
{
    if (qualified_ref.compare(0, k_engine_prefix_len, k_engine_prefix) == 0)
    {
        return import_engine_asset(Path(qualified_ref.substr(k_engine_prefix_len)), type);
    }
    return import_project_asset(Path(qualified_ref), type);
}

AssetID EditorAssetManager::import_texture(const Path& filename)
{
    AssetID id = import_project_asset(Path("textures") / filename, AssetType::Texture2D);
    notify_imported(m_project_asset_root / "textures" / filename);
    return id;
}

Pair<AssetID, AssetID> EditorAssetManager::import_shader(const Path& filename)
{
    const Path source = m_project_asset_root / "shaders" / filename;
    if (!Filesystem::exists(source))
    {
        IG_ERROR("EditorAssetManager: source file not found: {0}", source.string());
        const AssetID invalid(UUID::s_invalid);
        return {invalid, invalid};
    }
    const AssetID vs_id = AssetManager::get().import(source, AssetType::Shader, true, (uint64_t)GRIShaderStage::Vertex);
    const AssetID ps_id = AssetManager::get().import(source, AssetType::Shader, true, (uint64_t)GRIShaderStage::Pixel);
    return {vs_id, ps_id};
}

AssetID EditorAssetManager::import_mesh(const Path& filename)
{
    AssetID id = import_project_asset(Path("meshes") / filename, AssetType::Mesh);
    notify_imported(m_project_asset_root / "meshes" / filename);
    return id;
}

AssetID EditorAssetManager::import_material(const Path& filename)
{
    AssetID id = import_project_asset(Path("materials") / filename, AssetType::Material);
    notify_imported(m_project_asset_root / "materials" / filename);
    return id;
}

SharedPtr<AssetTexture2D> EditorAssetManager::load_texture(AssetID id)
{
    return AssetManager::get().load_sync<AssetTexture2D>(id);
}

SharedPtr<AssetShader> EditorAssetManager::load_shader(AssetID id)
{
    return AssetManager::get().load_sync<AssetShader>(id);
}

SharedPtr<AssetMesh> EditorAssetManager::load_mesh(AssetID id)
{
    return AssetManager::get().load_sync<AssetMesh>(id);
}

SharedPtr<AssetMaterial> EditorAssetManager::load_material(AssetID id)
{
    return AssetManager::get().load_sync<AssetMaterial>(id);
}

SharedPtr<AssetTexture2D> EditorAssetManager::try_get_texture(AssetID id) const
{
    return AssetManager::get().get_asset_as<AssetTexture2D>(id);
}

SharedPtr<AssetMesh> EditorAssetManager::try_get_mesh(AssetID id) const
{
    return AssetManager::get().get_asset_as<AssetMesh>(id);
}

SharedPtr<AssetMaterial> EditorAssetManager::try_get_material(AssetID id) const
{
    return AssetManager::get().get_asset_as<AssetMaterial>(id);
}

AssetID EditorAssetManager::import_asset_at(const Path& absolute_path, AssetType type)
{
    AssetID id = import(absolute_path, type);
    notify_imported(absolute_path);
    return id;
}

void EditorAssetManager::load_deferred(AssetID id)
{
    // The scene may have asked for it already.
    if (AssetManager::get().get_state(id) == AssetState::Unloaded)
    {
        AssetManager::get().load_deferred(id);
    }
}

// --- Delegated API ---

void EditorAssetManager::update(float max_budget_ms)
{
    AssetManager::get().update(max_budget_ms);
}

void EditorAssetManager::reload_all()
{
    AssetManager::get().reload_all();
}

size_t EditorAssetManager::get_active_count() const
{
    return AssetManager::get().get_active_count();
}

uint32_t EditorAssetManager::add_reload_callback(void (*callback)(AssetID))
{
    return AssetManager::get().add_reload_callback(callback);
}

void EditorAssetManager::remove_reload_callback(uint32_t token)
{
    AssetManager::get().remove_reload_callback(token);
}

AssetMetadata EditorAssetManager::get_metadata(AssetID id) const
{
    return AssetManager::get().get_metadata(id);
}

// --- Private ---

AssetID EditorAssetManager::import(const Path& absolute_source, AssetType type)
{
    if (!Filesystem::exists(absolute_source))
    {
        IG_ERROR("EditorAssetManager: source file not found: {0}", absolute_source.string());
        return AssetID(UUID::s_invalid);
    }
    return AssetManager::get().import(absolute_source, type, /*cache_compiled=*/true);
}

bool EditorAssetManager::move_file(const Path& from, const Path& to, std::error_code& ec)
{
    Filesystem::rename(from, to, ec);
    if (ec)
    {
        return false;
    }
    AssetManager::get().move_source(from, to);
    return true;
}

// --- Observer ---

void EditorAssetManager::add_observer(IAssetEventObserver* obs)
{
    IG_ASSERT(obs, "null observer");
    m_observers.push_back(obs);
}

void EditorAssetManager::remove_observer(IAssetEventObserver* obs)
{
    auto it = std::find(m_observers.begin(), m_observers.end(), obs);
    if (it != m_observers.end())
    {
        m_observers.erase(it);
    }
}

void EditorAssetManager::notify_imported(const Path& abs_path)
{
    for (auto* obs : m_observers)
    {
        obs->on_asset_imported(abs_path);
    }
}

void EditorAssetManager::notify_renamed(const Path& old_path, const Path& new_path)
{
    for (auto* obs : m_observers)
    {
        obs->on_asset_renamed(old_path, new_path);
    }
}

void EditorAssetManager::notify_deleted(const Path& abs_path)
{
    for (auto* obs : m_observers)
    {
        obs->on_asset_deleted(abs_path);
    }
}

void EditorAssetManager::notify_directory_changed()
{
    for (auto* obs : m_observers)
    {
        obs->on_directory_changed();
    }
}

} // namespace Ignis
