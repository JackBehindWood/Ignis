#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Resources/RangeAllocator.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

using namespace Ignis;

namespace
{

SharedPtr<RenderTexture2D> make_texture()
{
    GRITexture2DDesc desc;
    desc.width  = 1;
    desc.height = 1;
    desc.format = GRIPixelFormat::RGBA8Unorm;
    return create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(desc), 1u, 1u, desc.format);
}

} // namespace

TEST_SUITE("ResourceReuse")
{
    TEST_CASE("released_ranges_merge_and_are_filled_first")
    {
        RangeAllocator ranges;
        CHECK(ranges.allocate(4) == 0);
        CHECK(ranges.allocate(4) == 4);
        CHECK(ranges.allocate(4) == 8);
        ranges.release(0, 4);
        ranges.release(4, 4);
        CHECK(ranges.allocate(8) == 0);
        ranges.release(8, 4);
        CHECK(ranges.allocate(6) == 8);
        CHECK(ranges.end() == 14);
    }

    TEST_CASE("a_reloaded_mesh_replaces_its_geometry_without_moving_others")
    {
        IgnisTests::init_gpu();
        StaticGeometryBatcher& batcher = StaticGeometryBatcher::get();
        const Vector<uint8_t>  vertices(48 * 8, 0);
        const Vector<uint32_t> indices(12, 0);
        const uint64_t         first_key  = 0x1111'0001;
        const uint64_t         second_key = 0x1111'0002;

        const MeshSlot first  = batcher.register_mesh(first_key, vertices.data(), 48 * 3, indices.data(), 3);
        const MeshSlot second = batcher.register_mesh(second_key, vertices.data(), 48 * 3, indices.data(), 3);
        const MeshSlot bigger = batcher.register_mesh(first_key, vertices.data(), 48 * 8, indices.data(), 12);
        CHECK(bigger.index_count == 12);
        CHECK(bigger.base_vertex > second.base_vertex);

        // The space the first version used is filled again.
        const MeshSlot reused = batcher.register_mesh(0x1111'0003, vertices.data(), 48 * 3, indices.data(), 3);
        CHECK(reused.base_vertex == first.base_vertex);
        CHECK(reused.first_index == first.first_index);
    }

    TEST_CASE("a_destroyed_texture_gives_its_bindless_slot_back")
    {
        IgnisTests::init_renderer();
        SharedPtr<RenderTexture2D> first = make_texture();
        const uint32_t             slot  = first->get_bindless_index();
        first.reset();

        const SharedPtr<RenderTexture2D> second = make_texture();
        CHECK(second->get_bindless_index() == slot);
        const SharedPtr<RenderTexture2D> third = make_texture();
        CHECK(third->get_bindless_index() != slot);
    }
}
