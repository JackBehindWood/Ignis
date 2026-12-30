#include "edpch.h"
#include "EditorResourceCache.h"
#include "EditorPrimitives.h"
#include "Assets/Thumbnails/AssetThumbnails.h"
#include "Assets/Thumbnails/PreviewSphere.h"
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Rendering/Resources/MaterialFactory.h>
#include <Ignis/Rendering/Resources/RenderResourceCache.h>
#include <Ignis/Rendering/Resources/PBRMaterialParams.h>
#include <stb/stb_image.h>

namespace Ignis
{

GRITexture2D* EditorResourceCache::get_prim_thumbnail(uint64_t key) const
{
    constexpr uint64_t base  = EditorPrimitives::prim_mesh_key(0);
    constexpr uint64_t count = static_cast<uint64_t>(EditorPrimitives::prim_count());
    if (key < base || key >= base + count)
    {
        return nullptr;
    }
    SharedLock lock(m_mutex);
    return m_prim_thumbnails[static_cast<size_t>(key - base)].get();
}

// ---- EditorResourceCache ---------------------------------------------------

void EditorResourceCache::init(const Path& engine_root)
{
    UniqueLock lock(m_mutex);
    m_engine_root = engine_root;
    m_shader_cache.init(engine_root / "shaders");
    compile_all();
    load_icons();
    m_thumb_renderer.init();
    m_thumbnail_cache.add_generator(AssetKind::Texture, create_unique<TextureThumbnail>());
    m_thumbnail_cache.add_generator(
        AssetKind::Mesh,
        create_unique<MeshThumbnail>([this] { return get_material(EditorMaterial::ThumbnailPreview); }));
    m_thumbnail_cache.add_generator(AssetKind::Material, create_unique<MaterialThumbnail>(m_shader_cache));
}

void EditorResourceCache::shutdown()
{
    UniqueLock lock(m_mutex);
    m_thumb_renderer.shutdown();
    m_thumbnail_cache.clear();
    m_folder_icon.reset();
    m_script_icon.reset();
    m_tex_placeholder_icon.reset();
    m_mesh_icon.reset();
    m_shader_icon.reset();
    m_scene_icon.reset();
    m_white_texture.reset();
    m_play_icon.reset();
    m_pause_icon.reset();
    m_stop_icon.reset();
    m_gizmo_icon.reset();
    m_camera_icon.reset();
    m_area_light_icon.reset();
    m_sky_icon.reset();
    m_fog_icon.reset();
    m_viewport_camera_icon.reset();
    m_view_mode_icon.reset();
    m_rendering_icon.reset();
    m_clean_view_icon.reset();
    for (auto& t : m_prim_thumbnails)
    {
        t.reset();
    }
    if (m_fallback_mesh)
    {
        Renderer::get_resource_cache().evict(k_fallback_mesh_key);
        m_fallback_mesh.reset();
    }
    for (auto& mat : m_materials)
    {
        mat.reset();
    }
}

void EditorResourceCache::reload()
{
    UniqueLock lock(m_mutex);
    for (auto& mat : m_materials)
    {
        mat.reset();
    }
    compile_all();
}

SharedPtr<Material> EditorResourceCache::get_material(EditorMaterial mat) const
{
    SharedLock lock(m_mutex);
    return m_materials[static_cast<size_t>(mat)];
}

GRITexture2D* EditorResourceCache::get_folder_icon() const
{
    SharedLock lock(m_mutex);
    return m_folder_icon.get();
}

GRITexture2D* EditorResourceCache::get_type_icon(AssetKind kind) const
{
    if (kind == AssetKind::Texture)
    {
        return m_tex_placeholder_icon.get();
    }
    if (kind == AssetKind::Mesh)
    {
        return m_mesh_icon.get();
    }
    if (kind == AssetKind::Shader)
    {
        return m_shader_icon.get();
    }
    if (kind == AssetKind::Scene)
    {
        return m_scene_icon.get();
    }
    if (kind == AssetKind::Material)
    {
        return m_mesh_icon.get();
    }
    if (kind == AssetKind::Script)
    {
        return m_script_icon.get();
    }
    return nullptr;
}

EditorResourceCache::ThumbnailResult EditorResourceCache::request_thumbnail(const Path& path, AssetKind kind)
{
    const Thumbnail* thumbnail = m_thumbnail_cache.request(path, kind);
    if (!thumbnail || !thumbnail->texture)
    {
        return {};
    }
    return {.tex_id = thumbnail->texture->get_native_handle(),
            .uv0    = {thumbnail->uv0[0], thumbnail->uv0[1]},
            .uv1    = {thumbnail->uv1[0], thumbnail->uv1[1]},
            .ready  = true};
}

void EditorResourceCache::tick_thumbnails()
{
    m_thumbnail_cache.tick(m_thumb_renderer);
}

bool EditorResourceCache::has_pending_render() const
{
    return m_thumb_renderer.has_pending();
}

void EditorResourceCache::flush_render_thumbnails()
{
    m_thumb_renderer.flush();
    m_thumbnail_cache.promote_queued();
}

void EditorResourceCache::refresh_thumbnails(AssetID asset)
{
    m_thumbnail_cache.invalidate(asset);
}

void EditorResourceCache::on_project_opened(const ProjectContext& ctx)
{
    m_shader_cache.on_project_opened(ctx);
}

void EditorResourceCache::on_project_closed()
{
    m_thumbnail_cache.clear();
    m_shader_cache.on_project_closed();
}

static GRITexture2DPtr make_solid_icon(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    const uint8_t    pixel[4] = {r, g, b, a};
    GRITexture2DDesc desc;
    desc.width             = 1;
    desc.height            = 1;
    desc.format            = GRIPixelFormat::RGBA8Unorm;
    desc.initial_data      = pixel;
    desc.initial_data_size = 4;
    return RenderSystem::get_gri()->create_texture2d(desc);
}

void EditorResourceCache::compile_all()
{
    const RendererConfig& cfg = Renderer::get_config();

    SharedPtr<RenderShader> grid_vs = m_shader_cache.get_or_compile("grid.hlsl", GRIShaderStage::Vertex);
    SharedPtr<RenderShader> grid_ps = m_shader_cache.get_or_compile("grid.hlsl", GRIShaderStage::Pixel);

    GRIBlendDesc grid_blend;
    grid_blend.enable     = true;
    grid_blend.src_factor = GRIBlendFactor::SrcAlpha;
    grid_blend.dst_factor = GRIBlendFactor::InvSrcAlpha;
    grid_blend.blend_op   = GRIBlendOp::Add;
    grid_blend.src_alpha  = GRIBlendFactor::One;
    grid_blend.dst_alpha  = GRIBlendFactor::InvSrcAlpha;
    grid_blend.alpha_op   = GRIBlendOp::Add;
    GRIRasterDesc grid_raster;
    grid_raster.cull_mode                                  = GRICullMode::None;
    m_materials[static_cast<size_t>(EditorMaterial::Grid)] = Renderer::get_material_factory().get_or_create(
        grid_vs, grid_ps, "", RenderTargetLayout::single(cfg.render_target_format, cfg.depth_format), {}, grid_raster,
        grid_blend);

    SharedPtr<RenderShader> outline_vs =
        m_shader_cache.get_or_compile("outline_composite.hlsl", GRIShaderStage::Vertex);
    SharedPtr<RenderShader> outline_ps = m_shader_cache.get_or_compile("outline_composite.hlsl", GRIShaderStage::Pixel);

    GRIDepthStencilDesc outline_ds;
    outline_ds.depth_test  = false;
    outline_ds.depth_write = false;
    GRIBlendDesc outline_blend;
    outline_blend.enable     = true;
    outline_blend.src_factor = GRIBlendFactor::SrcAlpha;
    outline_blend.dst_factor = GRIBlendFactor::InvSrcAlpha;
    outline_blend.blend_op   = GRIBlendOp::Add;
    outline_blend.src_alpha  = GRIBlendFactor::One;
    outline_blend.dst_alpha  = GRIBlendFactor::InvSrcAlpha;
    outline_blend.alpha_op   = GRIBlendOp::Add;
    GRIRasterDesc outline_raster;
    outline_raster.cull_mode                                           = GRICullMode::None;
    m_materials[static_cast<size_t>(EditorMaterial::SelectionOutline)] = Renderer::get_material_factory().get_or_create(
        outline_vs, outline_ps, "", RenderTargetLayout::single(cfg.render_target_format, GRIPixelFormat::Unknown),
        outline_ds, outline_raster, outline_blend);

    {
        SharedPtr<RenderShader> thumb_vs = Renderer::get_global_cache().get_pbr_vs();
        SharedPtr<RenderShader> thumb_ps = Renderer::get_global_cache().get_pbr_ps();
        if (thumb_vs && thumb_ps)
        {
            GRIDepthStencilDesc thumb_ds;
            thumb_ds.depth_test  = true;
            thumb_ds.depth_write = true;
            GRIRasterDesc thumb_raster;
            thumb_raster.cull_mode = GRICullMode::Back;

            const GlobalEngineCache& gec = Renderer::get_global_cache();
            PBRMaterialParams        pmp;
            pmp.albedo_tex    = gec.get_default_white_idx();
            pmp.normal_tex    = gec.get_default_normal_idx();
            pmp.roughness_tex = gec.get_default_white_idx();
            pmp.metallic_tex  = gec.get_default_white_idx();
            pmp.ao_tex        = gec.get_default_white_idx();
            pmp.emissive_tex  = gec.get_default_black_idx();
            GRIBufferDesc buf_desc;
            buf_desc.size           = sizeof(PBRMaterialParams);
            buf_desc.usage          = GRIBufferUsage::UniformBuffer;
            GRIBufferPtr params_buf = RenderSystem::get_gri()->create_buffer(buf_desc, &pmp);

            m_materials[static_cast<size_t>(EditorMaterial::ThumbnailPreview)] =
                Renderer::get_material_factory().create_with_params(
                    thumb_vs, thumb_ps, "standard_mesh",
                    RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Depth32Float), thumb_ds,
                    thumb_raster, {}, false, std::move(params_buf));
        }
    }

