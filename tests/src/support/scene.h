#pragma once

#include "gpu.h"
#include "Ignis/Rendering/Resources/PrimitiveMeshes.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/SceneExtractor.h"
#include "Ignis/Rendering/Pipeline/SceneRenderer.h"

namespace IgnisTests
{

struct Image
{
    uint32_t               size = 0;
    Ignis::Vector<uint8_t> bgra;

    // Display values 0..255; x and y run from -1 (left, bottom) to 1.
    Ignis::Math::Vec3f at(float x, float y) const
    {
        const uint32_t px = static_cast<uint32_t>((x * 0.5f + 0.5f) * (size - 1) + 0.5f);
        const uint32_t py = static_cast<uint32_t>((0.5f - y * 0.5f) * (size - 1) + 0.5f);
        REQUIRE(x >= -1.0f);
        REQUIRE(x <= 1.0f);
        REQUIRE(y >= -1.0f);
        REQUIRE(y <= 1.0f);
        const uint8_t* p = &bgra[(py * size + px) * 4];
        return {float(p[2]), float(p[1]), float(p[0])};
    }
};

// A primitive with an inline material, its geometry registered as the editor would.
inline Ignis::Entity add_shape(Ignis::Scene& scene, Ignis::PrimitiveShape shape, Ignis::Math::Vec3f position = {},
                               Ignis::Math::Vec3f scale = {1.0f, 1.0f, 1.0f})
{
    using namespace Ignis;
    init_renderer();
    const uint64_t       key   = 0x7E57'0000u + static_cast<uint32_t>(shape);
    RenderResourceCache& cache = Renderer::get_resource_cache();
    if (!cache.find_mesh(key))
    {
        const PrimitiveGeometry geometry = make_primitive(shape);
        const MeshSlot          slot     = StaticGeometryBatcher::get().register_mesh(
            key, geometry.vertices.data(), static_cast<uint32_t>(geometry.vertices.size() * sizeof(PrimitiveVertex)),
            geometry.indices.data(), static_cast<uint32_t>(geometry.indices.size()));
        cache.register_mesh(key, RenderMesh::create_batched({}, geometry.bounds_radius, slot));
        StaticGeometryBatcher::get().flush_to_gpu();
    }

    Entity entity                                         = scene.create_entity("shape");
    auto&  transform                                      = entity.add_component<TransformComponent>();
    transform.position                                    = position;
    transform.scale                                       = scale;
    entity.add_component<MeshRendererComponent>().mesh_id = AssetID{key};
    entity.add_component<MaterialComponent>();
    return entity;
}

// Turns a light, which has a transform by having the light.
inline void aim(Ignis::Entity light, Ignis::Math::Vec3f direction)
{
    light.get_component<Ignis::TransformComponent>().rotation = Ignis::Math::light_rotation(direction);
}

inline Ignis::CameraData look_from(Ignis::Math::Vec3f eye, Ignis::Math::Vec3f target = {})
{
    using namespace Ignis;
    return CameraData::from_matrices(Math::look_at(eye, target, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                                     Math::perspective_reversed(0.7854f, 1.0f, 0.1f, 100.0f), eye);
}

// Extract, draw and tonemap, as a viewport frame does.
inline Image render(Ignis::Scene& scene, const Ignis::CameraData& camera, uint32_t size = 64, uint32_t debug_mode = 0,
                    bool clustered = true)
{
    using namespace Ignis;
    init_renderer();

    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(size, size);
    view.debug_mode       = debug_mode;
    view.clustered_lights = clustered;

    Renderer::begin_frame(nullptr);
    RGBuilder builder;
    renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();

    Image image;
    image.size = size;
    RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
    return image;
}

} // namespace IgnisTests
