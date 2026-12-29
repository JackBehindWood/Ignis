#include <Ignis.h>
#include "Editing/MaterialPreview.h"
#include <Ignis/Math/Photometry.h>

namespace Ignis
{

MaterialPreview::MaterialPreview(const PreviewMeshes& meshes)
    : m_meshes(meshes)
{
    const auto object = [&](const char* name, AssetID mesh, Math::Vec3f position, Math::Vec3f scale)
    {
        Entity entity                                         = m_scene.create_entity(name);
        auto&  transform                                      = entity.add_component<TransformComponent>();
        transform.position                                    = position;
        transform.scale                                       = scale;
        entity.add_component<MeshRendererComponent>().mesh_id = mesh;
        entity.add_component<MaterialComponent>();
        return entity;
    };
    m_shape      = object("shape", meshes.sphere, {}, {1.0f, 1.0f, 1.0f});
    Entity floor = object("floor", meshes.cube, {0.0f, -0.55f, 0.0f}, {8.0f, 0.1f, 8.0f});
    floor.get_component<MaterialComponent>().albedo_colour    = {0.35f, 0.35f, 0.36f, 1.0f};
    floor.get_component<MaterialComponent>().roughness_factor = 0.8f;

    Entity sky = m_scene.create_entity("sky");
    sky.add_component<SkyComponent>();

    m_sun = m_scene.create_entity("sun");
    m_sun.add_component<TransformComponent>();
    m_sun.add_component<DirectionalLightComponent>().atmosphere_sun = true;

    // Only the night is lit by it.
    m_lamp                                              = m_scene.create_entity("lamp");
    m_lamp.add_component<TransformComponent>().position = {1.2f, 1.4f, 1.6f};
    auto& lamp                                          = m_lamp.add_component<PointLightComponent>();
    lamp.color                                          = {1.0f, 0.82f, 0.6f};

    m_post = m_scene.create_entity("post");
    m_post.add_component<ExposureComponent>();
    m_post.add_component<BloomComponent>();
    apply_light();
}

void MaterialPreview::set_material(const MaterialComponent& material)
{
    m_shape.get_component<MaterialComponent>() = material;
}

void MaterialPreview::set_shape(PreviewShape shape)
{
    m_shape_kind                                           = shape;
    m_shape.get_component<MeshRendererComponent>().mesh_id = shape == PreviewShape::Sphere ? m_meshes.sphere
                                                             : shape == PreviewShape::Cube ? m_meshes.cube
                                                                                           : m_meshes.plane;
}

void MaterialPreview::set_light(PreviewLight light)
{
    m_light_kind = light;
    apply_light();
}

void MaterialPreview::set_exposure_bias(float stops)
{
    m_bias = stops;
    apply_light();
}

void MaterialPreview::apply_light()
{
    struct Preset
    {
        Math::Vec3f from_sun; // the way its light travels
        float       lux;
        float       lamp; // lumens
        float       ev100;
    };
    const Preset preset = m_light_kind == PreviewLight::Day ? Preset{{-0.45f, -0.65f, -0.60f}, 15000.0f, 0.0f, 13.5f}
                          : m_light_kind == PreviewLight::Sunset
                              ? Preset{{-0.80f, -0.09f, -0.59f}, 15000.0f, 0.0f, 11.5f}
                              : Preset{{-0.45f, 0.30f, -0.60f}, 15000.0f, 40000.0f, 7.0f};
    m_sun.get_component<TransformComponent>().rotation         = Math::light_rotation(preset.from_sun);
    m_sun.get_component<DirectionalLightComponent>().intensity = preset.lux;
    m_lamp.get_component<PointLightComponent>().intensity      = preset.lamp;
    m_post.get_component<ExposureComponent>().ev100            = preset.ev100 - m_bias;
}

void MaterialPreview::orbit(float yaw, float pitch)
{
    m_yaw += yaw;
    m_pitch = Math::clamp(m_pitch + pitch, -0.15f, 1.4f);
}

void MaterialPreview::zoom(float factor)
{
    m_distance = Math::clamp(m_distance * factor, 1.2f, 8.0f);
}

CameraData MaterialPreview::camera(float aspect) const
{
    const Math::Vec3f eye =
        Math::Vec3f{std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), std::cos(m_yaw) * std::cos(m_pitch)} *
        m_distance;
    return CameraData::from_matrices(Math::look_at(eye, Math::Vec3f{}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                                     Math::perspective_reversed(0.6f, aspect, 0.05f, 100.0f), eye);
}

} // namespace Ignis
