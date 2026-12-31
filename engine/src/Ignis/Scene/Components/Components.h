#pragma once

#include "Ignis/Asset/Asset.h"
#include "Ignis/Math/Math.h"
#include "Ignis/Math/Photometry.h"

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

    Math::Vec3f light_direction() const
    {
        return Math::normalized(rotation.rotate({0.0f, -1.0f, 0.0f}));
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
    IG_PROPERTY(Edit, Save, Min = 0, Max = 1000000, DisplayName = "Emissive (nits)")
    float emissive_intensity = Photometry::k_legacy_scale;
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

    IG_PROPERTY(Edit, Save, DisplayName = "Intensity (lux)", Min = 0)
    float intensity = Photometry::legacy_lux(1.0f); // lux

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;

    IG_PROPERTY(
        Edit, Save, DisplayName = "Source Angle", Min = 0, Max = 10,
        Tooltip = "Degrees across the sun's disc: wider gives softer shadows. An atmosphere sun takes the sky's")
    float source_angle = 0.545f;

    IG_PROPERTY(Edit, Save, DisplayName = "Atmosphere Sun",
                Tooltip = "The light the atmosphere takes as its sun; with none ticked, the brightest one")
    bool atmosphere_sun = false;

    IG_PROPERTY(Edit, Save, DisplayName = "Fog Strength", Min = 0, Max = 100,
                Tooltip = "How much of this light shows in fog")
    float volumetric_intensity = 1.0f;
};

IG_ENUM()
enum class SkyType : uint8_t
{
    Atmosphere,
    HDRI,
};

// The sky belongs to the scene: without one there is no background and no sky light.
IG_CLASS(Component, Category = "Scene")
struct SkyComponent
{
    IG_PROPERTY(Edit, Save)
    SkyType type = SkyType::Atmosphere;

    // HDRI: an equirectangular .hdr, relative to the project's asset folder; empty is black.
    IG_PROPERTY(Edit, Save)
    String environment;

    IG_PROPERTY(Edit, Save, DisplayName = "Brightness (nits)", Min = 0, Max = 1000000,
                Tooltip = "HDRI: what a white texel of the picture is worth")
    float intensity = Photometry::k_legacy_scale;

    IG_PROPERTY(Edit, Save, DisplayName = "Ground Albedo", Colour)
    Math::Vec3f ground_albedo = Math::Vec3f(0.3f, 0.3f, 0.3f);

    IG_PROPERTY(Edit, Save, DisplayName = "Rayleigh", Min = 0, Max = 10, Tooltip = "Air: the blue of the sky")
    float rayleigh_scale = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Mie", Min = 0, Max = 20, Tooltip = "Haze: the glow around the sun")
    float mie_scale = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Mie Anisotropy", Min = 0, Max = 0.99)
    float mie_anisotropy = 0.8f;

    IG_PROPERTY(Edit, Save, DisplayName = "Ozone", Min = 0, Max = 10)
    float ozone_scale = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Sun Disc (degrees)", Min = 0, Max = 10)
    float sun_disc_angle = 0.545f;

    IG_PROPERTY(Edit, Save, DisplayName = "Distance Scale", Min = 0, Max = 10000,
                Tooltip = "Air between the camera and the scene; 1 is physical, 0 is none")
    float aerial_perspective_scale = 1.0f;

    IG_PROPERTY(Edit, Save, Colour, Tooltip = "Colours the sky, its light and the air; not the sun")
    Math::Vec3f tint = Math::Vec3f(1.0f, 1.0f, 1.0f);

    // HDRI: the sun light points where the picture's sun is, and the picture's light leaves it out.
    IG_PROPERTY(Edit, Save, DisplayName = "Sun From Sky")
    bool sun_from_sky = false;
};

// Haze lying over the ground, thinning upwards from the entity's height; the first in a scene counts.
IG_CLASS(Component, Category = "Scene")
struct FogComponent
{
    IG_PROPERTY(Edit, Save, Min = 0, Max = 10, Tooltip = "How much light a metre takes, at the entity's height")
    float density = 0.005f;

    IG_PROPERTY(Edit, Save, DisplayName = "Height Falloff", Min = 0, Max = 10,
                Tooltip = "How fast it thins going up; 0 is the same everywhere")
    float height_falloff = 0.2f;

