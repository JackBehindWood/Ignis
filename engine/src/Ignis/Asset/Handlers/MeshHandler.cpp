#include "igpch.h"
#include "MeshHandler.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Asset/AssetBinaryStream.h"
#include "Ignis/Asset/Gltf.h"
#include "Ignis/Math/MeshVertex.h"

namespace Ignis
{

static constexpr AssetBlobHeader k_mesh_header   = {{'I', 'G', 'A', 'M'}, 8};
static constexpr uint32_t        k_vertex_stride = sizeof(MeshVertex);

// ---------------------------------------------------------------------------
// OBJ parsing helpers
// ---------------------------------------------------------------------------

struct ObjIndex
{
    int v = -1, vt = -1, vn = -1; // -1: not named by the face

    bool operator==(const ObjIndex&) const = default;
};

struct ObjIndexHash
{
    size_t operator()(const ObjIndex& i) const
    {
        const uint64_t key[3] = {uint64_t(uint32_t(i.v)), uint64_t(uint32_t(i.vt)), uint64_t(uint32_t(i.vn))};
        uint64_t       h      = key[0];
        h                     = h * 1099511628211ULL ^ key[1];
        h                     = h * 1099511628211ULL ^ key[2];
        return std::hash<uint64_t>{}(h);
    }
};

// OBJ indices are 1-based; negative ones count back from the elements declared so far.
static ObjIndex parse_face_vertex(const String& token, size_t positions, size_t uvs, size_t normals)
{
    ObjIndex     idx;
    int*         fields[3] = {&idx.v, &idx.vt, &idx.vn};
    const size_t counts[3] = {positions, uvs, normals};
    Stringstream ss(token);
    String       part;
    for (int component = 0; component < 3 && std::getline(ss, part, '/'); ++component)
    {
        if (!part.empty())
        {
            const int val      = std::stoi(part);
            *fields[component] = val < 0 ? static_cast<int>(counts[component]) + val : val - 1;
        }
    }
    return idx;
}

// Gives vertices whose face named no normal the area-weighted average of the faces around their position.
static void generate_normals(const Vector<Array<float, 3>>& positions, const Vector<ObjIndex>& corners,
                             const Vector<uint32_t>& indices, Vector<uint8_t>& vertices)
{
    const auto position = [&](int v)
    {
        return v >= 0 && v < static_cast<int>(positions.size())
                   ? Math::Vec3f{positions[v][0], positions[v][1], positions[v][2]}
                   : Math::Vec3f::zero();
    };

    Vector<Math::Vec3f> sums(positions.size(), Math::Vec3f::zero());
    for (size_t i = 0; i + 2 < corners.size(); i += 3)
    {
        const Math::Vec3f a    = position(corners[i].v);
        const Math::Vec3f face = (position(corners[i + 1].v) - a).cross(position(corners[i + 2].v) - a);
        for (size_t k = 0; k < 3; ++k)
        {
            const int v = corners[i + k].v;
            if (v >= 0 && v < static_cast<int>(sums.size()))
            {
                sums[v] = sums[v] + face;
            }
        }
    }

    for (size_t i = 0; i < corners.size(); ++i)
    {
        const int v = corners[i].v;
        if (corners[i].vn >= 0 || v < 0 || v >= static_cast<int>(sums.size()))
        {
            continue;
        }
        const float       length = sums[v].length();
        const Math::Vec3f normal = length > 0.0f ? sums[v] * (1.0f / length) : Math::Vec3f{0.0f, 1.0f, 0.0f};
        std::memcpy(&vertices[indices[i] * k_vertex_stride + 12], &normal, 12);
    }
}

// Reorders the indices so each material's triangles are contiguous, in the order the materials first appear.
static void add_tangents(Vector<uint8_t>& bytes, Vector<uint32_t>& indices)
{
    Vector<MeshVertex> vertices(bytes.size() / k_vertex_stride);
    std::memcpy(vertices.data(), bytes.data(), bytes.size());
    generate_tangents(vertices, indices);
    bytes.resize(vertices.size() * k_vertex_stride);
    std::memcpy(bytes.data(), vertices.data(), bytes.size());
}

static Vector<MeshSubmesh> group_by_material(const Vector<String>& names, const Vector<uint32_t>& triangle_material,
                                             const Vector<uint8_t>& vertices, Vector<uint32_t>& indices)
{
    Vector<MeshSubmesh> submeshes;
    Vector<uint32_t>    grouped;
    grouped.reserve(indices.size());
    for (uint32_t material = 0; material < names.size(); ++material)
    {
        MeshSubmesh submesh;
        submesh.name        = names[material];
        submesh.first_index = static_cast<uint32_t>(grouped.size());
        for (size_t triangle = 0; triangle < triangle_material.size(); ++triangle)
        {
            if (triangle_material[triangle] == material)
            {
                grouped.insert(grouped.end(), indices.begin() + triangle * 3, indices.begin() + triangle * 3 + 3);
            }
        }
        submesh.index_count = static_cast<uint32_t>(grouped.size()) - submesh.first_index;
        if (submesh.index_count == 0)
        {
            continue;
        }

        const auto position = [&](uint32_t i)
        {
            Math::Vec3f p;
            std::memcpy(&p, &vertices[grouped[i] * k_vertex_stride], 12);
            return p;
        };
        Math::Vec3f low  = position(submesh.first_index);
        Math::Vec3f high = low;
        for (uint32_t i = submesh.first_index; i < grouped.size(); ++i)
        {
            const Math::Vec3f p = position(i);
            low                 = {Math::min(low.x, p.x), Math::min(low.y, p.y), Math::min(low.z, p.z)};
            high                = {Math::max(high.x, p.x), Math::max(high.y, p.y), Math::max(high.z, p.z)};
        }
        submesh.bounds_center = (low + high) * 0.5f;
        submesh.bounds_radius = 0.0f;
        for (uint32_t i = submesh.first_index; i < grouped.size(); ++i)
        {
            submesh.bounds_radius = Math::max(submesh.bounds_radius, (position(i) - submesh.bounds_center).length());
        }
        submeshes.push_back(std::move(submesh));
    }
    indices = std::move(grouped);
    return submeshes;
}

// Reads packed vertex/index data from a reader already positioned at the mesh payload.
template <typename R>
static SharedPtr<Asset> parse_mesh_payload(AssetID id, R& r)
{
    float bd[10];
    r.read_bytes(bd, sizeof(bd));

    const uint32_t vertex_stride = r.read_u32();
    const uint32_t vertex_count  = r.read_u32();
    const size_t   vertex_bytes  = static_cast<size_t>(vertex_count) * vertex_stride;

    Vector<uint8_t> vertices(vertex_bytes);
    r.read_bytes(vertices.data(), vertex_bytes);

    const uint32_t   index_count = r.read_u32();
    Vector<uint32_t> indices(index_count);
    r.read_bytes(indices.data(), index_count * sizeof(uint32_t));

    Vector<MeshSubmesh> submeshes(r.good() ? r.read_u32() : 0);
    for (MeshSubmesh& submesh : submeshes)
    {
        submesh.first_index = r.read_u32();
        submesh.index_count = r.read_u32();
        float sphere[4];
        r.read_bytes(sphere, sizeof(sphere));
        submesh.bounds_center = {sphere[0], sphere[1], sphere[2]};
        submesh.bounds_radius = sphere[3];
        submesh.name.resize(r.read_u32());
        r.read_bytes(submesh.name.data(), submesh.name.size());
    }

    if (!r.good())
    {
        IG_CORE_ERROR("MeshHandler: corrupted payload for asset {0}", static_cast<uint64_t>(id));
        return nullptr;
    }

    SharedPtr<AssetMesh> mesh = create_shared<AssetMesh>(id, vertices, indices, vertex_stride);
    mesh->set_bounds({bd[6], bd[7], bd[8]}, bd[9]);
    mesh->set_aabb({bd[0], bd[1], bd[2]}, {bd[3], bd[4], bd[5]});
    mesh->set_submeshes(std::move(submeshes));

    return mesh;
}

// ---------------------------------------------------------------------------

// What a source format parses to, before bounds and submeshes.
struct SourceGeometry
{
    Vector<Array<float, 3>> positions; // for the bounds
    Vector<uint8_t>         vertices;
    Vector<uint32_t>        indices;
    Vector<String>          material_names;
    Vector<uint32_t>        triangle_material;
};

static SourceGeometry parse_obj(const String& content)
{
    Stringstream file_stream(content);

    SourceGeometry                                 geometry;
    Vector<Array<float, 3>>&                       positions         = geometry.positions;
    Vector<uint8_t>&                               vertices          = geometry.vertices;
    Vector<uint32_t>&                              indices           = geometry.indices;
    Vector<String>&                                material_names    = geometry.material_names;
    Vector<uint32_t>&                              triangle_material = geometry.triangle_material;
    Vector<Array<float, 3>>                        normals;
    Vector<Array<float, 2>>                        uvs;
    Vector<ObjIndex>                               corners;
    UnorderedMap<ObjIndex, uint32_t, ObjIndexHash> index_cache;
    String                                         material;

    static constexpr float k_zero3[3] = {};
    static constexpr float k_zero2[2] = {};

    String line;
    while (std::getline(file_stream, line))
    {
        if (line.empty() || line[0] == '#')
        {
            continue;
        }

        Stringstream ss(line);
        String       token;
        ss >> token;

        // OBJ is right-handed and the world is left-handed: X is mirrored and each triangle rewound.
        if (token == "v")
        {
            auto& p = positions.emplace_back();
            ss >> p[0] >> p[1] >> p[2];
            p[0] = -p[0];
        }
        else if (token == "vn")
        {
            auto& n = normals.emplace_back();
            ss >> n[0] >> n[1] >> n[2];
            n[0] = -n[0];
        }
        else if (token == "vt")
        {
            auto& uv = uvs.emplace_back();
            ss >> uv[0] >> uv[1];
        }
        else if (token == "usemtl")
        {
            material.clear();
            ss >> material;
        }
        else if (token == "f")
        {
            Vector<ObjIndex> face_verts;
            String           vert_token;
            while (ss >> vert_token)
            {
                face_verts.push_back(parse_face_vertex(vert_token, positions.size(), uvs.size(), normals.size()));
            }

            auto           named          = std::find(material_names.begin(), material_names.end(), material);
            const uint32_t material_index = static_cast<uint32_t>(named - material_names.begin());
            if (named == material_names.end())
            {
                material_names.push_back(material);
            }

            for (size_t i = 1; i + 1 < face_verts.size(); ++i)
            {
                triangle_material.push_back(material_index);
                ObjIndex tri[3] = {face_verts[0], face_verts[i + 1], face_verts[i]};
                for (const ObjIndex& oi : tri)
                {
                    corners.push_back(oi);
                    auto it = index_cache.find(oi);
                    if (it != index_cache.end())
                    {
                        indices.push_back(it->second);
                        continue;
                    }

                    const float* pos = (oi.v >= 0 && oi.v < (int)positions.size()) ? positions[oi.v].data() : k_zero3;
                    const float* nrm = (oi.vn >= 0 && oi.vn < (int)normals.size()) ? normals[oi.vn].data() : k_zero3;
                    // OBJ counts v from the bottom; textures are loaded top row first.
                    Array<float, 2> uv = {k_zero2[0], k_zero2[1]};
                    if (oi.vt >= 0 && oi.vt < (int)uvs.size())
                    {
                        uv = {uvs[oi.vt][0], 1.0f - uvs[oi.vt][1]};
                    }

                    const uint32_t new_idx = static_cast<uint32_t>(vertices.size() / k_vertex_stride);
                    const size_t   cur     = vertices.size();
                    vertices.resize(cur + k_vertex_stride);
                    std::memcpy(&vertices[cur + 0], pos, 12);
                    std::memcpy(&vertices[cur + 12], nrm, 12);
                    std::memcpy(&vertices[cur + 24], uv.data(), 8);

                    index_cache[oi] = new_idx;
                    indices.push_back(new_idx);
                }
            }
        }
    }

    generate_normals(positions, corners, indices, vertices);
    return geometry;
}

static SourceGeometry from_gltf(const GltfScene& scene)
{
    SourceGeometry geometry;
    geometry.positions         = scene.positions;
    geometry.indices           = scene.indices;
    geometry.triangle_material = scene.triangle_material;
    for (const GltfMaterial& material : scene.materials)
    {
        geometry.material_names.push_back(material.name);
    }
    geometry.vertices.resize(scene.positions.size() * k_vertex_stride);
    for (size_t i = 0; i < scene.positions.size(); ++i)
    {
        uint8_t* vertex = &geometry.vertices[i * k_vertex_stride];
        std::memcpy(vertex + 0, scene.positions[i].data(), 12);
        std::memcpy(vertex + 12, scene.normals[i].data(), 12);
        std::memcpy(vertex + 24, scene.uvs[i].data(), 8);
    }
    return geometry;
}

bool MeshHandler::compile(const AssetMetadata& metadata)
{
    SourceGeometry geometry;
    if (is_gltf_path(metadata.source_path))
    {
        GltfScene scene;
        String    error;
        if (!load_gltf(metadata.source_path, scene, error))
        {
            IG_CORE_ERROR("MeshHandler: glTF '{}': {}", metadata.source_path.string(), error);
            return false;
        }
        geometry = from_gltf(scene);
    }
    else
    {
        String content;
        if (!read_source_text(metadata, content))
        {
            return false;
        }
        if (content.empty())
        {
            IG_CORE_ERROR("MeshHandler: empty source for '{}'", metadata.source_path.string());
            return false;
        }
        geometry = parse_obj(content);
    }

    add_tangents(geometry.vertices, geometry.indices);

    const Vector<Array<float, 3>>& positions = geometry.positions;
    const Vector<uint8_t>&         vertices  = geometry.vertices;
    Vector<uint32_t>&              indices   = geometry.indices;

    if (vertices.empty() || positions.empty())
    {
        IG_CORE_ERROR("MeshHandler: no geometry in '{}'", metadata.source_path.string());
        return false;
    }

    const Vector<MeshSubmesh> submeshes =
        group_by_material(geometry.material_names, geometry.triangle_material, vertices, indices);

    // AABB — exact min/max over all declared positions
    Math::Vec3f bounds_min{positions[0][0], positions[0][1], positions[0][2]};
    Math::Vec3f bounds_max = bounds_min;
    for (const auto& p : positions)
    {
        bounds_min.x = Math::min(bounds_min.x, p[0]);
        bounds_min.y = Math::min(bounds_min.y, p[1]);
        bounds_min.z = Math::min(bounds_min.z, p[2]);
        bounds_max.x = Math::max(bounds_max.x, p[0]);
        bounds_max.y = Math::max(bounds_max.y, p[1]);
        bounds_max.z = Math::max(bounds_max.z, p[2]);
    }

    // Ritter sphere — pass 1: pick P farthest from seed, Q farthest from P
    auto sq3 = [](const Array<float, 3>& a, const Array<float, 3>& b) -> float
    {
        float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        return dx * dx + dy * dy + dz * dz;
    };

    size_t p_idx = 0;
    float  p_sq  = 0.0f;
    for (size_t i = 1; i < positions.size(); ++i)
    {
        float d = sq3(positions[0], positions[i]);
        if (d > p_sq)
        {
            p_sq  = d;
            p_idx = i;
        }
    }

    size_t q_idx = 0;
    float  q_sq  = 0.0f;
    for (size_t i = 0; i < positions.size(); ++i)
    {
        float d = sq3(positions[p_idx], positions[i]);
        if (d > q_sq)
        {
            q_sq  = d;
            q_idx = i;
        }
    }

    Math::Vec3f s_center{
        (positions[p_idx][0] + positions[q_idx][0]) * 0.5f,
        (positions[p_idx][1] + positions[q_idx][1]) * 0.5f,
        (positions[p_idx][2] + positions[q_idx][2]) * 0.5f,
    };
    float s_radius = Math::sqrt(q_sq) * 0.5f;

    // Ritter pass 2: grow sphere to contain all points
    for (const auto& p : positions)
    {
        float dx   = p[0] - s_center.x;
        float dy   = p[1] - s_center.y;
        float dz   = p[2] - s_center.z;
        float dist = Math::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > s_radius)
        {
            float t = (dist - s_radius) / (2.0f * dist);
            s_center.x += dx * t;
            s_center.y += dy * t;
            s_center.z += dz * t;
            s_radius = (s_radius + dist) * 0.5f;
        }
    }

