#include "igpch.h"
#include "RenderSettingsYaml.h"

namespace Ignis
{

namespace
{
constexpr const char* k_map         = "rendering";
constexpr const char* k_deferred    = "deferred";
constexpr const char* k_disabled    = "disabled_modules";
constexpr const char* k_qualities[] = {"low", "high", "ultra"};
} // namespace

void read_render_settings(const YamlReader& reader, RenderSettings& out)
{
    out.vsync           = reader.get_nested<bool>(k_map, "vsync", out.vsync);
    out.msaa_samples    = reader.get_nested<uint32_t>(k_map, "msaa_samples", out.msaa_samples);
    out.target_fps      = reader.get_nested<uint32_t>(k_map, "target_fps", out.target_fps);
    out.shading_path    = reader.get_nested<String>(k_map, "shading_path", "") == k_deferred ? ShadingPath::Deferred
                                                                                             : ShadingPath::ForwardPlus;
    out.temporal_aa     = reader.get_nested<bool>(k_map, "temporal_aa", out.temporal_aa);
    out.smaa            = reader.get_nested<bool>(k_map, "smaa", out.smaa);
    out.virtual_shadows = reader.get_nested<bool>(k_map, "virtual_shadows", out.virtual_shadows);
    out.sharpness       = reader.get_nested<float>(k_map, "sharpness", out.sharpness);
    out.disabled_modules = reader.get_sequence(k_disabled);
    const String screen  = reader.get_nested<String>(k_map, "screen_quality", "");
    const String shadows = reader.get_nested<String>(k_map, "shadow_quality", "");
    const String volumes = reader.get_nested<String>(k_map, "volumetric_quality", "");
    for (uint8_t i = 0; i < 3; ++i)
    {
        if (screen == k_qualities[i])
        {
            out.screen_quality = static_cast<ScreenQuality>(i);
        }
        if (shadows == k_qualities[i])
        {
            out.shadow_quality = static_cast<ShadowQuality>(i);
        }
        if (volumes == k_qualities[i])
        {
            out.volumetric_quality = static_cast<VolumetricQuality>(i);
        }
    }
}

void write_render_settings(YamlWriter& writer, const RenderSettings& settings)
{
    writer.begin_map(k_map)
        .set("vsync", settings.vsync)
        .set("msaa_samples", settings.msaa_samples)
        .set("target_fps", settings.target_fps)
        .set("shading_path", String(settings.shading_path == ShadingPath::Deferred ? k_deferred : "forward_plus"))
        .set("temporal_aa", settings.temporal_aa)
        .set("smaa", settings.smaa)
        .set("virtual_shadows", settings.virtual_shadows)
        .set("sharpness", settings.sharpness)
        .set("screen_quality", String(k_qualities[static_cast<uint8_t>(settings.screen_quality)]))
        .set("shadow_quality", String(k_qualities[static_cast<uint8_t>(settings.shadow_quality)]))
        .set("volumetric_quality", String(k_qualities[static_cast<uint8_t>(settings.volumetric_quality)]))
        .end_map();
    writer.begin_sequence(k_disabled);
    for (const String& name : settings.disabled_modules)
    {
        writer.push_sequence_item(name);
    }
    writer.end_sequence();
}

} // namespace Ignis