    IG_PROPERTY(Edit, Save, Colour, Tooltip = "How much of the light it takes it scatters back")
    Math::Vec3f albedo = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, Min = -0.9, Max = 0.9, Tooltip = "Positive glows toward the light")
    float anisotropy = 0.4f;

    IG_PROPERTY(Edit, Save, DisplayName = "Start Distance", Min = 0, Max = 10000,
                Tooltip = "Clear up to here, in metres")
    float start_distance = 0.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Volumetric Distance", Min = 8, Max = 512,
                Tooltip = "How far lights and shadows show in it, in metres")
    float volumetric_distance = 64.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Sky Light", Min = 0, Max = 10)
    float ambient_scale = 1.0f;
};

// The curve that brings the scene's light into the display's range.
IG_ENUM()
enum class Tonemapper : uint8_t
{
    ACES,
    Neutral,
    AgX,
};

IG_ENUM()
enum class AgXLook : uint8_t
{
    None,
    Punchy,
    Golden,
};

IG_ENUM()
enum class ExposureMode : uint8_t
{
    Manual,
    Auto,
};

IG_ENUM()
enum class MeteringMode : uint8_t
{
    Average,
    CentreWeighted,
    Spot,
};

// How bright the image is taken to be; without one the EV100 is the default.
IG_CLASS(Component, Category = "Post Processing")
struct ExposureComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Mode",
                Tooltip = "Manual: the EV100 above. Auto: the camera follows the image")
    ExposureMode mode = ExposureMode::Manual;

    IG_PROPERTY(Edit, Save, DisplayName = "Exposure (EV100)", Min = -6, Max = 22,
                Tooltip = "The camera's exposure value: each step up halves the brightness. About 15 is a sunny day")
    float ev100 = Photometry::k_default_ev100;

    IG_PROPERTY(Edit, Save, DisplayName = "Bias (EV)", Min = -8, Max = 8,
                Tooltip = "Auto: stops brighter or darker than metered")
    float compensation = 0.0f;

    IG_PROPERTY(Edit, Save, Tooltip = "Auto: which part of the image is measured")
    MeteringMode metering = MeteringMode::CentreWeighted;

    IG_PROPERTY(Edit, Save, DisplayName = "Min EV100", Min = -6, Max = 22, Tooltip = "Auto: never brighter than this")
    float min_ev100 = 4.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Max EV100", Min = -6, Max = 22, Tooltip = "Auto: never darker than this")
    float max_ev100 = 18.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Speed Up", Min = 0.1, Max = 20,
                Tooltip = "Auto: how fast it follows a scene that gets brighter")
    float speed_up = 3.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Speed Down", Min = 0.1, Max = 20,
                Tooltip = "Auto: how fast it follows a scene that gets darker")
    float speed_down = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Low Cut %", Min = 0, Max = 99,
                Tooltip = "Auto: the darkest share of the image the meter ignores")
    float low_percentile = 75.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "High Cut %", Min = 1, Max = 100,
                Tooltip = "Auto: above this share the brightest pixels are ignored")
    float high_percentile = 90.0f;
};

// Bright light spilling around what it comes from.
IG_CLASS(Component, Category = "Post Processing")
struct BloomComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Intensity", Min = 0, Max = 1)
    float intensity = 0.04f;

    IG_PROPERTY(Edit, Save, DisplayName = "Scatter", Min = 0, Max = 0.95, Tooltip = "How far the light spreads")
    float scatter = 0.7f;
};

// The curve that brings the scene's light into the display's range; without one it is ACES.
IG_CLASS(Component, Category = "Post Processing")
struct TonemapComponent
{
    IG_PROPERTY(Edit, Save, Tooltip = "ACES: filmic. Neutral: Khronos PBR, true colours. AgX: soft highlights")
    Tonemapper tonemapper = Tonemapper::ACES;

    IG_PROPERTY(Edit, Save, DisplayName = "AgX Look", Tooltip = "A grade on top of AgX")
    AgXLook agx_look = AgXLook::None;
};

// A look put on the image, around the tonemapper.
IG_CLASS(Component, Category = "Post Processing")
struct ColourGradingComponent
{
    IG_PROPERTY(Edit, Save, Category = "White balance", Min = -1, Max = 1,
                Tooltip = "White balance: negative is cooler, positive warmer")
    float temperature = 0.0f;

