#pragma once
#include "Ignis/Foundation/Foundation.h"

namespace Ignis
{

class Shell
{
public:
    static void reveal_in_file_manager(const Path& path);
    static void open_in_text_editor(const Path& path);
    // Goes to the line where the editor allows it (Xcode's xed), else only opens the file.
    static void open_in_text_editor(const Path& path, int line);
    static int  exec(const String& cmd, String* output = nullptr);
};

} // namespace Ignis
