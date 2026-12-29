#include "edpch.h"
#include "UI/Panels/Editing/PostSections.h"
#include "Editing/ColourWheel.h"
#include "UI/ImExt/Widgets.h"

namespace Ignis::InspectorUI
{

namespace
{

// The number under a small wheel and the fourth one in its picker.
constexpr const char* k_brightness_help =
    "Moves red, green and blue together: stronger or weaker without changing the tint";

// Where an EV100 falls among the bins, which are even steps of log2 nits from -10 to 22; see Exposure.hlsl.
float histogram_position(float ev100)
{
    return Math::clamp((ev100 - 3.0f + 10.0f) / 32.0f, 0.0f, 1.0f);
}

void draw_histogram(const ExposureComponent& exposure, const ExposureStats& stats)
{
    const ImVec2 size{ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 4.0f};
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max{min.x + size.x, min.y + size.y};
    ImGui::Dummy(size);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, IM_COL32(0, 0, 0, 90), 4.0f);
    if (!stats.valid)
    {
        const char*  text = "No reading from the viewport";
        const ImVec2 at   = ImGui::CalcTextSize(text);
        draw->AddText({min.x + (size.x - at.x) * 0.5f, min.y + (size.y - at.y) * 0.5f},
                      ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
        return;
    }
    const auto x_of = [&](float ev100) { return min.x + histogram_position(ev100) * size.x; };
    // Outside the limits the exposure does not follow.
    draw->AddRectFilled(min, {x_of(exposure.min_ev100), max.y}, IM_COL32(190, 70, 70, 45));
    draw->AddRectFilled({x_of(exposure.max_ev100), min.y}, max, IM_COL32(190, 70, 70, 45));

    const float peak  = std::max(*std::max_element(stats.histogram.begin(), stats.histogram.end()), 1.0f);
    const float width = size.x / static_cast<float>(ExposureStats::k_bins);
    for (uint32_t i = 0; i < ExposureStats::k_bins; ++i)
    {
        if (stats.histogram[i] <= 0.0f)
        {
            continue;
        }
        const float x      = min.x + static_cast<float>(i) * width;
        const float height = std::sqrt(stats.histogram[i] / peak) * size.y;
        draw->AddRectFilled({x, max.y - height}, {x + std::max(width, 1.0f), max.y}, IM_COL32(170, 170, 170, 200));
    }
    const auto marker = [&](float ev100, ImU32 colour)
    { draw->AddLine({x_of(ev100), min.y}, {x_of(ev100), max.y}, colour, 2.0f); };
    marker(stats.metered, IM_COL32(255, 255, 255, 220));
    marker(stats.ev100, IM_COL32(240, 190, 70, 255));
    ImGui::TextDisabled("Metered %.1f", stats.metered);
    ImGui::SameLine();
    ImGui::TextColored({0.94f, 0.75f, 0.27f, 1.0f}, "Using %.1f EV100", stats.ev100);
}

// The puck's tint as a colour, mid grey when there is none.
ImVec4 tint_of(const Math::Vec2f& puck)
{
    const Math::Vec3f rgb = ColourWheel::join({0.5f, puck}, 0.4f);
    return {Math::clamp(rgb.x, 0.0f, 1.0f), Math::clamp(rgb.y, 0.0f, 1.0f), Math::clamp(rgb.z, 0.0f, 1.0f), 1.0f};
}

// Laid out as ImGui's own picker: a large wheel, the numbers beside it, and what it was when opened.
void colour_picker(const char* name, Math::Vec3f& value, const Math::Vec3f& opened_with, float neutral, float reach)
{
    ImGui::SeparatorText(name);
    ColourWheel::Value wheel = ColourWheel::split(value, reach);
    if (ImExt::ColourDisc("##large", wheel.puck, 100.0f))
    {
        value = ColourWheel::join(wheel, reach);
    }
    ImGui::SameLine();
    ImGui::BeginGroup();
    const auto field = [](const char* id, const char* format, float& number)
    {
        ImGui::SetNextItemWidth(130.0f);
        return ImGui::DragFloat(id, &number, 0.002f, 0.0f, 0.0f, format);
    };
    field("##r", "R  %.3f", value.x);
    field("##g", "G  %.3f", value.y);
    field("##b", "B  %.3f", value.z);
    float       level  = (value.x + value.y + value.z) / 3.0f;
    const float before = level;
    if (field("##all", "Brightness  %.3f", level))
    {
        const float by = level - before;
        value          = Math::Vec3f(value.x + by, value.y + by, value.z + by);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("%s", k_brightness_help);
    }
    ImGui::Spacing();
    if (ImGui::Button("Revert", {130.0f, 0.0f}))
    {
        value = opened_with;
    }
    if (ImGui::Button("Reset", {130.0f, 0.0f}))
    {
        value = Math::Vec3f(neutral, neutral, neutral);
    }
    ImGui::EndGroup();
    ImGui::TextDisabled("Was %.3f  %.3f  %.3f", opened_with.x, opened_with.y, opened_with.z);
    ImGui::TextDisabled("Double-click a number to type it");
}

void wheel_column(const char* name, const char* tooltip, Math::Vec3f& value, float neutral, float reach,
                  float level_span)
{
    // Only one picker can be open, so one remembered value serves all.
    static Math::Vec3f s_opened_with;

    ImGui::TableNextColumn();
    ImGui::PushID(name);
    const float width = ImGui::GetContentRegionAvail().x;
    const float start = ImGui::GetCursorPosX();
    ImGui::SetCursorPosX(start + (width - ImGui::CalcTextSize(name).x) * 0.5f);
    ImGui::TextUnformatted(name);
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("%s", tooltip);
    }

