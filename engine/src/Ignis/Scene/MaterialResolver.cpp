#include "igpch.h"
#include "MaterialResolver.h"

#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetTexture2D.h"
#include "Ignis/Rendering/Renderer.h"
#include "Ignis/Rendering/RenderSystem.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"
#include "Ignis/Rendering/VertexDeclarationRegistry.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/MaterialTextures.h"

namespace Ignis
{

namespace
{

struct MaterialShaders
{
    SharedPtr<RenderShader> vs;
    SharedPtr<RenderShader> ps;
    SharedPtr<RenderShader> depth_ps; // masked materials only
};

uint32_t resolve_texture(AssetID id, MaterialTextureSlot slot, uint32_t fallback)
{
    if (!id)
    {
        return fallback;
    }
    AssetManager&             am    = AssetManager::get();
    SharedPtr<AssetTexture2D> asset = am.get_asset_as<AssetTexture2D>(id);
    if (!asset)
    {
        if (am.get_state(id) == AssetState::Unloaded)
        {
            am.load_deferred(id);
        }
        return fallback;
    }
    const SharedPtr<RenderTexture2D> texture = get_or_upload_texture(id, *asset, colour_space_of(slot));
    return texture ? texture->get_bindless_index() : fallback;
}

// Shaders are only fetched when the pipeline has to be built: looking a file shader up reads its source.
template <typename GetShaders>
SharedPtr<Material> update_or_create(uint64_t key, const MaterialDesc& desc, const GetShaders& get_shaders)
{
    RenderResourceCache&    cache  = Renderer::get_resource_cache();
    const PBRMaterialParams params = build_material_params(desc);
    const bool              masked = desc.alpha_mode == AlphaMode::Mask;
    const bool              blend  = desc.alpha_mode == AlphaMode::Blend;
    const GRICullMode       cull   = desc.two_sided ? GRICullMode::None : GRICullMode::Back;

    if (SharedPtr<Material> existing = cache.find_material(key))
    {
        if (existing->is_masked() == masked && existing->is_transparent() == blend &&
            existing->get_raster_desc().cull_mode == cull)
        {
            if (std::memcmp(&params, &existing->get_pbr_params(), sizeof(PBRMaterialParams)) != 0)
            {
                existing->update_pbr_params(params);
            }
            return existing;
        }
    }

    const MaterialShaders shaders = get_shaders();
    if (!shaders.vs || !shaders.ps || (masked && !shaders.depth_ps) ||
        !VertexDeclarationRegistry::get().find(desc.vertex_layout))
    {
        return nullptr;
    }

    GRIDepthStencilDesc ds;
    GRIRasterDesc       raster;
    raster.cull_mode = cull;
    GRIBlendDesc blend_desc;
    if (blend)
    {
        blend_desc.enable     = true;
        blend_desc.src_factor = GRIBlendFactor::SrcAlpha;
        blend_desc.dst_factor = GRIBlendFactor::InvSrcAlpha;
        blend_desc.blend_op   = GRIBlendOp::Add;
        blend_desc.src_alpha  = GRIBlendFactor::One;
        blend_desc.dst_alpha  = GRIBlendFactor::InvSrcAlpha;
        blend_desc.alpha_op   = GRIBlendOp::Add;
        ds.depth_write        = false;
    }

    GRIBufferDesc buffer_desc;
    buffer_desc.size    = sizeof(PBRMaterialParams);
    buffer_desc.usage   = GRIBufferUsage::UniformBuffer | GRIBufferUsage::Dynamic;
    GRIBufferPtr buffer = RenderSystem::get_gri()->create_buffer(buffer_desc, &params);

    SharedPtr<Material> material = Renderer::get_material_factory().create_with_params(
        shaders.vs, shaders.ps, desc.vertex_layout, GRIPixelFormat::RGBA16Float, Renderer::get_config().depth_format,
        ds, raster, blend_desc, std::move(buffer), params, masked ? shaders.depth_ps : nullptr);
    cache.register_material(key, material);
    return material;
}

} // namespace

MaterialDesc to_material_desc(const MaterialComponent& component)
{
    MaterialDesc desc;
    desc.alpha_mode         = component.alpha_cutoff > 0.0f ? AlphaMode::Mask : AlphaMode::Opaque;
    desc.alpha_cutoff       = component.alpha_cutoff;
    desc.albedo_colour      = component.albedo_colour;
    desc.emissive_colour    = component.emissive_colour;
    desc.emissive_intensity = component.emissive_intensity;
    desc.roughness_factor   = component.roughness_factor;
    desc.metallic_factor    = component.metallic_factor;
    desc.albedo_tex         = component.albedo_tex;
    desc.normal_tex         = component.normal_tex;
    desc.roughness_tex      = component.roughness_tex;
    desc.metallic_tex       = component.metallic_tex;
    desc.ao_tex             = component.ao_tex;
    desc.emissive_tex       = component.emissive_tex;
    return desc;
}

PBRMaterialParams build_material_params(const MaterialDesc& desc)
{
    using Slot                     = MaterialTextureSlot;
    const GlobalEngineCache& gec   = Renderer::get_global_cache();
    const uint32_t           white = gec.get_default_white_idx();
    const uint32_t           black = gec.get_default_black_idx();

    PBRMaterialParams p;
    p.albedo_colour      = Math::srgb_to_linear(desc.albedo_colour);
    p.emissive_colour    = Math::srgb_to_linear(desc.emissive_colour);
    p.alpha_cutoff       = desc.alpha_mode == AlphaMode::Mask ? desc.alpha_cutoff : 0.0f;
    p.emissive_intensity = desc.emissive_intensity;
    p.roughness_factor   = desc.roughness_factor;
    p.metallic_factor    = desc.metallic_factor;
    p.albedo_tex         = resolve_texture(desc.albedo_tex, Slot::Albedo, white);
    p.normal_tex         = resolve_texture(desc.normal_tex, Slot::Normal, gec.get_default_normal_idx());
    p.roughness_tex      = resolve_texture(desc.roughness_tex, Slot::Roughness, white);
    p.metallic_tex       = resolve_texture(desc.metallic_tex, Slot::Metallic, white);
    p.ao_tex             = resolve_texture(desc.ao_tex, Slot::AmbientOcclusion, white);
    p.emissive_tex       = resolve_texture(desc.emissive_tex, Slot::Emissive, black);
    return p;
}

SharedPtr<Material> resolve_inline_material(uint64_t key, const MaterialDesc& desc)
{
    const GlobalEngineCache& gec    = Renderer::get_global_cache();
    const bool               masked = desc.alpha_mode == AlphaMode::Mask;
    return update_or_create(key, desc,
                            [&]
                            {
                                return MaterialShaders{gec.get_pbr_vs(),
                                                       masked ? gec.get_pbr_ps_masked() : gec.get_pbr_ps(),
                                                       masked ? gec.get_pbr_depth_ps() : nullptr};
                            });
}

SharedPtr<Material> resolve_material(AssetID id)
{
    AssetManager&            am    = AssetManager::get();
    SharedPtr<AssetMaterial> asset = am.get_asset_as<AssetMaterial>(id);
    if (!asset)
    {
        if (am.get_state(id) == AssetState::Unloaded)
        {
            am.load_deferred(id);
        }
        return Renderer::get_resource_cache().find_material(static_cast<uint64_t>(id));
    }

    const MaterialDesc& desc   = asset->get_desc();
    const bool          masked = desc.alpha_mode == AlphaMode::Mask;

    const auto compile = [&](GRIShaderStage stage, const Vector<Pair<String, String>>& defines)
    {
        ShaderCompilerOptions opts;
        opts.stages[0] = {stage};
        opts.count     = 1;
        opts.defines   = defines;
        return ShaderCache::get().get_or_compile_async(asset->get_shader_source(), stage, opts);
    };

    const Vector<Pair<String, String>> colour_defines = {{"IG_MASKED", masked ? "1" : "0"}};

    return update_or_create(static_cast<uint64_t>(id), desc,
                            [&]
                            {
                                MaterialShaders shaders;
                                shaders.vs = compile(GRIShaderStage::Vertex, colour_defines);
                                shaders.ps = compile(GRIShaderStage::Pixel, colour_defines);
                                if (masked)
                                {
                                    shaders.depth_ps =
                                        compile(GRIShaderStage::Pixel, {{"IG_MASKED", "1"}, {"IG_DEPTH_ONLY", "1"}});
                                }
                                return shaders;
                            });
}

} // namespace Ignis
