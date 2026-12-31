#include "igpch.h"
#include "Scene.h"
#include "Entity.h"
#include "Components/Components.h"
#include "Ignis/Reflection/Serialize.h"
#include "Ignis/Reflection/TypeRegistry.h"

namespace Ignis
{

namespace
{

// Lights and cameras are placed and aimed by their transform, so they are never without one.
void ensure_transform(entt::registry& registry, entt::entity handle)
{
    registry.get_or_emplace<TransformComponent>(handle);
}

} // namespace

Scene::Scene()
{
    m_registry.on_construct<DirectionalLightComponent>().connect<&ensure_transform>();
    m_registry.on_construct<PointLightComponent>().connect<&ensure_transform>();
    m_registry.on_construct<SpotLightComponent>().connect<&ensure_transform>();
    m_registry.on_construct<RectLightComponent>().connect<&ensure_transform>();
    m_registry.on_construct<CameraComponent>().connect<&ensure_transform>();
    m_registry.on_construct<ReflectionProbeComponent>().connect<&ensure_transform>();
    m_registry.on_construct<IrradianceVolumeComponent>().connect<&ensure_transform>();
    m_registry.on_construct<ScriptComponent>().connect<&Scene::on_script_component_added>(this);
    m_registry.on_destroy<ScriptComponent>().connect<&Scene::on_script_component_removed>(this);
}

Entity Scene::create_entity(StringView name, entt::entity wanted)
{
    Entity e(wanted == entt::null ? m_registry.create() : m_registry.create(wanted), this);
    e.add_component<IDComponent>();
    e.add_component<NameComponent>().name = String(name);
    return e;
}

Entity Scene::create_entity_raw(entt::entity wanted)
{
    return Entity(wanted == entt::null ? m_registry.create() : m_registry.create(wanted), this);
}

void Scene::destroy_entity(Entity entity)
{
    m_registry.destroy(entity);
    entity.m_handle = entt::null;
}

void Scene::clear()
{
    m_registry.clear();
    m_revision = next_revision();
}

void Scene::update(float ts)
{
    auto view = m_registry.view<ScriptComponent>();
    for (auto [handle, sc] : view.each())
    {
        // TODO: we should make this branchless
        if (sc.instance)
        {
            sc.instance->update(ts);
        }
    }
}

void Scene::start_scripts()
{
    for (auto [handle, sc] : m_registry.view<ScriptComponent>().each())
    {
        const auto* type = Reflect::TypeRegistry::find(sc.script_class, Reflect::TypeKind::Script);
        if (sc.instance || !type)
        {
            continue;
        }
        sc.instance = type->script->create();
        if (!sc.saved_properties.empty())
        {
            const YAML::Node saved = YAML::Load(sc.saved_properties);
            if (saved.IsMap())
            {
                Reflect::load_fields(*type, type->script->object(*sc.instance), saved);
            }
        }
        sc.instance->m_entity = Entity(handle, this);
        sc.instance->create();
    }
}

void Scene::stop_scripts()
{
    for (auto [handle, sc] : m_registry.view<ScriptComponent>().each())
    {
        if (sc.instance)
        {
            sc.instance->destroy();
            sc.instance.reset();
        }
    }
}

namespace
{

entt::entity find_primary_camera(const entt::registry& registry)
{
    auto cameras = registry.view<const TransformComponent, const CameraComponent>();
    for (auto [handle, transform, cam_comp] : cameras.each())
    {
        // Orthographic is not reversed-Z and the shadow cascades assume perspective.
        if (cam_comp.is_primary && cam_comp.camera.projection_type() == SceneCamera::ProjectionType::Perspective)
        {
            return handle;
        }
    }
    return entt::null;
}

} // namespace

Optional<CameraData> Scene::get_primary_camera_data(float aspect) const
{
    const entt::entity handle = find_primary_camera(m_registry);
    if (handle == entt::null)
    {
        return NullOpt;
    }
    const auto [transform, cam_comp] = m_registry.get<const TransformComponent, const CameraComponent>(handle);

    const Math::Vec3f forward = transform.rotation.rotate({0.0f, 0.0f, 1.0f});
    const Math::Vec3f up      = transform.rotation.rotate({0.0f, 1.0f, 0.0f});
    const Math::Mat4f view    = Math::look_at(transform.position, transform.position + forward, up);
    SceneCamera       camera  = cam_comp.camera;
    camera.set_aspect(aspect);
    const Math::Mat4f proj = camera.get_projection();
    return CameraData::from_matrices(view, proj, transform.position);
}

UUID Scene::primary_camera_id() const
{
    const entt::entity handle = find_primary_camera(m_registry);
    return handle == entt::null ? UUID(UUID::s_invalid) : m_registry.get<const IDComponent>(handle).id;
}

Entity Scene::find_entity(UUID target_id)
{
    auto view = m_registry.view<IDComponent>();
    for (auto [handle, id_comp] : view.each())
    {
        if (id_comp.id == target_id)
        {
            return Entity{handle, this};
        }
    }
    return {};
}

void Scene::on_script_component_added(entt::registry& reg, entt::entity handle)
{
    auto& sc = reg.get<ScriptComponent>(handle);
    if (!sc.instance)
    {
        return;
    }
    sc.instance->m_entity = Entity(handle, this);
    sc.instance->create();
}

void Scene::on_script_component_removed(entt::registry& reg, entt::entity handle)
{
    auto& sc = reg.get<ScriptComponent>(handle);
    if (!sc.instance)
    {
        return;
    }
    sc.instance->destroy();
}

} // namespace Ignis
