#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Resources/Material.h"

using namespace Ignis;

TEST_SUITE("MaterialParams")
{
    TEST_CASE("an_edit_leaves_the_buffer_that_recorded_draws_still_read")
    {
        IgnisTests::init_renderer();
        PBRMaterialParams before;
        PBRMaterialParams after;
        after.metallic_factor = before.metallic_factor + 0.5f;

        GRIBufferDesc desc;
        desc.size               = sizeof(PBRMaterialParams);
        desc.usage              = GRIBufferUsage::UniformBuffer;
        const GRIBufferPtr held = RenderSystem::get_gri()->create_buffer(desc, &before);
        Material           material(nullptr, nullptr, nullptr, held, {}, {}, before);

        material.update_pbr_params(after);

        REQUIRE(material.get_params_buffer() != held.get());
        CHECK(std::memcmp(held->get_mapped_data(), &before, sizeof(before)) == 0);
        CHECK(std::memcmp(material.get_params_buffer()->get_mapped_data(), &after, sizeof(after)) == 0);

        CHECK(held->ref_count() == 2);
        Renderer::begin_frame(nullptr);
        CHECK(held->ref_count() == 1);
        Renderer::end_frame();
    }
}
