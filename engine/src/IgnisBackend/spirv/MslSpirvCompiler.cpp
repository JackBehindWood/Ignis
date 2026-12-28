#include "igpch.h"
#include "MslSpirvCompiler.h"
#include "SpirvUtils.h"
#include "Ignis/Core/Shell.h"

#include <spirv_cross.hpp>
#include <spirv_msl.hpp>

namespace Ignis
{
namespace
{

static bool run_xcrun(const String& cmd, String& diagnostics)
{
    String    output;
    const int rc = Shell::exec(cmd, &output);
    if (rc != 0 && !output.empty())
    {
        IG_CORE_ERROR("MslSpirvCompiler: xcrun output:\n{}", output);
        diagnostics += output;
    }
#ifdef IG_DEBUG
    else if (!output.empty())
    {
        IG_CORE_TRACE("MslSpirvCompiler: xcrun output:\n{}", output);
    }
#endif
    return rc == 0;
}

// Samplers baked into the shader, so no pass has to bind them.
static void remap_static_samplers(spirv_cross::CompilerMSL& msl, const spirv_cross::ShaderResources& resources)
{
    for (const auto& resource : resources.separate_samplers)
    {
        const bool is_material = resource.name == "g_material_sampler";
        const bool is_shadow   = resource.name == "g_shadow_sampler";
        if (!is_material && !is_shadow && resource.name != "g_ibl_sampler" && resource.name != "g_history_sampler" &&
            resource.name != "g_post_sampler")
        {
            continue;
        }

        const spirv_cross::MSLSamplerAddress address =
            is_material ? spirv_cross::MSL_SAMPLER_ADDRESS_REPEAT : spirv_cross::MSL_SAMPLER_ADDRESS_CLAMP_TO_EDGE;

        spirv_cross::MSLConstexprSampler sampler;
        sampler.min_filter = spirv_cross::MSL_SAMPLER_FILTER_LINEAR;
        sampler.mag_filter = spirv_cross::MSL_SAMPLER_FILTER_LINEAR;
        sampler.mip_filter = spirv_cross::MSL_SAMPLER_MIP_FILTER_LINEAR;
        sampler.s_address  = address;
        sampler.t_address  = address;
        sampler.r_address  = address;
        if (is_material)
        {
            sampler.anisotropy_enable = true;
            sampler.max_anisotropy    = 8;
        }
        if (is_shadow)
        {
            sampler.mip_filter     = spirv_cross::MSL_SAMPLER_MIP_FILTER_NONE;
            sampler.compare_enable = true;
            sampler.compare_func   = spirv_cross::MSL_SAMPLER_COMPARE_FUNC_LESS_EQUAL;
        }
        msl.remap_constexpr_sampler(resource.id, sampler);
    }
}

// One override per (set, binding): HLSL numbers t#, s# and b# separately, and SPIRV-Cross keys overrides
// on the pair, so a second override for the same pair would replace the first.
static void add_resource_bindings(spirv_cross::CompilerMSL& msl, const spirv_cross::ShaderResources& resources,
                                  spv::ExecutionModel exec_model)
{
    UnorderedMap<uint64_t, spirv_cross::MSLResourceBinding> bindings;

    auto binding_for = [&](const spirv_cross::Resource& resource) -> spirv_cross::MSLResourceBinding&
    {
        const uint32_t desc_set = msl.get_decoration(resource.id, spv::DecorationDescriptorSet);
        const uint32_t binding  = msl.get_decoration(resource.id, spv::DecorationBinding);

        spirv_cross::MSLResourceBinding& msl_binding = bindings[(static_cast<uint64_t>(desc_set) << 32) | binding];
        msl_binding.stage                            = exec_model;
        msl_binding.desc_set                         = desc_set;
        msl_binding.binding                          = binding;
        return msl_binding;
    };

    // Buffers use the descriptor set as the Metal buffer index, so callers select a slot with register space<N>.
    for (const auto* buffers : {&resources.uniform_buffers, &resources.storage_buffers})
    {
        for (const auto& resource : *buffers)
        {
            auto& msl_binding      = binding_for(resource);
            msl_binding.msl_buffer = msl_binding.desc_set;
        }
    }

    for (const auto* images : {&resources.storage_images, &resources.separate_images})
    {
        for (const auto& resource : *images)
        {
            auto& msl_binding       = binding_for(resource);
            msl_binding.msl_texture = msl_binding.binding;
        }
    }

    for (const auto& resource : resources.separate_samplers)
    {
        auto& msl_binding       = binding_for(resource);
        msl_binding.msl_sampler = msl_binding.binding;
    }

    for (const auto& [key, msl_binding] : bindings)
    {
        msl.add_msl_resource_binding(msl_binding);
    }
}

// Only sets holding an unbounded array use an argument buffer; all others match the CPU-side slot bindings.
static void select_argument_buffers(spirv_cross::CompilerMSL& msl, const spirv_cross::ShaderResources& resources)
{
    UnorderedSet<uint32_t> bindless_sets;
    for (const auto& resource : resources.separate_images)
    {
        const auto& type = msl.get_type(resource.type_id);
        if (!type.array.empty() && type.array[0] == 0)
        {
            bindless_sets.insert(msl.get_decoration(resource.id, spv::DecorationDescriptorSet));
        }
    }

    for (uint32_t set = 0; set < 32; ++set)
    {
        if (bindless_sets.count(set))
        {
            msl.set_argument_buffer_device_address_space(set, true);
        }
        else
        {
            msl.add_discrete_descriptor_set(set);
        }
    }
}

// Apply binding overrides, set MSL options, and compile.
// Called by both the standard and link-aware paths to avoid duplication.
static String apply_bindings_and_compile(spirv_cross::CompilerMSL& msl, const MslCompileOptions& options,
                                         spv::ExecutionModel exec_model, String& diagnostics)
{
    spirv_cross::ShaderResources resources = msl.get_shader_resources();

    add_resource_bindings(msl, resources, exec_model);
    remap_static_samplers(msl, resources);

    spirv_cross::CompilerMSL::Options opts;
    opts.platform = (options.platform == MslCompileOptions::Platform::iOS) ? spirv_cross::CompilerMSL::Options::iOS
                                                                           : spirv_cross::CompilerMSL::Options::macOS;
    opts.msl_version           = options.msl_version;
    opts.argument_buffers      = true;
    opts.argument_buffers_tier = spirv_cross::CompilerMSL::Options::ArgumentBuffersTier::Tier2;
    msl.set_msl_options(opts);

    select_argument_buffers(msl, resources);

    try
    {
        return msl.compile();
    }
    catch (const std::exception& e)
    {
        IG_CORE_ERROR("MslSpirvCompiler: SPIRV-Cross error: {}", e.what());
        diagnostics += e.what();
        return {};
    }
}

} // anonymous namespace

// -------------------------------------------------------------------------

String MslSpirvCompiler::compile_from_target(const uint32_t* spirv, uint32_t word_count, spv::ExecutionModel exec_model)
{
    spirv_cross::CompilerMSL msl(spirv, word_count);
    return apply_bindings_and_compile(msl, m_options, exec_model, m_diagnostics);
}

// -------------------------------------------------------------------------

Vector<uint8_t> MslSpirvCompiler::msl_to_metallib(const String& msl)
{
    const String uid        = to_string(reinterpret_cast<uintptr_t>(msl.data()));
    const Path   metal_path = Path("/tmp") / ("ig_" + uid + ".metal");
    const Path   air_path   = Path("/tmp") / ("ig_" + uid + ".air");
    const Path   lib_path   = Path("/tmp") / ("ig_" + uid + ".metallib");

#ifdef IG_DEBUG
    IG_CORE_TRACE("MslSpirvCompiler: temp .metal source: {}", metal_path.string());
#endif

    {
        BinaryWriter writer(metal_path);
        if (!writer.is_open())
        {
            IG_CORE_ERROR("MslSpirvCompiler: failed to write temp .metal file");
            return {};
        }
        writer.write_bytes(msl.data(), msl.size());
    }

    const String metal_cmd = "xcrun -sdk macosx metal -c -o " + air_path.string() + " " + metal_path.string();
    if (!run_xcrun(metal_cmd, m_diagnostics))
    {
        IG_CORE_ERROR("MslSpirvCompiler: xcrun metal failed");
        Filesystem::remove(metal_path);
        return {};
    }

    const String lib_cmd = "xcrun -sdk macosx metallib -o " + lib_path.string() + " " + air_path.string();
    if (!run_xcrun(lib_cmd, m_diagnostics))
    {
        IG_CORE_ERROR("MslSpirvCompiler: xcrun metallib failed");
        Filesystem::remove(metal_path);
        Filesystem::remove(air_path);
        return {};
    }

    Vector<uint8_t> bytes;
    {
        BinaryReader reader(lib_path);
        if (reader.is_open())
        {
            const size_t size = reader.get_size();
            bytes.resize(size);
            reader.read_bytes(bytes.data(), size);
        }
    }

#ifndef IG_DEBUG
    Filesystem::remove(metal_path);
#endif
    Filesystem::remove(air_path);
    Filesystem::remove(lib_path);

    return bytes;
}

// -------------------------------------------------------------------------

Vector<uint8_t> MslSpirvCompiler::compile_to_backend(const uint32_t* spirv, uint32_t word_count,
                                                     spv::ExecutionModel exec_model)
{
    const String msl = compile_from_target(spirv, word_count, exec_model);
    if (msl.empty())
    {
        return {};
    }
    return msl_to_metallib(msl);
}

} // namespace Ignis
