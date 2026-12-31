#pragma once

#include "ShaderTarget.h"
#include "RenderShader.h"
#include "ShaderCompiler.h"

namespace Ignis
{
enum class ShaderOrigin : uint8_t
{
    Compiled,
    ProjectCache,
    EngineCache,
};

enum class ShaderState : uint8_t
{
    Ready,
    Compiling,
    Failed,
    Stale,
};

struct ShaderRecord
{
    Path                         source_path;
    GRIShaderStage               stage = GRIShaderStage::Vertex;
    Vector<Pair<String, String>> defines;
    ShaderOrigin                 origin        = ShaderOrigin::Compiled;
    ShaderState                  state         = ShaderState::Ready;
    uint64_t                     bytecode_hash = 0;
    Vector<ShaderDependency>     dependencies;
    Vector<Path>                 changed_dependencies;
    uint64_t                     disk_size = 0;
    String                       last_error;
    bool                         loaded    = false; // false for blobs that are only on disk
    bool                         is_inline = false;
};

class ShaderCache
{
private:
    // Everything needed to compile a variant again.
    struct Request
    {
        Path                  source_path;
        String                inline_source;
        bool                  is_inline = false;
        ShaderCompilerOptions opts;
    };

    struct CacheEntry
    {
        Request                         request;
        GRIShaderStage                  stage         = GRIShaderStage::Vertex;
        uint64_t                        variant_hash  = 0;
        uint64_t                        bytecode_hash = 0; // fnv1a of the backend bytecode
        SharedPtr<RenderShader>         shader;
        Vector<SharedPtr<RenderShader>> retired; // replaced by a newer compile but possibly still in use
        Vector<ShaderDependency>        dependencies;
        ShaderOrigin                    origin = ShaderOrigin::Compiled;
        Path                            blob;
        ShaderReflection                baseline; // bindings the CPU side was built against
    };

public:
    // New code for a source, compiled but not yet applied.
    class PendingRecompile
    {
    public:
        bool ok() const
        {
            return m_ok;
        }
        // Swaps the new code into the live shaders; calling it again restores the old code.
        void                        exchange();
        Vector<const RenderShader*> shaders() const;

    private:
        friend class ShaderCache;

        struct Swap
        {
            SharedPtr<RenderShader> target;
            GRIShaderPtr            shader;
            ShaderReflection        reflection;
        };
        struct Staged
        {
            uint64_t          key = 0;
            CacheEntry        entry;
            ShaderStageOutput output;
        };

        bool           m_ok = false;
        Vector<Swap>   m_swaps;
        Vector<Staged> m_staged;
    };

    static ShaderCache& get()
    {
        static ShaderCache instance;
        return instance;
    }

    void set_cache_root(const Path& dir);
    void set_engine_cache_root(const Path& dir);
    void set_engine_include_dir(const Path& dir);
    // Defines added to every shader asked for from now on: what the renderer modules compose shaders from.
    void set_composition(Vector<Pair<String, String>> composition);
    // Shaders under these directories are project independent and always cache in the engine cache root.
    void        add_engine_source_dir(const Path& dir);
    const Path& cache_root() const
    {
        return m_cache_root;
    }

    SharedPtr<RenderShader> get_or_compile(const Path& source_path, GRIShaderStage stage,
                                           const ShaderCompilerOptions& opts = {});
    SharedPtr<RenderShader> get_or_compile(const String& source_text, const String& virtual_name, GRIShaderStage stage,
                                           const ShaderCompilerOptions& opts = {});

    SharedPtr<RenderShader> get_or_compile_async(const Path& source_path, GRIShaderStage stage,
                                                 const ShaderCompilerOptions& opts = {});
    SharedPtr<RenderShader> get_or_compile_async(const String& source_text, const String& virtual_name,
                                                 GRIShaderStage stage, const ShaderCompilerOptions& opts = {});

    const Path& engine_cache_root() const
    {
        return m_engine_cache_root;
    }

    // The vertex shader made to draw into shadow pages, by wrapping its source; null, after logging why, when the
    // source cannot be read for it.
    SharedPtr<RenderShader> get_paged_shadow_variant(const RenderShader& shader);