    AssetBinaryWriter w = open_writer(metadata, k_mesh_header);
    if (!w.is_open())
    {
        IG_CORE_ERROR("MeshHandler: could not open output '{}'", metadata.compiled_path.string());
        return false;
    }

    const uint32_t vertex_count = static_cast<uint32_t>(vertices.size() / k_vertex_stride);
    const uint32_t index_count  = static_cast<uint32_t>(indices.size());

    const float bd[10] = {
        bounds_min.x, bounds_min.y, bounds_min.z, bounds_max.x, bounds_max.y,
        bounds_max.z, s_center.x,   s_center.y,   s_center.z,   s_radius,
    };
    w.write_bytes(bd, sizeof(bd));
    w.write_u32(k_vertex_stride);
    w.write_u32(vertex_count);
    w.write_bytes(vertices.data(), vertices.size());
    w.write_u32(index_count);
    w.write_bytes(indices.data(), index_count * sizeof(uint32_t));
    w.write_u32(static_cast<uint32_t>(submeshes.size()));
    for (const MeshSubmesh& submesh : submeshes)
    {
        const float sphere[4] = {submesh.bounds_center.x, submesh.bounds_center.y, submesh.bounds_center.z,
                                 submesh.bounds_radius};
        w.write_u32(submesh.first_index);
        w.write_u32(submesh.index_count);
        w.write_bytes(sphere, sizeof(sphere));
        w.write_u32(static_cast<uint32_t>(submesh.name.size()));
        w.write_bytes(submesh.name.data(), submesh.name.size());
    }

