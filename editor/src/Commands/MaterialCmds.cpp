#include "edpch.h"
#include "Commands/MaterialCmds.h"
#include <Ignis/Asset/MaterialSource.h>

#include <fstream>

namespace Ignis
{

SetMaterialAlbedoCmd::SetMaterialAlbedoCmd(Path file, AssetID texture, Function<void(AssetID)> show)
    : m_file(std::move(file)),
      m_texture(texture),
      m_show(std::move(show))
{
}

void SetMaterialAlbedoCmd::execute()
{
    MaterialDesc desc;
    if (!read_material_source(m_file, desc))
    {
        IG_ERROR("Could not read material '{}'", m_file.string());
        return;
    }
    // The whole file is kept: writing a desc drops anything it does not know.
    std::ifstream in(m_file, std::ios::binary);
    m_before.assign(std::istreambuf_iterator<char>(in), {});
    m_albedo_before = desc.albedo_tex;

    desc.albedo_tex = m_texture;
    if (!write_material_source(m_file, desc))
    {
        IG_ERROR("Could not save material '{}'", m_file.string());
        m_before.clear();
        return;
    }
    m_show(m_texture);
}

void SetMaterialAlbedoCmd::undo()
{
    if (m_before.empty())
    {
        return;
    }
    std::ofstream out(m_file, std::ios::binary | std::ios::trunc);
    out.write(m_before.data(), static_cast<std::streamsize>(m_before.size()));
    m_show(m_albedo_before);
}

} // namespace Ignis