    // Drops every stage and define variant of a source, in memory and on disk.
    void remove(const Path& source_path);
    // True while the last compile of some variant of this source failed.
    bool has_error(const Path& source_path) const;
    // Forgets the loaded shaders but keeps the disk cache.
    void clear_memory();

    // Loaded shaders, failed compiles and blobs on disk. Hashes files, so do not call it every frame.
    Vector<ShaderRecord> records() const;
    // Bumped whenever the set of loaded shaders or errors changes.
    uint64_t generation() const
    {
        return m_generation.load();
    }

    // Recompiling is two steps so the caller can rebuild pipelines before anything is kept.
    PendingRecompile prepare_recompile(const Path& source_path);
    void             commit(PendingRecompile& pending);
    void             reject(const Path& source_path, const String& error);

    bool can_clear_disk_cache() const
    {
        return !m_engine_cache_root.empty() && m_cache_root != m_engine_cache_root;
    }
    // Deletes the project cache; never the engine cache. Returns the number of blobs removed.
    uint32_t clear_disk_cache();

private:
    ShaderCache()
        : m_cache_root("shadercache")
    {
    }

    struct Failure
    {
        Request        request;
        GRIShaderStage stage = GRIShaderStage::Vertex;
        String         error;
    };

    struct Pending
    {
        Future<bool>   result;
        Request        request;
        GRIShaderStage stage = GRIShaderStage::Vertex;
    };

    Path                               m_cache_root;
    Path                               m_engine_cache_root;
    Path                               m_engine_include_dir;
    Vector<Pair<String, String>>       m_composition;
    Vector<Path>                       m_engine_source_dirs;
    mutable SharedMutex                m_mutex;
    UnorderedMap<uint64_t, CacheEntry> m_memory;
    UnorderedMap<uint64_t, Failure>    m_errors; // by variant key
    mutable Mutex                      m_pending_mutex;
    UnorderedMap<uint64_t, Pending>    m_pending;
    // Async compiles that failed, by variant key, holding the stamp of the sources they failed on.
    UnorderedMap<uint64_t, uint64_t> m_failed;
    Atomic<uint64_t>                 m_generation{0};

    const Path& root_for(const Path& source_path, bool is_inline) const;
    Path        cache_file_for(uint64_t variant_key, const Request& request, GRIShaderStage stage) const;

    static uint64_t                hash_path(const Path& p);
    static uint64_t                hash_content(const Path& p);
    static uint64_t                make_stage_key(uint64_t variant_key, GRIShaderStage stage);
    static uint64_t                mix_defines(uint64_t base, const Vector<Pair<String, String>>& defines);
    static uint64_t                variant_key_of(const Request& request);
    static uint64_t                variant_hash_of(const Request& request);
    static ShaderTarget            detect_target();
    static SharedPtr<RenderShader> make_render_shader(const ShaderStageOutput& stage);
    static bool                    dependencies_current(const Vector<ShaderDependency>& dependencies);
    static void                    hash_dependencies(Vector<ShaderStageOutput>& stages);

    Request                 composed(Request request) const;
    SharedPtr<RenderShader> get_shader(const Request& request, GRIShaderStage stage);
    SharedPtr<RenderShader> get_shader_async(const Request& request, GRIShaderStage stage);
    SharedPtr<RenderShader> find_current(uint64_t stage_key, uint64_t variant_hash) const;
    SharedPtr<RenderShader> find_last_good(uint64_t stage_key) const;

    bool     try_load_disk(const Path& cache_file, uint64_t variant_hash, uint64_t stage_key, const Request& request,
                           SharedPtr<RenderShader>& out);
    bool     compile(const Request& request, Vector<ShaderStageOutput>& out_stages, String& out_error) const;
    bool     compile_and_store(const Request& request, GRIShaderStage requested_stage, SharedPtr<RenderShader>& out);
    void     store(uint64_t stage_key, CacheEntry entry);
    void     record_failure(const Request& request, GRIShaderStage stage, const String& error);
    bool     write_disk(const Path& cache_file, uint64_t variant_hash, const Request& request,
                        const ShaderStageOutput& stage) const;
    uint64_t failure_stamp(uint64_t variant_hash, const Path& source_path) const;
};

} // namespace Ignis
