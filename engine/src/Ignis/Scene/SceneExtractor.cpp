#include "igpch.h"
#include "Ignis/Rendering/Modules/Lux/LuxScene.h"
#include "SceneExtractor.h"
#include "Ignis/Asset/AssetColourLut.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Components/Components.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Rendering/Materials/Material.h"
#include "Ignis/Rendering/Materials/PBRMaterialParams.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Modules/Atmosphere/SkySettings.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenEffectSettings.h"
#include "Ignis/Rendering/Modules/Post/PostSettings.h"
#include "Ignis/Rendering/Modules/Shadow/ContactShadowSettings.h"
#include "Ignis/Scene/MaterialResolver.h"
#include "Ignis/Rendering/Resources/VertexDeclarationRegistry.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"
#include "Ignis/Math/Frustum.h"
#include "Ignis/Scene/AtmosphereSun.h"

namespace Ignis
{

namespace
{
// Names an entity's light from frame to frame.
uint64_t light_key(const Scene& scene, entt::entity e)
{
    const IDComponent* id = scene.registry().try_get<IDComponent>(e);
    return id ? static_cast<uint64_t>(id->id) : static_cast<uint64_t>(e);
}

template <typename T>
struct TypeTag
{
    using Type = T;
};

} // namespace

void register_scene_mesh(uint64_t key, const AssetMesh& mesh)
{
    const MeshSlot slot = StaticGeometryBatcher::get().register_mesh(
        key, mesh.get_vertices().data(), static_cast<uint32_t>(mesh.get_vertices().size()), mesh.get_indices().data(),
        static_cast<uint32_t>(mesh.get_indices().size()));

    SharedPtr<RenderMesh> render_mesh =
        RenderMesh::create_batched(mesh.get_bounds_center(), mesh.get_bounds_radius(), slot);
    Vector<RenderSubmesh> submeshes;
    for (const MeshSubmesh& submesh : mesh.get_submeshes())
    {
        submeshes.push_back({{slot.first_index + submesh.first_index, slot.base_vertex, submesh.index_count},
                             submesh.bounds_center,
                             submesh.bounds_radius});
    }
    render_mesh->set_submeshes(std::move(submeshes));
    Renderer::get_resource_cache().register_mesh(key, std::move(render_mesh));
}

void SceneExtractor::prepare(Scene& scene)
{
    for (auto [e, grading] : scene.registry().view<ColourGradingComponent>().each())
    {
        prepare_lut(grading.lut);
    }
    AssetManager& am = AssetManager::get();

    // Fallback material — created once; used for any entity whose material isn't ready.
    if (!Renderer::get_resource_cache().find_material(k_fallback_material_key))
    {
        SharedPtr<RenderShader> vs = Renderer::get_global_cache().get_pbr_vs();
        SharedPtr<RenderShader> ps = Renderer::get_global_cache().get_pbr_ps();
        if (vs && ps)
        {
            PBRMaterialParams defaults{};
            defaults.normal_tex          = Renderer::get_global_cache().get_default_normal_idx();
            SharedPtr<Material> fallback = Renderer::get_material_factory().create_with_params(
                vs, ps, "standard_mesh", Renderer::get_scene_layout(), {}, {}, {}, true, defaults, nullptr,
                Renderer::get_global_cache().get_gbuffer_ps(false), Renderer::get_global_cache().get_prepass_ps(false));
            Renderer::get_resource_cache().register_material(k_fallback_material_key, std::move(fallback));
        }
    }

    // Mesh registration.
    {
        auto view = scene.registry().view<MeshRendererComponent>();
        for (auto [entity, mesh_comp] : view.each())
        {
            const uint64_t key = static_cast<uint64_t>(mesh_comp.mesh_id);
            // Not has_mesh: the batcher keeps its slot when a reload evicts the RenderMesh.
            if (!mesh_comp.mesh_id || Renderer::get_resource_cache().find_mesh(key))
            {
                continue;
            }

            SharedPtr<AssetMesh> asset_mesh = am.get_asset_as<AssetMesh>(mesh_comp.mesh_id);
            if (!asset_mesh)
            {
                if (am.get_state(mesh_comp.mesh_id) == AssetState::Unloaded)
                {
                    am.load_deferred(mesh_comp.mesh_id);
                }
                continue;
            }

            register_scene_mesh(key, *asset_mesh);
        }
        StaticGeometryBatcher::get().flush_to_gpu();
    }

    for (auto [entity, mesh_comp] : scene.registry().view<MeshRendererComponent>().each())
    {
        for (const AssetID material : mesh_comp.materials)
        {
            if (material)
            {
                resolve_material(material);
            }
        }
    }

    // A reload may give a texture another index, so the settled ones are looked at again.
    if (m_settled_revision != Renderer::get_resource_cache().revision())
    {
        m_settled_revision = Renderer::get_resource_cache().revision();
        m_settled_materials.clear();
    }

    // Material and PSO compilation — file-backed and inline PBR paths.
    {
        auto view = scene.registry().view<MaterialComponent, IDComponent>();
        for (auto [entity, mat_comp, id_comp] : view.each())
        {
            if (mat_comp.material_id)
            {
                resolve_material(mat_comp.material_id);
            }
            else
            {
                const uint64_t key     = material_cache_key(mat_comp, id_comp.id);
                const auto     settled = m_settled_materials.find(key);
                if (settled != m_settled_materials.end() &&
                    std::memcmp(&settled->second, &mat_comp, sizeof(mat_comp)) == 0 &&
                    Renderer::get_resource_cache().find_material(key))
                {
                    continue;
                }
                const MaterialDesc        desc     = to_material_desc(mat_comp);
                const bool                loaded   = request_material_textures(desc);
                const SharedPtr<Material> material = resolve_inline_material(key, desc);
                if (loaded && material && !material->is_placeholder())
                {
                    std::memcpy(&m_settled_materials[key], &mat_comp, sizeof(mat_comp));
                }
                else
                {
                    m_settled_materials.erase(key);
                }
            }
        }
    }
}

void SceneExtractor::prepare_lut(AssetID id)
{
    if (!id)
    {
        return;
    }
    AssetManager&             assets = AssetManager::get();
    SharedPtr<AssetColourLut> asset  = assets.get_asset_as<AssetColourLut>(id);
    if (!asset)
    {
        asset = assets.load_sync<AssetColourLut>(id);
    }
    if (!asset || (asset == m_lut_asset && id == m_lut_id))
    {
        return;
    }
    GRITexture2DDesc desc;
    desc.width             = asset->get_size();
    desc.height            = asset->get_size();
    desc.depth             = asset->get_size();
    desc.format            = GRIPixelFormat::RGBA16Float;
    desc.initial_data      = asset->get_texels().data();
    desc.initial_data_size = asset->get_texels().size();
    m_lut                  = RenderSystem::get_gri()->create_texture2d(desc);
    m_lut_asset            = asset;
    m_lut_id               = id;
}

void SceneExtractor::add_punctual_lights(const Scene& scene, const CameraData& camera)
{
    m_light_scratch.clear();
    m_scene.all_local_lights.clear();

    const auto add = [&](entt::entity e, GPULightData light, float source_size)
    {
        m_scene.all_local_lights.push_back(light);
        if (!Math::frustum_contains_sphere(camera.frustum, light.position, light.radius))
        {
            return;
        }
        const float distance  = (light.position - camera.position).length();
        const float coverage  = light.radius / Math::max(Math::max(distance, light.radius), 1e-4f);
        const float luminance = 0.2126f * light.color.x + 0.7152f * light.color.y + 0.0722f * light.color.z;
        m_light_scratch.push_back({luminance * light.intensity * coverage * coverage,
                                   static_cast<uint32_t>(e),
                                   {light_key(scene, e), source_size},
                                   light});
    };

    for (auto [e, lc] : scene.registry().view<PointLightComponent>().each())
    {
        GPULightData gl;
        gl.position     = scene.registry().get<TransformComponent>(e).position;
        gl.radius       = lc.radius;
        gl.color        = lc.color;
        gl.intensity    = lc.intensity / (4.0f * static_cast<float>(Math::pi)); // lumens to candela
        gl.volumetric   = lc.volumetric_intensity;
        gl.shadow_index = lc.cast_shadows ? 0 : -1;
        add(e, gl, lc.source_radius);
    }

    for (auto [e, lc] : scene.registry().view<SpotLightComponent>().each())
    {
        GPULightData gl;
        gl.type                      = LightType::Spot;
        const TransformComponent& tc = scene.registry().get<TransformComponent>(e);
        gl.position                  = tc.position;
        gl.radius                    = lc.radius;
        gl.color                     = lc.color;
        gl.intensity                 = lc.intensity / static_cast<float>(Math::pi);
        gl.volumetric                = lc.volumetric_intensity;
        gl.direction                 = tc.light_direction();

        // Half angles in degrees, 0 <= inner < outer <= 90 (KHR_lights_punctual).
        const float outer     = Math::clamp(lc.outer_cone_angle, 0.1f, 90.0f);
        const float inner     = Math::clamp(lc.inner_cone_angle, 0.0f, outer);
        const float cos_outer = Math::cos(Math::radians(outer));
        gl.angle_scale        = 1.0f / Math::max(0.001f, Math::cos(Math::radians(inner)) - cos_outer);
        gl.angle_offset       = -cos_outer * gl.angle_scale;
        gl.shadow_index       = lc.cast_shadows ? 0 : -1;
        add(e, gl, lc.source_radius);
    }

    for (auto [e, lc] : scene.registry().view<RectLightComponent>().each())
    {
        const TransformComponent& tc = scene.registry().get<TransformComponent>(e);
        // A sliver would have a radiance past what the colour target holds.
        const float       half_x = 0.5f * Math::max(Math::abs(tc.scale.x), 0.05f);
        const float       half_z = 0.5f * Math::max(Math::abs(tc.scale.z), 0.05f);
        const Math::Vec3f v      = tc.rotation.rotate({0.0f, 0.0f, 1.0f}) * half_z;

        GPULightData gl;
        gl.type         = LightType::Rect;
        gl.position     = tc.position;
        gl.radius       = lc.radius;
        gl.color        = lc.color;
        gl.intensity    = lc.intensity / static_cast<float>(Math::pi); // over its area in the shader: nits
        gl.volumetric   = lc.volumetric_intensity;
        gl.direction    = tc.rotation.rotate({1.0f, 0.0f, 0.0f}) * half_x;
        gl.angle_scale  = v.x;
        gl.angle_offset = v.y;
        gl.edge_z       = v.z;
        gl.shadow_index = lc.cast_shadows ? 0 : -1;
        // The disc of the same area.
        add(e, gl, Math::sqrt(4.0f * half_x * half_z / static_cast<float>(Math::pi)));
    }

    std::stable_sort(m_light_scratch.begin(), m_light_scratch.end(), [](const RankedLight& a, const RankedLight& b)
                     { return a.score != b.score ? a.score > b.score : a.id < b.id; });

    if (m_light_scratch.size() > k_max_punctual_lights)
    {
        if (!m_warned_lights)
        {
            IG_CORE_WARN("SceneExtractor: {} lights in view, the least important past {} are dropped",
                         m_light_scratch.size(), k_max_punctual_lights);
            m_warned_lights = true;
        }
        m_light_scratch.resize(k_max_punctual_lights);
    }

    for (const RankedLight& ranked : m_light_scratch)
    {
        m_scene.lights.push_back(ranked.light);
        m_scene.shadow_sources.push_back(ranked.source);
    }
}

namespace
{

uint64_t hash_materials(const Vector<AssetID>& materials)
{
    uint64_t hash = 0xCBF2'9CE4'8422'2325ull;
    for (const AssetID id : materials)
    {
        hash = (hash ^ static_cast<uint64_t>(id)) * 0x0000'0100'0000'01B3ull;
    }
    return hash ^ materials.size();
}

uint64_t entity_material_key(const entt::registry& registry, entt::entity entity)
{
    const MaterialComponent* material = registry.try_get<MaterialComponent>(entity);
    const IDComponent*       id       = registry.try_get<IDComponent>(entity);
    return material && (material->material_id || id)
               ? material_cache_key(*material, id ? id->id : UUID{UUID::s_invalid})
               : 0;
}

} // namespace

void SceneExtractor::log_change(const CullProxy& before, const CullProxy& after)
{
    constexpr size_t k_log_size = 4096;
    if (m_scene.changes.size() >= k_log_size)
    {
        // Readers that keep up never notice the older half going.
        const auto half       = m_scene.changes.begin() + k_log_size / 2;
        m_scene.changes_since = (half - 1)->version;
        m_scene.changes.erase(m_scene.changes.begin(), half);
    }
    m_scene.changes.push_back({m_scene.table_version, before, after});
}

void SceneExtractor::place_instance(uint32_t instance, const Math::Mat4f& world, const Math::Vec3f& scale)
{
    const CullProxy& local                       = m_local_bounds[instance];
    m_scene.instance_data[instance].world_matrix = world;
    m_scene.cull_proxies[instance]               = {
        (world * Math::Vec4f(local.world_center, 1.0f)).xyz(),
        local.world_radius * Math::max(Math::abs(scale.x), Math::max(Math::abs(scale.y), Math::abs(scale.z)))};
    m_scene.row_versions[instance] = m_scene.table_version;
}

bool SceneExtractor::update_instances(const Scene& scene)
{
    const auto view  = scene.registry().view<TransformComponent, MeshRendererComponent>();
    size_t     index = 0;
    for (auto [entity, transform, mesh_comp] : view.each())
    {
        if (index >= m_records.size())
        {
            return false;
        }
        ObjectRecord& record = m_records[index++];
        if (record.entity != entity || record.mesh_key != static_cast<uint64_t>(mesh_comp.mesh_id) ||
            record.visible != mesh_comp.is_visible ||
            record.material_key != entity_material_key(scene.registry(), entity) ||
            record.listed_materials != hash_materials(mesh_comp.materials))
        {
            return false;
        }
        if (std::memcmp(&record.position, &transform.position, sizeof(record.position)) == 0 &&
            std::memcmp(&record.rotation, &transform.rotation, sizeof(record.rotation)) == 0 &&
            std::memcmp(&record.scale, &transform.scale, sizeof(record.scale)) == 0)
        {
            continue;
        }
        // Mirroring changes the winding, and so the group.
        const Math::Vec3f& s = transform.scale;
        if ((s.x * s.y * s.z < 0.0f) != (record.scale.x * record.scale.y * record.scale.z < 0.0f))
        {
            return false;
        }
        record.position         = transform.position;
        record.rotation         = transform.rotation;
        record.scale            = transform.scale;
        const Math::Mat4f world = transform.to_mat4();
        for (uint32_t i = record.first; i < record.first + record.count; ++i)
        {
            const CullProxy before    = m_scene.cull_proxies[i];
            m_previous_by_instance[i] = m_scene.instance_data[i].world_matrix;
            place_instance(i, world, transform.scale);
            m_moved_instances.push_back(i);
            if (!m_vis_scratch[i].is_transparent)
            {
                log_change(before, m_scene.cull_proxies[i]);
            }
        }
    }
    return index == m_records.size();
}

void SceneExtractor::build_instances(const Scene& scene, bool same_content)
{
    struct Old
    {
        PBRMaterialParams params;
        Math::Mat4f       world;
        CullProxy         sphere;
        DrawProxy         proxy;
    };
    const auto instance_key = [](uint64_t owner, uint32_t submesh) { return owner * 0x9E3779B97F4A7C15ull + submesh; };
    UnorderedMap<uint64_t, Old> old;
    if (same_content)
    {
        for (const ObjectRecord& record : m_records)
        {
            for (uint32_t k = 0; k < record.count; ++k)
            {
                const uint32_t i = record.first + k;
                old.emplace(instance_key(record.owner, k),
                            Old{m_scene.materials[m_scene.instance_data[i].material_index], m_previous_by_instance[i],
                                m_scene.cull_proxies[i], m_vis_scratch[i]});
            }
        }
    }

    m_records.clear();
    m_vis_scratch.clear();
    m_moved_instances.clear();
    m_local_bounds.clear();
    m_previous_by_instance.clear();
    m_material_rows.clear();
    m_row_materials.clear();
    m_scene.instance_data.clear();
    m_scene.cull_proxies.clear();
    m_scene.row_versions.clear();
    m_scene.materials.clear();
    m_scene.materials_version = m_scene.table_version;

    RenderResourceCache& cache = Renderer::get_resource_cache();
    const auto           view  = scene.registry().view<TransformComponent, MeshRendererComponent>();
    for (auto [entity, transform, mesh_comp] : view.each())
    {
        const IDComponent* id_comp = scene.registry().try_get<IDComponent>(entity);
        ObjectRecord       record;
        record.entity           = entity;
        record.owner            = id_comp ? static_cast<uint64_t>(id_comp->id) : static_cast<uint64_t>(entity);
        record.mesh_key         = static_cast<uint64_t>(mesh_comp.mesh_id);
        record.material_key     = entity_material_key(scene.registry(), entity);
        record.listed_materials = hash_materials(mesh_comp.materials);
        record.visible          = mesh_comp.is_visible;
        record.position         = transform.position;
        record.rotation         = transform.rotation;
        record.scale            = transform.scale;
        record.first            = static_cast<uint32_t>(m_vis_scratch.size());

        const SharedPtr<RenderMesh> cached_mesh = mesh_comp.is_visible ? cache.find_mesh(record.mesh_key) : nullptr;
        if (!cached_mesh)
        {
            m_records.push_back(record);
            continue;
        }

        const uint16_t               buffer_id = cache.find_mesh_id(record.mesh_key);
        const Vector<RenderSubmesh>& submeshes = cached_mesh->get_submeshes();
        const RenderSubmesh          whole{cached_mesh->get_mesh_slot(), cached_mesh->get_bounds_center(),
                                           cached_mesh->get_bounds_radius()};
        const uint32_t               submesh_count = submeshes.empty() ? 1u : static_cast<uint32_t>(submeshes.size());
        const Math::Mat4f            world         = transform.to_mat4();
        for (uint32_t submesh_index = 0; submesh_index < submesh_count; ++submesh_index)
        {
            if (m_vis_scratch.size() >= k_max_instances)
            {
                IG_CORE_ASSERT(false, "SceneExtractor: k_max_instances exceeded");
                break;
            }
            const RenderSubmesh& submesh = submeshes.empty() ? whole : submeshes[submesh_index];

            // A slot the list leaves empty takes the entity's material.
            const AssetID listed =
                submesh_index < mesh_comp.materials.size() ? mesh_comp.materials[submesh_index] : AssetID{0};
            const uint64_t slot_key = listed ? static_cast<uint64_t>(listed) : record.material_key;

            SharedPtr<Material> cached_mat   = slot_key ? cache.find_material(slot_key) : nullptr;
            const uint64_t      used_mat_key = cached_mat ? slot_key : k_fallback_material_key;
            if (!cached_mat)
            {
                cached_mat = cache.find_material(k_fallback_material_key);
            }
            if (!cached_mat)
            {
                continue;
            }

            const uint16_t material_id = cache.find_material_id(used_mat_key);
            const auto [row, added] =
                m_material_rows.try_emplace(used_mat_key, static_cast<uint32_t>(m_scene.materials.size()));
            if (added)
            {
                m_scene.materials.push_back(cached_mat->get_pbr_params());
                m_row_materials.push_back(cached_mat);
            }

            const uint32_t  instance = static_cast<uint32_t>(m_scene.instance_data.size());
            GPUInstanceData gid;
            gid.material_index = row->second;
            gid.first_index    = submesh.slot.first_index;
            gid.base_vertex    = submesh.slot.base_vertex;
            gid.draw_group     = k_no_draw_group;
            m_scene.instance_data.push_back(gid);
            m_scene.cull_proxies.push_back({});
            m_scene.row_versions.push_back(0);
            m_local_bounds.push_back({submesh.bounds_center, submesh.bounds_radius});
            place_instance(instance, world, transform.scale);

            DrawProxy dp{};
            dp.slot           = submesh.slot;
            dp.entity_index   = instance;
            dp.buffer_id      = buffer_id;
            dp.material_id    = material_id;
            dp.depth_pso_id   = material_id ^ 0x8000u;
            dp.is_transparent = cached_mat->is_transparent();
            dp.mirrored       = transform.scale.x * transform.scale.y * transform.scale.z < 0.0f;
            dp.sort_key_fwd   = (uint64_t(buffer_id & 0x7FFFu) << 48) | (uint64_t(material_id & 0x7FFFu) << 33) |
                                (uint64_t(submesh_index & 0xFFFFu) << 17);
            dp.mat_key        = used_mat_key;
            dp.pipeline_key   = reinterpret_cast<uintptr_t>(cached_mat->get_pipeline_entry());
            dp.depth_key      = reinterpret_cast<uintptr_t>(cached_mat->get_depth_entry());
            dp.masked         = cached_mat->is_masked();
            m_vis_scratch.push_back(dp);

            // Something new has not moved.
            const CullProxy sphere = m_scene.cull_proxies[instance];
            const auto      was    = old.find(instance_key(record.owner, instance - record.first));
            const bool      known  = was != old.end();
            m_previous_by_instance.push_back(known ? was->second.world : world);
            if (known && std::memcmp(&was->second.world, &world, sizeof(world)) != 0)
            {
                m_moved_instances.push_back(instance);
            }
            const bool cast  = known && !was->second.proxy.is_transparent;
            const bool casts = !dp.is_transparent;
            const bool redraw =
                !known || cast != casts || std::memcmp(&was->second.sphere, &sphere, sizeof(sphere)) != 0 ||
                was->second.proxy.slot.first_index != dp.slot.first_index ||
                was->second.proxy.slot.index_count != dp.slot.index_count ||
                was->second.proxy.slot.base_vertex != dp.slot.base_vertex ||
                was->second.proxy.buffer_id != dp.buffer_id || was->second.proxy.mirrored != dp.mirrored ||
                was->second.proxy.mat_key != dp.mat_key || was->second.proxy.depth_key != dp.depth_key ||
                was->second.proxy.pipeline_key != dp.pipeline_key ||
                // A cutout's holes are part of its shadow.
                (dp.masked &&
                 std::memcmp(&was->second.params, &m_scene.materials[row->second], sizeof(PBRMaterialParams)) != 0);
            if (redraw && (cast || casts))
            {
                log_change(cast ? was->second.sphere : CullProxy{{}, -1.0f}, casts ? sphere : CullProxy{{}, -1.0f});
            }
            if (known)
            {
                old.erase(was);
            }
        }
        record.count = static_cast<uint32_t>(m_vis_scratch.size()) - record.first;
        m_records.push_back(record);
    }
    for (const auto& [key, gone] : old)
    {
        if (!gone.proxy.is_transparent)
        {
            log_change(gone.sphere, CullProxy{{}, -1.0f});
        }
    }

    m_scene.caster_proxies.clear();
    for (const DrawProxy& proxy : m_vis_scratch)
    {
        if (!proxy.is_transparent)
        {
            m_scene.caster_proxies.push_back(proxy);
        }
    }
    // Masked groups last: the depth already there lets them skip hidden fragments.
    const auto group_of = [](const DrawProxy& p)
    { return std::tie(p.masked, p.pipeline_key, p.depth_key, p.buffer_id, p.slot.first_index, p.mirrored); };
    std::sort(m_scene.caster_proxies.begin(), m_scene.caster_proxies.end(),
              [&](const DrawProxy& a, const DrawProxy& b) { return group_of(a) < group_of(b); });
    m_scene.draw_groups.clear();
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_scene.caster_proxies.size()); ++i)
    {
        const DrawProxy& proxy = m_scene.caster_proxies[i];
        if (i == 0 || group_of(proxy) != group_of(m_scene.caster_proxies[i - 1]))
        {
            m_scene.draw_groups.push_back({i, 0});
        }
        ++m_scene.draw_groups.back().count;
        m_scene.instance_data[proxy.entity_index].draw_group = static_cast<uint32_t>(m_scene.draw_groups.size()) - 1u;
    }
}

