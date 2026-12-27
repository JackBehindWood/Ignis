#include "igpch.h"
#include "Gltf.h"

#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/Json.h"
#include "Ignis/Asset/MaterialSource.h"

namespace Ignis
{

namespace
{

constexpr uint32_t k_glb_magic      = 0x46546C67; // "glTF"
constexpr uint32_t k_glb_json_chunk = 0x4E4F534A;
constexpr uint32_t k_glb_bin_chunk  = 0x004E4942;
constexpr uint32_t k_unsigned_byte  = 5121;
constexpr uint32_t k_unsigned_short = 5123;
constexpr uint32_t k_unsigned_int   = 5125;
constexpr uint32_t k_float          = 5126;
constexpr uint32_t k_max_vertices   = 16'000'000;

bool read_file(const Path& path, Vector<uint8_t>& out)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

bool decode_base64(StringView text, Vector<uint8_t>& out)
{
    uint32_t bits  = 0;
    int      count = 0;
    for (const char c : text)
    {
        if (c == '=')
        {
            break;
        }
        const int value = c >= 'A' && c <= 'Z'   ? c - 'A'
                          : c >= 'a' && c <= 'z' ? c - 'a' + 26
                          : c >= '0' && c <= '9' ? c - '0' + 52
                          : c == '+'             ? 62
                          : c == '/'             ? 63
                                                 : -1;
        if (value < 0)
        {
            return false;
        }
        bits = (bits << 6) | static_cast<uint32_t>(value);
        count += 6;
        if (count >= 8)
        {
            count -= 8;
            out.push_back(static_cast<uint8_t>(bits >> count));
        }
    }
    return true;
}

// Columns of the linear part, then the translation.
struct Affine
{
    double x[3] = {1, 0, 0};
    double y[3] = {0, 1, 0};
    double z[3] = {0, 0, 1};
    double t[3] = {0, 0, 0};

