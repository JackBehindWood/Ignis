#pragma once

#include "Ignis/Asset/Asset.h"

namespace Ignis
{

// A cube of colours, looked up by a colour: red runs fastest, as in a .cube file.
class AssetColourLut : public Asset
{
public:
    AssetColourLut(AssetID id, uint32_t size, Vector<uint8_t> texels)
        : m_size(size),
          m_texels(std::move(texels))
    {
        m_id = id;
    }

    uint32_t get_size() const
    {
        return m_size;
    }
    // RGBA16Float, size cubed of them.
    const Vector<uint8_t>& get_texels() const
    {
        return m_texels;
    }

    static AssetType static_type()
    {
        return AssetType::ColourLut;
    }

private:
    uint32_t        m_size = 0;
    Vector<uint8_t> m_texels;
};

} // namespace Ignis
