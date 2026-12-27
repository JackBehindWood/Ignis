#include "edpch.h"
#include "EditorPrimitives.h"
#include "Ignis/Rendering/Renderer.h"
#include "Ignis/Rendering/MaterialFactory.h"
#include "Ignis/Rendering/RenderMesh.h"
#include "Ignis/Rendering/RenderSystem.h"
#include "Ignis/Rendering/StaticGeometryBatcher.h"
#include "Ignis/Rendering/PBRMaterialParams.h"

namespace Ignis
{

namespace
{

struct PrimVertex
{
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
};

static const PrimVertex k_tri_verts[] = {
    {0.000f, 0.500f, 0.f, 0, 0, 1, 0.5f, 0.0f},
    {-0.433f, -0.250f, 0.f, 0, 0, 1, 0.0f, 1.0f},
    {0.433f, -0.250f, 0.f, 0, 0, 1, 1.0f, 1.0f},
};
static const uint32_t k_tri_indices[] = {0, 1, 2};

static const PrimVertex k_quad_verts[] = {
    {-0.5f, -0.5f, 0.f, 0, 0, 1, 0, 1},
    {0.5f, -0.5f, 0.f, 0, 0, 1, 1, 1},
    {0.5f, 0.5f, 0.f, 0, 0, 1, 1, 0},
    {-0.5f, 0.5f, 0.f, 0, 0, 1, 0, 0},
};
static const uint32_t k_quad_indices[] = {0, 1, 2, 0, 2, 3};

static const PrimVertex k_cube_verts[] = {
    {0.5f, -0.5f, -0.5f, 1, 0, 0, 0, 1},   {0.5f, 0.5f, -0.5f, 1, 0, 0, 0, 0},    {0.5f, 0.5f, 0.5f, 1, 0, 0, 1, 0},
    {0.5f, -0.5f, 0.5f, 1, 0, 0, 1, 1},    {-0.5f, -0.5f, 0.5f, -1, 0, 0, 0, 1},  {-0.5f, 0.5f, 0.5f, -1, 0, 0, 0, 0},
    {-0.5f, 0.5f, -0.5f, -1, 0, 0, 1, 0},  {-0.5f, -0.5f, -0.5f, -1, 0, 0, 1, 1}, {0.5f, 0.5f, 0.5f, 0, 1, 0, 0, 1},
    {0.5f, 0.5f, -0.5f, 0, 1, 0, 0, 0},    {-0.5f, 0.5f, -0.5f, 0, 1, 0, 1, 0},   {-0.5f, 0.5f, 0.5f, 0, 1, 0, 1, 1},
    {0.5f, -0.5f, -0.5f, 0, -1, 0, 0, 1},  {0.5f, -0.5f, 0.5f, 0, -1, 0, 0, 0},   {-0.5f, -0.5f, 0.5f, 0, -1, 0, 1, 0},
    {-0.5f, -0.5f, -0.5f, 0, -1, 0, 1, 1}, {-0.5f, -0.5f, 0.5f, 0, 0, 1, 0, 1},   {0.5f, -0.5f, 0.5f, 0, 0, 1, 1, 1},
    {0.5f, 0.5f, 0.5f, 0, 0, 1, 1, 0},     {-0.5f, 0.5f, 0.5f, 0, 0, 1, 0, 0},    {0.5f, -0.5f, -0.5f, 0, 0, -1, 0, 1},
    {-0.5f, -0.5f, -0.5f, 0, 0, -1, 1, 1}, {-0.5f, 0.5f, -0.5f, 0, 0, -1, 1, 0},  {0.5f, 0.5f, -0.5f, 0, 0, -1, 0, 0},
};
static const uint32_t k_cube_indices[] = {
    0,  1,  2,  0,  2,  3,  4,  5,  6,  4,  6,  7,  8,  9,  10, 8,  10, 11,
    12, 13, 14, 12, 14, 15, 16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
};

static const PrimVertex k_pyramid_verts[] = {
    {0.5f, -0.5f, 0.5f, 0, -1, 0, 1, 0},
    {-0.5f, -0.5f, 0.5f, 0, -1, 0, 0, 0},
    {-0.5f, -0.5f, -0.5f, 0, -1, 0, 0, 1},
    {0.5f, -0.5f, -0.5f, 0, -1, 0, 1, 1},
    {-0.5f, -0.5f, 0.5f, 0, 0.4472f, 0.8944f, 0, 0},
    {0.5f, -0.5f, 0.5f, 0, 0.4472f, 0.8944f, 1, 0},
    {0.0f, 0.5f, 0.0f, 0, 0.4472f, 0.8944f, 0.5f, 1},
    {0.5f, -0.5f, 0.5f, 0.8944f, 0.4472f, 0, 0, 0},
    {0.5f, -0.5f, -0.5f, 0.8944f, 0.4472f, 0, 1, 0},
    {0.0f, 0.5f, 0.0f, 0.8944f, 0.4472f, 0, 0.5f, 1},
    {0.5f, -0.5f, -0.5f, 0, 0.4472f, -0.8944f, 0, 0},
    {-0.5f, -0.5f, -0.5f, 0, 0.4472f, -0.8944f, 1, 0},
    {0.0f, 0.5f, 0.0f, 0, 0.4472f, -0.8944f, 0.5f, 1},
    {-0.5f, -0.5f, -0.5f, -0.8944f, 0.4472f, 0, 0, 0},
    {-0.5f, -0.5f, 0.5f, -0.8944f, 0.4472f, 0, 1, 0},
    {0.0f, 0.5f, 0.0f, -0.8944f, 0.4472f, 0, 0.5f, 1},
};
static const uint32_t k_pyramid_indices[] = {
    0, 1, 2, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
};

static void build_circle(Vector<PrimVertex>& verts, Vector<uint32_t>& indices, int segs = 32)
{
    verts.reserve(static_cast<size_t>(segs + 1));
    indices.reserve(static_cast<size_t>(segs * 3));

    verts.push_back({0, 0, 0, 0, 0, 1, 0.5f, 0.5f});
    for (int i = 0; i < segs; ++i)
    {
        const float a  = static_cast<float>(i) * 2.0f * static_cast<float>(Math::pi) / static_cast<float>(segs);
        const float cx = Math::cos(a) * 0.5f;
        const float cy = Math::sin(a) * 0.5f;
        verts.push_back({cx, cy, 0, 0, 0, 1, 0.5f + cx, 0.5f + cy});
    }
    for (int i = 0; i < segs; ++i)
    {
        indices.push_back(0);
        indices.push_back(static_cast<uint32_t>(1 + i));
        indices.push_back(static_cast<uint32_t>(1 + (i + 1) % segs));
    }
}

static void build_sphere(Vector<PrimVertex>& verts, Vector<uint32_t>& indices, int rings = 16, int segs = 32)
{
    verts.reserve(static_cast<size_t>((rings + 1) * (segs + 1)));
    indices.reserve(static_cast<size_t>(rings * segs * 6));

    const float k_pi = static_cast<float>(Math::pi);
    for (int r = 0; r <= rings; ++r)
    {
        const float phi = k_pi * static_cast<float>(r) / static_cast<float>(rings);
        const float sp  = Math::sin(phi);
        const float cp  = Math::cos(phi);
        for (int s = 0; s <= segs; ++s)
        {
            const float theta = 2.0f * k_pi * static_cast<float>(s) / static_cast<float>(segs);
            const float nx    = sp * Math::cos(theta);
            const float ny    = cp;
            const float nz    = sp * Math::sin(theta);
            verts.push_back({0.5f * nx, 0.5f * ny, 0.5f * nz, nx, ny, nz,
                             static_cast<float>(s) / static_cast<float>(segs),
                             static_cast<float>(r) / static_cast<float>(rings)});
        }
    }
    for (int r = 0; r < rings; ++r)
    {
        for (int s = 0; s < segs; ++s)
        {
            const uint32_t i0 = static_cast<uint32_t>(r * (segs + 1) + s);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + static_cast<uint32_t>(segs + 1);
            const uint32_t i3 = i2 + 1;
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i1);
            indices.push_back(i3);
            indices.push_back(i2);
        }
    }
}

static void register_prim(int index, const PrimVertex* verts, uint32_t vertex_count, const uint32_t* indices,
                          uint32_t index_count, float radius)
{
    const uint64_t       key       = EditorPrimitives::prim_mesh_key(index);
    const uint32_t       byte_size = vertex_count * static_cast<uint32_t>(sizeof(PrimVertex));
    const Math::Vec3f    center    = {0.0f, 0.0f, 0.0f};
    RenderResourceCache& cache     = Renderer::get_resource_cache();

    const MeshSlot slot = StaticGeometryBatcher::get().register_mesh(key, verts, byte_size, indices, index_count);
    cache.register_mesh(key, RenderMesh::create_batched(center, radius, slot));
    cache.register_mesh(
        EditorPrimitives::thumbnail_mesh_key(key),
        RenderMesh::create(verts, byte_size, indices, index_count, GRIIndexFormat::Uint32, center, radius));
}

// Flat shapes need a back face: scene materials cull it, and the default camera looks from that side.
static void register_flat_prim(int index, Vector<PrimVertex> verts, Vector<uint32_t> indices, float radius)
{
    const uint32_t front_vertices = static_cast<uint32_t>(verts.size());
    const size_t   front_indices  = indices.size();
    for (uint32_t i = 0; i < front_vertices; ++i)
    {
        PrimVertex back = verts[i];
        back.nz         = -back.nz;
        verts.push_back(back);
    }
    for (size_t i = 0; i < front_indices; i += 3)
    {
        indices.push_back(front_vertices + indices[i]);
        indices.push_back(front_vertices + indices[i + 2]);
        indices.push_back(front_vertices + indices[i + 1]);
    }
    register_prim(index, verts.data(), static_cast<uint32_t>(verts.size()), indices.data(),
                  static_cast<uint32_t>(indices.size()), radius);
}

} // namespace