    Array<double, 3> vector(const double* v) const
    {
        return {x[0] * v[0] + y[0] * v[1] + z[0] * v[2], x[1] * v[0] + y[1] * v[1] + z[1] * v[2],
                x[2] * v[0] + y[2] * v[1] + z[2] * v[2]};
    }
    Affine then_child(const Affine& child) const
    {
        Affine        out;
        const double* columns[4] = {child.x, child.y, child.z, child.t};
        double*       results[4] = {out.x, out.y, out.z, out.t};
        for (int c = 0; c < 4; ++c)
        {
            const Array<double, 3> moved = vector(columns[c]);
            for (int r = 0; r < 3; ++r)
            {
                results[c][r] = moved[r] + (c == 3 ? t[r] : 0.0);
            }
        }
        return out;
    }
};

Array<double, 3> cross(const double* a, const double* b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

struct Accessor
{
    const uint8_t* data           = nullptr;
    size_t         stride         = 0;
    uint32_t       count          = 0;
    uint32_t       component_type = 0;
    bool           normalized     = false;

    float as_float(uint32_t element, uint32_t component) const
    {
        const uint8_t* p = data + element * stride;
        if (component_type == k_unsigned_byte)
        {
            return p[component] / 255.0f;
        }
        if (component_type == k_unsigned_short)
        {
            uint16_t value;
            std::memcpy(&value, p + component * 2, 2);
            return value / 65535.0f;
        }
        float value;
        std::memcpy(&value, p + component * 4, 4);
        return value;
    }
    uint32_t as_index(uint32_t element) const
    {
        const uint8_t* p     = data + element * stride;
        uint32_t       value = 0;
        std::memcpy(&value, p, component_type == k_unsigned_int ? 4 : (component_type == k_unsigned_short ? 2 : 1));
        return value;
    }
};

class Loader
{
public:
    Loader(const Path& path, GltfScene& out)
        : m_path(path),
          m_out(out)
    {
    }

    bool load()
    {
        return read_container() && check_document() && read_buffers() && read_images() && read_scene();
    }

    String error;

private:
    bool fail(const String& message)
    {
        if (error.empty())
        {
            error = message;
        }
        return false;
    }

    static const JsonValue* member(const JsonValue& object, const char* key, JsonValue::Type type)
    {
        const JsonValue* found = object.find(key);
        return found && found->type == type ? found : nullptr;
    }
    static const JsonValue* object_of(const JsonValue& object, const char* key)
    {
        return member(object, key, JsonValue::Type::Object);
    }
    static double number(const JsonValue& object, const char* key, double fallback)
    {
        const JsonValue* found = member(object, key, JsonValue::Type::Number);
        return found ? found->number : fallback;
    }
    static String text(const JsonValue& object, const char* key)
    {
        const JsonValue* found = member(object, key, JsonValue::Type::String);
        return found ? found->string : String{};
    }
    // A non-negative integer; false when present but not one.
    bool index(const JsonValue& object, const char* key, size_t& out, size_t fallback)
    {
        const JsonValue* found = object.find(key);
        if (!found)
        {
            out = fallback;
            return true;
        }
        if (found->type != JsonValue::Type::Number || found->number < 0 || found->number > 4294967295.0 ||
            found->number != std::floor(found->number))
        {
            return fail(String("'") + key + "' is not a non-negative integer");
        }
        out = static_cast<size_t>(found->number);
        return true;
    }
    const JsonValue* element(const char* list, size_t i)
    {
        const JsonValue* array = member(m_json, list, JsonValue::Type::Array);
        if (!array || i >= array->items.size() || array->items[i].type != JsonValue::Type::Object)
        {
            fail(String("missing entry ") + std::to_string(i) + " of '" + list + "'");
            return nullptr;
        }
        return &array->items[i];
    }
    size_t list_size(const char* list) const
    {
        const JsonValue* array = member(m_json, list, JsonValue::Type::Array);
        return array ? array->items.size() : 0;
    }

    bool read_container()
    {
        Vector<uint8_t> file;
        if (!read_file(m_path, file))
        {
            return fail("could not read the file");
        }

        StringView json(reinterpret_cast<const char*>(file.data()), file.size());
        const auto word = [&](size_t at)
        {
            uint32_t value = 0;
            std::memcpy(&value, file.data() + at, 4);
            return value;
        };
        if (file.size() >= 12 && word(0) == k_glb_magic)
        {
            if (word(4) != 2 || word(8) > file.size())
            {
                return fail("unsupported or truncated GLB");
            }
            json      = {};
            size_t at = 12;
            while (at + 8 <= word(8))
            {
                const size_t   length = word(at);
                const uint32_t type   = word(at + 4);
                if (length > word(8) - at - 8)
                {
                    return fail("truncated GLB chunk");
                }
                if (type == k_glb_json_chunk)
                {
                    json = StringView(reinterpret_cast<const char*>(file.data()) + at + 8, length);
                    m_text.assign(json);
                }
                else if (type == k_glb_bin_chunk)
                {
                    m_bin.assign(file.begin() + at + 8, file.begin() + at + 8 + length);
                }
                at += 8 + length;
            }
        }
        else
        {
            m_text.assign(json);
        }

        String json_error;
        if (!parse_json(m_text, m_json, json_error))
        {
            return fail("invalid JSON: " + json_error);
        }
        return m_json.type == JsonValue::Type::Object || fail("not a glTF document");
    }

    bool check_document()
    {
        const JsonValue* asset = object_of(m_json, "asset");
        if (!asset || !text(*asset, "version").starts_with("2."))
        {
            return fail("only glTF 2.x is supported");
        }
        if (const JsonValue* required = member(m_json, "extensionsRequired", JsonValue::Type::Array);
            required && !required->items.empty())
        {
            return fail("requires unsupported extension '" + required->items.front().string + "'");
        }
        if (const JsonValue* used = member(m_json, "extensionsUsed", JsonValue::Type::Array))
        {
            for (const JsonValue& extension : used->items)
            {
                IG_CORE_WARN("glTF '{}': extension '{}' is ignored", m_path.string(), extension.string);
            }
        }
        if (list_size("animations") || list_size("skins"))
        {
            return fail("animations and skins are not supported");
        }
        if (const JsonValue* samplers = member(m_json, "samplers", JsonValue::Type::Array))
        {
            for (const JsonValue& sampler : samplers->items)
            {
                if (number(sampler, "wrapS", 10497) != 10497 || number(sampler, "wrapT", 10497) != 10497)
                {
                    IG_CORE_WARN("glTF '{}': only repeat wrapping is supported", m_path.string());
                }
            }
        }
        return true;
    }

    bool read_uri(const String& uri, Vector<uint8_t>& out, Path& file)
    {
        if (uri.starts_with("data:"))
        {
            const size_t comma = uri.find(";base64,");
            if (comma == String::npos || !decode_base64(StringView(uri).substr(comma + 8), out))
            {
                return fail("data URI is not valid base64");
            }
            return true;
        }

        String decoded;
        for (size_t i = 0; i < uri.size(); ++i)
        {
            if (uri[i] == '%' && i + 2 < uri.size() && std::isxdigit(static_cast<unsigned char>(uri[i + 1])) &&
                std::isxdigit(static_cast<unsigned char>(uri[i + 2])))
            {
                decoded += static_cast<char>(std::stoi(uri.substr(i + 1, 2), nullptr, 16));
                i += 2;
                continue;
            }
            decoded += uri[i];
        }

        // A file may only name files beside or below itself.
        const Path relative = Path(decoded).lexically_normal();
        if (decoded.empty() || decoded.find(':') != String::npos || relative.is_absolute() || *relative.begin() == "..")
        {
            return fail("URI '" + uri + "' leaves the model's folder");
        }
        file = m_path.parent_path() / relative;
        return read_file(file, out) || fail("missing file '" + decoded + "'");
    }

    bool read_buffers()
    {
        for (size_t i = 0; i < list_size("buffers"); ++i)
        {
            const JsonValue* buffer = element("buffers", i);
            size_t           length = 0;
            if (!buffer || !index(*buffer, "byteLength", length, 0))
            {
                return false;
            }
            Vector<uint8_t>& bytes = m_buffers.emplace_back();
            const String     uri   = text(*buffer, "uri");
            Path             file;
            if (uri.empty() && i == 0)
            {
                bytes = m_bin;
            }
            else if (!read_uri(uri, bytes, file))
            {
                return false;
            }
            if (bytes.size() < length)
            {
                return fail("buffer " + std::to_string(i) + " is shorter than its byteLength");
            }
            bytes.resize(length);
        }
        return true;
    }

    bool view(size_t i, const uint8_t*& data, size_t& length, size_t& stride)
    {
        const JsonValue* v      = element("bufferViews", i);
        size_t           buffer = 0;
        size_t           offset = 0;
        if (!v || !index(*v, "buffer", buffer, SIZE_MAX) || !index(*v, "byteOffset", offset, 0) ||
            !index(*v, "byteLength", length, 0) || !index(*v, "byteStride", stride, 0))
        {
            return false;
        }
        if (buffer >= m_buffers.size() || offset > m_buffers[buffer].size() ||
            length > m_buffers[buffer].size() - offset)
        {
            return fail("buffer view " + std::to_string(i) + " is out of bounds");
        }
        data = m_buffers[buffer].data() + offset;
        return true;
    }

    bool accessor(size_t i, const char* type, uint32_t components, Accessor& out)
    {
        const JsonValue* a = element("accessors", i);
        if (!a)
        {
            return false;
        }
        if (a->find("sparse"))
        {
            return fail("sparse accessors are not supported");
        }
        size_t buffer_view = 0, offset = 0, count = 0, component_type = 0, length = 0, stride = 0;
        if (!index(*a, "bufferView", buffer_view, SIZE_MAX) || !index(*a, "byteOffset", offset, 0) ||
            !index(*a, "count", count, 0) || !index(*a, "componentType", component_type, 0))
        {
            return false;
        }
        const uint8_t* data = nullptr;
        if (buffer_view == SIZE_MAX || !view(buffer_view, data, length, stride))
        {
            return fail("accessor " + std::to_string(i) + " has no data");
        }
        if (text(*a, "type") != type)
        {
            return fail("accessor " + std::to_string(i) + " is not " + type);
        }
        const size_t component_size = component_type == k_unsigned_byte                               ? 1
                                      : component_type == k_unsigned_short                            ? 2
                                      : component_type == k_unsigned_int || component_type == k_float ? 4
                                                                                                      : 0;
        const size_t element_size   = component_size * components;
        stride                      = stride ? stride : element_size;
        if (!component_size || count == 0 || count > k_max_vertices || stride < element_size || offset > length ||
            (count - 1) * stride + element_size > length - offset)
        {
            return fail("accessor " + std::to_string(i) + " is out of bounds or has an unsupported type");
        }
        const JsonValue* normalized = a->find("normalized");
        out = {data + offset, stride, static_cast<uint32_t>(count), static_cast<uint32_t>(component_type),
               normalized && normalized->boolean};
        return true;
    }

    bool read_images()
    {
        for (size_t i = 0; i < list_size("images"); ++i)
        {
            const JsonValue* image = element("images", i);
            if (!image)
            {
                return false;
            }
            GltfImage&      out = m_out.images.emplace_back();
            Vector<uint8_t> bytes;
            if (const String uri = text(*image, "uri"); !uri.empty())
            {
                if (!read_uri(uri, bytes, out.file))
                {
                    return false;
                }
            }
            else
            {
                size_t         buffer_view = 0, length = 0, stride = 0;
                const uint8_t* data = nullptr;
                if (!index(*image, "bufferView", buffer_view, SIZE_MAX) || !view(buffer_view, data, length, stride))
                {
                    return false;
                }
                bytes.assign(data, data + length);
            }
            const bool png  = bytes.size() > 4 && bytes[0] == 0x89 && bytes[1] == 'P';
            const bool jpeg = bytes.size() > 2 && bytes[0] == 0xFF && bytes[1] == 0xD8;
            if (!png && !jpeg)
            {
                return fail("image " + std::to_string(i) + " is not PNG or JPEG");
            }
            out.jpeg = jpeg;
            if (out.file.empty())
            {
                out.bytes = std::move(bytes);
            }
        }
        return true;
    }

    bool texture(const JsonValue& object, const char* key, int& out)
    {
        const JsonValue* info = object_of(object, key);
        if (!info)
        {
            return true;
        }
        size_t texture_index = 0, coord = 0, source = 0;
        if (!index(*info, "index", texture_index, SIZE_MAX) || !index(*info, "texCoord", coord, 0))
        {
            return false;
        }
        if (coord != 0)
        {
            return fail("only the first UV set is supported");
        }
        const JsonValue* t = element("textures", texture_index);
        if (!t || !index(*t, "source", source, SIZE_MAX))
        {
            return false;
        }
        if (source >= m_out.images.size())
        {
            return fail("texture " + std::to_string(texture_index) + " has no image");
        }
        out = static_cast<int>(source);
        return true;
    }

    static Math::LinearColour authored_colour(const JsonValue* factor, Math::LinearColour linear)
    {
        if (factor)
        {
            for (size_t i = 0; i < factor->items.size() && i < 4; ++i)
            {
                linear.data[i] = static_cast<float>(factor->items[i].number);
            }
        }
        // Material colours are stored as authored (sRGB); glTF factors are linear.
        return Math::linear_to_srgb(linear);
    }

    bool read_material(size_t i, GltfMaterial& out)
    {
        const JsonValue* m = element("materials", i);
        if (!m)
        {
            return false;
        }
        out.authored = true;
        out.name     = text(*m, "name");
        if (out.name.empty())
        {
            out.name = "material" + std::to_string(i);
        }

        static const JsonValue k_empty;
        const JsonValue*       found = object_of(*m, "pbrMetallicRoughness");
        const JsonValue&       pbr   = found ? *found : k_empty;
        out.desc.albedo_colour =
            authored_colour(member(pbr, "baseColorFactor", JsonValue::Type::Array), {1.0f, 1.0f, 1.0f, 1.0f});
        out.desc.emissive_colour =
            authored_colour(member(*m, "emissiveFactor", JsonValue::Type::Array), {0.0f, 0.0f, 0.0f, 1.0f});
        out.desc.metallic_factor  = static_cast<float>(number(pbr, "metallicFactor", 1.0));
        out.desc.roughness_factor = static_cast<float>(number(pbr, "roughnessFactor", 1.0));

        const String mode   = text(*m, "alphaMode");
        out.desc.alpha_mode = mode == "MASK" ? AlphaMode::Mask : mode == "BLEND" ? AlphaMode::Blend : AlphaMode::Opaque;
        out.desc.alpha_cutoff  = static_cast<float>(number(*m, "alphaCutoff", 0.5));
        const JsonValue* sided = m->find("doubleSided");
        out.desc.two_sided     = sided && sided->boolean;

        const JsonValue* normal    = object_of(*m, "normalTexture");
        const JsonValue* occlusion = object_of(*m, "occlusionTexture");
        if (normal && number(*normal, "scale", 1.0) != 1.0)
        {
            return fail("normal texture scale other than 1 is not supported");
        }
        if (occlusion && number(*occlusion, "strength", 1.0) != 1.0)
        {
            return fail("occlusion strength other than 1 is not supported");
        }
        return texture(pbr, "baseColorTexture", out.albedo) &&
               texture(pbr, "metallicRoughnessTexture", out.metallic_roughness) &&
               texture(*m, "normalTexture", out.normal) && texture(*m, "occlusionTexture", out.occlusion) &&
               texture(*m, "emissiveTexture", out.emissive);
    }

    bool slot_of(size_t material, uint32_t& slot)
    {
        if (const auto it = m_slots.find(material); it != m_slots.end())
        {
            slot = it->second;
            return true;
        }
        slot = static_cast<uint32_t>(m_out.materials.size());
        m_slots.emplace(material, slot);
        GltfMaterial& out = m_out.materials.emplace_back();
        return material == SIZE_MAX || read_material(material, out);
    }

    bool read_primitive(const JsonValue& primitive, const Affine& world)
    {
        const JsonValue* attributes = object_of(primitive, "attributes");
        if (!attributes || number(primitive, "mode", 4) != 4)
        {
            return fail("only triangle lists are supported");
        }
        if (primitive.find("targets"))
        {
            return fail("morph targets are not supported");
        }
        for (const String& name : attributes->keys)
        {
            if (name != "POSITION" && name != "NORMAL" && name != "TANGENT" && name != "TEXCOORD_0")
            {
                return fail("vertex attribute " + name + " is not supported");
            }
        }

        size_t position_at = 0, normal_at = 0, uv_at = 0, index_at = 0, material = 0;
        if (!index(*attributes, "POSITION", position_at, SIZE_MAX) ||
            !index(*attributes, "NORMAL", normal_at, SIZE_MAX) || !index(*attributes, "TEXCOORD_0", uv_at, SIZE_MAX) ||
            !index(primitive, "indices", index_at, SIZE_MAX) || !index(primitive, "material", material, SIZE_MAX))
        {
            return false;
        }

        Accessor positions, normals, uvs, indices;
        if (!accessor(position_at, "VEC3", 3, positions) ||
            (normal_at != SIZE_MAX && !accessor(normal_at, "VEC3", 3, normals)) ||
            (uv_at != SIZE_MAX && !accessor(uv_at, "VEC2", 2, uvs)) ||
            (index_at != SIZE_MAX && !accessor(index_at, "SCALAR", 1, indices)))
        {
            return false;
        }
        const bool uv_type_ok = uv_at == SIZE_MAX || uvs.component_type == k_float ||
                                (uvs.normalized && uvs.component_type != k_unsigned_int);
        if (positions.component_type != k_float || (normals.data && normals.component_type != k_float) || !uv_type_ok ||
            (indices.data && indices.component_type == k_float) || (normals.data && normals.count != positions.count) ||
            (uvs.data && uvs.count != positions.count))
        {
            return fail("unsupported or mismatched vertex data");
        }

        const uint32_t corners = indices.data ? indices.count : positions.count;
        uint32_t       slot    = 0;
        if (corners % 3 != 0)
        {
            return fail("triangle list length is not a multiple of 3");
        }
        if (m_out.indices.size() + corners > k_max_vertices)
        {
            return fail("too many vertices");
        }
        if (!slot_of(material, slot))
        {
            return false;
        }

        const Array<double, 3> cx   = cross(world.y, world.z);
        const Array<double, 3> cy   = cross(world.z, world.x);
        const Array<double, 3> cz   = cross(world.x, world.y);
        const double           side = world.x[0] * cx[0] + world.x[1] * cx[1] + world.x[2] * cx[2] < 0.0 ? -1.0 : 1.0;

        // glTF is right-handed and the world is left-handed: X is mirrored and each triangle rewound. A mirroring
        // node rewinds it once more.
        const auto emit = [&](uint32_t source)
        {
            const double           local[3] = {positions.as_float(source, 0), positions.as_float(source, 1),
                                               positions.as_float(source, 2)};
            const Array<double, 3> p        = world.vector(local);
            m_out.positions.push_back({static_cast<float>(-(p[0] + world.t[0])), static_cast<float>(p[1] + world.t[1]),
                                       static_cast<float>(p[2] + world.t[2])});

            Array<float, 3> normal{};
            if (normals.data)
            {
                double n[3] = {};
                for (int r = 0; r < 3; ++r)
                {
                    n[r] = side * (cx[r] * normals.as_float(source, 0) + cy[r] * normals.as_float(source, 1) +
                                   cz[r] * normals.as_float(source, 2));
                }
                const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (length > 0.0)
                {
                    normal = {static_cast<float>(-n[0] / length), static_cast<float>(n[1] / length),
                              static_cast<float>(n[2] / length)};
                }
            }
            m_out.normals.push_back(normal);
            m_out.uvs.push_back(uvs.data ? Array<float, 2>{uvs.as_float(source, 0), uvs.as_float(source, 1)}
                                         : Array<float, 2>{0.0f, 0.0f});
        };

        // Without normals the spec asks for flat shading, so no vertex is shared.
        const uint32_t base = static_cast<uint32_t>(m_out.positions.size());
        if (normals.data)
        {
            for (uint32_t i = 0; i < positions.count; ++i)
            {
                emit(i);
            }
        }
        for (uint32_t triangle = 0; triangle < corners / 3; ++triangle)
        {
            uint32_t source[3];
            for (uint32_t k = 0; k < 3; ++k)
            {
                source[k] = indices.data ? indices.as_index(triangle * 3 + k) : triangle * 3 + k;
                if (source[k] >= positions.count)
                {
                    return fail("vertex index out of range");
                }
            }
            if (side > 0.0)
            {
                std::swap(source[1], source[2]);
            }
            m_out.triangle_material.push_back(slot);
            if (normals.data)
            {
                for (const uint32_t s : source)
                {
                    m_out.indices.push_back(base + s);
                }
                continue;
            }

            const uint32_t first = static_cast<uint32_t>(m_out.positions.size());
            for (const uint32_t s : source)
            {
                m_out.indices.push_back(static_cast<uint32_t>(m_out.positions.size()));
                emit(s);
            }
            const Math::Vec3f a{m_out.positions[first][0], m_out.positions[first][1], m_out.positions[first][2]};
            const Math::Vec3f b{m_out.positions[first + 1][0], m_out.positions[first + 1][1],
                                m_out.positions[first + 1][2]};
            const Math::Vec3f c{m_out.positions[first + 2][0], m_out.positions[first + 2][1],
                                m_out.positions[first + 2][2]};
            const Math::Vec3f face   = (b - a).cross(c - a);
            const float       length = face.length();
            for (uint32_t k = 0; k < 3 && length > 0.0f; ++k)
            {
                m_out.normals[first + k] = {face.x / length, face.y / length, face.z / length};
            }
        }
        return true;
    }

    static Affine node_transform(const JsonValue& node)
    {
        Affine     out;
        const auto read = [&](const char* key, double* values, size_t count)
        {
            const JsonValue* array = member(node, key, JsonValue::Type::Array);
            if (!array || array->items.size() != count)
            {
                return false;
            }
            for (size_t i = 0; i < count; ++i)
            {
                values[i] = array->items[i].number;
            }
            return true;
        };

        double m[16];
        if (read("matrix", m, 16))
        {
            for (int r = 0; r < 3; ++r)
            {
                out.x[r] = m[r];
                out.y[r] = m[4 + r];
                out.z[r] = m[8 + r];
                out.t[r] = m[12 + r];
            }
            return out;
        }

        double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
        read("translation", t, 3);
        read("rotation", q, 4);
        read("scale", s, 3);
        const double x = q[0], y = q[1], z = q[2], w = q[3];
        const double columns[3][3] = {
            {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
            {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
            {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)},
        };
        for (int r = 0; r < 3; ++r)
        {
            out.x[r] = columns[0][r] * s[0];
            out.y[r] = columns[1][r] * s[1];
            out.z[r] = columns[2][r] * s[2];
            out.t[r] = t[r];
        }
        return out;
    }

    bool read_node(size_t i, const Affine& parent, Vector<uint8_t>& visited)
    {
        const JsonValue* node = element("nodes", i);
        if (!node)
        {
            return false;
        }
        // Nodes form a tree, so a second visit means a cycle or a shared child.
        if (visited[i])
        {
            return fail("node " + std::to_string(i) + " appears twice in the hierarchy");
        }
        visited[i] = 1;

        const Affine world = parent.then_child(node_transform(*node));
        size_t       mesh  = 0;
        if (!index(*node, "mesh", mesh, SIZE_MAX))
        {
            return false;
        }
        if (mesh != SIZE_MAX)
        {
            const JsonValue* m          = element("meshes", mesh);
            const JsonValue* primitives = m ? member(*m, "primitives", JsonValue::Type::Array) : nullptr;
            if (!primitives)
            {
                return fail("mesh " + std::to_string(mesh) + " has no primitives");
            }
            for (const JsonValue& primitive : primitives->items)
            {
                if (!read_primitive(primitive, world))
                {
                    return false;
                }
            }
        }
        if (const JsonValue* children = member(*node, "children", JsonValue::Type::Array))
        {
            for (const JsonValue& child : children->items)
            {
                if (!read_node(static_cast<size_t>(child.number), world, visited))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool read_scene()
    {
        size_t scene_index = 0;
        if (!index(m_json, "scene", scene_index, 0))
        {
            return false;
        }
        const JsonValue* scene = element("scenes", scene_index);
        const JsonValue* roots = scene ? member(*scene, "nodes", JsonValue::Type::Array) : nullptr;
        if (!roots)
        {
            return fail("the file has no scene to import");
        }
        Vector<uint8_t> visited(list_size("nodes"), 0);
        for (const JsonValue& root : roots->items)
        {
            if (!read_node(static_cast<size_t>(root.number), Affine{}, visited))
            {
                return false;
            }
        }
        return !m_out.indices.empty() || fail("no geometry");
    }

    const Path&                    m_path;
    GltfScene&                     m_out;
    String                         m_text;
    JsonValue                      m_json;
    Vector<uint8_t>                m_bin;
    Vector<Vector<uint8_t>>        m_buffers;
    UnorderedMap<size_t, uint32_t> m_slots;
};

String file_safe(const String& name)
{
    String out = name;
    for (char& c : out)
    {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
        {
            c = '_';
        }
    }
    return out;
}

} // namespace

bool is_gltf_path(const Path& path)
{
    String extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
    return extension == ".gltf" || extension == ".glb";
}

bool load_gltf(const Path& path, GltfScene& out, String& error)
{
    out = {};
    Loader loader(path, out);
    if (!loader.load())
    {
        error = loader.error;
        return false;
    }
    return true;
}

Vector<AssetID> import_gltf_materials(const Path& source)
{
    GltfScene scene;
    String    error;
    if (!load_gltf(source, scene, error))
    {
        IG_CORE_ERROR("glTF '{}': {}", source.string(), error);
        return {};
    }

    AssetManager&   assets = AssetManager::get();
    const Path      folder = source.parent_path();
    const String    stem   = source.stem().string();
    Vector<AssetID> textures(scene.images.size(), AssetID{0});

    const auto texture = [&](int i) -> AssetID
    {
        if (i < 0)
        {
            return AssetID{0};
        }
        if (!textures[i])
        {
            const GltfImage& image = scene.images[i];
            Path             file  = image.file;
            if (file.empty())
            {
                file = folder / (stem + "_image" + std::to_string(i) + (image.jpeg ? ".jpg" : ".png"));
                if (!Filesystem::exists(file))
                {
                    std::ofstream(file, std::ios::binary)
                        .write(reinterpret_cast<const char*>(image.bytes.data()), image.bytes.size());
                }
            }
            textures[i] = assets.import(file, AssetType::Texture2D, true);
        }
        return textures[i];
    };

    Vector<AssetID> materials;
    Vector<String>  taken;
    for (size_t slot = 0; slot < scene.materials.size(); ++slot)
    {
        const GltfMaterial& material = scene.materials[slot];
        if (!material.authored)
        {
            materials.push_back(AssetID{0});
            continue;
        }

        String name = stem + "_" + file_safe(material.name);
        if (std::find(taken.begin(), taken.end(), name) != taken.end())
        {
            name += "_" + std::to_string(slot);
        }
        taken.push_back(name);

        const Path file = folder / (name + ".mat");
        if (!Filesystem::exists(file))
        {
            MaterialDesc desc  = material.desc;
            desc.albedo_tex    = texture(material.albedo);
            desc.normal_tex    = texture(material.normal);
            desc.roughness_tex = texture(material.metallic_roughness);
            desc.metallic_tex  = desc.roughness_tex;
            desc.ao_tex        = texture(material.occlusion);
            desc.emissive_tex  = texture(material.emissive);
            if (!write_material_source(file, desc))
            {
                IG_CORE_ERROR("glTF '{}': could not write '{}'", source.string(), file.string());
                materials.push_back(AssetID{0});
                continue;
            }
        }
        materials.push_back(assets.import(file, AssetType::Material, true));
    }
    return materials;
}

} // namespace Ignis
