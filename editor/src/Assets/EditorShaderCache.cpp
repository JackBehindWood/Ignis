#include "edpch.h"
#include "EditorShaderCache.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

void EditorShaderCache::init(const Path& shaders_root)
{
    m_shaders_root = shaders_root;
    ShaderCache::get().add_engine_source_dir(m_shaders_root);
}

SharedPtr<RenderShader> EditorShaderCache::get_or_compile(const String& filename, GRIShaderStage stage)
{
    return ShaderCache::get().get_or_compile(m_shaders_root / filename, stage);
}

SharedPtr<RenderShader> EditorShaderCache::get_or_compile_path(const Path& full_path, GRIShaderStage stage,
                                                               const Vector<Pair<String, String>>& defines)
{
    ShaderCompilerOptions opts;
    opts.defines = defines;
    return ShaderCache::get().get_or_compile(full_path, stage, opts);
}

SharedPtr<RenderShader> EditorShaderCache::get_or_compile_from_source(const String& virtual_name,
                                                                      const String& hlsl_source, GRIShaderStage stage)
{
    ShaderCompilerOptions opts;
    opts.count           = 2;
    opts.stages[0].stage = GRIShaderStage::Vertex;
    opts.stages[1].stage = GRIShaderStage::Pixel;
    return ShaderCache::get().get_or_compile(hlsl_source, virtual_name, stage, opts);
}

void EditorShaderCache::on_project_opened(const ProjectContext& ctx)
{
    const Path project_shader_cache =
        ctx.in_memory ? ShaderCache::get().engine_cache_root() : (ctx.compiled_cache_abs / "shaders");
    ShaderCache::get().set_cache_root(project_shader_cache);
}

void EditorShaderCache::on_project_closed()
{
    ShaderCache::get().set_cache_root(ShaderCache::get().engine_cache_root());
}

} // namespace Ignis
