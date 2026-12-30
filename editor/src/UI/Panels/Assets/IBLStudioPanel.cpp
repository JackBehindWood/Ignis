#include "edpch.h"
#include "UI/ImExt/Widgets.h"
#include "IBLStudioPanel.h"

#include "Assets/EditorAssetManager.h"
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include "Project/ProjectManager.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Core/FileDialog.h>

namespace Ignis
{

void IBLStudioPanel::draw_preview()
{
    constexpr uint32_t k_width  = 512;
    constexpr uint32_t k_height = 256;

    const EnvironmentMaps maps =
        Renderer::get_global_cache().get_scene_environment(EditorAssetManager::get().scene_sky());
    if (!maps)
    {
        return;
    }
    const SharedPtr<RenderTexture2D> cubes[] = {maps.radiance, maps.irradiance, maps.prefilter};
    GRITexture2D*                    cube    = cubes[m_view]->get_texture();
    const float                      mip     = std::min(m_mip, static_cast<float>(cube->get_mip_count() - 1));

    const PreviewState state{cubes[m_view], mip, m_exposure};
    if (state == m_drawn)
    {
        return;
    }
    if (!m_preview)
    {
        GRITexture2DDesc desc;
        desc.width  = k_width;
        desc.height = k_height;
        desc.format = GRIPixelFormat::RGBA8Unorm;
        m_preview   = RenderSystem::get_gri()->create_texture2d(desc);
        m_uniforms.init(4096);
    }

    GRICommandList& cmd = RenderSystem::get_command_list();
    cmd.begin_frame();
    m_uniforms.begin_frame();
    GRIRenderPassInfo pass;
    pass.colour_targets[0].render_target = m_preview.get();
    pass.colour_targets[0].load_action   = GRILoadAction::Clear;
    pass.colour_targets[0].store_action  = GRIStoreAction::Store;
    pass.num_explicit_colour_targets     = 1;
    cmd.begin_render_pass(pass);
    Renderer::draw_environment_preview(cmd, m_uniforms, cube, mip, m_exposure);
    cmd.end_render_pass();
    m_uniforms.end_frame();
    cmd.end_frame();
    RenderSystem::submit();
    m_drawn = state;
}

void IBLStudioPanel::update(float /*ts*/)
{
    draw_preview();

    if (!m_pending_bake)
    {
        return;
    }
    m_pending_bake = false;

    const auto fail = [this](const char* message)
    {
        m_status = message;
        m_state  = BakeState::Failed;
    };

    Path        hdr_path(m_hdr_path);
    auto*       data = &m_context;
    const auto& pm   = ProjectManager::get();
    if (!data->scene || !pm.is_open())
    {
        return fail("Error: no scene");
    }
    if (!Filesystem::exists(hdr_path))
    {
        return fail("Error: file not found");
    }

    // A scene refers to its sky by asset path, so a file from elsewhere is copied into the project.
    const Path assets   = pm.descriptor().root / pm.descriptor().asset_source_dir;
    Path       relative = Filesystem::absolute(hdr_path).lexically_relative(assets);
    if (relative.empty() || *relative.begin() == "..")
    {
        relative = Path("environments") / hdr_path.filename();
        std::error_code ec;
        Filesystem::create_directories(assets / "environments", ec);
        Filesystem::copy(hdr_path, assets / relative, Filesystem::copy_options::overwrite_existing, ec);
        if (ec)
        {
            return fail("Error: could not copy into the project");
        }
    }

    const String sky = relative.generic_string();
    if (!EditorAssetManager::get().reload_scene_environment(sky))
    {
        return fail("Bake Failed");
    }

    if (data->scene->registry().view<SkyComponent>().empty())
    {
        Entity entity = data->scene->create_entity("Sky");
        entity.add_component<TransformComponent>();
        entity.add_component<SkyComponent>();
    }
    auto          view      = data->scene->registry().view<SkyComponent>();
    SkyComponent& component = view.get<SkyComponent>(view.front());
    component.type          = SkyType::HDRI;
    component.environment   = sky;

    m_status = "Bake Complete";
    m_state  = BakeState::Done;
}

void IBLStudioPanel::draw()
{
    ImGui::InputText("HDR Path", m_hdr_path, sizeof(m_hdr_path));
    ImGui::SameLine();
    if (ImGui::Button("Browse..."))
    {
        FileDialogOptions opts;
        opts.filters = Vector<String>{"hdr"};
        if (auto path = FileDialog::open(FileDialogMode::ImportAsset, opts))
        {
            const String s = path->string();
            std::snprintf(m_hdr_path, sizeof(m_hdr_path), "%s", s.c_str());
        }
    }

    const bool baking = (m_state == BakeState::Baking);
    if (baking)
    {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("Bake Environment") && !baking)
    {
        m_pending_bake = true;
    }
    if (baking)
    {
        ImGui::EndDisabled();
    }

    ImVec4 status_col = {0.6f, 0.6f, 0.6f, 1.0f};
    if (m_state == BakeState::Baking)
    {
        status_col = {1.0f, 0.85f, 0.0f, 1.0f};
    }
    if (m_state == BakeState::Done)
    {
        status_col = {0.3f, 1.0f, 0.3f, 1.0f};
    }
    if (m_state == BakeState::Failed)
    {
        status_col = {1.0f, 0.3f, 0.3f, 1.0f};
    }

    ImGui::TextColored(status_col, "%s", m_status.c_str());

    ImGui::Separator();
    if (m_preview)
    {
        ImGui::Combo("View", &m_view, "Environment\0Irradiance\0Prefiltered\0");
        ImExt::SliderFloat("Mip (roughness)", &m_mip, 0.0f, 9.0f, "%.0f");
        ImExt::SliderFloat("Exposure", &m_exposure, 0.05f, 4.0f);

        const float width = std::min(ImGui::GetContentRegionAvail().x, 512.0f);
        ImGui::Image(reinterpret_cast<ImTextureID>(m_preview->get_native_handle()), {width, width * 0.5f});
        if (const SharedPtr<RenderTexture2D> lut = Renderer::get_global_cache().get_brdf_lut())
        {
            ImGui::TextUnformatted("BRDF LUT");
            ImGui::Image(reinterpret_cast<ImTextureID>(lut->get_texture()->get_native_handle()), {128.0f, 128.0f});
        }
    }
    ImGui::TextDisabled("Bakes an equirectangular .hdr and makes it the scene's sky.");
}

} // namespace Ignis
