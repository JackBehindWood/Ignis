#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Scene/Components/Components.h>

#include "Editing/AssetAssignment.h"
#include "Editing/ScriptAssignment.h"

using namespace Ignis;

namespace
{
AssetDragPayload payload(AssetKind kind, const char* rel, const char* extension)
{
    AssetDragPayload out{};
    out.count         = 1;
    out.items[0].kind = kind;
    std::snprintf(out.items[0].rel_path, sizeof(out.items[0].rel_path), "%s", rel);
    std::snprintf(out.items[0].extension, sizeof(out.items[0].extension), "%s", extension);
    return out;
}
} // namespace

TEST_CASE("assignment: a slot takes only its own kind of asset")
{
    CHECK(slot_kind(AssetType::Mesh).kind == AssetKind::Mesh);
    CHECK(slot_kind(AssetType::Texture2D).kind == AssetKind::Texture);
    CHECK(fits_slot(payload(AssetKind::Mesh, "a.glb", ".glb"), AssetType::Mesh));
    CHECK_FALSE(fits_slot(payload(AssetKind::Texture, "a.png", ".png"), AssetType::Mesh));
    CHECK_FALSE(fits_slot(AssetDragPayload{}, AssetType::Mesh));
}

TEST_CASE("assignment: material slots follow their mesh")
{
    MeshRendererComponent renderer;
    renderer.mesh_id = AssetID{1};

    set_material_slot(renderer.materials, 3, 1, AssetID{9});
    CHECK(renderer.materials == Vector<AssetID>{AssetID{0}, AssetID{9}, AssetID{0}});

    int        imports = 0;
    const auto import  = [&](AssetID)
    {
        ++imports;
        return Vector<AssetID>{AssetID{4}};
    };
    replace_material_slots(renderer, AssetID{1}, import);
    CHECK(imports == 0);
    replace_material_slots(renderer, AssetID{2}, import);
    CHECK(renderer.materials == Vector<AssetID>{AssetID{4}});
}

TEST_CASE("assignment: a script is dropped as its header, and a new class drops the old values")
{
    CHECK(is_script_drop(payload(AssetKind::Script, "s/Player.h", ".h")));
    CHECK_FALSE(is_script_drop(payload(AssetKind::Script, "s/Player.cpp", ".cpp")));
    CHECK(script_name(payload(AssetKind::Script, "s/Player.h", ".h")) == "Player");

    ScriptComponent component;
    component.script_class     = "Player";
    component.saved_properties = "speed: 2";
    assign_script(component, "Player");
    CHECK(component.saved_properties == "speed: 2");
    assign_script(component, "Enemy");
    CHECK(component.saved_properties.empty());
}

TEST_CASE("assignment: edited values are merged into what was saved, keeping unknown keys")
{
    Reflect::register_all_scene_components();
    const auto&        type = Reflect::TypeOf<TransformComponent>::get();
    TransformComponent object;
    String             saved = "gone: 5";

    load_values(type, &object, saved);
    const String before = save_values(type, &object);
    CHECK_FALSE(merge_values(type, &object, before, saved));

    object.position.x = 2.0f;
    REQUIRE(merge_values(type, &object, before, saved));
    CHECK(saved.find("gone: 5") != String::npos);

    TransformComponent reloaded;
    load_values(type, &reloaded, saved);
    CHECK(reloaded.position.x == 2.0f);
}

TEST_CASE("assignment: a material asset becomes the entity's own, with another albedo")
{
    MaterialDesc desc;
    desc.roughness_factor = 0.2f;
    desc.normal_tex       = AssetID{7};
    desc.albedo_tex       = AssetID{3};
    desc.alpha_cutoff     = 0.5f;

    const MaterialComponent own = own_material(desc, AssetID{42});
    CHECK_FALSE(own.material_id);
    CHECK(own.albedo_tex == AssetID{42});
    CHECK(own.normal_tex == AssetID{7});
    CHECK(own.roughness_factor == 0.2f);
    CHECK(own.alpha_cutoff == 0.0f);

    desc.alpha_mode = AlphaMode::Mask;
    CHECK(own_material(desc, AssetID{42}).alpha_cutoff == 0.5f);
}