    return w.finalize();
}

SharedPtr<Asset> MeshHandler::load(const AssetMetadata& metadata)
{
    AssetBinaryReader r = open_reader(metadata, k_mesh_header);
    if (!r.is_open() || r.version() != k_mesh_header.version)
    {
        if (!compile(metadata))
        {
            IG_CORE_ERROR("MeshHandler: cook failed for '{}'", metadata.source_path.string());
            return nullptr;
        }
        r = open_reader(metadata, k_mesh_header);
        if (!r.is_open())
        {
            IG_CORE_ERROR("MeshHandler: failed to open compiled asset for '{}'", metadata.compiled_path.string());
            return nullptr;
        }
    }

    SharedPtr<Asset> mesh = parse_mesh_payload(metadata.ID, r);
    if (!mesh)
    {
        IG_CORE_ERROR("MeshHandler: corrupted binary for '{}'", metadata.compiled_path.string());
    }
    return mesh;
}

SharedPtr<Asset> MeshHandler::load_from_bytes(const AssetMetadata& metadata, const Vector<uint8_t>& bytes)
{
    MemBinaryReader  r(bytes.data(), bytes.size());
    SharedPtr<Asset> asset = parse_mesh_payload(metadata.ID, r);
    if (!asset)
    {
        IG_CORE_ERROR("MeshHandler: corrupted payload for '{}'", metadata.compiled_path.string());
    }
    return asset;
}