    if (!m_fallback_mesh)
    {
        m_fallback_mesh = make_preview_sphere();
        Renderer::get_resource_cache().register_mesh(k_fallback_mesh_key, m_fallback_mesh);
    }

    EditorPrimitives::init();

    const SharedPtr<Material>& thumb_mat = m_materials[static_cast<size_t>(EditorMaterial::ThumbnailPreview)];
    if (thumb_mat)
    {
        constexpr uint32_t k_dim = 80;
        for (int i = 0; i < EditorPrimitives::prim_count(); ++i)
        {
            if (!m_prim_thumbnails[i])
            {
                GRITexture2DDesc rt_desc;
                rt_desc.width        = k_dim;
                rt_desc.height       = k_dim;
                rt_desc.format       = GRIPixelFormat::RGBA8Unorm;
                m_prim_thumbnails[i] = RenderSystem::get_gri()->create_texture2d(rt_desc);
            }
            const uint64_t        key  = EditorPrimitives::thumbnail_mesh_key(EditorPrimitives::prim_mesh_key(i));
            SharedPtr<RenderMesh> mesh = Renderer::get_resource_cache().find_mesh(key);
            if (m_prim_thumbnails[i] && mesh)
            {
                ThumbnailRenderRequest req;
                req.mesh          = mesh.get();
                req.material      = thumb_mat.get();
                req.output_rt     = m_prim_thumbnails[i].get();
                req.bounds_center = mesh->get_bounds_center();
                req.bounds_radius = mesh->get_bounds_radius();
                m_thumb_renderer.enqueue(req);
            }
        }
    }
}

