#pragma once
#include "SpirvCompiler.h"

namespace Ignis
{
class HlslSpirvCompiler : public SpirvCompiler
{
public:
    // Set the ordered list of directories searched for relative #include resolution.
    // First match wins. Replaces any previously set directories.
    void set_include_dirs(const Vector<Path>& dirs);

    // Files the last compile read through #include.
    const Vector<Path>& get_included_files() const
    {
        return m_included_files;
    }

protected:
    Vector<uint32_t> compile_to_target(const String& source, const char* entry_point, spv::ExecutionModel exec_model,
                                       const Vector<Pair<String, String>>& defines) override;
    String           compile_from_target(const uint32_t*, uint32_t, spv::ExecutionModel) override
    {
        return {};
    }

private:
    Vector<Path> m_include_dirs;
    Vector<Path> m_included_files;
};

} // namespace Ignis
