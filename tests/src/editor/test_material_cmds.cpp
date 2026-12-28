#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Asset/MaterialSource.h>

#include "Commands/MaterialCmds.h"
#include "../support/gpu.h"

using namespace Ignis;

TEST_CASE("material: a texture is written into the albedo slot and undone byte for byte")
{
    const Path   file     = IgnisTests::make_temp_dir("albedo_cmd") / "crate.mat";
    const String original = "shader: engine:pbr.hlsl\nvertex_layout: standard_mesh\n";
    BinaryWriter(file).write_bytes(original.data(), original.size());
    const auto text = [&]
    {
        std::ifstream in(file);
        return String{std::istreambuf_iterator<char>(in), {}};
    };

    Vector<uint64_t>     shown;
    SetMaterialAlbedoCmd command(file, AssetID{42}, [&](AssetID id) { shown.push_back(static_cast<uint64_t>(id)); });
    command.execute();

    MaterialDesc desc;
    REQUIRE(read_material_source(file, desc));
    CHECK(desc.albedo_tex == AssetID{42});

    command.undo();
    CHECK(text() == original);
    CHECK(shown == Vector<uint64_t>{42, 0});
}
