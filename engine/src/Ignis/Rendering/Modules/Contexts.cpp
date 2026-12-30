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

} // namespace Ignis
