#pragma once

#include "Ignis/Asset/AssetMaterial.h"

namespace Ignis
{

struct GltfImage
{
    Path            file;  // set when the image is a file of its own
    Vector<uint8_t> bytes; // set when it is embedded
    bool            jpeg = false;
};

struct GltfMaterial
{
    String       name;
    MaterialDesc desc; // texture ids unset
    // Indices into GltfScene::images, -1 for none.
    int  albedo = -1, normal = -1, metallic_roughness = -1, occlusion = -1, emissive = -1;
    bool authored = false; // false: the primitive named no material
};

// The default scene's triangles with node transforms applied, converted to the left-handed world.
struct GltfScene
{
    Vector<Array<float, 3>> positions;
    Vector<Array<float, 3>> normals;
    Vector<Array<float, 2>> uvs;
    Vector<uint32_t>        indices;
    Vector<uint32_t>        triangle_material; // index into materials
    Vector<GltfMaterial>    materials;         // the ones used, in submesh order
    Vector<GltfImage>       images;
};

// Reads .gltf or .glb. False with a reason for invalid files and for features the engine does not support.
bool load_gltf(const Path& path, GltfScene& out, String& error);

// Writes a .mat (and embedded textures) beside the source for each material, never overwriting one, and imports
// them. One id per submesh; null where the source named no material.
Vector<AssetID> import_gltf_materials(const Path& source);

bool is_gltf_path(const Path& path);

} // namespace Ignis
