#include "igpch.h"
#include "Contexts.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

SharedPtr<ComputePipelineEntry> PipelineContext::compute(const char* file, const char* entry) const
{
    ShaderCompilerOptions opts;
    opts.stages[0]                 = {GRIShaderStage::Compute, entry};
    opts.count                     = 1;
    SharedPtr<RenderShader> shader = ShaderCache::get().get_or_compile(shaders / file, GRIShaderStage::Compute, opts);
    return shader ? Renderer::get_material_factory().get_or_create_compute(shader) : nullptr;
}

SharedPtr<Material> PipelineContext::fullscreen(const char* file, const ShaderCompilerOptions& options,
                                                const RenderTargetLayout& targets) const
{
    const Path              source = shaders / file;
    SharedPtr<RenderShader> vs     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex, options);
    SharedPtr<RenderShader> ps     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel, options);
    if (!vs || !ps)
    {
        return nullptr;
    }
    GRIDepthStencilDesc depth;
    depth.depth_test  = false;
    depth.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode = GRICullMode::None;
    return Renderer::get_material_factory().get_or_create(vs, ps, "", targets, depth, raster, {});
}

} // namespace Ignis
