#pragma once

#include <Ignis.h>
#include "Assets/AssetKind.h"
#include <Ignis/Rendering/GRI/GRIDefinitions.h>
#include <Ignis/Rendering/GRI/GRIResource.h>
#include <Ignis/Rendering/Resources/Material.h>
#include "EditorShaderCache.h"
#include "EditorPrimitives.h"
#include "Project/IProjectObserver.h"
#include "Assets/Thumbnails/ThumbnailCache.h"
#include "Assets/Thumbnails/ThumbnailRenderer.h"

namespace Ignis
{

enum class EditorMaterial : uint16_t
{
    Grid             = 0,
    SelectionOutline = 1,
    ThumbnailPreview = 2,
    Count
};

class EditorResourceCache : public IProjectObserver
{
public:
    struct ThumbnailResult
    {
        void* tex_id = nullptr; // ImTextureID — reinterpret_cast when passing to ImGui
        float uv0[2] = {0.0f, 0.0f};
        float uv1[2] = {1.0f, 1.0f};
        bool  ready  = false;
    };

    static EditorResourceCache& get()
    {
        static EditorResourceCache instance;
        return instance;
    }

    void init(const Path& engine_root);
    void shutdown();
    void reload();

    SharedPtr<Material> get_material(EditorMaterial mat) const;
    GRITexture2D*       get_folder_icon() const;
    GRITexture2D*       get_type_icon(AssetKind kind) const;
    GRITexture2D*       get_play_icon() const;
    GRITexture2D*       get_pause_icon() const;
    GRITexture2D*       get_stop_icon() const;
    GRITexture2D*       get_gizmo_icon() const;
    GRITexture2D*       get_light_icon() const;
    GRITexture2D*       get_camera_icon() const;
    GRITexture2D*       get_area_light_icon() const;
    GRITexture2D*       get_sky_icon() const;
    GRITexture2D*       get_fog_icon() const;
    GRITexture2D*       get_viewport_camera_icon() const;
    GRITexture2D*       get_view_mode_icon() const;
    GRITexture2D*       get_rendering_icon() const;
    GRITexture2D*       get_clean_view_icon() const;

    ThumbnailResult request_thumbnail(const Path& path, AssetKind kind);
    void            tick_thumbnails();
    bool            has_pending_render() const;
    void            flush_render_thumbnails();
    // Redraws the thumbnails of an asset that was reloaded.
    void refresh_thumbnails(AssetID asset);

    GRITexture2D* get_white_texture() const;

    static constexpr uint64_t k_fallback_mesh_key = 0xED17'0000'0000'0001ULL;
    AssetID                   get_fallback_mesh_id() const
    {
        return AssetID(k_fallback_mesh_key);
    }
    GRITexture2D* get_prim_thumbnail(uint64_t mesh_key) const;

    void on_project_opened(const ProjectContext& ctx) override;
    void on_project_closed() override;

private:
    EditorResourceCache() = default;
    void compile_all();
    void load_icons();

    ThumbnailCache    m_thumbnail_cache;
    ThumbnailRenderer m_thumb_renderer;

    EditorShaderCache                       m_shader_cache;
    mutable SharedMutex                     m_mutex;
    static constexpr size_t                 k_mat_count = static_cast<size_t>(EditorMaterial::Count);
    Array<SharedPtr<Material>, k_mat_count> m_materials{};
    GRITexture2DPtr                         m_folder_icon;
    GRITexture2DPtr                         m_tex_placeholder_icon;
    GRITexture2DPtr                         m_mesh_icon;
    GRITexture2DPtr                         m_shader_icon;
    GRITexture2DPtr                         m_scene_icon;
    GRITexture2DPtr                         m_white_texture;
    GRITexture2DPtr                         m_play_icon;
    GRITexture2DPtr                         m_pause_icon;
    GRITexture2DPtr                         m_stop_icon;
    GRITexture2DPtr                         m_gizmo_icon;
    GRITexture2DPtr                         m_light_icon;
    GRITexture2DPtr                         m_camera_icon;
    GRITexture2DPtr                         m_area_light_icon;
    GRITexture2DPtr                         m_sky_icon;
    GRITexture2DPtr                         m_fog_icon;
    GRITexture2DPtr                         m_script_icon;
    GRITexture2DPtr                         m_viewport_camera_icon;
    GRITexture2DPtr                         m_view_mode_icon;
    GRITexture2DPtr                         m_rendering_icon;
    GRITexture2DPtr                         m_clean_view_icon;
    SharedPtr<RenderMesh>                   m_fallback_mesh;
    Array<GRITexture2DPtr, static_cast<size_t>(EditorPrimitives::prim_count())> m_prim_thumbnails{};
    Path                                                                        m_engine_root;
};

} // namespace Ignis
