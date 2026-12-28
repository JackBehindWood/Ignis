#pragma once

#include "Assets/Browser/IAssetFiles.h"

namespace Ignis
{

class AssetDirectoryModel;

class EditorAssetFiles : public IAssetFiles
{
public:
    explicit EditorAssetFiles(AssetDirectoryModel& model)
        : m_model(model)
    {
    }

    bool move(const Path& from, const Path& to, std::error_code& ec) override;
    void changed() override;
    Path trash_dir() const override;

    // Told of every move that succeeded.
    Function<void(const Path&, const Path&)> on_moved;

private:
    AssetDirectoryModel& m_model;
};

} // namespace Ignis
