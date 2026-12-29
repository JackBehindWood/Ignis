#pragma once

#include <Ignis/Rendering/Pipeline/RenderScene.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Scene.h>

namespace Ignis
{

enum class PreviewShape : uint8_t
{
    Sphere,
    Cube,
    Plane
};
enum class PreviewLight : uint8_t
{
    Day,
    Sunset,
    Night
};

struct PreviewMeshes
{
    AssetID sphere;
    AssetID cube;
    AssetID plane; // faces +Z
};

// A small scene of its own that shows one material as the game would draw it. It reads the atmosphere for its sky,
// so it leaves the open scene's environment alone.
class MaterialPreview
{
public:
    explicit MaterialPreview(const PreviewMeshes& meshes);

    // What the shape wears: an asset, or the values an entity carries itself.
    void set_material(const MaterialComponent& material);
    void set_shape(PreviewShape shape);
    void set_light(PreviewLight light);
    // Stops brighter than the light preset's own exposure.
    void set_exposure_bias(float stops);

    PreviewShape shape() const
    {
        return m_shape_kind;
    }
    PreviewLight light() const
    {
        return m_light_kind;
    }
    float exposure_bias() const
    {
        return m_bias;
    }

    // Radians around the shape; the pitch stops short of the poles.
    void orbit(float yaw, float pitch);
    // Above 1 moves away.
    void zoom(float factor);

    CameraData camera(float aspect) const;
    Scene&     scene()
    {
        return m_scene;
    }

private:
    void apply_light();

    PreviewMeshes m_meshes;
    Scene         m_scene;
    Entity        m_shape;
    Entity        m_sun;
    Entity        m_lamp;
    Entity        m_post;
    PreviewShape  m_shape_kind = PreviewShape::Sphere;
    PreviewLight  m_light_kind = PreviewLight::Day;
    float         m_bias       = 0.0f;
    float         m_yaw        = 0.35f;
    float         m_pitch      = 0.25f;
    float         m_distance   = 2.4f;
};

} // namespace Ignis
