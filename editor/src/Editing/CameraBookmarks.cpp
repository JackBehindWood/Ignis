#include <Ignis.h>
#include "Editing/CameraBookmarks.h"

#include <yaml-cpp/yaml.h>
#include <fstream>

namespace Ignis
{

void CameraBookmarks::load(const Path& file)
{
    m_file = file;
    m_scenes.clear();
    if (!Filesystem::exists(file))
    {
        return;
    }
    try
    {
        for (const auto& scene : YAML::LoadFile(file.string()))
        {
            Slots& slots = m_scenes[scene.first.as<String>()];
            for (const auto& entry : scene.second)
            {
                const uint32_t slot = entry.first.as<uint32_t>();
                const auto     v    = entry.second.as<std::vector<float>>();
                if (slot < k_camera_bookmarks && v.size() == 5)
                {
                    slots[slot] = ViewPose{{v[0], v[1], v[2]}, v[3], v[4]};
                }
            }
        }
    }
    catch (const YAML::Exception& error)
    {
        IG_WARN("Camera bookmarks not read: {}", error.what());
        m_scenes.clear();
    }
}

void CameraBookmarks::save() const
{
    if (m_file.empty())
    {
        return;
    }
    YAML::Node root;
    for (const auto& [scene, slots] : m_scenes)
    {
        for (uint32_t i = 0; i < k_camera_bookmarks; ++i)
        {
            if (const Optional<ViewPose>& pose = slots[i])
            {
                YAML::Node values;
                for (const float v : {pose->position.x, pose->position.y, pose->position.z, pose->yaw, pose->pitch})
                {
                    values.push_back(v);
                }
                values.SetStyle(YAML::EmitterStyle::Flow);
                root[scene][i] = values;
            }
        }
    }
    Filesystem::create_directories(m_file.parent_path());
    std::ofstream(m_file) << root;
}

void CameraBookmarks::set(const String& scene, uint32_t slot, const ViewPose& pose)
{
    if (slot < k_camera_bookmarks)
    {
        m_scenes[scene][slot] = pose;
    }
}

const Optional<ViewPose> CameraBookmarks::get(const String& scene, uint32_t slot) const
{
    const auto found = m_scenes.find(scene);
    return found != m_scenes.end() && slot < k_camera_bookmarks ? found->second[slot] : Optional<ViewPose>{};
}

} // namespace Ignis