    IG_PROPERTY(Edit, Save, Category = "White balance", Min = -1, Max = 1,
                Tooltip = "White balance: negative is greener, positive more magenta")
    float tint = 0.0f;

    IG_PROPERTY(Edit, Save, Category = "Tone", Min = 0.5, Max = 2,
                Tooltip = "How far tones stand apart from middle grey")
    float contrast = 1.0f;

    IG_PROPERTY(Edit, Save, Category = "Tone", Min = 0, Max = 2, Tooltip = "0 is black and white")
    float saturation = 1.0f;

    IG_PROPERTY(Edit, Save, Tooltip = "Added to the shadows")
    Math::Vec3f lift = Math::Vec3f(0.0f, 0.0f, 0.0f);

    IG_PROPERTY(Edit, Save, Tooltip = "Bends the midtones: above 1 is brighter")
    Math::Vec3f gamma = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, Tooltip = "Scales the highlights")
    Math::Vec3f gain = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, DisplayName = "Lookup Table", Category = "Table", AssetType = ColourLut,
                Tooltip = "A .cube grade, applied to the image after the tonemapper")
    AssetID lut;

    IG_PROPERTY(Edit, Save, DisplayName = "Strength", Category = "Table", Min = 0, Max = 1)
    float lut_strength = 1.0f;
};

// Darker corners.
IG_CLASS(Component, Category = "Post Processing")
struct VignetteComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Strength", Min = 0, Max = 1, Tooltip = "Darkens the corners")
    float strength = 0.3f;
};

// How the sun and the local lights cast shadows.
IG_CLASS(Component, Category = "Lighting")
struct ShadowSettingsComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Distance", Min = 5, Max = 500,
                Tooltip = "How far from the camera the sun casts shadows")
    float distance = 60.0f; // how far from the camera the sun casts shadows

    IG_PROPERTY(Edit, Save, DisplayName = "Contact Shadows",
                Tooltip = "Traces the screen toward the sun for the small shadows the maps miss")
    bool contact_shadows = true;

    IG_PROPERTY(Edit, Save, DisplayName = "Contact Length", Min = 0.01, Max = 0.3,
                Tooltip = "How far toward the sun contact shadows look, in metres")
    float contact_length = 0.2f;
};

// Darkens the sky's light where nearby surfaces block it.
IG_CLASS(Component, Category = "Lighting")
struct AmbientOcclusionComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Intensity", Min = 0, Max = 1,
                Tooltip = "How much creases are darkened; 1 is what the light would do")
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Radius (m)", Min = 0.05, Max = 10,
                Tooltip = "How far away a surface still darkens another")
    float radius = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Direct Light", Min = 0, Max = 1,
                Tooltip = "Also darkens direct light in creases. Not physical")
    float direct_light = 0.0f;
};

// One bounce of light between the surfaces on screen, so lit and glowing surfaces light what is near them.
IG_CLASS(Component, Category = "Lighting", DisplayName = "Screen Space GI")
struct ScreenSpaceGIComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Intensity", Min = 0, Max = 1,
                Tooltip = "How much light surfaces send each other")
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Distance (m)", Min = 0.25, Max = 50,
                Tooltip = "How far light bounces. Ambient occlusion reaches as far while this is on")
    float distance = 4.0f;
};

// Reflections of what is on screen, in place of the sky where they hit.
IG_CLASS(Component, Category = "Lighting")
struct ScreenSpaceReflectionsComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Intensity", Min = 0, Max = 1,
                Tooltip = "How much reflections take the place of the sky")
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Max Rough.", Min = 0.05, Max = 1,
                Tooltip = "Rougher surfaces reflect the sky alone")
    float max_roughness = 0.6f;

    IG_PROPERTY(Edit, Save, DisplayName = "Distance (m)", Min = 0.5, Max = 500)
    float distance = 30.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Thickness", Min = 0.01, Max = 5,
                Tooltip = "How deep surfaces are taken to be in metres, which the screen cannot show")
    float thickness = 0.2f;
};

