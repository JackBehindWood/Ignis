#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Asset/Gltf.h"
#include "Ignis/Asset/Json.h"
#include "Ignis/Asset/MaterialSource.h"

using namespace Ignis;

namespace
{

// One triangle facing glTF +Z: positions, normals, uvs, uint16 indices.
Vector<uint8_t> triangle_bin()
{
    const float     floats[] = {0, 0, 0, 1, 0, 0, 0, 1, 0, /**/ 0, 0, 1, 0, 0, 1, 0, 0, 1, /**/ 0, 1, 1, 1, 0, 0};
    const uint16_t  order[]  = {0, 1, 2};
    Vector<uint8_t> bytes(sizeof(floats) + sizeof(order) + 2);
    std::memcpy(bytes.data(), floats, sizeof(floats));
    std::memcpy(bytes.data() + sizeof(floats), order, sizeof(order));
    return bytes;
}

struct Parts
{
    String node       = R"({"mesh":0})";
    String attributes = R"("POSITION":0,"NORMAL":1,"TEXCOORD_0":2)";
    String primitive_extra;
    String root_extra;
    String buffer = R"({"uri":"tri.bin","byteLength":104})";
};

String document(const Parts& p)
{
    return String(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[)") + p.node +
           R"(],"meshes":[{"primitives":[{"attributes":{)" + p.attributes + R"(},"indices":3)" + p.primitive_extra +
           R"(}]}],"accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
        {"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
        {"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
        {"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}],
        "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},
        {"buffer":0,"byteOffset":72,"byteLength":24},{"buffer":0,"byteOffset":96,"byteLength":6}],
        "buffers":[)" +
           p.buffer + "]" + p.root_extra + "}";
}

Path write(const Path& dir, const char* name, const void* data, size_t size)
{
    BinaryWriter(dir / name).write_bytes(data, size);
    return dir / name;
}

Path fixture(const Parts& parts, const char* folder)
{
    IgnisTests::init_log();
    const Path            dir  = IgnisTests::make_temp_dir(folder);
    const Vector<uint8_t> bin  = triangle_bin();
    const String          json = document(parts);
    write(dir, "tri.bin", bin.data(), bin.size());
    return write(dir, "model.gltf", json.data(), json.size());
}

GltfScene load(const Parts& parts, const char* folder)
{
    GltfScene  scene;
    String     error;
    const bool loaded = load_gltf(fixture(parts, folder), scene, error);
    INFO(error);
    REQUIRE(loaded);
    return scene;
}

String rejection(const Parts& parts)
{
    GltfScene scene;
    String    error;
    CHECK_FALSE(load_gltf(fixture(parts, "gltf_bad"), scene, error));
    return error;
}

// The first triangle's face normal, by the engine's convention, must agree with its vertex normals.
float facing(const GltfScene& s)
{
    const auto at = [&](uint32_t i)
    {
        const auto& p = s.positions[s.indices[i]];
        return Math::Vec3f{p[0], p[1], p[2]};
    };
    const auto&       n    = s.normals[s.indices[0]];
    const Math::Vec3f face = (at(1) - at(0)).cross(at(2) - at(0));
    return face.x * n[0] + face.y * n[1] + face.z * n[2];
}

void init_assets(const Path& dir)
{
    AssetManagerConfig config;
    config.compiled_root       = dir / "compiled";
    config.asset_root          = dir;
    config.enable_file_watcher = false;
    AssetManager::get().shutdown();
    AssetManager::get().init(config);
}

} // namespace

TEST_SUITE("Json")
{
    TEST_CASE("escapes_decode_including_surrogate_pairs")
    {
        JsonValue value;
        String    error;
        REQUIRE(parse_json(R"({"a":"x\/\u00e9\ud83d\ude00\n","b":[-1.5e2,true,null]})", value, error));
        CHECK(value.find("a")->string == "x/\xC3\xA9\xF0\x9F\x98\x80\n");
        CHECK(value.find("b")->items[0].number == -150.0);
    }

    TEST_CASE("invalid_documents_are_rejected")
    {
        const String deep(100000, '[');
        for (const String& text : {String(R"({"a":1,})"), String("[1 2]"), String("{}x"), String(R"({"a":1,"a":2})"),
                                   String(R"("\ud800")"), String("01"), String("NaN"), String("\"a"), deep})
        {
            JsonValue value;
            String    error;
            CAPTURE(text.substr(0, 20));
            CHECK_FALSE(parse_json(text, value, error));
            CHECK_FALSE(error.empty());
        }
    }
}

TEST_SUITE("Gltf")
{
    TEST_CASE("a_triangle_is_mirrored_rewound_and_keeps_its_uvs")
    {
        const GltfScene s = load({}, "gltf_tri");
        REQUIRE(s.indices.size() == 3);
        CHECK(s.positions[1][0] == -1.0f);
        CHECK(s.normals[0][2] == 1.0f);
        CHECK(s.uvs[0][1] == 1.0f);
        CHECK(s.indices[1] == 2);
        CHECK(facing(s) > 0.0f);
    }

    TEST_CASE("node_transforms_are_baked_and_mirroring_nodes_stay_front_facing")
    {
        Parts parts;
        parts.node = R"({"translation":[0,5,0],"scale":[-2,1,1],"children":[1]},{"mesh":0,"translation":[1,0,0]})";
        const GltfScene s = load(parts, "gltf_node");
        // glTF x = -2 * (1 + 1); the world mirrors it back.
        CHECK(s.positions[1][0] == doctest::Approx(4.0f));
        CHECK(s.positions[1][1] == doctest::Approx(5.0f));
        CHECK(facing(s) > 0.0f);

        Parts rotated;
        rotated.node      = R"({"mesh":0,"rotation":[0,0.7071068,0,0.7071068]})";
        const GltfScene r = load(rotated, "gltf_rotate");
        CHECK(r.normals[0][0] == doctest::Approx(-1.0f));
        CHECK(facing(r) > 0.0f);
    }

    TEST_CASE("missing_normals_are_flat")
    {
        Parts parts;
        parts.attributes  = R"("POSITION":0)";
        const GltfScene s = load(parts, "gltf_flat");
        REQUIRE(s.positions.size() == 3);
        CHECK(s.normals[2][2] == doctest::Approx(1.0f));
        CHECK(facing(s) > 0.0f);
    }

    TEST_CASE("glb_and_data_uris_load_and_cook")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("gltf_glb");
        Parts      parts;
        parts.buffer = R"({"byteLength":104})";
        String json  = document(parts);
        json.resize((json.size() + 3) & ~size_t(3), ' ');
        const Vector<uint8_t> bin = triangle_bin();

        Vector<uint8_t> glb;
        const auto      word = [&](uint32_t v)
        {
            const auto* p = reinterpret_cast<const uint8_t*>(&v);
            glb.insert(glb.end(), p, p + 4);
        };
        word(0x46546C67);
        word(2);
        word(static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
        word(static_cast<uint32_t>(json.size()));
        word(0x4E4F534A);
        glb.insert(glb.end(), json.begin(), json.end());
        word(static_cast<uint32_t>(bin.size()));
        word(0x004E4942);
        glb.insert(glb.end(), bin.begin(), bin.end());
        const Path source = write(dir, "model.glb", glb.data(), glb.size());

        init_assets(dir);
        const AssetID              id   = AssetManager::get().import(source, AssetType::Mesh, true);
        const SharedPtr<AssetMesh> mesh = AssetManager::get().load_sync<AssetMesh>(id);
        AssetManager::get().shutdown();
        REQUIRE(mesh);
        CHECK(mesh->get_indices().size() == 3);
        CHECK(mesh->get_submeshes().size() == 1);
        CHECK(mesh->get_bounds_min().x == -1.0f);

        Parts data;
        data.buffer = R"({"uri":"data:application/octet-stream;base64,)" + String(139, 'A') + R"(=","byteLength":104})";
        CHECK(load(data, "gltf_data").positions[1][0] == 0.0f);
    }

    TEST_CASE("unsupported_and_malformed_input_is_rejected_with_a_reason")
    {
        const auto rejects = [](const Parts& parts, const char* reason)
        {
            const String error = rejection(parts);
            CAPTURE(error);
            CHECK(error.find(reason) != String::npos);
        };
        Parts p;
        p.root_extra = R"(,"extensionsRequired":["KHR_draco_mesh_compression"])";
        rejects(p, "KHR_draco_mesh_compression");
        p            = {};
        p.root_extra = R"(,"animations":[{}])";
        rejects(p, "animations");
        p                 = {};
        p.primitive_extra = R"(,"mode":1)";
        rejects(p, "triangle");
        p                 = {};
        p.primitive_extra = R"(,"targets":[{}])";
        rejects(p, "morph");
        p            = {};
        p.attributes = R"("POSITION":0,"TEXCOORD_1":2)";
        rejects(p, "TEXCOORD_1");
        p        = {};
        p.buffer = R"({"uri":"../tri.bin","byteLength":104})";
        rejects(p, "leaves");
        p        = {};
        p.buffer = R"({"uri":"tri.bin","byteLength":4000})";
        rejects(p, "shorter");
        p        = {};
        p.buffer = R"({"uri":"tri.bin","byteLength":100})";
        rejects(p, "out of bounds");
        p      = {};
        p.node = R"({"mesh":0,"children":[0]})";
        rejects(p, "twice");
    }

    TEST_CASE("materials_are_written_once_with_their_textures")
    {
        Parts parts;
        parts.primitive_extra = R"(,"material":0)";
        parts.root_extra      = R"(,"materials":[{"name":"Paint 1","alphaMode":"MASK","doubleSided":true,
            "pbrMetallicRoughness":{"roughnessFactor":0.25,"metallicRoughnessTexture":{"index":0}}}],
            "textures":[{"source":0}],"images":[{"uri":"data:image/png;base64,iVBORw0KGgo="}])";
        const Path source     = fixture(parts, "gltf_material");
        const Path dir        = source.parent_path();
        init_assets(dir);

        const Vector<AssetID> first = import_gltf_materials(source);
        REQUIRE(first.size() == 1);
        CHECK(first[0]);

        const Path   file = dir / "model_Paint_1.mat";
        MaterialDesc desc;
        REQUIRE(read_material_source(file, desc));
        CHECK(Filesystem::exists(dir / "model_image0.png"));
        CHECK(desc.alpha_mode == AlphaMode::Mask);
        CHECK(desc.two_sided);
        CHECK(desc.roughness_factor == 0.25f);
        CHECK(desc.metallic_factor == 1.0f);
        CHECK(desc.roughness_tex);
        CHECK(desc.roughness_tex == desc.metallic_tex);

        desc.roughness_factor = 0.9f;
        write_material_source(file, desc);
        CHECK(import_gltf_materials(source) == first);
        REQUIRE(read_material_source(file, desc));
        CHECK(desc.roughness_factor == 0.9f);
        AssetManager::get().shutdown();
    }
}
