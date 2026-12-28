#pragma once

#include "Commands/CommandDispatcher.h"
#include <Ignis/Asset/Asset.h>

namespace Ignis
{

// Sets the albedo texture in a .mat file. Every entity using the material shows it.
class SetMaterialAlbedoCmd : public IReversibleCommand
{
public:
    // `show` puts the albedo on the loaded asset, ahead of the file watcher.
    SetMaterialAlbedoCmd(Path file, AssetID texture, Function<void(AssetID)> show);

    void execute() override;
    void undo() override;

private:
    Path                    m_file;
    AssetID                 m_texture;
    Function<void(AssetID)> m_show;
    Vector<char>            m_before;
    AssetID                 m_albedo_before;
};

} // namespace Ignis
