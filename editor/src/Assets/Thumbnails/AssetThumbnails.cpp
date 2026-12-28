#include "edpch.h"
#include "Assets/Thumbnails/AssetThumbnails.h"

#include "Assets/EditorAssetManager.h"
#include "Assets/EditorShaderCache.h"
#include "Assets/Thumbnails/ThumbnailRenderer.h"
#include <Ignis/Asset/AssetMaterial.h>
#include <Ignis/Asset/AssetMesh.h>
#include <Ignis/Asset/AssetTexture2D.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Rendering/Resources/MaterialFactory.h>
#include <Ignis/Rendering/Resources/PBRMaterialParams.h>
#include <Ignis/Scene/MaterialResolver.h>
#include <Ignis/Scene/MaterialTextures.h>

namespace Ignis
{

namespace
{

// False when the file cannot be imported, so that it is not tried again.
bool request_load(const Path& path, AssetType type, Thumbnail& thumbnail)
{
    if (!thumbnail.asset)
    {
        thumbnail.asset = EditorAssetManager::get().import_asset_at(path, type);
        if (!thumbnail.asset)
        {
            return false;
        }
        EditorAssetManager::get().load_deferred(thumbnail.asset);
    }
    return true;
}

} // namespace

ThumbnailStatus TextureThumbnail::generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer&)
{
    if (!request_load(path, AssetType::Texture2D, thumbnail))
    {
        return ThumbnailStatus::Failed;
    }
    const SharedPtr<AssetTexture2D> asset = EditorAssetManager::get().try_get_texture(thumbnail.asset);
    if (!asset)
    {
        return ThumbnailStatus::Waiting;
    }
    // ImGui shows the bytes as they are, so previews always use the linear view.
    thumbnail.source = get_or_upload_texture(thumbnail.asset, *asset, TextureColourSpace::Linear);
    if (!thumbnail.source)
    {
        return ThumbnailStatus::Failed;
    }
    thumbnail.texture = thumbnail.source->get_texture();

    // Crop to a centred square.
    const uint32_t width  = thumbnail.texture->get_width();
    const uint32_t height = thumbnail.texture->get_height();
    if (width > height)
    {
        thumbnail.uv0[0] = static_cast<float>(width - height) / static_cast<float>(2 * width);
        thumbnail.uv1[0] = 1.0f - thumbnail.uv0[0];
    }
    else if (height > width)
    {
        thumbnail.uv0[1] = static_cast<float>(height - width) / static_cast<float>(2 * height);
        thumbnail.uv1[1] = 1.0f - thumbnail.uv0[1];
    }
    return ThumbnailStatus::Ready;
}

ThumbnailStatus MeshThumbnail::generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer)
{
    if (!request_load(path, AssetType::Mesh, thumbnail))
    {
        return ThumbnailStatus::Failed;
    }
    const SharedPtr<AssetMesh> asset = EditorAssetManager::get().try_get_mesh(thumbnail.asset);
    if (!asset)
    {
        return ThumbnailStatus::Waiting;
    }
    thumbnail.mesh =
        RenderMesh::create(asset->get_vertices().data(), static_cast<uint32_t>(asset->get_vertices().size()),
                           asset->get_indices().data(), static_cast<uint32_t>(asset->get_indices().size()),
                           GRIIndexFormat::Uint32, asset->get_bounds_center(), asset->get_bounds_radius());
    thumbnail.target = ThumbnailRenderer::create_target();
    if (!thumbnail.mesh || !thumbnail.target)
    {
        return ThumbnailStatus::Failed;
    }
    thumbnail.texture = thumbnail.target.get();

    const SharedPtr<Material> material = m_material();
    ThumbnailRenderRequest    request;
    request.mesh          = thumbnail.mesh.get();
    request.material      = material.get();
    request.output_rt     = thumbnail.target.get();
    request.bounds_center = thumbnail.mesh->get_bounds_center();
    request.bounds_radius = thumbnail.mesh->get_bounds_radius();
    renderer.enqueue(request);
    return ThumbnailStatus::Queued;
}

ThumbnailStatus MaterialThumbnail::generate(const Path& path, Thumbnail& thumbnail, ThumbnailRenderer& renderer)
{
    if (!request_load(path, AssetType::Material, thumbnail))
    {
        return ThumbnailStatus::Failed;
    }
    SharedPtr<AssetMaterial> asset_mat = EditorAssetManager::get().try_get_material(thumbnail.asset);
    if (!asset_mat)
    {
        return ThumbnailStatus::Waiting;
    }
    // A thumbnail is drawn once, so wait rather than draw with the textures' stand-ins.
    if (!request_material_textures(asset_mat->get_desc()))
    {
        return ThumbnailStatus::Waiting;
    }

    thumbnail.target = ThumbnailRenderer::create_target();
    if (!thumbnail.target)
    {
        return ThumbnailStatus::Failed;
    }
    thumbnail.texture = thumbnail.target.get();

    const Vector<Pair<String, String>> defines = material_defines(asset_mat->get_desc());
    SharedPtr<RenderShader>            mat_vs =
        m_shaders.get_or_compile_path(asset_mat->get_shader_source(), GRIShaderStage::Vertex, defines);
    SharedPtr<RenderShader> mat_ps =
        m_shaders.get_or_compile_path(asset_mat->get_shader_source(), GRIShaderStage::Pixel, defines);

    SharedPtr<Material> compiled_mat;
    if (mat_vs && mat_ps)
    {
        GRIDepthStencilDesc ds;
        ds.depth_test  = true;
        ds.depth_write = true;
        GRIRasterDesc raster;
        raster.cull_mode = asset_mat->get_desc().two_sided ? GRICullMode::None : GRICullMode::Back;
        GRIBlendDesc blend;
        if (asset_mat->get_desc().alpha_mode == AlphaMode::Blend)
        {
            blend.enable     = true;
            blend.src_factor = GRIBlendFactor::SrcAlpha;
            blend.dst_factor = GRIBlendFactor::InvSrcAlpha;
            blend.blend_op   = GRIBlendOp::Add;
            blend.src_alpha  = GRIBlendFactor::One;
            blend.dst_alpha  = GRIBlendFactor::InvSrcAlpha;
            blend.alpha_op   = GRIBlendOp::Add;
        }
        compiled_mat = Renderer::get_material_factory().get_or_create(
            mat_vs, mat_ps, asset_mat->get_desc().vertex_layout,
            RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Depth32Float), ds, raster, blend);
    }
    else
    {
        const GlobalEngineCache& gec = Renderer::get_global_cache();
        if (gec.get_error_vs() && gec.get_error_ps())
        {
            compiled_mat = Renderer::get_material_factory().get_or_create(
                gec.get_error_vs(), gec.get_error_ps(), asset_mat->get_desc().vertex_layout,
                RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Depth32Float), {}, {}, {});
        }
    }

    const PBRMaterialParams params = build_material_params(asset_mat->get_desc());
    GRIBufferDesc           params_desc;
    params_desc.size  = sizeof(PBRMaterialParams);
    params_desc.usage = GRIBufferUsage::UniformBuffer;

    ThumbnailRenderRequest req;
    req.mesh          = renderer.get_sphere_mesh();
    req.material      = compiled_mat.get();
    req.params        = RenderSystem::get_gri()->create_buffer(params_desc, &params);
    req.output_rt     = thumbnail.target.get();
    req.bounds_center = {};
    req.bounds_radius = 1.0f;
    renderer.enqueue(req);
    return ThumbnailStatus::Queued;
}

} // namespace Ignis
