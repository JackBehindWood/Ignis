#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// What the browser's file operations need from the editor.
class IAssetFiles
{
public:
    virtual ~IAssetFiles() = default;

    // Moves a file or folder, along with whatever tracks it.
    virtual bool move(const Path& from, const Path& to, std::error_code& ec) = 0;
    virtual void changed()                                                   = 0;
    // Where replaced files are kept for undo.
    virtual Path trash_dir() const = 0;
};

} // namespace Ignis
