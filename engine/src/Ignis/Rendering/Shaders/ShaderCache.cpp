#include "igpch.h"
#include <regex>
#include "ShaderCache.h"
#include "ShaderCompiler.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/GRI/GRI.h"

namespace Ignis
{

// ---------------------------------------------------------------------------
// IGSH v7 cache blob format — one file per stage
//   ['I','G','S','H'] version=7
//   source_hash_lo u32
//   source_hash_hi u32   (fnv1a-64 of HLSL source content, split lo/hi)
//   target         u8
//   source_path    str
//   is_inline      u8
//   defines        count(u32) + entries([name str, value str])
//   stage_type     u8    entry_point str    bytecode_size u32    bytecode
//   reflection: uniform_buffers storage_buffers storage_textures separate_images separate_samplers
//               stage_inputs stage_outputs push_constants
//               each as count(u32) + entries([name set binding is_unbounded])
//               threadgroup_size_x u32  threadgroup_size_y u32  threadgroup_size_z u32
//   dependencies: count(u32) + entries([path str, hash_lo u32, hash_hi u32])
// ---------------------------------------------------------------------------

static constexpr uint8_t k_magic[4] = {'I', 'G', 'S', 'H'};
static constexpr uint8_t k_version  = 11;

static void write_str(BinaryWriter& w, const String& s)
{
    w.write_u32(static_cast<uint32_t>(s.size()));
    if (!s.empty())
    {
        w.write_bytes(s.data(), s.size());
    }
}

static String read_str(BinaryReader& r)
{
    const uint32_t len = r.read_u32();
    String         s(len, '\0');
    if (len > 0)
    {
        r.read_bytes(s.data(), len);
    }
    return s;
}

static void write_reflection(BinaryWriter& w, const ShaderReflection& refl)
{
    auto write_bindings = [&](const Vector<ShaderResourceBinding>& v)
    {
        w.write_u32(static_cast<uint32_t>(v.size()));
        for (const auto& b : v)
        {
            write_str(w, b.name);
            w.write_u32(b.set);
            w.write_u32(b.binding);
            w.write_u8(b.is_unbounded ? 1u : 0u);
        }
    };
    write_bindings(refl.uniform_buffers);
    write_bindings(refl.storage_buffers);
    write_bindings(refl.storage_textures);
    write_bindings(refl.separate_images);
    write_bindings(refl.separate_samplers);

    auto write_stage_io = [&](const Vector<ShaderStageInput>& v)
    {
        w.write_u32(static_cast<uint32_t>(v.size()));
        for (const auto& i : v)
        {
            write_str(w, i.name);
            w.write_u32(i.location);
        }
    };
    write_stage_io(refl.stage_inputs);
    write_stage_io(refl.stage_outputs);

    w.write_u32(static_cast<uint32_t>(refl.push_constants.size()));
    for (const auto& p : refl.push_constants)
    {
        write_str(w, p.name);
        w.write_u32(p.size);
    }
    w.write_u32(refl.threadgroup_size_x);
    w.write_u32(refl.threadgroup_size_y);
    w.write_u32(refl.threadgroup_size_z);
}

static ShaderReflection read_reflection(BinaryReader& r)
{
    ShaderReflection refl;
    auto             read_bindings = [&](Vector<ShaderResourceBinding>& v)
    {
        const uint32_t n = r.read_u32();
        v.resize(n);
        for (auto& b : v)
        {
            b.name         = read_str(r);
            b.set          = r.read_u32();
            b.binding      = r.read_u32();
            b.is_unbounded = r.read_u8() != 0;
        }
    };
    read_bindings(refl.uniform_buffers);
    read_bindings(refl.storage_buffers);
    read_bindings(refl.storage_textures);
    read_bindings(refl.separate_images);
    read_bindings(refl.separate_samplers);

    auto read_stage_io = [&](Vector<ShaderStageInput>& v)
    {
        const uint32_t n = r.read_u32();
        v.resize(n);
        for (auto& i : v)
        {
            i.name     = read_str(r);
            i.location = r.read_u32();
        }
    };
    read_stage_io(refl.stage_inputs);
    read_stage_io(refl.stage_outputs);

    const uint32_t pc_n = r.read_u32();
    refl.push_constants.resize(pc_n);
    for (auto& p : refl.push_constants)
    {
        p.name = read_str(r);
        p.size = r.read_u32();
    }
    refl.threadgroup_size_x = r.read_u32();
    refl.threadgroup_size_y = r.read_u32();
    refl.threadgroup_size_z = r.read_u32();
    return refl;
}

static void write_stage(BinaryWriter& w, const ShaderStageOutput& s)
{
    w.write_u8(static_cast<uint8_t>(s.stage));
    write_str(w, s.entry_point);
    w.write_u32(static_cast<uint32_t>(s.bytecode.size()));
    w.write_bytes(s.bytecode.data(), s.bytecode.size());
    write_reflection(w, s.reflection);
    w.write_u32(static_cast<uint32_t>(s.dependencies.size()));
    for (const auto& d : s.dependencies)
    {
        write_str(w, d.path.string());
        w.write_u32(static_cast<uint32_t>(d.content_hash & 0xFFFFFFFFULL));
        w.write_u32(static_cast<uint32_t>(d.content_hash >> 32));
    }
}

static bool read_stage(BinaryReader& r, ShaderStageOutput& out)
{
    out.stage         = static_cast<GRIShaderStage>(r.read_u8());
    out.entry_point   = read_str(r);
    const uint32_t sz = r.read_u32();
    out.bytecode.resize(sz);
    if (sz > 0)
    {
        r.read_bytes(out.bytecode.data(), sz);
    }
    out.reflection          = read_reflection(r);
    const uint32_t num_deps = r.read_u32();
    for (uint32_t i = 0; i < num_deps && r.good(); ++i)
    {
        const Path     path(read_str(r));
        const uint64_t lo = r.read_u32();
        const uint64_t hi = r.read_u32();
        out.dependencies.push_back({path, (hi << 32) | lo});
    }
    return r.good();
}

// ---------------------------------------------------------------------------
// FNV-1a 64-bit — deterministic, no std::hash
// ---------------------------------------------------------------------------

static constexpr uint64_t fnv1a(const char* data, size_t size)
{
    constexpr uint64_t k_basis = 14695981039346656037ULL;
    constexpr uint64_t k_prime = 1099511628211ULL;
    uint64_t           hash    = k_basis;
    for (size_t i = 0; i < size; ++i)
    {
        hash ^= static_cast<uint64_t>(static_cast<uint8_t>(data[i]));
        hash *= k_prime;
    }
    return hash ? hash : 1;
}

static constexpr String hex8(uint64_t v)
{
    constexpr char k_digits[] = "0123456789abcdef";
    String         s(8, '0');
    for (int i = 7; i >= 0; --i)
    {
        s[i] = k_digits[v & 0xF];
        v >>= 4;
    }
    return s;
}

static void ensure_default_stages(ShaderCompilerOptions& opts)
{
    if (opts.count == 0)
    {
        opts.count           = 2;
        opts.stages[0].stage = GRIShaderStage::Vertex;
        opts.stages[1].stage = GRIShaderStage::Pixel;
    }
}

void ShaderCache::set_cache_root(const Path& dir)
{
    m_cache_root = dir;
}

void ShaderCache::set_engine_cache_root(const Path& dir)
{
    m_engine_cache_root = dir;
}

static Path normalised_dir(const Path& dir)
{
    const Path path = Filesystem::absolute(dir).lexically_normal();
    return path.has_filename() ? path : path.parent_path();
}

void ShaderCache::add_engine_source_dir(const Path& dir)
{
    const Path path = normalised_dir(dir);
    if (std::find(m_engine_source_dirs.begin(), m_engine_source_dirs.end(), path) == m_engine_source_dirs.end())
    {
        m_engine_source_dirs.push_back(path);
    }
}

const Path& ShaderCache::root_for(const Path& source_path, bool is_inline) const
{
    if (m_engine_cache_root.empty())
    {
        return m_cache_root;
    }
    if (is_inline)
    {
        return m_engine_cache_root;
    }
    const Path source = Filesystem::absolute(source_path).lexically_normal();
    for (const Path& dir : m_engine_source_dirs)
    {
        const Path relative = source.lexically_relative(dir);
        if (!relative.empty() && *relative.begin() != "..")
        {
            return m_engine_cache_root;
        }
    }
    return m_cache_root;
}

void ShaderCache::set_engine_include_dir(const Path& dir)
{
    m_engine_include_dir = dir;
}

uint64_t ShaderCache::hash_path(const Path& p)
{
    const String s = p.string();
    return fnv1a(s.data(), s.size());
}

uint64_t ShaderCache::make_stage_key(uint64_t path_hash, GRIShaderStage stage)
{
    constexpr uint64_t k_prime = 1099511628211ULL;
    return path_hash ^ (static_cast<uint64_t>(stage) * k_prime);
}

uint64_t ShaderCache::mix_defines(uint64_t base, const Vector<Pair<String, String>>& defines)
{
    constexpr uint64_t k_prime = 1099511628211ULL;
    uint64_t           h       = base;
    for (const auto& [k, v] : defines)
    {
        h ^= fnv1a(k.data(), k.size());
        h *= k_prime;
        h ^= fnv1a(v.data(), v.size());
        h *= k_prime;
    }
    return h ? h : 1;
}

uint64_t ShaderCache::hash_content(const Path& p)
{
    BinaryReader r(p);
    if (!r.is_open())
    {
        return 0;
    }
    const String text = r.read_all_text();
    return fnv1a(text.data(), text.size());
}

bool ShaderCache::dependencies_current(const Vector<ShaderDependency>& dependencies)
{
    for (const auto& d : dependencies)
    {
        if (hash_content(d.path) != d.content_hash)
        {
            return false;
        }
    }
    return true;
}

void ShaderCache::hash_dependencies(Vector<ShaderStageOutput>& stages)
{
    for (auto& s : stages)
    {
        for (auto& d : s.dependencies)
        {
            d.content_hash = hash_content(d.path);
        }
    }
}

Path ShaderCache::cache_file_for(uint64_t variant_key, const Request& request, GRIShaderStage stage) const
{
    const String name = request.source_path.stem().string() + "_" + hex8(make_stage_key(variant_key, stage)) + ".igsh";
    return root_for(request.source_path, request.is_inline) / name;
}

ShaderTarget ShaderCache::detect_target()
{
    const GRI* gri = RenderSystem::get_gri();
    IG_CORE_ASSERT(gri, "GRI must be initialized before shader compilation");
    switch (gri->get_api())
    {
        case GRIRenderAPI::Metal:
            return ShaderTarget::Metal_MSL;
        default:
            return ShaderTarget::Vulkan_SPIRV;
    }
}

SharedPtr<RenderShader> ShaderCache::make_render_shader(const ShaderStageOutput& s)
{
    GRI* gri = RenderSystem::get_gri();
    if (!gri)
    {
        return nullptr;
    }

    GRIShaderDesc desc;
    desc.stage         = s.stage;
    desc.entry_point   = s.entry_point.c_str();
    desc.bytecode_data = s.bytecode.data();
    desc.bytecode_size = s.bytecode.size();

    if (s.stage == GRIShaderStage::Vertex)
    {
        GRIVertexShaderPtr raw = gri->create_vertex_shader(desc);
        if (!raw)
        {
            IG_CORE_ERROR("ShaderCache: GRI rejected vertex shader (entry='{}')", s.entry_point);
            return nullptr;
        }
        return create_shared<RenderShader>(std::move(raw), GRIShaderStage::Vertex, s.reflection);
    }
    if (s.stage == GRIShaderStage::Pixel)
    {
        GRIPixelShaderPtr raw = gri->create_pixel_shader(desc);
        if (!raw)
        {
            IG_CORE_ERROR("ShaderCache: GRI rejected pixel shader (entry='{}')", s.entry_point);
            return nullptr;
        }
        return create_shared<RenderShader>(std::move(raw), GRIShaderStage::Pixel, s.reflection);
    }
    if (s.stage == GRIShaderStage::Compute)
    {
        GRIComputeShaderPtr raw = gri->create_compute_shader(desc);
        if (!raw)
        {
            IG_CORE_ERROR("ShaderCache: GRI rejected compute shader (entry='{}')", s.entry_point);
            return nullptr;
        }
        return create_shared<RenderShader>(std::move(raw), GRIShaderStage::Compute, s.reflection);
    }

    IG_CORE_ERROR("ShaderCache: unsupported shader stage in make_render_shader");
    return nullptr;
}

// ---------------------------------------------------------------------------

struct ShaderBlob
{
    uint64_t                     variant_hash = 0;
    Path                         source_path;
    bool                         is_inline = false;
    Vector<Pair<String, String>> defines;
    ShaderStageOutput            stage;
};

static bool read_blob(const Path& cache_file, ShaderBlob& out)
{
    BinaryReader r(cache_file);
    if (!r.is_open())
    {
        return false;
    }

    uint8_t file_magic[4];
    r.read_bytes(file_magic, 4);
    if (file_magic[0] != k_magic[0] || file_magic[1] != k_magic[1] || file_magic[2] != k_magic[2] ||
        file_magic[3] != k_magic[3] || r.read_u8() != k_version)
    {
        return false;
    }

    const uint32_t hash_lo = r.read_u32();
    const uint32_t hash_hi = r.read_u32();
    out.variant_hash       = (static_cast<uint64_t>(hash_hi) << 32) | hash_lo;
    r.read_u8(); // target
    out.source_path            = Path(read_str(r));
    out.is_inline              = r.read_u8() != 0;
    const uint32_t num_defines = r.read_u32();
    for (uint32_t i = 0; i < num_defines && r.good(); ++i)
    {
        String name  = read_str(r);
        String value = read_str(r);
        out.defines.push_back({std::move(name), std::move(value)});
    }
    return read_stage(r, out.stage);
}

static uint64_t hash_bytecode(const Vector<uint8_t>& bytecode)
{
    return fnv1a(reinterpret_cast<const char*>(bytecode.data()), bytecode.size());
}

static bool introduces_binding(const ShaderReflection& now, const ShaderReflection& before, String& out_name)
{
    const auto check = [&](const Vector<ShaderResourceBinding>& a, const Vector<ShaderResourceBinding>& b)
    {
        for (const auto& binding : a)
        {
            const bool known = std::any_of(
                b.begin(), b.end(), [&](const ShaderResourceBinding& other)
                { return other.name == binding.name && other.set == binding.set && other.binding == binding.binding; });
            if (!known)
            {
                out_name = binding.name;
                return true;
            }
        }
        return false;
    };
    return check(now.uniform_buffers, before.uniform_buffers) || check(now.storage_buffers, before.storage_buffers) ||
           check(now.storage_textures, before.storage_textures) || check(now.separate_images, before.separate_images) ||
           check(now.separate_samplers, before.separate_samplers);
}

namespace
{

// What tells two compiles of one source apart: the defines, and the entry points they start at.
Vector<Pair<String, String>> variant_of(const ShaderCompilerOptions& opts)
{
    Vector<Pair<String, String>> variant = opts.defines;
    for (uint8_t i = 0; i < opts.count; ++i)
    {
        if (!opts.stages[i].entry_point.empty())
        {
            variant.push_back({"entry", opts.stages[i].entry_point});
        }
    }
    return variant;
}

} // namespace

uint64_t ShaderCache::variant_key_of(const Request& request)
{
    return mix_defines(hash_path(request.source_path), variant_of(request.opts));
}

uint64_t ShaderCache::variant_hash_of(const Request& request)
{
    const uint64_t content = request.is_inline ? fnv1a(request.inline_source.data(), request.inline_source.size())
                                               : hash_content(request.source_path);
    return mix_defines(content, variant_of(request.opts));
}

SharedPtr<RenderShader> ShaderCache::find_current(uint64_t stage_key, uint64_t variant_hash) const
{
    SharedLock<SharedMutex> lock(m_mutex);
    auto                    it = m_memory.find(stage_key);
    if (it != m_memory.end() && it->second.variant_hash == variant_hash &&
        dependencies_current(it->second.dependencies))
    {
        return it->second.shader;
    }
    return nullptr;
}

SharedPtr<RenderShader> ShaderCache::find_last_good(uint64_t stage_key) const
{
    SharedLock<SharedMutex> lock(m_mutex);
    auto                    it = m_memory.find(stage_key);
    return it != m_memory.end() ? it->second.shader : nullptr;
}

void ShaderCache::store(uint64_t stage_key, CacheEntry entry)
{
    UniqueLock<SharedMutex> lock(m_mutex);
    auto                    it = m_memory.find(stage_key);
    if (it != m_memory.end())
    {
        entry.retired  = std::move(it->second.retired);
        entry.baseline = std::move(it->second.baseline);
        if (it->second.shader && it->second.shader.get() != entry.shader.get())
        {
            entry.retired.push_back(it->second.shader);
        }
    }
    else
    {
        entry.baseline = entry.shader->get_reflection();
    }
    m_errors.erase(variant_key_of(entry.request));
    m_memory[stage_key] = std::move(entry);
    ++m_generation;
}

bool ShaderCache::has_error(const Path& source_path) const
{
    SharedLock<SharedMutex> lock(m_mutex);
    return std::any_of(m_errors.begin(), m_errors.end(),
                       [&](const auto& error) { return error.second.request.source_path == source_path; });
}

void ShaderCache::record_failure(const Request& request, GRIShaderStage stage, const String& error)
{
    UniqueLock<SharedMutex> lock(m_mutex);
    m_errors[variant_key_of(request)] = {request, stage, error};
    ++m_generation;
}

bool ShaderCache::try_load_disk(const Path& cache_file, uint64_t variant_hash, uint64_t stage_key,
                                const Request& request, SharedPtr<RenderShader>& out)
{
    ShaderBlob blob;
    if (!read_blob(cache_file, blob) || blob.variant_hash != variant_hash ||
        !dependencies_current(blob.stage.dependencies))
    {
        return false;
    }

    out = make_render_shader(blob.stage);
    if (!out)
    {
        return false;
    }

    CacheEntry entry;
    entry.request       = request;
    entry.stage         = blob.stage.stage;
    entry.variant_hash  = variant_hash;
    entry.bytecode_hash = hash_bytecode(blob.stage.bytecode);
    entry.shader        = out;
    entry.dependencies  = std::move(blob.stage.dependencies);
    entry.blob          = cache_file;
    entry.origin = can_clear_disk_cache() && cache_file.parent_path() == m_cache_root ? ShaderOrigin::ProjectCache
                                                                                      : ShaderOrigin::EngineCache;
    store(stage_key, std::move(entry));
    return true;
}

bool ShaderCache::write_disk(const Path& cache_file, uint64_t variant_hash, const Request& request,
                             const ShaderStageOutput& stage) const
{
    Filesystem::create_directories(cache_file.parent_path());
    BinaryWriter w(cache_file);
    if (!w.is_open())
    {
        return false;
    }

    w.write_bytes(k_magic, 4);
    w.write_u8(k_version);
    w.write_u32(static_cast<uint32_t>(variant_hash & 0xFFFFFFFFULL));
    w.write_u32(static_cast<uint32_t>((variant_hash >> 32) & 0xFFFFFFFFULL));
    w.write_u8(static_cast<uint8_t>(detect_target()));
    write_str(w, request.source_path.string());
    w.write_u8(request.is_inline ? 1u : 0u);
    w.write_u32(static_cast<uint32_t>(request.opts.defines.size()));
    for (const auto& [name, value] : request.opts.defines)
    {
        write_str(w, name);
        write_str(w, value);
    }
    write_stage(w, stage);

    return w.good();
}

bool ShaderCache::compile(const Request& request, Vector<ShaderStageOutput>& out_stages, String& out_error) const
{
    String source_text = request.inline_source;
    if (!request.is_inline)
    {
        BinaryReader src(request.source_path);
        if (!src.is_open())
        {
            out_error = "source not found: " + request.source_path.string();
            return false;
        }
        source_text = src.read_all_text();
    }

    ShaderCompilerOptions effective_opts = request.opts;
    ensure_default_stages(effective_opts);
    if (!m_engine_include_dir.empty())
    {
        effective_opts.include_dirs.push_back(m_engine_include_dir);
        // A module includes its own headers by their path from the shader root.
        effective_opts.include_dirs.push_back(m_engine_include_dir.parent_path());
    }

    ShaderCompiler compiler(detect_target());
    out_stages = compiler.compile(source_text, effective_opts);
    if (out_stages.empty())
    {
        out_error = compiler.diagnostics();
        if (out_error.empty())
        {
            out_error = "compile failed, see the console";
        }
        return false;
    }

    hash_dependencies(out_stages);
    return true;
}

bool ShaderCache::compile_and_store(const Request& request, GRIShaderStage requested_stage,
                                    SharedPtr<RenderShader>& out)
{
    const uint64_t            variant_key  = variant_key_of(request);
    const uint64_t            variant_hash = variant_hash_of(request);
    Vector<ShaderStageOutput> stages;
    String                    error;
    if (!compile(request, stages, error))
    {
        IG_CORE_ERROR("ShaderCache: compile failed for '{}'", request.source_path.string());
        record_failure(request, requested_stage, error);
        return false;
    }

    for (const auto& s : stages)
    {
        const Path cache_file = cache_file_for(variant_key, request, s.stage);
        if (!write_disk(cache_file, variant_hash, request, s))
        {
            IG_CORE_WARN("ShaderCache: failed to write cache for '{}'", request.source_path.string());
        }
        else
        {
            IG_CORE_INFO("ShaderCache: compiled '{}' -> {}", request.source_path.filename().string(),
                         cache_file.filename().string());
        }

        auto shader = make_render_shader(s);
        if (!shader)
        {
            record_failure(request, s.stage, "the driver rejected the compiled shader");
            return false;
        }

        CacheEntry entry;
        entry.request       = request;
        entry.stage         = s.stage;
        entry.variant_hash  = variant_hash;
        entry.bytecode_hash = hash_bytecode(s.bytecode);
        entry.shader        = shader;
        entry.dependencies  = s.dependencies;
        entry.blob          = cache_file;
        store(make_stage_key(variant_key, s.stage), std::move(entry));
        if (s.stage == requested_stage)
        {
            out = shader;
        }
    }

    return out != nullptr;
}

// ---------------------------------------------------------------------------

void ShaderCache::remove(const Path& source_path)
{
    GRI* gri = RenderSystem::get_gri();

    {
        UniqueLock<SharedMutex> lock(m_mutex);
        for (auto it = m_memory.begin(); it != m_memory.end();)
        {
            if (it->second.request.source_path != source_path)
            {
                ++it;
                continue;
            }
            if (gri)
            {
                gri->invalidate_compiled_shader(it->second.bytecode_hash);
            }
            it = m_memory.erase(it);
        }
        std::erase_if(m_errors, [&](const auto& pair) { return pair.second.request.source_path == source_path; });
        ++m_generation;
    }
    {
        UniqueLock<Mutex> lock(m_pending_mutex);
        m_failed.clear();
    }

    // Blobs are named <stem>_<8 hex digits>.igsh, which also covers variants not loaded this run.
    const String    prefix = source_path.stem().string() + "_";
    std::error_code ec;
    Vector<Path>    stale;
    for (const auto& file : Filesystem::directory_iterator(root_for(source_path, false), ec))
    {
        const Path&  path = file.path();
        const String stem = path.stem().string();
        if (path.extension() == ".igsh" && stem.size() == prefix.size() + 8 &&
            stem.compare(0, prefix.size(), prefix) == 0 &&
            stem.find_first_not_of("0123456789abcdef", prefix.size()) == String::npos)
        {
            stale.push_back(path);
        }
    }
    for (const Path& path : stale)
    {
        Filesystem::remove(path, ec);
    }
}

void ShaderCache::clear_memory()
{
    {
        UniqueLock<SharedMutex> lock(m_mutex);
        m_memory.clear();
        m_errors.clear();
        ++m_generation;
    }
    UniqueLock<Mutex> lock(m_pending_mutex);
    m_failed.clear();
}

uint32_t ShaderCache::clear_disk_cache()
{
    if (!can_clear_disk_cache())
    {
        return 0;
    }
    std::error_code ec;
    Vector<Path>    blobs;
    for (const auto& file : Filesystem::directory_iterator(m_cache_root, ec))
    {
        if (file.path().extension() == ".igsh")
        {
            blobs.push_back(file.path());
        }
    }
    uint32_t removed = 0;
    for (const Path& path : blobs)
    {
        removed += Filesystem::remove(path, ec) ? 1 : 0;
    }
    ++m_generation;
    return removed;
}

// Changes when an include next to the source or in the engine is edited, which is what a failed compile waits for.
uint64_t ShaderCache::failure_stamp(uint64_t variant_hash, const Path& source_path) const
{
    constexpr uint64_t k_prime = 1099511628211ULL;
    uint64_t           stamp   = variant_hash;
    for (const Path& dir : {source_path.parent_path() / "include", m_engine_include_dir})
    {
        std::error_code ec;
        for (const auto& file : Filesystem::directory_iterator(dir, ec))
        {
            stamp = (stamp ^ hash_content(file.path())) * k_prime;
        }
    }
    return stamp;
}

// ---------------------------------------------------------------------------

void ShaderCache::set_composition(Vector<Pair<String, String>> composition)
{
    UniqueLock<SharedMutex> lock(m_mutex);
    m_composition = std::move(composition);
}

ShaderCache::Request ShaderCache::composed(Request request) const
{
    SharedLock<SharedMutex> lock(m_mutex);
    request.opts.defines.insert(request.opts.defines.end(), m_composition.begin(), m_composition.end());
    return request;
}

SharedPtr<RenderShader> ShaderCache::get_or_compile(const Path& source_path, GRIShaderStage stage,
                                                    const ShaderCompilerOptions& opts)
{
    return get_shader(composed({source_path, {}, false, opts}), stage);
}

SharedPtr<RenderShader> ShaderCache::get_or_compile(const String& source_text, const String& virtual_name,
                                                    GRIShaderStage stage, const ShaderCompilerOptions& opts)
{
    return get_shader(composed({Path(virtual_name), source_text, true, opts}), stage);
}

SharedPtr<RenderShader> ShaderCache::get_paged_shadow_variant(const RenderShader& shader)
{
    Request request;
    bool    found = false;
    {
        SharedLock lock(m_mutex);
        for (const auto& [key, entry] : m_memory)
        {
            if (entry.shader.get() == &shader)
            {
                request = entry.request;
                found   = true;
                break;
            }
        }
    }
    if (!found)
    {
        return nullptr;
    }
    String source = request.inline_source;
    if (!request.is_inline)
    {
        std::ifstream file(request.source_path);
        Stringstream  text;
        text << file.rdbuf();
        source = text.str();
    }

    static const std::regex k_position(R"(float4\s+(\w+)\s*:\s*SV_POSITION)", std::regex::icase);
    static const std::regex k_main(R"(VertexOut\s+VSMain\s*\(\s*(\w+)\s+\w+\s*,\s*uint\s+\w+\s*:\s*SV_InstanceID)");
    std::smatch             position, main;
    if (!std::regex_search(source, position, k_position) || !std::regex_search(source, main, k_main))
    {
        IG_CORE_WARN("ShaderCache: '{}' casts no paged shadows: it needs `VertexOut VSMain(<input>, uint : "
                     "SV_InstanceID)`",
                     request.source_path.string());
        return nullptr;
    }

    // The member may sit after other declarations of the same name, so VertexOut's own is the one looked for.
    const size_t      at = source.find("struct VertexOut");
    std::smatch       own;
    const std::string tail = at == String::npos ? source : source.substr(at);
    if (!std::regex_search(tail, own, k_position))
    {
        return nullptr;
    }

    String wrapped =
        "#define VSMain ig_material_vs\n" + source + "\n#undef VSMain\n" + "#include \"ShadowPagePlace.hlsl\"\n" +
        "PagedOut VSMain(" + main[1].str() +
        " input, uint id : SV_InstanceID)\n{\n    PagedOut o;\n    o.material = ig_material_vs(input, id);\n"
        "    PagedPosition placed = ig_place(o.material." +
        own[1].str() + ", id);\n    o.material." + own[1].str() +
        " = placed.position;\n    o.clip = placed.clip;\n    return o;\n}\n";

    ShaderCompilerOptions opts = request.opts;
    if (!request.is_inline)
    {
        opts.include_dirs.push_back(request.source_path.parent_path());
    }
    return get_shader({Path(request.source_path.string() + ".paged"), std::move(wrapped), true, std::move(opts)},
                      GRIShaderStage::Vertex);
}

SharedPtr<RenderShader> ShaderCache::get_or_compile_async(const Path& source_path, GRIShaderStage stage,
                                                          const ShaderCompilerOptions& opts)
{
    return get_shader_async(composed({source_path, {}, false, opts}), stage);
}

SharedPtr<RenderShader> ShaderCache::get_or_compile_async(const String& source_text, const String& virtual_name,
                                                          GRIShaderStage stage, const ShaderCompilerOptions& opts)
{
    return get_shader_async(composed({Path(virtual_name), source_text, true, opts}), stage);
}

SharedPtr<RenderShader> ShaderCache::get_shader(const Request& request, GRIShaderStage stage)
{
    const uint64_t variant_hash = variant_hash_of(request);
    const uint64_t variant_key  = variant_key_of(request);
    const uint64_t stage_key    = make_stage_key(variant_key, stage);

    if (SharedPtr<RenderShader> current = find_current(stage_key, variant_hash))
    {
        return current;
    }

    const Path              cache_file = cache_file_for(variant_key, request, stage);
    SharedPtr<RenderShader> shader;
    if (try_load_disk(cache_file, variant_hash, stage_key, request, shader) ||
        (!m_engine_cache_root.empty() && m_engine_cache_root != m_cache_root &&
         try_load_disk(m_engine_cache_root / cache_file.filename(), variant_hash, stage_key, request, shader)))
    {
        return shader;
    }

    if (!compile_and_store(request, stage, shader))
    {
        return find_last_good(stage_key);
    }

    return shader;
}

SharedPtr<RenderShader> ShaderCache::get_shader_async(const Request& request, GRIShaderStage stage)
{
    const uint64_t variant_hash = variant_hash_of(request);
    const uint64_t variant_key  = variant_key_of(request);
    const uint64_t stage_key    = make_stage_key(variant_key, stage);

    if (SharedPtr<RenderShader> current = find_current(stage_key, variant_hash))
    {
        return current;
    }

    UniqueLock<Mutex> plock(m_pending_mutex);
    if (auto pit = m_pending.find(variant_key); pit != m_pending.end())
    {
        if (pit->second.result.wait_for(std::chrono::nanoseconds(0)) != FutureStatus::ready)
        {
            return nullptr;
        }
        const bool succeeded = pit->second.result.get();
        m_pending.erase(pit);
        if (!succeeded)
        {
            m_failed[variant_key] = failure_stamp(variant_hash, request.source_path);
        }
        return find_last_good(stage_key);
    }

    if (SharedPtr<RenderShader> current = find_current(stage_key, variant_hash))
    {
        return current;
    }

    if (auto failed = m_failed.find(variant_key); failed != m_failed.end())
    {
        if (failed->second == failure_stamp(variant_hash, request.source_path))
        {
            return find_last_good(stage_key);
        }
        m_failed.erase(failed);
    }

    auto task = [this, request, stage]() -> bool
    {
        try
        {
            SharedPtr<RenderShader> dummy;
            return compile_and_store(request, stage, dummy);
        }
        catch (...)
        {
            IG_CORE_ERROR("ShaderCache: async compile threw unexpectedly for '{}'", request.source_path.string());
            return false;
        }
    };
    m_pending.emplace(variant_key, Pending{std::async(std::launch::async, task), request, stage});
    ++m_generation;

    return nullptr;
}

// ---------------------------------------------------------------------------

Vector<ShaderRecord> ShaderCache::records() const
{
    UnorderedMap<uint64_t, Pair<Request, GRIShaderStage>> compiling;
    {
        UniqueLock<Mutex> lock(m_pending_mutex);
        for (const auto& [key, pending] : m_pending)
        {
            if (pending.result.wait_for(std::chrono::nanoseconds(0)) != FutureStatus::ready)
            {
                compiling.emplace(key, Pair<Request, GRIShaderStage>{pending.request, pending.stage});
            }
        }
    }

    Vector<ShaderRecord>       out;
    UnorderedMap<String, bool> seen_blobs;

    const auto blob_size = [](const Path& path)
    {
        std::error_code ec;
        const uint64_t  size = Filesystem::file_size(path, ec);
        return ec ? 0 : size;
    };
    const auto changed_of = [](const Vector<ShaderDependency>& dependencies)
    {
        Vector<Path> changed;
        for (const auto& d : dependencies)
        {
            if (hash_content(d.path) != d.content_hash)
            {
                changed.push_back(d.path);
            }
        }
        return changed;
    };
    const auto base_record = [](const Request& request, GRIShaderStage stage)
    {
        ShaderRecord record;
        record.source_path = request.source_path;
        record.is_inline   = request.is_inline;
        record.stage       = stage;
        record.defines     = request.opts.defines;
        record.loaded      = true;
        return record;
    };

    {
        SharedLock<SharedMutex>      lock(m_mutex);
        UnorderedMap<uint64_t, bool> listed_variants;
        for (const auto& [key, entry] : m_memory)
        {
            const uint64_t variant_key = variant_key_of(entry.request);
            const Path     cache_file  = cache_file_for(variant_key, entry.request, entry.stage);
            seen_blobs.emplace(cache_file.filename().string(), true);
            listed_variants.emplace(variant_key, true);

            ShaderRecord record         = base_record(entry.request, entry.stage);
            record.origin               = entry.origin;
            record.bytecode_hash        = entry.bytecode_hash;
            record.dependencies         = entry.dependencies;
            record.disk_size            = blob_size(entry.blob);
            record.changed_dependencies = changed_of(entry.dependencies);
            const bool source_changed =
                !entry.request.is_inline && variant_hash_of(entry.request) != entry.variant_hash;
            if (source_changed || !record.changed_dependencies.empty())
            {
                record.state = ShaderState::Stale;
            }
            if (auto error = m_errors.find(variant_key); error != m_errors.end())
            {
                record.state      = ShaderState::Failed;
                record.last_error = error->second.error;
            }
            if (compiling.contains(variant_key))
            {
                record.state = ShaderState::Compiling;
            }
            out.push_back(std::move(record));
        }

        for (const auto& [variant_key, failure] : m_errors)
        {
            if (listed_variants.contains(variant_key))
            {
                continue;
            }
            ShaderRecord record = base_record(failure.request, failure.stage);
            record.state        = compiling.contains(variant_key) ? ShaderState::Compiling : ShaderState::Failed;
            record.last_error   = failure.error;
            listed_variants.emplace(variant_key, true);
            out.push_back(std::move(record));
        }

        for (const auto& [variant_key, request] : compiling)
        {
            if (!listed_variants.contains(variant_key))
            {
                ShaderRecord record = base_record(request.first, request.second);
                record.state        = ShaderState::Compiling;
                out.push_back(std::move(record));
            }
        }
    }

    for (const Path& dir : {m_cache_root, m_engine_cache_root})
    {
        std::error_code ec;
        for (const auto& file : Filesystem::directory_iterator(dir, ec))
        {
            const Path& path = file.path();
            ShaderBlob  blob;
            if (path.extension() != ".igsh" || seen_blobs.contains(path.filename().string()) || !read_blob(path, blob))
            {
                continue;
            }
            seen_blobs.emplace(path.filename().string(), true);

            ShaderRecord record;
            record.source_path = blob.source_path;
            record.is_inline   = blob.is_inline;
            record.stage       = blob.stage.stage;
            record.defines     = blob.defines;
            record.origin =
                can_clear_disk_cache() && dir == m_cache_root ? ShaderOrigin::ProjectCache : ShaderOrigin::EngineCache;
            record.bytecode_hash        = hash_bytecode(blob.stage.bytecode);
            record.changed_dependencies = changed_of(blob.stage.dependencies);
            record.dependencies         = std::move(blob.stage.dependencies);
            record.disk_size            = blob_size(path);
            const bool source_changed =
                !blob.is_inline && mix_defines(hash_content(blob.source_path), blob.defines) != blob.variant_hash;
            if (source_changed || !record.changed_dependencies.empty())
            {
                record.state = ShaderState::Stale;
            }
            out.push_back(std::move(record));
        }
    }

    // What the modules add to every shader says nothing about one of them.
    SharedLock<SharedMutex> composition_lock(m_mutex);
    for (ShaderRecord& record : out)
    {
        std::erase_if(record.defines,
                      [&](const Pair<String, String>& define)
                      {
                          return std::any_of(m_composition.begin(), m_composition.end(),
                                             [&](const auto& added) { return added.first == define.first; });
                      });
    }
    return out;
}

// ---------------------------------------------------------------------------

void ShaderCache::PendingRecompile::exchange()
{
    for (Swap& swap : m_swaps)
    {
        swap.target->exchange(swap.shader, swap.reflection);
    }
}

Vector<const RenderShader*> ShaderCache::PendingRecompile::shaders() const
{
    Vector<const RenderShader*> out;
    out.reserve(m_swaps.size());
    for (const Swap& swap : m_swaps)
    {
        out.push_back(swap.target.get());
    }
    return out;
}

ShaderCache::PendingRecompile ShaderCache::prepare_recompile(const Path& source_path)
{
    struct Variant
    {
        Request        request;
        GRIShaderStage stage = GRIShaderStage::Vertex;
    };

    UnorderedMap<uint64_t, Variant>    variants;
    UnorderedMap<uint64_t, CacheEntry> loaded;
    {
        SharedLock<SharedMutex> lock(m_mutex);
        for (const auto& [key, entry] : m_memory)
        {
            if (entry.request.source_path == source_path)
            {
                variants.emplace(variant_key_of(entry.request), Variant{entry.request, entry.stage});
                loaded.emplace(key, entry);
            }
        }
        for (const auto& [variant_key, failure] : m_errors)
        {
            if (failure.request.source_path == source_path)
            {
                variants.emplace(variant_key, Variant{failure.request, failure.stage});
            }
        }
    }

    PendingRecompile pending;
    for (const auto& [variant_key, variant] : variants)
    {
        const uint64_t            variant_hash = variant_hash_of(variant.request);
        Vector<ShaderStageOutput> stages;
        String                    error;
        if (!compile(variant.request, stages, error))
        {
            IG_CORE_ERROR("ShaderCache: recompile failed for '{}', keeping the old shader", source_path.string());
            record_failure(variant.request, variant.stage, error);
            return {};
        }

        for (auto& s : stages)
        {
            SharedPtr<RenderShader> compiled = make_render_shader(s);
            if (!compiled)
            {
                record_failure(variant.request, s.stage, "the driver rejected the compiled shader");
                return {};
            }

            PendingRecompile::Staged staged;
            staged.key = make_stage_key(variant_key, s.stage);
            if (auto it = loaded.find(staged.key); it != loaded.end())
            {
                String binding;
                if (introduces_binding(s.reflection, it->second.baseline, binding))
                {
                    record_failure(variant.request, s.stage,
                                   "adds binding '" + binding + "', which needs a restart to apply");
                    return {};
                }
                staged.entry = it->second;
                pending.m_swaps.push_back({staged.entry.shader, compiled->get_shader_ptr(), s.reflection});
                for (const auto& retired : staged.entry.retired)
                {
                    pending.m_swaps.push_back({retired, compiled->get_shader_ptr(), s.reflection});
                }
            }
            else
            {
                staged.entry.request  = variant.request;
                staged.entry.stage    = s.stage;
                staged.entry.shader   = compiled;
                staged.entry.baseline = s.reflection;
            }
            staged.entry.variant_hash  = variant_hash;
            staged.entry.bytecode_hash = hash_bytecode(s.bytecode);
            staged.entry.dependencies  = s.dependencies;
            staged.entry.origin        = ShaderOrigin::Compiled;
            staged.output              = std::move(s);
            pending.m_staged.push_back(std::move(staged));
        }
    }

    pending.m_ok = !pending.m_staged.empty();
    return pending;
}

void ShaderCache::commit(PendingRecompile& pending)
{
    for (auto& staged : pending.m_staged)
    {
        const uint64_t variant_key = variant_key_of(staged.entry.request);
        const Path     cache_file  = cache_file_for(variant_key, staged.entry.request, staged.entry.stage);
        if (!write_disk(cache_file, staged.entry.variant_hash, staged.entry.request, staged.output))
        {
            IG_CORE_WARN("ShaderCache: failed to write cache for '{}'", staged.entry.request.source_path.string());
        }

        staged.entry.blob = cache_file;
        UniqueLock<SharedMutex> lock(m_mutex);
        m_errors.erase(variant_key);
        m_memory[staged.key] = std::move(staged.entry);
    }
    ++m_generation;

    UniqueLock<Mutex> lock(m_pending_mutex);
    m_failed.clear();
}

void ShaderCache::reject(const Path& source_path, const String& error)
{
    UniqueLock<SharedMutex> lock(m_mutex);
    for (const auto& [key, entry] : m_memory)
    {
        if (entry.request.source_path == source_path)
        {
            m_errors[variant_key_of(entry.request)] = {entry.request, entry.stage, error};
        }
    }
    ++m_generation;
}

} // namespace Ignis
