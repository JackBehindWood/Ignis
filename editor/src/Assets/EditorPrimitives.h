#pragma once

#include <Ignis.h>

namespace Ignis
{

enum class PrimShape : int
{
    Triangle = 0,
    Quad     = 1,
    Cube     = 2,
    Circle   = 3,
    Sphere   = 4,
    Pyramid  = 5,
    Count
};

class EditorPrimitives
{
public:
    static void init();

    static constexpr uint64_t prim_mesh_key(int index)
    {
        return 0xED17'0000'0000'0001ULL + static_cast<uint64_t>(index);
    }
    // Scene meshes live in the batcher without buffers of their own, so thumbnails use a second entry.
    static constexpr uint64_t thumbnail_mesh_key(uint64_t mesh_key)
    {
        return mesh_key ^ 0x4000'0000'0000'0000ULL;
    }
    // A denser sphere than the scene's, for the material preview.
    static constexpr uint64_t k_preview_sphere_key = 0xED17'0000'0000'0100ULL;
    static constexpr int      prim_count()
    {
        return static_cast<int>(PrimShape::Count);
    }
};

} // namespace Ignis