static const char* k_prim_names[] = {"Triangle", "Plane", "Cube", "Circle", "Sphere", "Pyramid"};

static Entity spawn_prim(Scene& scene, int idx, StringView name)
{
    const StringView resolved = name.empty() ? StringView(k_prim_names[idx]) : name;
    Entity           e        = scene.create_entity(resolved);

    TransformComponent trans;
    e.add_component<TransformComponent>(trans);

    MeshRendererComponent mrc;
    mrc.mesh_id = AssetID{EditorPrimitives::prim_mesh_key(idx)};
    e.add_component<MeshRendererComponent>(mrc);

    e.add_component<MaterialComponent>();

    return e;
}

Entity EditorPrimitives::spawn(Scene& scene, PrimShape shape, StringView name)
{
    return spawn_prim(scene, static_cast<int>(shape), name);
}

Entity EditorPrimitives::spawn_cube(Scene& scene)
{
    return spawn_prim(scene, 2, {});
}
Entity EditorPrimitives::spawn_sphere(Scene& scene)
{
    return spawn_prim(scene, 4, {});
}
Entity EditorPrimitives::spawn_quad(Scene& scene)
{
    return spawn_prim(scene, 1, {});
}
Entity EditorPrimitives::spawn_pyramid(Scene& scene)
{
    return spawn_prim(scene, 5, {});
}