IG_CLASS(Component, Category = "Lighting")
struct PointLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, DisplayName = "Intensity (lm)", Min = 0)
    float intensity = Photometry::legacy_point_lumens(1.0f); // lumens

    IG_PROPERTY(Edit, Save, Min = 0)
    float radius = 10.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;

    IG_PROPERTY(Edit, Save, DisplayName = "Source Radius", Min = 0, Max = 2,
                Tooltip = "Metres across the bulb: larger gives softer shadows")
    float source_radius = 0.05f;

    IG_PROPERTY(Edit, Save, DisplayName = "Fog Strength", Min = 0, Max = 100,
                Tooltip = "How much of this light shows in fog")
    float volumetric_intensity = 1.0f;
};

IG_CLASS(Component, Category = "Lighting")
struct SpotLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, DisplayName = "Intensity (lm)", Min = 0)
    float intensity = Photometry::legacy_spot_lumens(1.0f); // lumens

    IG_PROPERTY(Edit, Save, Min = 0)
    float radius = 10.0f;

    IG_PROPERTY(Edit, Save, Min = 0, Max = 89)
    float inner_cone_angle = 20.0f;

    IG_PROPERTY(Edit, Save, Min = 0, Max = 89)
    float outer_cone_angle = 30.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;

    IG_PROPERTY(Edit, Save, DisplayName = "Source Radius", Min = 0, Max = 2,
                Tooltip = "Metres across the bulb: larger gives softer shadows")
    float source_radius = 0.05f;

    IG_PROPERTY(Edit, Save, DisplayName = "Fog Strength", Min = 0, Max = 100,
                Tooltip = "How much of this light shows in fog")
    float volumetric_intensity = 1.0f;
};

// Faces local -Y; its size is the transform's X and Z scale.
IG_CLASS(Component, Category = "Lighting")
struct RectLightComponent
{
    IG_PROPERTY(Edit, Save, Colour)
    Math::Vec3f color = Math::Vec3f(1.0f, 1.0f, 1.0f);

    IG_PROPERTY(Edit, Save, DisplayName = "Intensity (lm)", Min = 0)
    float intensity = Photometry::legacy_rect_lumens(1.0f); // lumens

    IG_PROPERTY(Edit, Save, Min = 0)
    float radius = 10.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Cast Shadows")
    bool cast_shadows = true;

    IG_PROPERTY(Edit, Save, DisplayName = "Fog Strength", Min = 0, Max = 100,
                Tooltip = "How much of this light shows in fog")
    float volumetric_intensity = 1.0f;
};

// What surfaces inside its box reflect: a picture taken from its position. The box is the transform's, scale its size.
IG_CLASS(Component, Category = "Lighting")
struct ReflectionProbeComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Blend (m)", Min = 0, Max = 20,
                Tooltip = "How far inside the box the probe fades in")
    float blend_distance = 0.5f;

    IG_PROPERTY(Edit, Save, Min = 0, Max = 100, Tooltip = "Higher goes first where boxes overlap")
    int32_t priority = 0;

    IG_PROPERTY(Edit, Save, Min = 0, Max = 4)
    float intensity = 1.0f;

    IG_PROPERTY(Edit, Save, DisplayName = "Box Projection",
                Tooltip = "Reflections meet the walls of the box, as in a room")
    bool box_projection = true;
};

IG_ENUM()
enum class LiveQuality : uint8_t
{
    Low,
    High,
    Ultra
};

// Diffuse light bounced around inside its box, held by a grid of probes. The box is the transform's, scale its size.
IG_CLASS(Component, Category = "Lighting")
struct IrradianceVolumeComponent
{
    IG_PROPERTY(Edit, Save, DisplayName = "Probe spacing (m)", Min = 0.25, Max = 8,
                Tooltip = "Closer probes follow the light better and take longer to bake")
    float spacing = 1.0f;

    IG_PROPERTY(
        Edit, Save, DisplayName = "Live update",
        Tooltip =
            "Traces some probes again every frame, so the light follows changes. Bake again after moving a volume")
    bool live = false;

    IG_PROPERTY(Edit, Save, DisplayName = "Live quality",
                Tooltip = "Probes traced a frame and rays each: 64 x 128, 128 x 128 or 128 x 256")
    LiveQuality live_quality = LiveQuality::High;
};

} // namespace Ignis
