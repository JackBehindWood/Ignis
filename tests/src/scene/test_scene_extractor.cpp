#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/SceneExtractor.h"

using namespace Ignis;

TEST_CASE("A mirrored mesh straddling the frustum edge is not culled")
{
    IgnisTests::init_renderer();

    constexpr uint64_t k_mesh = 0x5EED;
    Renderer::get_resource_cache().register_mesh(k_mesh, RenderMesh::create_batched({0.0f, 0.0f, 0.0f}, 1.0f, {}));

    Scene  scene;
    Entity entity                                         = scene.create_entity_raw();
    entity.add_component<MeshRendererComponent>().mesh_id = AssetID(k_mesh);

    // 90 degrees of view puts the side planes at |x| = z, so this centre is just inside the edge.
    TransformComponent& transform = entity.add_component<TransformComponent>();
    transform.position            = {9.8f, 0.0f, 10.0f};

    const CameraData camera = CameraData::from_matrices(
        Math::look_at(Math::Vec3f{0.0f, 0.0f, 0.0f}, Math::Vec3f{0.0f, 0.0f, 1.0f}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
        Math::perspective(Math::radians(90.0f), 1.0f, 0.1f, 100.0f), {0.0f, 0.0f, 0.0f});

    SceneExtractor extractor;
    extractor.prepare(scene);
    // The extractor only culls the opaques itself when the GPU does not.
    Renderer::set_gpu_culling(false);

    for (const float scale : {1.0f, -1.0f})
    {
        transform.scale = {scale, scale, scale};
        CHECK(extractor.extract(scene, camera).fwd_proxies.size() == 1);
    }
    Renderer::set_gpu_culling(true);
}
