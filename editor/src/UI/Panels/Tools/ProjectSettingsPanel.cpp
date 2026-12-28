#include "edpch.h"
#include "ProjectSettingsPanel.h"

#include "Project/ProjectManager.h"
#include <imgui.h>

namespace Ignis
{

void ProjectSettingsPanel::draw()
{
    ProjectManager&          project = ProjectManager::get();
    const ProjectDescriptor& desc    = project.descriptor();
    const char*              preview = desc.startup_scene.empty() ? "None" : desc.startup_scene.c_str();

    ImGui::SetNextItemWidth(320.0f);
    if (ImGui::BeginCombo("Startup Scene", preview))
    {
        if (ImGui::Selectable("None", desc.startup_scene.empty()))
        {
            project.set_startup_scene({});
        }
        std::error_code ec;
        for (const auto& file : Filesystem::recursive_directory_iterator(desc.root / desc.asset_source_dir, ec))
        {
            if (file.path().extension() != ".igscene")
            {
                continue;
            }
            const String name = file.path().lexically_relative(desc.root).generic_string();
            if (ImGui::Selectable(name.c_str(), name == desc.startup_scene))
            {
                project.set_startup_scene(file.path());
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Opened when the editor or this project starts.");
}

} // namespace Ignis