void EditorPrimitives::init()
{
    const RendererConfig& cfg = Renderer::get_config();

    SharedPtr<RenderShader> vs = Renderer::get_global_cache().get_pbr_vs();
    SharedPtr<RenderShader> ps = Renderer::get_global_cache().get_pbr_ps();

    if (vs && ps)
    {
        GRIRasterDesc raster;
        raster.cull_mode = GRICullMode::None;

        const GlobalEngineCache& gec = Renderer::get_global_cache();
        PBRMaterialParams        pmp;
        pmp.albedo_tex    = gec.get_default_white_idx();
        pmp.normal_tex    = gec.get_default_normal_idx();
        pmp.roughness_tex = gec.get_default_white_idx();
        pmp.metallic_tex  = gec.get_default_white_idx();
        pmp.ao_tex        = gec.get_default_white_idx();
        pmp.emissive_tex  = gec.get_default_black_idx();
        GRIBufferDesc buf_desc;
        buf_desc.size           = sizeof(PBRMaterialParams);
        buf_desc.usage          = GRIBufferUsage::UniformBuffer;
        GRIBufferPtr params_buf = RenderSystem::get_gri()->create_buffer(buf_desc, &pmp);

        SharedPtr<Material> mat = Renderer::get_material_factory().create_with_params(
            vs, ps, "standard_mesh", cfg.render_target_format, cfg.depth_format, {}, raster, {}, std::move(params_buf));
        Renderer::get_resource_cache().register_material(prim_material_key(), mat);
    }

    register_flat_prim(0, {std::begin(k_tri_verts), std::end(k_tri_verts)},
                       {std::begin(k_tri_indices), std::end(k_tri_indices)}, 0.5f);
    register_flat_prim(1, {std::begin(k_quad_verts), std::end(k_quad_verts)},
                       {std::begin(k_quad_indices), std::end(k_quad_indices)}, 0.7071068f);
    register_prim(2, k_cube_verts, std::size(k_cube_verts), k_cube_indices, std::size(k_cube_indices), 0.8660254f);

    Vector<PrimVertex> verts;
    Vector<uint32_t>   indices;
    build_circle(verts, indices);
    register_flat_prim(3, std::move(verts), std::move(indices), 0.5f);

    verts.clear();
    indices.clear();
    build_sphere(verts, indices);
    register_prim(4, verts.data(), static_cast<uint32_t>(verts.size()), indices.data(),
                  static_cast<uint32_t>(indices.size()), 0.5f);
    register_prim(5, k_pyramid_verts, std::size(k_pyramid_verts), k_pyramid_indices, std::size(k_pyramid_indices),
                  0.8660254f);
}

} // namespace Ignis