void EditorResourceCache::load_icons()
{
    auto load_png = [&](const Path& path) -> GRITexture2DPtr
    {
        int      w = 0, h = 0, channels = 0;
        stbi_uc* data = stbi_load(path.string().c_str(), &w, &h, &channels, STBI_rgb_alpha);
        if (!data)
        {
            IG_CORE_WARN("EditorResourceCache: failed to load {}", path.string());
            return nullptr;
        }
        GRITexture2DDesc desc;
        desc.width             = static_cast<uint32_t>(w);
        desc.height            = static_cast<uint32_t>(h);
        desc.format            = GRIPixelFormat::RGBA8Unorm;
        desc.initial_data      = data;
        desc.initial_data_size = static_cast<size_t>(w * h * 4);
        GRITexture2DPtr tex    = RenderSystem::get_gri()->create_texture2d(desc);
        stbi_image_free(data);
        return tex;
    };

    const Path icons  = m_engine_root / "icons";
    m_folder_icon     = load_png(icons / "folder.png");
    m_play_icon       = load_png(icons / "play_icon.png");
    m_pause_icon      = load_png(icons / "pause_icon.png");
    m_stop_icon       = load_png(icons / "stop_icon.png");
    m_gizmo_icon      = load_png(icons / "gizmo_icon.png");
    m_light_icon      = load_png(icons / "light_icon.png");
    m_camera_icon     = load_png(icons / "camera_icon.png");
    m_area_light_icon = load_png(icons / "area_light_icon.png");
    m_sky_icon        = load_png(icons / "sky_icon.png");
    m_fog_icon        = load_png(icons / "fog_icon.png");
    m_script_icon     = load_png(icons / "script_icon.png");

    m_viewport_camera_icon = load_png(icons / "viewport_camera.png");
    m_view_mode_icon       = load_png(icons / "viewport_view_mode.png");
    m_rendering_icon       = load_png(icons / "viewport_rendering.png");
    m_clean_view_icon      = load_png(icons / "viewport_clean.png");

    m_tex_placeholder_icon = make_solid_icon(128, 128, 128, 255);
    m_mesh_icon            = make_solid_icon(0, 140, 140, 255);
    m_shader_icon          = make_solid_icon(220, 100, 0, 255);
    m_scene_icon           = make_solid_icon(100, 50, 200, 255);
    m_white_texture        = make_solid_icon(255, 255, 255, 255);
}

