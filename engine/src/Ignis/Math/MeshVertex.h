#pragma once

namespace Ignis
{

// The "standard_mesh" vertex, as cooked and drawn.
struct MeshVertex
{
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
    // Along +u; tw picks the side of the up bitangent. All zero where the uvs give no direction.
    float tx = 0.0f, ty = 0.0f, tz = 0.0f, tw = 0.0f;
};
static_assert(sizeof(MeshVertex) == 48);

// Fills the tangents from the uvs. Vertices shared by mirrored and unmirrored uvs are split, which rewrites indices
// without reordering triangles.
void generate_tangents(Vector<MeshVertex>& vertices, Vector<uint32_t>& indices);

} // namespace Ignis