    ColourWheel::Value wheel = ColourWheel::split(value, reach);
    const float        side  = std::min(width, 120.0f);
    ImGui::SetCursorPosX(start + (width - side) * 0.5f);
    bool changed = ImExt::ColourDisc("##disc", wheel.puck, side * 0.5f);

    const float swatch = ImGui::GetFrameHeight();
    if (ImGui::ColorButton("##swatch", tint_of(wheel.puck), ImGuiColorEditFlags_NoTooltip, {swatch, swatch}))
    {
        s_opened_with = value;
        ImGui::OpenPopup("##picker");
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("R %.3f  G %.3f  B %.3f\nClick to edit", value.x, value.y, value.z);
    }
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::SetNextItemWidth(width - swatch - 4.0f);
    changed |= ImGui::DragFloat("##level", &wheel.level, level_span * 0.002f, neutral - level_span,
                                neutral + level_span, "%.3f");
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Brightness\n%s", k_brightness_help);
    }
    if (changed)
    {
        value = ColourWheel::join(wheel, reach);
    }
    if (ImGui::BeginPopup("##picker"))
    {
        colour_picker(name, value, s_opened_with, neutral, reach);
        ImGui::EndPopup();
    }
    if (value.x != neutral || value.y != neutral || value.z != neutral)
    {
        ImGui::SetCursorPosX(start + (width - ImGui::GetFrameHeight()) * 0.5f);
        if (ImExt::ResetButton("##reset", "Reset"))
        {
            value = Math::Vec3f(neutral, neutral, neutral);
        }
    }
    ImGui::PopID();
}

void property_rows(const PropertyView& view, const Reflect::TypeInfo& type, void* object, PropertyPredicate keep)
{
    if (begin_property_table())
    {
        draw_property_rows(view, type, object, keep);
        end_property_table();
    }
}

// Folded away until asked for, or until a search might be looking inside it.
bool advanced_fold(const PropertyView& view)
{
    if (!view.filter.query.empty())
    {
        ImGui::SetNextItemOpen(true);
    }
    return ImGui::TreeNodeEx("Advanced", ImGuiTreeNodeFlags_SpanAvailWidth);
}

} // namespace

void draw_occlusion(const PropertyView& view, const Reflect::TypeInfo& type, AmbientOcclusionComponent& occlusion,
                    bool bounce)
{
    property_rows(view, type, &occlusion, [](const Reflect::Property& property, const void*)
                  { return std::string_view(property.name) == "intensity"; });
    ImGui::BeginDisabled(bounce);
    property_rows(view, type, &occlusion, [](const Reflect::Property& property, const void*)
                  { return std::string_view(property.name) == "radius"; });
    ImGui::EndDisabled();
    if (bounce)
    {
        ImGui::TextDisabled("Screen Space GI's distance covers both");
    }
    if (advanced_fold(view))
    {
        property_rows(view, type, &occlusion, [](const Reflect::Property& property, const void*)
                      { return std::string_view(property.name) == "direct_light"; });
        ImGui::TreePop();
    }
}

void draw_reflections(const PropertyView& view, const Reflect::TypeInfo& type,
                      ScreenSpaceReflectionsComponent& reflections)
{
    property_rows(view, type, &reflections,
                  [](const Reflect::Property& property, const void*)
                  {
                      const std::string_view name = property.name;
                      return name == "intensity" || name == "max_roughness";
                  });
    if (advanced_fold(view))
    {
        property_rows(view, type, &reflections,
                      [](const Reflect::Property& property, const void*)
                      {
                          const std::string_view name = property.name;
                          return name == "distance" || name == "thickness";
                      });
        ImGui::TreePop();
    }
}

void draw_exposure(const PropertyView& view, const Reflect::TypeInfo& type, ExposureComponent& exposure,
                   const ExposureStats& stats)
{
    if (begin_property_table())
    {
        draw_property_rows(view, type, &exposure,
                           [](const Reflect::Property& property, const void* object)
                           {
                               const std::string_view name = property.name;
                               const bool             automatic =
                                   static_cast<const ExposureComponent*>(object)->mode == ExposureMode::Auto;
                               return name == "mode" || automatic != (name == "ev100");
                           });
        end_property_table();
    }
    if (exposure.mode == ExposureMode::Auto && view.filter.query.empty())
    {
        draw_histogram(exposure, stats);
    }
}

void draw_grading(const PropertyView& view, const Reflect::TypeInfo& type, ColourGradingComponent& grading)
{
    if (view.filter.query.empty() && ImGui::BeginTable("##wheels", 3, ImGuiTableFlags_SizingStretchSame))
    {
        ImGui::TableNextRow();
        wheel_column("Lift", "Added to the shadows", grading.lift, 0.0f, 0.1f, 0.2f);
        wheel_column("Gamma", "Bends the midtones: above 1 is brighter", grading.gamma, 1.0f, 0.3f, 0.6f);
        wheel_column("Gain", "Scales the highlights", grading.gain, 1.0f, 0.3f, 1.0f);
        ImGui::EndTable();
    }
    if (begin_property_table())
    {
        // While searching the wheels step aside and these three show as numbers.
        const bool all = !view.filter.query.empty();
        draw_property_rows(view, type, &grading,
                           all ? PropertyPredicate{}
                               : PropertyPredicate{[](const Reflect::Property& property, const void*)
                                                   {
                                                       const std::string_view name = property.name;
                                                       return name != "lift" && name != "gamma" && name != "gain";
                                                   }});
        end_property_table();
    }
}

} // namespace Ignis::InspectorUI
