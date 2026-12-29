#include "edpch.h"
#include "UI/Panels/Assets/MaterialListPanel.h"
#include "Assets/EditorAssetManager.h"
#include "Assets/EditorResourceCache.h"
#include "Project/ProjectManager.h"
#include "UI/ImExt/Widgets.h"
#include <Ignis/Asset/MaterialSource.h>

namespace Ignis
{

namespace
{

Path asset_root()
{
    const ProjectDescriptor& project = ProjectManager::get().descriptor();
    return project.root / project.asset_source_dir;
}

} // namespace

void MaterialListPanel::scan()
{
    m_files.clear();
    std::error_code error;
    for (auto it = Filesystem::recursive_directory_iterator(asset_root(), error);
         !error && it != Filesystem::recursive_directory_iterator(); it.increment(error))
    {
        if (it->is_regular_file(error) && it->path().extension() == ".mat")
        {
            m_files.push_back(it->path());
        }
    }
    std::sort(m_files.begin(), m_files.end(), [](const Path& a, const Path& b) { return a.stem() < b.stem(); });
    m_since_scan = 0.0f;
}

void MaterialListPanel::update(float ts)
{
    m_since_scan += ts;
    if (m_since_scan > 2.0f && ProjectManager::get().is_open())
    {
        scan();
    }
}

void MaterialListPanel::select(const Path& file)
{
    const AssetID asset = EditorAssetManager::get().import_asset_at(file, AssetType::Material);
    if (asset)
    {
        m_context.material_editor_target = {UUID(UUID::s_invalid), asset};
    }
}

void MaterialListPanel::create_material()
{
    const Path      folder = asset_root() / "materials";
    std::error_code error;
    Filesystem::create_directories(folder, error);
    Path file = folder / "material.mat";
    for (int i = 2; Filesystem::exists(file, error); ++i)
    {
        file = folder / ("material_" + std::to_string(i) + ".mat");
    }
    if (!write_material_source(file, MaterialDesc{}))
    {
        IG_ERROR("Material Editor: could not create '{}'", file.string());
        return;
    }
    scan();
    select(file);
}

void MaterialListPanel::draw()
{
    if (ImGui::Button("New Material", {-FLT_MIN, 0.0f}) && ProjectManager::get().is_open())
    {
        create_material();
    }
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%s", m_search.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##search", "Search", buffer, sizeof(buffer)))
    {
        m_search = buffer;
    }
    ImGui::Separator();

    const AssetID current  = m_context.material_editor_target.asset;
    const Path    selected = current ? EditorAssetManager::get().try_get_source_path(current) : Path{};
    GRITexture2D* icon     = EditorResourceCache::get().get_type_icon(AssetKind::Material);
    const float   size     = ImGui::GetTextLineHeight();
    for (const Path& file : m_files)
    {
        const String name = file.stem().string();
        if (!m_search.empty() && !ImStristr(name.c_str(), nullptr, m_search.c_str(), nullptr))
        {
            continue;
        }
        ImGui::PushID(file.c_str());
        if (icon)
        {
            ImGui::Image(reinterpret_cast<ImTextureID>(icon->get_native_handle()), {size, size});
            ImGui::SameLine();
        }
        if (ImGui::Selectable(name.c_str(), file == selected))
        {
            select(file);
        }
        ImGui::PopID();
    }
    if (m_files.empty())
    {
        ImGui::TextDisabled("No materials yet");
    }
}

} // namespace Ignis
