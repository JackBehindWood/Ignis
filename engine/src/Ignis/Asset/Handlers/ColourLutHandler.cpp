#include "igpch.h"
#include "ColourLutHandler.h"

#include "Ignis/Asset/AssetBinaryStream.h"
#include "Ignis/Asset/AssetColourLut.h"
#include "Ignis/Asset/AssetTypes.h"

#include <cstdlib>

namespace Ignis
{

static constexpr AssetBlobHeader k_lut_header = {{'I', 'G', 'L', 'T'}, 1};
static constexpr uint32_t        k_max_size   = 65;

namespace
{

void push_texel(Vector<uint8_t>& texels, float r, float g, float b)
{
    const __fp16 halves[4] = {static_cast<__fp16>(r), static_cast<__fp16>(g), static_cast<__fp16>(b), 1.0f};
    const auto* bytes      = reinterpret_cast<const uint8_t*>(halves);
    texels.insert(texels.end(), bytes, bytes + sizeof(halves));
}

// Adobe's .cube: a LUT_3D_SIZE line, then one "r g b" per entry. Only the usual 0 to 1 domain is taken.
bool parse_cube(const String& text, uint32_t& size, Vector<uint8_t>& texels)
{
    Stringstream stream(text);
    String       line;
    while (std::getline(stream, line))
    {
        Stringstream fields(line);
        String       first;
        if (!(fields >> first) || first[0] == '#' || first == "TITLE" || first == "DOMAIN_MIN" || first == "DOMAIN_MAX")
        {
            continue;
        }
        if (first == "LUT_3D_SIZE")
        {
            fields >> size;
            if (size < 2 || size > k_max_size)
            {
                return false;
            }
            continue;
        }
        char*       end = nullptr;
        const float r   = std::strtof(first.c_str(), &end);
        float       g = 0.0f, b = 0.0f;
        if (size == 0 || *end != '\0' || !(fields >> g >> b))
        {
            return false;
        }
        push_texel(texels, r, g, b);
    }
    return size != 0 && texels.size() == static_cast<size_t>(size) * size * size * 4 * sizeof(__fp16);
}

template <typename R>
SharedPtr<Asset> parse_payload(const AssetMetadata& metadata, R& r)
{
    const uint32_t  size  = r.read_u32();
    const uint32_t  bytes = r.read_u32();
    Vector<uint8_t> texels(bytes);
    r.read_bytes(texels.data(), bytes);
    if (!r.good() || size < 2 || size > k_max_size)
    {
        IG_CORE_ERROR("ColourLutHandler: corrupted payload for '{}'", metadata.compiled_path.string());
        return nullptr;
    }
    return create_shared<AssetColourLut>(metadata.ID, size, std::move(texels));
}

} // namespace

bool ColourLutHandler::compile(const AssetMetadata& metadata)
{
    String text;
    if (!read_source_text(metadata, text))
    {
        return false;
    }
    uint32_t        size = 0;
    Vector<uint8_t> texels;
    if (!parse_cube(text, size, texels))
    {
        IG_CORE_ERROR("ColourLutHandler: '{}' is not a 3D .cube file of at most {} a side",
                      metadata.source_path.string(), k_max_size);
        return false;
    }
    AssetBinaryWriter w = open_writer(metadata, k_lut_header);
    if (!w.is_open())
    {
        return false;
    }
    w.write_u32(size);
    w.write_u32(static_cast<uint32_t>(texels.size()));
    w.write_bytes(texels.data(), texels.size());
    return w.finalize();
}

SharedPtr<Asset> ColourLutHandler::load(const AssetMetadata& metadata)
{
    AssetBinaryReader r = open_reader(metadata, k_lut_header);
    if (!r.is_open() || r.version() != k_lut_header.version)
    {
        r = AssetBinaryReader{};
        if (!compile(metadata))
        {
            return nullptr;
        }
        r = open_reader(metadata, k_lut_header);
        if (!r.is_open())
        {
            return nullptr;
        }
    }
    return parse_payload(metadata, r);
}

SharedPtr<Asset> ColourLutHandler::load_from_bytes(const AssetMetadata& metadata, const Vector<uint8_t>& bytes)
{
    MemBinaryReader  r(bytes.data(), bytes.size());
    SharedPtr<Asset> asset = parse_payload(metadata, r);
    return asset ? asset : load(metadata);
}

uint8_t ColourLutHandler::get_version() const
{
    return k_lut_header.version;
}

AssetType ColourLutHandler::get_type() const
{
    return AssetType::ColourLut;
}

// The identity, so a missing table changes nothing.
SharedPtr<Asset> ColourLutHandler::create_default_fallback() const
{
    Vector<uint8_t> texels;
    for (uint32_t i = 0; i < 8; ++i)
    {
        push_texel(texels, float(i & 1), float((i >> 1) & 1), float((i >> 2) & 1));
    }
    return create_shared<AssetColourLut>(UUID{UUID::s_invalid}, 2, std::move(texels));
}

} // namespace Ignis
