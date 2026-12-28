#pragma once

#include "Commands/AlignWithView.h"

namespace Ignis
{

inline constexpr uint32_t k_camera_bookmarks = 4;

// Saved editor camera poses, per scene. Editor data: it stays out of the scene file.
class CameraBookmarks
{
public:
    // A missing or broken file gives no bookmarks.
    void load(const Path& file);
    void save() const;

    void                     set(const String& scene, uint32_t slot, const ViewPose& pose);
    const Optional<ViewPose> get(const String& scene, uint32_t slot) const;

private:
    using Slots = Array<Optional<ViewPose>, k_camera_bookmarks>;

    Path                        m_file;
    UnorderedMap<String, Slots> m_scenes;
};

} // namespace Ignis