uint8_t MeshHandler::get_version() const
{
    return k_mesh_header.version;
}

AssetType MeshHandler::get_type() const
{
    return AssetType::Mesh;
}

SharedPtr<Asset> MeshHandler::create_default_fallback() const
{
    static const MeshVertex k_verts[24] = {
        {-0.5f, -0.5f, 0.5f, 0, 0, 1, 1, 1},   {0.5f, -0.5f, 0.5f, 0, 0, 1, 0, 1},
        {0.5f, 0.5f, 0.5f, 0, 0, 1, 0, 0},     {-0.5f, 0.5f, 0.5f, 0, 0, 1, 1, 0},
        {0.5f, -0.5f, -0.5f, 0, 0, -1, 1, 1},  {-0.5f, -0.5f, -0.5f, 0, 0, -1, 0, 1},
        {-0.5f, 0.5f, -0.5f, 0, 0, -1, 0, 0},  {0.5f, 0.5f, -0.5f, 0, 0, -1, 1, 0},
        {0.5f, -0.5f, 0.5f, 1, 0, 0, 1, 1},    {0.5f, -0.5f, -0.5f, 1, 0, 0, 0, 1},
        {0.5f, 0.5f, -0.5f, 1, 0, 0, 0, 0},    {0.5f, 0.5f, 0.5f, 1, 0, 0, 1, 0},
        {-0.5f, -0.5f, -0.5f, -1, 0, 0, 1, 1}, {-0.5f, -0.5f, 0.5f, -1, 0, 0, 0, 1},
        {-0.5f, 0.5f, 0.5f, -1, 0, 0, 0, 0},   {-0.5f, 0.5f, -0.5f, -1, 0, 0, 1, 0},
        {-0.5f, 0.5f, 0.5f, 0, 1, 0, 1, 1},    {0.5f, 0.5f, 0.5f, 0, 1, 0, 0, 1},
        {0.5f, 0.5f, -0.5f, 0, 1, 0, 0, 0},    {-0.5f, 0.5f, -0.5f, 0, 1, 0, 1, 0},
        {-0.5f, -0.5f, -0.5f, 0, -1, 0, 1, 1}, {0.5f, -0.5f, -0.5f, 0, -1, 0, 0, 1},
        {0.5f, -0.5f, 0.5f, 0, -1, 0, 0, 0},   {-0.5f, -0.5f, 0.5f, 0, -1, 0, 1, 0},
    };
    static const uint32_t k_idx[36] = {
        0,  1,  2,  0,  2,  3,  4,  5,  6,  4,  6,  7,  8,  9,  10, 8,  10, 11,
        12, 13, 14, 12, 14, 15, 16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
    };
    Vector<MeshVertex> corners(std::begin(k_verts), std::end(k_verts));
    Vector<uint32_t>   idx(k_idx, k_idx + 36);
    generate_tangents(corners, idx);
    Vector<uint8_t> verts(corners.size() * k_vertex_stride);
    std::memcpy(verts.data(), corners.data(), verts.size());
    auto mesh = create_shared<AssetMesh>(UUID{UUID::s_invalid}, verts, idx, k_vertex_stride);
    mesh->set_bounds({0.0f, 0.0f, 0.0f}, 0.866f);
    mesh->set_aabb({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f});
    return mesh;
}

} // namespace Ignis