GRITexture2D* EditorResourceCache::get_light_icon() const
{
    SharedLock lock(m_mutex);
    return m_light_icon.get();
}

GRITexture2D* EditorResourceCache::get_area_light_icon() const
{
    SharedLock lock(m_mutex);
    return m_area_light_icon.get();
}

GRITexture2D* EditorResourceCache::get_camera_icon() const
{
    SharedLock lock(m_mutex);
    return m_camera_icon.get();
}

GRITexture2D* EditorResourceCache::get_fog_icon() const
{
    SharedLock lock(m_mutex);
    return m_fog_icon.get();
}

GRITexture2D* EditorResourceCache::get_sky_icon() const
{
    SharedLock lock(m_mutex);
    return m_sky_icon.get();
}

GRITexture2D* EditorResourceCache::get_play_icon() const
{
    SharedLock lock(m_mutex);
    return m_play_icon.get();
}

GRITexture2D* EditorResourceCache::get_pause_icon() const
{
    SharedLock lock(m_mutex);
    return m_pause_icon.get();
}

GRITexture2D* EditorResourceCache::get_stop_icon() const
{
    SharedLock lock(m_mutex);
    return m_stop_icon.get();
}

GRITexture2D* EditorResourceCache::get_gizmo_icon() const
{
    SharedLock lock(m_mutex);
    return m_gizmo_icon.get();
}

GRITexture2D* EditorResourceCache::get_viewport_camera_icon() const
{
    SharedLock lock(m_mutex);
    return m_viewport_camera_icon.get();
}

GRITexture2D* EditorResourceCache::get_view_mode_icon() const
{
    SharedLock lock(m_mutex);
    return m_view_mode_icon.get();
}

GRITexture2D* EditorResourceCache::get_clean_view_icon() const
{
    return m_clean_view_icon.get();
}

GRITexture2D* EditorResourceCache::get_rendering_icon() const
{
    SharedLock lock(m_mutex);
    return m_rendering_icon.get();
}

GRITexture2D* EditorResourceCache::get_white_texture() const
{
    SharedLock lock(m_mutex);
    return m_white_texture.get();
}

} // namespace Ignis
