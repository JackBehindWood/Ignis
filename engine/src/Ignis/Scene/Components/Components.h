#pragma once

#include "Ignis/Asset/Asset.h"
#include "Ignis/Math/Math.h"

#include "IDComponent.h"
#include "NameComponent.h"
#include "CameraComponent.h"
#include "ScriptComponent.h"

namespace Ignis
{

IG_CLASS(Component)
struct TransformComponent
{
    IG_PROPERTY(Edit, Save)
    Math::Vec3f position = Math::Vec3f::zero();

    IG_PROPERTY(Edit, Save)
    Math::Quatf rotation = Math::Quatf::identity();

    IG_PROPERTY(Edit, Save, Step = 0.05)
    Math::Vec3f scale = Math::Vec3f::one();

    Math::Mat4f to_mat4() const
    {
        return Math::translate(position) * rotation.to_mat4() * Math::scale(scale);
    }
};

IG_ENUM()
enum class MeshCategory : uint8_t
{
    Static,
    Dynamic,
    Skinned,
};

IG_CLASS(Component, Category = "Rendering")
struct MeshRendererComponent
{
    IG_PROPERTY(Edit, Save, AssetType = Mesh)
    AssetID mesh_id;

    IG_PROPERTY(Edit, Save)
    MeshCategory category = MeshCategory::Static;

    // One per submesh. A missing or null entry takes the entity's MaterialComponent.
    IG_PROPERTY(Edit, Save, AssetType = Material)
    Vector<AssetID> materials;

    IG_PROPERTY(Edit, Save, DisplayName = "Visible")
    bool is_visible = true;
};

IG_CLASS(Component, Category = "Rendering")
struct MaterialComponent
{
    IG_PROPERTY(Edit, Save, AssetType = Material)
    AssetID material_id;

    IG_PROPERTY(Edit, Save, DisplayName = "Albedo", Colour)
    Math::LinearColour albedo_colour = {1.0f, 1.0f, 1.0f, 1.0f};
    IG_PROPERTY(Edit, Save, DisplayName = "Emissive", Colour)
    Math::LinearColour emissive_colour = {0.0f, 0.0f, 0.0f, 0.0f};
    IG_PROPERTY(Edit, Save, Min = 0, Max = 1)
    float alpha_cutoff = 0.0f;
    IG_PROPERTY(Edit, Save, Min = 0, Max = 100)
    float emissive_intensity = 1.0f;
    IG_PROPERTY(Edit, Save, DisplayName = "Roughness", Min = 0, Max = 1)
    float roughness_factor = 0.5f;
    IG_PROPERTY(Edit, Save, DisplayName = "Metallic", Min = 0, Max = 1)
    float metallic_factor = 0.0f;

    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID albedo_tex;
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID normal_tex;
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID roughness_tex;
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID metallic_tex;
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID ao_tex;
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID emissive_tex;
};

IG_CLASS(Component, Category = "Rendering")
struct TextureComponent
{
    IG_PROPERTY(Edit, Save, AssetType = Texture2D)
    AssetID texture_id;
};

IG_CLASS(Component, Category = "Lighting")
struct DirectionalLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, Min = 0)
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save)
    Math::Vec3f direction = Math::Vec3f(0.0f, -1.0f, 0.0f);

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;
};

// The sky belongs to the scene: without one there is no background and no sky light.
IG_CLASS(Component, Category = "Scene")
struct SkyComponent
{
    // Equirectangular .hdr, relative to the project's asset folder; empty draws the procedural sky.
    IG_PROPERTY(Edit, Save)
    String environment;
};

// How the scene's image is developed; without one the exposure is 0.
IG_CLASS(Component, Category = "Scene")
struct PostProcessComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Exposure (EV)", Min = -8, Max = 8,
                Tooltip = "In EV: each step doubles the brightness")
    float exposure = 0.0f; // in EV: each step doubles the brightness

    IG_PROPERTY(Edit, Save, Min = 5, Max = 500, Tooltip = "How far from the camera the sun casts shadows")
    float shadow_distance = 60.0f; // how far from the camera the sun casts shadows
};

IG_CLASS(Component, Category = "Lighting")
struct PointLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, Min = 0)
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, Min = 0)
    float radius = 10.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;
};

IG_CLASS(Component, Category = "Lighting")
struct SpotLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, Min = 0)
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, Min = 0)
    float radius = 10.0f;

    IG_PROPERTY(Edit, Save)
    Math::Vec3f direction = Math::Vec3f(0.0f, -1.0f, 0.0f);

    IG_PROPERTY(Edit, Save, Min = 0, Max = 89)
    float inner_cone_angle = 20.0f;

    IG_PROPERTY(Edit, Save, Min = 0, Max = 89)
    float outer_cone_angle = 30.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;
};

} // namespace Ignis