void SceneExtractor::refresh_materials()
{
    for (uint32_t row = 0; row < static_cast<uint32_t>(m_row_materials.size()); ++row)
    {
        const Material& material = *m_row_materials[row];
        if (std::memcmp(&m_scene.materials[row], &material.get_pbr_params(), sizeof(PBRMaterialParams)) == 0)
        {
            continue;
        }
        m_scene.materials[row]    = material.get_pbr_params();
        m_scene.materials_version = m_scene.table_version;
        // A cutout's holes are part of its shadow.
        if (material.is_masked())
        {
            for (uint32_t i = 0; i < static_cast<uint32_t>(m_scene.instance_data.size()); ++i)
            {
                if (m_scene.instance_data[i].material_index == row)
                {
                    log_change(m_scene.cull_proxies[i], m_scene.cull_proxies[i]);
                }
            }
        }
    }
}

const RenderScene& SceneExtractor::extract(const Scene& scene, const CameraData& camera)
{
    {
        ShadowSettingsComponent shadow_settings{};

        m_scene.shadow_distance                             = shadow_settings.distance;
        m_scene.settings.of<ContactShadowSettings>().length = shadow_settings.contact_length;
    }
    RenderResourceCache& cache = Renderer::get_resource_cache();

    const SceneStamp stamp{scene.revision(), cache.revision(), Renderer::get_pipeline_generation(),
                           StaticGeometryBatcher::get().get_revision()};
    const bool       same_stamp = stamp == m_stamp;
    // What moved last time stands still unless it moves again.
    for (const uint32_t instance : m_moved_instances)
    {
        if (instance < m_previous_by_instance.size())
        {
            m_previous_by_instance[instance] = m_scene.instance_data[instance].world_matrix;
        }
    }
    m_moved_instances.clear();
    if (m_scene.table_id == 0)
    {
        static uint64_t s_next_table = 0;
        m_scene.table_id             = ++s_next_table;
    }
    ++m_scene.table_version;
    if (!same_stamp || !update_instances(scene))
    {
        const bool same_content = m_stamp.scene == stamp.scene;
        m_stamp                 = stamp;
        build_instances(scene, same_content);
    }
    refresh_materials();
    m_scene.scene_revision = scene.revision();

    m_scene.depth_proxies.clear();
    m_scene.fwd_proxies.clear();
    m_scene.moved.clear();
    m_scene.frustum    = camera.frustum;
    m_scene.gpu_culled = Renderer::get_config().gpu_culling;
    for (const uint32_t instance : m_moved_instances)
    {
        const DrawProxy& proxy = m_vis_scratch[instance];
        const CullProxy& p     = m_scene.cull_proxies[instance];
        if (!proxy.is_transparent &&
            (m_scene.gpu_culled || Math::frustum_contains_sphere(camera.frustum, p.world_center, p.world_radius)))
        {
            m_scene.moved.push_back({proxy, m_previous_by_instance[instance]});
        }
    }
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_vis_scratch.size()); ++i)
    {
        DrawProxy&       dp = m_vis_scratch[i];
        const CullProxy& p  = m_scene.cull_proxies[i];
        // The GPU culls the opaques; blended ones still need their order.
        if ((m_scene.gpu_culled && !dp.is_transparent) ||
            !Math::frustum_contains_sphere(camera.frustum, p.world_center, p.world_radius))
        {
            continue;
        }
        const Math::Vec4f row = camera.view.row(2);
        const float    raw_z  = row.x * p.world_center.x + row.y * p.world_center.y + row.z * p.world_center.z + row.w;
        const float    view_z = Math::max(0.0f, Math::min(raw_z, k_depth_range));
        const uint32_t depth  = static_cast<uint32_t>(view_z / k_depth_range * float(UINT32_MAX));
        // Masked draws go last: the opaque depth already there lets them skip hidden fragments.
        dp.sort_key_depth = (uint64_t(dp.masked) << 63) | (uint64_t(depth) << 31) | (uint64_t(dp.buffer_id) << 15) |
                            uint64_t(dp.depth_pso_id & 0x7FFFu);
        dp.sort_key_fwd   = dp.is_transparent
                                ? (uint64_t(1) << 63) | (uint64_t(~depth) & ((uint64_t(1) << 63) - 1u))
                                : (dp.sort_key_fwd & ~uint64_t(0x1FFFF)) | uint64_t((depth >> 15) & 0x1FFFFu);
        if (!dp.is_transparent)
        {
            m_scene.depth_proxies.push_back(dp);
        }
        m_scene.fwd_proxies.push_back(dp);
    }
    std::sort(m_scene.depth_proxies.begin(), m_scene.depth_proxies.end(),
              [](const DrawProxy& a, const DrawProxy& b) { return a.sort_key_depth < b.sort_key_depth; });
    std::sort(m_scene.fwd_proxies.begin(), m_scene.fwd_proxies.end(),
              [](const DrawProxy& a, const DrawProxy& b) { return a.sort_key_fwd < b.sort_key_fwd; });
    m_scene.camera = camera;

    LuxScene& lux     = m_scene.settings.of<LuxScene>();
    lux.probe_volumes = scene.probe_volumes();
    lux.volume_boxes.clear();
    for (auto [e, volume, transform] : scene.registry().view<IrradianceVolumeComponent, TransformComponent>().each())
    {
        const Math::Vec3f half = {0.5f * Math::abs(transform.scale.x), 0.5f * Math::abs(transform.scale.y),
                                  0.5f * Math::abs(transform.scale.z)};
        lux.volume_boxes.push_back({transform.position, transform.rotation, half, volume.spacing, volume.live,
                                    static_cast<uint32_t>(volume.live_quality)});
    }
    lux.probe_cubes = scene.probe_cubes();
    lux.probes.clear();
    for (auto [e, probe, transform] : scene.registry().view<ReflectionProbeComponent, TransformComponent>().each())
    {
        const Math::Vec3f half = {0.5f * Math::abs(transform.scale.x), 0.5f * Math::abs(transform.scale.y),
                                  0.5f * Math::abs(transform.scale.z)};
        // A wider blend than the box would leave the probe faint even at its centre.
        const float blend = Math::min(probe.blend_distance, Math::min(half.x, Math::min(half.y, half.z)));
        lux.probes.push_back({light_key(scene, e), transform.position, transform.rotation, half, blend, probe.intensity,
                              probe.priority, probe.box_projection});
    }
    std::stable_sort(lux.probes.begin(), lux.probes.end(),
                     [](const ReflectionProbe& a, const ReflectionProbe& b) { return a.priority > b.priority; });

    // Gather lights.
    GPUFrameData fd{};
    fd.view_projection  = camera.view_projection;
    fd.camera_world_pos = camera.position;

    m_scene.lights.clear();
    m_scene.shadow_sources.clear();

    const auto add_directional = [&](entt::entity e)
    {
        if (fd.num_directional_lights >= k_max_directional_lights)
        {
            return;
        }
        ++fd.num_directional_lights;
        const auto& lc = scene.registry().get<DirectionalLightComponent>(e);
        m_scene.shadow_sources.push_back({light_key(scene, e), Math::tan(0.5f * Math::radians(lc.source_angle))});
        GPULightData& gl = m_scene.lights.emplace_back();
        gl.type          = LightType::Directional;
        gl.direction     = scene.registry().get<TransformComponent>(e).light_direction();
        gl.intensity     = lc.intensity;
        gl.volumetric    = lc.volumetric_intensity;
        gl.color         = lc.color;
        gl.shadow_index  = lc.cast_shadows ? 0 : -1;
    };
    // The atmosphere's sun leads, so the cap never drops it and it takes the cascades.
    const auto          skies          = scene.registry().view<SkyComponent>();
    const SkyComponent* photo          = skies.empty() ? nullptr : &skies.get<SkyComponent>(skies.front());
    const bool          photo_sun      = photo && photo->type == SkyType::HDRI && photo->sun_from_sky;
    const entt::entity  atmosphere_sun = has_atmosphere(scene) || photo_sun ? find_atmosphere_sun(scene) : entt::null;
    if (atmosphere_sun != entt::null)
    {
        add_directional(atmosphere_sun);
    }
    for (const entt::entity e : scene.registry().view<DirectionalLightComponent>())
    {
        if (e != atmosphere_sun)
        {
            add_directional(e);
        }
    }

    add_punctual_lights(scene, camera);
    fd.num_punctual_lights = static_cast<uint32_t>(m_scene.lights.size()) - fd.num_directional_lights;

    m_scene.develop                     = {};
    m_scene.settings.of<PostSettings>() = {};
    m_scene.develop.exposure            = Photometry::exposure_from_ev100(Photometry::k_default_ev100);
    // Each part is the first of its kind in the scene; a part that is absent keeps the defaults.
    const auto first = [&](auto tag, const auto& take)
    {
        using Component = typename decltype(tag)::Type;
        for (auto [e, component] : scene.registry().view<Component>().each())
        {
            take(component);
            break;
        }
    };
    m_scene.settings.of<ScreenEffectSettings>() = {};
    first(TypeTag<AmbientOcclusionComponent>{},
          [&](const AmbientOcclusionComponent& c)
          {
              m_scene.settings.of<ScreenEffectSettings>().ambient_occlusion = true;
              m_scene.settings.of<ScreenEffectSettings>().ao_intensity      = c.intensity;
              m_scene.settings.of<ScreenEffectSettings>().ao_radius         = c.radius;
              m_scene.settings.of<ScreenEffectSettings>().ao_direct         = c.direct_light;
          });
    first(TypeTag<ScreenSpaceGIComponent>{},
          [&](const ScreenSpaceGIComponent& c)
          {
              m_scene.settings.of<ScreenEffectSettings>().gi           = true;
              m_scene.settings.of<ScreenEffectSettings>().gi_intensity = c.intensity;
              m_scene.settings.of<ScreenEffectSettings>().gi_distance  = c.distance;
          });
    first(TypeTag<ScreenSpaceReflectionsComponent>{},
          [&](const ScreenSpaceReflectionsComponent& c)
          {
              m_scene.settings.of<ScreenEffectSettings>().reflections       = true;
              m_scene.settings.of<ScreenEffectSettings>().ssr_intensity     = c.intensity;
              m_scene.settings.of<ScreenEffectSettings>().ssr_max_roughness = c.max_roughness;
              m_scene.settings.of<ScreenEffectSettings>().ssr_distance      = c.distance;
              m_scene.settings.of<ScreenEffectSettings>().ssr_thickness     = c.thickness;
          });
    first(TypeTag<ExposureComponent>{},
          [&](const ExposureComponent& c)
          {
              m_scene.develop.exposure      = Photometry::exposure_from_ev100(c.ev100);
              m_scene.develop.auto_exposure = c.mode == ExposureMode::Auto;
              m_scene.develop.metering      = static_cast<uint32_t>(c.metering);
              m_scene.develop.compensation  = c.compensation;
              m_scene.develop.min_ev        = c.min_ev100;
              m_scene.develop.max_ev        = c.max_ev100;
              m_scene.develop.speed_up      = c.speed_up;
              m_scene.develop.speed_down    = c.speed_down;
              m_scene.develop.low_percent   = c.low_percentile;
              m_scene.develop.high_percent  = c.high_percentile;
          });
    first(TypeTag<BloomComponent>{},
          [&](const BloomComponent& c)
          {
              m_scene.settings.of<PostSettings>().bloom           = true;
              m_scene.settings.of<PostSettings>().bloom_intensity = c.intensity;
              m_scene.settings.of<PostSettings>().bloom_scatter   = c.scatter;
          });
    first(TypeTag<TonemapComponent>{},
          [&](const TonemapComponent& c)
          {
              m_scene.develop.tonemapper = static_cast<uint32_t>(c.tonemapper);
              m_scene.develop.agx_look   = static_cast<uint32_t>(c.agx_look);
          });
    first(TypeTag<ColourGradingComponent>{},
          [&](const ColourGradingComponent& c)
          {
              m_scene.settings.of<PostSettings>().temperature  = c.temperature;
              m_scene.settings.of<PostSettings>().tint         = c.tint;
              m_scene.settings.of<PostSettings>().contrast     = c.contrast;
              m_scene.settings.of<PostSettings>().saturation   = c.saturation;
              m_scene.settings.of<PostSettings>().lift         = c.lift;
              m_scene.settings.of<PostSettings>().gamma        = c.gamma;
              m_scene.settings.of<PostSettings>().gain         = c.gain;
              m_scene.settings.of<PostSettings>().lut_strength = c.lut_strength;
              m_scene.settings.of<PostSettings>().lut          = c.lut && c.lut == m_lut_id ? m_lut : nullptr;
          });
    SkySettings& authored = m_scene.settings.of<SkySettings>();
    authored.fog.reset();
    first(TypeTag<FogComponent>{},
          [&](const FogComponent& c)
          {
              authored.fog =
                  FogSettings{c.density,        c.height_falloff,      0.0f,           c.albedo, c.anisotropy,
                              c.start_distance, c.volumetric_distance, c.ambient_scale};
          });
    // Its height is where its entity stands.
    for (auto [e, fog, transform] : scene.registry().view<FogComponent, TransformComponent>().each())
    {
        authored.fog->base_height = transform.position.y;
        break;
    }
    first(TypeTag<VignetteComponent>{},
          [&](const VignetteComponent& c) { m_scene.settings.of<PostSettings>().vignette = c.strength; });
    first(TypeTag<ShadowSettingsComponent>{},
          [&](const ShadowSettingsComponent& c)
          {
              m_scene.shadow_distance = c.distance;
              m_scene.settings.of<ContactShadowSettings>().length =
                  c.contact_shadows ? Math::clamp(c.contact_length, 0.0f, 0.3f) : 0.0f;
          });

    m_scene.has_sky = !skies.empty();
    m_scene.environment_key.clear();
    if (m_scene.has_sky)
    {
        const SkyComponent& sky = skies.get<SkyComponent>(skies.front());
        m_scene.sky_radiance    = {sky.intensity, sky.intensity, sky.intensity};
        if (sky.type == SkyType::HDRI)
        {
            m_scene.environment_key = environment_name(sky.environment, sky.sun_from_sky);
        }
    }
    authored.atmosphere.reset();
    if (m_scene.has_sky && skies.get<SkyComponent>(skies.front()).type == SkyType::Atmosphere)
    {
        const SkyComponent& settings = skies.get<SkyComponent>(skies.front());
        AtmosphereParams    air =
            make_atmosphere_params({settings.ground_albedo, settings.rayleigh_scale, settings.mie_scale,
                                    settings.mie_anisotropy, settings.ozone_scale, settings.sun_disc_angle});
        air.camera_altitude   = Math::max(camera.position.y, 0.0f) * 0.001f;
        authored.aerial_scale = Math::max(settings.aerial_perspective_scale, 0.0f);
        // The tables hold a sun of one, so its brightness and colour change without baking them again.
        air.sun_illuminance  = {1.0f, 1.0f, 1.0f};
        m_scene.sky_radiance = Math::Vec3f::zero();
        if (atmosphere_sun != entt::null)
        {
            // The air between it and the ground colours its light.
            GPULightData& sun    = m_scene.lights.front();
            air.sun_direction    = -sun.direction;
            m_scene.sky_radiance = sun.color * sun.intensity;

            // The sun that casts is the disc the sky draws.
            m_scene.shadow_sources.front().size = Math::tan(0.5f * Math::radians(settings.sun_disc_angle));

            const Math::Vec3f tint = sun_tint(air, air.sun_direction);
            sun.color              = {sun.color.x * tint.x, sun.color.y * tint.y, sun.color.z * tint.z};
            if (tint == Math::Vec3f::zero())
            {
                sun.shadow_index = -1;
            }
        }
        authored.atmosphere = air;
    }
    if (m_scene.has_sky)
    {
        const Math::Vec3f tint = skies.get<SkyComponent>(skies.front()).tint;
        Math::Vec3f&      sky  = m_scene.sky_radiance;
        sky                    = {sky.x * tint.x, sky.y * tint.y, sky.z * tint.z};
    }
    m_scene.sky_camera = SkyCamera::from_matrices(camera.view, camera.projection);
    SkyCamera& sky     = m_scene.sky_camera;
    if (m_scene.has_sky && !authored.atmosphere && scene.registry().all_of<TransformComponent>(skies.front()))
    {
        // A photographed sky turns with its entity's yaw, sun and all.
        const auto&       transform = scene.registry().get<TransformComponent>(skies.front());
        const Math::Vec3f forward   = transform.rotation.rotate({0.0f, 0.0f, 1.0f});
        const float       yaw       = Math::atan2(forward.x, forward.z);
        const float       c         = Math::cos(yaw);
        const float       n         = Math::sin(yaw);
        fd.sky_rotation[0]          = c;
        fd.sky_rotation[1]          = n;
        for (Math::Vec4f* axis : {&sky.right, &sky.up, &sky.forward})
        {
            const float ax = axis->x;
            const float az = axis->z;
            axis->x        = ax * c - az * n;
            axis->z        = ax * n + az * c;
        }
    }
    // The light of a photographed sun comes from where the picture has it, turned with the sky.
    if (photo_sun && atmosphere_sun != entt::null)
    {
        const EnvironmentMaps maps = Renderer::get_global_cache().get_scene_environment(m_scene.environment_key);
        if (maps.sun)
        {
            const Math::Vec3f p              = maps.sun->direction;
            const float       c              = fd.sky_rotation[0];
            const float       n              = fd.sky_rotation[1];
            m_scene.lights.front().direction = -Math::Vec3f{p.x * c + p.z * n, p.y, p.z * c - p.x * n};
        }
    }
    m_scene.frame_data = fd;

    return m_scene;
}

} // namespace Ignis
